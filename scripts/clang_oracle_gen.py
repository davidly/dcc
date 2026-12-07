#!/usr/bin/env python3
"""Program model, generator and renderers for clang-oracle-fuzz.py.

A generated program is an AST (structs, globals, helper functions, test
functions, a fixed harness) that is rendered two ways:

  natural   the C source that both clang and dcc compile. It uses fixed-width
            types only, so `int` is never spelled and host/target differ only
            in the width integer promotion uses (32 bits against 16).
  checked   the same program for the host only, with every operation that
            could be undefined, or could differ at 16-bit `int`, routed
            through a ck_* helper that records the node's id when it trips.

The renderer, not the generator, owns portability: for any well-typed tree it
inserts the casts and masks that make the natural source mean the same thing
with 16-bit and 32-bit `int`:

  * a result whose dcc type is `unsigned int` is cast to uint16_t, because the
    host computes it exactly in `int` and does not wrap;
  * `/`, `%` and comparisons whose dcc type is `unsigned int` get their signed
    operand cast to uint16_t, because the host would compare signed values;
  * array indexes and shift counts are masked into range;
  * constants are spelled with casts, never with `L`/`U` suffixes, because
    `long` is 64 bits on the host.

What the renderer cannot make portable is undefined behaviour at 16 bits that
is defined at 32 (signed overflow of `int`, shifting into the sign bit) and
ordinary undefined behaviour (division by zero, 32-bit signed overflow). The
checked rendering detects those at run time; the driver then repairs the
tripped nodes or rejects the program. A program is used only when its checked
build reports no trips, so its natural source is defined for both compilers.

EXTENDED lists the constructs added to cover the rest of the language dcc
documents (`_Bool`, VLAs, compound literals, designated initialisers and so
on). They are features like the others; in addition each program takes a
random subset of them (swarm_off), and several are passes over the finished
program that only change how it is written (finish).
"""
from __future__ import annotations

import random
import struct

CMP = ('<', '>', '<=', '>=', '==', '!=')
LOGIC = ('&&', '||')
ARITH = ('+', '-', '*')
BITS = ('&', '|', '^')
DIV = ('/', '%')
SHIFT = ('<<', '>>')


class IntType:
    __slots__ = ('name', 'bits', 'signed', 'cnames')

    def __init__(self, name, bits, signed, cnames):
        self.name, self.bits, self.signed, self.cnames = name, bits, signed, cnames

    def __deepcopy__(self, memo):
        return self

    def __copy__(self):
        return self

    @property
    def cname(self):
        return self.cnames[0]

    @property
    def lo(self):
        return -(1 << (self.bits - 1)) if self.signed else 0

    @property
    def hi(self):
        return (1 << (self.bits - 1)) - 1 if self.signed else (1 << self.bits) - 1

    def wrap(self, v):
        v &= (1 << self.bits) - 1
        if self.signed and v >> (self.bits - 1):
            v -= 1 << self.bits
        return v

    def __repr__(self):
        return self.name


I8 = IntType('i8', 8, True, ('int8_t', 'signed char', 'char'))
U8 = IntType('u8', 8, False, ('uint8_t', 'unsigned char'))
I16 = IntType('i16', 16, True, ('int16_t', 'short'))
U16 = IntType('u16', 16, False, ('uint16_t', 'unsigned short'))
I32 = IntType('i32', 32, True, ('int32_t',))
U32 = IntType('u32', 32, False, ('uint32_t',))
INT_TYPES = (I8, U8, I16, U16, I32, U32)
UNSIGNED_OF = {I8: U8, I16: U16, I32: U32, U8: U8, U16: U16, U32: U32}


class BoolType(IntType):
    """C99 `_Bool`: one byte that holds 0 or 1. A conversion to it compares
    with zero, which means the same with a 16-bit and a 32-bit `int`. It is
    not in INT_TYPES: only objects are declared with it, never a counter."""
    __slots__ = ()

    @property
    def hi(self):
        return 1

    def wrap(self, v):
        return int(v != 0)


BOOL = BoolType('bool', 8, False, ('_Bool', 'bool'))
UNSIGNED_OF[BOOL] = BOOL


class FloatType:
    """dcc's only floating type: 32-bit IEEE single. Only clang_oracle_float_gen
    creates values of it; integer programs never contain one."""
    __slots__ = ('name', 'bits', 'signed', 'cnames')

    def __init__(self):
        self.name, self.bits, self.signed, self.cnames = 'f32', 32, True, ('float',)

    def __deepcopy__(self, memo):
        return self

    def __copy__(self):
        return self

    @property
    def cname(self):
        return 'float'

    def wrap(self, v):
        return struct.unpack('f', struct.pack('f', float(v)))[0]

    def __repr__(self):
        return self.name


F32 = FloatType()


def is_float(t):
    return t is F32


def is_scalar(t):
    return isinstance(t, IntType) or t is F32


def float_text(v):
    """A float constant: shortest decimal that round-trips to the single v."""
    v = F32.wrap(v)
    if v == 0:
        return '0.0f'
    for digits in range(6, 10):
        s = '%.*g' % (digits, v)
        if F32.wrap(float(s)) == v:
            break
    if 'e' not in s and '.' not in s:
        s += '.0'
    s += 'f'
    return '(%s)' % s if v < 0 else s


class PtrType:
    __slots__ = ('to',)

    def __init__(self, to):
        self.to = to


class Field:
    __slots__ = ('name', 't', 'dims', 'bf')

    def __init__(self, name, t, dims=(), bf=0):
        self.name, self.t, self.dims, self.bf = name, t, dims, bf


class StructType:
    __slots__ = ('name', 'fields', 'union', 'groups')

    def __init__(self, name, fields, union=False):
        self.name, self.fields, self.union = name, fields, union
        # C11 anonymous members: (kind, first, end) ranges of fields that
        # are declared inside one unnamed `struct { }` or `union { }`
        self.groups = []

    @property
    def cname(self):
        return ('union ' if self.union else 'struct ') + self.name


def is_int(t):
    return isinstance(t, IntType)


def promote(t):
    """dcc's integer promotion: everything narrower than int becomes int."""
    if t.bits < 16:
        return I16
    return t


def common(a, b):
    """dcc's usual arithmetic conversions (int 16 bits, long 32 bits)."""
    if a is F32 or b is F32:
        return F32
    a, b = promote(a), promote(b)
    if a.bits == 32 or b.bits == 32:
        return U32 if U32 in (a, b) else I32
    return U16 if U16 in (a, b) else I16


class Decl:
    """A variable. storage: global, param, local (function top), block."""
    __slots__ = ('name', 't', 'dims', 'storage', 'init', 'cname', 'addr_taken',
                 'valid', 'tgt_local', 'tgt', 'rng', 'static', 'vla', 'quals', 'form',
                 'tdims', 'ro')

    def __init__(self, name, t, storage, dims=(), init=None, cname=None):
        self.name, self.t, self.storage, self.dims, self.init = name, t, storage, dims, init
        self.cname = cname or (t.cname if not isinstance(t, PtrType) else None)
        self.addr_taken = False
        self.valid = 1          # pointers: elements valid from the pointee
        self.tgt_local = False  # pointers: pointee is local to the function
        self.tgt = None         # pointers: the pointee's declaration, if known
        self.rng = None         # loop counters: largest value seen in the body
        self.static = False
        self.vla = None         # arrays: the run-time size of the first dimension
        self.quals = ''         # `register `, `const `, `volatile `, `auto `
        self.form = None        # pointer parameters: spelled as an array, `[static 4]`
        self.tdims = False      # arrays: the dimensions are in the typedef cname
        self.ro = False         # pointers: the pointee is a string literal


class E:
    """Expression node.

    op      k (children)            a
    const   -                       value            (t stored)
    var     -                       Decl
    idx     one index per dim       array Decl
    fld     base [, index]          Field
    deref   pointer expression      -
    pidx    index                   pointer Decl
    addr    index                   (array Decl, elements needed)
    aend    -                       array Decl       one past the end
    addrof  -                       Decl
    un      operand                 operator
    bin     left, right             operator
    cast    operand                 -                (t stored)
    cond    test, then, else        -
    call    arguments               Func
    tcall   index, arguments        Table            through a table of function pointers
    vcall   arguments               -                vmix(fmt, ...), uint32_t
    comma   discarded, value        -
    pdiff   two addr/aend pointers  -                into one array, int16_t
    asg     lvalue, value           operator (= += ...)
    incdec  lvalue                  (operator, is_prefix)
    sizeof  -                       Decl or IntType  (t is U16: size_t)
    clit    initialiser             type             `&(T){ e }`, `&(struct S){ … }`
    slit    member expressions      (struct, values) `(struct S){ … }`, a struct value
    alit    -                       (type, values)   `(T[n]){ … }`, a pointer
    str     index                   bytes            `"text"[i]`, a char
    bytes   index                   Decl             `((uint8_t *)&x)[i]`
    """
    __slots__ = ('op', 't', 'k', 'a', 'id', 'sp')

    def __init__(self, op, k=(), a=None, t=None, id=0):
        self.op, self.k, self.a, self.t, self.id = op, list(k), a, t, id
        self.sp = None          # constants: an enum, macro or literal spelling


class S:
    """Statement node.

    op        e (expressions)       b (blocks)        a
    expr      expression
    if        test                  then [, else]
    for       init, test, step      body              Decl for a C99 init decl
    while     test                  body
    do        test                  body
    switch    control               one per case      [(labels|None, has_break)]
    break / continue
    ret       [value]
    block                           body
    goto      test                                    label
    label                                             label
    decl                                              Decl declared among the statements
    """
    __slots__ = ('op', 'e', 'b', 'a')

    def __init__(self, op, e=(), b=(), a=None):
        self.op, self.e, self.b, self.a = op, list(e), list(b), a


class Block:
    __slots__ = ('decls', 'stmts')

    def __init__(self):
        self.decls, self.stmts = [], []


class Func:
    __slots__ = ('name', 'ret', 'params', 'body', 'kind', 'static', 'inputs', 'via_ptr',
                 'old', 'callback', 'rname')

    def __init__(self, name, ret, params, kind):
        self.name, self.ret, self.params, self.kind = name, ret, params, kind
        self.body = Block()
        self.static = True
        self.inputs = []
        self.via_ptr = False
        self.old = False        # defined old-style: `f(a, b) int a; long b; { … }`
        self.callback = None    # 'ptr' or 'fn': also called through an argument
        self.rname = None       # a typedef name for the return type


class Table:
    """A static array of pointers to functions that share one signature."""
    __slots__ = ('name', 'funcs', 'typedef')

    def __init__(self, name, funcs):
        self.name, self.funcs = name, funcs
        self.typedef = False    # declared through a typedef of its element type

    @property
    def ret(self):
        return self.funcs[0].ret

    @property
    def params(self):
        return self.funcs[0].params


class Program:
    __slots__ = ('seed', 'structs', 'globals', 'funcs', 'tables', 'nid', 'off', 'floats',
                 'bools', 'typedefs', 'enums', 'macros')

    def __init__(self, seed, off=frozenset()):
        self.seed = seed
        self.off = frozenset(off)   # generator features left out; the renderer honours some
        self.structs, self.globals, self.funcs, self.tables = [], [], [], []
        self.nid = 1
        self.floats = False         # uses F32: emit the float harness and checks
        self.bools = False          # spells `bool`: include <stdbool.h>
        self.typedefs = []          # [(type or None, name, text, needs the structs)]
        self.enums = []             # [(name, value)] enumeration constants
        self.macros = []            # [(name, replacement text)] object-like macros

    @property
    def tests(self):
        return [f for f in self.funcs if f.kind == 'test']


def ty(e):
    """dcc type of an expression."""
    op = e.op
    if op in ('const', 'cast', 'sizeof'):
        return e.t
    if op in ('var', 'idx'):
        return e.a.t
    if op == 'fld':
        return I16 if e.a.bf else e.a.t
    if op == 'deref':
        return ty(e.k[0]).to
    if op == 'pidx':
        return e.a.t.to
    if op == 'addr':
        return PtrType(e.a[0].t)
    if op in ('aend', 'addrof'):
        return PtrType(e.a.t)
    if op == 'un':
        return I16 if e.a == '!' else promote(ty(e.k[0]))
    if op == 'bin':
        if e.a in CMP or e.a in LOGIC:
            return I16
        ta = ty(e.k[0])
        if e.a in SHIFT:
            return promote(ta)
        return common(ta, ty(e.k[1]))
    if op == 'cond':
        ta = ty(e.k[1])
        return common(ta, ty(e.k[2])) if is_int(ta) else ta
    if op in ('call', 'tcall'):
        return e.a.ret
    if op == 'vcall':
        return U32
    if op == 'comma':
        return ty(e.k[1])
    if op == 'pdiff':
        return I16
    if op == 'fclamp':
        return F32
    if op in ('asg', 'incdec'):
        return ty(e.k[0])
    if op == 'clit':
        return PtrType(e.a)
    if op in ('slit', 'alit'):
        return e.a[0] if op == 'slit' else PtrType(e.a[0])
    if op == 'str':
        return I8
    if op == 'bytes':
        return U8
    raise ValueError(op)


def clone(e):
    """Copy an expression tree, sharing the declarations it refers to."""
    copy_ = E(e.op, [clone(k) for k in e.k], e.a, e.t, e.id)
    copy_.sp = e.sp
    return copy_


def host_size_t(e):
    """True when the host types `e` as 64-bit `size_t` because of a `sizeof`
    in it that no cast narrows, as in `sizeof(x) >> n` or `-sizeof(x)`."""
    if e.op == 'sizeof':
        return True
    if e.op == 'un':
        return e.a != '!' and host_size_t(e.k[0])
    if e.op == 'bin':
        if e.a in CMP or e.a in LOGIC:
            return False
        if e.a in SHIFT:
            return host_size_t(e.k[0])
        return host_size_t(e.k[0]) or host_size_t(e.k[1])
    if e.op == 'cond':
        return host_size_t(e.k[1]) or host_size_t(e.k[2])
    if e.op == 'comma':
        return host_size_t(e.k[1])
    return False


def is_bitfield(e):
    return e.op == 'fld' and e.a.bf


# ---------------------------------------------------------------- traversal

def block_slots(block, out):
    for d in block.decls:
        if d.vla is not None:
            out.append((d, 'vla'))
        if isinstance(d.init, E):
            out.append((d, 'init'))
    for s in block.stmts:
        stmt_slots(s, out)


def stmt_slots(s, out):
    if s.op in ('for', 'decl') and s.a is not None and isinstance(s.a.init, E):
        out.append((s.a, 'init'))
    for i, e in enumerate(s.e):
        if e is not None:
            out.append((s.e, i))
    for b in s.b:
        if b is not None:
            block_slots(b, out)


def expr_slots(prog, funcs=None):
    """Every (container, key) holding a root expression, then all sub-slots."""
    roots = []
    for f in (funcs if funcs is not None else prog.funcs):
        block_slots(f.body, roots)
    out = []
    stack = list(reversed(roots))
    while stack:
        slot = stack.pop()
        out.append(slot)
        e = slot_get(slot)
        for i in range(len(e.k) - 1, -1, -1):
            stack.append((e.k, i))
    return out


def slot_get(slot):
    c, k = slot
    return getattr(c, k) if isinstance(k, str) else c[k]


def slot_set(slot, v):
    c, k = slot
    if isinstance(k, str):
        setattr(c, k, v)
    else:
        c[k] = v


def all_blocks(prog):
    out = []

    def walk(b):
        out.append(b)
        for s in b.stmts:
            for sub in s.b:
                if sub is not None:
                    walk(sub)

    for f in prog.funcs:
        walk(f.body)
    return out


def init_keeps_type(init, t):
    """init, as the initialiser of a local of integer type t, has exactly
    that type already: a constant in t's range, or an expression of type t
    that is not a cast from another type. Anything else is the BUG-016 shape,
    where the local takes on the initialiser's signedness."""
    if init.op == 'const':
        return t.lo <= init.a <= t.hi
    if init.op == 'cast':
        return ty(init.k[0]) is t
    return ty(init) is t


def initializer_reinterprets(init, t):
    """An unsigned initializer feeds an equal-width signed integer local.

    BUG-016 also affects positive constants used by signed long division,
    and signed word reads consumed by right shifts.
    """
    if not is_int(t) or not t.signed or t.bits not in (16, 32):
        return False
    source = init.k[0] if init.op == 'cast' and init.t is t else init
    st = ty(source)
    return is_int(st) and st.bits == t.bits and st.signed != t.signed


def unsigned_bitfield_shift(e):
    """BUG-093: a signed bit-field feeds an unsigned word right shift."""
    if e.op != 'bin' or e.a != '>>' or ty(e.k[0]) is not U16:
        return False

    def source(x, seen):
        if is_bitfield(x):
            return x.a.t.signed
        if x.op == 'cast' and ty(x).bits == 16:
            return source(x.k[0], seen)
        if x.op == 'var' and x.a not in seen and isinstance(x.a.init, E):
            return source(x.a.init, seen | {x.a})
        return False

    return source(e.k[0], set())


def folds(e):
    """e is a constant once an assignment of a constant is taken as its
    value: `~3`, `-(x = 77)`."""
    if e.op == 'asg':
        return e.a == '=' and folds(e.k[1])
    return e.op in ('const', 'sizeof') or (e.op in ('bin', 'un', 'cast', 'cond')
                                           and all(folds(k) for k in e.k))


def negative_constant(rhs, t):
    """rhs is a constant, possibly under casts, that is negative before or
    after them or, for a signed 32-bit target, has the top bit set: the
    BUG-008 shape. Any other expression that folds is taken to be one."""
    casts = []
    while rhs.op == 'cast':
        casts.append(ty(rhs))
        rhs = rhs.k[0]
    if rhs.op != 'const':
        return folds(rhs)
    v = rhs.a
    for ct in reversed(casts):
        v = ct.wrap(v) if is_int(ct) else v
    return rhs.a < 0 or v < 0 or (t is I32 and v >= 1 << 31)


def same_variable(a, b):
    """a and b are the same variable: as the two operands of one binary
    operator, the BUG-026 shape."""
    return a.op == 'var' and b.op == 'var' and a.a is b.a


def peep_byte_self(op, operands):
    """Detect byte binary self-use for optional coverage steering."""
    return op not in (*LOGIC, '=') and same_variable(*operands) \
        and is_int(ty(operands[0])) and ty(operands[0]).bits == 8


def nested_if_else(s):
    """s is an `if` with, directly in one of its arms, an `if` that has an
    `else`: the BUG-027 shape."""
    return s.op == 'if' and any(
        t.op == 'if' and len(t.b) > 1 and t.b[1] is not None
        for arm in s.b if arm is not None for t in arm.stmts)


def byte_arm(s):
    """s is an `if … else` with a plain assignment to an 8-bit local or
    parameter directly in one of its arms: the BUG-029 shape when the other
    arm assigns another variable."""
    if s.op != 'if' or len(s.b) < 2 or s.b[1] is None:
        return False
    for arm in s.b:
        for t in arm.stmts:
            e = t.e[0] if t.op == 'expr' and t.e else None
            if e is not None and e.op == 'asg' and e.a == '=' and e.k[0].op == 'var' \
                    and e.k[0].a.storage != 'global' and is_int(e.k[0].a.t) \
                    and e.k[0].a.t.bits == 8:
                return True
    return False


def word_arm(s):
    """s is an `if … else` with a plain assignment to a 16-bit local directly
    in one of its arms, or as the condition of an `if` there: the BUG-038
    shape when the local is updated and an early return follows."""
    if s.op != 'if' or len(s.b) < 2 or s.b[1] is None:
        return False
    for arm in s.b:
        for t in arm.stmts:
            e = t.e[0] if t.e and t.op in ('expr', 'if') else None
            if e is not None and e.op == 'asg' and e.a == '=' and e.k[0].op == 'var' \
                    and e.k[0].a.storage != 'global' and is_int(e.k[0].a.t) \
                    and e.k[0].a.t.bits == 16:
                return True
    return False


def block_return(ret, e):
    """`return e;` to return type ret, where e is a nested-block object that
    needs converting: the BUG-025 shape."""
    return block_object(e) and (ret.bits == 8 or (ret.bits == 32 and ty(e).bits < 32))


def wide_block_copy(d):
    """d is a 32-bit nested-block local initialised from a local or a
    parameter by name: the BUG-031 shape."""
    return d.storage == 'block' and is_int(d.t) and d.t.bits == 32 \
        and isinstance(d.init, E) and d.init.op == 'var' and d.init.a.storage != 'global'


def wide_block_store(lv, rhs):
    """A 32-bit nested-block local stored as it stands to a 16-bit element,
    pointee or member reached through a pointer: the BUG-031 shape when the
    address is computed (seed 20149 stores 0 for a constant-initialised
    local through a variable index)."""
    return lv.op != 'var' and is_int(ty(lv)) and ty(lv).bits == 16 \
        and rhs.op == 'var' and rhs.a.storage == 'block' and is_int(rhs.a.t) \
        and rhs.a.t.bits == 32


def block_ptr_cassign(lv, op):
    """A compound assignment to a 32-bit object through a pointer declared in
    a nested block: the BUG-068 shape (seed 193 adds only the low word of the
    right-hand side)."""
    if op == '=':
        return False
    if lv.op == 'deref':
        p = lv.k[0]
        while p.op == 'incdec':
            p = p.k[0]
        if p.op != 'var':
            return False
        d = p.a
    elif lv.op == 'pidx':
        d = lv.a
    else:
        return False
    return d.storage == 'block' and isinstance(d.t, PtrType) \
        and is_int(d.t.to) and d.t.to.bits == 32


def const_div_zero(e):
    """e is a constant divided by a constant zero, which dcc rejects even
    where it is never evaluated: the BUG-033 shape."""
    return e.op == 'bin' and e.a in DIV and e.k[1].op == 'const' and e.k[1].a == 0 \
        and is_constant(e.k[0])


def block_object(e):
    """e names, or assigns to, an object declared in a nested block: as the
    operand of `return` in a function returning an 8-bit type, the BUG-025
    shape."""
    if e.op in ('incdec', 'asg'):
        e = e.k[0]
    return e.op in ('var', 'idx') and e.a.storage == 'block'


def cross_type(rhs, t):
    """rhs, stored to a 16-bit local of type t, arrives as a value of another
    type, or through a cast that only changes signedness: the BUG-023 shape.
    A constant, and a cast that also changes width, `(t)(int32_t)e`, are
    not."""
    if is_constant(rhs):
        return False
    if ty(rhs) is not t:
        return True
    if rhs.op == 'cast':
        inner = ty(rhs.k[0])
        return is_int(inner) and inner is not t and inner.bits == 16
    return False


def logic_value(e):
    """e is `!x`, `x && y` or `x || y`: under unary `-` or `~` with constant
    operands, the BUG-012 shape."""
    return (e.op == 'un' and e.a == '!') or (e.op == 'bin' and e.a in LOGIC)


def is_constant(e):
    """e names no object and calls nothing, so a compiler can fold it."""
    return e.op in ('const', 'sizeof') or (e.op in ('bin', 'un', 'cast', 'cond')
                                           and all(is_constant(k) for k in e.k))


def const_jump(s):
    """s jumps on a condition that folds, leaving what follows it
    unreachable: with a declaring scope after it, the BUG-019 shape."""
    if s.op == 'goto':
        return s.e[0] is not None and is_constant(s.e[0])
    return s.op == 'if' and is_constant(s.e[0]) and any(
        x.op in ('ret', 'break', 'continue') for sub in s.b if sub is not None
        for x in sub.stmts)


