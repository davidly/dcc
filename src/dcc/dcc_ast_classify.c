/**
 * @file dcc_ast_classify.c
 * @brief Implements shared AST type, value, lvalue, and address classifiers.
 *
 * @par Role
 * Resolves scalar, pointer, array, member, dereference, aggregate, comparison,
 * and assignment shapes used by statement gating, MIR lowering, and
 * initializer handling.
 *
 * @par Key entry points
 * ast_pointer_expr_type(), ast_member_lvalue_type(),
 * ast_index_composite_elem_type(), ast_value_is_plain_int(), and the other
 * ast_*_supported()/ast_*_type() predicates declared in
 * dcc_ast_internal.h.
 *
 * @par Boundary
 * Classification and type resolution only. dcc_ast_capture.c owns capture,
 * dcc_ast_stmt_classify.c owns condition/statement gates, and MIR owns final body
 * emission.
 */
#include "dcc.h"
#include "dcc_ast.h"
#include <string.h>
#include "dcc_ast_internal.h"

static int ast_preincdec_pointer_type(const struct AstNode *n, int *out_type);

/* The declaration that types an identifier. A name without a record keeps the
 * symbol its spelling finds. */
struct Sym *ast_type_symbol(const struct AstNode *n)
{
    struct Sym *symbol = ast_ident_symbol(n);

    return symbol != NULL ? symbol : find_sym(n->sval);
}

/* 0, 1 or 2 for a use of the standard stream stdin, stdout or stderr, which is
 * a constant, else -1: a local object may have one of these names. */
int ast_std_stream(const struct AstNode *n)
{
    static const char *const names[] = { "stdin", "stdout", "stderr" };
    const struct Sym *symbol;
    int stream;

    for (stream = 2; stream >= 0; --stream)
        if (!strcmp(n->sval, names[stream]))
            break;
    if (stream < 0)
        return -1;
    symbol = ast_type_symbol(n);
    return symbol == NULL || (n->decl_id == 0 && find_global(n->sval) == symbol)
           ? stream : -1;
}

int ident_supported(const char *name)
{
    int ei;
    /* stdin/stdout/stderr are emitted as immediates before any symbol lookup. */
    if (!strcmp(name, "stdin") || !strcmp(name, "stdout") ||
        !strcmp(name, "stderr"))
        return 1;
    if (find_sym(name) != NULL)
        return 1;
    /* An unresolved identifier may still be an enum constant. */
    for (ei = 0; ei < nenum_consts; ++ei)
        if (!strcmp(enum_const_names[ei], name))
            return 1;
    /* Symbol validation reports unresolved identifiers. */
    return 1;
}

/* True for the relational / equality operators, whose result type is int. */
int is_cmp_op(int op)
{
    return op == TOK_EQ || op == TOK_NE || op == '<' || op == '>' ||
           op == TOK_LE || op == TOK_GE;
}

/* The two shift operators, which use a distinct (ld b,l + shift-loop) emit
 * shape and whose result type is the promoted left operand, not a common
 * arithmetic type. */
int is_shift_op(int op)
{
    return op == TOK_SHL || op == TOK_SHR;
}

int is_float_arith_op(int op)
{
    return op == '+' || op == '-' || op == '*' || op == '/';
}

/* Binary operators whose plain-int (16-bit) emission is the uniform
 * "push hl / <rhs> / ex de,hl / pop hl / gen_binop_typed" sequence.  Shifts
 * use a different (ld b,l + shift-loop) shape and &&/|| are short-circuit, so
 * both use their own AST lowering. */
int is_supported_binary_op(int op)
{
    switch (op) {
    case '+': case '-': case '*': case '/': case '%':
    case '&': case '^': case '|':
    case '<': case '>': case TOK_LE: case TOK_GE:
    case TOK_EQ: case TOK_NE:
        return 1;
    default:
        return 0;
    }
}

/* A value that codegen leaves in HL as a plain 16-bit int (char/short/int,
 * signed or unsigned) - not a pointer, array decay, struct, long or float. */
int ast_is_plain_int_type(int t)
{
    if (t & (TYPE_PTR | TYPE_PTR2 | TYPE_STRUCT))
        return 0;
    return (t & 15) == TYPE_CHAR || (t & 15) == TYPE_BOOL || (t & 15) == TYPE_INT;
}


/* An enum constant or a const-folded scalar: the AST path may fold a
 * whole-constant expression built from these, so they count as constants. */
int ast_ident_is_const(const struct AstNode *n)
{
    struct Sym *s;
    if (ast_ident_enum_index(n) >= 0)
        return 1;
    s = ast_type_symbol(n);
    if (s != NULL && s->is_const_value)
        return 1;
    return 0;
}

/* Switch support-gate nesting. */
int ast_switch_gate_depth;

/* Forward declaration: resolve 2-D array/field-array element type. */

/* Forward declaration: a subscript expression can be emitted by index-only code. */

/* Forward declaration: a struct field read can be a plain-int value operand. */

/* Forward declaration: resolve scalar field lvalue type. */

/* Forward declaration: resolve the struct object/pointer type for a member base. */

/* Forward declaration: resolve element type for pointer-valued array fields. */

/* Forward declaration: a pointer deref read can be a plain-int value operand. */

/* Forward declaration: a pointer-valued expression supported only as the
 * operand of a dereference lvalue. */

/* Forward declaration: expression yields a 16-bit pointer word in HL. */

/* Forward declaration: supported pointer equality/inequality comparison. */

/* Forward declaration: supported long comparison yielding int 0/1. */

/* Forward declaration: supported direct struct-return call assignment. */

/* Forward declaration: a prefix ++/-- of a plain-int lvalue is a value operand. */

/* Forward declaration: a postfix ++/-- of a plain-int lvalue is a value operand. */

/* Forward declaration: emit a subscript element ADDRESS into HL (the address
 * machine shared by the value read and the lvalue store). */

/* Forward declaration: emit a struct field ADDRESS into HL (the address machine
 * shared by the value read and the lvalue store). */

/* Forward declaration: emit a `*ident` target ADDRESS into HL for an lvalue
 * store (differs from the deref value-read path). */

/* Forward declaration: emit a pointer-valued expression into HL for a
 * dereference lvalue address. */

/* Forward declaration: emit pointer equality/inequality into HL as 0/1. */

/* Conservative: returns 1 only when the node is CERTAIN to evaluate to a plain
 * 16-bit int value.  Anything uncertain returns 0 (not supported here). */
static int ast_value_is_plain_int_uncached(const struct AstNode *n);

int ast_value_is_plain_int(const struct AstNode *n)
{
    return ast_value_class_cached(n, 0, ast_value_is_plain_int_uncached);
}

static int ast_value_is_plain_int_uncached(const struct AstNode *n)
{
    struct Sym *s;
    if (n == NULL)
        return 0;
    switch (n->kind) {
    case AST_INT_LIT:
    case AST_SIZEOF_TYPE:
        return ast_is_plain_int_type(n->type);
    case AST_SIZEOF_EXPR:
        return 1;
    case AST_VA_ARG:
        return ast_va_arg_type(n, NULL) && ast_is_plain_int_type(n->type) &&
               (type_size(n->type) == 1 || type_size(n->type) == 2);
    case AST_IDENT:
        if (ast_std_stream(n) >= 0)
            return 1;                       /* emitted as TYPE_INT */
        s = ast_type_symbol(n);
        if (s == NULL) {
            if (ast_ident_enum_index(n) >= 0)
                return 1;               /* enum constant -> int */
            return 0;
        }
        if (s->is_array || s->storage == SC_FUNC)
            return 0;                       /* arrays / functions decay to ptr */
        return ast_is_plain_int_type(s->type);
    case AST_UNARY:
        if (n->op == '!')
            return 1;
        if (n->op == '-' || n->op == '+' || n->op == '~')
            return ast_value_is_plain_int(n->a);
        if (n->op == '*')
            return ast_deref_plain_int_read(n);
        if (n->op == TOK_INC || n->op == TOK_DEC)
            return ast_preincdec_plain_int(n);
        return 0;
    case AST_BINARY:
        if (is_cmp_op(n->op))
            return 1;
        if (ast_pointer_diff_supported(n))
            return 1;
        /* A shift has its left operand's type whatever the count's is. */
        if (is_shift_op(n->op))
            return ast_value_is_plain_int(n->a) &&
                   (ast_value_is_plain_int(n->b) ||
                    ast_value_is_long_word(n->b));
        if (is_supported_binary_op(n->op))
            return ast_value_is_plain_int(n->a) &&
                   ast_value_is_plain_int(n->b);
        return 0;
    case AST_INDEX:
        return ast_index_plain_int_read(n);
    case AST_MEMBER:
        return ast_member_plain_int_read(n) || ast_member_bitfield_read(n);
    case AST_COMPOUND_LITERAL:
        return ast_is_plain_int_type(n->type) && type_size(n->type) <= 2 &&
               type_ptr_depth(n->type) == 0;
    case AST_CALL: {
        int rt;
        int callee_type;
        int no_deref;
        if (ast_call_star_indirect_supported(n)) {
            rt = ast_call_result_type(n);
            return type_ptr_depth(rt) == 0 && !type_is_struct_object(rt) &&
                   !type_is_long(rt) && !type_is_float(rt) &&
                   ast_is_plain_int_type(rt);
        }
        if (ast_call_indirect_supported(n) &&
            ast_pointer_expr_type(n->a, &callee_type, &no_deref)) {
            rt = type_decay_ptr(callee_type);
            if (type_ptr_depth(rt) > 0 || type_is_struct_object(rt) ||
                type_is_long(rt) || type_is_float(rt))
                return 0;
            return ast_is_plain_int_type(rt);
        }
        if (n->a == NULL || n->a->kind != AST_IDENT)
            return 0;
        s = ast_called_symbol(n->a);
        rt = s != NULL ? s->type : TYPE_INT; /* implicit-int undeclared call */
        if (type_ptr_depth(rt) > 0 || type_is_struct_object(rt) ||
            type_is_long(rt) || type_is_float(rt))
            return 0;
        return ast_is_plain_int_type(rt);
    }
    case AST_LOGAND:
    case AST_LOGOR:
        return 1;                       /* short-circuit yields 0/1 int */
    case AST_COND:
        /* `a ? b : c` is plain int iff both arms are. */
        return ast_value_is_plain_int(n->b) && ast_value_is_plain_int(n->c);
    case AST_COMMA:
        return ast_value_is_plain_int(n->b);
    case AST_ASSIGN:
        return ast_expr_supported(n) && ast_value_is_plain_int(n->a);
    case AST_POSTFIX:
        return ast_postfix_plain_int(n);
    case AST_CAST:
        return ast_is_plain_int_type(n->type) && ast_expr_supported(n);
    default:
        return 0;
    }
}


/* A unary chain bottoming out in a numeric literal is a compile-time constant.
 * The AST walker folds these so the compact immediate form is preserved. */
int ast_node_is_const(const struct AstNode *n)
{
    if (n == NULL)
        return 0;
    switch (n->kind) {
    case AST_INT_LIT:
    case AST_FLOAT_LIT:
    case AST_SIZEOF_TYPE:
        return 1;
    case AST_IDENT:
        return ast_ident_is_const(n);
    case AST_UNARY:
        if (n->op == '-' || n->op == '+' || n->op == '~' || n->op == '!')
            return ast_node_is_const(n->a);
        return 0;
    case AST_BINARY:
    case AST_LOGAND:
    case AST_LOGOR:
        /* The constant folder evaluates && / || too (dcc_fold.c), so a fully
         * constant logical expression folds to a single immediate; decline to
         * preserve it. */
        return ast_node_is_const(n->a) && ast_node_is_const(n->b);
    default:
        return 0;
    }
}

/* A subscript read `base[index]` that codegen leaves in HL as a plain integer
 * value (the non-const, single-index, non-field-array case).  Conservative:
 * only a bare identifier base that is a 1-D plain-int array or a plain int/char
 * pointer (element size 1 or 2), indexed by a supported plain-int expression.
 * Narrow elements are sign/zero-extended to valid 16-bit integer values.
 * Integer-literal indexes
 * are folded into the address; other constant expressions, multi-dimensional or
 * field arrays, the n[ptr] commutative case and any wider/non-int element are
 * not handled here. */

/* Shared collector battery for the index read gates: recognises the composite
 * index lvalue shapes (N-dim symbol, deref pointer-array, 2-D array, pointer
 * expression, reversed pointer expression) and yields the element type.
 * Returns 1 and sets *out_elem on a match.  The bare-identifier and struct
 * member tails are intentionally left to each caller. */
/* An element of a one-dimensional row produced by a pointer-to-array
 * expression other than a bare name (`f()[i][j]`, `(*(q + 1))[j]`). */
