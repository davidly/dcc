"""Generate small, defined programs that exercise dcc's C frontend."""
from dataclasses import dataclass
import random


@dataclass(frozen=True)
class Probe:
    name: str
    prelude: tuple[str, ...]
    expressions: tuple[str, ...]
    expected: tuple[int, ...]
    headers: tuple[tuple[str, str], ...] = ()


@dataclass(frozen=True)
class Program:
    seed: int
    probes: tuple[Probe, ...]

    def expected(self):
        return ''.join(probe.name + ' ' + ' '.join(map(str, probe.expected)) + '\n'
                       for probe in self.probes)

    def headers(self):
        return tuple(header for probe in self.probes for header in probe.headers)


def branch_probe(name, route, condition, selected, definitions, header='', marker=''):
    result = 'OR_' + name.replace('-', '_').upper()
    prelude = list(definitions)
    if route == 'elif':
        prelude.extend(('#if 0', '#elif ' + condition))
    else:
        prelude.append('#if ' + condition)
    if route == 'include':
        prelude.extend((f'#include <{header}>', '#endif', '#ifdef ' + marker))
    prelude.extend((f'#define {result} 1', '#else', f'#define {result} 0', '#endif'))
    return Probe(name, tuple(prelude), (result,), (int(selected),))


def macro_probes(seed, rng):
    for index, route in enumerate(('if', 'elif', 'include')):
        name = 'OR_SUM_' + route.upper()
        scale = rng.randint(2, 9)
        left, right = rng.randint(10, 60), rng.randint(1, 9)
        op = ('+', '-')[seed % 2]
        tail = right if op == '+' else -right
        definitions = [f'#define {name} {left} {op} {right}']
        if (seed // 4 + index) % 2:
            definitions.append(f'#define {name}_ALIAS {name}')
            name += '_ALIAS'
        selected = (seed // 2 + index) % 2 == 0
        relation = '==' if selected else '!='
        condition = f'{scale} * {name} {relation} {scale * left + tail}'
        yield branch_probe('pp-macro-' + route, route, condition, selected,
                           definitions, 'limits.h', 'CHAR_BIT')


def unsigned_probes(seed, rng):
    for index, route in enumerate(('if', 'elif', 'include')):
        negative = 2 * rng.randint(0, 15) + 1
        positive = rng.randint(1, 32)
        modulus = rng.choice((2, 4, 8, 16))
        shift = rng.randint(1, 8)
        # A power-of-two modulus gives the same residue at either host width.
        predicates = (
            f'-{negative} > {positive}U',
            f'{positive}u < -{negative}',
            f'(-{negative}U % {modulus}U) == {-negative % modulus}',
            f'(-1U >> {shift}) > 0',
        )
        variant = seed + index
        predicate = predicates[variant % len(predicates)]
        selected = variant // len(predicates) % 2 == 0
        condition = predicate if selected else f'!({predicate})'
        yield branch_probe('pp-unsigned-' + route, route, condition, selected,
                           (), 'float.h', 'FLT_RADIX')


def literal_checks(literal, value, base, suffix):
    suffix = suffix.upper()
    width = 'sizeof(long)' if 'L' in suffix else 'sizeof(int)'
    # For these magnitudes, only dcc's 16-bit int can need a wider type.
    # Derive that width from a named type so the same checks run on native clang.
    # Comparing to -1 also checks signedness at equal signed and unsigned widths.
    signed = '0' if 'U' in suffix else '1'
    if suffix == 'U' and value > 65535:
        width = '(sizeof(int) == 2 ? sizeof(unsigned long) : sizeof(unsigned int))'
    elif not suffix and value > 32767:
        if value > 65535 or base == 'decimal':
            width = '(sizeof(int) == 2 ? sizeof(long) : sizeof(int))'
        else:
            signed = '(sizeof(int) != 2)'
    return (f'(unsigned long)({literal}) == {value}UL',
            f'sizeof({literal}) == {width}',
            f'(({literal}) > -1) == {signed}')


def literal_probes(seed, rng):
    word = (32768, 65535, rng.randint(32768, 65535))[seed % 3]
    boundary = rng.choice((0, 1, 32766, 32767, 32768, 32769, 65534, 65535, 65536, 65537))
    suffix = rng.choice(('', 'u', 'U', 'l', 'L', 'ul', 'LU'))
    for group, value, ending in (('word', word, ''), ('boundary', boundary, suffix)):
        for base, spelling in (('decimal', str(value)), ('octal', f'0{value:o}'),
                               ('hex', f'0x{value:x}')):
            name = f'literal-{group}-{base}'
            literal = spelling + ending
            yield Probe(name, (), literal_checks(literal, value, base, ending), (1, 1, 1))
            macro = f'OR_{group.upper()}_{base.upper()}'
            yield Probe(name + '-macro', (f'#define {macro} {literal}',),
                        literal_checks(macro, value, base, ending), (1, 1, 1))


def rescan_probes(_seed, rng):
    index = rng.randint(1, 9)
    value = rng.randint(11, 99)
    names = (
        '#define OR_CAT(a, b) a ## b',
        '#define OR_JOIN(a, b) OR_CAT(a, b)',
        f'#define OR_SUFFIX {index}',
        f'#define OR_ITEM{index} {value}',
    )
    route = rng.choice(('if', 'elif'))
    yield branch_probe('pp-rescan', route,
                       f'OR_JOIN(OR_ITEM, OR_SUFFIX) == {value}', True, names)
    raw_value = rng.randint(3, 12)
    yield Probe('pp-raw-paste', (
        '#define OR_RAW_CAT(a, b) a ## b',
        '#define OR_RAW_TAG 9',
        f'#define OR_RAW_ITEM_OR_RAW_TAG {raw_value}',
    ), ('OR_RAW_CAT(OR_RAW_ITEM_, OR_RAW_TAG)',), (raw_value,))

    left, right = rng.randint(1, 16), rng.randint(1, 16)
    op = rng.choice(('+', '-', '*'))
    total = {'+': left + right, '-': left - right, '*': left * right}[op]
    macros = (
        f'#define OR_BIN(a, b) ((a) {op} (b))',
        '#define OR_FORWARD(f, ...) f(__VA_ARGS__)',
        '#define OR_EMPTY(a) (a + 7)',
    )
    yield branch_probe('pp-variadic', route,
                       f'OR_FORWARD(OR_BIN, {left}, {right}) == {total} && OR_EMPTY() == 7',
                       True, macros)


def constant_expression(rng, depth):
    if not depth or rng.randrange(4) == 0:
        value = rng.randint(0, 6)
        return str(value), value
    left, a = constant_expression(rng, depth - 1)
    right, b = constant_expression(rng, depth - 1)
    op = rng.choice(('+', '*', '^', '&', '|'))
    return f'({left} {op} {right})', {'+': a + b, '*': a * b, '^': a ^ b,
                                     '&': a & b, '|': a | b}[op]


def conditional_probes(_seed, rng):
    value = rng.randint(1, 31)
    first = rng.randrange(2)
    expr, expected = constant_expression(rng, 2)
    return (Probe('pp-conditional', (
        '#define OR_LIVE 1',
        f'#if {first}',
        '#define OR_RESULT 1',
        f'#elif defined(OR_LIVE) && !defined OR_MISSING && (1 ? {expr} : 1/0) == {expected}',
        f'#define OR_RESULT {value + 1}',
        '#else',
        '#define OR_RESULT 0',
        '#endif',
        '#if 0 && (1/0)',
        '#define OR_SKIPPED 1',
        '#endif',
        '#undef OR_LIVE',
        '#if defined OR_LIVE || defined(OR_SKIPPED)',
        '#define OR_CLEARED 0',
        '#else',
        '#define OR_CLEARED 1',
        '#endif',
    ), ('OR_RESULT', 'OR_CLEARED'), (1 if first else value + 1, 1)),)


def include_probes(seed, rng):
    value = rng.randint(1, 63)
    mode = rng.randrange(2)
    variant = rng.choice(('quoted', 'macro', 'guarded-macro'))
    # Prefix the names with the seed so exported programs can share a directory.
    prefix = f'oracle_{seed}_'
    outer, inner = prefix + 'outer.h', prefix + 'inner.h'
    quoted_inner = '\n'.join((
        '#ifndef OR_INNER_GUARD',
        '#define OR_INNER_GUARD',
        f'#if OR_INCLUDE_MODE == {mode}',
        f'#define OR_INCLUDED {value}',
        '#else',
        f'#define OR_INCLUDED {value + 1}',
        '#endif',
        '#endif',
        '',
    ))
    nested = (f'#include "{inner}"',) if variant == 'quoted' else (
        f'#define OR_NESTED_HEADER "{inner}"',
        '#include OR_NESTED_HEADER',
        '#undef OR_NESTED_HEADER',
    )
    quoted_outer = '\n'.join((
        '#ifndef OR_OUTER_GUARD',
        '#define OR_OUTER_GUARD',
        *nested,
        '#endif',
        '',
    ))
    repeated = (f'#include "{outer}"',) if variant != 'macro' else ()
    return (Probe(f'pp-nested-includes-{variant}', (
        f'#define OR_INCLUDE_MODE {mode}',
        f'#define OR_OUTER_HEADER "{outer}"',
        '#include OR_OUTER_HEADER',
        '#undef OR_INCLUDE_MODE',
        f'#define OR_INCLUDE_MODE {1 - mode}',
        *repeated,
        f'#include "{inner}"',
        '#ifndef OR_INCLUDED',
        '#define OR_INCLUDED 0',
        '#endif',
    ), ('OR_INCLUDED',), (value,), ((outer, quoted_outer), (inner, quoted_inner))),)


def lexical_probes(_seed, rng):
    value = rng.randint(48, 90)
    spelling = rng.choice((rf'\x{value:02x}', rf'\{value:03o}'))
    yield Probe('lex-string', (
        '#define OR_STR_RAW(x) #x',
        '#define OR_STR(x) OR_STR_RAW(x)',
        '#define OR_WORD xy',
        rf'static const char or_text[] = "{spelling}" OR_STR(OR_WORD) "\n";',
    ), ('sizeof(or_text)', 'or_text[0]', 'or_text[1]', 'or_text[2]', 'or_text[3]'),
       (5, value, ord('x'), ord('y'), 10))

    number = rng.randint(100, 200)
    line_directive = rng.choice(('#line OR_LINE_NUM', f'#line {number}'))
    yield Probe('lex-line', (
        f'#define OR_LINE_NUM {number}',
        line_directive,
        'enum { or_line_num = __LINE__ };',
        f'#if __LINE__ == {number + 1}',
        '#define OR_LINE_MATCH 1',
        '#else',
        '#define OR_LINE_MATCH 0',
        '#endif',
    ), ('or_line_num', 'OR_LINE_MATCH'), (number, 1))


def declarator_probes(_seed, rng):
    val = rng.randint(1, 40)
    index = rng.randrange(3)
    callback = rng.randrange(2)
    qualifiers = rng.choice(('const', 'static restrict', 'volatile'))
    callback_parameter = rng.choice(('OR_Call fn', 'OR_Call *fn', 'int fn(int)', 'int (*fn)(int)'))
    yield Probe('decl-callback-array', (
        'typedef int OR_Row[3];',
        'typedef int OR_Call(int);',
        'static int or_add(int x) { return x + 2; }',
        'static int or_sub(int x) { return x - 3; }',
        f'static int or_apply({callback_parameter}, int row[{qualifiers} 3]) {{',
        f'    return fn(row[{index}]);',
        '}',
        'static int or_decl(void) {',
        f'    OR_Row rows[2] = {{{{1, 2, 3}}, {{{val}, {val + 1}, {val + 2}}}}};',
        '    OR_Call *table[2] = { or_add, or_sub };',
        f'    return or_apply(table[{callback}], rows[1]);',
        '}',
    ), ('or_decl()',), (val + index + (2 if callback == 0 else -3),))

    yield Probe('decl-typedef-scope', (
        'typedef int OR_Word;',
        'static int or_typedef_scope(void) {',
        f'    OR_Word total = {val};',
        '    {',
        '        typedef signed char OR_Word;',
        '        OR_Word byte = -2;',
        '        total += byte + (int)sizeof(OR_Word);',
        '    }',
        '    return total + (sizeof(OR_Word) == sizeof(int));',
        '}',
    ), ('or_typedef_scope()',), (val,))

    yield Probe('decl-old-style', (
        'static int or_old(a, b)',
        '    int a;',
        '    long b;',
        '{',
        '    return a + (int)b;',
        '}',
    ), (f'or_old({val}, {index + 1}L)',), (val + index + 1,))


def aggregate_probes(_seed, rng):
    val = rng.randint(1, 40)
    slot = rng.randrange(4)
    other = (slot + 1) % 4
    nested = rng.choice((f'[{other}].left = {val + 2}',
                         f'[{other}] = {{ .left = {val + 2} }}'))
    yield Probe('init-designated', (
        'struct OR_Cell { int left; int right; };',
        'static struct OR_Cell or_grid[4] = {',
        f'    [{slot}] = {{ .right = {val + 1}, .left = {val} }},',
        f'    {nested}',
        '};',
        'static int or_local_init(void) {',
        f'    struct OR_Cell cells[4] = {{ [{slot}] = {{ .left = {val} }} }};',
        f'    return cells[{slot}].left + cells[{other}].right;',
        '}',
    ), (f'or_grid[{slot}].right', f'or_grid[{other}].left',
        f'or_grid[{other}].right', 'or_local_init()'), (val + 1, val + 2, 0, val))

    yield Probe('init-compound-anonymous', (
        'struct OR_Record { int tag; union { int payload; unsigned int bits; }; };',
        f'static struct OR_Record *or_record = &(struct OR_Record){{ .payload = {val}, .tag = 3 }};',
        'static int or_compound(void) {',
        f'    struct OR_Record *local = &(struct OR_Record){{ .tag = 4, .payload = {val + 1} }};',
        '    return or_record->payload + or_record->tag + local->payload + local->tag;',
        '}',
    ), ('or_compound()',), (2 * val + 8,))


def constant_probes(_seed, rng):
    width = rng.randint(2, 6)
    shift = rng.randrange(4)
    expr, expected = constant_expression(rng, 2)
    return (Probe('parse-constant-expr', (
        f'enum OR_Choice {{ OR_COUNT = {width}, OR_ICE = {expr},',
        f'                 OR_CASE = (OR_COUNT << {shift}) + (OR_ICE % 5), }};',
        'struct OR_Sized {',
        '    _Static_assert(OR_COUNT > 1, "positive dimension");',
        '    int row[OR_COUNT];',
        '};',
        f'_Static_assert(OR_ICE == {expected}, "enum expression");',
        'static int or_const(int n) {',
        '    struct OR_Sized item;',
        '    _Static_assert(sizeof item.row / sizeof(int) == OR_COUNT, "array bound");',
        '    switch (n) {',
        '        case OR_CASE: return (int)(sizeof item.row / sizeof(int));',
        '        default: return 0;',
        '    }',
        '}',
    ), ('or_const(OR_CASE)', 'or_const(OR_CASE + 1)', '(_Bool)OR_ICE'),
       (width, 0, int(expected != 0))),)


def vla_probes(_seed, rng):
    n = rng.randint(2, 5)
    cols = rng.randint(1, 4)
    row = '' if cols == 1 else f'[{cols}]'
    element = 'matrix[n - 1]' if cols == 1 else f'matrix[n - 1][{cols - 1}]'
    exit_kind = rng.choice(('fallthrough', 'continue', 'break', 'goto', 'return'))
    jump = {'continue': 'continue;', 'break': 'break;', 'goto': 'goto done;',
            'return': 'return total;'}.get(exit_kind)
    branch = (f'        if (i == 1) {jump}',) if jump else ()
    label = ('done:',) if exit_kind == 'goto' else ()
    amount = n * cols
    expected = {'fallthrough': 3 * amount + 6, 'continue': 3 * amount + 5}.get(
        exit_kind, 2 * amount + 2)
    return (Probe('parse-vla-scope', (
        'static int or_vla(int n) {',
        '    int total = 0;',
        '    int i;',
        '    for (i = 0; i < 3; ++i) {',
        '        int count = n;',
        f'        int matrix[count]{row};',
        f'        {element} = i;',
        '        ++count;',
        f'        total += (int)(sizeof matrix / sizeof(int)) + {element};',
        *branch,
        '        ++total;',
        '    }',
        *label,
        '    return total;',
        '}',
    ), (f'or_vla({n})',), (expected,)),)


# Random constant expressions. Every value an expression computes on the way
# stays inside a 16-bit int, and no operand is unsigned, so dcc and the host
# must fold it to the same number whatever the width of their int.
FOLD_MIN, FOLD_MAX = -32767, 32767
FOLD_LEAVES = (0, 1, 2, 3, 5, 7, 8, 15, 16, 31, 64, 100, 127, 128, 255, 256, 1000, 4095, 32767)


class Unfoldable(Exception):
    """An expression left the range, divided by zero or shifted too far."""


def fold_binary(op, a, b):
    if op in ('/', '%'):
        if b == 0:
            raise Unfoldable
        quotient = abs(a) // abs(b) * (1 if (a < 0) == (b < 0) else -1)
        return quotient if op == '/' else a - quotient * b
    if op in ('<<', '>>'):
        if a < 0 or not 0 <= b <= 14:
            raise Unfoldable
        return a << b if op == '<<' else a >> b
    return {'+': a + b, '-': a - b, '*': a * b, '&': a & b, '|': a | b, '^': a ^ b,
            '<': int(a < b), '>': int(a > b), '<=': int(a <= b), '>=': int(a >= b),
            '==': int(a == b), '!=': int(a != b)}[op]


def fold_leaf(rng, directive):
    value = rng.choice(FOLD_LEAVES) if rng.randrange(3) else rng.randint(0, 300)
    forms = [str(value), f'0x{value:x}', f'0{value:o}']
    if 32 < value < 127 and chr(value) not in '\'\\':
        forms.append(f"'{chr(value)}'")
    if not directive:
        if value == 1:
            forms.append('(int)sizeof(char)')
        if value == 2:
            forms.append('(int)sizeof(short)')
    return rng.choice(forms), value


def fold_expression(rng, depth, directive):
    """(text, value). directive: usable in `#if`, so no cast or sizeof."""
    if depth <= 0 or rng.randrange(5) == 0:
        return fold_leaf(rng, directive)
    sub = lambda: fold_expression(rng, depth - 1, directive)
    for _ in range(12):
        kind = rng.choice(('binary',) * 6 + ('unary', 'unary', 'logic', 'logic', 'choice',
                                             'cast', 'unevaluated'))
        try:
            if kind == 'binary':
                op = rng.choice(('+', '+', '-', '-', '*', '/', '%', '<<', '>>', '&', '|', '^',
                                 '<', '>', '<=', '>=', '==', '!='))
                (left, a), (right, b) = sub(), sub()
                text, value = f'({left} {op} {right})', fold_binary(op, a, b)
            elif kind == 'unary':
                op = rng.choice('-~!')
                operand, a = sub()
                text, value = f'({op}{operand})', {'-': -a, '~': ~a, '!': int(not a)}[op]
            elif kind == 'logic':
                op = rng.choice(('&&', '||'))
                (left, a), (right, b) = sub(), sub()
                text = f'({left} {op} {right})'
                value = int(bool(a) and bool(b)) if op == '&&' else int(bool(a) or bool(b))
            elif kind == 'choice':
                (test, a), (yes, b), (no, c) = sub(), sub(), sub()
                text, value = f'({test} ? {yes} : {no})', b if a else c
            elif kind == 'cast':
                if directive:
                    continue
                name = rng.choice(('unsigned char', 'signed char', 'char', 'short', 'int', 'long'))
                operand, a = sub()
                value = a & 255 if name == 'unsigned char' else a
                if name in ('signed char', 'char'):
                    value = (a + 128) % 256 - 128
                text = f'(({name}){operand})'
            else:
                # an operand that is never evaluated may divide by zero
                operand, a = sub()
                if rng.randrange(2):
                    text, value = f'(0 && ({operand} / 0))', 0
                else:
                    text, value = f'(1 ? {operand} : ({operand} % 0))', a
        except Unfoldable:
            continue
        if FOLD_MIN <= value <= FOLD_MAX:
            return text, value
    return fold_leaf(rng, directive)


def fold_probes(_seed, rng):
    shared_value = FOLD_MAX
    while shared_value == FOLD_MAX:     # a case label below is one more
        shared, shared_value = fold_expression(rng, rng.randint(2, 4), True)
    typed, typed_value = fold_expression(rng, rng.randint(2, 4), False)
    bound, bound_value = fold_expression(rng, 2, False)
    route = rng.choice(('if', 'elif'))
    # The preprocessor and the compiler each evaluate the same expression.
    yield branch_probe('fold-directive', route, f'{shared} == {shared_value}', True, ())
    yield Probe('fold-constant', (
        f'enum {{ OR_FOLD_SHARED = {shared}, OR_FOLD_TYPED = {typed} }};',
        f'static long or_fold_long = {typed};',
        f'static int or_fold_array[(({bound}) & 15) + 1];',
        f'struct OR_Fold {{ unsigned int bits : (({bound}) & 7) + 1; }};',
        'static int or_fold_case(int n) {',
        '    switch (n) {',
        f'        case {shared}: return 1;',
        f'        case ({shared}) + 1: return 2;',
        '        default: return 0;',
        '    }',
        '}',
        'static int or_fold_bits(void) {',
        '    struct OR_Fold field;',
        '    field.bits = 255;',
        '    return (int)field.bits;',
        '}',
    ), ('OR_FOLD_SHARED', 'OR_FOLD_TYPED', '(int)or_fold_long',
        '(int)(sizeof or_fold_array / sizeof or_fold_array[0])',
        f'or_fold_case({shared_value})', f'or_fold_case({shared_value + 1})',
        f'or_fold_case({shared_value - 1})', 'or_fold_bits()'),
       (shared_value, typed_value, typed_value, (bound_value & 15) + 1, 1, 2, 0,
        (1 << ((bound_value & 7) + 1)) - 1))


# Random macro definitions. Each body is parenthesised, so expanding a use is
# evaluating it with the definitions in force where the use appears: a macro
# redefined after the macros that mention it changes what they expand to.
def expand_value(node, macros, arguments, depth=0):
    kind = node[0]
    if kind == 'number':
        return node[1]
    if kind == 'parameter':
        return arguments[node[1]]
    if kind == 'operator':
        value = fold_binary(node[1], expand_value(node[2], macros, arguments, depth),
                            expand_value(node[3], macros, arguments, depth))
    else:
        parameters, body = macros[node[1]]
        actual = [expand_value(a, macros, arguments, depth) for a in node[2]]
        value = expand_value(body, macros, actual, depth + 1)
    if not FOLD_MIN <= value <= FOLD_MAX:
        raise Unfoldable
    return value


def expand_size(node, macros, arguments=()):
    """Characters in the full expansion, which doubles wherever a body uses
    a parameter twice; dcc holds an expanded argument in 4096."""
    kind = node[0]
    if kind == 'number':
        return 2
    if kind == 'parameter':
        return arguments[node[1]] + 2
    if kind == 'operator':
        return expand_size(node[2], macros, arguments) + expand_size(node[3], macros, arguments) + 6
    _, body = macros[node[1]]
    return expand_size(body, macros, [expand_size(a, macros, arguments) for a in node[2]])


def expand_text(node, parameters=()):
    kind = node[0]
    if kind == 'number':
        return str(node[1])
    if kind == 'parameter':
        return f'({parameters[node[1]]})'
    if kind == 'operator':
        return f'({expand_text(node[2], parameters)} {node[1]} {expand_text(node[3], parameters)})'
    if not node[2] and not node[3]:
        return node[1]
    return f"{node[1]}({', '.join(expand_text(a, parameters) for a in node[2])})"


def expand_mentions(node, kind):
    """The values at index 1 of every node of this kind: parameter numbers,
    or the names of the macros used."""
    found = {node[1]} if node[0] == kind else set()
    for child in node[2:] if node[0] == 'operator' else node[2] if node[0] == 'use' else ():
        found |= expand_mentions(child, kind)
    return found


def expand_tree(rng, depth, objects, functions, arity=0):
    """An expression over numbers, the macro's own parameters and the macros
    defined before it. A use node is ('use', name, arguments, is_function)."""
    options = ['number']
    if arity:
        options += ['parameter'] * 3
    if objects:
        options += ['object'] * 2
    if depth > 0:
        options += ['operator'] * 4
        if functions:
            options += ['function'] * 3
    kind = rng.choice(options)
    sub = lambda: expand_tree(rng, depth - 1, objects, functions, arity)
    if kind == 'number':
        return ('number', rng.randint(0, 12))
    if kind == 'parameter':
        return ('parameter', rng.randrange(arity))
    if kind == 'object':
        return ('use', rng.choice(objects), (), False)
    if kind == 'operator':
        return ('operator', rng.choice(('+', '+', '-', '*', '*', '<', '==', '&', '|', '^')),
                sub(), sub())
    name, count = rng.choice(functions)
    return ('use', name, tuple(sub() for _ in range(count)), True)


def expansion_probes(_seed, rng):
    letters = 'abc'
    for _ in range(200):
        macros, objects, functions, lines = {}, [], [], []
        for index in range(rng.randint(3, 6)):
            arity = rng.choice((0, 0, 1, 2, 2, 3))
            name = f'OR_M{index}'
            for _ in range(8):
                body = expand_tree(rng, 2, objects, functions, arity)
                if len(expand_mentions(body, 'parameter')) == arity:
                    break       # a function-like macro uses each parameter
            macros[name] = (arity, body)
            if arity:
                names = letters[:arity]
                lines.append(f"#define {name}({', '.join(names)}) {expand_text(body, names)}")
                functions.append((name, arity))
            else:
                lines.append(f'#define {name} {expand_text(body)}')
                objects.append(name)
        if not objects or not functions:
            continue
        use = expand_tree(rng, 3, objects, functions)
        text = expand_text(use)
        if not expand_mentions(use, 'use') & {name for name, _ in functions}:
            continue
        # redefine one object-like macro; every macro that mentions it follows
        changed = rng.choice(objects)
        replacement = ('number', rng.randint(13, 40))
        if expand_size(use, macros) > 1000:
            continue            # a limit of the compiler, not a defect
        try:
            before = expand_value(use, macros, ())
            after = expand_value(use, dict(macros, **{changed: (0, replacement)}), ())
        except Unfoldable:
            continue
        if before == after and rng.randrange(4):
            continue            # mostly keep cases the redefinition reaches
        route = rng.choice(('if', 'elif'))
        first = branch_probe('expand-before', route, f'{text} == {before}', True, lines)
        second = branch_probe('expand-after', route, f'{text} == {after}', True, (
            f'#undef {changed}', f'#define {changed} {replacement[1]}'))
        yield Probe('expand-macros', (
            *first.prelude,
            f'enum {{ OR_EXPAND_FIRST = {text} }};',
            *second.prelude,
            f'enum {{ OR_EXPAND_SECOND = {text} }};',
        ), ('OR_EXPAND_BEFORE', 'OR_EXPAND_FIRST', 'OR_EXPAND_AFTER', 'OR_EXPAND_SECOND'),
            (1, before, 1, after))
        return


# Further families: C99 and C11 syntax, name spaces and scopes, string and
# character literals, the target-independent facts of the standard headers,
# pragmas, and switch forms. Each expectation is worked out here, and holds
# for a 16-bit and a 32-bit int alike.
def c99_probes(_seed, rng):
    n = rng.randint(2, 9)
    first = rng.randint(1, 20)
    limit = rng.randint(2, 5)
    total = n + sum(i * i for i in range(limit)) + 1
    late = 2 * n
    result = total + late + 1 + 0 + 3 + (first + 1) + 2 * n
    yield Probe('c99-declarations', (
        '#include <stdbool.h>',
        f'enum or_c99_tag {{ OR_C99_A = {first}, OR_C99_B, }};   // a trailing comma',
        'static inline int or_twice(int x) { return x + x; }   // a C99 comment',
        'static int or_unnamed(int, long);',
        'static int or_attr(int x) __attribute__((unused));',
        'static _Noreturn void or_never(void) { for (;;) { } }',
        'static int or_c99(int n, int *restrict out, const int *restrict in)',
        '{',
        '    int total = n;',
        '    total += 0;',
        '    int late = total * 2;   /* declared after a statement */',
        f'    for (int i = 0; i < {limit}; ++i) {{ int square = i * i; total += square; }}',
        '    for (register unsigned char i = 0; i != 2; i++) total += i;',
        '    bool flag = late;',
        '    _Bool other = !flag;',
        '    const volatile int fixed = 3;',
        '    auto int sum = total + late + flag + other + fixed + *in + or_twice(n);',
        '    *out = sum;',
        '    return or_unnamed(sum, 0L);',
        '}',
        'static int or_unnamed(int a, long b) { return a + (int)b; }',
        'static int or_attr(int x) { return x; }',
        'static int or_c99_run(void)',
        '{',
        '    int in = OR_C99_B, out = 0;',
        f'    return or_c99({n}, &out, &in) == out ? out : -1;',
        '}',
    ), ('or_c99_run()', 'or_attr((int)sizeof(bool))', '(bool)0x100 + (_Bool)0.5f'),
       (result, 1, 2))


def scope_probes(_seed, rng):
    x, a, b = rng.randint(1, 30), rng.randint(1, 30), rng.randint(1, 30)
    one, two, shared = rng.randint(1, 9), rng.randint(10, 19), rng.randint(1, 50)
    base = x + a + b + 1 + one + two + shared + 2
    yield Probe('scope-name-spaces', (
        'struct or_n { int or_n; };          /* a tag and a member of one name */',
        f'int orshr = {shared};',
        'static int or_scope(int x)',
        '{',
        '    struct or_n v = { x };',
        '    int total = v.or_n;',
        '    {',
        f'        struct or_n {{ long a; long b; }} w = {{ {a}, {b} }};   /* hides the tag */',
        '        total += (int)(w.a + w.b) + (sizeof(w) == 2 * sizeof(long));',
        '    }',
        f'    {{ enum {{ OR_LOCAL = {one} }}; total += OR_LOCAL; }}',
        f'    {{ enum {{ OR_LOCAL = {two} }}; total += OR_LOCAL; }}',
        '    goto or_n;                      /* and a label of that name */',
        '    total += 1000;',
        'or_n:',
        '    { static int calls; calls++; total += calls; }',
        '    { extern int orshr; total += orshr; }',
        '    { int x = total; { int x = 2; total += x; } total += x - x; }',
        '    return total;',
        '}',
    ), (f'or_scope({x}) + or_scope({x})', '(int)sizeof(struct or_n) == (int)sizeof(int)'),
       (2 * base + 3, 1))


def string_probes(_seed, rng):
    word = lambda: ''.join(rng.choice('abcdefghkmnpqrstuvwxyz') for _ in range(rng.randint(2, 4)))
    a, b = word(), word()
    la, lb = len(a), len(b)
    at = rng.randrange(la + lb)
    escapes = (7, 8, 12, 10, 13, 9, 11, 92, 39, 34, 63)
    yield Probe('lex-strings', (
        f'static const char or_cat[] = "{a}" "{b}";',
        f'static const char or_nul[] = "{a}\\0{b}";',
        f'static char or_fit[{la}] = "{a}";      /* no room for the terminator */',
        f'static char or_pad[{la + 3}] = "{a}";',
        'static const char or_esc[] = "\\a\\b\\f\\n\\r\\t\\v\\\\\\\'\\"\\?";',
        f'static const char or_cont[] = "{a}\\',
        f'{b}";',
        'static int or_sum(const char *s, int n)',
        '{',
        '    int total = 0;',
        '    while (n-- > 0) total += *s++;',
        '    return total;',
        '}',
    ), ('(int)sizeof or_cat', '(int)sizeof or_nul', f'or_nul[{la}]', f'or_nul[{la + 1}]',
        '(int)sizeof or_fit', f'or_fit[{la - 1}]', f'or_pad[{la + 2}] + (int)sizeof or_pad',
        'or_sum(or_esc, (int)sizeof or_esc)', f'or_cont[{la}] + (int)sizeof or_cont',
        f'"{a}{b}"[{at}]', f'(int)sizeof("{a}" "{b}")', "'\\x41' + '\\101' + 'A'",
        "'\\'' + '\"' + '\\\\'"),
       (la + lb + 1, la + lb + 2, 0, ord(b[0]), la, ord(a[-1]), la + 3, sum(escapes),
        ord(b[0]) + la + lb + 1, ord((a + b)[at]), la + lb + 1, 195, 39 + 34 + 92))


HEADER_FACTS = (
    ('CHAR_BIT', 8), ('SCHAR_MIN', -128), ('SCHAR_MAX', 127), ('UCHAR_MAX', 255),
    ('CHAR_MIN', -128), ('CHAR_MAX', 127), ('SHRT_MIN + 1', -32767), ('SHRT_MAX', 32767),
    ('USHRT_MAX == 65535U', 1), ('INT8_MIN', -128), ('INT8_MAX', 127), ('UINT8_MAX', 255),
    ('INT16_MAX', 32767), ('INT16_MIN + 1', -32767), ('UINT16_MAX == 65535U', 1),
    ('INT32_MAX == 2147483647L', 1), ('INT32_MIN + 1 == -2147483647L', 1),
    ('UINT32_MAX == 4294967295UL', 1), ('LONG_MAX >= 2147483647L', 1),
    ('ULONG_MAX >= 4294967295UL', 1), ('(INT_MAX == 32767) == (sizeof(int) == 2)', 1),
    ('(UINT_MAX == 65535U) == (sizeof(int) == 2)', 1), ('(int)sizeof(int8_t)', 1),
    ('(int)sizeof(uint16_t)', 2), ('(int)sizeof(int32_t)', 4),
    ('sizeof(size_t) == sizeof(void *)', 1), ('sizeof(ptrdiff_t) == sizeof(char *)', 1),
    ('sizeof(intptr_t) == sizeof(void *)', 1), ('(int)offsetof(struct OR_Off, d)', 5),
    ('(int)offsetof(struct OR_Off, b)', 1), ('NULL == 0', 1), ('true + true', 2),
    ('false', 0), ('(int)sizeof(bool)', 1), ('__bool_true_false_are_defined', 1),
    ('FLT_RADIX', 2), ('FLT_MANT_DIG', 24), ('FLT_DIG', 6), ('(int8_t)UINT8_MAX', -1),
    ('(uint8_t)INT8_MIN', 128), ('(int16_t)UINT16_MAX', -1), ('(INT8_MAX + 1) * 2', 256),
    ('(size_t)-1 > 0', 1), ('(ptrdiff_t)-1 < 0', 1),
)


def header_probes(_seed, rng):
    facts = rng.sample(HEADER_FACTS, 10)
    held = rng.sample(HEADER_FACTS, 3)
    yield Probe('headers-target-model', (
        '#include <limits.h>', '#include <stdint.h>', '#include <stddef.h>',
        '#include <stdbool.h>', '#include <float.h>',
        'struct OR_Off { char a; char b; char c[3]; char d; };',
        # the host's C99 <assert.h> has no static_assert macro to compare with
        f'struct OR_Held {{ _Static_assert(({held[0][0]}) == {held[0][1]}, "header fact"); int m; }};',
        f'_Static_assert(({held[1][0]}) == {held[1][1]}, "header fact");',
        f'enum {{ or_fact = (({held[2][0]}) == {held[2][1]}) }};',
    ), tuple(text for text, _ in facts) + ('or_fact',), tuple(v for _, v in facts) + (1,))


def pragma_probes(seed, rng):
    a, b = rng.randint(1, 40), rng.randint(41, 80)
    header = f'oracle_{seed}_once.h'
    body = '\n'.join((
        '#pragma once',
        '#ifdef OR_ONCE_SEEN',
        '#undef OR_ONCE_COUNT',
        '#define OR_ONCE_COUNT 2',
        '#else',
        '#define OR_ONCE_COUNT 1',
        '#endif',
        '#define OR_ONCE_SEEN',
        '',
    ))
    guard = rng.choice(('on', 'off'))
    yield Probe('pp-pragmas', (
        f'#define OR_PM {a}',
        '#pragma push_macro("OR_PM")',
        '#undef OR_PM',
        f'#define OR_PM {b}',
        'enum { or_pm_inner = OR_PM };',
        '#pragma pop_macro("OR_PM")',
        'enum { or_pm_outer = OR_PM };',
        '#pragma or_vendor_extension(1, 2) that no compiler knows',
        '#pragma push_macro("OR_PM")',
        '#undef OR_PM',
        '#ifdef OR_PM',
        '#define OR_PM_GONE 0',
        '#else',
        '#define OR_PM_GONE 1',
        '#endif',
        '#pragma pop_macro("OR_PM")',
        f'#pragma stack_check({guard})',
        'static int or_guarded(int x) { int local[4]; local[x & 3] = x; return local[x & 3] + 1; }',
        f'_Pragma("stack_check({"off" if guard == "on" else "on"})")',
        f'#include "{header}"',
        f'#include "{header}"',
    ), ('or_pm_inner', 'or_pm_outer', 'OR_PM_GONE', 'OR_PM', f'or_guarded({a})',
        'OR_ONCE_COUNT'), (b, a, 1, a, a + 1, 1), ((header, body),))


def anonymous_probes(_seed, rng):
    h, t, u, a, b, c, d, e, f, g, v, w, k = (rng.randint(1, 60) for _ in range(13))
    yield Probe('init-anonymous-nested', (
        'struct OR_An { int tag; union { struct { int lo; int hi; }; long both; }; int tail; };',
        f'static struct OR_An or_an = {{ .hi = {h}, .tag = {t}, .tail = {u} }};',
        f'static int or_grid2[3][2] = {{ [1][1] = {a}, [2] = {{ {b}, {c} }}, [0][0] = {d} }};',
        'struct OR_Deep { struct { int x; int y; } p; int q[3]; };',
        f'static struct OR_Deep or_deep = {{ .p.y = {e}, .q[1] = {f}, .q[2] = {g} }};',
        'static int or_anon(int v)',
        '{',
        f'    struct OR_An local = {{ .lo = v, .tail = {w} }};',
        f'    struct OR_Deep deep = {{ .q = {{ [2] = v }}, .p = {{ .x = {k} }} }};',
        '    local.hi = local.lo + 1;',
        '    return local.lo + local.hi + local.tail + local.tag',
        '        + deep.q[2] + deep.q[0] + deep.p.x + deep.p.y;',
        '}',
    ), ('or_an.lo', 'or_an.hi', 'or_an.tag', 'or_an.tail', 'or_grid2[1][1]', 'or_grid2[2][0]',
        'or_grid2[2][1]', 'or_grid2[0][0]', 'or_grid2[1][0] + or_grid2[0][1]', 'or_deep.p.y',
        'or_deep.p.x + or_deep.q[0]', 'or_deep.q[1]', 'or_deep.q[2]', f'or_anon({v})'),
       (0, h, t, u, a, b, c, d, 0, e, 0, f, g, v + v + 1 + w + v + k))


def duff_total(n):
    """What the device below adds up: it enters the loop body at the case
    for n % 4, and runs the whole body on each later pass."""
    amounts = (1, 2, 3, 4)                  # at case 0, 3, 2, 1
    start = (0, 3, 2, 1).index(n % 4)
    total, passes = 0, (n + 3) // 4
    while True:
        total += sum(amounts[start:])
        start = 0
        passes -= 1
        if passes <= 0:
            return total


def switch_probes(_seed, rng):
    n = rng.randint(1, 30)
    big = rng.randint(70000, 2000000)
    key, other = rng.sample(range(2, 60), 2)
    yield Probe('parse-switch-forms', (
        f'enum {{ OR_SW_KEY = {key} }};',
        'static int or_duff(int n)',
        '{',
        '    int total = 0;',
        '    int passes = (n + 3) / 4;',
        '    switch (n % 4) {',
        '    case 0: do { total += 1;',
        '    case 3:      total += 2;',
        '    case 2:      total += 3;',
        '    case 1:      total += 4;',
        '            } while (--passes > 0);',
        '    }',
        '    return total;',
        '}',
        'static int or_nest(int a, long b)',
        '{',
        '    switch (a) {',
        '    default:',
        '        return -1;',
        "    case 'a':",
        '        switch (b) {',
        f'        case {big}L: return 1;',
        '        case -5L: return 2;',
        '        }',
        '        return 3;',
        '    case OR_SW_KEY: {',
        '        int inner;',
        f'    case {other}:',
        '        inner = 5;',
        '        return inner + (a == OR_SW_KEY);',
        '    }',
        '    }',
        '}',
    ), (f'or_duff({n})', f"or_nest('a', {big}L)", "or_nest('a', -5L)", "or_nest('a', 0L)",
        'or_nest(OR_SW_KEY, 0L)', f'or_nest({other}, 0L)', 'or_nest(1, 0L)'),
       (duff_total(n), 1, 2, 3, 6, 5, -1))


REGRESSION_GENERATORS = {
    'pp-macro': macro_probes,
    'pp-unsigned': unsigned_probes,
    'literal-types': literal_probes,
}
BROAD_GENERATORS = {
    'pp-rescan': rescan_probes,
    'pp-conditional': conditional_probes,
    'pp-includes': include_probes,
    'lex-tokens': lexical_probes,
    'declarators': declarator_probes,
    'initializers': aggregate_probes,
    'constant-expr': constant_probes,
    'vla-scope': vla_probes,
    'constant-fold': fold_probes,
    'macro-expansion': expansion_probes,
    'c99-syntax': c99_probes,
    'scopes': scope_probes,
    'strings': string_probes,
    'headers': header_probes,
    'pragmas': pragma_probes,
    'anonymous': anonymous_probes,
    'switch-forms': switch_probes,
}
FEATURES = frozenset(REGRESSION_GENERATORS) | frozenset(BROAD_GENERATORS)
# The families added after the first campaigns; `--off extended` leaves them
# out, and a seed then rotates through the families it did before.
EXTENDED = frozenset(('c99-syntax', 'scopes', 'strings', 'headers', 'pragmas', 'anonymous',
                      'switch-forms'))


def generate(seed, off=frozenset()):
    rng = random.Random(seed)
    probes = []
    for feature, create in REGRESSION_GENERATORS.items():
        group = tuple(create(seed, rng))
        if feature not in off:
            probes.extend(group)
    # Rotate the broader families so a compile rejection in one does not
    # prevent the others from reaching the runtime comparisons.
    enabled = [feature for feature in BROAD_GENERATORS if feature not in off]
    if enabled:
        feature = enabled[seed % len(enabled)]
        probes.extend(BROAD_GENERATORS[feature](seed, random.Random(f'{seed}:{feature}')))
    return Program(seed, tuple(probes))


def render(prog, title=''):
    lines = [f'/* generated by clang-oracle-fuzz.py --gen frontend{title} */']
    for probe in prog.probes:
        lines.extend(probe.prelude)
    # Keep this after the probes so stdio cannot supply their include markers.
    lines.extend(('', '#include <stdio.h>', '', 'int main(void)', '{'))
    for probe in prog.probes:
        fmt = probe.name + ' %d' * len(probe.expressions)
        args = ', '.join(f'(int)({expr})' for expr in probe.expressions)
        lines.append(f'    printf("{fmt}\\n", {args});')
    lines.extend(('    return 0;', '}'))
    return '\n'.join(lines) + '\n'