def wide_increment_add(operator, operands):
    """An addition that can read a fused local-wide increment's stale slot."""
    if operator != '+' or len(operands) != 2:
        return False
    for value, other in (operands, operands[::-1]):
        if not is_int(ty(other)) or is_constant(other):
            continue
        while value.op == 'cast' and is_int(value.t) and value.t.bits == 32 \
                and is_int(ty(value.k[0])) and ty(value.k[0]).bits == 32:
            value = value.k[0]
        if value.op == 'incdec':
            increment = value.a == ('++', True)
        elif value.op == 'asg':
            increment = value.a == '+=' and value.k[1].op == 'const' and value.k[1].a == 1
        else:
            continue
        local = value.k[0]
        if increment and local.op == 'var' and local.a.storage != 'global' \
                and is_int(local.a.t) and local.a.t.bits == 32:
            return True
    return False


def wide_index(e, n):
    """e, as an index into n elements, is rendered as a 32-bit expression
    rather than as a constant: the long subscript of a function-pointer
    table, or the long offset of `*(p + e)`."""
    return is_int(ty(e)) and promote(ty(e)).bits == 32 \
        and not (e.op == 'const' and 0 <= e.a < n)


def offset_form(e):
    """The renderer spells this pointer element `*(p + i)`, not `p[i]`."""
    return e.op == 'pidx' and e.id % 3 == 0


def has_effect(e):
    """e assigns to or steps an object somewhere in it."""
    return e.op in ('asg', 'incdec') or any(has_effect(k) for k in e.k)


def names_under(block):
    """Every name declared or referred to in block and the blocks inside it."""
    names = set()
    slots = []
    stack = [block]
    while stack:
        b = stack.pop()
        names.update(d.name for d in b.decls)
        for st in b.stmts:
            if st.op in ('for', 'decl') and st.a is not None:
                names.add(st.a.name)
            stack.extend(sub for sub in st.b if sub is not None)
    block_slots(block, slots)
    nodes = [slot_get(slot) for slot in slots]
    while nodes:
        e = nodes.pop()
        if e.op == 'addr':
            names.add(e.a[0].name)
        elif e.op == 'call':
            names.update((e.a.name, e.a.name + '_p', e.a.name + '_cb'))
        elif e.op in ('var', 'idx', 'pidx', 'aend', 'addrof', 'tcall', 'bytes') \
                or (e.op == 'sizeof' and isinstance(e.a, Decl)):
            names.add(e.a.name)
        if e.sp is not None:
            names.add(e.sp)
        nodes.extend(e.k)
    return names


def nested_blocks(fn):
    """The blocks inside fn's body, outermost first."""
    out = []
    stack = [fn.body]
    while stack:
        b = stack.pop()
        if b is not fn.body:
            out.append(b)
        for st in reversed(b.stmts):
            stack.extend(sub for sub in reversed(st.b) if sub is not None)
    return out


def scalar_type(d):
    """The type of a scalar declaration; None for an array, struct or pointer."""
    return d.t if not d.dims and is_scalar(d.t) else None


def outer_names(prog, fn):
    """{name: scalar type or None} of what a nested block of fn can hide:
    the globals, functions and tables, and fn's own parameters and
    function-scope locals."""
    names = {g.name: scalar_type(g) for g in prog.globals}
    names.update((t.name, None) for t in prog.tables)
    for f in prog.funcs:
        names[f.name] = None
        if f.via_ptr:
            names[f.name + '_p'] = None
        if f.callback:
            names[f.name + '_cb'] = None
    names.update((d.name, scalar_type(d)) for d in fn.params + fn.body.decls)
    return names


def shadow(prog, rng, types=True):
    """Give some nested-block locals the name of something declared outside
    the block: a global, a function, a table, or a parameter or local of the
    enclosing function. Uses refer to declarations, not to names, so a
    rename is sound whenever the block neither declares nor mentions that
    name. types: the hidden declaration may differ in type from the local,
    a float, an array or a wider integer behind a byte (the BUG-099 shape)."""
    for fn in prog.funcs:
        scope = outer_names(prog, fn)
        for block in nested_blocks(fn):
            if not block.decls or rng.random() >= 0.35:
                continue
            d = rng.choice(block.decls)
            taken = names_under(block)
            free = [name for name, hidden in scope.items() if name not in taken
                    and (types or hidden is scalar_type(d) is not None)]
            if free:
                d.name = rng.choice(free)


def hides_other_type(prog):
    """A nested-block local hides a declaration of another type: BUG-099,
    where the local's uses are compiled or sized as the hidden declaration."""
    for fn in prog.funcs:
        scope = outer_names(prog, fn)
        for block in nested_blocks(fn):
            for d in block.decls:
                if d.name in scope and not scope[d.name] is scalar_type(d) is not None:
                    return True
    return False


def known_shapes(prog):
    """The features in prog.off whose bug shape the program contains anyway.

    The generator steers round a logged bug when its feature is off, but the
    reducer edits trees freely and could shrink a new failure into an old one.
    It uses this to refuse an edit that introduces a shape the program did not
    already have."""
    found = set()
    # a loop's own counter step, `for (…; …; i++)` or `while (w++ < n)`, is in
    # every program and is not one of the logged increment shapes
    steps = set()
    for b in all_blocks(prog):
        for s in b.stmts:
            if s.op == 'for' and s.e[2] is not None:
                steps.add(id(s.e[2]))
            elif s.op == 'while' and s.e[0].op == 'bin' and s.e[0].k[0].op == 'incdec':
                steps.add(id(s.e[0].k[0]))

    def stored(rhs, d):
        if not is_int(d.t) or d.storage == 'global':
            return
        if (d.t.bits <= 16 or d.storage == 'block') and rhs.op == 'bin' and rhs.a in LOGIC:
            found.add('logicinit')
            if d.t.bits == 8:
                found.add('logicbyteinit')
        if d.storage == 'block' and d.t.bits == 32 and negative_constant(rhs, d.t):
            found.add('blockwideneg')

    def expr(e, root):
        op = e.op
        if op in ('bin', 'asg') and peep_byte_self(e.a, e.k):
            found.add('peepbyteself')
        if op == 'asg':
            lv, rhs = e.k
            lt = ty(lv)
            if e.a in ('/=', '%=') and is_bitfield(rhs) and not rhs.a.t.signed \
                    and 0 < rhs.a.bf < 16:
                found.add('bfdivrhs')
            if is_int(lt) and e.a == '=':
                if lv.op == 'var':
                    stored(rhs, lv.a)
                    if lv.a.storage == 'block' and lt.bits == 32 and rhs.op == 'var' \
                            and rhs.a.storage != 'global':
                        found.add('blockwidecopy')
                    if lv.a.storage != 'global' and lt.bits == 32 and rhs.op == 'var' \
                            and rhs.a.storage != 'global' and is_int(rhs.a.t) \
                            and rhs.a.t.bits == 32:
                        found.add('loopcopy')
                    if lv.a.storage != 'global' and lt.bits == 16 and cross_type(rhs, lt):
                        found.add('crosstypeasg')
                if wide_block_store(lv, rhs):
                    found.add('blockwidecopy')
            elif is_int(lt):
                local = lv.op == 'var' and lv.a.storage != 'global'
                if lv.op != 'var' and lt.bits < 32 and ty(rhs).bits == 32:
                    found.add('widecassign')
                if ty(rhs).bits == 32 and (is_bitfield(lv) or (
                        lv.op == 'fld' and lv.a.dims and lt.bits == 16)):
                    found.add('widecasgbf')
                if e.a == '<<=' and lt.bits == 8 and ty(rhs).bits == 8:
                    found.add('bytevarshl')
                if e.a == '>>=' and lt is I8 and ty(rhs) is U16:
                    found.add('bytesarcount')
                if e.a in ('/=', '%=', '>>=') and is_bitfield(lv) and not lv.a.t.signed:
                    found.add('bfdivasg')
                if e.a in ('/=', '%=') and lv.op == 'fld' and lt.bits == 32:
                    found.add('blockwidediv')
                if lv.op == 'fld' and lv.a.dims and lt.bits == 8:
                    found.add('structbytecasg')
                if block_ptr_cassign(lv, e.a):
                    found.add('blockcassign')
                if lv.op == 'var' and rhs.op == 'var' and rhs.a is lv.a:
                    found.add('selfand')
                if local and lt.bits == 32 and e.a == '+=' and rhs.op == 'const' and rhs.a == 1 \
                        and id(e) not in steps:
                    found.add('widelocalinc')
                if local and lt.bits == 16 and e.a == '+=' and rhs.op == 'const' \
                        and 2 <= rhs.a <= 255:
                    found.add('peepsum')
        elif op == 'incdec':
            lv = e.k[0]
            lt = ty(lv)
            local = lv.op == 'var' and lv.a.storage != 'global'
            if is_int(lt) and lt.bits == 32:
                if lv.op in ('idx', 'pidx') or (lv.op == 'fld' and lv.a.dims):
                    found.add('wideidxincdec')
                if id(e) not in steps:
                    if lv.op == 'var' and not e.a[1] and not root:
                        found.add('widepostinc')
                    if local and e.a[0] == '++':
                        found.add('widelocalinc')
            if is_int(lt) and lt.bits == 8 and lv.op == 'var' and not e.a[1] and not root \
                    and id(e) not in steps:
                found.add('postincvalue')
        elif op == 'un':
            if e.a in ('-', '~') and (logic_value(e.k[0]) or (
                    e.k[0].op != 'const' and is_constant(e.k[0]))):
                found.add('negnotconst')
        elif op == 'bin':
            if unsigned_bitfield_shift(e):
                found.add('bfunsignedshift')
            if wide_increment_add(e.a, e.k):
                found.add('wideincadd')
            if same_variable(e.k[0], e.k[1]):
                found.add('selfoperand')
            if const_div_zero(e):
                found.add('constdivzero')
        elif op == 'cond' and any(is_bitfield(k) and not k.a.t.signed and 0 < k.a.bf < 16
                                  for k in e.k[1:]):
            found.add('bfcondcall')
        elif op == 'call':
            if any(a.op == 'var' and a.a.storage != 'global' and is_int(a.a.t)
                   and a.a.t.bits == 32 for a in e.k):
                found.add('loopcallarg')
            if e.a.via_ptr and any(is_int(p.t) and ty(a) is not p.t
                                   for a, p in zip(e.k, e.a.params)):
                found.add('ptrcallconv')
        elif op == 'tcall':
            if any(ty(a) is not p.t for a, p in zip(e.k[1:], e.a.params)):
                found.add('ptrcallconv')
            if wide_index(e.k[0], len(e.a.funcs)):
                found.add('tabwideindex')
        for k in e.k:
            expr(k, False)

    def decl(d):
        if wide_block_copy(d):
            found.add('blockwidecopy')
        if d.storage == 'block' and isinstance(d.init, E) and has_effect(d.init):
            found.add('blockinitsfx')
        if isinstance(d.init, E):
            if initializer_reinterprets(d.init, d.t):
                found.add('initinterpret')
            if is_int(d.t):
                stored(d.init, d)
                if not init_keeps_type(d.init, d.t):
                    found.add('inittype')
                    if d.storage == 'block' and d.t.bits == 16:
                        found.add('blockwordinit')
            expr(d.init, True)

    for b in all_blocks(prog):
        for d in b.decls:
            decl(d)
        for s in b.stmts:
            if const_jump(s):
                found.add('constjump')
            if nested_if_else(s):
                found.add('nestedifelse')
            if byte_arm(s):
                found.add('bytearm')
            if word_arm(s):
                found.add('wordarm')
            if s.op in ('for', 'decl') and s.a is not None:
                decl(s.a)
            for e in s.e:
                if e is not None:
                    expr(e, True)

    def returns(f, b):
        for s in b.stmts:
            if s.op == 'ret' and s.e and block_return(f.ret, s.e[0]):
                found.add('blockret')
            for sub in s.b:
                if sub is not None:
                    returns(f, sub)

    def arms(b, inside):
        """A `for` that declares its counter, anywhere inside another
        statement: the BUG-030 shape when an earlier sibling scope declares
        a local too."""
        for s in b.stmts:
            if inside and s.op == 'for' and s.a is not None:
                found.add('armfordecl')
            for sub in s.b:
                if sub is not None:
                    arms(sub, True)

    for f in prog.funcs:
        arms(f.body, False)
        if f.ret is not None and is_int(f.ret):
            returns(f, f.body)
    if hides_other_type(prog):
        found.add('shadowtype')
    return found & prog.off


# ------------------------------------------------------------------- repair

def mk_const(v, t):
    return E('const', a=t.wrap(v), t=t)


def simple_const(v, t):
    """A constant of type t worth v (the reducer's replacement value)."""
    ct = t if t.bits >= 16 else (I16 if t.signed else U16)
    return mk_const(v, ct)


def wrap_unsigned(node):
    """Rewrite a signed bin/un node in place as the same operation carried out
    in the unsigned type of its width, converted back to the signed type."""
    t = ty(node)
    u = UNSIGNED_OF[t]
    kids = [E('cast', [k], t=u) for k in node.k]
    if node.op == 'bin' and node.a in SHIFT:
        kids[1] = node.k[1]
    inner = E(node.op, kids, node.a, id=node.id)
    node.op, node.k, node.a, node.t = 'cast', [inner], None, t


def safe_divisor(node):
    b = node.k[1]
    masked = E('bin', [b, mk_const(63, I16)], '&')
    node.k[1] = E('bin', [masked, mk_const(1, I16)], '+')


def repair_node(node):
    """Make a tripped node defined. Returns False when it cannot."""
    op = node.op
    if op == 'bin':
        if node.a in DIV:
            if node.k[1].op == 'bin' and node.k[1].a == '+' and node.k[1].k[1].op == 'const':
                node.k[1] = mk_const(3, I16)
            else:
                safe_divisor(node)
            return True
        if node.a == '*' and not ty(node).signed:
            node.k[1] = E('bin', [node.k[1], mk_const(0x7f, I16)], '&')
            return True
        if node.a in ARITH or node.a == '<<':
            if not ty(node).signed:
                return False
            wrap_unsigned(node)
            return True
        return False
    if op == 'un' and node.a == '-':
        wrap_unsigned(node)
        return True
    if op == 'asg' and node.a != '=':
        lv, rhs = node.k
        value = E('bin', [clone(lv), rhs], node.a[:-1], id=node.id)
        if value.a in DIV:
            safe_divisor(value)
        elif value.a == '*' and not ty(value).signed:
            value.k[1] = E('bin', [value.k[1], mk_const(0x7f, I16)], '&')
        elif ty(value).signed and (value.a in ARITH or value.a == '<<'):
            wrap_unsigned(value)
        node.a, node.k = '=', [lv, value]
        return True
    if op == 'incdec':
        lv = node.k[0]
        t = ty(lv)
        u = UNSIGNED_OF[t]
        step = E('bin', [E('cast', [clone(lv)], t=u), mk_const(1, I16)],
                 '+' if node.a[0] == '++' else '-')
        node.op, node.a, node.k = 'asg', '=', [lv, E('cast', [step], t=t)]
        return True
    return False


def repair(prog, trips):
    """Repair every node whose id tripped. Returns the ids left unrepaired.
    A node that the repair of the one around it moved (a division whose
    divisor is another tripping division) is not reached in this pass; it is
    still in the program, and is repaired when it trips in the next check."""
    trips = set(trips)
    left = set(trips)
    for slot in expr_slots(prog):
        node = slot_get(slot)
        if node.id in trips and node.op != 'cast' and repair_node(node):
            left.discard(node.id)
    if left:
        failed = set()
        for slot in expr_slots(prog):
            node = slot_get(slot)
            if node.id in left and node.op != 'cast':
                failed.add(node.id)
        # only a tripping node that no slot holds, or that cannot be
        # repaired, makes the program unusable
        moved = {slot_get(slot).id for slot in expr_slots(prog)} & left
        left = {i for i in left if i not in moved or not repairable(prog, i)}
    return left


def repairable(prog, node_id):
    """repair_node can make the node with this id defined."""
    for slot in expr_slots(prog):
        node = slot_get(slot)
        if node.id == node_id and node.op != 'cast':
            return node.op in ('asg', 'incdec') or (node.op == 'un' and node.a == '-') \
                or (node.op == 'bin' and (node.a in DIV or (node.a == '*' and not ty(node).signed)
                                          or ((node.a in ARITH or node.a == '<<')
                                              and ty(node).signed)))
    return False


# ---------------------------------------------------------------- rendering

CHECK_PRELUDE = r'''
/* host-only checking layer: records operations that are undefined, or that
 * would differ with a 16-bit int. */
#include <stdlib.h>
static unsigned char ck_trip[%(nid)d + 1];
static void ck_hit(int id) { ck_trip[id] = 1; }
static void ck_report(void)
{
    int i, any = 0;
    for (i = 0; i <= %(nid)d; i++)
        if (ck_trip[i]) { fprintf(stderr, "%%sTRIP %%d", any ? " " : "", i); any = 1; }
    if (any) fprintf(stderr, "\n");
}
static int16_t ck_s16(int id, int32_t v) { if (v < -32768 || v > 32767) ck_hit(id); return (int16_t)v; }
static int32_t ck_s32(int id, int64_t v) { if (v < INT32_MIN || v > INT32_MAX) ck_hit(id); return (int32_t)v; }
static int ck_cnt(int id, int64_t n, int bits) { if (n < 0 || n >= bits) ck_hit(id); return (int)(n & (bits - 1)); }
static int32_t ck_div32(int id, int32_t a, int32_t b) { if (b == 0 || (a == INT32_MIN && b == -1)) { ck_hit(id); return a; } return a / b; }
static int32_t ck_mod32(int id, int32_t a, int32_t b) { if (b == 0 || (a == INT32_MIN && b == -1)) { ck_hit(id); return 0; } return a %% b; }
static uint32_t ck_udiv32(int id, uint32_t a, uint32_t b) { if (b == 0) { ck_hit(id); return a; } return a / b; }
static uint32_t ck_umod32(int id, uint32_t a, uint32_t b) { if (b == 0) { ck_hit(id); return 0; } return a %% b; }
static int16_t ck_div16(int id, int32_t a, int32_t b) { if (b == 0 || (a == -32768 && b == -1)) { ck_hit(id); return (int16_t)a; } return ck_s16(id, a / b); }
static int16_t ck_mod16(int id, int32_t a, int32_t b) { if (b == 0 || (a == -32768 && b == -1)) { ck_hit(id); return 0; } return ck_s16(id, a %% b); }
static uint16_t ck_udiv16(int id, uint16_t a, uint16_t b) { if (b == 0) { ck_hit(id); return a; } return (uint16_t)(a / b); }
static uint16_t ck_umod16(int id, uint16_t a, uint16_t b) { if (b == 0) { ck_hit(id); return 0; } return (uint16_t)(a %% b); }
static uint16_t ck_umul16(int id, uint16_t a, uint16_t b) { uint32_t p = (uint32_t)a * b; if (p > (uint32_t)INT32_MAX) ck_hit(id); return (uint16_t)p; }
static int32_t ck_shl32(int id, int32_t a, int n) { if (a < 0 || (n && (a >> (31 - n)) != 0)) ck_hit(id); return (int32_t)((uint32_t)a << n); }
static int16_t ck_shl16(int id, int32_t a, int n) { if (a < 0 || ((int64_t)a << n) > 32767) ck_hit(id); return (int16_t)((uint32_t)a << n); }
static int16_t ck_post16(int id, int16_t *p, int d) { int16_t v = *p; *p = ck_s16(id, (int32_t)v + d); return v; }
static int32_t ck_post32(int id, int32_t *p, int d) { int32_t v = *p; *p = ck_s32(id, (int64_t)v + d); return v; }
'''

HARNESS = r'''
static void hex4(uint16_t v)
{
    int8_t k;
    for (k = 12; k >= 0; k -= 4)
        putchar("0123456789abcdef"[(v >> k) & 15]);
}

static void show(uint16_t id, uint32_t v)
{
    hex4(id);
    putchar(' ');
    hex4((uint16_t)(v >> 16));
    hex4((uint16_t)v);
    putchar('\n');
}

static uint32_t ck;

static void mix(uint32_t v)
{
    ck = ((ck << 5) | (ck >> 27)) ^ v;
    ck = ck + (uint32_t)0x9e3779b1;
}
'''


FLOAT_CHECK_PRELUDE = r'''
/* float programs: a result must be finite and, unless zero, of moderate
 * magnitude, so neither compiler meets infinities, NaNs or subnormals; a
 * conversion to an integer type must be in range (C leaves it undefined). */
#include <math.h>
static float ck_f(int id, float v)
{
    if (!isfinite(v) || (v != 0.0f && (fabsf(v) < 1e-18f || fabsf(v) > 1e18f))) ck_hit(id);
    return v;
}
#define CK_F2I(name, type, lo, hi) \
    static type name(int id, float v) { if (!(v > lo && v < hi)) { ck_hit(id); return 0; } return (type)v; }
CK_F2I(ck_f2i8, int8_t, -129.0f, 128.0f)
CK_F2I(ck_f2u8, uint8_t, -1.0f, 256.0f)
CK_F2I(ck_f2i16, int16_t, -32769.0f, 32768.0f)
CK_F2I(ck_f2u16, uint16_t, -1.0f, 65536.0f)
CK_F2I(ck_f2i32, int32_t, -2147483904.0f, 2147483648.0f)
CK_F2I(ck_f2u32, uint32_t, -1.0f, 4294967296.0f)
static float ck_fpost(int id, float *p, float d) { float v = *p; *p = ck_f(id, v + d); return v; }
'''

FLOAT_HARNESS = r'''
static float fclamp(float x, float b) { return x > b ? b : (x < -b ? -b : x); }
/* a float is shown by its IEEE bits; -0 is shown as 0 */
static void showf(uint16_t id, float f)
{
    union { float f; uint32_t u; } u;
    u.f = (f == 0.0f) ? 0.0f : f;
    show(id, u.u);
}

static void mixf(float f)
{
    union { float f; uint32_t u; } u;
    u.f = (f == 0.0f) ? 0.0f : f;
    mix(u.u);
}
'''


def const_text(v, t):
    if t is F32:
        return float_text(v)
    if t is I16 or t.bits < 16:
        if t is not I16:
            return '((%s)%d)' % (t.cname, v)
        if v == -32768:
            return '(-32767 - 1)'
        return str(v) if v >= 0 else '(%d)' % v
    if t is U16:
        return '((uint16_t)%d)' % v if v < 32768 else '((uint16_t)0x%x)' % v
    if t is I32:
        if v == -(1 << 31):
            return '((int32_t)0x80000000)'
        return '((int32_t)%d)' % v
    if v >= 1 << 31:
        return '((uint32_t)0x%x)' % v
    return '((uint32_t)%d)' % v


def static_text(v, t):
    """A constant for a static initializer."""
    if t is F32:
        return float_text(v)
    if t.signed:
        if v == -(1 << 31):
            return '(-2147483647 - 1)'
        return str(v)
    return '0x%x' % v if v > 32767 else str(v)


def index_mask(n):
    """Largest 2^k - 1 that is < n (n >= 1)."""
    m = 1
    while m * 2 <= n:
        m *= 2
    return m - 1


ESCAPES = {0: '\\0', 7: '\\a', 8: '\\b', 9: '\\t', 10: '\\n', 11: '\\v', 12: '\\f',
           13: '\\r', 34: '\\"', 39: "\\'", 63: '\\?', 92: '\\\\'}