int ast_index_row_elem_type(const struct AstNode *n, int *out_elem)
{
    int ptr_type;
    int no_deref;

    if (n == NULL || n->kind != AST_INDEX || (n->row_ndims != 0 && n->row_object) ||
        n->a == NULL || n->b == NULL || n->a->kind == AST_IDENT ||
        n->a->kind == AST_MEMBER || !n->a->row_object ||
        n->a->row_ndims != 1)
        return 0;
    if (!ast_pointer_expr_type(n->a, &ptr_type, &no_deref) ||
        !ast_index_subscript_supported(n->b))
        return 0;
    *out_elem = n->a->row_type;
    return 1;
}

/* `v[i]` of a pointer with more than two levels: the type table knows it. */
int ast_index_deep_pointer_type(const struct AstNode *n, int *out_type)
{
    int type;
    int no_deref;

    if (n == NULL || n->kind != AST_INDEX || ast_deep_pointer_type(n) == 0 ||
        !ast_index_subscript_supported(n->b) || !ast_pointer_expr_type(n->a, &type, &no_deref))
        return 0;
    *out_type = ast_deep_pointer_type(n);
    return 1;
}

int ast_index_composite_elem_type(const struct AstNode *n, int *out_elem)
{
    struct Sym *s;
    if (ast_index_deep_pointer_type(n, out_elem))
        return 1;
    if (ast_index_symbol_nd_elem_type(n, out_elem))
        return 1;
    if (ast_index_deref_pointer_array_collect(n, &s, NULL, NULL, NULL, out_elem))
        return 1;
    if (ast_index_2d_array_elem_type(n, out_elem))
        return 1;
    if (ast_index_pointer_expr_elem_type(n, out_elem))
        return 1;
    if (ast_index_reversed_pointer_expr_elem_type(n, out_elem))
        return 1;
    if (ast_index_row_elem_type(n, out_elem))
        return 1;
    return 0;
}

int ast_index_plain_int_read(const struct AstNode *n)
{
    struct Sym *s;
    int decayed;
    int elem;
    int esz;

    if (n == NULL || n->kind != AST_INDEX)
        return 0;
    if (ast_index_composite_elem_type(n, &elem))
        return ast_is_plain_int_type(elem) &&
               (type_size(elem) == 1 || type_size(elem) == 2);
    if (n->a == NULL)
        return 0;
    if (n->a->kind == AST_IDENT) {
        s = ast_type_symbol(n->a);
        if (s == NULL || s->is_const_value || s->storage == SC_FUNC)
            return 0;
        if (type_is_struct_object(s->type))
            return 0;
        if (s->is_array) {
            if (s->dim_count > 1)
                return 0;
            decayed = type_add_ptr(s->type);   /* gen_ident's array decay */
        } else {
            decayed = s->type;                 /* a scalar pointer value */
        }
    } else if (n->a->kind == AST_MEMBER) {
        if (ast_member_plain_array_field_elem_type(n->a, &elem)) {
            decayed = type_add_ptr(elem);
        } else {
            if (!ast_member_lvalue_type(n->a, &decayed))
                return 0;
            if (type_ptr_depth(decayed) <= 0)
                return 0;
        }
    } else {
        return 0;
    }
    /* Exactly one level of indirection over a plain int/char element so the
     * scale is unambiguous (size 2 -> a single `add hl,hl`; size 1 -> none). */
    if (type_ptr_depth(decayed) != 1)
        return 0;
    elem = type_decay_ptr(decayed);
    if (!ast_is_plain_int_type(elem))
        return 0;
    esz = type_size(elem);
    if (esz != 1 && esz != 2)
        return 0;
    if (type_index_elem_size(decayed) != esz)
        return 0;
    /* Index: either a literal constant (folded into the address) or a
     * supported non-constant plain-int expression. */
    if (n->b == NULL)
        return 0;
    return ast_index_subscript_supported(n->b);
}

/* Shared shape recogniser for a scalar (long/float) array-or-pointer element
 * read: `ident[i]` where ident is a 1-D array or a single-level scalar
 * pointer, or `obj.field[i]` where field is an array. On success sets
 * *out_elem to the element type and returns 1. Factored out of
 * ast_index_long_read and ast_index_float_read (the block was verbatim
 * identical) so the two stay in lockstep on exactly which index shapes they
 * recognise - only the element-type predicate they apply differs. */
static int ast_index_scalar_array_elem_type(const struct AstNode *n, int *out_elem)
{
    struct Sym *s;
    int decayed;

    if (n->a->kind == AST_IDENT) {
        s = ast_type_symbol(n->a);
        if (s == NULL || s->is_const_value || s->storage == SC_FUNC)
            return 0;
        if (s->is_array) {
            if (s->dim_count > 1)
                return 0;
            decayed = type_add_ptr(s->type);
        } else {
            decayed = s->type;
        }
        if (type_ptr_depth(decayed) != 1)
            return 0;
        *out_elem = type_decay_ptr(decayed);
        return 1;
    }
    if (n->a->kind == AST_MEMBER)
        return ast_member_array_field_elem_type(n->a, out_elem);
    return 0;
}

int ast_index_long_read(const struct AstNode *n)
{
    int elem;

    if (n == NULL || n->kind != AST_INDEX || n->a == NULL)
        return 0;
    if (ast_index_composite_elem_type(n, &elem))
        return type_is_long(elem);
    if (ast_index_member_pointer_elem_type(n, &elem))
        return type_is_long(elem);
    if (!ast_index_scalar_array_elem_type(n, &elem))
        return 0;
    return type_is_long(elem) && ast_index_subscript_supported(n->b);
}

int ast_index_float_read(const struct AstNode *n)
{
    int elem;

    if (n == NULL || n->kind != AST_INDEX || n->a == NULL)
        return 0;
    if (ast_index_composite_elem_type(n, &elem))
        return type_is_float(elem);
    if (!ast_index_scalar_array_elem_type(n, &elem))
        return 0;
    return type_is_float(elem) && ast_index_subscript_supported(n->b);
}


int ast_index_array_row_ptr_type(const struct AstNode *n, int *out_type)
{
    const struct AstNode *cur;
    const struct AstNode *root;
    struct Sym *s;
    int count;

    if (n == NULL || n->kind != AST_INDEX)
        return 0;
    count = 0;
    root = n;
    while (root != NULL && root->kind == AST_INDEX) {
        ++count;
        root = root->a;
    }
    if (count < 1 || root == NULL)
        return 0;
    if (root->kind == AST_MEMBER) {
        /* A partial subscript chain of a multidimensional array member: the
         * remaining row's geometry was bound when the node was built. */
        if (!root->row_object || !n->row_object || n->row_ndims == 0)
            return 0;
        for (cur = n; cur != root; cur = cur->a) {
            if (cur == NULL || cur->kind != AST_INDEX || !ast_index_subscript_supported(cur->b))
                return 0;
        }
        *out_type = type_add_ptr(n->row_type);
        return 1;
    }
    if (root->kind != AST_IDENT)
        return 0;
    s = ast_ident_symbol(root);
    if (s == NULL || s->is_const_value || s->storage == SC_FUNC)
        return 0;
    /* Any partial subscript chain of a multidimensional array denotes a
     * remaining array row, which decays to the address of its first element
     * in a value context.  A pointer-to-array consumes its pointer layer with
     * the first subscript, so it has one more complete scalar index than an
     * array object with the same dimension vector. */
    if ((s->is_array && (s->dim_count < 2 || count >= s->dim_count)) ||
        (!s->is_array && (type_ptr_depth(s->type) <= 0 || s->dim_count < 1 ||
                          count > s->dim_count)) ||
        type_size(s->type) <= 0)
        return 0;
    for (cur = n; cur != root; cur = cur->a) {
        if (cur == NULL || cur->kind != AST_INDEX || !ast_index_subscript_supported(cur->b))
            return 0;
    }
    *out_type = type_add_ptr(s->is_array ? s->type : type_decay_ptr(s->type));
    return 1;
}

int ast_index_struct_object_type(const struct AstNode *n, int *out_type)
{
    struct Sym *s;
    int elem_type;

    if (n == NULL || n->kind != AST_INDEX)
        return 0;
    if (n->a == NULL)
        return 0;
    if (ast_index_deref_pointer_array_collect(n, &s, NULL, NULL, NULL,
                                              &elem_type) ||
        ast_index_symbol_nd_elem_type(n, &elem_type) ||
        ast_index_2d_array_elem_type(n, &elem_type) ||
        ast_index_pointer_expr_elem_type(n, &elem_type) ||
        ast_index_row_elem_type(n, &elem_type)) {
        if (!type_is_struct_object(elem_type))
            return 0;
        if (out_type)
            *out_type = elem_type;
        return 1;
    }
    if (n->a->kind == AST_IDENT) {
        s = ast_type_symbol(n->a);
        if (s == NULL || s->is_const_value || s->storage == SC_FUNC)
            return 0;
        if (s->is_array) {
            if (s->dim_count > 1 || !type_is_struct_object(s->type))
                return 0;
            elem_type = s->type;
        } else {
            /* pointer-to-struct: e.g. struct Ins *code; code[i].field */
            if (type_ptr_depth(s->type) != 1 ||
                !type_is_struct_object(type_decay_ptr(s->type)))
                return 0;
            elem_type = type_decay_ptr(s->type);
        }
    } else if (n->a->kind == AST_MEMBER) {
        if (ast_member_array_field_elem_type(n->a, &elem_type)) {
            if (!type_is_struct_object(elem_type))
                return 0;
        } else {
            if (!ast_member_lvalue_type(n->a, &elem_type))
                return 0;
            if (type_ptr_depth(elem_type) <= 0)
                return 0;
            elem_type = type_decay_ptr(elem_type);
            if (!type_is_struct_object(elem_type))
                return 0;
        }
    } else {
        return 0;
    }
    if (n->b == NULL)
        return 0;
    if (!ast_index_struct_object_subscript_supported(n->b))
        return 0;
    *out_type = elem_type;
    return 1;
}

int ast_index_struct_object_subscript_supported(const struct AstNode *idx)
{
    if (idx == NULL)
        return 0;
    if (ast_value_is_plain_int(idx))
        return 1;
    return ast_index_subscript_supported(idx);
}

int ast_index_subscript_binary_literal(const struct AstNode *idx)
{
    if (idx == NULL || idx->kind != AST_BINARY)
        return 0;
    if (idx->op != '+' && idx->op != '-')
        return 0;
    if (idx->b == NULL || idx->b->kind != AST_INT_LIT)
        return 0;
    if (idx->a == NULL || ast_node_is_const(idx->a))
        return 0;
    return ast_expr_supported(idx->a) && ast_value_is_plain_int(idx->a) &&
           ast_value_is_plain_int(idx->b);
}

int ast_index_subscript_supported(const struct AstNode *idx)
{
    if (idx == NULL)
        return 0;
    if (idx->kind == AST_INT_LIT)
        return ast_value_is_plain_int(idx);
    if (idx->kind == AST_SIZEOF_EXPR || idx->kind == AST_SIZEOF_TYPE)
        return ast_value_is_plain_int(idx);
    if (idx->kind == AST_IDENT && ast_ident_is_const(idx) &&
        ast_value_is_plain_int(idx))
        return 1;
    if (ast_index_subscript_binary_literal(idx))
        return 1;
    if (ast_const_plain_int_binary_supported(idx))
        return 1;
    if (ast_value_is_long_word(idx))
        return 1;
    /* A constant unary applied to a plain-int literal (e.g. `p[-1]`) folds to
     * a plain int with signed index semantics. Accept it before the generic
     * constant rejection below. */
    if (idx->kind == AST_UNARY &&
        (idx->op == '-' || idx->op == '+' || idx->op == '~') &&
        idx->a != NULL && idx->a->kind == AST_INT_LIT &&
        ast_value_is_plain_int(idx->a))
        return 1;
    if (ast_node_is_const(idx))
        return 0;
    /* Long-valued subscripts use their low 16 bits for address computation,
     * matching the target's 16-bit address space. */
    return ast_expr_supported(idx) && ast_value_is_plain_int(idx);
}

int ast_index_2d_addressable_addr(const struct AstNode *n)
{
    struct Sym *s;
    const struct AstNode *outer;
    int elem;

    if (n == NULL || n->kind != AST_INDEX)
        return 0;
    outer = n->a;
    if (outer == NULL || outer->kind != AST_INDEX || outer->a == NULL ||
        outer->a->kind != AST_IDENT)
        return 0;
    s = ast_type_symbol(outer->a);
    if (s == NULL || s->is_const_value || s->storage == SC_FUNC || !s->is_array)
        return 0;
    if (s->dim_count != 2)
        return 0;
    elem = type_size(s->type);
    if (elem <= 0)
        return 0;
    return ast_index_subscript_supported(outer->b) &&
           ast_index_subscript_supported(n->b);
}

int ast_index_symbol_nd_collect(const struct AstNode *n, struct Sym **out_sym,
                                       const struct AstNode **idxs, int *out_count)
{
    const struct AstNode *cur;
    const struct AstNode *rev[MAX_INDEX_DEPTH];
    struct Sym *s;
    int count;
    int i;

    cur = n;
    count = 0;
    while (cur != NULL && cur->kind == AST_INDEX) {
        if (count >= MAX_INDEX_DEPTH || cur->b == NULL)
            return 0;
        rev[count++] = cur->b;
        cur = cur->a;
    }
    if (cur == NULL || cur->kind != AST_IDENT || count < 2)
        return 0;
    s = ast_type_symbol(cur);
    if (s == NULL || s->is_const_value || s->storage == SC_FUNC)
        return 0;
    if (s->is_array) {
        if (s->dim_count != count)
            return 0;
    } else {
        if (type_ptr_depth(s->type) <= 0 || s->dim_count + 1 != count)
            return 0;
    }
    for (i = 0; i < count; ++i) {
        idxs[i] = rev[count - 1 - i];
        if (!ast_index_subscript_supported(idxs[i]))
            return 0;
    }
    *out_sym = s;
    *out_count = count;
    return 1;
}

int ast_index_symbol_nd_elem_type(const struct AstNode *n, int *out_type)
{
    const struct AstNode *idxs[MAX_INDEX_DEPTH];
    struct Sym *s;
    int count;

    if (!ast_index_symbol_nd_collect(n, &s, idxs, &count))
        return 0;
    *out_type = s->is_array ? s->type : type_decay_ptr(s->type);
    return type_size(*out_type) > 0;
}

int ast_index_symbol_nd_addressable_addr(const struct AstNode *n)
{
    int elem;
    return ast_index_symbol_nd_elem_type(n, &elem);
}

int ast_index_deref_pointer_array_collect(const struct AstNode *n,
                                                 struct Sym **out_sym,
                                                 const struct AstNode **out_base,
                                                 const struct AstNode **idxs,
                                                 int *out_count,
                                                 int *out_type)
{
    const struct AstNode *rev[MAX_INDEX_DEPTH];
    const struct AstNode *root;
    const struct AstNode *base;
    struct Sym *s;
    int count;
    int elem;
    int i;

    if (n == NULL || n->kind != AST_INDEX)
        return 0;
    count = 0;
    root = n;
    while (root != NULL && root->kind == AST_INDEX) {
        if (count >= MAX_INDEX_DEPTH || root->b == NULL)
            return 0;
        rev[count++] = root->b;
        root = root->a;
    }
    if (count < 1 || root == NULL || root->kind != AST_UNARY || root->op != '*' ||
        root->a == NULL || root->a->kind != AST_IDENT)
        return 0;
    base = root->a;
    s = ast_type_symbol(base);
    if (s == NULL || s->is_const_value || s->storage == SC_FUNC || s->is_array)
        return 0;
    if (type_ptr_depth(s->type) <= 0 || s->dim_count != count)
        return 0;
    elem = type_decay_ptr(s->type);
    if ((elem & 15) == TYPE_VOID || type_size(elem) <= 0)
        return 0;
    for (i = 0; i < count; ++i) {
        if (idxs != NULL)
            idxs[i] = rev[count - 1 - i];
        if (!ast_index_subscript_supported(rev[count - 1 - i]))
            return 0;
    }
    if (out_sym != NULL)
        *out_sym = s;
    if (out_base != NULL)
        *out_base = base;
    if (out_count != NULL)
        *out_count = count;
    if (out_type != NULL)
        *out_type = elem;
    return 1;
}

/* Recognise `*P` where P is a bare pointer-to-array identifier such as
 * `int (*P)[N]` or `int (*P)[A][B]`.  Dereferencing P yields the pointed-to
 * array, which — used as an rvalue (a function argument or a pointer operand,
 * as opposed to a `(*P)[i]` subscript) — decays to a pointer to that array's
 * element.  The runtime value of that pointer is exactly P's own stored
 * pointer, so no memory load is performed.  Returns the decayed element-pointer
 * type in *out_type and, when the element is itself an array row (P has more
 * than one dimension), the row stride in *out_stride (0 for a scalar element).
 * Declining (0) is always safe. */
int ast_deref_pointer_array_decay(const struct AstNode *n, int *out_type,
                                  int *out_stride)
{
    const struct AstNode *root;
    struct Sym *s;
    int base;
    int dim_count;
    int stride;

    if (n == NULL || n->kind != AST_UNARY || n->op != '*' || n->a == NULL)
        return 0;
    root = n->a;
    if (root->kind == AST_IDENT) {
        s = ast_type_symbol(root);
        if (s == NULL || s->is_const_value || s->storage == SC_FUNC ||
            s->is_array || type_ptr_depth(s->type) <= 0 || s->dim_count <= 0)
            return 0;
        dim_count = s->dim_count;
        stride = s->elem_size;
    } else
        return 0;
    base = type_decay_ptr(s->type);
    if ((base & 15) == TYPE_VOID)
        base = TYPE_CHAR;
    if (type_size(base) <= 0)
        return 0;
    if (out_type != NULL)
        *out_type = type_add_ptr(base);
    if (out_stride != NULL)
        *out_stride = dim_count > 1
            ? sym_pointer_array_index_elem_size(s, s->type, 1)
            : 0;
    return 1;
}

/* Is `n` a bare identifier naming a pointer-to-array local/param (the base of
 * a dereference chain)?  A pointer with one or more array dimensions
 * (dim_count > 0) such as `int (*p)[3]` or `int (*p)[2][3]`. */
static int ast_is_pointer_array_ident(const struct AstNode *n)
{
    struct Sym *s;

    if (n == NULL || n->kind != AST_IDENT)
        return 0;
    s = ast_type_symbol(n);
    if (s == NULL || s->is_const_value || s->storage == SC_FUNC || s->is_array)
        return 0;
    return type_ptr_depth(s->type) > 0 && s->dim_count > 0;
}

/* Recognise an explicit pointer-to-array dereference chain that is the exact
 * desugaring of a multidimensional subscript on a pointer-to-array:
 *
 *     *(*(p + i) + j)          <=> p[i][j]        (p is int (*)[C])
 *     *(*(*(p + i) + j) + k)   <=> p[i][j][k]     (p is int (*)[B][C])
 *
 * Each `*( PTR + INDEX )` layer strips one dimension; the innermost PTR is the
 * base pointer identifier and every outer PTR is the next inner layer.  A chain
 * of `count` layers indexes a pointer whose element has `count - 1` array
 * dimensions (the final `*` loads the scalar element).  Indices are returned in
 * first-dimension-first order in idxs[] (caller supplies room for DCC_MAX_DEREF
 * _CHAIN entries).  Declining (0) is always safe: the caller falls back to
 * generic per-layer codegen. */
int ast_deref_pointer_array_chain_collect(const struct AstNode *n,
                                                 struct Sym **out_sym,
                                                 const struct AstNode **out_base,
                                                 const struct AstNode **idxs,
                                                 int *out_count,
                                                 int *out_type)
{
    const struct AstNode *rev[DCC_MAX_DEREF_CHAIN];
    const struct AstNode *cur;
    const struct AstNode *base;
    struct Sym *s;
    int count;
    int elem;
    int i;

    count = 0;
    base = NULL;
    cur = n;

    /* Peel `*( PTR + INDEX )` layers from the outside in. */
    for (;;) {
        const struct AstNode *add;
        const struct AstNode *ptr_side;
        const struct AstNode *idx_side;

        if (cur == NULL || cur->kind != AST_UNARY || cur->op != '*' || cur->a == NULL)
            return 0;
        add = cur->a;
        if (add->kind != AST_BINARY || add->op != '+' ||
            add->a == NULL || add->b == NULL)
            return 0;

        /* The pointer operand is either the next inner deref layer (an
         * AST_UNARY '*') or, at the innermost level, the base pointer-to-array
         * identifier; the other operand is the subscript. */
        if (add->a->kind == AST_UNARY && add->a->op == '*') {
            ptr_side = add->a;
            idx_side = add->b;
        } else if (add->b->kind == AST_UNARY && add->b->op == '*') {
            ptr_side = add->b;
            idx_side = add->a;
        } else if (ast_is_pointer_array_ident(add->a)) {
            ptr_side = add->a;
            idx_side = add->b;
        } else if (ast_is_pointer_array_ident(add->b)) {
            ptr_side = add->b;
            idx_side = add->a;
        } else {
            return 0;
        }

        if (count >= DCC_MAX_DEREF_CHAIN)
            return 0;
        rev[count++] = idx_side;

        if (ptr_side->kind == AST_IDENT) {
            base = ptr_side;
            break;
        }
        cur = ptr_side;
    }

    /* A single `*(p + i)` layer is an ordinary pointer read handled elsewhere;
     * only genuine multidimensional chains (>= 2 layers) are claimed here. */
    if (count < 2 || base == NULL)
        return 0;

    s = ast_type_symbol(base);
    if (s == NULL || s->is_const_value || s->storage == SC_FUNC || s->is_array)
        return 0;
    if (type_ptr_depth(s->type) <= 0 || s->dim_count != count - 1)
        return 0;

    elem = type_decay_ptr(s->type);
    if ((elem & 15) == TYPE_VOID || type_size(elem) <= 0)
        return 0;

    /* rev[] holds indices outermost-first (last dimension first); reverse to
     * first-dimension-first order and validate each subscript. */
    for (i = 0; i < count; ++i) {
        const struct AstNode *ix = rev[count - 1 - i];
        if (!ast_index_subscript_supported(ix))
            return 0;
        if (idxs != NULL)
            idxs[i] = ix;
    }

    if (out_sym != NULL)
        *out_sym = s;
    if (out_base != NULL)
        *out_base = base;
    if (out_count != NULL)
        *out_count = count;
    if (out_type != NULL)
        *out_type = elem;
    return 1;
}

int ast_index_member_array_nd_collect(const struct AstNode *n,
                                             const struct AstNode **out_member,
                                             const struct AstNode **idxs,
                                             int *out_count,
                                             int *out_type)
{
    const struct AstNode *rev[4];
    const struct AstNode *root;
    struct FieldDef *fd;
    int cur_type;
    int sid;
    int count;
    int i;

    if (n == NULL || n->kind != AST_INDEX)
        return 0;
    count = 0;
    root = n;
    while (root != NULL && root->kind == AST_INDEX) {
        if (count >= 4)
            return 0;
        rev[count++] = root->b;
        root = root->a;
    }
    if (count <= 1 || root == NULL || root->kind != AST_MEMBER)
        return 0;
    if (!ast_member_base_type(root, &cur_type))
        return 0;
    if (root->op == TOK_ARROW) {
        if (type_ptr_depth(cur_type) != 1)
            return 0;
    } else if (!type_is_struct_object(cur_type)) {
        return 0;
    }
    sid = base_struct_id_from_type(cur_type);
    fd = find_field_def(sid, root->sval);
    if (fd == NULL || !fd->is_array || fd->bit_width > 0 || fd->dim_count != count)
        return 0;
    for (i = 0; i < count; ++i) {
        idxs[i] = rev[count - 1 - i];
        if (!ast_index_subscript_supported(idxs[i]))
            return 0;
    }
    *out_member = root;
    *out_count = count;
    *out_type = fd->elem_type;
    return type_size(*out_type) > 0;
}

int ast_index_2d_array_elem_type(const struct AstNode *n, int *out_type)
{
    const struct AstNode *outer;
    const struct AstNode *member;
    const struct AstNode *idxs[4];
    struct Sym *s;
    struct FieldDef *fd;
    int cur_type;
    int count;
    int sid;

    if (ast_index_member_array_nd_collect(n, &member, idxs, &count, out_type))
        return 1;

    outer = n->a;
    if (ast_index_2d_addressable_addr(n)) {
        s = ast_type_symbol(outer->a);
        if (s == NULL)
            return 0;
        *out_type = s->type;
        return 1;
    }

    if (n == NULL || n->kind != AST_INDEX || outer == NULL ||
        outer->kind != AST_INDEX || outer->a == NULL ||
        outer->a->kind != AST_MEMBER)
        return 0;
    if (!ast_member_base_type(outer->a, &cur_type))
        return 0;
    if (outer->a->op == TOK_ARROW) {
        if (type_ptr_depth(cur_type) != 1)
            return 0;
    } else if (!type_is_struct_object(cur_type)) {
        return 0;
    }
    sid = base_struct_id_from_type(cur_type);
    fd = find_field_def(sid, outer->a->sval);
    if (fd == NULL || !fd->is_array || fd->bit_width > 0 || fd->dim_count != 2)
        return 0;
    if (!ast_index_subscript_supported(outer->b) ||
        !ast_index_subscript_supported(n->b))
        return 0;
    *out_type = fd->elem_type;
    return 1;
}