def string_text(data, key=0):
    """A string literal for the bytes in data. A byte that is not a plain
    character is an escape; the text is cut into adjacent literals after a
    hexadecimal escape, which would otherwise take in the digits after it,
    and now and then elsewhere."""
    out = ['"']
    for i, v in enumerate(data):
        if 32 <= v < 127 and v not in (34, 63, 92):
            out.append(chr(v))
        elif v in ESCAPES and v and (key + i) % 3:
            out.append(ESCAPES[v])
        elif (key + i) % 5 == 2:
            out.append('\\x%x" "' % v)
        else:
            out.append('\\%03o' % v)
        if (key + i) % 7 == 6 and i + 1 < len(data) and not out[-1].endswith('" "'):
            out.append('" "')
    text = ''.join(out)
    return text[:-2] if text.endswith(' "') else text + '"'


class Renderer:
    def __init__(self, checked=False, off=frozenset()):
        self.checked = checked
        self.off = off
        self.tnames = {}        # scalar type -> its typedef name

    def on(self, feature):
        return feature not in self.off

    @staticmethod
    def pick(e, n):
        """0..n-1, fixed by the node: which of several spellings it gets.
        A node made after generation, with no id, keeps the plain one."""
        return (e.id * 2654435761 >> 9) % n if e.id else -1

    # ---- expressions

    def cast(self, cname, e):
        """(cname)e. With `castsfx` off the value of an assignment or ++/--
        is passed through `+ 0` first, which changes nothing but keeps the
        cast off the assignment itself."""
        s = self.ex(e)
        if e.op in ('asg', 'incdec') and 'castsfx' in self.off and is_int(ty(e)):
            s = '(%s + 0)' % s
        return '((%s)%s)' % (cname, s)

    def index(self, e, n):
        """An index into n elements."""
        if e.op == 'const' and 0 <= e.a < n:
            return e.sp or str(e.a)
        if e.op == 'var' and e.a.rng is not None and e.a.rng < n and not self.checked:
            return e.a.name
        if e.op == 'var' and e.a.rng is not None and e.a.rng < n:
            return 'ck_idx(%s, %d)' % (e.a.name, n)
        return '%s & %d' % (self.ex(e), index_mask(n))

    def u16(self, e):
        return self.ex(e) if promote(ty(e)) is U16 else self.cast('uint16_t', e)

    def ex(self, e):
        return getattr(self, 'ex_' + e.op)(e)

    def ex_const(self, e):
        return e.sp or const_text(e.a, e.t)

    def ex_var(self, e):
        if self.on('ptrspell') and self.pick(e, 23) == 5 and 'register' not in e.a.quals:
            return '(*&%s)' % e.a.name
        return e.a.name

    def ex_idx(self, e):
        d = e.a
        if len(d.dims) == 1:
            way = self.pick(e, 8)
            index = self.index(e.k[0], d.dims[0])
            if way == 0 and self.on('revindex'):
                return '(%s)[%s]' % (index, d.name)
            if way == 1 and self.on('ptrspell'):
                return '(*(%s + (%s)))' % (d.name, index)
            if way == 2 and self.on('ptrspell'):
                return '(*((%s) + %s))' % (index, d.name)
            return '%s[%s]' % (d.name, index)
        return d.name + ''.join('[%s]' % self.index(i, n) for i, n in zip(e.k, d.dims))

    def ex_fld(self, e, raw=False):
        base = e.k[0]
        way = self.pick(e, 4) if self.on('ptrspell') else -1
        if base.op == 'deref' and base.k[0].op == 'var' and way != 0:
            s = '%s->%s' % (base.k[0].a.name, e.a.name)
        elif base.op == 'var' and way == 0:
            s = '(&%s)->%s' % (base.a.name, e.a.name)
        elif base.op == 'idx' and way == 0:
            s = '(&%s)->%s' % (self.ex(base), e.a.name)
        else:
            s = '%s.%s' % (self.ex(base), e.a.name)
        if e.a.dims:
            s += '[%s]' % self.index(e.k[1], e.a.dims[0])
        if e.a.bf and not raw and 'bfpromo' in self.off:
            # with `bfpromo` off a bit-field is read through a cast to the
            # type it promotes to, so nothing depends on dcc promoting it
            s = '((int16_t)%s)' % s
        return s

    def lv(self, e):
        """An lvalue: a bit-field is never read through a cast here."""
        return self.ex_fld(e, raw=True) if e.op == 'fld' else self.ex(e)

    def ex_deref(self, e):
        if e.k[0].op == 'var' and self.on('ptrspell') and self.pick(e, 5) == 0:
            return '%s[0]' % e.k[0].a.name
        return '(*%s)' % self.ex(e.k[0])

    def ex_pidx(self, e):
        index = self.index(e.k[0], e.a.valid)
        if self.on('revindex') and self.pick(e, 8) == 0:
            return '(%s)[%s]' % (index, e.a.name)
        # with `ptrwideoffset` off a 32-bit offset keeps the subscript form
        if 'ptrforms' not in self.off and offset_form(e) and not (
                'ptrwideoffset' in self.off and wide_index(e.k[0], e.a.valid)):
            return '(*(%s + (%s)))' % (e.a.name, index)
        return '%s[%s]' % (e.a.name, index)

    def ex_addr(self, e):
        d, need = e.a
        index = self.index(e.k[0], d.dims[0] - need + 1)
        if self.on('revindex') and self.pick(e, 6) == 0:
            return '(&(%s)[%s])' % (index, d.name)
        return '(&%s[%s])' % (d.name, index)

    def ex_aend(self, e):
        return '(%s + %d)' % (e.a.name, e.a.dims[0])

    def ex_addrof(self, e):
        return '(&%s)' % e.a.name

    def type_name(self, t, e):
        """t as a cast or `sizeof` operand: sometimes its typedef name."""
        if t in self.tnames and self.pick(e, 3) == 0:
            return self.tnames[t]
        return t.cname

    def ex_cast(self, e):
        return self.cast(self.type_name(e.t, e), e.k[0])

    def ex_sizeof(self, e):
        """sizeof an object or fixed-width type: `size_t` on both compilers,
        so only the U16 result casts of the enclosing operators are needed."""
        if not isinstance(e.a, Decl):
            return 'sizeof(%s)' % self.type_name(e.a, e)
        if self.on('sizeofexpr') and self.pick(e, 3) == 1:
            return '(sizeof %s)' % e.a.name
        return 'sizeof(%s)' % e.a.name

    def ex_clit(self, e):
        """The address of a compound literal. A scalar's initialiser is
        converted as if by assignment, like any other."""
        if isinstance(e.a, StructType):
            return '(&%s)' % self.ex(e.k[0])[1:-1]
        return '(&(%s){ %s })' % (e.a.cname, self.top(e.k[0]))

    def ex_slit(self, e):
        st, values = e.a
        return '((%s)%s)' % (st.cname, self.init(values, st, (), e.k))

    def ex_alit(self, e):
        t, n, values = e.a
        return '((%s[%d])%s)' % (t.cname, n, self.init(values, t, (n,)))

    def ex_str(self, e):
        text = string_text(e.a, e.id)
        index = self.index(e.k[0], len(e.a) + 1)
        if self.on('revindex') and self.pick(e, 4) == 0:
            return '((%s)[%s])' % (index, text)
        return '(%s[%s])' % (text, index)

    def ex_bytes(self, e):
        """One byte of a 16- or 32-bit object. Both targets are
        little-endian, and a character type may alias anything."""
        index = self.index(e.k[0], e.a.t.bits // 8)
        if self.pick(e, 3) == 0:
            return '(*((uint8_t *)&%s + (%s)))' % (e.a.name, index)
        return '(((uint8_t *)&%s)[%s])' % (e.a.name, index)

    def ex_un(self, e):
        a = self.ex(e.k[0])
        if e.a == '!':
            return '(!%s)' % a
        t = ty(e)
        if e.a == '-' and self.checked and t.signed:
            if t is I16:
                return 'ck_s16(%d, -%s)' % (e.id, a)
            return 'ck_s32(%d, -(int64_t)%s)' % (e.id, a)
        s = '(%s%s)' % (e.a, a)
        return '((uint16_t)%s)' % s if t is U16 else s

    def count(self, e, bits, node_id):
        if e.op == 'const' and 0 <= e.a < bits:
            s = e.sp or str(e.a)
        else:
            s = '(%s & %d)' % (self.ex(e), bits - 1)
        return 'ck_cnt(%d, %s, %d)' % (node_id, s, bits) if self.checked else s

    def ex_bin(self, e):
        op = e.a
        ka, kb = e.k
        ta, tb = ty(ka), ty(kb)
        if not is_int(ta):
            return '(%s %s %s)' % (self.ex(ka), op, self.ex(kb))
        if op in LOGIC:
            return '(%s %s %s)' % (self.ex(ka), op, self.ex(kb))
        if op in SHIFT:
            t = promote(ta)
            a, n = self.ex(ka), self.count(kb, t.bits, e.id)
            if op == '<<' and t.signed and self.checked:
                return 'ck_shl%d(%d, %s, %s)' % (t.bits, e.id, a, n)
            s = '(%s %s %s)' % (a, op, n)
            return '((uint16_t)%s)' % s if op == '<<' and t is U16 else s
        ct = common(ta, tb)
        if op in CMP:
            if ct is U16:
                return '(%s %s %s)' % (self.u16(ka), op, self.u16(kb))
            return '(%s %s %s)' % (self.ex(ka), op, self.ex(kb))
        if op in DIV:
            name = 'div' if op == '/' else 'mod'
            if ct is U16:
                a, b = self.u16(ka), self.u16(kb)
                if self.checked:
                    return 'ck_u%s16(%d, %s, %s)' % (name, e.id, a, b)
                return '(%s %s %s)' % (a, op, b)
            a, b = self.ex(ka), self.ex(kb)
            if self.checked:
                return 'ck_%s%s%d(%d, %s, %s)' % ('' if ct.signed else 'u', name, ct.bits,
                                                 e.id, a, b)
            return '(%s %s %s)' % (a, op, b)
        a, b = self.ex(ka), self.ex(kb)
        if self.checked and op in ARITH:
            if ct is I16:
                return 'ck_s16(%d, %s %s %s)' % (e.id, a, op, b)
            if ct is I32:
                return 'ck_s32(%d, (int64_t)(int32_t)%s %s (int64_t)(int32_t)%s)' % (
                    e.id, a, op, b)
            if ct is U16 and op == '*' and promote(ta) is U16 and promote(tb) is U16:
                return 'ck_umul16(%d, %s, %s)' % (e.id, a, b)
        s = '(%s %s %s)' % (a, op, b)
        return '((uint16_t)%s)' % s if ct is U16 else s

    def ex_cond(self, e):
        s = '(%s ? %s : %s)' % (self.ex(e.k[0]), self.ex(e.k[1]), self.ex(e.k[2]))
        t = ty(e)
        return '((uint16_t)%s)' % s if t is U16 else s

    def args(self, f, exprs):
        """The arguments of a call to f. A function defined old-style has no
        prototype to convert them, and `int` is not the same width on both
        compilers, so each is cast to the type of its parameter."""
        if not f.old:
            return [self.ex(k) for k in exprs]
        return [self.cast(p.t.cname, k) if is_int(p.t) else self.ex(k)
                for k, p in zip(exprs, f.params)]

    def ex_call(self, e):
        f = e.a
        args = self.args(f, e.k)
        if f.callback and self.pick(e, 3) == 0:
            return '%s_cb(%s)' % (f.name, ', '.join([f.name] + args))
        name = '(*%s_p)' % f.name if f.via_ptr and e.id % 2 else f.name
        return '%s(%s)' % (name, ', '.join(args))

    def ex_tcall(self, e):
        table = e.a
        slot = '%s[%s]' % (table.name, self.index(e.k[0], len(table.funcs)))
        if e.id % 2:
            slot = '(*%s)' % slot
        return '%s(%s)' % (slot, ', '.join(self.ex(k) for k in e.k[1:]))

    def ex_vcall(self, e):
        """vmix reads each argument with va_arg by the type it has after the
        default promotions, which is the same value on both compilers."""
        codes = ''.join(VARARG_CODE[promote(ty(k))] for k in e.k)
        return 'vmix("%s"%s)' % (codes, ''.join(', ' + self.ex(k) for k in e.k))

    def ex_comma(self, e):
        return '(%s, %s)' % (self.ex(e.k[0]), self.ex(e.k[1]))

    def ex_pdiff(self, e):
        """ptrdiff_t is 16 bits on dcc and 64 on the host; the difference of
        two pointers into one small array fits either."""
        return '((int16_t)(%s - %s))' % (self.ex(e.k[0]), self.ex(e.k[1]))

    def ex_asg(self, e):
        lv, rhs = e.k
        op = e.a
        left, right = self.lv(lv), self.ex(rhs)
        if op == '=':
            return '(%s = %s)' % (left, right)
        lt = ty(lv)
        if not is_int(lt):
            return '(%s %s %s)' % (left, op, right)
        bop = op[:-1]
        back = '' if is_bitfield(lv) else '(%s)' % lt.cname
        if bop in SHIFT:
            t = promote(lt)
            n = self.count(rhs, t.bits, e.id)
            if bop == '<<' and t.signed and self.checked:
                return '(%s = %sck_shl%d(%d, %s, %s))' % (left, back, t.bits, e.id, left, n)
            return '(%s %s %s)' % (left, op, n)
        ct = common(lt, ty(rhs))
        if bop in DIV:
            name = 'div' if bop == '/' else 'mod'
            if ct is U16:
                b = self.u16(rhs)
                if promote(lt) is not U16:
                    # the target is converted to unsigned for the operation;
                    # a compound assignment cannot spell that on the host
                    a = '((uint16_t)%s)' % left
                    if self.checked:
                        return '(%s = %sck_u%s16(%d, %s, %s))' % (left, back, name, e.id, a, b)
                    return '(%s = %s(%s %s %s))' % (left, back, a, bop, b)
                if self.checked:
                    return '(%s = %sck_u%s16(%d, %s, %s))' % (left, back, name, e.id, left, b)
                return '(%s %s %s)' % (left, op, b)
            if self.checked:
                return '(%s = %sck_%s%s%d(%d, %s, %s))' % (
                    left, back, '' if ct.signed else 'u', name, ct.bits, e.id, left, right)
            return '(%s %s %s)' % (left, op, right)
        if self.checked and bop in ARITH:
            if ct is I16:
                return '(%s = %sck_s16(%d, %s %s %s))' % (left, back, e.id, left, bop, right)
            if ct is I32:
                return '(%s = %sck_s32(%d, (int64_t)(int32_t)%s %s (int64_t)(int32_t)%s))' % (
                    left, back, e.id, left, bop, right)
            if ct is U16 and bop == '*' and promote(lt) is U16 and promote(ty(rhs)) is U16:
                return '(%s = %sck_umul16(%d, %s, %s))' % (left, back, e.id, left, right)
        return '(%s %s %s)' % (left, op, right)

    def ex_incdec(self, e):
        lv = e.k[0]
        op, prefix = e.a
        left = self.lv(lv)
        lt = ty(lv)
        if self.checked and is_int(lt) and lt in (I16, I32) and not is_bitfield(lv):
            d = 1 if op == '++' else -1
            if prefix:
                if lt is I16:
                    return '(%s = ck_s16(%d, %s + %d))' % (left, e.id, left, d)
                return '(%s = ck_s32(%d, (int64_t)%s + %d))' % (left, e.id, left, d)
            return 'ck_post%d(%d, &%s, %d)' % (lt.bits, e.id, left, d)
        return '(%s%s)' % (op, left) if prefix else '(%s%s)' % (left, op)

    # ---- statements

    def top(self, e):
        """An expression statement or controlling expression, unparenthesized.
        A comma expression keeps its parentheses: as an initializer it would
        otherwise start another declarator."""
        s = self.ex(e)
        if e.op == 'comma':
            return s
        if s.startswith('(') and s.endswith(')'):
            depth = 0
            for i, ch in enumerate(s):
                depth += ch == '('
                depth -= ch == ')'
                if depth == 0 and i < len(s) - 1:
                    return s
            return s[1:-1]
        return s

    def decl(self, d):
        if isinstance(d.t, PtrType):
            stars, to = '*', d.t.to
            while isinstance(to, PtrType):
                stars, to = stars + '*', to.to
            if d.form is not None:
                s = '%s %s%s' % (to.cname, d.name, d.form)
            elif d.cname:
                s = '%s %s' % (d.cname, d.name)     # a typedef of the pointer type
            else:
                s = '%s %s%s' % (to.cname, stars, d.name)
        elif d.vla is not None:
            s = '%s %s[%s]%s' % (d.cname, d.name, self.top(d.vla),
                                 ''.join('[%d]' % n for n in d.dims[1:]))
        elif d.tdims:
            s = '%s %s' % (d.cname, d.name)
        elif d.form is not None:
            s = '%s %s%s' % (d.cname, d.name, d.form)
        else:
            s = '%s %s%s' % (d.cname, d.name, ''.join('[%d]' % n for n in d.dims))
        # the checking layer takes the address of what it increments
        s = (d.quals.replace('register ', '') if self.checked else d.quals) + s
        if d.static:
            s = 'static ' + s
        if isinstance(d.init, E):
            s += ' = ' + self.top(d.init)
        elif d.init is not None:
            s += ' = ' + self.init(d.init, d.t, d.dims)
        return s

    def init(self, v, t, dims, holes=()):
        """A braced initialiser. holes: the expressions that Hole values
        stand for, in a compound literal."""
        if isinstance(v, Str):
            return string_text(v.data, len(v.data))
        if isinstance(v, Desig):
            parts = []
            for i, x, explicit in v.items:
                if dims:
                    text, name = self.init(x, t, dims[1:], holes), '[%d]' % i
                else:
                    f = t.fields[i]
                    text, name = self.init(x, f.t, f.dims, holes), '.' + f.name
                parts.append('%s = %s' % (name, text) if explicit else text)
            return '{ %s }' % ', '.join(parts)
        if dims:
            return '{ %s }' % ', '.join(self.init(x, t, dims[1:], holes) for x in v)
        if isinstance(t, StructType):
            groups = {first: (kind, end) for kind, first, end in t.groups}
            parts = []
            i = 0
            while i < len(v):
                if i in groups:
                    # an anonymous member has braces of its own; a union
                    # takes the value of its first member only
                    kind, end = groups[i]
                    inner = list(zip(v[i:end], t.fields[i:end]))[:1 if kind == 'union' else None]
                    parts.append('{ %s }' % ', '.join(
                        self.init(x, f.t, f.dims, holes) for x, f in inner))
                    i = end
                else:
                    f = t.fields[i]
                    parts.append(self.init(v[i], f.t, f.dims, holes))
                    i += 1
            return '{ %s }' % ', '.join(parts)
        if isinstance(v, Hole):
            return self.top(holes[v.i])
        return static_text(v, t)

    def block(self, b, out, ind):
        for d in b.decls:
            out.append('%s%s;' % (ind, self.decl(d)))
        for s in b.stmts:
            self.stmt(s, out, ind)

    def braced(self, b, out, ind, head, tail=''):
        out.append('%s%s {' % (ind, head))
        self.block(b, out, ind + '    ')
        out.append('%s}%s' % (ind, tail))

    def lone(self, b, key, way=0):
        """b is written without braces: one statement that is not an `if`
        (an `else` after it would bind to that one), a declaration or a
        label. key: the node whose id decides, the controlling expression."""
        return self.on('unbraced') and key is not None and self.pick(key, 3) == way \
            and not b.decls and len(b.stmts) == 1 \
            and b.stmts[0].op in ('expr', 'break', 'continue', 'ret')

    def body(self, b, out, ind, head, key, tail=''):
        """A loop body or `if` arm; true when it was written without braces."""
        if not self.lone(b, key):
            self.braced(b, out, ind, head, tail and ' ' + tail)
            return False
        out.append(ind + head)
        self.stmt(b.stmts[0], out, ind + '    ')
        if tail:
            out.append(ind + tail)
        return True

    def clause(self, e):
        """The first or third expression of a `for`: a comma operator
        needs no parentheses there."""
        if e is None:
            return ''
        s = self.top(e)
        return s[1:-1] if e.op == 'comma' else s

    def stmt(self, s, out, ind):
        op = s.op
        if op == 'expr':
            out.append('%s%s;' % (ind, self.top(s.e[0])))
        elif op == 'decl':
            out.append('%s%s;' % (ind, self.decl(s.a)))
        elif op == 'if':
            key = s.e[0]
            bare = self.body(s.b[0], out, ind, 'if (%s)' % self.top(key), key)
            other = s.b[1] if len(s.b) > 1 else None
            if other is not None:
                # after an arm without braces `else` starts its own line
                if bare:
                    out.append(ind + 'else')
                else:
                    out[-1] += ' else'
                chain = self.on('elseif') and not other.decls and len(other.stmts) == 1 \
                    and other.stmts[0].op == 'if' and self.pick(key, 3) != 0
                if chain:
                    rest = []
                    self.stmt(other.stmts[0], rest, ind)
                    out[-1] += ' ' + rest[0].lstrip()
                    out.extend(rest[1:])
                elif self.lone(other, key, 1):
                    self.stmt(other.stmts[0], out, ind + '    ')
                else:
                    out[-1] += ' {'
                    self.block(other, out, ind + '    ')
                    out.append(ind + '}')
        elif op == 'for':
            if s.a is not None:
                init = self.decl(s.a)
            else:
                init = self.clause(s.e[0])
            test = self.top(s.e[1]) if s.e[1] is not None else ''
            self.body(s.b[0], out, ind, 'for (%s; %s; %s)' % (init, test, self.clause(s.e[2])),
                      s.e[1])
        elif op == 'while':
            self.body(s.b[0], out, ind, 'while (%s)' % self.top(s.e[0]), s.e[0])
        elif op == 'do':
            self.body(s.b[0], out, ind, 'do', s.e[0], 'while (%s);' % self.top(s.e[0]))
        elif op == 'switch':
            out.append('%sswitch (%s) {' % (ind, self.top(s.e[0])))
            for (labels, has_break), body in zip(s.a, s.b):
                if labels is None:
                    out.append(ind + 'default:')
                else:
                    for v in labels:
                        out.append('%scase %s:' % (ind, getattr(v, 'name', None) or '%d' % v))
                self.block(body, out, ind + '    ')
                if has_break:
                    out.append(ind + '    break;')
            if out[-1].endswith(':'):
                # a label needs a statement after it before C23
                out.append(ind + '    ;')
            out.append(ind + '}')
        elif op in ('break', 'continue'):
            out.append('%s%s;' % (ind, op))
        elif op == 'ret':
            out.append('%sreturn%s;' % (ind, ' ' + self.top(s.e[0]) if s.e else ''))
        elif op == 'block':
            out.append(ind + '{')
            self.block(s.b[0], out, ind + '    ')
            out.append(ind + '}')
        elif op == 'goto':
            out.append('%sif (%s) goto %s;' % (ind, self.top(s.e[0]), s.a))
        elif op == 'label':
            out.append('%s:;' % s.a)
        else:
            raise ValueError(op)

    # ---- program

    def result(self, f):
        return 'void' if f.ret is None else f.rname or f.ret.cname

    def signature(self, f, define=False):
        """A prototype, or the head of the definition. A function defined
        old-style is declared with an empty parameter list."""
        head = '%s%s %s' % ('static ' if f.static else '', self.result(f), f.name)
        if not f.old:
            return '%s(%s)' % (head, ', '.join(self.decl(p) for p in f.params) or 'void')
        if not define:
            return head + '()'
        return '\n'.join(['%s(%s)' % (head, ', '.join(p.name for p in f.params))]
                         + ['    %s;' % self.decl(p) for p in f.params])

    def callback(self, f, out):
        """f_cb(f, …) calls f through its first parameter, declared as a
        pointer to a function or as a function, which is adjusted to one."""
        types = ', '.join(p.cname for p in f.params) or 'void'
        names = ['a%d' % i for i in range(len(f.params))]
        first = '%s (*fn)(%s)' % (self.result(f), types) if f.callback == 'ptr' \
            else '%s fn(%s)' % (self.result(f), types)
        params = ', '.join([first] + ['%s %s' % (p.cname, a) for p, a in zip(f.params, names)])
        out.append('static %s %s_cb(%s)' % (self.result(f), f.name, params))
        out.append('{')
        out.append('    return %s(%s);' % ('fn' if f.callback == 'ptr' else '(*fn)',
                                          ', '.join(names)))
        out.append('}')

    def state(self, prog, out):
        def longest(t, dims):
            n = max(dims, default=0)
            if isinstance(t, StructType):
                n = max([n] + [longest(f.t, f.dims) for f in t.fields])
            return n

        span = max([longest(g.t, g.dims) for g in prog.globals
                    if not isinstance(g.t, PtrType)], default=0)
        out.append('static uint32_t state(void)')
        out.append('{')
        out.append('    %s i, j;' % ('uint16_t' if span > 255 else 'uint8_t'))
        out.append('    ck = 0;')

        def leaf(text, t, dims, ind, var):
            if dims:
                out.append('%sfor (%s = 0; %s < %d; %s++)' % (ind, var, var, dims[0], var))
                leaf('%s[%s]' % (text, var), t, dims[1:], ind + '    ', 'j')
            elif isinstance(t, StructType):
                # A float program's union overlays one float; its integer
                # members would expose the sign of a zero, which mixf folds.
                fields = t.fields[:1] if t.union and prog.floats else t.fields
                out.append(ind + '{')
                for f in fields:
                    leaf('%s.%s' % (text, f.name), f.t, f.dims, ind + '    ', 'j')
                out.append(ind + '}')
            elif t is F32:
                out.append('%smixf(%s);' % (ind, text))
            else:
                out.append('%smix((uint32_t)%s);' % (ind, text))

        for g in prog.globals:
            if isinstance(g.t, PtrType):
                continue
            leaf(g.name, g.t, g.dims, '    ', 'i')
        out.append('    return ck;')
        out.append('}')

    def program(self, prog, title=''):
        out = ['/* generated by clang-oracle-fuzz.py%s */' % title,
               '#include <stdint.h>', '#include <stdio.h>']
        if prog.bools:
            out.append('#include <stdbool.h>')
        if 'varargs' not in prog.off:
            out.append('#include <stdarg.h>')
        if self.checked:
            out.append(CHECK_PRELUDE % {'nid': prog.nid})
            out.append('#define ck_idx(v, n) ((v) < 0 || (v) >= (n) ? (abort(), 0) : (v))')
            if prog.floats:
                out.append(FLOAT_CHECK_PRELUDE)
        out.append('')
        self.tnames = {t: name for t, name, _, _ in prog.typedefs if is_scalar(t)}
        for name, text in prog.macros:
            out.append('#define %s %s' % (name, text))
        if prog.enums:
            # a comma after the last enumerator is C99
            out.append('enum { %s%s };' % (', '.join(
                '%s = %s' % (name, const_text(v, I16)) for name, v in prog.enums),
                ',' if len(prog.enums) % 2 else ''))
        out.extend(text for _, _, text, late in prog.typedefs if not late)
        for st in prog.structs:
            out.append('%s {' % st.cname)
            groups = {first: (kind, end) for kind, first, end in st.groups}
            ind = '    '
            for i, f in enumerate(st.fields):
                if i in groups:
                    out.append('    %s {' % groups[i][0])
                    ind = '        '
                dims = ''.join('[%d]' % n for n in f.dims)
                bits = ' : %d' % f.bf if f.bf else ''
                out.append('%s%s %s%s%s;' % (ind, f.t.cname, f.name, dims, bits))
                if any(end == i + 1 for _, end in groups.values()):
                    out.append('    };')
                    ind = '    '
            out.append('};')
        out.extend(text for _, _, text, late in prog.typedefs if late)
        out.append('')
        for g in prog.globals:
            out.append('%s;' % self.decl(g))
        out.append(HARNESS)
        if 'varargs' not in prog.off:
            out.append(VARARG_HARNESS)
        if prog.floats:
            out.append(FLOAT_HARNESS)
        self.state(prog, out)
        out.append('')
        for f in prog.funcs:
            if f.kind in ('rec', 'tab') or f.via_ptr or f.old:
                out.append(self.signature(f) + ';')
        for f in prog.funcs:
            if f.via_ptr:
                ret = 'void' if f.ret is None else f.ret.cname
                params = ', '.join(p.cname for p in f.params) or 'void'
                out.append('static %s (*%s_p)(%s) = %s;' % (ret, f.name, params, f.name))
        for table in prog.tables:
            members = ', '.join(f.name for f in table.funcs)
            if table.typedef:
                out.append('static F_%s %s[%d] = { %s };' % (
                    table.name, table.name, len(table.funcs), members))
                continue
            out.append('static %s (*%s[%d])(%s) = { %s };' % (
                table.ret.cname, table.name, len(table.funcs),
                ', '.join(p.cname for p in table.params) or 'void', members))
        for f in prog.funcs:
            out.append('')
            out.append(self.signature(f, define=True))
            out.append('{')
            self.block(f.body, out, '    ')
            out.append('}')
            if f.callback:
                out.append('')
                self.callback(f, out)
        out.append('')
        out.append('int main(void)')
        out.append('{')
        n = 0
        for f in prog.tests:
            for args in f.inputs:
                n += 1
                call = '%s(%s)' % (f.name, ', '.join(self.args(f, args)))
                if is_int(f.ret):
                    out.append('    show(%d, (uint32_t)%s);' % (n, call))
                elif f.ret is F32:
                    out.append('    showf(%d, %s);' % (n, call))
                else:
                    out.append('    %s;' % call)
                out.append('    show(%d, state());' % (n + 0x4000))
        if self.checked:
            out.append('    ck_report();')
        out.append('    return 0;')
        out.append('}')
        return '\n'.join(out) + '\n'


# A variadic argument is read back as the type it has after the default
# argument promotions. int and unsigned are spelled here, as nowhere else: a
# promoted int8_t, uint8_t or int16_t is an int, and a uint16_t is an unsigned
# int on dcc and an int on the host, whose value an unsigned read keeps.
VARARG_CODE = {I16: 'i', U16: 'u', I32: 'l', U32: 'L'}

VARARG_HARNESS = r'''
static uint32_t vtail(const char *fmt, va_list ap)
{
    uint32_t h = 7;

    while (*fmt) {
        switch (*fmt++) {
        case 'i': h = h * 31u + (uint32_t)(int32_t)va_arg(ap, int); break;
        case 'u': h = h * 31u + (uint32_t)va_arg(ap, unsigned int); break;
        case 'l': h = h * 31u + (uint32_t)va_arg(ap, int32_t); break;
        default:  h = h * 31u + va_arg(ap, uint32_t); break;
        }
    }
    return h;
}

static uint32_t vmix(const char *fmt, ...)
{
    va_list ap;
    uint32_t h;

    va_start(ap, fmt);
    h = vtail(fmt, ap);
    va_end(ap);
    return h;
}
'''

# ------------------------------------------------------ extended constructs

class Str:
    """An array or pointer initialiser that is a string literal."""
    __slots__ = ('data',)

    def __init__(self, data):
        self.data = tuple(data)


class Hole:
    """In a compound literal's values: the i-th expression of the node."""
    __slots__ = ('i',)

    def __init__(self, i):
        self.i = i


class Desig:
    """A designated initialiser list: [(index, value, explicit)] in source
    order. index is an element or member number; an entry that is not
    explicit follows the one before it and is written without a designator.
    What the list leaves out is zero."""
    __slots__ = ('items',)

    def __init__(self, items):
        self.items = list(items)


class Label(int):
    """A case label written as an enumeration or character constant."""

    def __new__(cls, value, name):
        self = int.__new__(cls, value)
        self.name = name
        return self

    def __deepcopy__(self, memo):
        return self

    def __copy__(self):
        return self


def nodes(e):
    """e and every expression under it."""
    stack = [e]
    while stack:
        e = stack.pop()
        yield e
        stack.extend(e.k)


def program_decls(prog):
    """[(declaration, its function or None)] for every object, in order."""
    out = [(g, None) for g in prog.globals]
    for f in prog.funcs:
        out += [(d, f) for d in f.params]
        stack = [f.body]
        while stack:
            b = stack.pop()
            out += [(d, f) for d in b.decls]
            for s in b.stmts:
                if s.op in ('for', 'decl') and s.a is not None:
                    out.append((s.a, f))
            stack.extend(sub for s in reversed(b.stmts) for sub in reversed(s.b)
                         if sub is not None)
    return out


def union_rest(t):
    """The members of struct t that share an anonymous union with an
    earlier member: an initialiser gives only the first a value."""
    return {i for kind, first, end in t.groups if kind == 'union'
            for i in range(first + 1, end)}


def designated(v, t, dims, rng, depth=0):
    """Initialiser v of an object of type t with some of its lists turned
    into designated ones: out of order, with entries left out (so zero), or
    with one far past the values of a partly initialised array."""
    if not isinstance(v, list) or not v:
        return v
    if dims:
        items = [designated(x, t, dims[1:], rng, depth + 1) for x in v]
        skip = grouped = ()
    elif isinstance(t, StructType):
        items = [designated(x, f.t, f.dims, rng, depth + 1) for x, f in zip(v, t.fields)]
        skip = union_rest(t)
        # without a designator the next initialiser is for the anonymous
        # member as a whole, not for the member inside it
        grouped = {i for _, first, end in t.groups for i in range(first, end)}
    else:
        return v
    if rng.random() >= (0.45 if depth == 0 else 0.25):
        return items
    order = [i for i in range(len(items)) if i not in skip]
    if rng.random() < 0.5:
        rng.shuffle(order)
    order = [i for i in order if rng.random() < 0.8] or order[:1]
    out = []
    for at, i in enumerate(order):
        # an entry right after its predecessor may drop the designator
        follows = ((at == 0 and i == 0) or (at > 0 and order[at - 1] == i - 1)) \
            and i not in grouped
        out.append((i, items[i], not (follows and rng.random() < 0.3)))
    if dims and len(v) < dims[0] and rng.random() < 0.5:
        out.append((dims[0] - 1, items[0], True))
    return Desig(out)


def designate(prog, rng):
    for d, _ in program_decls(prog):
        if isinstance(d.init, list) and not isinstance(d.t, PtrType):
            d.init = designated(d.init, d.t, d.dims, rng)


def literal_spelling(v, rng, high=True):
    """Another way to write the `int` constant v, or None: a character
    constant, or hexadecimal or octal. high: char is signed, so a negative
    value may be a character constant with the top bit set, `'\\377'` for -1."""
    forms = []
    if 32 <= v < 127 and v not in (39, 63, 92):
        forms += ["'%s'" % chr(v)] * 3
    if v in ESCAPES:
        forms += ["'%s'" % ESCAPES[v]] * 3
    if -128 <= v < 0 and high:
        forms += ["'\\%03o'" % (v & 255), "'\\x%x'" % (v & 255)]
    if 0 <= v < 128:
        forms += ["'\\%o'" % v, "'\\x%x'" % v]
    if v >= 0:
        forms += ['0x%x' % v, '0X%X' % v, '0%o' % v]
    return rng.choice(forms) if forms else None


def name_constants(prog, rng):
    """Spell some constants as enumeration constants, object-like macros,
    or character, hexadecimal and octal constants. An enumeration constant
    and a character constant are `int`s, as the literal they stand for is."""
    on = lambda feature: feature not in prog.off
    enums, macros = {}, {}

    def enum(v):
        if v not in enums:
            enums[v] = 'E%d' % len(enums)
            prog.enums.append((enums[v], v))
        return enums[v]

    for slot in expr_slots(prog):
        e = slot_get(slot)
        if e.op != 'const' or e.sp is not None:
            continue
        x = rng.random()
        if e.t is I16 and x < 0.08:
            if on('enumconst'):
                e.sp = enum(e.a)
        elif e.t is I16 and x < 0.22:
            if on('charlit'):
                e.sp = literal_spelling(e.a, rng, on('charhigh'))
        elif x < 0.28 and on('macro'):
            text = const_text(e.a, e.t)
            if text not in macros:
                macros[text] = 'K%d' % len(macros)
                prog.macros.append((macros[text], text))
            e.sp = macros[text]
    for b in all_blocks(prog):
        for s in b.stmts:
            if s.op != 'switch':
                continue
            cases = []
            for labels, has_break in s.a:
                if labels is not None:
                    named = []
                    for v in labels:
                        x = rng.random()
                        if not -32768 <= v <= 32767 or isinstance(v, Label):
                            pass
                        elif x < 0.2 and on('enumconst'):
                            v = Label(v, enum(v))
                        elif x < 0.35 and on('charlit'):
                            text = literal_spelling(v, rng, on('charhigh'))
                            v = Label(v, text) if text else v
                        named.append(v)
                    labels = named
                cases.append((labels, has_break))
            s.a = cases


def lvalue_root(e):
    """The declaration an lvalue expression stores to, or through."""
    while e.op in ('fld', 'deref', 'incdec', 'asg', 'cast'):
        e = e.k[0]
    return e.a if e.op in ('var', 'idx', 'pidx', 'bytes') else None


def qualify(prog, rng):
    """Storage classes and qualifiers that change no value: `register` (a
    hint to dcc's allocator) on objects whose address is never taken, `auto`,
    `const` on initialised objects that are never stored to or pointed at,
    and `volatile` on scalars."""
    on = lambda feature: feature not in prog.off
    written, taken = set(), set()
    roots = [slot_get(slot) for slot in expr_slots(prog)]
    for g in prog.globals:
        if isinstance(g.init, E):
            roots.extend(nodes(g.init))
    for f in prog.funcs:
        for args in f.inputs:
            for a in args:
                roots.extend(nodes(a))
    for e in roots:
        if e.op in ('asg', 'incdec'):
            written.add(lvalue_root(e.k[0]))
        elif e.op == 'addr':
            taken.add(e.a[0])
        elif e.op in ('aend', 'addrof', 'bytes'):
            taken.add(e.a)
    for d, f in program_decls(prog):
        x, y, z = rng.random(), rng.random(), rng.random()
        if d.quals or d.ro:
            continue
        pointer = isinstance(d.t, PtrType)
        scalar = is_scalar(d.t) and not d.dims
        free = d not in taken and not d.addr_taken
        local = f is not None and not d.static
        quals = ''
        if on('register') and local and free and (scalar or pointer) and x < 0.2:
            quals = 'register '
        elif on('register') and local and d.storage != 'param' and 0.2 <= x < 0.24:
            quals = 'auto '
        if on('const') and not pointer and d.vla is None and free and d not in written \
                and (d.init is not None or d.storage == 'param') and y < 0.4:
            quals += 'const '
        elif on('volatile') and scalar and d not in taken and z < 0.06:
            quals += 'volatile '
        d.quals = quals


def typedef_pass(prog, rng):
    """Declare some objects, results and tables through typedef names."""
    seen = {}

    def named(key, name, text, late):
        if key not in seen:
            seen[key] = name
            prog.typedefs.append((key if not isinstance(key, tuple) else None, name, text, late))
        return seen[key]

    def plain(t):
        late = isinstance(t, StructType)
        return named(t, 'T_' + t.name, 'typedef %s T_%s;' % (t.cname, t.name), late)

    def pointer(to):
        return named(('p', to), 'P_' + to.name, 'typedef %s *P_%s;' % (to.cname, to.name),
                     isinstance(to, StructType))

    def array(t, n):
        name = 'A_%s_%d' % (t.name, n)
        return named(('a', t, n), name, 'typedef %s %s[%d];' % (t.cname, name, n), False)

    for d, _ in program_decls(prog):
        x, y = rng.random(), rng.random()
        if x >= 0.25:
            continue
        t = d.t
        if isinstance(t, PtrType):
            if d.form is None and d.cname is None and not isinstance(t.to, PtrType):
                d.cname = pointer(t.to)
        elif isinstance(t, StructType):
            d.cname = plain(t)
        elif len(d.dims) == 1 and d.vla is None and d.form is None and y < 0.4:
            d.cname, d.tdims = array(t, d.dims[0]), True
        elif is_scalar(t):
            d.cname = plain(t)
    for f in prog.funcs:
        if f.ret is not None and rng.random() < 0.2:
            f.rname = plain(f.ret)
    for table in prog.tables:
        if rng.random() < 0.5:
            table.typedef = True
            prog.typedefs.append((None, 'F_' + table.name, 'typedef %s (*F_%s)(%s);' % (
                table.ret.cname, table.name,
                ', '.join(q.cname for q in table.params) or 'void'), False))


def body_inner(body):
    """The declarations of loop body `body`, and its statements after the
    first, moved to a block of their own."""
    inner = Block()
    inner.decls, body.decls = body.decls, []
    inner.stmts = body.stmts[1:]
    return inner


def finish(prog, rng):
    """The passes over a finished program that only change how it is
    written. Each draws random numbers only when its feature is on."""
    on = lambda feature: feature not in prog.off
    if on('designated'):
        designate(prog, rng)
    if on('enumconst') or on('macro') or on('charlit'):
        name_constants(prog, rng)
    if on('register') or on('const') or on('volatile'):
        qualify(prog, rng)
    if on('typedef'):
        typedef_pass(prog, rng)


# --------------------------------------------------------------- generation

POOL = [0, 1, 2, 3, 5, 7, 8, 15, 16, 31, 63, 100, 127, 128, 129, 255, 256, 257, 1000,
        0x7ffe, 0x7fff, 0x8000, 0x8001, 0xfffe, 0xffff, 0x10000, 0x10001, 0x12345,
        0x7fffffff, 0x80000000, 0x80000001, 0xfffffffe, 0xffffffff, 0x00ff00ff,
        0xdeadbeef, 0x55aa, 0xaa55, -1, -2, -3, -100, -128, -129, -32768, -32769]


class Ctx:
    def __init__(self, fn, pure):
        self.fn = fn
        self.pure = pure
        self.ints, self.arrs, self.sarrs, self.svars = [], [], [], []
        self.ptrs, self.sptrs, self.walk = [], [], []
        self.pptrs = []         # pointers to pointers
        self.counters = []
        self.prot = set()
        self.used, self.banned = set(), set()
        self.loop = 0
        self.in_if = 0
        self.arm = 0
        self.nosfx = 0
        self.names = 0
        self.labels = 0
        self.vla = 0            # inside the scope of this many VLAs
        self.nodecl = False     # directly under a case label: no declaration
        self.exit = None        # label after the outermost loop, once jumped to
        self.lit = 0            # inside a compound literal's initialiser

    def mark(self):
        return [len(x) for x in (self.ints, self.arrs, self.sarrs, self.svars, self.ptrs,
                                 self.sptrs, self.walk, self.counters, self.pptrs)]

    def release(self, mark):
        for lst, n in zip((self.ints, self.arrs, self.sarrs, self.svars, self.ptrs,
                           self.sptrs, self.walk, self.counters, self.pptrs), mark):
            del lst[n:]

    def can_write(self, d):
        """Whether d (or, for a pointer, what it points at) may be stored to."""
        if d.ro:
            return False
        if isinstance(d.t, PtrType):
            return d.tgt_local or not self.pure
        if d in self.prot or d in self.banned:
            return False
        return d.storage != 'global' or not self.pure

    def name(self, prefix):
        self.names += 1
        return '%s%d' % (prefix, self.names)

    def fresh(self):
        self.used, self.banned = set(), set()


FEATURES = frozenset((
    'bitfield', 'nested', 'arrfield', 'struct', 'structval', 'ptr', 'arr2d', 'localarr',
    'if', 'for', 'while', 'do', 'switch', 'block', 'call', 'scopy', 'walk', 'brk', 'ret',
    'goto', 'c99for', 'blockdecl', 'static', 'varbound',
    'logic', 'un', 'cast', 'cond', 'shift', 'div', 'pcall', 'sfx', 'fnptr', 'rec',
    'cassign', 'incdec', 'i8', 'i32', 'sizeof', 'union', 'comma', 'pdiff', 'varargs',
    # objects past the Z80's 8-bit displacements and index range, loops that
    # step by more than one, impure calls inside expressions, further pointer
    # forms, tables of function pointers, wide switches and backward gotos
    'bigobj', 'stride', 'xcall', 'ptrforms', 'fntab', 'wideswitch', 'backgoto',
    # nested-block locals that hide an outer name, or have no initialiser
    'shadow', 'noinit',
    # C89 forms the first generator left out, and the C99 and C11 additions
    # dcc documents; see EXTENDED below
    'bool', 'vla', 'vla2d', 'vlaswitch', 'oldstyle', 'register', 'const', 'volatile',
    'typedef', 'enumconst', 'macro', 'charlit', 'clit', 'clitarr', 'gclit', 'gclitscalar',
    'designated', 'anon', 'revindex', 'ptrspell', 'sizeofexpr', 'uplus', 'unbraced',
    'elseif', 'forever', 'forcomma', 'gotoout', 'mixeddecl', 'string', 'bytes',
    'callback', 'arrparam', 'charhigh',
    # forms that hit a logged dcc defect; see KNOWN_BUGS
    'widecassign', 'bytevarshl', 'castsfx', 'widepostinc', 'structbytecasg', 'negnotconst',
    'bfdivasg', 'bfdivrhs', 'bfcondcall', 'wideidxincdec', 'logicinit', 'logicbyteinit', 'blockwidediv', 'ptrcallconv',
    'blockwideneg', 'nestedwideless', 'bfpromo', 'widelocalinc', 'inittype',
    'selfand', 'widecasgbf', 'widehelperparam', 'postincvalue', 'duplabel', 'crosstypeasg', 'wideincadd',
    'constjump', 'blockret', 'selfoperand', 'nestedifelse', 'bytesarcount', 'bytearm',
    'armfordecl', 'blockwidecopy', 'constdivzero', 'peepsum',
    'loopcallarg', 'loopcopy', 'wordarm', 'peepbyteself', 'blockwordinit', 'blockcassign',
    'initinterpret', 'bfunsignedshift', 'tabwideindex', 'ptrwideoffset', 'blockinitsfx',
    'shadowtype',
    # objects and pointers declared in nested blocks, where dcc cannot type
    # them until the block has been replayed, and pointers stepped inside an
    # expression
    'blockptr', 'ptrstep'))

# What each later construct adds. All are on by default; `--off extended`
# leaves every one of them out, and the programs are then the ones the seeds
# named before these were added.
EXTENDED = {
    'bool': '`_Bool` and `bool` globals, locals, parameters, results, members and casts',
    'vla': 'variable-length arrays in nested blocks, their `sizeof`, and leaving their scope',
    'vla2d': 'a VLA with a variable outer and a constant inner dimension',
    'vlaswitch': 'a `switch` inside the scope of a VLA',
    'oldstyle': 'old-style function definitions and declarations without a prototype',
    'register': '`register` locals and parameters, and `auto`',
    'const': '`const` on objects that are never stored to',
    'volatile': '`volatile` scalars',
    'typedef': 'typedef names for scalars, structs, pointers, arrays and function pointers',
    'enumconst': 'enumeration constants as operands and case labels',
    'macro': 'object-like macros as constants',
    'charlit': 'character constants with escapes, and hexadecimal and octal constants',
    'charhigh': "character constants with the top bit set, such as '\\377': char is "
                'signed, so they are negative',
    'clit': 'block-scope compound literals: `&(T){ e }`, `(struct S){ … }` and its members',
    'clitarr': 'array compound literals, `(T[n]){ … }`',
    'gclit': 'a file-scope pointer initialised with `&(struct S){ … }`',
    'gclitscalar': 'a file-scope pointer initialised with `&(T){ k }`',
    'designated': 'designated initialisers for arrays, structs and unions',
    'anon': 'anonymous struct and union members',
    'revindex': 'subscripts written `i[a]`',
    'ptrspell': '`*(a + i)`, `(*p).m`, `(&s)->m`, `p[0]` and `*&x` spellings',
    'sizeofexpr': '`sizeof x` without parentheses',
    'uplus': 'unary plus',
    'unbraced': 'single statements without braces as loop bodies and `if` arms',
    'elseif': '`else if` chains',
    'forever': '`for (;;)` and `while (1)` loops left by `break`',
    'forcomma': '`for` loops with two counters joined by comma operators',
    'gotoout': '`goto` out of nested loops, switches and blocks',
    'mixeddecl': 'declarations after statements',
    'string': 'string literals: indexed, as array initialisers, and through pointers',
    'bytes': 'the bytes of a wider object through a cast pointer',
    'callback': 'functions passed as arguments and called through the parameter',
    'arrparam': 'pointer parameters declared as arrays, `a[]`, `a[4]`, `a[static 4]`',
    'blockptr': 'arrays, structs, pointers into them, pointers to those pointers and '
                'struct pointers declared in nested blocks',
    'ptrstep': 'a block pointer stepped inside an expression: `*++q`, `*q++`, `*(q += n)`, '
               '`*++*qq`, and the value of a store through it',
}

# The ones that only change how a program is written, which the float
# generator applies to its programs as well.
SHARED = frozenset(('register', 'const', 'volatile', 'typedef', 'enumconst', 'macro',
                    'charlit', 'charhigh', 'designated', 'revindex', 'ptrspell', 'sizeofexpr',
                    'unbraced', 'elseif'))

# Features switched off by `--off known`, with the entry in compiler-bugs.md
# that each one would otherwise keep rediscovering. Remove a feature from this
# table when its bug is fixed.
KNOWN_BUGS = {}

# The same for a defect only one compiler mode has: `--off known` leaves the
# feature out when that configuration is among those tested, so the other
# configurations keep the form otherwise.
MODE_BUGS = {}


class Gen:
    def __init__(self, seed, tests=6, size=10, depth=3, off=frozenset()):
        self.rng = random.Random(seed)
        self.prog = Program(seed, off)
        self.n_tests, self.size, self.depth = tests, size, depth
        self.off = frozenset(off)
        self.pure_fns, self.impure_fns, self.struct_fns = [], [], []
        self.tables = []

    def on(self, feature):
        return feature not in self.off

    # ---- small helpers

    def mk(self, op, k=(), a=None, t=None):
        if op in ('bin', 'cond', 'asg'):
            k = self.host_sized(op, k, a)
        if op == 'bin' and not self.on('bfunsignedshift') \
                and unsigned_bitfield_shift(E(op, k, a, t)):
            # Logical shift as unsigned long division by a power of two.
            count = self.mk('bin', [k[1], mk_const(15, U16)], '&')
            divisor = self.mk('bin', [mk_const(1, U32), count], '<<')
            quotient = self.mk('bin', [self.mk('cast', [k[0]], t=U32), divisor], '/')
            return self.mk('cast', [quotient], t=U16)
        if op == 'bin' and not self.on('wideincadd') and wide_increment_add(a, k):
            # Subtraction retains the update without using the faulty direct add.
            a = '-'
        if op in ('bin', 'asg') and not self.on('peepbyteself') and peep_byte_self(a, k):
            self.prog.nid += 1
            k = [k[0], E('const', (), 1, I16, self.prog.nid)]
        if op == 'bin' and not self.on('selfoperand') and same_variable(k[0], k[1]):
            # one variable is never both operands of an operator
            self.prog.nid += 1
            k = [k[0], E('const', (), 1, I16, self.prog.nid)]
        if op == 'bin' and a in DIV and not self.on('constdivzero') \
                and k[1].op == 'const' and k[1].a == 0 and is_constant(k[0]):
            # the checking layer only repairs a division that runs
            self.prog.nid += 1
            k = [k[0], E('const', (), 1, I16, self.prog.nid)]
        if op == 'call' and not self.on('loopcallarg'):
            k = [self.mk('bin', [x, self.small(1, 1)], '^') if x.op == 'var'
                 and x.a.storage != 'global' and is_int(x.a.t) and x.a.t.bits == 32 else x
                 for x in k]
        self.prog.nid += 1
        return E(op, k, a, t, self.prog.nid)

    def host_sized(self, op, k, a):
        """A bare `sizeof` next to a 32-bit operand is cast to `uint16_t`:
        dcc converts it to `long` while the host keeps 64-bit `size_t`, which
        would compare, divide and shift differently. Next to 16-bit operands
        the bare form is kept so dcc's unsigned `size_t` typing is exercised."""
        if op == 'bin' and (a in LOGIC or a in SHIFT):
            return k
        operands = list(k[1:]) if op == 'cond' else list(k)
        if not all(is_int(ty(x)) for x in operands):
            return k
        if len(operands) == 2 and any(host_size_t(x) for x in operands) \
                and any(promote(ty(x)).bits == 32 for x in operands):
            k = [E('cast', [x], t=U16) if host_size_t(x) else x for x in k]
        return k

    def pick(self, weighted):
        total = sum(w for _, w in weighted)
        x = self.rng.random() * total
        for item, w in weighted:
            x -= w
            if x < 0:
                return item
        return weighted[-1][0]

    def int_type(self):
        return self.pick([(I8, 3 if self.on('i8') else 0), (U8, 4 if self.on('i8') else 0),
                          (I16, 5), (U16, 5), (I32, 5 if self.on('i32') else 0),
                          (U32, 4 if self.on('i32') else 0)])

    def obj_type(self):
        """The type of a new object, parameter or result: sometimes `_Bool`."""
        if self.on('bool') and self.rng.random() < 0.12:
            self.prog.bools = True
            return BOOL
        return self.int_type()

    def value(self, t):
        r = self.rng
        if t is BOOL:
            # any nonzero initialiser must be stored as 1
            return r.choice((0, 0, 1, 1, 2, 255, 256, 0x4000, -1))
        if r.random() < 0.7:
            return t.wrap(r.choice(POOL))
        return t.wrap(r.getrandbits(32) if r.random() < 0.5 else r.randint(-300, 300))

    def const(self, t=None):
        if t is None:
            t = self.pick([(I16, 8), (U16, 3), (I32, 5 if self.on('i32') else 0),
                           (U32, 4 if self.on('i32') else 0)])
        if t.bits < 16:
            t = I16 if t.signed else U16
            return self.mk('const', a=self.rng.randint(0, 127), t=t)
        return self.mk('const', a=self.value(t), t=t)

    def small(self, lo, hi):
        return self.mk('const', a=self.rng.randint(lo, hi), t=I16)

    def spelled(self, t):
        return self.rng.choice(t.cnames)

    # ---- program skeleton

    def gen_structs(self):
        r = self.rng
        for n in range(2):
            fields = []
            for i in range(r.randint(3, 6)):
                name = 'm%d' % i
                kind = r.random()
                if kind < 0.2 and self.on('bitfield'):
                    t = r.choice((I16, U16))
                    width = r.randint(2 if t.signed else 1, 15)
                    fields.append(Field(name, t, bf=width))
                elif kind < 0.35 and self.on('arrfield'):
                    fields.append(Field(name, self.int_type(), dims=(r.choice((2, 4)),)))
                elif kind < 0.45 and n == 1 and self.on('nested'):
                    fields.append(Field(name, self.prog.structs[0]))
                else:
                    fields.append(Field(name, self.obj_type()))
            self.prog.structs.append(StructType('S%d' % n, fields))
            if self.on('anon') and r.random() < 0.5:
                self.anon_group(self.prog.structs[-1])
        if self.on('union'):
            # Members of different widths overlay each other; both targets
            # are little-endian, so a read of another member than the last
            # one stored sees the same bytes.
            fields = []
            for i in range(r.randint(2, 4)):
                if r.random() < 0.3:
                    fields.append(Field('m%d' % i, r.choice((U8, I8, I16)), dims=(r.choice((2, 4)),)))
                else:
                    fields.append(Field('m%d' % i, self.int_type()))
            self.prog.structs.append(StructType('U0', fields, union=True))
        if self.on('bigobj') and self.on('struct') and self.on('arrfield'):
            # The leading array puts every later member past a signed 8-bit
            # displacement from the start of the object.
            fields = [Field('m0', U8 if self.on('i8') else U16, dims=(r.choice((130, 200)),))]
            for i in range(1, r.randint(3, 5)):
                if r.random() < 0.3:
                    fields.append(Field('m%d' % i, self.int_type(), dims=(r.choice((4, 24)),)))
                else:
                    fields.append(Field('m%d' % i, self.int_type()))
            self.prog.structs.append(StructType('S2', fields))

    def anon_group(self, st):
        """Put two or three neighbouring members of st in an anonymous
        struct or union. Members of a union overlay each other; the widest
        goes first, so the initialiser, which sets the first, sets every
        byte the others can read."""
        r = self.rng
        size = r.randint(2, 3)
        first = r.randint(0, len(st.fields) - size)
        members = st.fields[first:first + size]
        plain = all(is_int(f.t) and f.t is not BOOL and not f.bf for f in members)
        kind = 'union' if plain and r.random() < 0.6 else 'struct'
        if kind == 'union':
            members.sort(key=lambda f: -(f.t.bits // 8) * (f.dims[0] if f.dims else 1))
            st.fields[first:first + size] = members
        st.groups.append((kind, first, first + size))

    def string_bytes(self):
        r = self.rng
        return tuple(r.choice((r.randint(32, 126), r.randint(32, 126), r.randint(1, 255)))
                     for _ in range(r.randint(3, 7)))

    def slit(self, c, st, constant=False):
        """A compound literal of struct or union type st. Its initialisers
        are evaluated in no fixed order, so the ones that are not constants
        have no side effects."""
        r = self.rng
        values = self.init_value(st, ())
        holes = []
        if not constant and not st.union:
            rest = union_rest(st)
            c.nosfx += 1
            c.lit += 1
            for i, f in enumerate(st.fields):
                if is_int(f.t) and not f.dims and not f.bf and i not in rest \
                        and r.random() < 0.4:
                    values[i] = Hole(len(holes))
                    holes.append(self.gen_expr(c, 1))
            c.lit -= 1
            c.nosfx -= 1
        if self.on('designated'):
            values = designated(values, st, (), r)
        return self.mk('slit', holes, a=(st, values))

    def clit_pointer(self, c, storage):
        """A pointer initialised with the address of a compound literal,
        which lives as long as the block the pointer is declared in."""
        r = self.rng
        kinds = ['scalar', 'scalar']
        if self.on('struct'):
            kinds.append('struct')
        if self.on('clitarr'):
            kinds.append('array')
        kind = r.choice(kinds)
        valid = 1
        if kind == 'struct':
            # a union's initialiser sets only its first member's bytes
            t = r.choice([st for st in self.prog.structs if st.name != 'S2' and not st.union])
            init = self.mk('clit', [self.slit(c, t)], a=t)
        elif kind == 'array':
            t = self.int_type()
            valid = r.choice((2, 4))
            values = self.init_value(t, (valid,))
            if self.on('designated'):
                values = designated(values, t, (valid,), r)
            init = self.mk('alit', a=(t, valid, values))
        else:
            t = self.obj_type()
            c.nosfx += 1
            c.lit += 1
            init = self.mk('clit', [self.gen_expr(c, 1)], a=t)
            c.lit -= 1
            c.nosfx -= 1
        d = Decl(c.name('cl'), PtrType(t), storage, init=init)
        d.valid, d.tgt_local = valid, True
        c.prot.add(d)
        (c.sptrs if isinstance(t, StructType) else c.ptrs).append(d)
        return d

    def init_value(self, t, dims):
        if dims:
            n = dims[0]
            if n > 16:
                # a large array is partly initialised; the rest is zero
                n = self.rng.randint(1, 6)
            return [self.init_value(t, dims[1:]) for _ in range(n)]
        if isinstance(t, StructType):
            # a union's initialiser sets its first member
            return [self.field_value(f) for f in (t.fields[:1] if t.union else t.fields)]
        return self.value(t)

    def field_value(self, f):
        if f.bf:
            lo = -(1 << (f.bf - 1)) if f.t.signed else 0
            hi = (1 << (f.bf - 1)) - 1 if f.t.signed else (1 << f.bf) - 1
            return self.rng.randint(lo, hi)
        return self.init_value(f.t, f.dims)

    def gen_globals(self):
        r = self.rng
        g = self.prog.globals
        n = 0
        allowed = lambda t: self.on('i8' if t.bits == 8 else 'i32' if t.bits == 32 else '')
        for t in INT_TYPES:
            if not allowed(t):
                continue
            for _ in range(r.randint(1, 2)):
                d = Decl('g%d' % n, t, 'global', init=self.value(t), cname=self.spelled(t))
                d.static = r.random() < 0.6
                g.append(d)
                n += 1
        for i, (t, dims) in enumerate([(U8, (8,)), (I16, (8,)), (U16, (4,)), (I32, (4,)),
                                       (U32, (8,)), (r.choice((U8, I16)), (4, 4)),
                                       (I8, (8,))]):
            if not allowed(t) or (len(dims) > 1 and not self.on('arr2d')):
                continue
            d = Decl('a%d' % i, t, 'global', dims=dims, init=self.init_value(t, dims))
            d.static = r.random() < 0.6
            g.append(d)
        if self.on('bigobj'):
            # more elements than an 8-bit index or displacement reaches
            for i in range(r.randint(1, 2)):
                t = self.int_type()
                dims = (r.choice((40, 100, 130, 260, 300)),)
                d = Decl('ab%d' % i, t, 'global', dims=dims, init=self.init_value(t, dims))
                d.static = r.random() < 0.6
                g.append(d)
        if self.on('bool'):
            self.prog.bools = True
            for i in range(r.randint(1, 2)):
                d = Decl('gb%d' % i, BOOL, 'global', init=self.value(BOOL),
                         cname=self.spelled(BOOL))
                d.static = r.random() < 0.6
                g.append(d)
            d = Decl('gba', BOOL, 'global', dims=(4,), init=self.init_value(BOOL, (4,)),
                     cname=self.spelled(BOOL))
            d.static = r.random() < 0.6
            g.append(d)
        if self.on('string') and self.on('i8'):
            # a character array sized by its string, or longer than it
            data = self.string_bytes()
            d = Decl('gs0', r.choice((I8, U8)), 'global', init=Str(data))
            if r.random() < 0.5:
                d.dims, d.form = (len(data) + 1,), '[]'
            else:
                d.dims = (len(data) + 1 + r.randint(0, 3),)
            d.static = r.random() < 0.6
            g.append(d)
            data = self.string_bytes()
            d = Decl('gt0', PtrType(I8), 'global', init=Str(data), cname='const char *')
            d.valid, d.static, d.ro = len(data) + 1, True, True
            g.append(d)
        if self.on('gclitscalar') and r.random() < 0.35:
            t = self.int_type()
            d = Decl('gc0', PtrType(t), 'global', init=self.mk('clit', [self.const(t)], a=t))
            d.static = True
            g.append(d)
        if self.on('clitarr') and r.random() < 0.35:
            t = self.int_type()
            n = r.choice((2, 4))
            d = Decl('ga0', PtrType(t), 'global',
                     init=self.mk('alit', a=(t, n, self.init_value(t, (n,)))))
            d.valid, d.static = n, True
            g.append(d)
        if self.on('ptr') and self.on('ptrforms'):
            # a pointer whose static initialiser is an element's address
            arrs = [d for d in g if len(d.dims) == 1]
            for i in range(r.randint(0, 2) if arrs else 0):
                arr = r.choice(arrs)
                valid = r.choice((1, 2, 4))
                at = r.randint(0, arr.dims[0] - valid)
                d = Decl('gp%d' % i, PtrType(arr.t), 'global',
                         init=self.mk('addr', [self.small(at, at)], a=(arr, valid)))
                d.valid, d.static = valid, True
                g.append(d)
        if not self.on('struct'):
            return
        s0, s1 = self.prog.structs[:2]
        for i, (t, dims) in enumerate([(s0, ()), (s1, ()), (r.choice((s0, s1)), (4,))]):
            d = Decl('s%d' % i, t, 'global', dims=dims, init=self.init_value(t, dims))
            d.static = True
            g.append(d)
        for t in self.prog.structs[2:]:
            if t.union:
                for i, dims in enumerate(((), (2,))):
                    d = Decl('u%d' % i, t, 'global', dims=dims, init=self.init_value(t, dims))
                    d.static = r.random() < 0.6
                    g.append(d)
            else:
                d = Decl('sb0', t, 'global', init=self.init_value(t, ()))
                d.static = True
                g.append(d)
        if self.on('gclit') and r.random() < 0.5:
            t = r.choice((s0, s1))
            d = Decl('gq0', PtrType(t), 'global',
                     init=self.mk('clit', [self.slit(None, t, constant=True)], a=t))
            d.static = True
            g.append(d)

    def ctx(self, fn, pure):
        c = Ctx(fn, pure)
        for d in self.prog.globals:
            self.expose(c, d)
        return c

    def expose(self, c, d):
        if isinstance(d.t, PtrType):
            (c.sptrs if isinstance(d.t.to, StructType) else c.ptrs).append(d)
        elif isinstance(d.t, StructType):
            (c.sarrs if d.dims else c.svars).append(d)
        elif d.dims:
            c.arrs.append(d)
        else:
            c.ints.append(d)

    # ---- expressions

    def gen_index(self, c, depth, n):
        r = self.rng
        counters = [d for d in c.counters if d.rng is not None and d.rng < n]
        x = r.random()
        if counters and x < 0.45:
            d = r.choice(counters)
            c.used.add(d)
            return self.mk('var', a=d)
        if x < 0.6:
            return self.small(0, n - 1)
        return self.gen_expr(c, min(depth - 1, 1))

    def struct_lvalue(self, c, depth, write):
        r = self.rng
        opts = [('var', d) for d in c.svars if not write or c.can_write(d)]
        opts += [('arr', d) for d in c.sarrs if not write or c.can_write(d)]
        opts += [('ptr', d) for d in c.sptrs if not write or c.can_write(d)]
        if not opts:
            return None
        kind, d = r.choice(opts)
        if kind == 'var':
            return self.mk('var', a=d)
        if kind == 'arr':
            return self.mk('idx', [self.gen_index(c, depth, d.dims[0])], a=d)
        return self.mk('deref', [self.mk('var', a=d)])

    def field_of(self, c, depth, base, st, nest=True):
        r = self.rng
        fields = [f for f in st.fields if nest or not isinstance(f.t, StructType)]
        f = r.choice(fields)
        node = self.mk('fld', [base], a=f)
        if isinstance(f.t, StructType):
            return self.field_of(c, depth, node, f.t, nest=False)
        if f.dims:
            node.k.append(self.gen_index(c, depth, f.dims[0]))
        return node

    def gen_lvalue(self, c, depth, write=False):
        """An integer lvalue. One that will be stored to has no side effects
        in its index expressions: a repair may duplicate the lvalue
        (`x op= e` becomes `x = x op e`), and a duplicated `i++` would be an
        unsequenced modification."""
        if not write:
            return self.pick_lvalue(c, depth, False)
        c.nosfx += 1
        try:
            return self.pick_lvalue(c, depth, True)
        finally:
            c.nosfx -= 1

    def pick_lvalue(self, c, depth, write):
        r = self.rng
        ints = [d for d in c.ints if d not in c.banned and (not write or c.can_write(d))]
        arrs = [d for d in c.arrs if not write or c.can_write(d)]
        ptrs = [d for d in c.ptrs + c.walk if not write or c.can_write(d)]
        pptrs = [d for d in c.pptrs if not write or c.can_write(d)]
        has_struct = any(not write or c.can_write(d) for d in c.svars + c.sarrs + c.sptrs)
        kind = self.pick([('var', 6 if ints else 0), ('idx', 3 if arrs else 0),
                          ('fld', 3 if has_struct else 0),
                          ('ptr', 2 if ptrs or pptrs else 0)])
        if kind == 'var' and ints:
            if not write:
                locals_ = [d for d in ints if d.storage != 'global']
                if locals_ and r.random() < 0.6:
                    ints = locals_
            d = r.choice(ints)
            c.used.add(d)
            return self.mk('var', a=d)
        if kind == 'idx' and arrs:
            d = r.choice(arrs)
            return self.mk('idx', [self.gen_index(c, depth, n) for n in d.dims], a=d)
        if kind == 'fld':
            base = self.struct_lvalue(c, depth, write)
            if base is not None:
                return self.field_of(c, depth, base, ty(base))
        if kind == 'ptr' and pptrs and (not ptrs or r.random() < 0.3):
            return self.deref2(r.choice(pptrs))
        if kind == 'ptr' and ptrs:
            d = r.choice(ptrs)
            if d in c.walk or r.random() < 0.4:
                return self.mk('deref', [self.mk('var', a=d)])
            return self.mk('pidx', [self.gen_index(c, depth, d.valid)], a=d)
        if ints:
            d = r.choice(ints)
            c.used.add(d)
            return self.mk('var', a=d)
        return None

    def deref2(self, d):
        """`**d` for a pointer to a pointer."""
        return self.mk('deref', [self.mk('deref', [self.mk('var', a=d)])])

    def gen_leaf(self, c, depth):
        x = self.rng.random()
        if x < 0.22:
            return self.const()
        if x < 0.28 and self.on('sizeof'):
            return self.gen_sizeof(c)
        return self.extended_leaf(c, depth) or self.gen_lvalue(c, depth) or self.const()

    def extended_leaf(self, c, depth):
        """A byte of a wider object, a character of a string literal, or a
        member of a struct compound literal; None most of the time."""
        r = self.rng
        kinds = [k for k in ('bytes', 'string', 'clit') if self.on(k)]
        if not kinds or r.random() >= 0.12:
            return None
        kind = r.choice(kinds)
        if kind == 'bytes':
            wide = [d for d in c.ints if d not in c.banned and d.t is not BOOL
                    and d.t.bits >= 16]
            if not wide:
                return None
            d = r.choice(wide)
            c.used.add(d)
            return self.mk('bytes', [self.gen_index(c, depth, d.t.bits // 8)], a=d)
        if kind == 'string':
            data = self.string_bytes()
            return self.mk('str', [self.gen_index(c, depth, len(data) + 1)], a=data)
        if c.lit or not self.on('struct') or not self.prog.structs:
            return None
        st = r.choice(self.prog.structs[:2])
        return self.field_of(c, depth, self.slit(c, st), st)

    def gen_sizeof(self, c):
        """sizeof a scalar or array whose size is the same on the host: a
        fixed-width integer object (arrays only when not a decayed parameter)
        or a fixed-width type. The value is `size_t`, unsigned, so `-1 <
        sizeof(x)` is false and `sizeof(x) % 4` is an `and` mask."""
        objects = [d for d in c.ints if is_int(d.t)] + \
            [d for d in c.arrs if is_int(d.t) and d.storage != 'param']
        if objects and self.rng.random() < 0.75:
            return self.mk('sizeof', a=self.rng.choice(objects), t=U16)
        return self.mk('sizeof', a=self.int_type(), t=U16)

    def victim(self, c):
        cands = [d for d in c.ints if d.storage != 'global' and not d.addr_taken
                 and d not in c.prot and d not in c.used and d not in c.banned]
        if not cands:
            return None
        d = self.rng.choice(cands)
        c.used.add(d)
        c.banned.add(d)
        return d

    def gen_expr(self, c, depth):
        r = self.rng
        if depth <= 0 or r.random() < 0.14:
            return self.gen_leaf(c, depth)
        w = lambda feature, weight: weight if self.on(feature) else 0
        kind = self.pick([('arith', 30), ('bits', 14), ('cmp', 10), ('logic', w('logic', 5)),
                          ('un', w('un', 7)), ('cast', w('cast', 12)), ('cond', w('cond', 7)),
                          ('shift', w('shift', 9)), ('div', w('div', 6)),
                          ('call', w('pcall', 9) if self.pure_fns else 0),
                          ('sfx', w('sfx', 5) if not c.nosfx else 0),
                          ('comma', w('comma', 4)), ('vcall', w('varargs', 3)),
                          ('tcall', w('fntab', 4) if self.tables else 0),
                          ('pdiff', w('pdiff', 3) if self.flat_arrays(c) else 0)])
        sub = lambda: self.gen_expr(c, depth - 1)
        if kind == 'arith':
            return self.mk('bin', [sub(), sub()], r.choice(('+', '+', '-', '-', '*')))
        if kind == 'bits':
            return self.mk('bin', [sub(), sub()], r.choice(BITS))
        if kind == 'cmp':
            return self.mk('bin', [sub(), sub()], r.choice(CMP))
        if kind == 'logic':
            return self.mk('bin', [sub(), sub()], r.choice(LOGIC))
        if kind == 'shift':
            count = self.small(0, 17) if r.random() < 0.6 else sub()
            return self.mk('bin', [sub(), count], r.choice(SHIFT))
        if kind == 'div':
            x = r.random()
            if x < 0.4:
                divisor = self.small(1, 200) if r.random() < 0.8 else self.const()
            elif x < 0.7:
                divisor = self.mk('bin', [sub(), self.small(1, 1)], '|')
            else:
                divisor = sub()
            return self.mk('bin', [sub(), divisor], r.choice(DIV))
        if kind == 'un':
            op = r.choice(('-', '~', '!'))
            operand = sub()
            if self.on('uplus') and r.random() < 0.12:
                return self.mk('un', [operand], '+')
            if op in ('-', '~') and not self.on('negnotconst') and (logic_value(operand) or (
                    operand.op != 'const' and is_constant(operand))):
                return operand
            return self.mk('un', [operand], op)
        if kind == 'cast':
            operand = sub()
            if self.on('bool') and r.random() < 0.08:
                return self.mk('cast', [operand], t=BOOL)
            return self.mk('cast', [operand], t=self.int_type())
        if kind == 'cond':
            test, yes, no = self.gen_cond(c, depth - 1), sub(), sub()
            if not self.on('bfcondcall'):
                if is_bitfield(yes) and not yes.a.t.signed and 0 < yes.a.bf < 16:
                    yes = self.mk('cast', [yes], t=I16)
                if is_bitfield(no) and not no.a.t.signed and 0 < no.a.bf < 16:
                    no = self.mk('cast', [no], t=I16)
            return self.mk('cond', [test, yes, no])
        if kind == 'call':
            f = r.choice(self.pure_fns)
            args = [sub() for _ in f.params]
            if f.via_ptr and not self.on('ptrcallconv'):
                args = [self.mk('cast', [a], t=p.t) for a, p in zip(args, f.params)]
            return self.mk('call', args, a=f)
        if kind == 'tcall':
            table = r.choice(self.tables)
            index = self.gen_index(c, depth - 1, len(table.funcs))
            args = [sub() for _ in table.params]
            if not self.on('ptrcallconv'):
                args = [self.mk('cast', [a], t=p.t) for a, p in zip(args, table.params)]
            if not self.on('tabwideindex') and wide_index(index, len(table.funcs)):
                index = self.mk('cast', [index], t=U16)
            return self.mk('tcall', [index] + args, a=table)
        if kind == 'comma':
            # The left operand is for its side effect, or is simply dropped.
            left = (self.gen_sfx(c, depth - 1) if not c.nosfx else None) or sub()
            return self.mk('comma', [left, sub()])
        if kind == 'vcall':
            return self.mk('vcall', [sub() for _ in range(r.randint(0, 4))])
        if kind == 'pdiff':
            d = r.choice(self.flat_arrays(c))
            ends = [self.mk('aend', a=d) if r.random() < 0.2 else
                    self.mk('addr', [self.gen_index(c, depth - 1, d.dims[0])], a=(d, 1))
                    for _ in range(2)]
            return self.mk('pdiff', ends)
        return self.gen_sfx(c, depth) or self.gen_leaf(c, depth)

    def flat_arrays(self, c):
        """One-dimensional integer arrays, whose element pointers subtract."""
        return [d for d in c.arrs if len(d.dims) == 1 and is_int(d.t) and d.storage != 'param']

    def gen_sfx(self, c, depth):
        """An increment or assignment of a local no other part of the
        statement touches, or None when there is no such local."""
        r = self.rng
        sub = lambda: self.gen_expr(c, depth - 1)
        d = self.victim(c)
        if d is None:
            return None
        lv = self.mk('var', a=d)
        x = r.random()
        if x < 0.45:
            # with `widepostinc` off a 32-bit victim is only pre-incremented:
            # its old value could reach a narrower type. Narrow postfix
            # values are restored; explicit `postincvalue` still steers bytes.
            prefix = r.random() < 0.5 or (d.t.bits == 8 and not self.on('postincvalue')) \
                or (d.t.bits == 32 and not self.on('widepostinc'))
            op = r.choice(('++', '--'))
            if d.t.bits == 32 and not self.on('widelocalinc'):
                op = '--'
            return self.mk('incdec', [lv], a=(op, prefix))
        if x < 0.75:
            return self.mk('asg', [lv, self.stored(sub(), d.t, d.storage)], '=')
        return self.compound(lv, sub(), r.choice(('+=', '-=', '^=', '|=', '&=', '>>=')))

    def gen_cond(self, c, depth):
        x = self.rng.random()
        if x < 0.65 or depth < -1:
            return self.mk('bin', [self.gen_expr(c, depth), self.gen_expr(c, depth)],
                           self.rng.choice(CMP))
        if x < 0.8:
            return self.mk('bin', [self.gen_cond(c, depth - 1), self.gen_cond(c, depth - 1)],
                           self.rng.choice(LOGIC))
        if x < 0.88:
            return self.mk('un', [self.gen_expr(c, depth)], '!')
        return self.gen_expr(c, depth)

    # ---- statements

    def new_local(self, c, prefix, t, init, top=True):
        d = Decl(c.name(prefix), t, 'local', init=init, cname=self.spelled(t))
        if top:
            c.fn.body.decls.append(d)
        return d

    def gen_block(self, c, depth, n, decls=0, case=False):
        """case: the statements of a `case`, which may not start with a
        declaration and share one scope with the cases after them."""
        b = Block()
        mark = c.mark()
        c.arm += 1
        outer, c.nodecl = c.nodecl, case
        if not self.on('blockdecl'):
            decls = 0
        for left in range(decls, 0, -1):
            # only the last local of a block may go without an initialiser:
            # no later initialiser can then read it before its assignment
            self.block_decl(c, b, depth, unset=left == 1 and self.on('noinit')
                            and self.rng.random() < 0.3)
        for _ in range(n):
            self.gen_stmt(c, depth, b)
        c.nodecl = outer
        c.arm -= 1
        c.release(mark)
        return b

    def block_decl(self, c, b, depth, unset=False):
        if self.on('blockptr') and self.rng.random() < 0.4:
            self.block_objects(c, b)
        t = self.obj_type()
        c.fresh()
        init, later = self.initialiser(c, t, self.gen_expr(c, min(depth, 2)), 'block')
        if later is None and not self.on('blockinitsfx') and has_effect(init):
            # the side effect moves to an assignment after the declarations
            init, later = mk_const(0, t if t.bits >= 16 else I16), init
        if unset and later is None:
            # declared bare; the block's first statement gives it its value
            init, later = None, init
        d = Decl(c.name('b'), t, 'block', init=init, cname=self.spelled(t))
        b.decls.append(d)
        self.assign_after(b, d, later)
        c.ints.append(d)

    def block_objects(self, c, b):
        """Declare, in the block b, an array of its own, a pointer into one
        of the arrays in scope, a pointer to that pointer, a struct of its
        own and a pointer to a struct in scope. Everything after them in the
        block, and in the blocks inside it, can reach them like the function's
        own objects."""
        r = self.rng
        if r.random() < 0.4:
            t = self.int_type()
            n = r.choice((2, 4, 8))
            arr = Decl(c.name('bv'), t, 'block', dims=(n,), init=self.init_value(t, (n,)))
            b.decls.append(arr)
            c.arrs.append(arr)
        arrs = [d for d in c.arrs if len(d.dims) == 1 and d.vla is None and is_int(d.t)
                and c.can_write(d)]
        if self.on('ptr') and arrs and r.random() < 0.8:
            arr = r.choice(arrs)
            n = arr.dims[0]
            valid = r.choice((1, 2)) if n == 2 else r.choice((1, 2, 4))
            p = Decl(c.name('bp'), PtrType(arr.t), 'block',
                     init=self.mk('addr', [self.small(0, n - valid)], a=(arr, valid)))
            p.valid, p.tgt_local = valid, arr.storage != 'global'
            c.prot.add(p)
            b.decls.append(p)
            c.ptrs.append(p)
            if self.on('ptrforms') and r.random() < 0.5:
                pp = Decl(c.name('bpp'), PtrType(p.t), 'block', init=self.mk('addrof', a=p))
                pp.tgt_local = p.tgt_local
                p.addr_taken = True
                c.prot.add(pp)
                b.decls.append(pp)
                c.pptrs.append(pp)
        if not self.on('struct') or r.random() >= 0.5:
            return
        if r.random() < 0.5:
            st = r.choice(self.prog.structs)
            own = Decl(c.name('bs'), st, 'block', init=self.init_value(st, ()))
            b.decls.append(own)
            c.svars.append(own)
        if not self.on('ptr'):
            return
        targets = [d for d in c.svars if not d.dims and c.can_write(d)]
        if targets:
            target = r.choice(targets)
            sp = Decl(c.name('bsp'), PtrType(target.t), 'block',
                      init=self.mk('addrof', a=target))
            sp.tgt_local = target.storage != 'global'
            target.addr_taken = True
            c.prot.add(sp)
            b.decls.append(sp)
            c.sptrs.append(sp)

    def gen_stmt(self, c, depth, b):
        r = self.rng
        c.fresh()
        nest = depth > 0
        w = lambda feature, weight: weight if self.on(feature) else 0
        # a statement outside every loop is where a `goto` out of the loops
        # inside it lands
        outside = not c.loop
        if outside:
            c.exit = None
        kind = self.pick([
            ('assign', 30), ('cassign', w('cassign', 12)), ('incdec', w('incdec', 5)),
            ('if', w('if', 13) if nest else 0), ('for', w('for', 8) if nest else 0),
            ('while', w('while', 3) if nest else 0), ('do', w('do', 3) if nest else 0),
            ('switch', w('switch', 5) if nest and (not c.vla or self.on('vlaswitch')) else 0),
            ('block', w('block', 5) if nest else 0),
            ('call', w('call', 7) if self.impure_fns and not c.pure else 0),
            ('xcall', w('xcall', 5) if self.value_fns() and not c.pure else 0),
            ('bgoto', w('backgoto', 2) if nest else 0),
            ('scopy', w('scopy', 4)), ('walk', w('walk', 3) if nest and self.on('ptr') else 0),
            ('brk', w('brk', 4) if c.loop else 0), ('ret', w('ret', 2)),
            ('goto', w('goto', 2) if nest else 0),
            ('ptr', 2 if c.ptrs or c.sptrs or c.pptrs else 0),
            ('vla', w('vla', 4) if nest else 0), ('clitblk', w('clit', 3) if nest else 0),
            ('forever', w('forever', 3) if nest else 0),
            ('gotoout', w('gotoout', 3) if c.loop else 0),
            ('decl', w('mixeddecl', 5) if not c.nodecl else 0), ('bytes', w('bytes', 3)),
            ('ptrstep', w('ptrstep', 4) if nest and self.on('ptr') else 0)])
        getattr(self, 'st_' + kind)(c, depth, b)
        if outside and c.exit is not None:
            b.stmts.append(S('label', a=c.exit))
            c.exit = None

    # ---- extended statements

    def scoped(self, c, depth, blk, n):
        """n statements in blk, a block that declares something of its own."""
        c.arm += 1
        outer, c.nodecl = c.nodecl, False
        for _ in range(n):
            self.gen_stmt(c, depth - 1, blk)
        c.nodecl = outer
        c.arm -= 1

    def st_vla(self, c, depth, b):
        """A block with a variable-length array: only the first dimension
        is a run-time value, as dcc supports. The array has at least the
        elements the program indexes, and all of those are stored to before
        anything reads one. Statements in the block leave its scope with
        `break`, `continue`, `return` and `goto`."""
        r = self.rng
        t = self.obj_type()
        n = r.choice((2, 3, 4, 8))
        inner = (r.choice((2, 3, 4)),) if self.on('vla2d') and r.random() < 0.3 else ()
        c.nosfx += 1
        # A size naming no object is a constant expression to dcc, which
        # rejects one that overflows its 16-bit int; clang's 32-bit int
        # accepts it, so the program would not be valid for the target.
        for _ in range(8):
            size = self.gen_expr(c, 1)
            if not is_constant(size):
                break
        else:
            c.nosfx -= 1
            return
        value = self.gen_expr(c, 1)
        c.nosfx -= 1
        d = Decl(c.name('z'), t, 'block', dims=(n,) + inner, cname=self.spelled(t))
        d.vla = self.mk('bin', [self.mk('bin', [size, self.small(3, 3)], '&'),
                                self.small(n, n)], '+')
        blk = Block()
        blk.decls.append(d)
        var = lambda i: self.mk('var', a=i)
        counters = []
        for dim in d.dims:
            i = self.new_local(c, 'cv', U8 if self.on('i8') else U16, self.small(0, 0))
            i.rng = dim - 1
            c.prot.add(i)
            counters.append(i)
            value = self.mk('bin', [value, var(i)], '^')
        fill = S('expr', [self.mk('asg', [self.mk('idx', [var(i) for i in counters], a=d),
                                         value], '=')])
        for i, dim in reversed(list(zip(counters, d.dims))):
            body = Block()
            body.stmts.append(fill)
            fill = S('for', [self.mk('asg', [var(i), self.small(0, 0)], '='),
                             self.mk('bin', [var(i), self.small(dim, dim)], '<'),
                             self.mk('incdec', [var(i)], a=('++', False))], [body])
        blk.stmts.append(fill)
        mark = c.mark()
        c.arrs.append(d)
        c.vla += 1
        if r.random() < 0.6:
            # the size of the whole array is a run-time value
            c.fresh()
            lv = self.gen_lvalue(c, 1, write=True)
            if lv is not None:
                blk.stmts.append(S('expr', [self.compound(
                    lv, self.mk('sizeof', a=d, t=U16), r.choice(('=', '+=', '^=')))]))
        self.scoped(c, depth, blk, r.randint(2, 4))
        c.vla -= 1
        c.release(mark)
        b.stmts.append(S('block', b=[blk]))

    def st_clitblk(self, c, depth, b):
        """A block that works on a compound literal through a pointer."""
        blk = Block()
        mark = c.mark()
        blk.decls.append(self.clit_pointer(c, 'block'))
        self.scoped(c, depth, blk, self.rng.randint(1, 3))
        c.release(mark)
        b.stmts.append(S('block', b=[blk]))

    def st_forever(self, c, depth, b):
        """A loop with no condition; its first statement counts the passes
        and leaves, so a `continue` cannot skip the count."""
        r = self.rng
        d = self.new_local(c, 'cw', self.counter_type(), self.small(0, 0))
        c.prot.add(d)
        var = lambda: self.mk('var', a=d)
        n = r.randint(1, 5)
        b.stmts.append(S('expr', [self.mk('asg', [var(), self.small(0, 0)], '=')]))
        body = self.loop_body(c, depth)
        stop = Block()
        stop.stmts.append(S('break'))
        test = self.mk('bin', [self.mk('incdec', [var()], a=('++', True)), self.small(n, n)], '>')
        body.stmts.insert(0, S('if', [test], [stop]))
        if body.decls:
            # the count comes before the declarations' initialisers too
            body.stmts[1:] = [S('block', b=[body_inner(body)])]
        if r.random() < 0.5:
            b.stmts.append(S('for', [None, None, None], [body]))
        else:
            b.stmts.append(S('while', [self.mk('const', a=1, t=I16)], [body]))

    def st_gotoout(self, c, depth, b):
        """Leave every enclosing loop, and the blocks, switches and VLA
        scopes between, for the label after the outermost one."""
        cond = self.jump_cond(c)
        if cond is None:
            return self.st_assign(c, depth, b)
        if c.exit is None:
            c.labels += 1
            c.exit = 'X%d' % c.labels if self.on('duplabel') \
                else '%s_X%d' % (c.fn.name, c.labels)
        b.stmts.append(S('goto', [cond], a=c.exit))

    def st_decl(self, c, depth, b):
        """A declaration after statements, in scope to the end of the block."""
        t = self.obj_type()
        init, later = self.initialiser(c, t, self.gen_expr(c, min(depth, 2)), 'block')
        if later is None and not self.on('blockinitsfx') and has_effect(init):
            init, later = mk_const(0, t if t.bits >= 16 else I16), init
        d = Decl(c.name('o'), t, 'block', init=init, cname=self.spelled(t))
        b.stmts.append(S('decl', a=d))
        self.assign_after(b, d, later)
        c.ints.append(d)

    def st_bytes(self, c, depth, b):
        """Store to one byte of a 16- or 32-bit object through a cast of
        its address."""
        r = self.rng
        wide = [d for d in c.ints if c.can_write(d) and d not in c.used
                and d.t is not BOOL and d.t.bits >= 16]
        if not wide:
            return self.st_assign(c, depth, b)
        d = r.choice(wide)
        c.used.add(d)
        at = r.randint(0, d.t.bits // 8 - 1)
        lv = self.mk('bytes', [self.small(at, at)], a=d)
        op = r.choice(('=', '=', '^=', '+=', '|='))
        b.stmts.append(S('expr', [self.compound(lv, self.gen_expr(c, depth - 1), op)]))

    def stored(self, rhs, t, storage, init=False):
        """rhs as the value stored to a local of type t (init: as its
        initialiser), steered round logged bugs whose feature is off."""
        if storage == 'global' or not is_int(t):
            return rhs
        if rhs.op == 'bin' and rhs.a in LOGIC and (
                (not self.on('logicinit') and (t.bits <= 16 or storage == 'block'))
                or (not self.on('logicbyteinit') and t.bits == 8)):
            rhs.a = '|' if rhs.a == '||' else '&'
            if not self.on('peepbyteself') and peep_byte_self(rhs.a, rhs.k):
                rhs.k[1] = self.mk('const', a=1, t=I16)
        if not self.on('blockwideneg') and storage == 'block' and t.bits == 32 \
                and negative_constant(rhs, t):
            rhs = self.small(1, 1)
        if not self.on('blockwidecopy') and storage == 'block' and t.bits == 32 \
                and rhs.op == 'var' and rhs.a.storage != 'global':
            rhs = self.mk('bin', [rhs, self.small(1, 1)], '^')
        if not self.on('loopcopy') and t.bits == 32 and rhs.op == 'var' \
                and rhs.a.storage != 'global' and is_int(rhs.a.t) and rhs.a.t.bits == 32:
            rhs = self.mk('bin', [rhs, self.small(1, 1)], '^')
        if not init and not self.on('crosstypeasg') and t.bits == 16 and cross_type(rhs, t):
            # a cast that changes width as well as type keeps the value
            rhs = self.mk('cast', [self.mk('cast', [rhs], t=I32)], t=t)
        return rhs

    def initialiser(self, c, t, expr, storage):
        """(initialiser, statement or None) for a new local of type t that
        starts as expr. With `inittype` off, an expr that is not already of
        exactly type t is assigned by a following statement instead."""
        expr = self.stored(expr, t, storage)
        if not self.on('initinterpret') and initializer_reinterprets(expr, t):
            return mk_const(0, t), expr
        if not self.on('blockwidecopy') and storage == 'block' and t.bits == 32 \
                and expr.op == 'var' and expr.a.storage != 'global':
            # an expression, not a copy of the variable
            expr = self.mk('bin', [expr, self.small(1, 1)], '^')
        if not self.on('blockwordinit') and storage == 'block' and t.bits == 16 \
                and not init_keeps_type(expr, t):
            return mk_const(0, t), expr
        if self.on('inittype') or init_keeps_type(expr, t):
            return expr, None
        return mk_const(0, t if t.bits >= 16 else I16), expr

    def assign_after(self, block, d, value):
        if value is not None:
            block.stmts.append(S('expr', [self.mk('asg', [self.mk('var', a=d), value], '=')]))

    def st_assign(self, c, depth, b):
        lv = self.gen_lvalue(c, depth, write=True)
        if lv is None:
            return
        rhs = self.gen_expr(c, depth)
        if lv.op == 'var':
            rhs = self.stored(rhs, lv.a.t, lv.a.storage)
        elif not self.on('blockwidecopy') and wide_block_store(lv, rhs):
            rhs = self.mk('cast', [rhs], t=ty(lv))
        b.stmts.append(S('expr', [self.mk('asg', [lv, rhs], '=')]))

    def bool_sum_operand(self, lt, rhs, op):
        """The right operand of `_Bool += x`: a 16-bit int sum of 1 and 0xffff
        wraps to 0 and a 32-bit one does not, so a uint16_t operand is cast."""
        if op == '+=' and lt is BOOL and ty(rhs) is U16:
            return self.mk('cast', [rhs], t=I16)
        return rhs

    def compound(self, lv, rhs, op):
        """lv op= rhs. A feature that is off names a form dcc is known to
        reject or miscompile (see KNOWN_BUGS); the operand is converted so the
        statement stays out of it and fuzzing can reach other code."""
        lt = ty(lv)
        if op == '=' and not self.on('blockwidecopy') and wide_block_store(lv, rhs):
            rhs = self.mk('cast', [rhs], t=lt)
        rhs = self.bool_sum_operand(lt, rhs, op)
        if op != '=' and is_int(lt):
            if not self.on('bfdivrhs') and op in ('/=', '%=') \
                    and is_bitfield(rhs) and not rhs.a.t.signed and 0 < rhs.a.bf < 16:
                rhs = self.mk('cast', [rhs], t=I16)
            if not self.on('selfand') and lv.op == 'var' and rhs.op == 'var' and rhs.a is lv.a:
                rhs = self.small(1, 7)
            if not self.on('widelocalinc') and lv.op == 'var' and lt.bits == 32 \
                    and lv.a.storage != 'global' and op == '+=' and rhs.op == 'const' \
                    and rhs.a == 1:
                rhs = self.small(2, 2)
            if not self.on('peepsum') and lv.op == 'var' and lt.bits == 16 \
                    and lv.a.storage != 'global' and op == '+=' and rhs.op == 'const' \
                    and 2 <= rhs.a <= 255:
                rhs = self.small(1, 1)
            if not self.on('structbytecasg') and lv.op == 'fld' and lv.a.dims \
                    and lt.bits == 8:
                op = '='
                return self.mk('asg', [lv, rhs], op)
            if not self.on('bfdivasg') and is_bitfield(lv) and op in ('/=', '%=', '>>=') \
                    and not lv.a.t.signed:
                rhs = self.mk('bin', [clone(lv), rhs], op[:-1])
                return self.mk('asg', [lv, rhs], '=')
            if not self.on('blockwidediv') and lv.op == 'fld' and lt.bits == 32 \
                    and op in ('/=', '%='):
                rhs = self.mk('bin', [clone(lv), rhs], op[:-1])
                return self.mk('asg', [lv, rhs], '=')
            if not self.on('blockcassign') and block_ptr_cassign(lv, op):
                # A pointer update inside the lvalue must not be cloned.
                if lv.op == 'deref' and lv.k[0].op == 'incdec':
                    return self.mk('asg', [lv, rhs], '=')
                rhs = self.mk('bin', [clone(lv), rhs], op[:-1])
                return self.mk('asg', [lv, rhs], '=')
            if not self.on('widecassign') and lv.op != 'var' and lt.bits < 32 \
                    and ty(rhs).bits == 32:
                rhs = self.mk('cast', [rhs], t=lt)
            if not self.on('widecasgbf') and ty(rhs).bits == 32 \
                    and (is_bitfield(lv) or (lv.op == 'fld' and lv.a.dims and lt.bits == 16)):
                rhs = self.mk('cast', [rhs], t=lt)
            if not self.on('bytevarshl') and op == '<<=' and lt.bits == 8 \
                    and ty(rhs).bits == 8:
                rhs = self.mk('cast', [rhs], t=I16)
            if not self.on('bytesarcount') and op == '>>=' and lt is I8 and ty(rhs) is U16:
                rhs = self.mk('cast', [rhs], t=I16)
        return self.mk('asg', [lv, rhs], op)

    def st_cassign(self, c, depth, b):
        lv = self.gen_lvalue(c, depth, write=True)
        if lv is None:
            return
        op = self.rng.choice(('+=', '+=', '-=', '-=', '*=', '/=', '%=', '&=', '|=', '^=',
                              '<<=', '>>='))
        if op in ('<<=', '>>=') and self.rng.random() < 0.6:
            rhs = self.small(0, 17)
        elif op in ('/=', '%=') and self.rng.random() < 0.6:
            rhs = self.small(1, 50)
        else:
            rhs = self.gen_expr(c, depth - 1)
        b.stmts.append(S('expr', [self.compound(lv, rhs, op)]))

    def st_incdec(self, c, depth, b):
        lv = self.gen_lvalue(c, depth, write=True)
        if lv is None:
            return
        op = self.rng.choice(('++', '--'))
        if not self.on('widelocalinc') and lv.op == 'var' and ty(lv).bits == 32 \
                and lv.a.storage != 'global':
            op = '--'
        indexed = lv.op in ('idx', 'pidx') or (lv.op == 'fld' and lv.a.dims)
        if not self.on('wideidxincdec') and indexed and ty(lv).bits == 32:
            b.stmts.append(S('expr', [self.mk('asg', [lv, self.small(1, 1)], op[0] + '=')]))
            return
        b.stmts.append(S('expr', [self.mk('incdec', [lv], a=(op, self.rng.random() < 0.5))]))

    def st_if(self, c, depth, b):
        r = self.rng
        cond = self.gen_cond(c, min(depth, 2))
        # with `nestedifelse` off an `if` inside an `if` gets no `else`
        bare = c.in_if and not self.on('nestedifelse')
        c.in_if += 1
        then = self.gen_block(c, depth - 1, r.randint(1, 3), decls=r.random() < 0.3)
        blocks = [then]
        if r.random() < 0.45 and not bare:
            blocks.append(self.gen_block(c, depth - 1, r.randint(1, 2), decls=r.random() < 0.2))
        c.in_if -= 1
        s = S('if', [cond], blocks)
        if not self.on('wordarm') and word_arm(s):
            del s.b[1:]
        if not self.on('bytearm') and byte_arm(s):
            # keep the assignment, lose the other arm
            del s.b[1:]
        b.stmts.append(s)

    def loop_bound(self, c, b, n):
        """(bound, slack): a constant n, or a protected local set to a value in
        n..n+slack just before the loop."""
        r = self.rng
        if r.random() < 0.5 or not self.on('varbound'):
            return self.small(n, n), 0
        t = self.int_type()
        d = self.new_local(c, 'n', t, self.small(0, 0))
        c.prot.add(d)
        c.fresh()
        base = self.gen_expr(c, 1)
        value = self.mk('bin', [self.mk('bin', [base, self.small(3, 3)], '&'),
                                self.small(n, n)], '+')
        value = self.stored(value, t, 'local')
        b.stmts.append(S('expr', [self.mk('asg', [self.mk('var', a=d), value], '=')]))
        c.ints.append(d)
        return self.mk('var', a=d), 3

    def loop_body(self, c, depth, counter=None, hi=None):
        r = self.rng
        mark = c.mark()
        if counter is not None:
            counter.rng = hi
            c.ints.append(counter)
            c.counters.append(counter)
        c.loop += 1
        outer, c.in_if = c.in_if, 0
        body = self.gen_block(c, depth - 1, r.randint(1, 3), decls=r.random() < 0.3)
        c.in_if = outer
        c.loop -= 1
        c.release(mark)
        return body

    def st_for(self, c, depth, b):
        r = self.rng
        t = self.int_type()
        lo = r.randint(0, 3)
        n = r.randint(1, 5)
        stride = 1
        if self.on('stride'):
            x = r.random()
            if x < 0.3:
                stride, n = r.randint(2, 7), r.randint(2, 12)
            elif x < 0.45 and not c.loop:
                # an outermost loop may run long enough to cross a large object
                n = r.randint(10, 40)
        hi = lo + n * stride
        # with `armfordecl` off a `for` declares its counter only when it is
        # directly in the function body, not inside any other statement
        c99 = self.on('c99for') and r.random() < 0.35 \
            and (self.on('armfordecl') or not c.arm)
        down = r.random() < 0.35
        if c99:
            d = Decl(c.name('i'), t, 'block', cname=self.spelled(t))
        else:
            d = self.new_local(c, 'i', t, self.small(0, 0))
        c.prot.add(d)
        var = lambda: self.mk('var', a=d)
        by = lambda: self.small(stride, stride)
        if not down:
            bound, slack = self.loop_bound(c, b, hi)
            start = self.small(lo, lo)
            x = r.random()
            if x < 0.6:
                test = self.mk('bin', [var(), bound], '<')
            elif x < 0.8 and (stride == 1 or bound.op == 'const'):
                # a stride only lands on a bound it divides
                test = self.mk('bin', [var(), bound], '!=')
            elif bound.op == 'const':
                bound.a -= 1
                test = self.mk('bin', [var(), bound], '<=')
            else:
                test = self.mk('bin', [var(), bound], '<')
            if stride == 1:
                steps = [self.mk('incdec', [var()], a=('++', False)),
                         self.mk('incdec', [var()], a=('++', True)),
                         self.mk('asg', [var(), by()], '+='),
                         self.mk('asg', [var(), self.mk('bin', [var(), by()], '+')], '=')]
            else:
                steps = [self.mk('asg', [var(), self.mk('bin', [var(), by()], '+')], '=')]
                if self.on('peepsum') or t.bits != 16:
                    steps.append(self.mk('asg', [var(), by()], '+='))
            step = r.choice(steps)
            top = hi - 1 + slack
        else:
            start = self.small(hi, hi)
            x = r.random()
            if x < 0.5 or not t.signed:
                test = self.mk('bin', [var(), self.small(lo, lo)], '>' if x < 0.4 else '!=')
                top = hi
            else:
                test = self.mk('bin', [var(), self.small(lo, lo)], '>=')
                top = hi
            if stride == 1:
                steps = [self.mk('incdec', [var()], a=('--', False)),
                         self.mk('incdec', [var()], a=('--', True)),
                         self.mk('asg', [var(), by()], '-=')]
            else:
                steps = [self.mk('asg', [var(), by()], '-='),
                         self.mk('asg', [var(), self.mk('bin', [var(), by()], '-')], '=')]
            step = r.choice(steps)
        if c99:
            d.init = start
            init = None
        else:
            init = self.mk('asg', [var(), start], '=')
        second = None
        if not c99 and self.on('forcomma') and r.random() < 0.25:
            # a second counter, set and stepped by comma operators
            second = self.new_local(c, 'cm', r.choice((I16, U16) + (
                (I8, U8) if self.on('i8') else ())), self.small(0, 0))
            c.prot.add(second)
            other = lambda: self.mk('var', a=second)
            init = self.mk('comma', [init, self.mk('asg', [other(), self.small(0, 20)], '=')])
            step = self.mk('comma', [step, self.mk('incdec', [other()],
                                                   a=(r.choice(('++', '--')), True))])
            mark = c.mark()
            c.ints.append(second)
        body = self.loop_body(c, depth, d, top)
        if second is not None:
            c.release(mark)
        b.stmts.append(S('for', [init, test, step], [body], a=d if c99 else None))

    def counter_type(self):
        """Type for a loop counter stepped inside the loop condition. With
        `nestedwideless` off it is never 32 bits wide."""
        t = self.int_type()
        while t.bits == 32 and not self.on('nestedwideless'):
            t = self.int_type()
        return t

    def st_while(self, c, depth, b):
        r = self.rng
        t = self.counter_type()
        n = r.randint(1, 5)
        d = self.new_local(c, 'w', t, self.small(0, 0))
        c.prot.add(d)
        var = lambda: self.mk('var', a=d)
        if r.random() < 0.5:
            b.stmts.append(S('expr', [self.mk('asg', [var(), self.small(n, n)], '=')]))
            post = self.mk('incdec', [var()], a=('--', False))
            test = self.mk('bin', [post, self.small(0, 0)], '>' if r.random() < 0.5 else '!=')
            body = self.loop_body(c, depth)
        else:
            b.stmts.append(S('expr', [self.mk('asg', [var(), self.small(0, 0)], '=')]))
            bound, _ = self.loop_bound(c, b, n)
            post = self.mk('incdec', [var()], a=('++', False))
            test = self.mk('bin', [post, bound], '<')
            body = self.loop_body(c, depth)
        b.stmts.append(S('while', [test], [body]))

    def st_do(self, c, depth, b):
        r = self.rng
        t = self.counter_type()
        n = r.randint(1, 5)
        d = self.new_local(c, 'd', t, self.small(0, 0))
        c.prot.add(d)
        var = lambda: self.mk('var', a=d)
        b.stmts.append(S('expr', [self.mk('asg', [var(), self.small(0, 0)], '=')]))
        bound, slack = self.loop_bound(c, b, n)
        pre = self.mk('incdec', [var()], a=('++', True))
        test = self.mk('bin', [pre, bound], '<')
        body = self.loop_body(c, depth, d, n - 1 + slack)
        b.stmts.append(S('do', [test], [body]))

    def st_switch(self, c, depth, b):
        r = self.rng
        x = r.random()
        base = self.gen_expr(c, min(depth, 2))
        if self.on('wideswitch') and r.random() < 0.3:
            ctrl, values = self.wide_control(base)
        elif x < 0.5:
            mask = r.choice((3, 7, 15))
            ctrl = self.mk('bin', [base, self.small(mask, mask)], '&')
            values = list(range(mask + 1))
        elif x < 0.8:
            m = r.randint(3, 7)
            ctrl = self.mk('bin', [base, self.small(m, m)], '%')
            values = list(range(-(m - 1), m))
        else:
            ctrl = self.mk('cast', [base], t=r.choice((I8, U8)))
            values = [-128, -2, -1, 0, 1, 2, 3, 10, 100, 127, 128, 200, 255]
            values = [v for v in values if ctrl.t.lo <= v <= ctrl.t.hi]
        r.shuffle(values)
        ncase = r.randint(2, min(5, len(values)))
        cases, blocks = [], []
        pos = 0
        for _ in range(ncase):
            k = 1 if r.random() < 0.8 else 2
            labels = values[pos:pos + k]
            pos += k
            if not labels:
                break
            cases.append((labels, r.random() < 0.75))
            blocks.append(self.gen_block(c, depth - 1, r.randint(1, 2), case=True))
        if r.random() < 0.7:
            at = r.randint(0, len(cases))
            cases.insert(at, (None, r.random() < 0.75))
            blocks.insert(at, self.gen_block(c, depth - 1, r.randint(1, 2), case=True))
        b.stmts.append(S('switch', [ctrl], blocks, a=cases))

    def wide_control(self, base):
        """(control, case values) for a switch over values a byte cannot
        hold: `first + (base & mask) * gap` in a 16- or 32-bit type, so the
        cases are dense from an offset or spread far apart."""
        r = self.rng
        t = self.pick([(I16, 3), (U16, 3), (I32, 3 if self.on('i32') else 0),
                       (U32, 2 if self.on('i32') else 0)])
        mask = r.choice((3, 7))
        gaps = [1, 1, 2, 3, 10, 100, 255, 256, 257, 1000, 4096]
        if t.bits == 32:
            gaps += [10000, 65535, 65536, 100000, 0x1000000]
        gap = r.choice(gaps)
        # an unsigned 32-bit case stays below 2^31, where its decimal
        # spelling has the same type for both compilers
        top = min(t.hi, (1 << 31) - 1) - mask * gap
        low = t.lo + 1 if t.signed else 0   # the most negative value is not one literal
        for _ in range(8):
            first = t.wrap(r.choice(POOL))
            if low <= first <= top:
                break
        else:
            first = r.randint(low, top)
        wide = I32 if t.signed else U32
        scaled = self.mk('bin', [
            self.mk('cast', [self.mk('bin', [base, self.small(mask, mask)], '&')], t=wide),
            self.mk('const', a=gap, t=wide)], '*')
        ctrl = self.mk('bin', [scaled, self.mk('const', a=first, t=wide)], '+')
        if t is not wide:
            ctrl = self.mk('cast', [ctrl], t=t)
        return ctrl, [first + i * gap for i in range(mask + 1)]

    def st_block(self, c, depth, b):
        r = self.rng
        b.stmts.append(S('block', b=[self.gen_block(c, depth - 1, r.randint(1, 3),
                                                    decls=r.randint(1, 2))]))

    def jump_cond(self, c):
        """The condition of a conditional jump, or None when only one that
        folds to a constant could be made and `constjump` is off."""
        for _ in range(8):
            cond = self.gen_cond(c, 1)
            if self.on('constjump') or not is_constant(cond):
                return cond
        return None

    def st_brk(self, c, depth, b):
        cond = self.jump_cond(c)
        if cond is None:
            return self.st_assign(c, depth, b)
        inner = Block()
        inner.stmts.append(S(self.rng.choice(('break', 'continue'))))
        b.stmts.append(S('if', [cond], [inner]))

    def returned(self, fn, e):
        """e as the operand of `return` in fn. With `blockret` off a
        nested-block object returned to an 8-bit type goes through a cast."""
        if not self.on('blockret') and block_return(fn.ret, e):
            return self.mk('cast', [e], t=fn.ret)
        return e

    def st_ret(self, c, depth, b):
        if c.fn.ret is None or not is_int(c.fn.ret):
            return
        cond = self.jump_cond(c)
        if cond is None:
            return self.st_assign(c, depth, b)
        inner = Block()
        c.fresh()
        inner.stmts.append(S('ret', [self.returned(c.fn, self.gen_expr(c, min(depth, 2)))]))
        b.stmts.append(S('if', [cond], [inner]))

    def st_goto(self, c, depth, b):
        cond = self.jump_cond(c)
        if cond is None:
            return self.st_assign(c, depth, b)
        c.labels += 1
        # a label name is unique in the program unless `duplabel` is on
        label = 'L%d' % c.labels if self.on('duplabel') else '%s_L%d' % (c.fn.name, c.labels)
        b.stmts.append(S('goto', [cond], a=label))
        for _ in range(self.rng.randint(1, 2)):
            self.st_assign(c, depth - 1, b)
        b.stmts.append(S('label', a=label))

    def st_scopy(self, c, depth, b):
        dst = self.struct_lvalue(c, depth, write=True)
        if dst is None:
            return self.st_assign(c, depth, b)
        st = ty(dst)
        if self.on('clit') and st.name != 'S2' and not st.union and self.rng.random() < 0.3:
            b.stmts.append(S('expr', [self.mk('asg', [dst, self.slit(c, st)], '=')]))
            return
        srcs = [f for f in self.struct_fns if f.ret is st]
        args = None
        if srcs and not c.pure and dst.op == 'var' and self.rng.random() < 0.6:
            # the callee may store to globals, so the destination must need no
            # evaluation of its own
            f = self.rng.choice(srcs)
            args = self.call_args(c, f, depth)
        if args is not None:
            src = self.mk('call', args, a=f)
        else:
            src = None
            for _ in range(8):
                cand = self.struct_lvalue(c, depth, write=False)
                if cand is not None and ty(cand) is st:
                    src = cand
                    break
            if src is None:
                return self.st_assign(c, depth, b)
        b.stmts.append(S('expr', [self.mk('asg', [dst, src], '=')]))

    def st_walk(self, c, depth, b):
        r = self.rng
        arrs = [d for d in c.arrs if len(d.dims) == 1
                and (not c.pure or d.storage != 'global')]
        if not arrs:
            return self.st_assign(c, depth, b)
        arr = r.choice(arrs)
        blk = Block()
        first = self.mk('addr', [self.small(0, 0)], a=(arr, arr.dims[0]))
        targets = [d for d in c.ints if c.can_write(d) and d.storage != 'global'
                   and not d.addr_taken]
        # a body runs once per element, so a large array is only summed
        # unless this is the outermost loop
        summed = bool(targets) and (r.random() < 0.5 or (arr.dims[0] > 16 and c.loop))
        if not summed and arr.dims[0] > 16 and c.loop:
            return self.st_assign(c, depth, b)
        forms = self.on('ptrforms')
        back = forms and summed and r.random() < 0.4
        q = Decl(c.name('q'), PtrType(arr.t), 'block',
                 init=self.mk('aend', a=arr) if back else first)
        q.tgt_local = arr.storage != 'global'
        end = Decl(c.name('e'), PtrType(arr.t), 'block',
                   init=first if back else self.mk('aend', a=arr))
        blk.decls += [q, end]
        c.prot.update((q, end))
        rel = ('>' if back else '<') if forms and r.random() < 0.3 else '!='
        test = self.mk('bin', [self.mk('var', a=q), self.mk('var', a=end)], rel)
        if summed:
            acc = r.choice(targets)
            # backwards the pointer steps before the read: `*--q`
            bump = self.mk('incdec', [self.mk('var', a=q)],
                           a=('--', True) if back else ('++', False))
            op = r.choice(('+=', '^=', '|=', '-='))
            body = Block()
            elem = self.mk('deref', [bump])
            body.stmts.append(S('expr', [self.mk('asg', [
                self.mk('var', a=acc), self.bool_sum_operand(acc.t, elem, op)],
                op)]))
            blk.stmts.append(S('while', [test], [body]))
        else:
            mark = c.mark()
            c.walk.append(q)
            c.loop += 1
            body = self.gen_block(c, depth - 1, r.randint(1, 2))
            c.loop -= 1
            c.release(mark)
            step = self.mk('incdec', [self.mk('var', a=q)], a=('++', r.random() < 0.5))
            blk.stmts.append(S('for', [None, test, step], [body]))
        b.stmts.append(S('block', b=[blk]))

    def st_ptrstep(self, c, depth, b):
        """A block with a pointer of its own into an array, stepped inside the
        expressions that read or store through it: `*++q`, `*q--`, `*(q += n)`,
        `*++*qq` and the value of `*++q = e`. The block tracks where the
        pointer stands, so every access stays inside the first elements of the
        array. A stepping lvalue is only ever assigned with `=`: a compound
        assignment or repair may duplicate the lvalue and so its side effect."""
        r = self.rng
        arrs = [d for d in c.arrs if len(d.dims) == 1 and d.vla is None and is_int(d.t)
                and d.dims[0] >= 4 and c.can_write(d)]
        targets = [d for d in c.ints if c.can_write(d) and d.storage != 'global'
                   and not d.addr_taken]
        if not arrs or not targets:
            return self.st_assign(c, depth, b)
        arr = r.choice(arrs)
        span = min(arr.dims[0], 8)
        pos = r.randint(0, 1)
        blk = Block()
        q = Decl(c.name('sq'), PtrType(arr.t), 'block',
                 init=self.mk('addr', [self.small(pos, pos)], a=(arr, arr.dims[0] - pos)))
        q.valid, q.tgt_local = arr.dims[0] - pos, arr.storage != 'global'
        c.prot.add(q)
        blk.decls.append(q)
        qq = None
        if self.on('ptrforms') and r.random() < 0.5:
            qq = Decl(c.name('sqq'), PtrType(q.t), 'block', init=self.mk('addrof', a=q))
            qq.tgt_local = q.tgt_local
            q.addr_taken = True
            c.prot.add(qq)
            blk.decls.append(qq)
        var = lambda d: self.mk('var', a=d)
        step = lambda lv, op, prefix: self.mk('incdec', [lv], a=(op, prefix))
        for _ in range(r.randint(2, 5)):
            c.fresh()
            forms = ['store', 'pidx', 'bump']
            if pos < span - 1:
                forms += ['pre', 'post', 'plus', 'asgpre', 'asgplus']
                if qq is not None:
                    forms += ['qqpre', 'qqstore']
            if pos > 0:
                forms += ['pre-', 'post-', 'minus']
            form = r.choice(forms)
            acc = r.choice(targets)
            c.used.add(acc)         # nothing in the statement may step it
            value = self.gen_expr(c, min(depth, 2))
            op = r.choice(('=', '+=', '^=', '-='))
            value = self.bool_sum_operand(arr.t, value, op)
            if form == 'store':
                x = self.mk('asg', [self.mk('deref', [var(q)]), value], op)
            elif form == 'pidx':
                x = self.mk('asg', [self.mk('pidx', [self.small(0, span - 1 - pos)], a=q),
                                    value], op)
            elif form == 'bump':
                x = step(self.mk('deref', [var(q)]), r.choice(('++', '--')),
                         r.random() < 0.6)
            elif form in ('pre', 'post', 'pre-', 'post-'):
                down = form.endswith('-')
                x = self.mk('deref', [step(var(q), '--' if down else '++',
                                           form.startswith('pre'))])
                pos += -1 if down else 1
            elif form in ('plus', 'minus'):
                k = r.randint(1, span - 1 - pos) if form == 'plus' else r.randint(1, pos)
                x = self.mk('deref', [self.mk('asg', [var(q), self.small(k, k)],
                                              '+=' if form == 'plus' else '-=')])
                pos += k if form == 'plus' else -k
            elif form == 'asgpre':
                x = self.mk('asg', [self.mk('deref', [step(var(q), '++', True)]), value], '=')
                pos += 1
            elif form == 'asgplus':
                k = r.randint(1, span - 1 - pos)
                x = self.mk('asg', [self.mk('deref', [self.mk('asg', [
                    var(q), self.small(k, k)], '+=')]), value], '=')
                pos += k
            elif form == 'qqpre':
                x = self.mk('deref', [step(self.mk('deref', [var(qq)]), '++', True)])
                pos += 1
            else:
                x = self.mk('asg', [self.deref2(qq), value], op)
            blk.stmts.append(S('expr', [self.compound(
                var(acc), x, r.choice(('=', '=', '+=', '^=', '-=')))]))
        b.stmts.append(S('block', b=[blk]))

    def st_ptr(self, c, depth, b):
        """Write through a pointer."""
        r = self.rng
        ptrs = [d for d in c.ptrs if c.can_write(d)]
        sptrs = [d for d in c.sptrs if c.can_write(d)]
        pptrs = [d for d in c.pptrs if c.can_write(d)]
        if pptrs and r.random() < 0.3:
            lv = self.deref2(r.choice(pptrs))
        elif ptrs and (not sptrs or r.random() < 0.6):
            d = r.choice(ptrs)
            if r.random() < 0.5:
                lv = self.mk('deref', [self.mk('var', a=d)])
            else:
                lv = self.mk('pidx', [self.gen_index(c, depth, d.valid)], a=d)
        elif sptrs:
            d = r.choice(sptrs)
            lv = self.field_of(c, depth, self.mk('deref', [self.mk('var', a=d)]), d.t.to)
        else:
            return self.st_assign(c, depth, b)
        op = r.choice(('=', '=', '+=', '^=', '-='))
        b.stmts.append(S('expr', [self.compound(lv, self.gen_expr(c, depth), op)]))

    def call_args(self, c, f, depth):
        args = []
        for p in f.params:
            arg = None
            if isinstance(p.t, PtrType):
                arg = self.ptr_arg(c, p)
            elif isinstance(p.t, StructType):
                if self.on('clit') and p.t.name != 'S2' and not p.t.union \
                        and self.rng.random() < 0.25:
                    args.append(self.slit(c, p.t))
                    continue
                for _ in range(8):
                    cand = self.struct_lvalue(c, depth, write=False)
                    if cand is not None and ty(cand) is p.t:
                        arg = cand
                        break
            else:
                arg = self.gen_expr(c, min(depth, 2))
            if arg is None:
                return None
            args.append(arg)
        return args

    def ptr_arg(self, c, p, constant=False):
        """A pointer to global storage with at least p.valid elements."""
        r = self.rng
        to = p.t.to
        index = (lambda n: self.small(0, n - 1)) if constant \
            else (lambda n: self.gen_index(c, 1, n))
        if isinstance(to, StructType):
            opts = [d for d in c.svars if d.t is to and d.storage == 'global']
            arrs = [d for d in c.sarrs if d.t is to and d.storage == 'global']
            if arrs and (not opts or r.random() < 0.5):
                d = r.choice(arrs)
                return self.mk('addr', [index(d.dims[0])], a=(d, 1))
            if opts:
                return self.mk('addrof', a=r.choice(opts))
            return None
        arrs = [d for d in c.arrs if d.t is to and len(d.dims) == 1 and d.dims[0] >= p.valid
                and d.storage == 'global']
        if not arrs:
            return None
        d = r.choice(arrs)
        return self.mk('addr', [index(d.dims[0] - p.valid + 1)], a=(d, p.valid))

    def st_call(self, c, depth, b):
        r = self.rng
        f = r.choice(self.impure_fns)
        args = self.call_args(c, f, depth)
        if args is None:
            return self.st_assign(c, depth, b)
        call = self.mk('call', args, a=f)
        if f.ret is None or not is_int(f.ret):
            if f.ret is None:
                b.stmts.append(S('expr', [call]))
            else:
                dsts = [d for d in c.svars if d.t is f.ret and c.can_write(d)]
                if not dsts:
                    return self.st_assign(c, depth, b)
                b.stmts.append(S('expr', [self.mk('asg', [self.mk('var', a=r.choice(dsts)),
                                                         call], '=')]))
            return
        simple = [d for d in c.ints if c.can_write(d) and d not in c.used]
        local = [d for d in simple if d.storage != 'global' and not d.addr_taken]
        x = r.random()
        if x < 0.5 and simple:
            dst = r.choice(simple)
            b.stmts.append(S('expr', [self.mk('asg', [
                self.mk('var', a=dst), self.stored(call, dst.t, dst.storage)], '=')]))
        elif x < 0.7 and local:
            op = r.choice(('+=', '^=', '-=', '|='))
            lv = self.mk('var', a=r.choice(local))
            b.stmts.append(S('expr', [self.mk('asg', [lv, self.bool_sum_operand(
                ty(lv), call, op)], op)]))
        elif x < 0.9:
            other = self.mk('var', a=r.choice(local)) if local and r.random() < 0.5 \
                else self.const()
            cond = self.mk('bin', [call, other], r.choice(CMP))
            c.in_if += 1
            then = self.gen_block(c, depth - 1, r.randint(1, 2))
            c.in_if -= 1
            b.stmts.append(S('if', [cond], [then]))
        else:
            b.stmts.append(S('expr', [call]))

    def value_fns(self):
        """Impure helpers that return an integer."""
        return [f for f in self.impure_fns if f.ret is not None and is_int(f.ret)]

    def impure_call(self, c, depth):
        fns = self.value_fns()
        for _ in range(4):
            f = self.rng.choice(fns)
            args = self.call_args(c, f, depth)
            if args is not None:
                return self.mk('call', args, a=f)
        return None

    def nested_call(self, c, depth):
        """`outer(…, inner(…), …)` with an impure inner call. The order in
        which arguments are evaluated is unspecified, so the other arguments
        are constants, constant addresses, or locals that no callee can
        reach and the inner call's own arguments do not modify."""
        r = self.rng
        outers = [f for f in self.pure_fns + self.value_fns()
                  if f.ret is not None and is_int(f.ret)
                  and any(is_int(p.t) for p in f.params)
                  and all(is_int(p.t) or isinstance(p.t, PtrType) for p in f.params)]
        if not outers:
            return None
        outer = r.choice(outers)
        at = r.choice([i for i, p in enumerate(outer.params) if is_int(p.t)])
        locals_ = [d for d in c.ints if d.storage != 'global' and not d.static
                   and not d.addr_taken and d not in c.banned]
        args = []
        for i, param in enumerate(outer.params):
            if i == at:
                args.append(None)
            elif isinstance(param.t, PtrType):
                arg = self.ptr_arg(c, param, constant=True)
                if arg is None:
                    return None
                args.append(arg)
            elif locals_ and r.random() < 0.6:
                d = r.choice(locals_)
                c.used.add(d)
                args.append(self.mk('var', a=d))
            else:
                args.append(self.const())
        inner = self.impure_call(c, depth)
        if inner is None:
            return None
        args[at] = inner
        if outer.via_ptr and not self.on('ptrcallconv'):
            args = [self.mk('cast', [a], t=param.t) for a, param in zip(args, outer.params)]
        return self.mk('call', args, a=outer)

    def cond_arm(self, e):
        if not self.on('bfcondcall') and is_bitfield(e) and not e.a.t.signed and 0 < e.a.bf < 16:
            return self.mk('cast', [e], t=I16)
        return e

    def st_xcall(self, c, depth, b):
        """An impure call inside a larger expression, at a place where the
        language fixes when it runs: an arm of `?:`, the right of `&&`, `||`
        or `,`, or an argument of another call. Elsewhere its order against
        the reads of the globals it may store to would be unspecified."""
        r = self.rng
        form = r.choice(('cond', 'cond', 'and', 'or', 'comma', 'nest', 'nest'))
        logic = False
        if form == 'nest':
            value = self.nested_call(c, depth)
        else:
            value = None
            first = self.impure_call(c, depth)
            if first is not None and form == 'cond':
                test = self.gen_cond(c, 1)
                other = self.impure_call(c, depth) if r.random() < 0.6 else None
                arms = [first, self.cond_arm(other or self.gen_expr(c, 1))]
                r.shuffle(arms)
                value = self.mk('cond', [test] + arms)
            elif first is not None and form == 'comma':
                value = self.mk('comma', [first, self.impure_call(c, depth)
                                          or self.gen_expr(c, 1)])
            elif first is not None:
                left = self.impure_call(c, depth) if r.random() < 0.4 else None
                right = self.mk('bin', [first, self.const()], r.choice(CMP))
                value = self.mk('bin', [left or self.gen_cond(c, 1), right],
                                '&&' if form == 'and' else '||')
                logic = True
        if value is None:
            return self.st_assign(c, depth, b)
        simple = [d for d in c.ints if c.can_write(d) and d not in c.used]
        # a stored `&&` may be steered into `&`, which fixes no order
        storable = not logic or (self.on('logicinit') and self.on('logicbyteinit'))
        x = r.random()
        if x < 0.6 and simple and storable:
            dst = r.choice(simple)
            b.stmts.append(S('expr', [self.mk('asg', [
                self.mk('var', a=dst), self.stored(value, dst.t, dst.storage)], '=')]))
        elif x < 0.9 or not storable:
            cond = value if logic else self.mk('bin', [value, self.const()], r.choice(CMP))
            c.in_if += 1
            then = self.gen_block(c, depth - 1, r.randint(1, 2))
            c.in_if -= 1
            b.stmts.append(S('if', [cond], [then]))
        else:
            b.stmts.append(S('expr', [value]))

    def st_bgoto(self, c, depth, b):
        """A loop made of a label and a conditional jump back to it."""
        r = self.rng
        n = r.randint(2, 6)
        d = self.new_local(c, 'j', self.counter_type(), self.small(0, 0))
        c.prot.add(d)
        var = lambda: self.mk('var', a=d)
        b.stmts.append(S('expr', [self.mk('asg', [var(), self.small(0, 0)], '=')]))
        c.labels += 1
        label = 'B%d' % c.labels if self.on('duplabel') else '%s_B%d' % (c.fn.name, c.labels)
        b.stmts.append(S('label', a=label))
        mark = c.mark()
        d.rng = n - 1
        c.ints.append(d)
        c.counters.append(d)
        for _ in range(r.randint(1, 3)):
            self.gen_stmt(c, depth - 1, b)
        c.release(mark)
        c.fresh()
        again = self.mk('bin', [self.mk('incdec', [var()], a=('++', True)),
                                self.small(n, n)], '<')
        b.stmts.append(S('goto', [again], a=label))

    # ---- functions

    def locals_for(self, c, fn, n):
        r = self.rng
        for _ in range(n):
            t = self.obj_type()
            c.fresh()
            init, later = self.initialiser(c, t, self.gen_expr(c, 1), 'local')
            d = self.new_local(c, 'l', t, init)
            # a pure helper keeps no state, so calls to it can be reordered
            d.static = not c.pure and self.on('static') and r.random() < 0.06
            if d.static:
                d.init = self.value(t)
            else:
                self.assign_after(fn.body, d, later)
            c.ints.append(d)
        if r.random() < 0.5 and self.on('localarr'):
            t = self.int_type()
            n = r.choice((2, 4, 8))
            if self.on('bigobj') and r.random() < 0.25:
                # a frame the index register's displacement cannot span
                n = r.choice((40, 70, 100))
            d = Decl(c.name('v'), t, 'local', dims=(n,), init=self.init_value(t, (n,)))
            fn.body.decls.append(d)
            c.arrs.append(d)
            if r.random() < 0.6 and self.on('ptr'):
                valid = r.choice((1, 2)) if n == 2 else r.choice((1, 2, 4))
                p = Decl(c.name('p'), PtrType(t), 'local',
                         init=self.mk('addr', [self.small(0, n - valid)], a=(d, valid)))
                p.valid, p.tgt_local = valid, True
                c.prot.add(p)
                fn.body.decls.append(p)
                c.ptrs.append(p)
                self.pointer_to(c, fn, p)
        if r.random() < 0.35 and self.on('struct'):
            st = r.choice(self.prog.structs)
            d = Decl(c.name('t'), st, 'local', init=self.init_value(st, ()))
            fn.body.decls.append(d)
            c.svars.append(d)
        if not c.pure and r.random() < 0.5 and self.on('ptr'):
            arrs = [g for g in self.prog.globals if g.dims and len(g.dims) == 1
                    and is_int(g.t)]
            g = r.choice(arrs)
            valid = r.choice((1, 2, 4))
            p = Decl(c.name('p'), PtrType(g.t), 'local',
                     init=self.mk('addr', [self.gen_index(c, 1, g.dims[0] - valid + 1)],
                                  a=(g, valid)))
            p.valid = valid
            c.prot.add(p)
            fn.body.decls.append(p)
            c.ptrs.append(p)
            self.pointer_to(c, fn, p)
        if self.on('clit') and r.random() < 0.3:
            c.fresh()
            fn.body.decls.append(self.clit_pointer(c, 'local'))

    def pointer_to(self, c, fn, p):
        """Sometimes declare a pointer to the local pointer p, which then
        has its address taken and is reached through two dereferences."""
        if not self.on('ptrforms') or self.rng.random() >= 0.4:
            return
        pp = Decl(c.name('pp'), PtrType(p.t), 'local', init=self.mk('addrof', a=p))
        pp.tgt_local = p.tgt_local
        p.addr_taken = True
        c.prot.add(pp)
        fn.body.decls.append(pp)
        c.pptrs.append(pp)

    def params_for(self, c, fn, n, pointers):
        r = self.rng
        targets = sorted({g.t for g in self.prog.globals
                          if is_int(g.t) and len(g.dims) == 1 and g.dims[0] >= 4},
                         key=lambda t: t.name)
        ptr = pointers and self.on('ptr')
        sptr = ptr and self.on('struct')
        sval = pointers and self.on('struct') and self.on('structval')
        for i in range(n):
            x = r.random()
            if ptr and x < 0.12:
                t = r.choice(targets)
                d = Decl('x%d' % i, PtrType(t), 'param')
                d.valid = r.choice((1, 2, 4))
                self.array_form(d)
                c.prot.add(d)
                c.ptrs.append(d)
            elif sptr and 0.12 <= x < 0.2:
                d = Decl('x%d' % i, PtrType(r.choice(self.prog.structs)), 'param')
                self.array_form(d)
                c.prot.add(d)
                c.sptrs.append(d)
            elif sval and 0.2 <= x < 0.27:
                st = r.choice(self.prog.structs)
                d = Decl('x%d' % i, st, 'param')
                c.svars.append(d)
            else:
                t = self.obj_type()
                d = self.int_param(c, fn, i, t, self.spelled(t))
            fn.params.append(d)

    def array_form(self, d):
        """Sometimes declare pointer parameter d as an array, which is
        adjusted to the pointer: `a[]`, `a[4]`, `a[static 4]`, `a[const 4]`.
        Callers pass at least d.valid elements, as `static` promises."""
        if self.on('arrparam') and self.rng.random() < 0.5:
            d.form = self.rng.choice(('[]', '[%d]', '[static %d]', '[const %d]'))
            if '%' in d.form:
                d.form %= d.valid

    def calling(self, fn, chance):
        """Sometimes define fn old-style, or pass it to a function that
        calls it through the parameter."""
        r = self.rng
        if fn.via_ptr:
            return
        if self.on('oldstyle') and r.random() < chance:
            fn.old = True
            for d in fn.params:
                if d.form and d.form not in ('[]', '[%d]' % d.valid):
                    d.form = '[]'       # `static` and qualifiers need a prototype
        elif self.on('callback') and fn.kind in ('pure', 'impure') and fn.ret is not None \
                and is_int(fn.ret) and all(is_int(d.t) for d in fn.params) \
                and r.random() < 0.3:
            fn.callback = r.choice(('ptr', 'fn'))

    def int_param(self, c, fn, i, t, cname):
        d = Decl('x%d' % i, t, 'param', cname=cname)
        if t.bits == 32 and not self.on('widehelperparam'):
            # with this off a 32-bit parameter is only read through a
            # local copy (BUG-020 needs the parameter itself)
            copy_ = Decl('y%d' % i, t, 'local', init=self.mk('var', a=d),
                         cname=self.spelled(t))
            fn.body.decls.append(copy_)
            c.ints.append(copy_)
        else:
            c.ints.append(d)
        return d

    def finish(self, c, fn):
        if fn.ret is not None and is_int(fn.ret):
            c.fresh()
            fn.body.stmts.append(S('ret', [self.gen_expr(c, 2)]))

    def gen_pure(self, n):
        r = self.rng
        fn = Func('h%d' % n, self.obj_type(), [], 'pure')
        c = self.ctx(fn, True)
        self.params_for(c, fn, r.randint(1, 4), False)
        self.locals_for(c, fn, r.randint(0, 2))
        for _ in range(r.randint(0, 3)):
            self.gen_stmt(c, 1, fn.body)
        self.finish(c, fn)
        fn.via_ptr = self.on('fnptr') and r.random() < 0.25
        self.calling(fn, 0.25)
        return fn

    def gen_table(self, n):
        """Pure helpers with one signature, called through a static table of
        pointers to them indexed by an expression. The signature is spelled
        with one name per type so every member has the table's type."""
        r = self.rng
        ret = self.int_type()
        types = [self.int_type() for _ in range(r.randint(1, 3))]
        funcs = []
        for i in range(r.choice((2, 4))):
            fn = Func('t%d_%d' % (n, i), ret, [], 'tab')
            c = self.ctx(fn, True)
            for j, t in enumerate(types):
                fn.params.append(self.int_param(c, fn, j, t, t.cname))
            self.locals_for(c, fn, r.randint(0, 1))
            for _ in range(r.randint(0, 2)):
                self.gen_stmt(c, 1, fn.body)
            self.finish(c, fn)
            funcs.append(fn)
        return Table('tab%d' % n, funcs)

    def gen_rec(self, n):
        """Bounded recursion: depth is at most 7 whatever the argument."""
        r = self.rng
        t = self.int_type()
        fn = Func('r%d' % n, t, [], 'rec')
        c = self.ctx(fn, True)
        cnt = Decl('x0', U8, 'param')
        acc = Decl('x1', t, 'param', cname=self.spelled(t))
        fn.params += [cnt, acc]
        c.ints += [cnt, acc]
        c.prot.add(cnt)
        var = lambda d: self.mk('var', a=d)
        low = lambda: self.mk('bin', [var(cnt), self.small(7, 7)], '&')
        stop = Block()
        stop.stmts.append(S('ret', [var(acc)]))
        fn.body.stmts.append(S('if', [self.mk('bin', [low(), self.small(0, 0)], '==')], [stop]))
        c.fresh()
        nxt = self.mk('cast', [self.mk('bin', [low(), self.small(1, 1)], '-')], t=U8)
        fn.body.stmts.append(S('ret', [self.mk('call', [nxt, self.gen_expr(c, 2)], a=fn)]))
        self.calling(fn, 0.25)
        return fn

    def gen_impure(self, n):
        r = self.rng
        x = r.random()
        if x < 0.15:
            ret = None
        elif x < 0.3 and self.on('struct') and self.on('structval'):
            ret = r.choice(self.prog.structs)
        else:
            ret = self.obj_type()
        fn = Func('k%d' % n, ret, [], 'impure')
        c = self.ctx(fn, False)
        self.params_for(c, fn, r.randint(1, 4), True)
        self.locals_for(c, fn, r.randint(0, 2))
        for _ in range(r.randint(1, 4)):
            self.gen_stmt(c, 1, fn.body)
        if ret is not None and not is_int(ret):
            srcs = [d for d in c.svars if d.t is ret]
            if not srcs:
                d = Decl(c.name('t'), ret, 'local', init=self.init_value(ret, ()))
                fn.body.decls.append(d)
                srcs = [d]
            fn.body.stmts.append(S('ret', [self.mk('var', a=r.choice(srcs))]))
        else:
            self.finish(c, fn)
        self.calling(fn, 0.2)
        return fn

    def gen_test(self, n):
        r = self.rng
        fn = Func('f%d' % n, self.obj_type(), [], 'test')
        fn.static = r.random() < 0.7
        c = self.ctx(fn, False)
        self.params_for(c, fn, r.randint(0, 5), True)
        self.locals_for(c, fn, r.randint(2, 6))
        for _ in range(r.randint(max(2, self.size // 2), self.size)):
            self.gen_stmt(c, self.depth, fn.body)
        self.finish(c, fn)
        self.calling(fn, 0.1)
        for _ in range(3):
            args = []
            for p in fn.params:
                if isinstance(p.t, PtrType):
                    args.append(self.ptr_arg(c, p, constant=True))
                elif isinstance(p.t, StructType):
                    cands = [g for g in self.prog.globals if g.t is p.t]
                    g = r.choice(cands)
                    if g.dims:
                        args.append(self.mk('idx', [self.small(0, g.dims[0] - 1)], a=g))
                    else:
                        args.append(self.mk('var', a=g))
                elif p.t is BOOL:
                    # the prototype converts any value to 0 or 1
                    args.append(self.mk('const', a=self.value(I16), t=I16))
                else:
                    t = p.t if p.t.bits >= 16 else (I16 if p.t.signed else U16)
                    v = p.t.wrap(self.value(p.t))
                    args.append(self.mk('const', a=t.wrap(v), t=t))
            fn.inputs.append(args)
        return fn

    def generate(self):
        r = self.rng
        self.gen_structs()
        self.gen_globals()
        funcs = self.prog.funcs
        for n in range(r.randint(2, 4)):
            fn = self.gen_pure(n) if n or r.random() < 0.6 or not self.on('rec') \
                else self.gen_rec(n)
            funcs.append(fn)
            self.pure_fns.append(fn)
        for n in range(r.choice((0, 1, 1, 2)) if self.on('fntab') else 0):
            table = self.gen_table(n)
            funcs += table.funcs
            self.pure_fns += table.funcs
            self.prog.tables.append(table)
            self.tables.append(table)
        for n in range(r.randint(1, 3)):
            fn = self.gen_impure(n)
            funcs.append(fn)
            (self.struct_fns if isinstance(fn.ret, StructType) else self.impure_fns).append(fn)
            if isinstance(fn.ret, StructType):
                self.impure_fns.append(fn)
        for n in range(self.n_tests):
            funcs.append(self.gen_test(n))
        if self.on('shadow'):
            shadow(self.prog, r, types=self.on('shadowtype'))
        finish(self.prog, r)
        return self.prog


LATE_EXTENDED = frozenset(('blockptr', 'ptrstep'))


def swarm_off(seed, extended, off, keep=0.6):
    """The extended constructs this seed's program goes without. Each
    program gets a random subset of them (swarm testing): a construct that
    dcc rejects then fails only the programs that have it, and the others
    still reach the rest of the compiler. The choice has its own random
    stream, so it does not change what the other features generate."""
    rng = random.Random('swarm:%d' % seed)
    # constructs added later are drawn last, so earlier ones keep their choice
    order = sorted(extended, key=lambda name: (name in LATE_EXTENDED, name))
    return frozenset(name for name in order
                     if rng.random() >= keep and name not in off)


def generate(seed, tests=6, size=10, depth=3, off=frozenset(), swarm=True):
    off = frozenset(off)
    if swarm:
        off |= swarm_off(seed, EXTENDED, off)
    return Gen(seed, tests, size, depth, off).generate()


def render(prog, checked=False, title=''):
    return Renderer(checked, prog.off).program(prog, title)