int ast_index_addressable_addr(const struct AstNode *n)
{
    struct Sym *s;
    int decayed;
    int elem;

    if (n == NULL || n->kind != AST_INDEX)
        return 0;
    if (ast_index_symbol_nd_addressable_addr(n))
        return 1;
    if (ast_index_2d_addressable_addr(n))
        return 1;
    if (n->a == NULL || n->a->kind != AST_IDENT)
        return 0;
    s = ast_type_symbol(n->a);
    if (s == NULL || s->is_const_value || s->storage == SC_FUNC)
        return 0;
    if (s->is_array) {
        if (s->dim_count > 1)
            return 0;
        decayed = type_add_ptr(s->type);
    } else {
        decayed = s->type;
    }
    if (type_ptr_depth(decayed) < 1)
        return 0;
    elem = type_decay_ptr(decayed);
    if ((elem & 15) == TYPE_VOID || type_size(elem) <= 0)
        return 0;
    return ast_index_subscript_supported(n->b);
}

int ast_index_pointer_expr_elem_type(const struct AstNode *n, int *out_type)
{
    int ptr_type;
    int no_deref;
    int elem;

    if (n == NULL || n->kind != AST_INDEX || n->a == NULL || n->b == NULL)
        return 0;
    if (n->a->kind == AST_IDENT || n->a->kind == AST_MEMBER)
        return 0;
    if (!ast_pointer_expr_type(n->a, &ptr_type, &no_deref) || no_deref)
        return 0;
    if (type_ptr_depth(ptr_type) <= 0)
        return 0;
    elem = type_decay_ptr(ptr_type);
    if (n->row_ndims != 0 && !n->row_object)
        elem = type_add_ptr(n->row_type);
    if ((elem & 15) == TYPE_VOID || type_size(elem) <= 0)
        return 0;
    if (!ast_index_subscript_supported(n->b))
        return 0;
    *out_type = elem;
    return 1;
}

int ast_index_reversed_pointer_expr_elem_type(const struct AstNode *n, int *out_type)
{
    int ptr_type;
    int no_deref;
    int elem;

    if (n == NULL || n->kind != AST_INDEX || n->a == NULL || n->b == NULL)
        return 0;
    /* Check the (cheap) pointer operand first.  The subscript check on n->a can
     * recurse through the whole index-support machinery, so for the common case
     * where n->b is plainly not a pointer (e.g. an ordinary multidimensional
     * array subscript arr[i][j]), bailing here avoids an exponential re-walk of
     * a deeply nested index chain. */
    if (!ast_pointer_expr_type(n->b, &ptr_type, &no_deref) || no_deref)
        return 0;
    if (type_ptr_depth(ptr_type) <= 0)
        return 0;
    elem = type_decay_ptr(ptr_type);
    if ((elem & 15) == TYPE_VOID || type_size(elem) <= 0)
        return 0;
    if (!ast_index_subscript_supported(n->a))
        return 0;
    *out_type = elem;
    return 1;
}

int ast_index_pointer_array_elem_type(const struct AstNode *n, int *out_type)
{
    struct Sym *s;
    int elem_type;

    if (n == NULL || n->kind != AST_INDEX)
        return 0;
    if (n->a == NULL || n->a->kind != AST_IDENT)
        return 0;
    s = ast_type_symbol(n->a);
    if (s == NULL || s->storage == SC_FUNC || !s->is_array)
        return 0;
    if (s->dim_count > 1)
        return 0;
    elem_type = s->type;
    if (type_ptr_depth(elem_type) <= 0 || type_size(elem_type) != 2)
        return 0;
    if (!ast_value_is_plain_int(n->b) && !ast_value_is_long_word(n->b))
        return 0;
    *out_type = elem_type;
    return 1;
}

int ast_index_member_pointer_elem_type(const struct AstNode *n, int *out_type)
{
    int member_type;
    int elem_type;

    if (n == NULL || n->kind != AST_INDEX || n->a == NULL || n->b == NULL)
        return 0;
    if (n->a->kind != AST_MEMBER)
        return 0;
    if (!ast_member_lvalue_type(n->a, &member_type))
        return 0;
    if (type_ptr_depth(member_type) <= 0)
        return 0;
    elem_type = type_decay_ptr(member_type);
    if ((elem_type & 15) == TYPE_VOID || type_size(elem_type) <= 0)
        return 0;
    if (!ast_index_subscript_supported(n->b))
        return 0;
    *out_type = elem_type;
    return 1;
}

/* `p[i]` where p is a scalar pointer identifier (NOT an array) whose element is
 * itself a pointer (e.g. `char **argv` -> `char *`).  The element address is
 * p's pointer value plus i*elem_size, and the result is a 2-byte pointer load.
 * Plain-int (char/int) elements are already
 * covered by ast_index_plain_int_read, so this only opens the pointer-element
 * case (a pointer base of depth >= 2). */
int ast_index_scalar_pointer_elem_type(const struct AstNode *n, int *out_type)
{
    struct Sym *s;
    int elem;

    if (n == NULL || n->kind != AST_INDEX || n->a == NULL || n->b == NULL)
        return 0;
    if (n->a->kind != AST_IDENT)
        return 0;
    s = ast_ident_symbol(n->a);
    if (s == NULL || s->is_const_value || s->storage == SC_FUNC || s->is_array)
        return 0;
    if (type_ptr_depth(s->type) < 2)        /* element must itself be a pointer */
        return 0;
    elem = type_decay_ptr(s->type);
    if (type_size(elem) != 2)
        return 0;
    if (!ast_index_subscript_supported(n->b))
        return 0;
    *out_type = elem;
    return 1;
}

/* Whether the pointer n decays to still designates rows: the elements of a row
 * of the last dimension are plain objects. no_deref is what n itself has. */
static int ast_decayed_no_deref(const struct AstNode *n, int no_deref)
{
    return ast_row_is_object(n) ? n->row_ndims > 1 : no_deref;
}

int ast_pointer_expr_type(const struct AstNode *n, int *out_type,
                                 int *out_no_deref)
{
    struct Sym *s;
    const struct AstNode *lhs;
    int ptr_type;
    int no_deref;
    int base;
    int member_type;
    int elem_size;

    if (n == NULL)
        return 0;

    switch (n->kind) {
    case AST_COMPOUND_LITERAL:
        if (n->sym == NULL || !n->sym->is_array)
            return 0;
        *out_type = type_add_ptr(n->sym->type);
        *out_no_deref = 0;
        return 1;

    case AST_STR_LIT:
        *out_type = TYPE_CHAR | TYPE_PTR;
        *out_no_deref = 0;
        return 1;

    case AST_VA_ARG:
        if (type_ptr_depth(n->type) <= 0 || !ast_va_arg_type(n, NULL))
            return 0;
        *out_type = n->type;
        *out_no_deref = 0;
        return 1;

    case AST_IDENT:
        s = ast_ident_symbol(n);
        if (s == NULL || s->is_const_value)
            return 0;
        /* A function designator decays to a function pointer in every value
         * context except sizeof/address-of.  Treat it like the other pointer
         * expressions here so conditional callees such as
         * `(pick ? first : second)(arg)` can use the existing indirect-call
         * lowering path. */
        if (s->storage == SC_FUNC) {
            *out_type = type_add_ptr(s->type);
            *out_no_deref = 0;
            return 1;
        }
        if (s->is_array) {
            *out_type = type_add_ptr(s->type);
            *out_no_deref = 0;
            return 1;
        }
        if (type_ptr_depth(s->type) <= 0)
            return 0;
        *out_type = s->type;
        *out_no_deref = 0;
        return 1;

    case AST_POSTFIX:
        if (n->op != TOK_INC && n->op != TOK_DEC)
            return 0;
        if (n->a == NULL)
            return 0;
        if (n->a->kind == AST_MEMBER) {
            if (!ast_member_lvalue_type(n->a, &member_type))
                return 0;
            if (type_ptr_depth(member_type) <= 0 || type_size(member_type) != 2)
                return 0;
            *out_type = member_type;
            *out_no_deref = 0;
            return 1;
        }
        if (n->a->kind == AST_INDEX) {
            int elem_type;
            if (!ast_index_lvalue_elem_type(n->a, &elem_type))
                return 0;
            if (type_ptr_depth(elem_type) <= 0 || type_size(elem_type) != 2)
                return 0;
            *out_type = elem_type;
            *out_no_deref = 0;
            return 1;
        }
        if (n->a->kind == AST_UNARY && n->a->op == '*') {
            int deref_type;
            if (!ast_deref_lvalue_type(n->a, &deref_type))
                return 0;
            if (type_ptr_depth(deref_type) <= 0 || type_size(deref_type) != 2)
                return 0;
            *out_type = deref_type;
            *out_no_deref = 0;
            return 1;
        }
        if (n->a->kind != AST_IDENT)
            return 0;
        s = ast_ident_symbol(n->a);
        if (s == NULL || s->is_const_value || s->storage == SC_FUNC || s->is_array)
            return 0;
        if (type_ptr_depth(s->type) <= 0 || type_size(s->type) != 2)
            return 0;
        *out_type = s->type;
        *out_no_deref = 0;
        return 1;

    case AST_UNARY:
        if (n->op == TOK_INC || n->op == TOK_DEC) {
            if (!ast_preincdec_pointer_type(n, &ptr_type))
                return 0;
            *out_type = ptr_type;
            *out_no_deref = 0;
            return 1;
        }
        if (n->op == '&') {
            int elem;
            if (n->a == NULL)
                return 0;
            if (!ast_address_of_value_type(n->a, &elem))
                return 0;
            *out_type = type_add_ptr(elem);
            *out_no_deref = 0;
            return 1;
        }
        if (n->op != '*')
            return 0;
        {
            int decay_type;
            int decay_stride;
            /* The dereference of any pointer-to-array expression (`*(q + 1)`,
             * `*f()`) designates the array: its value is the pointer to the
             * first element, and a multi-dimensional row stays a row. */
            if (n->row_object && n->row_ndims != 0 && n->a != NULL &&
                n->a->row_ndims != 0 && !n->a->row_object &&
                ast_pointer_expr_type(n->a, &ptr_type, &no_deref) &&
                !no_deref) {
                *out_type = type_add_ptr(n->row_type);
                *out_no_deref = n->row_ndims > 1;
                return 1;
            }
            /* `*P` where P is a pointer-to-array (int (*P)[N]) decays, as an
             * rvalue, to a pointer to the array element (value == P). */
            if (ast_deref_pointer_array_decay(n, &decay_type, &decay_stride)) {
                *out_type = decay_type;
                *out_no_deref = (decay_stride > 0);
                return 1;
            }
        }
        if (!ast_pointer_expr_type(n->a, &ptr_type, &no_deref))
            return 0;
        base = no_deref ? ptr_type : type_decay_ptr(ptr_type);
        if (n->row_ndims != 0 && !n->row_object)
            base = type_add_ptr(n->row_type);
        if ((base & 15) == TYPE_VOID && type_ptr_depth(base) == 0)
            base = TYPE_CHAR;
        if (ast_deep_pointer_type(n) != 0)
            base = ast_deep_pointer_type(n);
        if (type_ptr_depth(base) <= 0)
            return 0;
        *out_type = base;
        *out_no_deref = 0;
        return 1;

    case AST_BINARY:
        if (n->op != '+' && n->op != '-')
            return 0;
        if (!ast_pointer_expr_type(n->a, &ptr_type, &no_deref)) {
            if (n->op != '+' || !ast_pointer_expr_type(n->b, &ptr_type, &no_deref))
                return 0;
            elem_size = type_index_elem_size(ptr_type);
            if (!ast_index_subscript_supported(n->a) &&
                !(elem_size == 1 && ast_value_is_long_word(n->a)))
                return 0;
            *out_type = ptr_type;
            *out_no_deref = ast_decayed_no_deref(n->b, no_deref);
            return 1;
        }
        if (n->op == '-' && ast_pointer_expr_type(n->b, &base, &elem_size))
            return 0;
        elem_size = type_index_elem_size(ptr_type);
        if (!ast_index_subscript_supported(n->b) &&
            !(elem_size == 1 && ast_value_is_long_word(n->b)))
            return 0;
        *out_type = ptr_type;
        *out_no_deref = ast_decayed_no_deref(n->a, no_deref);
        return 1;

    case AST_MEMBER:
        if (ast_member_array_field_elem_type(n, &member_type)) {
            if (type_size(member_type) <= 0)
                return 0;
            *out_type = type_add_ptr(member_type);
            *out_no_deref = 0;
            return 1;
        }
        if (!ast_member_lvalue_type(n, &member_type))
            return 0;
        if (type_ptr_depth(member_type) <= 0 || type_size(member_type) != 2)
            return 0;
        *out_type = member_type;
        *out_no_deref = 0;
        return 1;

    case AST_INDEX:
        if (ast_index_deep_pointer_type(n, &member_type) ||
            (ast_index_symbol_nd_elem_type(n, &member_type) &&
             type_ptr_depth(member_type) > 0 && type_size(member_type) == 2)) {
            *out_type = member_type;
            *out_no_deref = 0;
            return 1;
        }
        if (ast_index_array_row_ptr_type(n, &member_type)) {
            *out_type = member_type;
            *out_no_deref = 1;
            return 1;
        }
        if (ast_index_scalar_pointer_elem_type(n, &member_type)) {
            *out_type = member_type;
            *out_no_deref = 0;
            return 1;
        }
        /* A row of a pointer-to-array expression other than a bare name
         * (`f()[i]`, `(*(q + 1))[i]`) decays to the pointer to its first
         * element. */
        if (n->row_object && n->row_ndims != 0 && n->a != NULL &&
            n->a->kind != AST_IDENT && (n->a->kind != AST_MEMBER || !n->a->row_object) &&
            n->a->row_ndims != 0 &&
            ast_pointer_expr_type(n->a, &ptr_type, &no_deref) &&
            ast_index_subscript_supported(n->b)) {
            *out_type = type_add_ptr(n->row_type);
            *out_no_deref = 1;
            return 1;
        }
        /* ast_index_pointer_expr_elem_type's own contract is just "what type
         * does indexing this pointer expression produce" - it hands back
         * whatever element type it finds, pointer or not, which is exactly
         * right for address analysis, which needs the indexed value's type
         * regardless of pointer-ness. Every sibling
         * check in this same case (above and below) re-verifies
         * type_ptr_depth(member_type) > 0 before trusting its result as "n
         * itself is a pointer expression" - this one didn't, so
         * `((int *)p)[0] + a` (index a cast pointer at a constant 0, then
         * add a plain int) misclassified the whole '+' as pointer
         * arithmetic: member_type came back as plain int, ptr_depth 0, but
         * fell through to the accept branch anyway, then
         * a former pointer-arithmetic fast path scaled
         * `a` by sizeof(int) as if it were an array index. Confirmed via a
         * 20-line standalone repro (`x[0] = x[0] + a` on a cast void*
         * doubled every delta) and traced back from tests/cobint.c's
         * documented bump_var/check_idx_bump miscompile - the same shape,
         * `var[vi].v` cast-and-indexed on both sides of a read-modify-write. */
        if (ast_index_pointer_array_elem_type(n, &member_type) ||
            (ast_index_row_elem_type(n, &member_type) &&
             type_ptr_depth(member_type) > 0) ||
            (ast_index_pointer_expr_elem_type(n, &member_type) &&
             type_ptr_depth(member_type) > 0) ||
            (n->a != NULL && n->a->kind == AST_MEMBER &&
             (ast_member_pointer_array_field_elem_type(n->a, &member_type) ||
              (ast_member_lvalue_type(n->a, &member_type) &&
               type_ptr_depth(member_type) > 0 &&
               ast_index_subscript_supported(n->b) &&
               (member_type = type_decay_ptr(member_type),
                type_ptr_depth(member_type) > 0 && type_size(member_type) == 2))))) {
            *out_type = member_type;
            *out_no_deref = 0;
            return 1;
        }
        return 0;

    case AST_CALL:
        if (!ast_expr_supported(n) || n->a == NULL)
            return 0;
        *out_type = ast_call_result_type(n);
        if (type_ptr_depth(*out_type) == 0)
            return 0;
        *out_no_deref = 0;
        return 1;

    case AST_ASSIGN:
        /* `p += n` and `p -= n` also yield the stepped pointer. */
        if ((n->op != '=' && n->op != TOK_ADDEQ && n->op != TOK_SUBEQ) ||
            n->a == NULL)
            return 0;
        lhs = n->a;
        /* `*&q` names q itself. */
        if (lhs->kind == AST_UNARY && lhs->op == '*' && lhs->a != NULL &&
            lhs->a->kind == AST_UNARY && lhs->a->op == '&')
            lhs = lhs->a->a;
        if (lhs == NULL || lhs->kind != AST_IDENT)
            return 0;
        s = ast_ident_symbol(lhs);
        if (s == NULL || s->is_const_value || s->storage == SC_FUNC ||
            s->is_array || type_ptr_depth(s->type) <= 0 || type_size(s->type) != 2)
            return 0;
        if (n->op != '=') {
            /* Judge the step like the statement form so the answer does not
             * depend on whether an enclosing ++/-- statement set the flag. */
            int old_dead = expr_result_dead;
            int supported;
            expr_result_dead = 1;
            supported = ast_expr_supported(n);
            expr_result_dead = old_dead;
            if (!supported)
                return 0;
        } else if (!ast_expr_supported(n))
            return 0;
        *out_type = s->type;
        *out_no_deref = 0;
        return 1;

    case AST_CAST:
        if (type_ptr_depth(n->type) <= 0 || type_size(n->type) != 2)
            return 0;
        if (ast_pointer_expr_type(n->a, &ptr_type, &no_deref)) {
            if (no_deref && !ast_row_is_object(n->a))
                return 0;
            *out_type = n->type;
            *out_no_deref = 0;
            return 1;
        }
        if (!ast_expr_supported(n->a))
            return 0;
        if (!ast_value_is_plain_int(n->a) &&
            !ast_value_is_long_word(n->a) &&
            !ast_value_is_pointer_word(n->a))
            return 0;
        *out_type = n->type;
        *out_no_deref = 0;
        return 1;

    case AST_COND: {
        int true_type;
        int false_type;
        int true_no_deref;
        int false_no_deref;
        int true_ptr;
        int false_ptr;
        if (n->a == NULL || !ast_expr_supported(n->a) ||
            (!ast_value_is_plain_int(n->a) && !ast_value_is_pointer_word(n->a) &&
             !ast_value_is_long_word(n->a) && !ast_value_is_float_word(n->a)))
            return 0;
        true_ptr = ast_pointer_expr_type(n->b, &true_type, &true_no_deref);
        false_ptr = ast_pointer_expr_type(n->c, &false_type, &false_no_deref);
        if (!true_ptr && !ast_null_pointer_const(n->b))
            return 0;
        if (!false_ptr && !ast_null_pointer_const(n->c))
            return 0;
        if (!true_ptr && !false_ptr)
            return 0;
        *out_type = true_ptr ? true_type : false_type;
        *out_no_deref = true_ptr && false_ptr &&
                        ast_decayed_no_deref(n->b, true_no_deref) &&
                        ast_decayed_no_deref(n->c, false_no_deref);
        return 1;
    }

    case AST_COMMA:
        if ((!ast_is_local_self_add_stmt(n->a) && !ast_dead_expr_supported(n->a)) ||
            !ast_pointer_expr_type(n->b, out_type, &no_deref))
            return 0;
        *out_no_deref = ast_decayed_no_deref(n->b, no_deref);
        return 1;

    default:
        return 0;
    }
}

int ast_deref_lvalue_plain_int_type(const struct AstNode *n, int *out_type)
{
    struct Sym *s;
    int ptr_type;
    int no_deref;
    int base;
    int sz;

    if (n == NULL || n->kind != AST_UNARY || n->op != '*')
        return 0;
    if (ast_deref_pointer_array_chain_collect(n, NULL, NULL, NULL, NULL, &base)) {
        if (!ast_is_plain_int_type(base))
            return 0;
        sz = type_size(base);
        if (sz != 1 && sz != 2)
            return 0;
        *out_type = base;
        return 1;
    }
    if (n->a != NULL && n->a->kind == AST_POSTFIX &&
        (n->a->op == TOK_INC || n->a->op == TOK_DEC) &&
        n->a->a != NULL && n->a->a->kind == AST_IDENT) {
        s = ast_type_symbol(n->a->a);
        if (s == NULL || s->is_const_value || s->storage == SC_FUNC || s->is_array)
            return 0;
        if (type_ptr_depth(s->type) <= 0)
            return 0;
        base = type_decay_ptr(s->type);
        if ((base & 15) == TYPE_VOID && type_ptr_depth(base) == 0)
            base = TYPE_CHAR;
        if (!ast_is_plain_int_type(base))
            return 0;
        sz = type_size(base);
        if (sz != 1 && sz != 2)
            return 0;
        *out_type = base;
        return 1;
    }
    if (!ast_pointer_expr_type(n->a, &ptr_type, &no_deref))
        return 0;
    base = no_deref ? ptr_type : type_decay_ptr(ptr_type);
    if ((base & 15) == TYPE_VOID && type_ptr_depth(base) == 0)
        base = TYPE_CHAR;
    if (!ast_is_plain_int_type(base))
        return 0;
    sz = type_size(base);
    if (sz != 1 && sz != 2)
        return 0;
    *out_type = base;
    return 1;
}

int ast_deref_lvalue_type(const struct AstNode *n, int *out_type)
{
    struct Sym *s;
    int ptr_type;
    int no_deref;
    int base;

    if (n == NULL || n->kind != AST_UNARY || n->op != '*')
        return 0;
    if (ast_deref_pointer_array_chain_collect(n, NULL, NULL, NULL, NULL, &base)) {
        *out_type = base;
        return 1;
    }
    if (n->a != NULL && n->a->kind == AST_POSTFIX &&
        (n->a->op == TOK_INC || n->a->op == TOK_DEC) &&
        n->a->a != NULL && n->a->a->kind == AST_IDENT) {
        s = ast_type_symbol(n->a->a);
        if (s == NULL || s->is_const_value || s->storage == SC_FUNC || s->is_array)
            return 0;
        if (type_ptr_depth(s->type) <= 0)
            return 0;
        base = type_decay_ptr(s->type);
        if ((base & 15) == TYPE_VOID && type_ptr_depth(base) == 0)
            base = TYPE_CHAR;
        *out_type = base;
        return 1;
    }
    if (!ast_pointer_expr_type(n->a, &ptr_type, &no_deref))
        return 0;
    base = no_deref ? ptr_type : type_decay_ptr(ptr_type);
    if ((base & 15) == TYPE_VOID && type_ptr_depth(base) == 0)
        base = TYPE_CHAR;
    if (ast_deep_pointer_type(n) != 0)
        base = ast_deep_pointer_type(n);
    *out_type = base;
    return 1;
}

int ast_member_base_type(const struct AstNode *n, int *out_type)
{
    struct Sym *s;
    int no_deref;

    if (n == NULL || n->kind != AST_MEMBER || n->a == NULL)
        return 0;
    if (n->a->kind == AST_IDENT) {
        s = ast_type_symbol(n->a);
        if (s == NULL || s->is_const_value || s->storage == SC_FUNC)
            return 0;
        if (s->is_array) {
            if (n->op != TOK_ARROW || s->dim_count != 1)
                return 0;
            *out_type = type_add_ptr(s->type);
            return 1;
        }
        *out_type = s->type;
        return 1;
    }
    if (n->a->kind == AST_INDEX) {
        if (n->op == TOK_ARROW && ast_pointer_expr_type(n->a, out_type, &no_deref))
            return !no_deref;
        return ast_index_struct_object_type(n->a, out_type);
    }
    if (n->op == '.' && n->a->kind == AST_COMPOUND_LITERAL &&
        type_is_struct_object(n->a->type)) {
        *out_type = n->a->type;
        return 1;
    }
    if (n->op == '.' && n->a->kind == AST_CALL && n->a->a != NULL &&
        n->a->a->kind == AST_IDENT) {
        s = ast_called_symbol(n->a->a);
        if (s != NULL && s->storage == SC_FUNC && type_is_struct_object(s->type) &&
            ast_call_named_args_supported(n->a)) {
            *out_type = s->type;
            return 1;
        }
    }
    if (n->op == '.' &&
        (n->a->kind == AST_COND || n->a->kind == AST_COMMA ||
         n->a->kind == AST_ASSIGN || n->a->kind == AST_CALL)) {
        int value_type = ast_expr_type_for_sizeof(n->a);

        if (type_is_struct_object(value_type) &&
            ast_struct_return_call_assign_supported(value_type, n->a)) {
            *out_type = value_type;
            return 1;
        }
    }
    if (n->op == TOK_ARROW && ast_pointer_expr_type(n->a, out_type, &no_deref))
        return !no_deref;
    if (n->op == '.' && n->a->kind == AST_MEMBER &&
        ast_member_lvalue_type(n->a, out_type))
        return type_is_struct_object(*out_type);
    if (n->op == '.' && n->a->kind == AST_VA_ARG &&
        ast_va_arg_struct_type(n->a, out_type))
        return 1;
    if (n->op == '.' && n->a->kind == AST_UNARY && n->a->op == '*' &&
        ast_pointer_expr_type(n->a->a, out_type, &no_deref)) {
        if (no_deref)
            return 0;
        *out_type = type_decay_ptr(*out_type);
        if ((*out_type & 15) == TYPE_VOID)
            *out_type = TYPE_CHAR;
        return type_is_struct_object(*out_type);
    }
    return 0;
}

int ast_member_array_field_elem_type(const struct AstNode *n, int *out_type)
{
    struct FieldDef *fd;
    int cur_type;
    int sid;

    if (!ast_member_base_type(n, &cur_type))
        return 0;
    if (n->op == TOK_ARROW) {
        if (type_ptr_depth(cur_type) != 1)
            return 0;
    } else if (!type_is_struct_object(cur_type)) {
        return 0;
    }
    sid = base_struct_id_from_type(cur_type);
    fd = find_field_def(sid, n->sval);
    if (fd == NULL || !fd->is_array || fd->bit_width > 0)
        return 0;
    *out_type = fd->elem_type;
    return 1;
}

int ast_member_plain_array_field_elem_type(const struct AstNode *n, int *out_type)
{
    struct FieldDef *fd;
    int cur_type;
    int sid;
    int elem_type;
    int elem_size;

    if (!ast_member_base_type(n, &cur_type))
        return 0;
    if (n->op == TOK_ARROW) {
        if (type_ptr_depth(cur_type) != 1)
            return 0;
    } else if (!type_is_struct_object(cur_type)) {
        return 0;
    }
    sid = base_struct_id_from_type(cur_type);
    fd = find_field_def(sid, n->sval);
    if (fd == NULL || !fd->is_array || fd->bit_width > 0 || fd->dim_count != 1)
        return 0;
    elem_type = fd->elem_type;
    if (!ast_is_plain_int_type(elem_type))
        return 0;
    elem_size = type_size(elem_type);
    if (elem_size != 1 && elem_size != 2)
        return 0;
    *out_type = elem_type;
    return 1;
}

int ast_member_pointer_array_field_elem_type(const struct AstNode *n, int *out_type)
{
    struct FieldDef *fd;
    int cur_type;
    int sid;
    int elem_type;

    if (!ast_member_base_type(n, &cur_type))
        return 0;
    if (n->op == TOK_ARROW) {
        if (type_ptr_depth(cur_type) != 1)
            return 0;
    } else if (!type_is_struct_object(cur_type)) {
        return 0;
    }
    sid = base_struct_id_from_type(cur_type);
    fd = find_field_def(sid, n->sval);
    if (fd == NULL || !fd->is_array || fd->bit_width > 0 || fd->dim_count != 1)
        return 0;
    elem_type = fd->elem_type;
    if (type_ptr_depth(elem_type) <= 0 || type_size(elem_type) != 2)
        return 0;
    *out_type = elem_type;
    return 1;
}

/* A struct field read `id.f` / `id->f` that codegen leaves in HL as a plain
 * 16-bit int value, via the identifier-rooted field machine for a SINGLE field
 * access.  Conservative: a bare-identifier base that is a struct object (for
 * `.`) or a depth-1 pointer to a struct (for `->`), and a field that is a plain
 * int/char SCALAR - non-array, non-bitfield. A 1-byte field is sign/zero-
 * extended, so a char field still yields a valid
 * 16-bit int.  Field arrays, bitfields, nested/chained accesses, and
 * wider/non-int field types are not handled here. */
int ast_member_plain_int_read(const struct AstNode *n)
{
    struct FieldDef *fd;
    int arrow;
    int cur_type;
    int sid;
    int fsz;

    if (n == NULL || n->kind != AST_MEMBER || n->sval == NULL)
        return 0;
    arrow = (n->op == TOK_ARROW);
    if (n->a == NULL)
        return 0;
    if (!ast_member_base_type(n, &cur_type))
        return 0;
    if (arrow) {
        if (type_ptr_depth(cur_type) != 1)
            return 0;                      /* `->` needs a single pointer level */
    } else {
        if (!type_is_struct_object(cur_type))
            return 0;                      /* `.` needs a struct object */
    }
    sid = base_struct_id_from_type(cur_type);
    if (sid <= 0)
        return 0;
    fd = find_field_def(sid, n->sval);
    if (fd == NULL)
        return 0;
    if (fd->is_array || fd->bit_width > 0)
        return 0;                          /* field arrays / bitfields defer */
    if (!ast_is_plain_int_type(fd->type))
        return 0;
    fsz = type_size(fd->type);
    if (fsz != 1 && fsz != 2)
        return 0;
    return 1;
}

/* A bitfield read yields a plain 16-bit int after extraction and any required
 * sign extension. Kept separate from ast_member_plain_int_read so
 * the special non-extracting assign/subscript paths still decline bitfields. */
int ast_member_bitfield_read(const struct AstNode *n)
{
    struct FieldDef *fd;
    int cur_type;
    int sid;

    if (n == NULL || n->kind != AST_MEMBER || n->sval == NULL)
        return 0;
    if (n->a == NULL)
        return 0;
    if (!ast_member_base_type(n, &cur_type))
        return 0;
    if (n->op == TOK_ARROW) {
        if (type_ptr_depth(cur_type) != 1)
            return 0;
    } else if (!type_is_struct_object(cur_type)) {
        return 0;
    }
    sid = base_struct_id_from_type(cur_type);
    if (sid <= 0)
        return 0;
    fd = find_field_def(sid, n->sval);
    if (fd == NULL || fd->is_array || fd->bit_width <= 0)
        return 0;
    return ast_is_plain_int_type(fd->type);
}

int ast_member_bitfield_lvalue_type(const struct AstNode *n, int *out_type)
{
    struct FieldDef *fd;
    int cur_type;
    int sid;

    if (n == NULL || n->kind != AST_MEMBER || n->sval == NULL)
        return 0;
    if (n->a == NULL)
        return 0;
    if (!ast_member_base_type(n, &cur_type))
        return 0;
    if (n->op == TOK_ARROW) {
        if (type_ptr_depth(cur_type) != 1)
            return 0;
    } else if (!type_is_struct_object(cur_type)) {
        return 0;
    }
    sid = base_struct_id_from_type(cur_type);
    if (sid <= 0)
        return 0;
    fd = find_field_def(sid, n->sval);
    if (fd == NULL || fd->is_array || fd->bit_width <= 0)
        return 0;
    if (!ast_is_plain_int_type(fd->type))
        return 0;
    *out_type = fd->type;
    return 1;
}


/* A long-typed struct field read `s.f` / `p->f` is a 32-bit value operand. */
int ast_member_long_read(const struct AstNode *n)
{
    int t;
    if (n == NULL || n->kind != AST_MEMBER)
        return 0;
    if (!ast_member_lvalue_type(n, &t))
        return 0;
    return type_is_long(t);
}

int ast_member_float_read(const struct AstNode *n)
{
    int t;
    if (n == NULL || n->kind != AST_MEMBER)
        return 0;
    if (!ast_member_lvalue_type(n, &t))
        return 0;
    return type_is_float(t);
}

/* A pointer-typed struct field read `s.f` / `p->f` yields a 2-byte pointer
 * rvalue rather than a plain-int field value. */
int ast_member_pointer_read(const struct AstNode *n)
{
    int t;
    if (n == NULL || n->kind != AST_MEMBER)
        return 0;
    if (!ast_member_lvalue_type(n, &t))
        return 0;
    return type_ptr_depth(t) > 0 && type_size(t) == 2;
}

int ast_member_lvalue_type(const struct AstNode *n, int *out_type)
{
    struct FieldDef *fd;
    int cur_type;
    int sid;

    if (n == NULL || n->kind != AST_MEMBER || n->sval == NULL)
        return 0;
    if (n->a == NULL)
        return 0;
    if (!ast_member_base_type(n, &cur_type)) {
        if (n->op == TOK_ARROW && n->a->kind == AST_CALL) {
            fd = ast_unique_field_by_name(n->sval);
            if (fd == NULL || fd->is_array || fd->bit_width > 0)
                return 0;
            *out_type = fd->type;
            return 1;
        }
        return 0;
    }
    if (n->op == TOK_ARROW) {
        if (type_ptr_depth(cur_type) != 1)
            return 0;
    } else if (!type_is_struct_object(cur_type)) {
        return 0;
    }
    sid = base_struct_id_from_type(cur_type);
    fd = find_field_def(sid, n->sval);
    if (fd == NULL && n->op == TOK_ARROW && n->a->kind == AST_CALL)
        fd = ast_unique_field_by_name(n->sval);
    if (fd == NULL || fd->is_array || fd->bit_width > 0)
        return 0;
    *out_type = fd->type;
    return 1;
}

struct FieldDef *ast_unique_field_by_name(const char *name)
{
    struct FieldDef *match;
    int i;

    if (name == NULL)
        return NULL;
    match = NULL;
    for (i = 0; i < nfield_defs; ++i) {
        if (!strcmp(field_defs[i].name, name)) {
            if (match != NULL) {
                bind_stat("A13.unique_field_ambiguous");
                return NULL;
            }
            match = &field_defs[i];
        }
    }
    if (match != NULL)
        bind_stat("A13.unique_field");
    return match;
}

/* A pointer deref read `*p` that codegen leaves in HL as a plain int value.
 * Handled only for `*` applied to a BARE identifier NOT followed by [ . -> (
 * or ++ / -- - which is exactly an AST_UNARY '*' whose operand is a bare
 * AST_IDENT (any trailing postfix would reparent the operand into an
 * INDEX/MEMBER/CALL/POSTFIX node).  Restrict to a single-level pointer to a
 * plain int/char element (size 1 or 2). Function pointers, arrays, const/enum symbols,
 * wider/non-int and void elements are not handled here. */
int ast_deref_plain_int_read(const struct AstNode *n)
{
    struct Sym *s;
    int ptr_type;
    int no_deref;
    int base;

    if (n == NULL || n->kind != AST_UNARY || n->op != '*')
        return 0;
    if (n->a == NULL)
        return 0;
    if (ast_deref_pointer_array_chain_collect(n, NULL, NULL, NULL, NULL, &base))
        return ast_is_plain_int_type(base) &&
               (type_size(base) == 1 || type_size(base) == 2);
    if (n->a->kind != AST_IDENT) {
        if (!ast_pointer_expr_type(n->a, &ptr_type, &no_deref))
            return 0;
        base = no_deref ? ptr_type : type_decay_ptr(ptr_type);
        if ((base & 15) == TYPE_VOID)
            base = TYPE_CHAR;
        if (!ast_is_plain_int_type(base))
            return 0;
        if (type_size(base) != 1 && type_size(base) != 2)
            return 0;
        return 1;
    }
    s = ast_type_symbol(n->a);
    if (s == NULL || s->is_const_value || s->storage == SC_FUNC)
        return 0;
    if (s->is_array) {
        if (s->dim_count > 1)
            return 0;
        base = s->type;
    } else {
        if (type_ptr_depth(s->type) != 1)
            return 0;
        base = type_decay_ptr(s->type);
    }
    if (!ast_is_plain_int_type(base))
        return 0;
    if (type_size(base) != 1 && type_size(base) != 2)
        return 0;
    return 1;
}

/* The cursor of a va builtin: a frame local or parameter va_list, or any
 * other va_list lvalue the expression gate can read (`*q`, `s.ap`, `aps[i]`,
 * `p->ap`, a global).  A nested-block local has no symbol yet and is not
 * supported. */
int ast_va_cursor_supported(const struct AstNode *c)
{
    struct Sym *s;

    if (c == NULL)
        return 0;
    if (c->kind == AST_IDENT) {
        s = ast_type_symbol(c);
        return s != NULL && !s->is_array && !s->is_const_value &&
               s->storage != SC_FUNC && type_ptr_depth(s->type) == 1;
    }
    return ast_expr_supported(c) && ast_value_is_pointer_word(c);
}

/* `va_arg(ap, T)`: reports T for a supported fetch. */
int ast_va_arg_type(const struct AstNode *n, int *out_type)
{
    if (n == NULL || n->kind != AST_VA_ARG || !ast_va_cursor_supported(n->a))
        return 0;
    if (out_type != NULL)
        *out_type = n->type;
    return 1;
}

/* `va_arg(ap, struct T)`: a struct value read in place from the argument
 * slot. */
int ast_va_arg_struct_type(const struct AstNode *n, int *out_type)
{
    int type;

    if (!ast_va_arg_type(n, &type) || !type_is_struct_object(type))
        return 0;
    if (out_type != NULL)
        *out_type = type;
    return 1;
}

int ast_deref_pointer_word_read(const struct AstNode *n)
{
    int ptr_type;
    int no_deref;
    int base;

    if (n == NULL || n->kind != AST_UNARY || n->op != '*' || n->a == NULL)
        return 0;
    if (!ast_pointer_expr_type(n->a, &ptr_type, &no_deref))
        return 0;
    if (ast_row_is_object(n))   /* the value of a row is its address */
        return 1;
    base = no_deref ? ptr_type : type_decay_ptr(ptr_type);
    if (type_ptr_depth(base) <= 0 || type_size(base) != 2)
        return 0;
    return 1;
}

int ast_deref_long_read(const struct AstNode *n)
{
    int ptr_type;
    int no_deref;
    int base;

    if (n == NULL || n->kind != AST_UNARY || n->op != '*' || n->a == NULL)
        return 0;
    if (!ast_pointer_expr_type(n->a, &ptr_type, &no_deref))
        return 0;
    base = no_deref ? ptr_type : type_decay_ptr(ptr_type);
    return type_is_long(base);
}

int ast_deref_float_read(const struct AstNode *n)
{
    int ptr_type;
    int no_deref;
    int base;

    if (n == NULL || n->kind != AST_UNARY || n->op != '*' || n->a == NULL)
        return 0;
    if (!ast_pointer_expr_type(n->a, &ptr_type, &no_deref))
        return 0;
    base = no_deref ? ptr_type : type_decay_ptr(ptr_type);
    return type_is_float(base);
}

/* Classify prefix updates of plain int/char identifiers or struct members,
 * restricting the stored scalar to size 1 or 2. */
int ast_preincdec_plain_int(const struct AstNode *n)
{
    struct Sym *s;
    int val_type;
    int sz;

    if (n == NULL || n->kind != AST_UNARY)
        return 0;
    if (n->op != TOK_INC && n->op != TOK_DEC)
        return 0;
    if (n->a == NULL)
        return 0;
    if (n->a->kind == AST_INDEX) {
        if (!ast_index_lvalue_elem_type(n->a, &val_type))
            return 0;
        if (type_is_long(val_type))
            return 1;
        if (!ast_is_plain_int_type(val_type))
            return 0;
        sz = type_size(val_type);
        return sz == 1 || sz == 2;
    }
    if (n->a->kind == AST_MEMBER) {
        if (!ast_member_bitfield_lvalue_type(n->a, &val_type) &&
            !ast_member_lvalue_type(n->a, &val_type))
            return 0;
        if (type_is_long(val_type))
            return 1;
        if (!ast_is_plain_int_type(val_type))
            return 0;
        sz = type_size(val_type);
        return sz == 1 || sz == 2;
    }
    if (n->a->kind == AST_UNARY && n->a->op == '*') {
        if (!ast_deref_lvalue_type(n->a, &val_type))
            return 0;
        if (type_is_long(val_type))
            return 1;
        if (!ast_is_plain_int_type(val_type))
            return 0;
        sz = type_size(val_type);
        return sz == 1 || sz == 2;
    }
    if (n->a->kind != AST_IDENT)
        return 0;
    s = ast_type_symbol(n->a);
    if (s == NULL || s->is_const_value || s->storage == SC_FUNC || s->is_array)
        return 0;
    if (type_is_long(s->type))
        return 1;
    if (!ast_is_plain_int_type(s->type))
        return 0;
    sz = type_size(s->type);
    if (sz != 1 && sz != 2)
        return 0;
    return 1;
}

int ast_preincdec_pointer_word(const struct AstNode *n)
{
    struct Sym *s;
    int val_type;

    if (n == NULL || n->kind != AST_UNARY)
        return 0;
    if (n->op != TOK_INC && n->op != TOK_DEC)
        return 0;
    if (n->a == NULL)
        return 0;
    if (n->a->kind == AST_INDEX) {
        if (!ast_index_lvalue_elem_type(n->a, &val_type))
            return 0;
        return type_ptr_depth(val_type) > 0 && type_size(val_type) == 2;
    }
    if (n->a->kind == AST_MEMBER) {
        if (!ast_member_lvalue_type(n->a, &val_type))
            return 0;
        return type_ptr_depth(val_type) > 0 && type_size(val_type) == 2;
    }
    if (n->a->kind == AST_UNARY && n->a->op == '*') {
        if (!ast_deref_lvalue_type(n->a, &val_type))
            return 0;
        return type_ptr_depth(val_type) > 0 && type_size(val_type) == 2;
    }
    if (n->a->kind != AST_IDENT)
        return 0;
    s = ast_ident_symbol(n->a);
    if (s == NULL || s->is_const_value || s->storage == SC_FUNC || s->is_array)
        return 0;
    return type_ptr_depth(s->type) > 0 && type_size(s->type) == 2;
}

static int ast_preincdec_pointer_type(const struct AstNode *n, int *out_type)
{
    struct Sym *s;
    int val_type;

    if (!ast_preincdec_pointer_word(n) || n->a == NULL)
        return 0;
    if (n->a->kind == AST_INDEX) {
        if (!ast_index_lvalue_elem_type(n->a, &val_type))
            return 0;
    } else if (n->a->kind == AST_MEMBER) {
        if (!ast_member_lvalue_type(n->a, &val_type))
            return 0;
    } else if (n->a->kind == AST_UNARY && n->a->op == '*') {
        if (!ast_deref_lvalue_type(n->a, &val_type))
            return 0;
    } else if (n->a->kind == AST_IDENT) {
        s = ast_ident_symbol(n->a);
        if (s == NULL)
            return 0;
        val_type = s->type;
    } else {
        return 0;
    }
    *out_type = val_type;
    return 1;
}

/* Classify postfix updates of plain int/char identifiers, struct members, or
 * dereferenced pointers. Restrict the stored value to size 1 or 2 and exclude
 * pointer arithmetic; MIR owns the actual address computation and update. */
int ast_postfix_plain_int(const struct AstNode *n)
{
    struct Sym *s;
    int val_type;
    int sz;

    if (n == NULL || n->kind != AST_POSTFIX)
        return 0;
    if (n->op != TOK_INC && n->op != TOK_DEC)
        return 0;
    if (n->a == NULL)
        return 0;
    if (n->a->kind == AST_INDEX) {
        if (!ast_index_lvalue_elem_type(n->a, &val_type))
            return 0;
        if (!ast_is_plain_int_type(val_type))
            return 0;
        sz = type_size(val_type);
        return sz == 1 || sz == 2;
    }
    if (n->a->kind == AST_MEMBER) {
        if (!ast_member_bitfield_lvalue_type(n->a, &val_type) &&
            !ast_member_lvalue_type(n->a, &val_type))
            return 0;
        if (!ast_is_plain_int_type(val_type))
            return 0;
        sz = type_size(val_type);
        return sz == 1 || sz == 2;
    }
    if (n->a->kind == AST_UNARY && n->a->op == '*') {
        if (!ast_deref_lvalue_plain_int_type(n->a, &val_type))
            return 0;
        sz = type_size(val_type);
        return sz == 1 || sz == 2;
    }
    if (n->a->kind != AST_IDENT)
        return 0;
    s = ast_type_symbol(n->a);
    if (s == NULL || s->is_const_value || s->storage == SC_FUNC || s->is_array)
        return 0;
    if (!ast_is_plain_int_type(s->type))
        return 0;
    sz = type_size(s->type);
    if (sz != 1 && sz != 2)
        return 0;
    /* Accept IX-direct locals/params, global/extern words, any local/parameter, and
     * global/extern BYTES.  A global byte is not is_global_word_sym (that is
     * word-only), so it needs its own clause. MIR supports the same byte
     * address/update semantics for frame objects beyond IX's direct range. */
    if (!sym_can_ix_direct(s) && !is_global_word_sym(s) && s->storage != SC_LOCAL &&
        s->storage != SC_PARAM &&
        !((s->storage == SC_GLOBAL || s->storage == SC_EXTERN) && sz == 1))
        return 0;
    return 1;
}

int ast_address_of_supported(const struct AstNode *n)
{
    int elem;
    return ast_address_of_value_type(n, &elem);
}

int ast_address_of_value_type(const struct AstNode *n, int *out_type)
{
    struct Sym *s;
    int elem;

    if (n == NULL)
        return 0;
    if (n->kind == AST_IDENT) {
        s = ast_type_symbol(n);
        if (s == NULL || s->is_const_value)
            return 0;
        if (s->storage == SC_FUNC) {
            if (out_type)
                *out_type = s->type;
            return 1;
        }
        if (out_type)
            *out_type = s->type;
        return ident_supported(n->sval);
    }
    if (n->kind == AST_INDEX) {
        if (!ast_index_lvalue_elem_type(n, &elem))
            return 0;
        if (out_type)
            *out_type = elem;
        return 1;
    }
    if (n->kind == AST_MEMBER) {
        if (ast_member_array_field_elem_type(n, &elem)) {
            if (out_type)
                *out_type = elem;
            return 1;
        }
        if (!ast_member_lvalue_type(n, &elem))
            return 0;
        if (out_type)
            *out_type = elem;
        return 1;
    }
    if (n->kind == AST_UNARY && n->op == '*') {
        /* &*X collapses to the pointer value X. */
        if (!ast_deref_lvalue_type(n, &elem))
            return 0;
        if (out_type)
            *out_type = elem;
        return 1;
    }
    if (n->kind == AST_COMPOUND_LITERAL) {
        if (out_type)
            *out_type = n->type;
        return 1;
    }
    return 0;
}


int ast_numeric_value_supported(const struct AstNode *n)
{
    return ast_value_is_plain_int(n) || ast_value_is_long_word(n) ||
           ast_value_is_float_word(n);
}

int ast_cond_numeric_supported(const struct AstNode *n)
{
    if (n == NULL || n->kind != AST_COND)
        return 0;
    if (!ast_expr_supported(n->a) ||
        (!ast_value_is_plain_int(n->a) && !ast_value_is_float_word(n->a) &&
         !ast_value_is_pointer_word(n->a) && !ast_value_is_long_word(n->a)))
        return 0;
    if (!ast_expr_supported(n->b) || !ast_numeric_value_supported(n->b))
        return 0;
    if (!ast_expr_supported(n->c) || !ast_numeric_value_supported(n->c))
        return 0;
    return 1;
}

int ast_cond_result_is_float(const struct AstNode *n)
{
    return ast_cond_numeric_supported(n) &&
           (ast_value_is_float_word(n->b) || ast_value_is_float_word(n->c));
}

int ast_cond_result_is_long(const struct AstNode *n)
{
    return ast_cond_numeric_supported(n) && !ast_cond_result_is_float(n) &&
           (ast_value_is_long_word(n->b) || ast_value_is_long_word(n->c));
}

int ast_void_expr_supported(const struct AstNode *n)
{
    struct Sym *s;

    if (n == NULL)
        return 0;
    if (n->kind == AST_CAST && (n->type & 15) == TYPE_VOID)
        return n->a != NULL && ast_expr_supported(n->a);
    if (n->kind == AST_CALL && n->a != NULL && n->a->kind == AST_IDENT) {
        s = ast_called_symbol(n->a);
        return s != NULL && (s->type & 15) == TYPE_VOID && ast_expr_supported(n);
    }
    return 0;
}

int ast_cond_void_supported(const struct AstNode *n)
{
    if (n == NULL || n->kind != AST_COND)
        return 0;
    if (!ast_expr_supported(n->a) ||
        (!ast_value_is_plain_int(n->a) && !ast_value_is_float_word(n->a) &&
         !ast_value_is_pointer_word(n->a) && !ast_value_is_long_word(n->a)))
        return 0;
    return ast_void_expr_supported(n->b) && ast_void_expr_supported(n->c);
}

int ast_index_cmp_cond_supported(const struct AstNode *n)
{
    int lhs_index;
    int rhs_index;

    if (n == NULL || n->kind != AST_BINARY || !is_cmp_op(n->op))
        return 0;
    lhs_index = ast_index_plain_int_read(n->a);
    rhs_index = ast_index_plain_int_read(n->b);
    if (!lhs_index && !rhs_index)
        return 0;
    if (lhs_index && rhs_index)
        return 1;
    if (lhs_index)
        return ast_expr_supported(n->b) && ast_value_is_plain_int(n->b);
    return ast_expr_supported(n->a) && ast_value_is_plain_int(n->a);
}

/* True when a value may be a `&&` / `||` operand: the short-circuit emit only
 * needs the operand evaluated and tested for nonzero, so any supported scalar
 * value works - plain ints, long words, comparisons (already plain int),
 * pointer-word values, floats, and nested logicals.  Comparisons are accepted
 * even when they carry a literal operand (the test-and-branch shape matches
 * without the binary value gate's literal restriction). */
int ast_logical_operand_ok(const struct AstNode *n)
{
    if (n == NULL)
        return 0;
    if (n->kind == AST_LOGAND || n->kind == AST_LOGOR)
        return ast_logical_operand_ok(n->a) && ast_logical_operand_ok(n->b);
    if (n->kind == AST_BINARY && is_cmp_op(n->op))
        return ast_cond_generic(n) && ast_value_is_plain_int(n);
    if (ast_expr_supported(n) &&
        (ast_value_is_plain_int(n) || ast_value_is_pointer_word(n) ||
         ast_value_is_float_word(n) || ast_value_is_long_word(n)))
        return 1;
    return 0;
}

int ast_null_pointer_const(const struct AstNode *n)
{
    long v;
    if (n == NULL)
        return 0;
    if (n->kind == AST_INT_LIT)
        return n->ival == 0;
    if (ast_unary_int_const_fold(n, &v))
        return v == 0;
    return 0;
}

int ast_pointer_cmp_operand_ok(const struct AstNode *n)
{
    int ptr_type;
    int no_deref;
    if (ast_pointer_expr_type(n, &ptr_type, &no_deref))
        return 1;
    return ast_null_pointer_const(n);
}

int ast_pointer_cmp_supported(const struct AstNode *n)
{
    int lhs_type;
    int rhs_type;
    int lhs_no_deref;
    int rhs_no_deref;
    int lhs_ptr;
    int rhs_ptr;

    if (n == NULL || n->kind != AST_BINARY)
        return 0;
    if (!is_cmp_op(n->op))
        return 0;
    lhs_ptr = ast_pointer_expr_type(n->a, &lhs_type, &lhs_no_deref);
    rhs_ptr = ast_pointer_expr_type(n->b, &rhs_type, &rhs_no_deref);
    if (!lhs_ptr && !rhs_ptr)
        return 0;
    return ast_pointer_cmp_operand_ok(n->a) && ast_pointer_cmp_operand_ok(n->b);
}

int ast_pointer_diff_supported(const struct AstNode *n)
{
    int lhs_type;
    int rhs_type;
    int lhs_no_deref;
    int rhs_no_deref;
    int lhs_step;
    int rhs_step;

    if (n == NULL || n->kind != AST_BINARY || n->op != '-')
        return 0;
    if (!ast_pointer_expr_type(n->a, &lhs_type, &lhs_no_deref) ||
        !ast_pointer_expr_type(n->b, &rhs_type, &rhs_no_deref))
        return 0;
    lhs_step = ast_row_stride(n->a);
    rhs_step = ast_row_stride(n->b);
    if (lhs_step > 0 && rhs_step > 0)
        return lhs_step == rhs_step;
    /* The row of a pointer stored in a member, an array or a static is not
     * known. Such a pointer steps by elements everywhere (BUG-277). */
    if ((lhs_no_deref && lhs_step != type_index_elem_size(lhs_type)) ||
        (rhs_no_deref && rhs_step != type_index_elem_size(rhs_type)))
        return 0;
    return type_index_elem_size(lhs_type) >= 1 &&
           type_index_elem_size(lhs_type) == type_index_elem_size(rhs_type);
}

int ast_long_cmp_supported(const struct AstNode *n)
{
    int lhs_long;
    int rhs_long;

    if (n == NULL || n->kind != AST_BINARY || !is_cmp_op(n->op))
        return 0;
    lhs_long = ast_value_is_long_word(n->a);
    rhs_long = ast_value_is_long_word(n->b);
    if (!lhs_long && !rhs_long)
        return 0;
    return (lhs_long || ast_value_is_plain_int(n->a)) &&
           (rhs_long || ast_value_is_plain_int(n->b));
}

int ast_long_arith_supported(const struct AstNode *n)
{
    int lhs_long;

    if (n == NULL || n->kind != AST_BINARY)
        return 0;
    if (n->op != '+' && n->op != '-' && n->op != '*' &&
        n->op != '/' && n->op != '%' &&
        n->op != '&' && n->op != '|' && n->op != '^')
        return 0;
    lhs_long = ast_value_is_long_word(n->a);
    return lhs_long && (ast_value_is_long_word(n->b) || ast_value_is_plain_int(n->b));
}

int ast_mixed_long_rhs_arith_supported(const struct AstNode *n)
{
    if (n == NULL || n->kind != AST_BINARY)
        return 0;
    if (!is_supported_binary_op(n->op) || is_cmp_op(n->op))
        return 0;
    return ast_value_is_plain_int(n->a) && ast_value_is_long_word(n->b);
}

int ast_const_plain_int_binary_supported(const struct AstNode *n)
{
    if (n == NULL || n->kind != AST_BINARY)
        return 0;
    if (!is_supported_binary_op(n->op) && !is_shift_op(n->op))
        return 0;
    /* Admission does not require evaluation: keep zero-divisor operations
     * in MIR so an enclosing runtime guard can leave them unevaluated. */
    return ast_node_is_const(n) && ast_expr_supported(n->a) &&
           ast_expr_supported(n->b) && ast_value_is_plain_int(n->a) &&
           ast_value_is_plain_int(n->b);
}

/* `c ? a : b` whose arms are struct values of `type`. The conditional's type
 * was bound from its arms when the AST was built; an arm whose type was not
 * yet known never reaches here, because it is declined rather than repaired. */
static int ast_struct_cond_value_supported(int type, const struct AstNode *n)
{
    if (n == NULL || n->kind != AST_COND || n->deferred_types ||
        !same_struct_type(type, n->type))
        return 0;
    if (!ast_expr_supported(n->a) ||
        (!ast_value_is_plain_int(n->a) && !ast_value_is_float_word(n->a) &&
         !ast_value_is_pointer_word(n->a) && !ast_value_is_long_word(n->a)))
        return 0;
    return ast_struct_value_expr_supported(type, n->b) &&
           ast_struct_value_expr_supported(type, n->c);
}

/* A call to a function returning `type`, by name or through a pointer. */
static int ast_struct_call_value_supported(int type, const struct AstNode *call)
{
    struct Sym *fn;
    int call_type;

    if (call == NULL || call->kind != AST_CALL || call->a == NULL)
        return 0;
    if (call->a->kind == AST_IDENT) {
        fn = ast_called_symbol(call->a);
        if (fn != NULL && fn->storage == SC_FUNC) {
            return same_struct_type(type, fn->type) &&
                   ast_call_named_args_supported(call);
        }
    }
    return ast_call_indirect_struct_value_supported(call, &call_type) &&
           same_struct_type(type, call_type);
}

/* An expression yielding the address of a struct of `type`: a plain lvalue, a
 * call, a conditional of such values, `(x, value)`, or `(lvalue = value)`. */
int ast_struct_value_expr_supported(int type, const struct AstNode *n)
{
    int value_type;

    if (n == NULL || !type_is_struct_object(type))
        return 0;
    switch (n->kind) {
    case AST_COND:
        return ast_struct_cond_value_supported(type, n);
    case AST_CALL:
        return ast_struct_call_value_supported(type, n);
    case AST_COMMA:
        return n->deferred_types == 0 &&
               (ast_is_local_self_add_stmt(n->a) ||
                ast_dead_expr_supported(n->a)) &&
               ast_struct_value_expr_supported(type, n->b);
    case AST_ASSIGN:
        return n->op == '=' && n->a != NULL &&
               ast_struct_addr_expr_supported(n->a, &value_type) &&
               same_struct_type(type, value_type) &&
               ast_struct_value_expr_supported(type, n->b);
    default:
        return ast_struct_addr_expr_supported(n, &value_type) &&
               same_struct_type(type, value_type);
    }
}

/* A struct value that can initialize, be assigned to, or be passed as an
 * object of `lhs_type` and is not itself a plain lvalue: a call to a function
 * returning that struct, or a conditional, comma or assignment expression
 * choosing, sequencing or copying such values. */
int ast_struct_return_call_assign_supported(int lhs_type,
                                                  const struct AstNode *rhs)
{
    if (!type_is_struct_object(lhs_type) || rhs == NULL)
        return 0;
    if (rhs->kind != AST_COND && rhs->kind != AST_CALL &&
        rhs->kind != AST_COMMA && rhs->kind != AST_ASSIGN)
        return 0;
    return ast_struct_value_expr_supported(lhs_type, rhs);
}

int ast_struct_deref_copy_assign_supported(const struct AstNode *n)
{
    int lhs_type;
    int rhs_type;

    if (n == NULL || n->kind != AST_ASSIGN || n->op != '=' || !expr_result_dead)
        return 0;
    if (n->a == NULL || n->a->kind != AST_UNARY || n->a->op != '*')
        return 0;
    if (n->b == NULL || n->b->kind != AST_UNARY || n->b->op != '*')
        return 0;
    if (!ast_deref_lvalue_type(n->a, &lhs_type) ||
        !ast_deref_lvalue_type(n->b, &rhs_type))
        return 0;
    return type_is_struct_object(lhs_type) && same_struct_type(lhs_type, rhs_type);
}

int ast_struct_member_copy_assign_supported(const struct AstNode *n)
{
    int lhs_type;
    struct Sym *rhs;

    if (n == NULL || n->kind != AST_ASSIGN || n->op != '=' || !expr_result_dead)
        return 0;
    if (n->a == NULL || n->a->kind != AST_MEMBER)
        return 0;
    if (n->b == NULL || n->b->kind != AST_IDENT)
        return 0;
    if (!ast_member_lvalue_type(n->a, &lhs_type) || !type_is_struct_object(lhs_type))
        return 0;
    rhs = ast_type_symbol(n->b);
    return rhs != NULL && !rhs->is_const_value && rhs->storage != SC_FUNC &&
           !rhs->is_array && type_is_struct_object(rhs->type) &&
           same_struct_type(lhs_type, rhs->type);
}

int ast_struct_addr_expr_supported(const struct AstNode *n, int *out_type)
{
    struct Sym *s;
    int t;

    if (n == NULL)
        return 0;
    switch (n->kind) {
    case AST_IDENT:
        s = ast_type_symbol(n);
        if (s == NULL || s->is_const_value || s->storage == SC_FUNC || s->is_array ||
            !type_is_struct_object(s->type))
            return 0;
        if (out_type)
            *out_type = s->type;
        return 1;
    case AST_INDEX:
        if (!ast_index_struct_object_type(n, &t))
            return 0;
        if (out_type)
            *out_type = t;
        return 1;
    case AST_UNARY:
        if (n->op != '*' || !ast_deref_lvalue_type(n, &t) ||
            !type_is_struct_object(t))
            return 0;
        if (out_type)
            *out_type = t;
        return 1;
    case AST_MEMBER:
        if (!ast_member_lvalue_type(n, &t) || !type_is_struct_object(t))
            return 0;
        if (out_type)
            *out_type = t;
        return 1;
    case AST_VA_ARG:
        return ast_va_arg_struct_type(n, out_type);
    case AST_COMPOUND_LITERAL:
        /* A struct-typed compound literal materializes into its backing local
         * and yields that object's address - exactly what the struct-value
         * contexts (by-value argument, copy-assignment) consume. */
        if (!type_is_struct_object(n->type))
            return 0;
        if (out_type)
            *out_type = n->type;
        return 1;
    default:
        return 0;
    }
}

int ast_struct_copy_assign_supported(const struct AstNode *n)
{
    int lhs_type;
    int rhs_type;

    if (n == NULL || n->kind != AST_ASSIGN || n->op != '=' || !expr_result_dead)
        return 0;
    if (!ast_struct_addr_expr_supported(n->a, &lhs_type) ||
        !ast_struct_addr_expr_supported(n->b, &rhs_type))
        return 0;
    return same_struct_type(lhs_type, rhs_type);
}

static int ast_struct_assign_tree_type(const struct AstNode *n, int *out_type)
{
    int lhs_type;
    int rhs_type;

    if (n == NULL || n->kind != AST_ASSIGN || n->op != '=' ||
        !ast_struct_addr_expr_supported(n->a, &lhs_type))
        return 0;
    if (n->b != NULL && n->b->kind == AST_ASSIGN && n->b->op == '=') {
        if (!ast_struct_assign_tree_type(n->b, &rhs_type))
            return 0;
    } else if (!ast_struct_addr_expr_supported(n->b, &rhs_type)) {
        return 0;
    }
    if (!same_struct_type(lhs_type, rhs_type))
        return 0;
    if (out_type)
        *out_type = lhs_type;
    return 1;
}

int ast_struct_chain_copy_assign_supported(const struct AstNode *n)
{
    int result_type;

    if (n == NULL || n->kind != AST_ASSIGN || n->op != '=' ||
        !expr_result_dead || n->b == NULL || n->b->kind != AST_ASSIGN ||
        n->b->op != '=')
        return 0;
    return ast_struct_assign_tree_type(n, &result_type);
}

int ast_is_const_zero_condition(const struct AstNode *n)
{
    long v;
    if (n == NULL)
        return 0;
    if (ast_const_condition_fold(n, &v))
        return v == 0;
    if (n->kind == AST_INT_LIT)
        return n->ival == 0;
    if (ast_unary_int_const_fold(n, &v))
        return v == 0;
    return 0;
}

int ast_is_const_nonzero_condition(const struct AstNode *n)
{
    long v;
    if (n == NULL)
        return 0;
    if (ast_const_condition_fold(n, &v))
        return v != 0;
    if (n->kind == AST_INT_LIT)
        return n->ival != 0;
    if (ast_unary_int_const_fold(n, &v))
        return v != 0;
    return 0;
}
