/**
 * @file dcc_ast_support.c
 * @brief Implements AST support gates, constant folds, and structural proofs.
 *
 * @par Role
 * Caches expression-shape admission, validates call/argument, pointer,
 * aggregate, and assignment forms, folds target-width integers and host-float
 * constants, and proves
 * reusable loop/address transformations used by MIR capture and metadata
 * planning.
 *
 * @par Key entry points
 * ast_expr_supported(), ast_support_cache_begin(), ast_const_*_fold(),
 * ast_call_*_supported(), and the ast_for_*_supported() proof helpers.
 *
 * @par Boundary
 * A successful gate proves the frontend understands a shape; it does not
 * select a production body emitter or establish profitability.
 */
#include <string.h>
#include <stdint.h>
#include "dcc_ast_internal.h"

#define AST_SUPPORT_CACHE_SIZE 4096

struct AstSupportCacheEntry {
    const struct AstNode *node;
    unsigned stamp;
    int dead;
    int value;
};

static struct AstSupportCacheEntry ast_support_cache[AST_SUPPORT_CACHE_SIZE];
static unsigned ast_support_cache_stamp = 1;

static int ast_expr_supported_uncached(const struct AstNode *n);
static int ast_update_lvalue_float_type(const struct AstNode *n, int *out_type);
static int ast_scalar_binary_supported_uncached(const struct AstNode *n);
static int ast_assign_supported_uncached(const struct AstNode *n);
static int ast_other_supported_uncached(const struct AstNode *n);

void ast_support_cache_begin(void)
{
    ast_support_cache_stamp++;
    if (ast_support_cache_stamp == 0) {
        memset(ast_support_cache, 0, sizeof(ast_support_cache));
        ast_support_cache_stamp = 1;
    }
}


/* The plain-int, long, float and pointer value classifiers call one another on the
 * same operands, so a long `a + b + c ...` chain revisits each subtree an
 * exponential number of times.  Memoize results for the duration of one
 * outermost classifier call; the tree and scope cannot change inside it. */
#define AST_VALUE_CACHE_SIZE 8192

struct AstValueCacheEntry {
    const struct AstNode *node;
    unsigned stamp;
    int which;
    int value;
};

/* The file-scope symbol a called name refers to: NULL when a local function
 * pointer hides it, so the call takes its type from the pointer. */
struct Sym *ast_called_symbol(const struct AstNode *callee)
{
    struct Sym *global = find_global(callee->sval);
    const struct Sym *visible = callee->sym != NULL ? callee->sym : ast_type_symbol(callee);

    if (callee->bound_global)
        return global;
    if (callee->decl_id != 0 || callee->decl_pos != 0)     /* a nested declaration */
        return NULL;
    return visible == NULL || visible == global || visible->storage == SC_FUNC ? global : NULL;
}

static struct AstValueCacheEntry ast_value_cache[AST_VALUE_CACHE_SIZE];
static unsigned ast_value_cache_stamp;
static int ast_value_cache_depth;

int ast_value_class_cached(const struct AstNode *n, int which,
                           int (*classify)(const struct AstNode *))
{
    struct AstValueCacheEntry *e;
    unsigned idx;
    int value;

    if (n == NULL)
        return 0;
    if (ast_value_cache_depth == 0 && ++ast_value_cache_stamp == 0) {
        memset(ast_value_cache, 0, sizeof(ast_value_cache));
        ast_value_cache_stamp = 1;
    }
    idx = (unsigned)((((uintptr_t)n >> 4) * 3u + (unsigned)which) &
                     (AST_VALUE_CACHE_SIZE - 1));
    e = &ast_value_cache[idx];
    if (e->stamp == ast_value_cache_stamp && e->node == n && e->which == which)
        return e->value;
    ++ast_value_cache_depth;
    value = classify(n);
    --ast_value_cache_depth;
    e = &ast_value_cache[idx];
    e->node = n;
    e->stamp = ast_value_cache_stamp;
    e->which = which;
    e->value = value;
    return value;
}

int ast_expr_yields_bool01(const struct AstNode *n)
{
    if (n == NULL)
        return 0;
    if (type_is_bool(n->type))
        return 1;
    switch (n->kind) {
    case AST_INT_LIT:
        return n->ival == 0 || n->ival == 1;
    case AST_UNARY:
        return n->op == '!';
    case AST_BINARY:
        return is_cmp_op(n->op);
    case AST_LOGAND:
    case AST_LOGOR:
        return 1;
    case AST_CAST:
        return type_is_bool(n->type);
    default:
        return 0;
    }
}

/* RHS acceptable for storing into a plain-int (char/int) array or pointer
 * element via assignment `n`.  Plain-int, long, and float RHS values all use
 * the generic address store; it narrows long values and converts float values
 * to the destination integer type.  Compound ops remain plain-int-only. */
static int ast_int_elem_assign_rhs_ok(const struct AstNode *n)
{
    /* A compound `a[i] += lv` / `*p &= lv` with a long rhs is computed in
     * long and narrowed back by MIR lowering, as for a named lvalue. */
    return ast_value_is_plain_int(n->b) ||
           (n->op == '=' && (ast_value_is_long_word(n->b) ||
                             ast_value_is_float_word(n->b))) ||
           (n->op != '=' && ast_value_is_long_word(n->b) &&
            ast_expr_supported(n->b));
}

int ast_expr_supported(const struct AstNode *n)
{
    uintptr_t h;
    unsigned idx;
    int dead;
    int value;
    struct AstSupportCacheEntry *e;

    if (n == NULL)
        return 0;

    dead = expr_result_dead ? 1 : 0;
    h = ((uintptr_t)n >> 4) ^ (uintptr_t)(n->kind * 131) ^ (uintptr_t)dead;
    idx = (unsigned)(h & (AST_SUPPORT_CACHE_SIZE - 1));
    e = &ast_support_cache[idx];
    if (e->stamp == ast_support_cache_stamp && e->node == n && e->dead == dead)
        return e->value;

    value = ast_expr_supported_uncached(n);
    e->node = n;
    e->stamp = ast_support_cache_stamp;
    e->dead = dead;
    e->value = value;
    return value;
}

static int ast_scalar_binary_supported_uncached(const struct AstNode *n)
{
    if (n == NULL)
        return 0;
    switch (n->kind) {
    case AST_INT_LIT:
    case AST_FLOAT_LIT:
    case AST_STR_LIT:
    case AST_SIZEOF_EXPR:
    case AST_SIZEOF_TYPE:
    case AST_COMPOUND_LITERAL:
        return 1;
    case AST_IDENT:
        return ident_supported(n->sval);
    case AST_UNARY:
        if (n->op == '&')
            return ast_address_of_supported(n->a);
        if (n->op == '-' || n->op == '+' || n->op == '~' || n->op == '!') {
            /* A unary chain over a single int literal folds to one immediate,
             * so it is emitted directly; allow it.  Other constant operands
             * (binary const, float) decline here to keep their folded form. */
            long fv;
            if (ast_unary_long_const_fold(n, &fv))
                return n->op != '!';
            if (ast_unary_int_const_fold(n, &fv))
                return n->op != '!';
            if ((n->op == '-' || n->op == '+') && n->a != NULL &&
                n->a->kind == AST_FLOAT_LIT)
                return 1;
            /* Unary +/- on a float identifier preserves its float type,
             * including constant operands such as `-PI`. */
            if ((n->op == '-' || n->op == '+') && n->a != NULL &&
                n->a->kind == AST_IDENT) {
                struct Sym *fs = ast_type_symbol(n->a);
                if (fs != NULL && fs->storage != SC_FUNC && !fs->is_array &&
                    type_is_float(fs->type))
                    return 1;
            }
            if ((n->op == '~' || n->op == '-' || n->op == '+') &&
                ast_const_plain_int_binary_supported(n->a))
                return 1;
            if (n->op == '!' && n->a != NULL && n->a->kind == AST_BINARY &&
                is_cmp_op(n->a->op) && ast_expr_supported(n->a) &&
                (ast_value_is_float_word(n->a->a) || ast_value_is_float_word(n->a->b)))
                return 1;
            /* Admit foldable scalar unary expressions regardless of the
             * operand's shape, including logicals and nested binary folds. */
            {
                long cv;
                float fv;
                if (ast_const_scalar_fold(n, &cv))
                    return 1;
                if ((n->op == '+' || n->op == '-') &&
                    type_is_float(ast_expr_type_for_sizeof(n)) &&
                    ast_const_float_fold(n, &fv))
                    return 1;
            }
            /* A constant operand such as -(1.0f / 0.0f) can fail to fold
             * and still be lowered under another unary operator in a
             * branch that never runs. */
            if (ast_node_is_const(n->a)) {
                long cv;

                return (n->a->kind == AST_BINARY || n->a->kind == AST_UNARY) &&
                       !ast_const_scalar_fold(n->a, &cv) &&
                       ast_expr_supported(n->a);
            }
            return ast_expr_supported(n->a);
        }
        /* A bare addressable identifier has a pointer-to-element result.
         * Exclude folded constants and functions, which are not plain objects. */
        if (n->op == '&') {
            struct Sym *as;
            if (n->a == NULL || n->a->kind != AST_IDENT)
                return 0;
            as = ast_type_symbol(n->a);
            if (as == NULL || as->is_const_value || as->storage == SC_FUNC)
                return 0;
            return 1;
        }
        if (n->op == '*')
            return ast_deref_plain_int_read(n) || ast_deref_pointer_word_read(n) ||
                   ast_deref_long_read(n) || ast_deref_float_read(n);
        if (n->op == TOK_INC || n->op == TOK_DEC)
            return ast_preincdec_plain_int(n) || ast_preincdec_pointer_word(n) ||
                   ast_update_lvalue_float_type(n->a, NULL);
        return 0;
    case AST_BINARY:
        if (!is_supported_binary_op(n->op) && !is_shift_op(n->op))
            return 0;
        {
            int ptr_type;
            int no_deref;
            if ((n->op == '+' || n->op == '-') &&
                ast_pointer_expr_type(n, &ptr_type, &no_deref))
                return 1;
        }
        if (ast_const_plain_int_binary_supported(n))
            return 1;
        if (ast_long_cmp_supported(n))
            return 1;
        if (ast_node_is_const(n) && ast_long_arith_supported(n))
            return 1;
        if (ast_node_is_const(n) && ast_mixed_long_rhs_arith_supported(n))
            return 1;
        if (ast_node_is_const(n) && is_shift_op(n->op) &&
            ast_value_is_long_word(n->a))
            return ast_value_is_plain_int(n->b) || ast_value_is_long_word(n->b);
        /* `1U << 7L` (macros): a word shift folds whatever its count's type. */
        if (ast_node_is_const(n) && is_shift_op(n->op) &&
            ast_value_is_plain_int(n->a) && ast_value_is_long_word(n->b))
            return 1;
        if (ast_node_is_const(n) &&
            (is_cmp_op(n->op) || is_float_arith_op(n->op)) &&
            (ast_value_is_float_word(n->a) || ast_value_is_float_word(n->b)))
            return (ast_value_is_float_word(n->a) || ast_value_is_plain_int(n->a) ||
                    ast_value_is_long_word(n->a)) &&
                   (ast_value_is_float_word(n->b) || ast_value_is_plain_int(n->b) ||
                    ast_value_is_long_word(n->b));
        /* Most fully constant expressions should fold to a single immediate;
         * decline unless a narrow plain-int binary slice above has opted in. */
        if (ast_node_is_const(n))
            return 0;
        /* A float literal operand needs the float const-folding path; decline.
         * An integer literal enables constant specialisations for *, /, %,
         * shifts and comparisons (e.g. x*10 becomes a shift/add chain, x<0 a
         * sign-bit test) that are not emitted here; allow a literal only for
         * +, -, &, |, ^, whose AST emit is a single uniform sequence. */
        if (ast_pointer_cmp_supported(n))
            return 1;
        if (ast_pointer_diff_supported(n))
            return 1;
        if (ast_long_arith_supported(n))
            return 1;
        if (ast_mixed_long_rhs_arith_supported(n))
            return 1;
        if (!ast_expr_supported(n->a) || !ast_expr_supported(n->b))
            return 0;
        if (is_cmp_op(n->op) &&
            (ast_value_is_float_word(n->a) || ast_value_is_float_word(n->b)))
            return (ast_value_is_float_word(n->a) || ast_value_is_plain_int(n->a) ||
                    ast_value_is_long_word(n->a)) &&
                   (ast_value_is_float_word(n->b) || ast_value_is_plain_int(n->b) ||
                    ast_value_is_long_word(n->b));
        if (is_float_arith_op(n->op) &&
            (ast_value_is_float_word(n->a) || ast_value_is_float_word(n->b)))
            return (ast_value_is_float_word(n->a) || ast_value_is_plain_int(n->a) ||
                    ast_value_is_long_word(n->a)) &&
                   (ast_value_is_float_word(n->b) || ast_value_is_plain_int(n->b) ||
                    ast_value_is_long_word(n->b));
        if (n->a->kind == AST_FLOAT_LIT || n->b->kind == AST_FLOAT_LIT)
            return 0;
        /* A shift count may be any integer type; MIR lowering narrows a
         * long count (mir_lower_shift_count). */
        if (is_shift_op(n->op) && ast_value_is_long_word(n->a))
            return ast_value_is_plain_int(n->b) || ast_value_is_long_word(n->b);
        if (is_shift_op(n->op) && ast_value_is_plain_int(n->a) &&
            ast_value_is_long_word(n->b))
            return 1;
        /* Only the plain-int branch produces the uniform sequence; pointers,
         * longs, floats and structs use other lowerings. */
        if (!ast_value_is_plain_int(n->a) || !ast_value_is_plain_int(n->b))
            return 0;
        /* Both operands are plain ints, so MIR lowering types the operation
         * from them. The rhs peek (the type of the rhs's first token) is not
         * consulted: for `a + (lb == 0)` it predicts the long lb. */
        return 1;
    default:
        return -1;
    }
}

/* Numeric compound assignments share MIR's load/convert/compute/narrow/store
 * contract. Admission depends on the operands, not the lvalue spelling. */
static int ast_integer_compound_supported(const struct AstNode *n)
{
    int type;
    struct Sym *s;

    switch (n->a->kind) {
    case AST_IDENT:
        s = ast_type_symbol(n->a);
        if (s == NULL || s->is_array || s->is_const_value || s->storage == SC_FUNC)
            return 0;
        type = s->type;
        break;
    case AST_INDEX:
        if (!ast_index_lvalue_elem_type(n->a, &type))
            return 0;
        break;
    case AST_MEMBER:
        if (!ast_member_bitfield_lvalue_type(n->a, &type) &&
            !ast_member_lvalue_type(n->a, &type))
            return 0;
        break;
    case AST_UNARY:
        if (n->a->op != '*' || !ast_deref_lvalue_type(n->a, &type))
            return 0;
        break;
    default:
        return 0;
    }
    if ((!ast_is_plain_int_type(type) && !type_is_long(type)) ||
        type_ptr_depth(type) > 0 ||
        !ast_expr_supported(n->b))
        return 0;
    if (ast_value_is_plain_int(n->b) || ast_value_is_long_word(n->b))
        return 1;
    return (n->op == TOK_ADDEQ || n->op == TOK_SUBEQ ||
            n->op == TOK_MULEQ || n->op == TOK_DIVEQ) &&
           ast_value_is_float_word(n->b);
}

/* The offset of `ptr += n` and `ptr -= n`. */
static int ast_pointer_step_supported(const struct AstNode *n)
{
    return ast_expr_supported(n) &&
           (ast_value_is_plain_int(n) || ast_value_is_long_word(n));
}

static int ast_assign_supported_uncached(const struct AstNode *n)
{
    switch (n->kind) {
    case AST_ASSIGN: {
        /* Integer compounds share a numeric admission policy. Plain assignments
         * and other compound types retain the shape-specific gates below. */
        struct Sym *s;
        int is_compound = (n->op == TOK_ADDEQ || n->op == TOK_SUBEQ ||
                           n->op == TOK_MULEQ || n->op == TOK_DIVEQ ||
                           n->op == TOK_MODEQ || n->op == TOK_ANDEQ ||
                           n->op == TOK_OREQ  || n->op == TOK_XOREQ ||
                           n->op == TOK_SHLEQ || n->op == TOK_SHREQ);
        if (n->op != '=' && !is_compound)
            return 0;
        if (is_compound && ast_integer_compound_supported(n))
            return 1;
        if (ast_global_byte_array_const_store(n, NULL, NULL, NULL))
            return 1;
        if (ast_global_byte_array_fast_store(n, NULL, NULL, NULL, NULL,
                                             NULL, NULL, NULL))
            return 1;
        if (n->op == '=' && n->a->kind == AST_IDENT) {
            s = ast_type_symbol(n->a);
            if (s != NULL && !s->is_array && !s->is_const_value &&
                type_is_struct_object(s->type) &&
                ast_struct_return_call_assign_supported(s->type, n->b))
                return 1;
        }
        if (ast_struct_deref_copy_assign_supported(n))
            return 1;
        if (ast_struct_member_copy_assign_supported(n))
            return 1;
        if (ast_struct_chain_copy_assign_supported(n))
            return 1;
        if (ast_struct_copy_assign_supported(n))
            return 1;
        {
            int lhs_type;
            if (n->op == '=' && ast_struct_addr_expr_supported(n->a, &lhs_type) &&
                ast_struct_return_call_assign_supported(lhs_type, n->b))
                return 1;
        }
        {
            int rhs_ptr_type;
            int rhs_no_deref;
            if (!ast_expr_supported(n->b) && n->b->kind != AST_CAST &&
                !ast_pointer_expr_type(n->b, &rhs_ptr_type, &rhs_no_deref) &&
                !(n->b->kind == AST_CALL && ast_value_is_pointer_word(n->b) &&
                  ast_call_named_args_supported(n->b)) &&
                !ast_value_is_long_word(n->b))
                return 0;
        }
        /* Subscript lvalue store: arr[i] = rhs / arr[i] OP= rhs.  Restricted to
         * an INT element (size 2) so the general address+store lowering is used
         * with no byte-store fast path intervening (the global byte-array fast
         * path needs a size-1 element).  The element/index/base constraints are
         * the same as a plain-int subscript READ. */
        if (n->a->kind == AST_INDEX) {
            struct Sym *base;
            int decayed;
            int elem;
            if (is_compound && expr_result_dead &&
                ast_index_2d_array_elem_type(n->a, &elem) &&
                ast_is_plain_int_type(elem) && type_size(elem) == 2 &&
                ast_value_is_plain_int(n->b))
                return 1;
            if (ast_index_lvalue_elem_type(n->a, &elem)) {
                if (type_is_long(elem)) {
                    if (n->op == '=')
                        return ast_value_is_long_word(n->b) || ast_value_is_plain_int(n->b) ||
                               ast_value_is_float_word(n->b);
                    if (n->op == TOK_SHLEQ || n->op == TOK_SHREQ)
                        return ast_value_is_plain_int(n->b) || ast_value_is_long_word(n->b);
                    if (n->op == TOK_ADDEQ || n->op == TOK_SUBEQ ||
                        n->op == TOK_MULEQ || n->op == TOK_DIVEQ || n->op == TOK_MODEQ ||
                        n->op == TOK_ANDEQ || n->op == TOK_OREQ  || n->op == TOK_XOREQ)
                        return ast_value_is_long_word(n->b) || ast_value_is_plain_int(n->b);
                    return 0;
                }
                if (type_is_float(elem)) {
                    if (n->op == '=')
                        return ast_value_is_float_word(n->b) || ast_value_is_plain_int(n->b) ||
                               ast_value_is_long_word(n->b);
                    if (n->op == TOK_ADDEQ || n->op == TOK_SUBEQ ||
                        n->op == TOK_MULEQ || n->op == TOK_DIVEQ)
                        return ast_value_is_float_word(n->b) || ast_value_is_plain_int(n->b) ||
                               ast_value_is_long_word(n->b);
                    return 0;
                }
                if (type_ptr_depth(elem) > 0) {
                    if (n->op == '=')
                        return type_size(elem) == 2 &&
                               ast_pointer_assign_rhs_supported(n->b);
                    return type_size(elem) == 2 &&
                           (n->op == TOK_ADDEQ || n->op == TOK_SUBEQ) &&
                           ast_pointer_step_supported(n->b);
                }
            }
            /* The common lvalue query above already returns for every long
             * and float element, so the shape-specific fallbacks below only
             * need pointer and narrow-integer policies. */
            /* Deref-of-pointer-to-array subscript store `(*p)[i] = rhs` (p a
             * pointer-to-array local/param, e.g. `int (*p)[4]`).  Long and
             * float element stores are already accepted by the
             * ast_index_lvalue_elem_type block above; add the plain-int and
             * pointer element cases described by
             * ast_index_deref_pointer_array_collect. */
            if (n->op == '=' &&
                ast_index_deref_pointer_array_collect(n->a, &base, NULL, NULL,
                                                      NULL, &elem)) {
                if (type_ptr_depth(elem) > 0)
                    return type_size(elem) == 2 && ast_pointer_assign_rhs_supported(n->b);
                if (ast_is_plain_int_type(elem))
                    return (type_size(elem) == 1 || type_size(elem) == 2) &&
                           ast_int_elem_assign_rhs_ok(n);
            }
            /* The general non-identifier compound tail preserves a word
             * result in HL.  Keep byte elements dead-result-only because
             * their stored truncation is not rebuilt for expression use. */
            if (ast_index_symbol_nd_elem_type(n->a, &elem)) {
                if (n->op != '=' &&
                    !(is_compound &&
                      (expr_result_dead || type_size(elem) == 2)))
                    return 0;
                if (type_ptr_depth(elem) > 0)
                    return n->op == '=' && type_size(elem) == 2 &&
                           ast_pointer_assign_rhs_supported(n->b);
                if (!ast_is_plain_int_type(elem))
                    return 0;
                return (type_size(elem) == 1 || type_size(elem) == 2) &&
                       ast_int_elem_assign_rhs_ok(n);
            }
            if (ast_index_pointer_expr_elem_type(n->a, &elem) ||
                ast_index_row_elem_type(n->a, &elem)) {
                if (n->op != '=')
                    return 0;
                if (type_ptr_depth(elem) > 0)
                    return type_size(elem) == 2 && ast_pointer_assign_rhs_supported(n->b);
                if (!ast_is_plain_int_type(elem))
                    return 0;
                return (type_size(elem) == 1 || type_size(elem) == 2) &&
                       ast_int_elem_assign_rhs_ok(n);
            }
            if (n->op == '=' && ast_index_addressable_addr(n->a)) {
                base = ast_type_symbol(n->a->a);
                decayed = base->is_array ? type_add_ptr(base->type) : base->type;
                elem = type_decay_ptr(decayed);
                if (type_ptr_depth(elem) > 0)
                    return type_size(elem) == 2 && ast_pointer_assign_rhs_supported(n->b);
            }
            if (ast_index_2d_array_elem_type(n->a, &elem)) {
                if (n->op != '=' &&
                    !(is_compound &&
                      (expr_result_dead || type_size(elem) == 2)))
                    return 0;
                if (type_ptr_depth(elem) > 0)
                    return type_size(elem) == 2 && ast_pointer_assign_rhs_supported(n->b);
                if (!ast_is_plain_int_type(elem))
                    return 0;
                return (type_size(elem) == 1 || type_size(elem) == 2) &&
                       ast_int_elem_assign_rhs_ok(n);
            }
            if (ast_index_member_pointer_elem_type(n->a, &elem)) {
                if (type_ptr_depth(elem) > 0)
                    return n->op == '=' && type_size(elem) == 2 &&
                           ast_pointer_assign_rhs_supported(n->b);
                if (!ast_is_plain_int_type(elem))
                    return 0;
                return (type_size(elem) == 2 || (n->op == '=' && type_size(elem) == 1)) &&
                       ast_value_is_plain_int(n->b);
            }
            if (n->a->a->kind == AST_MEMBER &&
                ast_member_pointer_array_field_elem_type(n->a->a, &elem)) {
                if (n->op != '=')
                    return 0;
                if (n->a->b == NULL)
                    return 0;
                if (n->a->b->kind == AST_INT_LIT) {
                    if (!ast_value_is_plain_int(n->a->b))
                        return 0;
                } else {
                    if (ast_node_is_const(n->a->b))
                        return 0;
                    if (!ast_expr_supported(n->a->b) || !ast_value_is_plain_int(n->a->b))
                        return 0;
                }
                return ast_pointer_assign_rhs_supported(n->b);
            }
            if (n->a->a->kind == AST_MEMBER &&
                ast_member_array_field_elem_type(n->a->a, &elem)) {
                if (n->op != '=')
                    return is_compound && expr_result_dead &&
                           ast_is_plain_int_type(elem) && type_size(elem) == 2 &&
                           ast_value_is_plain_int(n->b);
                if (!ast_index_subscript_supported(n->a->b))
                    return 0;
                if (type_is_bool(elem))
                    return ast_value_is_plain_int(n->b) || ast_value_is_long_word(n->b) || ast_value_is_float_word(n->b);
                if (type_ptr_depth(elem) > 0)
                    return type_size(elem) == 2 && ast_pointer_assign_rhs_supported(n->b);
                if (!ast_is_plain_int_type(elem))
                    return 0;
                return type_size(elem) == 1 || type_size(elem) == 2;
            }
            if (!ast_index_plain_int_read(n->a))
                return 0;
            if (n->a->a->kind != AST_IDENT)
                return 0;
            if (!ast_int_elem_assign_rhs_ok(n))
                return 0;
            base = ast_type_symbol(n->a->a);
            /* An enumerator in front of a block-local pointer (`E[p] = v`)
             * names no object. */
            if (base == NULL)
                return 0;
            decayed = base->is_array ? type_add_ptr(base->type) : base->type;
            elem = type_decay_ptr(decayed);
            /* MIR lowering loads, computes, narrows, and stores a byte
             * element whether or not the value is used. */
            if (type_size(elem) != 2 &&
                (type_size(elem) != 1 || (n->op != '=' && !is_compound)))
                return 0;
            return 1;
        }
        /* Member lvalue store: s.f = rhs / p->f OP= rhs.  Plain int fields use
         * the general store lowering; long and float fields also use the
         * wide-value tail for the supported arithmetic compound operators. */
        if (n->a->kind == AST_MEMBER) {
            int field_type;
            if (ast_member_bitfield_lvalue_type(n->a, &field_type)) {
                /* Plain assignment converts numeric RHS values before the
                 * masked bitfield store, just like other integer lvalues. */
                if (n->op == '=')
                    return ast_value_is_plain_int(n->b) ||
                           ast_value_is_long_word(n->b) ||
                           ast_value_is_float_word(n->b);
                return ast_value_is_plain_int(n->b);
            }
            if (!ast_member_lvalue_type(n->a, &field_type))
                return 0;
            if (type_is_long(field_type)) {
                if (n->op == '=')
                    return ast_value_is_long_word(n->b) || ast_value_is_plain_int(n->b) ||
                           ast_value_is_float_word(n->b);
                if (n->op == TOK_SHLEQ || n->op == TOK_SHREQ)
                    return ast_value_is_plain_int(n->b) || ast_value_is_long_word(n->b);
                if (n->op == TOK_ADDEQ || n->op == TOK_SUBEQ ||
                    n->op == TOK_MULEQ || n->op == TOK_DIVEQ || n->op == TOK_MODEQ ||
                    n->op == TOK_ANDEQ || n->op == TOK_OREQ  || n->op == TOK_XOREQ)
                    return ast_value_is_long_word(n->b) || ast_value_is_plain_int(n->b);
                return 0;
            }
            if (type_is_float(field_type)) {
                if (n->op == '=')
                    return ast_value_is_float_word(n->b) || ast_value_is_plain_int(n->b) ||
                           ast_value_is_long_word(n->b);
                  return (n->op == TOK_ADDEQ || n->op == TOK_SUBEQ ||
                        n->op == TOK_MULEQ || n->op == TOK_DIVEQ) &&
                       (ast_value_is_float_word(n->b) || ast_value_is_plain_int(n->b) ||
                        ast_value_is_long_word(n->b));
            }
            if (type_is_bool(field_type))
                return n->op == '=' &&
                       (ast_value_is_plain_int(n->b) || ast_value_is_long_word(n->b) || ast_value_is_float_word(n->b));
            if (type_ptr_depth(field_type) > 0) {
                if (n->op == '=')
                    return type_size(field_type) == 2 &&
                           ast_pointer_assign_rhs_supported(n->b);
                if (type_size(field_type) == 2 &&
                    (n->op == TOK_ADDEQ || n->op == TOK_SUBEQ))
                    return ast_pointer_step_supported(n->b);
                return 0;
            }
            if (!ast_value_is_plain_int(n->b)) {
                /* Plain assignment converts float values and narrows long
                 * values to byte- and word-sized integer fields.  This is the
                 * same defined scalar conversion already admitted for
                 * identifier, indexed, dereferenced, and bit-field lvalues. */
                if (!(n->op == '=' &&
                      (type_size(field_type) == 1 ||
                       type_size(field_type) == 2) &&
                      (ast_value_is_long_word(n->b) ||
                       ast_value_is_float_word(n->b))) &&
                    /* `m.c += lv`: computed in long and narrowed back. */
                    !(n->op != '=' &&
                      (type_size(field_type) == 1 ||
                       type_size(field_type) == 2) &&
                      ast_value_is_long_word(n->b) &&
                      ast_expr_supported(n->b)))
                    return 0;
                return 1;
            }
            if (type_size(field_type) == 1)
                return 1;
            if (type_size(field_type) != 2)
                return 0;
            return 1;
        }
        /* Deref lvalue store: *p = rhs / *p OP= rhs.  `*ident` always uses the
         * general store lowering (no byte fast path matches a leading `*`), so
         * both char* and int* targets are safe.  ast_deref_plain_int_read
         * validates a single-level pointer to a plain int/char (size 1 or 2). */
        if (n->a->kind == AST_UNARY && n->a->op == '*') {
            int deref_type;
            if (!ast_deref_lvalue_type(n->a, &deref_type))
                return 0;
            if (type_ptr_depth(deref_type) > 0) {
                if (n->op == '=')
                    return type_size(deref_type) == 2 &&
                           ast_pointer_assign_rhs_supported(n->b);
                return type_size(deref_type) == 2 &&
                       (n->op == TOK_ADDEQ || n->op == TOK_SUBEQ) &&
                       ast_pointer_step_supported(n->b);
            }
            if (ast_is_plain_int_type(deref_type) &&
                (type_size(deref_type) == 1 || type_size(deref_type) == 2)) {
                /* Plain assignment converts a float rhs or narrows a long rhs
                 * to the pointed-to integer type.  The general lvalue store
                 * tail already performs both conversions, matching identifier,
                 * member, and indexed lvalues. */
                if (n->op == '=' &&
                    (ast_value_is_long_word(n->b) ||
                     ast_value_is_float_word(n->b)))
                    return 1;
                /* `*p &= lv`: computed in long and narrowed back. */
                if (n->op != '=' && ast_value_is_long_word(n->b) &&
                    ast_expr_supported(n->b))
                    return 1;
                return ast_value_is_plain_int(n->b);
            }
            if (n->op != '=') {
                if (type_is_long(deref_type) &&
                    (n->op == TOK_SHLEQ || n->op == TOK_SHREQ))
                    return ast_value_is_plain_int(n->b) || ast_value_is_long_word(n->b);
                if (type_is_long(deref_type) &&
                    (n->op == TOK_ADDEQ || n->op == TOK_SUBEQ ||
                     n->op == TOK_MULEQ || n->op == TOK_DIVEQ ||
                     n->op == TOK_MODEQ || n->op == TOK_ANDEQ ||
                     n->op == TOK_OREQ  || n->op == TOK_XOREQ))
                    return ast_value_is_long_word(n->b) || ast_value_is_plain_int(n->b);
                return type_is_float(deref_type) &&
                       (n->op == TOK_ADDEQ || n->op == TOK_SUBEQ ||
                        n->op == TOK_MULEQ || n->op == TOK_DIVEQ) &&
                       (ast_value_is_float_word(n->b) || ast_value_is_plain_int(n->b) ||
                        ast_value_is_long_word(n->b));
            }
            if (type_is_long(deref_type))
                return ast_value_is_long_word(n->b) || ast_value_is_plain_int(n->b) ||
                       ast_value_is_float_word(n->b);
            if (type_is_float(deref_type))
                return ast_value_is_float_word(n->b) || ast_value_is_plain_int(n->b) ||
                       ast_value_is_long_word(n->b);
            if (type_ptr_depth(deref_type) > 0)
                return type_size(deref_type) == 2 && ast_pointer_assign_rhs_supported(n->b);
            return 0;
        }
        if (n->a->kind != AST_IDENT)
            return 0;
        s = ast_type_symbol(n->a);
        if (s == NULL)
            return 0;
        if (s->is_array || s->is_const_value)
            return 0;
        if (type_is_struct_object(s->type))
            return n->op == '=' &&
                   ast_struct_return_call_assign_supported(s->type, n->b);
        if (type_is_float(s->type)) {
            if (n->op == '=')
                return ast_value_is_float_word(n->b) || ast_value_is_plain_int(n->b) ||
                       ast_value_is_long_word(n->b);
            if (n->op == TOK_ADDEQ || n->op == TOK_SUBEQ ||
                n->op == TOK_MULEQ || n->op == TOK_DIVEQ)
                return ast_value_is_float_word(n->b) || ast_value_is_plain_int(n->b) ||
                       ast_value_is_long_word(n->b);
            return 0;
        }
        if (type_is_long(s->type)) {
            if (n->op == '=')
                return ast_value_is_long_word(n->b) || ast_value_is_plain_int(n->b) ||
                       ast_value_is_float_word(n->b);
            if (n->op == TOK_SHLEQ || n->op == TOK_SHREQ)
                return ast_value_is_plain_int(n->b) || ast_value_is_long_word(n->b);
            if (n->op == TOK_ADDEQ || n->op == TOK_SUBEQ ||
                n->op == TOK_MULEQ || n->op == TOK_DIVEQ || n->op == TOK_MODEQ ||
                n->op == TOK_ANDEQ || n->op == TOK_OREQ  || n->op == TOK_XOREQ)
                return ast_value_is_long_word(n->b) || ast_value_is_plain_int(n->b);
            return 0;
        }
        if (!sym_can_ix_direct(s) && !is_global_word_sym(s) &&
            !(n->op == '=' && type_size(s->type) == 1 &&
                            (s->storage == SC_GLOBAL || s->storage == SC_EXTERN)) &&
                        !(expr_result_dead && type_size(s->type) == 1 &&
                            (s->storage == SC_GLOBAL || s->storage == SC_EXTERN) &&
                            is_compound)) {
            if (n->op != '=') {
                if ((n->op == TOK_SHLEQ || n->op == TOK_SHREQ) &&
                    ast_is_plain_int_type(s->type) &&
                    (type_size(s->type) == 1 || type_size(s->type) == 2))
                    return ast_value_is_plain_int(n->b) ||
                           (ast_value_is_long_word(n->b) &&
                            ast_expr_supported(n->b));
                if ((n->op == TOK_ADDEQ || n->op == TOK_SUBEQ ||
                     n->op == TOK_MULEQ || n->op == TOK_DIVEQ ||
                     n->op == TOK_MODEQ || n->op == TOK_ANDEQ ||
                     n->op == TOK_OREQ || n->op == TOK_XOREQ) &&
                    ast_is_plain_int_type(s->type) &&
                    (type_size(s->type) == 1 || type_size(s->type) == 2))
                    return ast_value_is_plain_int(n->b) ||
                           (ast_value_is_long_word(n->b) &&
                            ast_expr_supported(n->b));
                /* `ptr += n` / `ptr -= n` with ptr itself out
                 * of ix-direct range: mirrors the pointer-lhs case below
                 * (search "Pointer lhs") - ast_gen_dead_expr always emits
                 * this shape through the fully general ast_gen_expr(),
                 * which does not need ptr to be ix-direct addressable, so
                 * decline only when the rhs isn't a supported plain int. */
                if ((n->op == TOK_ADDEQ || n->op == TOK_SUBEQ) &&
                    type_ptr_depth(s->type) > 0)
                    return ast_pointer_step_supported(n->b);
                return 0;
            }
            if (type_ptr_depth(s->type) > 0)
                return expr_result_dead && type_size(s->type) == 2 &&
                       ast_pointer_assign_rhs_supported(n->b);
            if (!ast_is_plain_int_type(s->type) ||
                (type_size(s->type) != 1 && type_size(s->type) != 2))
                return 0;
            /* MIR converts the value before storing it at any frame offset. */
            return ast_value_is_plain_int(n->b) ||
                   ast_value_is_long_word(n->b) || ast_value_is_float_word(n->b);
        }
        if ((expr_result_dead || type_ptr_depth(s->type) > 0) &&
            (n->op == TOK_ADDEQ || n->op == TOK_SUBEQ) &&
            !type_is_long(s->type) && !type_is_float(s->type)) {
            /* Pointer lhs (`ptr += n` / `ptr -= n`) checked first, ahead of
             * the per-rhs-kind fast-path checks below: those exist to admit
             * only an ix-direct (or global-word) rhs into a compact codegen
             * sequence, but the emitter for a dead-result compound pointer
             * add (ast_gen_dead_expr) always falls through to the fully
             * general ast_gen_expr() regardless of the rhs's addressing -
             * there is no separate compact pointer-add sequence for this
             * check to protect.  Requiring rhs ix-direct-ness here only
             * rejected a plain-int rhs local once the frame grew past the
             * (ix+d) +/-127 range (e.g. tests/twhcomma.c's 17th unrolled
             * pointer, whose rhs 'inc16' local no longer fit), even though
             * the general path handles any plain-int rhs. */
            if (type_ptr_depth(s->type) > 0)
                return ast_pointer_step_supported(n->b);
            if (n->b->kind == AST_INT_LIT)
                return 1;
            if (n->b->kind == AST_IDENT) {
                struct Sym *rs = ast_type_symbol(n->b);
                if (sym_can_ix_direct(rs) || is_global_word_sym(rs) ||
                    (rs != NULL &&
                     (rs->storage == SC_GLOBAL || rs->storage == SC_EXTERN) &&
                     !rs->is_array && type_size(rs->type) == 1 &&
                     ast_is_plain_int_type(rs->type)))
                    return 1;
                /* A long global or static takes the general long-rhs rule
                 * below. */
                if (!ast_value_is_long_word(n->b))
                    return 0;
            }
            if (ast_const_plain_int_binary_supported(n->b))
                return 1;
            if (n->b->kind == AST_MEMBER && ast_member_plain_int_read(n->b))
                return 1;
        }
        if (type_ptr_depth(s->type) > 0) {
            if (n->op != '=' || type_size(s->type) != 2)
                return 0;
            return ast_pointer_assign_rhs_supported(n->b);
        }
        if (!ast_is_plain_int_type(s->type))
            return 0;
        if (type_is_bool(s->type) && n->op == '=')
            return ast_value_is_plain_int(n->b) || ast_value_is_long_word(n->b) || ast_value_is_float_word(n->b);
        if (type_size(s->type) == 2 && n->op == '=' &&
            ast_value_is_float_word(n->b))
            return 1;
        if (type_size(s->type) == 2 && n->op == '=' &&
            ast_value_is_long_word(n->b))
            return 1;
        if (type_size(s->type) == 2 &&
            (n->op == TOK_MULEQ || n->op == TOK_DIVEQ || n->op == TOK_MODEQ) &&
            ast_long_word_type(n->b, NULL))
            return 1;
        if (type_size(s->type) == 2 &&
            (n->op == TOK_ANDEQ || n->op == TOK_OREQ || n->op == TOK_XOREQ) &&
            ast_value_is_long_word(n->b))
            return 1;
        if (type_size(s->type) == 2 && n->op == '=' &&
            n->b->kind == AST_CAST && n->b->a != NULL) {
            long fv;
            if (ast_int_const_cast_fold(n->b, &fv))
                return 1;
        }
        if (type_size(s->type) == 1 && n->op == '=' &&
            ast_value_is_float_word(n->b))
            return 1;
        if (type_size(s->type) == 1 && n->op == '=') {
            long fv;
            if (ast_int_const_cast_fold(n->b, &fv))
                return 1;
        }
        if (type_size(s->type) == 1 && n->op == '=' &&
            n->b->kind == AST_CALL && ast_value_is_long_word(n->b))
            return 1;
        /* `c = l` and `c = l + m`: MIR lowering converts any supported long
         * value to the byte, as it does for an explicit cast or a size-2
         * target. */
        if (type_size(s->type) == 1 && n->op == '=' &&
            ast_value_is_long_word(n->b) && ast_expr_supported(n->b))
            return 1;
        /* `x <<= l` / `x >>= l`: the long count is narrowed in lowering. */
        if ((type_size(s->type) == 1 || type_size(s->type) == 2) &&
            (n->op == TOK_SHLEQ || n->op == TOK_SHREQ) &&
            ast_value_is_long_word(n->b) && ast_expr_supported(n->b))
            return 1;
        /* `x OP= l` for a byte or word x: MIR lowering computes in long and
         * narrows the result back (mir_lower_compound_value). */
        if ((type_size(s->type) == 1 || type_size(s->type) == 2) &&
            is_compound && n->op != TOK_SHLEQ && n->op != TOK_SHREQ &&
            ast_value_is_long_word(n->b) && ast_expr_supported(n->b))
            return 1;
        /* A byte-sized ix-direct bitwise compound-assign with a constant
         * integer literal rhs (e.g. `a |= 0xFFL;`) accepts the literal
         * regardless of its own declared type - only its value matters
         * since &/|/^ truncate the same way at 8, 16, or 32 bits.
         * An `L`-suffixed literal is TYPE_LONG, which
         * ast_value_is_plain_int below always declines. */
        if (sym_can_ix_direct(s) && type_size(s->type) == 1 &&
            (n->op == TOK_ANDEQ || n->op == TOK_OREQ || n->op == TOK_XOREQ) &&
            n->b->kind == AST_INT_LIT)
            return 1;
        if (!ast_value_is_plain_int(n->b))
            return 0;
        if (type_size(s->type) == 1) {
            long fv;
            if (n->op != '=') {
                /* The general direct-symbol compound emitter handles every
                 * arithmetic/bitwise operator for a global byte and narrows
                 * the promoted result on store.  This used to admit only
                 * &=/|=/^= even though *=, /=, %=, += and -= use the same
                 * load/combine/store tail. */
                if (expr_result_dead &&
                    (s->storage == SC_GLOBAL || s->storage == SC_EXTERN))
                    return ast_value_is_plain_int(n->b);
                return sym_can_ix_direct(s);
            }
            if (s->storage == SC_GLOBAL || s->storage == SC_EXTERN)
                return 1;
            if (!sym_can_ix_direct(s))
                return 0;
            /* Slice 3: store a supported plain-int rvalue (comparison,
             * arithmetic, ...) into a size-1 (char/bool) ix-direct local.  The
             * general size-1 `=` emit tail evaluates the rhs into HL and
             * emit_store_hl_to_sym_direct stores L only, truncating correctly.
             * Calls use a dedicated emitter below with a truncating
             * store-from-call tail (no byte->int promote).
             * A long-returning call truncates to the low byte the same way
             * (handled by the early long-call return above). */
            if (ast_expr_supported(n->b) && ast_value_is_plain_int(n->b))
                return 1;
            /* Constant casts outside the general support gate can still fold
             * to an immediate store. */
            if (n->b->kind == AST_INT_LIT && n->b->ival >= 0 &&
                n->b->ival <= 255)
                return 1;
            if (ast_unary_int_const_fold(n->b, &fv))
                return 1;
            if (n->b->kind == AST_CAST && n->b->a != NULL &&
                ast_unary_int_const_fold(n->b->a, &fv))
                return 1;
            return 0;
        }
        if ((s->type & 15) != TYPE_INT || type_size(s->type) != 2)
            return 0;
        if (is_compound && expr_result_dead &&
            (n->op == TOK_ADDEQ || n->op == TOK_SUBEQ)) {
            /* Simple dead-result RHS shapes return above; other supported
             * plain-int expressions are valid compound-assignment operands. */
            return ast_value_is_plain_int(n->b);
        }
        return 1;
    }
    default:
        return -1;
    }
}

static int ast_other_supported_uncached(const struct AstNode *n)
{
    switch (n->kind) {
    case AST_INDEX: {
         int elem_type;
        int ptr_type;
        int no_deref;
        return ast_index_plain_int_read(n) || ast_index_long_read(n) ||
               ast_index_float_read(n) ||
             (ast_index_2d_array_elem_type(n, &elem_type) &&
              type_ptr_depth(elem_type) > 0) ||
               ast_pointer_expr_type(n, &ptr_type, &no_deref);
    }
    case AST_VA_START:
        return ast_va_cursor_supported(n->a) && n->b != NULL &&
               n->b->kind == AST_IDENT && ast_type_symbol(n->b) != NULL;
    case AST_VA_END:
        return ast_va_cursor_supported(n->a);
    case AST_VA_COPY:
        return ast_va_cursor_supported(n->a) && ast_va_cursor_supported(n->b);
    case AST_VA_ARG:
        return ast_va_arg_type(n, NULL) && !type_is_struct_object(n->type);
    case AST_CALL: {
        /* Direct, named call `f(a, b, ...)` whose arguments are all 16-bit
         * word values (plain ints or string-literal pointers) pushed as one
         * word each.  Emits the named-call tail (reverse-order arg push +
         * `call name` + emit_cleanup_stack_bytes) for the common case.  Handled
         * elsewhere: calls through a function POINTER (indirect __call_hl);
         * the name-recognised builtins with argument fast paths
         * (strcpy, strlen, strchr, cb_is_zero(p));
         * any prototype that widens an argument to float/long/struct (the push
         * is then 4 bytes / an address, not a single word); and any other
         * non-word argument (a float/long/struct actual, a pointer expression
         * not yet covered by the AST, etc.). */
        int rt;
        struct Sym *cs;
        if (ast_call_star_indirect_supported(n))
            return 1;
        if (ast_call_indirect_supported(n))
            return 1;
        if (!ast_call_named_args_supported(n))
            return 0;
        cs = ast_called_symbol(n->a);
        rt = cs != NULL ? cs->type : TYPE_INT;
        if (type_is_struct_object(rt))
            return expr_result_dead;
        return 1;
    }
    case AST_POSTFIX:
        {
            int pointer_type;
            int no_deref;

            return ast_postfix_plain_int(n) || ast_value_is_long_word(n) ||
                   ast_value_is_float_word(n) ||
                   (ast_pointer_expr_type(n, &pointer_type, &no_deref) &&
                    !no_deref);
        }
    case AST_MEMBER:
        {
            int elem_type;
            return ast_member_plain_int_read(n) || ast_member_bitfield_read(n) ||
                   ast_member_long_read(n) || ast_member_float_read(n) ||
                   ast_member_pointer_read(n) ||
                   ast_member_array_field_elem_type(n, &elem_type);
        }
    case AST_LOGAND:
    case AST_LOGOR:
        /* Short-circuit `a && b` / `a || b`: pure test-and-branch producing a
         * 0/1 int, no arithmetic conversion.  The builder nests these
         * left-associatively, so a recursive walk emits a flat short-circuit
         * chain label-for-label. Constant operands need not fold: a guarded
         * division by zero can remain unevaluated. */
        if (ast_node_is_const(n)) {
            /* A wholly constant logical (`A || B` of macros) still has to be
             * a value where nothing folds it first; accept the foldable ones. */
            long cv;
            if (ast_const_scalar_fold(n, &cv))
                return 1;
        }
        if (!ast_logical_operand_ok(n->a) || !ast_logical_operand_ok(n->b))
            return 0;
        return 1;
    case AST_COND:
        /* `cond ? a : b` with plain-int condition and both arms plain int.
         * For this case the conditional emit takes neither the float nor the
         * long-result path: result_is_float is false (no float arm) and
         * need_long_result is false (no long arm), so the emit reduces to
         * test + true-arm + speculative emit_extend_to_long(true arm) + jp end
         * + false-arm + common_arith_type result.  Restricting all three parts
         * to supported plain-int values keeps that shape and avoids the
         * float-arm and long-widening branches entirely. */
        {
            int ptr_type;
            int no_deref;
            if (ast_pointer_expr_type(n, &ptr_type, &no_deref))
                return 1;
        }
        if (ast_cond_void_supported(n))
            return 1;
        return ast_cond_numeric_supported(n);
    case AST_CAST:
        /* `(type)expr` to an integer target: evaluate the operand, then
         * widen/narrow.  Constant operands are folded to an immediate, so
         * decline to keep it.  Float/long/struct/pointer targets decline
         * (specialised handling). */
        {
            long folded;
            if (ast_int_const_cast_fold(n, &folded))
                return 1;
        }
        if (n->a == NULL)
            return 0;
        if ((n->type & 15) == TYPE_VOID)
            return ast_expr_supported(n->a);
        if (type_is_float(n->type)) {
            if (!ast_expr_supported(n->a))
                return 0;
            return ast_value_is_float_word(n->a) || ast_value_is_plain_int(n->a) ||
                   ast_value_is_long_word(n->a);
        }
        if (type_is_long(n->type)) {
            if (!ast_expr_supported(n->a))
                return 0;
            return ast_value_is_plain_int(n->a) || ast_value_is_long_word(n->a) ||
                   ast_value_is_float_word(n->a) || ast_value_is_pointer_word(n->a);
        }
        if (type_ptr_depth(n->type) > 0 && type_size(n->type) == 2) {
            /* `(T *)expr` has a 16-bit pointer result. Accept pointer operands
             * (mirroring
             * ast_pointer_expr_type's cast rule), integer constants, and
             * plain-int / pointer-word values. */
            int pt, nd;
            if (ast_node_is_const(n->a))
                return ast_value_is_plain_int(n->a);
            if (ast_pointer_expr_type(n->a, &pt, &nd))
                return !nd || ast_row_is_object(n->a);
            if (!ast_expr_supported(n->a))
                return 0;
            return ast_value_is_plain_int(n->a) || ast_value_is_pointer_word(n->a);
        }
        if (!ast_is_plain_int_type(n->type) || type_size(n->type) > 2)
            return 0;
        if (ast_node_is_const(n->a))
            return ast_expr_supported(n->a) &&
                   (ast_value_is_plain_int(n->a) || ast_value_is_long_word(n->a) ||
                    ast_value_is_float_word(n->a));
        if (n->a->kind != AST_CALL && n->a->kind != AST_IDENT &&
            n->a->kind != AST_INDEX && n->a->kind != AST_MEMBER &&
            n->a->kind != AST_BINARY && n->a->kind != AST_UNARY &&
            n->a->kind != AST_POSTFIX &&
            n->a->kind != AST_COMMA && n->a->kind != AST_COND &&
            n->a->kind != AST_CAST && n->a->kind != AST_ASSIGN &&
            n->a->kind != AST_LOGAND && n->a->kind != AST_LOGOR &&
            n->a->kind != AST_SIZEOF_EXPR && n->a->kind != AST_SIZEOF_TYPE &&
            n->a->kind != AST_VA_ARG)
            return 0;                  /* avoid ptr-sub / folded const operands */
        if (n->a->a != NULL && n->a->a->kind == AST_IDENT &&
            n->a->a->sval != NULL && !strcmp(n->a->a->sval, "__offsetof"))
            return 0;                  /* handled by the constant folder */
        return ast_expr_supported(n->a);
    case AST_COMMA:
        /* `a , b`: evaluate the left operand (value discarded), then the
         * right, whose value/type is the result.  Gate the left under the same
         * dead-result rules used by expression statements, so forms such as
         * `(ptr++, *ptr)` do not require a nonexistent value-context lowering
         * for the discarded pointer postfix result. */
        return (ast_is_local_self_add_stmt(n->a) || ast_dead_expr_supported(n->a)) &&
               ast_expr_supported(n->b);
    default:
        return 0;
    }
}

static int ast_expr_supported_uncached(const struct AstNode *n)
{
    int supported;

    if (n == NULL)
        return 0;
    supported = ast_scalar_binary_supported_uncached(n);
    if (supported >= 0)
        return supported;
    supported = ast_assign_supported_uncached(n);
    if (supported >= 0)
        return supported;
    return ast_other_supported_uncached(n);
}

int ast_call_arg_word_supported(const struct AstNode *arg)
{
    struct Sym *s;
    int ptr_type;
    int no_deref;

    if (arg == NULL)
        return 0;
    if (ast_pointer_expr_type(arg, &ptr_type, &no_deref))
        return 1;
    if (!ast_expr_supported(arg))
        return 0;
    if (arg->kind == AST_STR_LIT)
        return 1;                         /* char * literal in HL */
    if (arg->kind == AST_UNARY && arg->op == '&')
        return 1;                         /* object address in HL */
    if (arg->kind == AST_IDENT) {
        s = ast_type_symbol(arg);
        if (s != NULL && !s->is_const_value && s->storage == SC_FUNC)
            return 1;                     /* function designator in HL */
        if (s != NULL && !s->is_const_value && s->storage != SC_FUNC &&
            (s->is_array || type_ptr_depth(s->type) > 0))
            return 1;                     /* pointer/array value in HL */
    }
    return ast_value_is_plain_int(arg);
}

int ast_call_struct_arg_supported(int want_type, const struct AstNode *arg)
{
    return ast_struct_value_expr_supported(want_type, arg);
}

static int ast_update_lvalue_float_type(const struct AstNode *n, int *out_type)
{
    struct Sym *s;
    int val_type;

    if (n == NULL)
        return 0;
    if (n->kind == AST_INDEX) {
        if (!ast_index_lvalue_elem_type(n, &val_type) || !type_is_float(val_type))
            return 0;
        if (out_type)
            *out_type = val_type;
        return 1;
    }
    if (n->kind == AST_MEMBER) {
        if (!ast_member_lvalue_type(n, &val_type) || !type_is_float(val_type))
            return 0;
        if (out_type)
            *out_type = val_type;
        return 1;
    }
    if (n->kind == AST_UNARY && n->op == '*') {
        if (!ast_deref_lvalue_type(n, &val_type) || !type_is_float(val_type))
            return 0;
        if (out_type)
            *out_type = val_type;
        return 1;
    }
    if (n->kind != AST_IDENT)
        return 0;
    s = ast_type_symbol(n);
    if (s == NULL || s->is_const_value || s->storage == SC_FUNC ||
        s->is_array || !type_is_float(s->type))
        return 0;
    if (out_type)
        *out_type = s->type;
    return 1;
}

static int ast_update_lvalue_long_type(const struct AstNode *n, int *out_type)
{
    struct Sym *s;
    int val_type;

    if (n == NULL)
        return 0;
    if (n->kind == AST_INDEX) {
        if (!ast_index_lvalue_elem_type(n, &val_type) || !type_is_long(val_type))
            return 0;
        if (out_type)
            *out_type = val_type;
        return 1;
    }
    if (n->kind == AST_MEMBER) {
        if (!ast_member_lvalue_type(n, &val_type) || !type_is_long(val_type))
            return 0;
        if (out_type)
            *out_type = val_type;
        return 1;
    }
    if (n->kind == AST_UNARY && n->op == '*') {
        if (!ast_deref_lvalue_type(n, &val_type) || !type_is_long(val_type))
            return 0;
        if (out_type)
            *out_type = val_type;
        return 1;
    }
    if (n->kind != AST_IDENT)
        return 0;
    s = ast_type_symbol(n);
    if (s == NULL || s->is_const_value || s->storage == SC_FUNC ||
        s->is_array || !type_is_long(s->type))
        return 0;
    if (out_type)
        *out_type = s->type;
    return 1;
}

static int ast_value_is_long_word_uncached(const struct AstNode *arg);

int ast_value_is_long_word(const struct AstNode *arg)
{
    return ast_value_class_cached(arg, 1, ast_value_is_long_word_uncached);
}

static int ast_value_is_long_word_uncached(const struct AstNode *arg)
{
    struct Sym *s;

    if (arg == NULL)
        return 0;
    if (arg->kind == AST_INT_LIT)
        return type_is_long(arg->type);
    if (arg->kind == AST_VA_ARG)
        return ast_va_arg_type(arg, NULL) &&
               (type_is_long(arg->type) || type_is_float(arg->type));
    if (arg->kind == AST_UNARY) {
        long fv;
        if (ast_unary_long_const_fold(arg, &fv))
            return 1;
        if (arg->op == '*')
            return ast_deref_long_read(arg);
        if ((arg->op == TOK_INC || arg->op == TOK_DEC) && arg->a != NULL)
            return ast_update_lvalue_long_type(arg->a, NULL);
        if ((arg->op == '-' || arg->op == '~' || arg->op == '+') &&
            arg->a != NULL && ast_value_is_long_word(arg->a))
            return 1;
    }
    if (arg->kind == AST_POSTFIX &&
        (arg->op == TOK_INC || arg->op == TOK_DEC) &&
        arg->a != NULL) {
        /* `ul++` / `ul--` as a long-word value (e.g. `old = ul++`).  The
         * postfix emitter now updates the full 32-bit word with carry and
         * returns the old value in DE:HL. */
        return ast_update_lvalue_long_type(arg->a, NULL);
    }
    if (!ast_expr_supported(arg))
        return 0;
    if (arg->kind == AST_COMPOUND_LITERAL)
        return type_is_long(arg->type);
    if (arg->kind == AST_IDENT) {
        s = ast_type_symbol(arg);
         return s != NULL && s->storage != SC_FUNC && !s->is_array &&
             type_is_long(s->type);
    }
    if (arg->kind == AST_CALL && arg->a != NULL && arg->a->kind == AST_IDENT) {
        s = ast_called_symbol(arg->a);
        if (s != NULL && s->storage == SC_FUNC)
            return type_is_long(s->type);
    }
    if (arg->kind == AST_CALL && ast_call_indirect_supported(arg)) {
        int callee_type;
        int no_deref;
        if (ast_pointer_expr_type(arg->a, &callee_type, &no_deref))
            return type_is_long(type_decay_ptr(callee_type));
    }
    if (arg->kind == AST_CALL && ast_call_star_indirect_supported(arg)) {
        return type_is_long(ast_call_result_type(arg));
    }
    if (arg->kind == AST_ASSIGN && arg->a != NULL) {
        int lhs_type;
        if (arg->a->kind == AST_IDENT) {
            s = ast_type_symbol(arg->a);
            return s != NULL && !s->is_const_value && s->storage != SC_FUNC &&
                   !s->is_array && type_is_long(s->type);
        }
        if (arg->a->kind == AST_UNARY && arg->a->op == '*' &&
            ast_deref_lvalue_type(arg->a, &lhs_type))
            return type_is_long(lhs_type);
        if (arg->a->kind == AST_INDEX &&
            ast_index_lvalue_elem_type(arg->a, &lhs_type))
            return type_is_long(lhs_type);
        if (arg->a->kind == AST_MEMBER && ast_member_lvalue_type(arg->a, &lhs_type))
            return type_is_long(lhs_type);
    }
    if (arg->kind == AST_CAST && type_is_long(arg->type))
        return ast_expr_supported(arg);
    if (arg->kind == AST_COMMA)
        return ast_value_is_long_word(arg->b);
    if (arg->kind == AST_COND)
        return ast_cond_result_is_long(arg);
    if (arg->kind == AST_BINARY && is_shift_op(arg->op))
        return ast_value_is_long_word(arg->a) &&
               (ast_value_is_plain_int(arg->b) || ast_value_is_long_word(arg->b));
    if (arg->kind == AST_BINARY && ast_long_arith_supported(arg))
        return 1;
    if (arg->kind == AST_BINARY && ast_mixed_long_rhs_arith_supported(arg))
        return 1;
    if (arg->kind == AST_INDEX)
        return ast_index_long_read(arg);
    return ast_member_long_read(arg);
}

int ast_long_word_type(const struct AstNode *arg, int *out_type)
{
    struct Sym *rhs_sym;

    if (!ast_value_is_long_word(arg))
        return 0;

    switch (arg->kind) {
    case AST_INT_LIT:
    case AST_CAST:
        if (out_type)
            *out_type = arg->type;
        return type_is_long(arg->type);
    case AST_IDENT:
        rhs_sym = ast_type_symbol(arg);
        if (rhs_sym == NULL || rhs_sym->is_const_value || rhs_sym->storage == SC_FUNC ||
            rhs_sym->is_array || !type_is_long(rhs_sym->type))
            return 0;
        if (out_type)
            *out_type = rhs_sym->type;
        return 1;
    case AST_UNARY:
        if (arg->op != TOK_INC && arg->op != TOK_DEC)
            return 0;
        return ast_update_lvalue_long_type(arg->a, out_type);
    case AST_POSTFIX:
        return ast_update_lvalue_long_type(arg->a, out_type);
    case AST_CALL:
        if (arg->a == NULL || arg->a->kind != AST_IDENT)
            return 0;
        rhs_sym = ast_called_symbol(arg->a);
        if (rhs_sym == NULL || !type_is_long(rhs_sym->type))
            return 0;
        if (out_type)
            *out_type = rhs_sym->type;
        return 1;
    default:
        return 0;
    }
}

int ast_call_arg_supported(struct Sym *fn_sym, int arg_index,
                                  const struct AstNode *arg)
{
    int want_type;
    int ptr_type;
    int no_deref;
    struct Sym *arg_sym;

    if (arg == NULL)
        return 0;
    if (ast_pointer_expr_type(arg, &ptr_type, &no_deref))
        return 1;
    if (expected_arg_type(fn_sym, arg_index, &want_type)) {
        if (type_is_struct_object(want_type))
            return ast_call_struct_arg_supported(want_type, arg);
        if (type_is_float(want_type))
            return ast_value_is_float_word(arg) || ast_call_arg_word_supported(arg) ||
                   ast_value_is_long_word(arg);
        if (type_is_long(want_type))
            return ast_value_is_long_word(arg) || ast_call_arg_word_supported(arg) ||
                   ast_value_is_float_word(arg);
        return ast_call_arg_word_supported(arg) || ast_value_is_long_word(arg) ||
               ast_value_is_float_word(arg);
    }
    if (arg->kind == AST_IDENT) {
        arg_sym = ast_type_symbol(arg);
        if (arg_sym != NULL && type_is_struct_object(arg_sym->type))
            return 1;
    }
    if (ast_struct_addr_expr_supported(arg, NULL))
        return 1;
    if (type_is_struct_object(ast_expr_type_for_sizeof(arg)) &&
        ast_struct_value_expr_supported(ast_expr_type_for_sizeof(arg), arg))
        return 1;
    return ast_call_arg_word_supported(arg) || ast_value_is_long_word(arg) ||
           ast_value_is_float_word(arg);
}

/* Direct named call with all arguments supported (return type ignored). */
int ast_call_named_args_supported(const struct AstNode *n)
{
    struct Sym *call_sym;
    struct Sym *fn_sym;
    const char *cname;
    int i;
    if (n == NULL || n->kind != AST_CALL || n->a == NULL ||
        n->a->kind != AST_IDENT)
        return 0;
    cname = n->a->sval;
    if (!strcmp(cname, "cb_is_zero") && n->list_len == 1)
        return 0;
    call_sym = ast_type_symbol(n->a);
    if (call_sym != NULL && call_sym->storage != SC_FUNC &&
        type_ptr_depth(call_sym->type) > 0)
        return 0;
    fn_sym = find_global(cname);
    for (i = 0; i < n->list_len; ++i) {
        if (!ast_call_arg_supported(fn_sym, i, n->list[i]))
            return 0;
    }
    return 1;
}

const struct AstNode *ast_call_star_indirect_base(const struct AstNode *n)
{
    const struct AstNode *callee;
    int saw_star;

    if (n == NULL || n->kind != AST_CALL || n->a == NULL)
        return NULL;
    callee = n->a;
    saw_star = 0;
    while (callee != NULL && callee->kind == AST_UNARY && callee->op == '*') {
        saw_star = 1;
        callee = callee->a;
    }
    return saw_star ? callee : NULL;
}

static int ast_callable_parameter_survives_default_promotion(int type)
{
    if (type_ptr_depth(type) > 0)
        return 1;
    return !type_is_float(type) && !type_is_struct_object(type) &&
        type_size(type) >= 2;
}

static int ast_callable_prototypes_compatible(
    const struct Sym *left, const struct Sym *right, int depth)
{
    const struct Sym *prototype;
    int parameter;
    int left_return;
    int right_return;

    if (left == NULL || right == NULL || depth > 64 ||
        left->is_fastcall != right->is_fastcall)
        return 0;
    left_return = left->storage == SC_FUNC
        ? left->type
        : (left->funcptr_return_type != 0
           ? left->funcptr_return_type : type_decay_ptr(left->type));
    right_return = right->storage == SC_FUNC
        ? right->type
        : (right->funcptr_return_type != 0
           ? right->funcptr_return_type : type_decay_ptr(right->type));
    if (left_return != right_return)
        return 0;
    if (left->funcptr_result_prototype !=
        right->funcptr_result_prototype) {
        if (left->funcptr_result_prototype == NULL ||
            right->funcptr_result_prototype == NULL ||
            !ast_callable_prototypes_compatible(
                left->funcptr_result_prototype,
                right->funcptr_result_prototype, depth + 1))
            return 0;
    }
    if (left->has_proto != right->has_proto) {
        prototype = left->has_proto ? left : right;
        if (prototype->proto_variadic ||
            prototype->proto_nargs < 0 ||
            prototype->proto_nargs > MAX_PROTO_PARAMS)
            return 0;
        for (parameter = 0; parameter < prototype->proto_nargs; ++parameter)
            if (!ast_callable_parameter_survives_default_promotion(
                    prototype->proto_types[parameter]))
                return 0;
        return 1;
    }
    if (!left->has_proto)
        return 1;
    if (left->proto_nargs != right->proto_nargs ||
        left->proto_variadic != right->proto_variadic ||
        left->proto_nargs < 0 || left->proto_nargs > MAX_PROTO_PARAMS)
        return 0;
    for (parameter = 0; parameter < left->proto_nargs; ++parameter)
        if (left->proto_types[parameter] != right->proto_types[parameter])
            return 0;
    return 1;
}

static struct Sym *ast_callable_composite_prototype(
    struct Sym *left, struct Sym *right, int depth)
{
    struct Sym *prototype;

    if (!ast_callable_prototypes_compatible(left, right, depth))
        return NULL;
    prototype = left->has_proto ? left : right;
    if (left->funcptr_result_prototype !=
        right->funcptr_result_prototype) {
        struct Sym *result = ast_callable_composite_prototype(
            left->funcptr_result_prototype,
            right->funcptr_result_prototype, depth + 1);

        if (result == NULL)
            return NULL;
        if (left->has_proto != right->has_proto &&
            ((prototype == left &&
              result != left->funcptr_result_prototype) ||
             (prototype == right &&
              result != right->funcptr_result_prototype)))
            return NULL;
        prototype = result == left->funcptr_result_prototype ? left : right;
    }
    return prototype;
}

static int ast_callable_null_pointer(const struct AstNode *node)
{
    return ast_null_pointer_const(node) ||
        (node != NULL && node->kind == AST_CAST &&
         type_ptr_depth(node->type) == 1 &&
         (type_decay_ptr(node->type) & 15) == TYPE_VOID &&
         ast_null_pointer_const(node->a));
}

/* `dereferenced`: the callee is what `callee` points to, so the address of a
 * function pointer will do. */
static int ast_callable_expr_prototype(
    const struct AstNode *callee, int dereferenced, int depth, struct Sym **prototype)
{
    *prototype = NULL;
    if (callee == NULL || depth > 64)
        return 0;
    if (!dereferenced && callee->kind == AST_UNARY && callee->op == '&') {
        const struct AstNode *addressed = callee->a;
        struct Sym *symbol;

        if (addressed != NULL && addressed->kind == AST_UNARY &&
            addressed->op == '*') {
            callee = addressed->a;
        } else if (addressed != NULL && addressed->kind == AST_IDENT) {
            symbol = addressed->sym != NULL
                ? addressed->sym : ast_type_symbol(addressed);
            if (symbol == NULL || symbol->storage != SC_FUNC)
                return 0;
            callee = addressed;
        } else {
            return 0;
        }
    }
    /* What an element, a step, a sum or an assignment calls has the prototype of its base. */
    while (callee != NULL &&
           (callee->kind == AST_INDEX || callee->kind == AST_POSTFIX ||
            callee->kind == AST_ASSIGN || callee->kind == AST_COMMA ||
            (callee->kind == AST_UNARY &&
             (callee->op == '*' || callee->op == '&' || callee->op == TOK_INC ||
              callee->op == TOK_DEC)) ||
            (callee->kind == AST_BINARY && (callee->op == '+' || callee->op == '-')))) {
        int type;
        int no_deref;

        if (callee->kind == AST_INDEX || (callee->kind == AST_UNARY && callee->op == '*'))
            dereferenced = 1;
        /* Of a sum, ask the right operand: a long sum nests on the left. */
        callee = callee->kind == AST_COMMA || callee->a->kind == AST_INT_LIT ||
                 ((callee->kind == AST_INDEX || (callee->kind == AST_BINARY && callee->op == '+')) &&
                  ast_pointer_expr_type(callee->b, &type, &no_deref))
                     ? callee->b : callee->a;
    }
    if (callee != NULL && callee->kind == AST_CAST) {
        *prototype = callee->sym;
        return *prototype != NULL;
    }
    if (callee != NULL && callee->kind == AST_CALL) {
        struct Sym *producer;
        int status =
            ast_callable_expr_prototype(callee->a, 0, depth + 1, &producer);

        if (status <= 0)
            return status;
        *prototype = producer->funcptr_result_prototype;
        return *prototype != NULL;
    }
    if (callee != NULL && callee->kind == AST_COND) {
        struct Sym *left;
        struct Sym *right;
        int left_status =
            ast_callable_expr_prototype(callee->b, dereferenced, depth + 1, &left);
        int right_status =
            ast_callable_expr_prototype(callee->c, dereferenced, depth + 1, &right);

        if (left_status < 0 || right_status < 0)
            return -1;
        if (left_status == 0 && ast_callable_null_pointer(callee->b)) {
            *prototype = right;
            return right_status;
        }
        if (right_status == 0 && ast_callable_null_pointer(callee->c)) {
            *prototype = left;
            return left_status;
        }
        if (left_status == 0 || right_status == 0)
            return -1;
        *prototype =
            ast_callable_composite_prototype(left, right, depth + 1);
        return *prototype != NULL ? 1 : -1;
    }
    if (callee != NULL && callee->kind == AST_MEMBER) {
        int base_type = ast_expr_type_for_sizeof(callee->a);
        struct FieldDef *field =
            find_field_def(type_struct_id(base_type), callee->sval);

        *prototype = field != NULL ? field->funcptr_prototype : NULL;
        return *prototype != NULL;
    }
    if (callee != NULL && callee->kind == AST_IDENT) {
        *prototype =
            callee->sym != NULL ? callee->sym : ast_ident_symbol(callee);
        return *prototype != NULL;
    }
    return 0;
}

static int ast_indirect_call_prototype(
    const struct AstNode *n, struct Sym **prototype)
{
    *prototype = NULL;
    if (n == NULL || n->kind != AST_CALL || n->a == NULL)
        return 0;
    return ast_callable_expr_prototype(n->a, 0, 0, prototype);
}

struct Sym *ast_indirect_call_proto_sym(const struct AstNode *n)
{
    struct Sym *prototype;

    return ast_indirect_call_prototype(n, &prototype) > 0
        ? prototype : NULL;
}

/* A call through a function pointer whose result is a struct hands the callee
 * a hidden result pointer like a direct struct call, so it is only an
 * expression statement (result discarded) or a struct value consumed by one of
 * the struct-value contexts. */
static int ast_indirect_call_struct_result(const struct AstNode *n)
{
    return type_is_struct_object(ast_call_result_type(n));
}

static int ast_call_star_indirect_supported_as(const struct AstNode *n,
                                               int as_struct_value)
{
    const struct AstNode *base;
    struct Sym *s;
    int callee_type;
    int no_deref;
    int i;
    struct Sym *proto;
    int prototype_status;

    base = ast_call_star_indirect_base(n);
    if (base == NULL)
        return 0;
    if (base->kind == AST_IDENT) {
        s = ast_type_symbol(base);
        if (s == NULL || s->is_const_value || s->is_array)
            return 0;
        if (s->storage != SC_FUNC && type_ptr_depth(s->type) <= 0)
            return 0;
    } else {
        if (base->kind == AST_INDEX) {
            if (!ast_index_lvalue_elem_type(base, &callee_type) ||
                type_ptr_depth(callee_type) <= 0 || type_size(callee_type) != 2)
                callee_type = TYPE_INT | TYPE_PTR;
            no_deref = 0;
        } else if (!ast_pointer_expr_type(base, &callee_type, &no_deref) || no_deref) {
                return 0;
        }
        if (type_ptr_depth(callee_type) <= 0 || type_size(callee_type) != 2)
            return 0;
    }
    prototype_status = ast_indirect_call_prototype(n, &proto);
    if (prototype_status < 0)
        return 0;
    if (proto != NULL && proto->is_fastcall)
        return 0;
    if (proto != NULL && proto->has_proto &&
        ((!proto->proto_variadic && n->list_len != proto->proto_nargs) ||
         (proto->proto_variadic && n->list_len < proto->proto_nargs)))
        return 0;
    for (i = 0; i < n->list_len; ++i) {
        if (!ast_call_arg_supported(proto, i, n->list[i]))
            return 0;
    }
    if (ast_indirect_call_struct_result(n))
        return as_struct_value || expr_result_dead;
    return 1;
}

int ast_call_star_indirect_supported(const struct AstNode *n)
{
    return ast_call_star_indirect_supported_as(n, 0);
}

static int ast_call_indirect_supported_as(const struct AstNode *n,
                                          int as_struct_value)
{
    struct Sym *callee_sym;
    int callee_type;
    int no_deref;
    int i;
    struct Sym *proto;
    int prototype_status;

    if (n == NULL || n->kind != AST_CALL || n->a == NULL)
        return 0;
    if (n->a->kind == AST_IDENT) {
        callee_sym = ast_type_symbol(n->a);
        if (callee_sym == NULL || callee_sym->storage == SC_FUNC ||
            type_ptr_depth(callee_sym->type) <= 0)
            return 0;
    }
    if (!ast_pointer_expr_type(n->a, &callee_type, &no_deref) || no_deref)
        return 0;
    if (type_ptr_depth(callee_type) <= 0 || type_size(callee_type) != 2)
        return 0;
    if (type_is_struct_object(type_decay_ptr(callee_type)) &&
        !ast_indirect_call_struct_result(n))
        return 0;
    prototype_status = ast_indirect_call_prototype(n, &proto);
    if (prototype_status < 0)
        return 0;
    if (proto != NULL && proto->is_fastcall)
        return 0;
    if (proto != NULL && proto->has_proto &&
        ((!proto->proto_variadic && n->list_len != proto->proto_nargs) ||
         (proto->proto_variadic && n->list_len < proto->proto_nargs)))
        return 0;
    for (i = 0; i < n->list_len; ++i) {
        if (!ast_call_arg_supported(proto, i, n->list[i]))
            return 0;
    }
    if (ast_indirect_call_struct_result(n))
        return as_struct_value || expr_result_dead;
    return 1;
}

int ast_call_indirect_supported(const struct AstNode *n)
{
    return ast_call_indirect_supported_as(n, 0);
}

/* A struct-returning call through a function pointer, usable wherever a
 * struct value is consumed. */
int ast_call_indirect_struct_value_supported(const struct AstNode *n,
                                             int *out_type)
{
    int type;

    if (n == NULL || n->kind != AST_CALL || n->a == NULL)
        return 0;
    if (n->a->kind == AST_IDENT) {
        const struct Sym *callee = ast_type_symbol(n->a);

        if (callee == NULL || callee->storage == SC_FUNC)
            return 0;
    }
    type = ast_call_result_type(n);
    if (!type_is_struct_object(type))
        return 0;
    if (!ast_call_star_indirect_supported_as(n, 1) &&
        !ast_call_indirect_supported_as(n, 1))
        return 0;
    if (out_type != NULL)
        *out_type = type;
    return 1;
}

static int ast_value_is_float_word_uncached(const struct AstNode *arg);

int ast_value_is_float_word(const struct AstNode *arg)
{
    return ast_value_class_cached(arg, 2, ast_value_is_float_word_uncached);
}

static int ast_value_is_float_word_uncached(const struct AstNode *arg)
{
    struct Sym *s;

    if (arg == NULL)
        return 0;
    /* Prove the stored lvalue before expression admission, which itself asks
     * whether a postfix expression yields float. */
    if ((arg->kind == AST_UNARY || arg->kind == AST_POSTFIX) &&
        (arg->op == TOK_INC || arg->op == TOK_DEC))
        return ast_update_lvalue_float_type(arg->a, NULL);
    if (!ast_expr_supported(arg))
        return 0;
    if (arg->kind == AST_FLOAT_LIT)
        return 1;
    if (arg->kind == AST_VA_ARG)
        return type_is_float(arg->type);
    if (arg->kind == AST_COMPOUND_LITERAL)
        return type_is_float(arg->type);
    if (arg->kind == AST_UNARY && (arg->op == '-' || arg->op == '+') &&
        arg->a != NULL)
        return ast_value_is_float_word(arg->a);
    if (arg->kind == AST_UNARY && arg->op == '*')
        return ast_deref_float_read(arg);
    if (arg->kind == AST_IDENT) {
        s = ast_type_symbol(arg);
        return s != NULL && s->storage != SC_FUNC && !s->is_array &&
               type_is_float(s->type);
    }
    if (arg->kind == AST_CALL && arg->a != NULL && arg->a->kind == AST_IDENT) {
        s = ast_called_symbol(arg->a);
        if (s != NULL && s->storage == SC_FUNC)
            return type_is_float(s->type);
    }
    if (arg->kind == AST_CALL && ast_call_indirect_supported(arg)) {
        int callee_type;
        int no_deref;
        if (ast_pointer_expr_type(arg->a, &callee_type, &no_deref))
            return type_is_float(type_decay_ptr(callee_type));
    }
    if (arg->kind == AST_CALL && ast_call_star_indirect_supported(arg)) {
        return type_is_float(ast_call_result_type(arg));
    }
    if (arg->kind == AST_CAST && type_is_float(arg->type))
        return ast_expr_supported(arg);
    if (arg->kind == AST_ASSIGN && arg->a != NULL) {
        int lhs_type;
        if (arg->a->kind == AST_IDENT) {
            s = ast_type_symbol(arg->a);
            return s != NULL && !s->is_const_value && s->storage != SC_FUNC &&
                   !s->is_array && type_is_float(s->type);
        }
        if (arg->a->kind == AST_UNARY && arg->a->op == '*' &&
            ast_deref_lvalue_type(arg->a, &lhs_type))
            return type_is_float(lhs_type);
        if (arg->a->kind == AST_INDEX &&
            ast_index_lvalue_elem_type(arg->a, &lhs_type))
            return type_is_float(lhs_type);
        if (arg->a->kind == AST_MEMBER && ast_member_lvalue_type(arg->a, &lhs_type))
            return type_is_float(lhs_type);
    }
    if (arg->kind == AST_COND)
        return ast_cond_result_is_float(arg);
    if (arg->kind == AST_COMMA)
        return ast_value_is_float_word(arg->b);
    if (arg->kind == AST_BINARY && is_float_arith_op(arg->op)) {
        int lhs_float = ast_value_is_float_word(arg->a);
        int rhs_float = ast_value_is_float_word(arg->b);
        if (!lhs_float && !rhs_float)
            return 0;
        return (lhs_float || ast_value_is_plain_int(arg->a) ||
                ast_value_is_long_word(arg->a)) &&
               (rhs_float || ast_value_is_plain_int(arg->b) ||
                ast_value_is_long_word(arg->b));
    }
    if (arg->kind == AST_INDEX)
        return ast_index_float_read(arg);
    if (arg->kind == AST_MEMBER)
        return ast_member_float_read(arg);
    return 0;
}

static int ast_value_is_pointer_word_uncached(const struct AstNode *n);

int ast_value_is_pointer_word(const struct AstNode *n)
{
    return ast_value_class_cached(n, 3, ast_value_is_pointer_word_uncached);
}

static int ast_value_is_pointer_word_uncached(const struct AstNode *n)
{
    struct Sym *s;
    int ptr_type;
    int no_deref;
    if (n == NULL)
        return 0;
    switch (n->kind) {
    case AST_STR_LIT:
        return 1;
    case AST_VA_ARG:
        return type_ptr_depth(n->type) > 0 && ast_va_arg_type(n, NULL);
    case AST_UNARY:
        if (n->op == '&')
            return ast_address_of_supported(n->a);
        if (n->op == '*')
            return ast_deref_pointer_word_read(n);
        return ast_pointer_expr_type(n, &ptr_type, &no_deref);
    case AST_IDENT:
        s = ast_type_symbol(n);
         return s != NULL && !s->is_const_value &&
             (s->storage == SC_FUNC || s->is_array || type_ptr_depth(s->type) > 0);
    case AST_CALL:
        if (n->a == NULL || n->a->kind != AST_IDENT)
            return 0;
        s = ast_called_symbol(n->a);
        return s != NULL && type_ptr_depth(s->type) > 0;
    case AST_MEMBER:
        return ast_member_pointer_read(n);
    case AST_INDEX: {
        int elem_type;
        return ast_pointer_expr_type(n, &ptr_type, &no_deref) ||
               (ast_index_2d_array_elem_type(n, &elem_type) &&
                type_ptr_depth(elem_type) > 0);
    }
    case AST_ASSIGN:
        /* A chained assignment `p = q = expr` yields the value just stored
         * into its own lhs - mirrors ast_value_is_plain_int's AST_ASSIGN
         * case, which already does this for the plain-int sibling. Without
         * this, an inner pointer-valued chained assignment (`p.next = p.end
         * = y;`) has no way to be recognised as a pointer-word rhs. */
        return ast_expr_supported(n) && ast_value_is_pointer_word(n->a);
    case AST_COMMA:
        return ast_value_is_pointer_word(n->b);
    default:    /* a sum, a cast, a step or a `?:` */
        return ast_pointer_expr_type(n, &ptr_type, &no_deref);
    }
}

int ast_pointer_assign_rhs_supported(const struct AstNode *n)
{
    const struct AstNode *value;
    int ptr_type;
    int no_deref;
    if (n == NULL)
        return 0;
    value = (n->kind == AST_CAST) ? n->a : n;
    if (ast_null_pointer_const(value))
        return 1;
    if (n->kind == AST_CAST && ast_expr_supported(value) &&
        ast_value_is_plain_int(value))
        return 1;
    if (ast_pointer_expr_type(value, &ptr_type, &no_deref))
        return 1;
    if (value != NULL && value->kind == AST_CALL &&
        ast_value_is_pointer_word(value) && ast_call_named_args_supported(value))
        return 1;                      /* pointer-returning direct call */
    return ast_expr_supported(value) && ast_value_is_pointer_word(value);
}

/* A unary chain (-, +, ~) bottoming out in a single non-long INT_LIT folds to
 * a 16-bit immediate.  Returns 1 and stores the folded value when foldable;
 * 0 otherwise. */
int ast_unary_int_const_fold(const struct AstNode *n, long *out)
{
    long v;
    if (n == NULL)
        return 0;
    if (n->kind == AST_INT_LIT) {
        if (type_is_long(n->type))
            return 0;
        *out = n->ival;
        return 1;
    }
    if (n->kind == AST_UNARY && !type_is_long(n->type) &&
        (n->op == '-' || n->op == '+' || n->op == '~') &&
        ast_unary_int_const_fold(n->a, &v)) {
        *out = (n->op == '-') ? -v : (n->op == '~') ? ~v : v;
        return 1;
    }
    return 0;
}

int ast_int_const_cast_fold(const struct AstNode *n, long *out)
{
    long v;

    if (ast_unary_int_const_fold(n, out))
        return 1;
    if (n == NULL || n->kind != AST_CAST || n->a == NULL)
        return 0;
    if (!ast_is_plain_int_type(n->type) || type_size(n->type) > 2)
        return 0;
    if (!ast_int_const_cast_fold(n->a, &v))
        return 0;
    *out = v;
    return 1;
}

int ast_unary_long_const_fold(const struct AstNode *n, long *out)
{
    long v;
    if (n == NULL)
        return 0;
    if (n->kind == AST_INT_LIT) {
        if (!type_is_long(n->type))
            return 0;
        *out = n->ival;
        return 1;
    }
    if (n->kind == AST_UNARY &&
        (type_is_long(n->type) || (n->a != NULL && type_is_long(n->a->type))) &&
        (n->op == '-' || n->op == '+' || n->op == '~') &&
        ast_unary_long_const_fold(n->a, &v)) {
        *out = (n->op == '-') ? -v : (n->op == '~') ? ~v : v;
        return 1;
    }
    return 0;
}

static int ast_fold_integer_type(int type)
{
    return ast_is_plain_int_type(type) ||
           (type_ptr_depth(type) == 0 && !(type & TYPE_STRUCT) &&
            type_is_long(type));
}

/* Fold one integer binary operator with TARGET semantics (16-bit int,
 * 32-bit long) so a compile-time fold produces exactly what the same
 * expression computes at run time.  Applies the usual arithmetic
 * conversions - both operands are cast to the operation's common type
 * before the operator, and the arithmetic/bitwise result is wrapped back to
 * that common type's width - and evaluates through unsigned host arithmetic
 * so a target-defined wrap (e.g. `65535u + 1u == 0`, or `-1 == 65535u`)
 * neither trips host signed-overflow UB nor depends on host long width
 * (64-bit LP64 vs 32-bit LLP64).  Shifts follow their own C rule instead:
 * each operand is promoted independently and the result type / signedness
 * come from the promoted LEFT operand, never a two-operand common type.
 *
 * type_a / type_b are the operands' own (pre-promotion) source types.
 * Returns 1 with *out set (as a sign/zero-extended host long matching the
 * result type), or 0 to decline the fold (a non-integer operand type,
 * divide/modulo by zero, signed minimum divided/modulo -1, or an out-of-range
 * shift count). */
static int ast_fold_binary_target(int op, int type_a, int type_b,
                                  long a, long b, long *out)
{
    int common;
    int unsigned_op;
    unsigned long ua, ub;
    unsigned long width_mask;

    if (!ast_fold_integer_type(type_a) || !ast_fold_integer_type(type_b))
        return 0;

    if (op == TOK_SHL || op == TOK_SHR) {
        int lt = promote_int_type(type_a);
        int lbits;
        lbits = type_is_long(lt) ? 32 : 16;
        if (b < 0 || b >= lbits)
            return 0;
        a = ast_const_apply_int_cast(a, lt);
        if (op == TOK_SHL) {
            *out = ast_const_apply_int_cast(
                (long)((unsigned long)a << (unsigned int)b), lt);
        } else if (lt & TYPE_UNSIGNED) {
            unsigned long m = type_is_long(lt) ? 0xffffffffUL : 0xffffUL;
            *out = ast_const_apply_int_cast(
                (long)(((unsigned long)a & m) >> (unsigned int)b), lt);
        } else {
            *out = ast_const_apply_int_cast(
                (long)((unsigned long)(a >> (unsigned int)b)), lt);
        }
        return 1;
    }

    common = common_arith_type(type_a, type_b);
    if (type_is_float(common))
        return 0;
    unsigned_op = (common & TYPE_UNSIGNED) != 0;
    width_mask = type_is_long(common) ? 0xffffffffUL : 0xffffUL;

    a = ast_const_apply_int_cast(a, common);
    b = ast_const_apply_int_cast(b, common);
    ua = (unsigned long)a & width_mask;
    ub = (unsigned long)b & width_mask;

    switch (op) {
    case '+': *out = ast_const_apply_int_cast((long)(ua + ub), common); return 1;
    case '-': *out = ast_const_apply_int_cast((long)(ua - ub), common); return 1;
    case '*': *out = ast_const_apply_int_cast((long)(ua * ub), common); return 1;
    case '&': *out = ast_const_apply_int_cast((long)(ua & ub), common); return 1;
    case '|': *out = ast_const_apply_int_cast((long)(ua | ub), common); return 1;
    case '^': *out = ast_const_apply_int_cast((long)(ua ^ ub), common); return 1;
    case '/':
        if (b == 0) return 0;
        if (!unsigned_op && b == -1 &&
            a == (type_is_long(common) ? (-2147483647L - 1L) : -32768L))
            return 0;
        *out = unsigned_op ? ast_const_apply_int_cast((long)(ua / ub), common)
                           : ast_const_apply_int_cast((long)(a / b), common);
        return 1;
    case '%':
        if (b == 0) return 0;
        if (!unsigned_op && b == -1 &&
            a == (type_is_long(common) ? (-2147483647L - 1L) : -32768L))
            return 0;
        *out = unsigned_op ? ast_const_apply_int_cast((long)(ua % ub), common)
                           : ast_const_apply_int_cast((long)(a % b), common);
        return 1;
    case '<':    *out = unsigned_op ? (ua <  ub) : (a <  b); return 1;
    case '>':    *out = unsigned_op ? (ua >  ub) : (a >  b); return 1;
    case TOK_LE: *out = unsigned_op ? (ua <= ub) : (a <= b); return 1;
    case TOK_GE: *out = unsigned_op ? (ua >= ub) : (a >= b); return 1;
    case TOK_EQ: *out = (ua == ub); return 1;
    case TOK_NE: *out = (ua != ub); return 1;
    default: return 0;
    }
}

static int ast_const_integer_fold(const struct AstNode *n, long *out)
{
    long a;
    long b;
    struct Sym *s;
    int ei;

    if (n == NULL)
        return 0;
    switch (n->kind) {
    case AST_INT_LIT:
        *out = n->ival;
        return 1;
    case AST_SIZEOF_TYPE:
        *out = n->ival;
        return 1;
    case AST_IDENT:
        ei = ast_ident_enum_index(n);
        /* A local or parameter of that name hides the constant. */
        if (ei >= 0 && ast_type_symbol(n) == NULL) {
            *out = (long)(int)enum_const_values[ei];
            return 1;
        }
        s = ast_type_symbol(n);
        if (s != NULL && s->is_const_value && !type_is_float(s->type)) {
            *out = (long)s->const_value;
            return 1;
        }
        return 0;
    case AST_UNARY:
        if (!ast_const_integer_fold(n->a, &a))
            return 0;
        switch (n->op) {
        case '+': break;
        case '-': a = (long)(0UL - (unsigned long)a); break;
        case '~': a = ~a; break;
        case '!': *out = !a; return 1;
        default: return 0;
        }
        /* Return/exit facts must use the same target width as MIR. On a
         * 64-bit host ~0xffffffffUL otherwise looks nonzero and can make
         * the statement after an untaken return disappear. */
        *out = ast_const_apply_int_cast(a, ast_expr_type_for_sizeof(n));
        return 1;
    case AST_CAST:
        if (!ast_const_integer_fold(n->a, &a))
            return 0;
        if (type_is_float(n->type) || type_ptr_depth(n->type) > 0)
            return 0;
        *out = ast_const_apply_int_cast(a, n->type);
        return 1;
    case AST_BINARY:
    case AST_LOGAND:
    case AST_LOGOR:
        if (!ast_const_integer_fold(n->a, &a) || !ast_const_integer_fold(n->b, &b))
            return 0;
        if (n->kind == AST_LOGAND) { *out = (a != 0) && (b != 0); return 1; }
        if (n->kind == AST_LOGOR)  { *out = (a != 0) || (b != 0); return 1; }
        /* Evaluate the operator with target-width semantics (see
         * ast_fold_binary_target): operands converted to the operation's
         * common type, wrapping arithmetic done at the target width through
         * unsigned host math, so the fold matches the target's runtime
         * result on every host and never leaks host long width or signed
         * overflow into the folded constant. */
        return ast_fold_binary_target(n->op,
                                      ast_expr_type_for_sizeof(n->a),
                                      ast_expr_type_for_sizeof(n->b),
                                      a, b, out);
    default:
        return 0;
    }
}

static int ast_const_float_to_int(float value, int type, long *out)
{
    double limit;
    int size = type_size(type);

    if (type_is_float(type) || type_ptr_depth(type) > 0 || (type & TYPE_STRUCT) ||
        (type & 15) == TYPE_VOID || (size != 1 && size != 2 && size != 4))
        return 0;
    if (type_is_bool(type)) {
        *out = value != 0.0f;
        return 1;
    }
    limit = size == 1 ? 128.0 : size == 2 ? 32768.0 : 2147483648.0;
    /* Conversion truncates before the range test applies. Use double bounds
     * so a 32-bit endpoint cannot itself round to an out-of-range float. */
    if (type & TYPE_UNSIGNED) {
        if (!((double)value > -1.0 && (double)value < limit * 2.0))
            return 0;
        *out = (long)(unsigned long)value;
    } else {
        if (!((double)value > -limit - 1.0 && (double)value < limit))
            return 0;
        *out = (long)value;
    }
    *out = ast_const_apply_int_cast(*out, type);
    return 1;
}

/* Keep floating values separate from the integer folder: converting a float
 * to long loses both fractional truth values and single-precision rounding. */
static int ast_const_scalar_extended(const struct AstNode *n, long *out, int depth);

static int ast_const_float_value(const struct AstNode *n, float *out, int depth)
{
    float a;
    float b;
    long iv;
    int type;
    struct Sym *s;
    union { float f; unsigned char b[4]; } u;
    unsigned long bits;

    if (n == NULL || depth > 64)
        return 0;
    type = ast_expr_type_for_sizeof(n);
    if (type_ptr_depth(type) != 0 || (type & TYPE_STRUCT) ||
        (type & 15) == TYPE_VOID)
        return 0;
    if (!type_is_float(type)) {
        if (!ast_const_scalar_extended(n, &iv, depth + 1))
            return 0;
        if (type & TYPE_UNSIGNED) {
            unsigned long mask = type_size(type) == 4 ? 0xffffffffUL :
                                 type_size(type) == 1 ? 0xffUL : 0xffffUL;
            *out = (float)((unsigned long)iv & mask);
        } else {
            *out = (float)ast_const_apply_int_cast(iv, type);
        }
        return 1;
    }
    switch (n->kind) {
    case AST_FLOAT_LIT:
        bits = n->uval;
        break;
    case AST_IDENT:
        s = ast_type_symbol(n);
        if (s == NULL || !s->is_const_value || !type_is_float(s->type))
            return 0;
        bits = s->const_value;
        break;
    case AST_CAST:
        return ast_const_float_value(n->a, out, depth + 1);
    case AST_COND:
        if (!ast_const_float_value(n->a, &a, depth + 1))
            return 0;
        return ast_const_float_value(a != 0.0f ? n->b : n->c, out, depth + 1);
    case AST_UNARY:
        if ((n->op != '+' && n->op != '-') ||
            !ast_const_float_value(n->a, &a, depth + 1))
            return 0;
        *out = n->op == '-' ? -a : a;
        return 1;
    case AST_BINARY:
        if (!ast_const_float_value(n->a, &a, depth + 1) ||
            !ast_const_float_value(n->b, &b, depth + 1))
            return 0;
        switch (n->op) {
        case '+': *out = a + b; return 1;
        case '-': *out = a - b; return 1;
        case '*': *out = a * b; return 1;
        case '/':
            if (b == 0.0f)
                return 0;
            *out = a / b;
            return 1;
        default: return 0;
        }
    default:
        return 0;
    }
    u.b[0] = (unsigned char)bits;
    u.b[1] = (unsigned char)(bits >> 8);
    u.b[2] = (unsigned char)(bits >> 16);
    u.b[3] = (unsigned char)(bits >> 24);
    *out = u.f;
    return 1;
}

static int ast_const_scalar_extended(const struct AstNode *n, long *out, int depth)
{
    long a;
    long b;
    float fa;
    float fb;

    if (n == NULL || depth > 64)
        return 0;
    if (ast_const_integer_fold(n, out))
        return 1;
    switch (n->kind) {
    case AST_SIZEOF_EXPR:
        if (ast_sizeof_whole_vla_sym(n->a) != NULL)
            return 0;
        *out = ast_sizeof_expr_value(n->a);
        return *out > 0;
    case AST_COND:
        if (!ast_const_float_value(n->a, &fa, depth + 1) ||
            !ast_const_scalar_extended(fa != 0.0f ? n->b : n->c, &a, depth + 1))
            return 0;
        *out = ast_const_apply_int_cast(a, n->type);
        return 1;
    case AST_UNARY:
        if (n->op == '!' && type_is_float(ast_expr_type_for_sizeof(n->a))) {
            if (!ast_const_float_value(n->a, &fa, depth + 1))
                return 0;
            *out = fa == 0.0f;
            return 1;
        }
        if (!ast_const_scalar_extended(n->a, &a, depth + 1))
            return 0;
        switch (n->op) {
        case '+': *out = ast_const_apply_int_cast(a, n->type); return 1;
        case '-': return ast_fold_binary_target('-', n->type, n->type, 0, a, out);
        case '~': *out = ast_const_apply_int_cast((long)~(unsigned long)a, n->type); return 1;
        case '!': *out = !a; return 1;
        default: return 0;
        }
    case AST_CAST:
        if (type_is_float(n->type) || type_ptr_depth(n->type) > 0 ||
            (n->type & TYPE_STRUCT) || (n->type & 15) == TYPE_VOID)
            return 0;
        if (type_is_float(ast_expr_type_for_sizeof(n->a))) {
            if (!ast_const_float_value(n->a, &fa, depth + 1))
                return 0;
            return ast_const_float_to_int(fa, n->type, out);
        }
        if (!ast_const_scalar_extended(n->a, &a, depth + 1))
            return 0;
        *out = ast_const_apply_int_cast(a, n->type);
        return 1;
    case AST_LOGAND:
    case AST_LOGOR:
        if (!ast_const_float_value(n->a, &fa, depth + 1))
            return 0;
        if ((n->kind == AST_LOGAND && fa == 0.0f) ||
            (n->kind == AST_LOGOR && fa != 0.0f)) {
            *out = n->kind == AST_LOGOR;
            return 1;
        }
        if (!ast_const_float_value(n->b, &fb, depth + 1))
            return 0;
        *out = n->kind == AST_LOGAND ? (fa != 0.0f && fb != 0.0f) :
                                      (fa != 0.0f || fb != 0.0f);
        return 1;
    case AST_BINARY:
        if (type_is_float(ast_expr_type_for_sizeof(n->a)) ||
            type_is_float(ast_expr_type_for_sizeof(n->b))) {
            if (!is_cmp_op(n->op) ||
                !ast_const_float_value(n->a, &fa, depth + 1) ||
                !ast_const_float_value(n->b, &fb, depth + 1))
                return 0;
            switch (n->op) {
            case '<': *out = fa < fb; return 1;
            case '>': *out = fa > fb; return 1;
            case TOK_LE: *out = fa <= fb; return 1;
            case TOK_GE: *out = fa >= fb; return 1;
            case TOK_EQ: *out = fa == fb; return 1;
            case TOK_NE: *out = fa != fb; return 1;
            default: return 0;
            }
        }
        if (!ast_const_scalar_extended(n->a, &a, depth + 1) ||
            !ast_const_scalar_extended(n->b, &b, depth + 1))
            return 0;
        return ast_fold_binary_target(n->op,
                                     ast_expr_type_for_sizeof(n->a),
                                     ast_expr_type_for_sizeof(n->b), a, b, out);
    default:
        return 0;
    }
}

int ast_const_scalar_fold(const struct AstNode *n, long *out)
{
    return ast_const_scalar_extended(n, out, 0);
}

int ast_const_float_fold(const struct AstNode *n, float *out)
{
    return ast_const_float_value(n, out, 0);
}

long ast_const_apply_int_cast(long v, int type)
{
    unsigned long u;

    if (type_is_float(type) || type_ptr_depth(type) > 0)
        return v;
    if (type_is_bool(type))
        return v != 0;
    if (type_size(type) <= 1) {
        u = ((unsigned long)v) & 0xffUL;
        if (!(type & TYPE_UNSIGNED) && (u & 0x80UL))
            return (long)(u | ~0xffUL);
        return (long)u;
    }
    if (type_size(type) <= 2) {
        u = ((unsigned long)v) & 0xffffUL;
        if (!(type & TYPE_UNSIGNED) && (u & 0x8000UL))
            return (long)(u | ~0xffffUL);
        return (long)u;
    }
    u = ((unsigned long)v) & 0xffffffffUL;
    if (!(type & TYPE_UNSIGNED) && (u & 0x80000000UL))
        return (long)(u | ~0xffffffffUL);
    return (long)u;
}

int ast_const_condition_fold(const struct AstNode *n, long *out)
{
    /* Exit/return metadata keeps its existing integer-only facts. Extended
     * float folding is an admission proof, not a new control-flow optimizer. */
    return ast_const_integer_fold(n, out);
}

int ast_global_byte_array_const_store(const struct AstNode *n,
                                             struct Sym **out_arr,
                                             long *out_idx,
                                             long *out_rhs)
{
    struct Sym *arr;
    long rhs;

    if (n == NULL || n->kind != AST_ASSIGN || n->op != '=' || !expr_result_dead)
        return 0;
    if (n->a == NULL || n->a->kind != AST_INDEX || n->a->a == NULL ||
        n->a->a->kind != AST_IDENT || n->a->b == NULL ||
        n->a->b->kind != AST_INT_LIT)
        return 0;
    arr = ast_type_symbol(n->a->a);
    if (arr == NULL || arr->storage != SC_GLOBAL || !arr->is_array ||
        type_size(arr->type) != 1)
        return 0;
    if (!ast_int_const_cast_fold(n->b, &rhs))
        return 0;
    if (rhs < 0 || rhs > 255)
        return 0;
    if (out_arr != NULL)
        *out_arr = arr;
    if (out_idx != NULL)
        *out_idx = n->a->b->ival;
    if (out_rhs != NULL)
        *out_rhs = rhs;
    return 1;
}

int ast_global_byte_array_fast_store(const struct AstNode *n,
                                            struct Sym **out_arr,
                                            struct Sym **out_idx_sym,
                                            long *out_idx_const,
                                            int *out_idx_has_const,
                                            struct Sym **out_rhs_sym,
                                            long *out_rhs_const,
                                            int *out_rhs_kind)
{
    struct Sym *arr;
    struct Sym *idx_sym;
    struct Sym *rhs_sym;
    long rhs_const;
    long idx_const;
    int idx_has_const;
    int rhs_kind;

    if (n == NULL || n->kind != AST_ASSIGN || n->op != '=' || !expr_result_dead)
        return 0;
    if (n->a == NULL || n->a->kind != AST_INDEX || n->a->a == NULL ||
        n->a->a->kind != AST_IDENT || n->a->b == NULL)
        return 0;
    arr = ast_type_symbol(n->a->a);
    if (arr == NULL || arr->storage != SC_GLOBAL || !arr->is_array ||
        type_size(arr->type) != 1)
        return 0;

    idx_sym = NULL;
    idx_const = 0;
    idx_has_const = 0;
    if (n->a->b->kind == AST_INT_LIT) {
        idx_const = n->a->b->ival;
        idx_has_const = 1;
    } else if (n->a->b->kind == AST_IDENT) {
        idx_sym = ast_type_symbol(n->a->b);
        if (!sym_can_ix_direct(idx_sym))
            return 0;
        if (type_size(idx_sym->type) != 1 &&
            !(type_size(idx_sym->type) == 2 && ast_is_plain_int_type(idx_sym->type)))
            return 0;
    } else {
        return 0;
    }

    rhs_sym = NULL;
    rhs_const = 0;
    rhs_kind = 0;
    if (n->b != NULL && n->b->kind == AST_IDENT) {
        rhs_sym = ast_type_symbol(n->b);
        if (!sym_can_ix_direct(rhs_sym) || type_size(rhs_sym->type) != 1)
            return 0;
        rhs_kind = 1;
    } else if (n->b != NULL && n->b->kind == AST_INT_LIT) {
        rhs_const = n->b->ival;
        if (rhs_const < 0 || rhs_const > 255)
            return 0;
        rhs_kind = 2;
    } else {
        return 0;
    }

    if (out_arr != NULL)
        *out_arr = arr;
    if (out_idx_sym != NULL)
        *out_idx_sym = idx_sym;
    if (out_idx_const != NULL)
        *out_idx_const = idx_const;
    if (out_idx_has_const != NULL)
        *out_idx_has_const = idx_has_const;
    if (out_rhs_sym != NULL)
        *out_rhs_sym = rhs_sym;
    if (out_rhs_const != NULL)
        *out_rhs_const = rhs_const;
    if (out_rhs_kind != NULL)
        *out_rhs_kind = rhs_kind;
    return 1;
}

/* Detects the narrow "cyclic byte fill" loop idiom:
 *
 *     for (ivar = INIT; ivar < BOUND; ivar++)
 *         ARR[ivar] = BASE + (ivar % MOD);        (or the commuted order)
 *
 * with ARR a global byte array and INIT/BASE/MOD compile-time int literals
 * (INIT >= 0, BASE in 0..255, MOD in 1..255, BASE+MOD <= 256 so the rolling
 * byte counter never needs to wrap outside that range). Pure analysis of the
 * already-built for-header/body shape - no allocation, no emission - so it is
 * safe to call from both ast_build_for_stmt (to decide whether to reserve the
 * rolling-counter's frame slot) and ast_gen_for_stmt (to re-extract the same
 * constants for the specialised emission). Declining (0) is always safe: the
 * caller falls back to the ordinary loop path.
 *
 * This does not disturb ivar's own storage/increment at all - the loop's
 * normal test/increment logic keeps running unchanged. Only the body's
 * BASE+(ivar%MOD) computation is replaced, by a byte counter that starts at
 * BASE+(INIT%MOD) and simply increments (wrapping at BASE+MOD back to BASE)
 * once per iteration, which stays equal to BASE+(ivar%MOD) by induction
 * however ivar's real storage is used elsewhere. */
int ast_for_mod_fill_supported(const struct AstNode *n, struct Sym **out_arr,
                                      long *out_init, long *out_base,
                                      long *out_mod, const char **out_ivar_name)
{
    const struct AstNode *body_assign;
    const struct AstNode *lhs;
    const struct AstNode *rhs;
    const struct AstNode *mod_expr;
    const struct AstNode *base_lit;
    struct Sym *arr;
    const char *ivar_name;
    long init_val, base_val, mod_val;

    if (n->a == NULL || n->a->kind != AST_ASSIGN || n->a->op != '=')
        return 0;
    if (n->a->a == NULL || n->a->a->kind != AST_IDENT)
        return 0;
    if (n->a->b == NULL || n->a->b->kind != AST_INT_LIT)
        return 0;
    ivar_name = n->a->a->sval;
    init_val = n->a->b->ival;
    if (init_val < 0)
        return 0;

    /* The bound itself is never inspected below - the loop's own condition
     * lowering still owns it untouched, so any bound expression is fine so
     * long as ivar is compared with '<'. */
    if (n->b == NULL || n->b->kind != AST_BINARY || n->b->op != '<')
        return 0;
    if (n->b->a == NULL || n->b->a->kind != AST_IDENT ||
        strcmp(n->b->a->sval, ivar_name) != 0)
        return 0;

    if (n->c == NULL)
        return 0;
    if (!((n->c->kind == AST_UNARY || n->c->kind == AST_POSTFIX) &&
          n->c->op == TOK_INC))
        return 0;
    if (n->c->a == NULL || n->c->a->kind != AST_IDENT ||
        strcmp(n->c->a->sval, ivar_name) != 0)
        return 0;

    if (n->d == NULL || n->d->kind != AST_EXPR_STMT || n->d->a == NULL)
        return 0;
    body_assign = n->d->a;
    if (body_assign->kind != AST_ASSIGN || body_assign->op != '=')
        return 0;

    lhs = body_assign->a;
    rhs = body_assign->b;
    if (lhs == NULL || lhs->kind != AST_INDEX || lhs->a == NULL ||
        lhs->a->kind != AST_IDENT || lhs->b == NULL ||
        lhs->b->kind != AST_IDENT || strcmp(lhs->b->sval, ivar_name) != 0)
        return 0;
    arr = find_global(lhs->a->sval);
    if (arr == NULL || !arr->is_array || arr->storage != SC_GLOBAL ||
        type_size(arr->type) != 1)
        return 0;

    if (rhs == NULL || rhs->kind != AST_BINARY || rhs->op != '+')
        return 0;
    if (rhs->a != NULL && rhs->a->kind == AST_INT_LIT &&
        rhs->b != NULL && rhs->b->kind == AST_BINARY) {
        base_lit = rhs->a;
        mod_expr = rhs->b;
    } else if (rhs->b != NULL && rhs->b->kind == AST_INT_LIT &&
               rhs->a != NULL && rhs->a->kind == AST_BINARY) {
        base_lit = rhs->b;
        mod_expr = rhs->a;
    } else {
        return 0;
    }
    if (mod_expr->op != '%')
        return 0;
    if (mod_expr->a == NULL || mod_expr->a->kind != AST_IDENT ||
        strcmp(mod_expr->a->sval, ivar_name) != 0)
        return 0;
    if (mod_expr->b == NULL || mod_expr->b->kind != AST_INT_LIT)
        return 0;

    base_val = base_lit->ival;
    mod_val = mod_expr->b->ival;
    if (base_val < 0 || base_val > 255)
        return 0;
    if (mod_val < 1 || mod_val > 255)
        return 0;
    if (base_val + mod_val > 256)
        return 0;

    if (out_arr != NULL) *out_arr = arr;
    if (out_init != NULL) *out_init = init_val;
    if (out_base != NULL) *out_base = base_val;
    if (out_mod != NULL) *out_mod = mod_val;
    if (out_ivar_name != NULL) *out_ivar_name = ivar_name;
    return 1;
}

/* Does `n`'s subtree contain an AST_IDENT node named exactly `name`
 * anywhere - however deeply nested (array indices, member accesses,
 * casts, call arguments, ...)? Used to prove a would-be-hoisted expression
 * truly does not depend on a given loop's induction variable. Unrecognised
 * node shapes are not special-cased: every child field and list entry is
 * always walked, so declining to recurse into something is never a way
 * this can silently miss a reference. */
int ast_expr_references_ident(const struct AstNode *n, const char *name)
{
    int i;

    if (n == NULL)
        return 0;
    if (n->kind == AST_IDENT && n->sval != NULL && !strcmp(n->sval, name))
        return 1;
    if (ast_expr_references_ident(n->a, name)) return 1;
    if (ast_expr_references_ident(n->b, name)) return 1;
    if (ast_expr_references_ident(n->c, name)) return 1;
    if (ast_expr_references_ident(n->d, name)) return 1;
    for (i = 0; i < n->list_len; ++i)
        if (ast_expr_references_ident(n->list[i], name))
            return 1;
    return 0;
}

/* Does `n`'s subtree contain anything with an observable side effect -
 * any assignment (plain or compound), ++/--, or a function call? Used to
 * prove an expression can safely be evaluated once and reused across loop
 * iterations instead of once per iteration (for a would-be-hoisted lvalue
 * address), or that skipping a would-be extra evaluation changes nothing
 * observable (for a statement's rhs, which must have none of these for its
 * absence from a hoisted address computation to be irrelevant). Same
 * always-recurse convention as ast_expr_references_ident: an unrecognised
 * shape is scanned, not assumed innocent. */
int ast_expr_has_side_effects(const struct AstNode *n)
{
    int i;

    if (n == NULL)
        return 0;
    if (n->kind == AST_ASSIGN || n->kind == AST_CALL ||
        (n->kind >= AST_VA_START && n->kind <= AST_VA_COPY))
        return 1;
    if ((n->kind == AST_UNARY || n->kind == AST_POSTFIX) &&
        (n->op == TOK_INC || n->op == TOK_DEC))
        return 1;
    if (ast_expr_has_side_effects(n->a)) return 1;
    if (ast_expr_has_side_effects(n->b)) return 1;
    if (ast_expr_has_side_effects(n->c)) return 1;
    if (ast_expr_has_side_effects(n->d)) return 1;
    for (i = 0; i < n->list_len; ++i)
        if (ast_expr_has_side_effects(n->list[i]))
            return 1;
    return 0;
}

/* Finds a '%' or '/' AST_BINARY node reachable UNCONDITIONALLY from `n` -
 * i.e. not nested under a ?: / && / ||, any of which can skip evaluating
 * one side - with both operands bare plain-int (not char/bool - the exact
 * 16-bit width DCCRTL.MAC's __udivmod/__sdivmod expect, sidestepping any
 * question of whether a narrower type's promotion is already reflected in
 * a bare identifier read) identifiers of the same signedness. Returns the
 * first match found via a left-to-right, depth-first walk, or NULL.
 * Declines (NULL) on anything not specifically recognized - v1 has no
 * general expression-equality checker, only this exact bare-identifier
 * shape (matching tests/e.c and the bignum-style tests in this suite that
 * motivated it - see ast_divmod_fuse_compound below). */
static const struct AstNode *ast_find_unconditional_divmod_op(const struct AstNode *n, int op)
{
    const struct AstNode *found;

    if (n == NULL)
        return NULL;
    if (n->kind == AST_COND || n->kind == AST_LOGAND || n->kind == AST_LOGOR)
        return NULL;
    if (n->kind == AST_BINARY && n->op == op &&
        n->a != NULL && n->a->kind == AST_IDENT && n->a->sval != NULL &&
        n->b != NULL && n->b->kind == AST_IDENT && n->b->sval != NULL) {
        /* Resolve identifier types through symbol metadata rather than relying
         * on an AST node's potentially incomplete type annotation. */
        /* Promote each operand's type before comparing, the same as C's own
         * usual-arithmetic-conversions would before evaluating % or / - a
         * char/bool-narrowed identifier (e.g. a register-allocated loop
         * counter narrowed by try_narrow_for_counter) always promotes to
         * plain signed int regardless of its own narrowed storage's
         * unsigned-ness, exactly like a real `char` operand would. Checking
         * the raw unpromoted types here would wrongly reject e.g. `int x`
         * paired with a narrowed-to-unsigned-char `int n` as a signedness
         * mismatch, when C itself treats that pairing as signed-int/signed-
         * int throughout. */
        int a_type = promote_int_type(ast_expr_type_for_sizeof(n->a));
        int b_type = promote_int_type(ast_expr_type_for_sizeof(n->b));
        if ((a_type & 15) == TYPE_INT && !(a_type & (TYPE_PTR | TYPE_PTR2 | TYPE_STRUCT)) &&
            (b_type & 15) == TYPE_INT && !(b_type & (TYPE_PTR | TYPE_PTR2 | TYPE_STRUCT)) &&
            (a_type & TYPE_UNSIGNED) == (b_type & TYPE_UNSIGNED))
            return n;
    }
    if ((found = ast_find_unconditional_divmod_op(n->a, op)) != NULL) return found;
    if ((found = ast_find_unconditional_divmod_op(n->b, op)) != NULL) return found;
    if ((found = ast_find_unconditional_divmod_op(n->c, op)) != NULL) return found;
    if ((found = ast_find_unconditional_divmod_op(n->d, op)) != NULL) return found;
    return NULL;
}

/* Returns a copy of `tree` with every occurrence of `target` (found by
 * pointer identity) replaced by `replacement`, sharing every subtree that
 * did not itself need to change (the same copy-on-write-while-propagating-
 * up shape as ast_hoist_row_invariant_2d_reads above) - or `tree` itself,
 * completely unchanged, if `target` is not reachable from it at all (the
 * common case when called against the ONE of the two fused statements
 * that does not contain a given target - a safe no-op, not an error). */
static struct AstNode *ast_replace_subtree(const struct AstNode *tree,
                                                  const struct AstNode *target,
                                                  struct AstNode *replacement)
{
    struct AstNode *na, *nb, *nc, *nd;
    struct AstNode *copy;

    if (tree == NULL)
        return NULL;
    if (tree == target)
        return replacement;

    na = ast_replace_subtree(tree->a, target, replacement);
    nb = ast_replace_subtree(tree->b, target, replacement);
    nc = ast_replace_subtree(tree->c, target, replacement);
    nd = ast_replace_subtree(tree->d, target, replacement);
    if (na == tree->a && nb == tree->b && nc == tree->c && nd == tree->d)
        return (struct AstNode *)tree;

    copy = ast_new(&g_ast_arena, tree->kind);
    *copy = *tree;
    copy->a = na;
    copy->b = nb;
    copy->c = nc;
    copy->d = nd;
    return copy;
}

/* Detects two ADJACENT statements in a compound block's own list - one
 * containing `X % Y`, the other `X / Y` (either order), both reachable
 * unconditionally and both bare-identifier operands of identical name and
 * signedness - and rewrites them to share one DCCRTL.MAC __udivmod/
 * __sdivmod call instead of each separately calling __modu/__divu (or
 * __mods/__divs), which independently do the same division: DCCRTL.MAC
 * already has a *runtime* cache for exactly this pattern (see __modu's own
 * comment), but the cache-check itself costs real instructions on every
 * call whether it hits or misses, and profiling tests/e.c (via dccprof,
 * after fixing a real attribution bug it exposed) found that program's
 * division family - __udivmod's now-exposed core plus __divu's/__modu's
 * own cache-check overhead - at very roughly 60% of its ENTIRE runtime.
 *
 * v1 is deliberately narrow, matching this file's usual discipline:
 *   - both statements must be exactly `IDENT_OR_LVALUE = RHS;` (a plain
 *     AST_EXPR_STMT wrapping a plain '=' AST_ASSIGN) - nothing else yet;
 *   - the matched operands must be bare identifiers, not general matching
 *     subtrees - no expression-equality checker exists yet;
 *   - the FIRST of the two statements (in program order - whichever list
 *     index is lower, regardless of which one holds the % vs the /) must
 *     not modify X or Y anywhere, including as its own assignment target:
 *     the fused call captures both values before EITHER statement runs, so
 *     if the first statement could change one of them before the second
 *     statement's own original operator would have read it, the fused
 *     value would be stale. The SECOND statement may freely reassign X or
 *     Y as its own top-level assignment target (exactly tests/e.c's own
 *     `x = 10*a[n-1] + x/n;`) - C's own "evaluate the whole rhs before the
 *     assignment takes effect" rule already guarantees that read sees the
 *     pre-assignment value, identical to what the fused call captured -
 *     but not through any other, less obvious side effect;
 *   - neither statement's lvalue address computation or rhs may have any
 *     OTHER side effect at all (ast_expr_has_side_effects, unmodified - a
 *     matched node's own two bare-identifier operands can never trip it).
 *
 * Returns a rewritten copy of `n` (only ever the first qualifying pair
 * found, scanning adjacent statements in order) to use in its place, or
 * NULL if nothing qualifies (use `n` unchanged) - n itself, and the two
 * original statement nodes, are never mutated, matching every other hoist
 * in this file.
 */
struct AstNode *ast_divmod_fuse_compound(const struct AstNode *n)
{
    int i, j;

    if (n == NULL || n->kind != AST_COMPOUND)
        return NULL;

    for (i = 0; i + 1 < n->list_len; ++i) {
        const struct AstNode *s1 = n->list[i];
        const struct AstNode *s2 = n->list[i + 1];
        const struct AstNode *mod_node;
        const struct AstNode *div_node;
        const char *x_name;
        const char *y_name;
        struct Sym *x_sym;
        struct Sym *y_sym;
        int is_signed;
        struct Sym *quot_sym;
        struct Sym *rem_sym;
        struct AstNode *call_node;
        struct AstNode *call_x;
        struct AstNode *call_y;
        struct AstNode *quot_ident;
        struct AstNode *rem_ident;
        struct AstNode *new_s1_rhs;
        struct AstNode *new_s2_rhs;
        struct AstNode *new_s1_assign;
        struct AstNode *new_s2_assign;
        struct AstNode *new_s1_stmt;
        struct AstNode *new_s2_stmt;
        struct AstNode *compound;
        char qname[24];
        char rname[24];

        if (s1 == NULL || s1->kind != AST_EXPR_STMT || s1->a == NULL ||
            s1->a->kind != AST_ASSIGN || s1->a->op != '=' ||
            s1->a->a == NULL || s1->a->b == NULL)
            continue;
        if (s2 == NULL || s2->kind != AST_EXPR_STMT || s2->a == NULL ||
            s2->a->kind != AST_ASSIGN || s2->a->op != '=' ||
            s2->a->a == NULL || s2->a->b == NULL)
            continue;

        mod_node = ast_find_unconditional_divmod_op(s1->a->b, '%');
        div_node = ast_find_unconditional_divmod_op(s2->a->b, '/');
        if (mod_node == NULL || div_node == NULL) {
            mod_node = ast_find_unconditional_divmod_op(s2->a->b, '%');
            div_node = ast_find_unconditional_divmod_op(s1->a->b, '/');
            if (mod_node == NULL || div_node == NULL)
                continue;
        }

        if (strcmp(mod_node->a->sval, div_node->a->sval) != 0 ||
            strcmp(mod_node->b->sval, div_node->b->sval) != 0)
            continue;

        x_name = mod_node->a->sval;
        y_name = mod_node->b->sval;
        x_sym = find_sym(x_name);
        y_sym = find_sym(y_name);
        is_signed = !(promote_int_type(ast_expr_type_for_sizeof(mod_node->a)) & TYPE_UNSIGNED);

        /* Capturing both operands before s1 is only safe when s1 cannot
         * modify either through an alias. The direct-target check below
         * catches `x = x % n`; address-taken information catches indirect
         * forms such as `*p = x % n` when p points at x. */
        if (x_sym == NULL || y_sym == NULL ||
            ((x_sym->storage == SC_GLOBAL || x_sym->storage == SC_EXTERN) ?
                global_text_addr_taken_count(x_name) != 0 :
                local_name_address_taken_in_function(x_name) != 0) ||
            ((y_sym->storage == SC_GLOBAL || y_sym->storage == SC_EXTERN) ?
                global_text_addr_taken_count(y_name) != 0 :
                local_name_address_taken_in_function(y_name) != 0))
            continue;

        if (ast_expr_has_side_effects(s1->a->a) || ast_expr_has_side_effects(s1->a->b))
            continue;
        if (s1->a->a->kind == AST_IDENT && s1->a->a->sval != NULL &&
            (!strcmp(s1->a->a->sval, x_name) || !strcmp(s1->a->a->sval, y_name)))
            continue;
        if (ast_expr_has_side_effects(s2->a->a) || ast_expr_has_side_effects(s2->a->b))
            continue;

        if (!ast_expr_supported(s1->a->a) || !ast_expr_supported(s1->a->b) ||
            !ast_expr_supported(s2->a->a) || !ast_expr_supported(s2->a->b))
            continue;

        sprintf(qname, "#dmq%d", g_func_pass.licm_seq++);
        sprintf(rname, "#dmr%d", g_func_pass.licm_seq++);
        quot_sym = add_local_alloc(qname, is_signed ? TYPE_INT : (TYPE_INT | TYPE_UNSIGNED), 2);
        rem_sym = add_local_alloc(rname, is_signed ? TYPE_INT : (TYPE_INT | TYPE_UNSIGNED), 2);

        call_node = ast_new(&g_ast_arena, AST_DIVMOD_CALL);
        /* The original identifier nodes retain source spelling and may point
         * into a locals[] slot reused after their block closes.  Freeze the
         * resolved internal names now so sibling blocks that reuse x/y do not
         * make the synthesized divmod call bind to another declaration. */
        call_x = ast_new(&g_ast_arena, AST_IDENT);
        *call_x = *mod_node->a;
        call_x->sval = ast_arena_strdup(&g_ast_arena, x_sym->name);
        call_x->type = x_sym->type;
        call_y = ast_new(&g_ast_arena, AST_IDENT);
        *call_y = *mod_node->b;
        call_y->sval = ast_arena_strdup(&g_ast_arena, y_sym->name);
        call_y->type = y_sym->type;
        call_node->a = call_x;
        call_node->b = call_y;
        call_node->sym = quot_sym;
        call_node->sval = ast_arena_strdup(&g_ast_arena, rem_sym->name);
        call_node->ival = is_signed;

        quot_ident = ast_new(&g_ast_arena, AST_IDENT);
        quot_ident->sval = ast_arena_strdup(&g_ast_arena, quot_sym->name);
        quot_ident->type = quot_sym->type;
        rem_ident = ast_new(&g_ast_arena, AST_IDENT);
        rem_ident->sval = ast_arena_strdup(&g_ast_arena, rem_sym->name);
        rem_ident->type = rem_sym->type;

        new_s1_rhs = ast_replace_subtree(s1->a->b, mod_node, rem_ident);
        new_s1_rhs = ast_replace_subtree(new_s1_rhs, div_node, quot_ident);
        new_s2_rhs = ast_replace_subtree(s2->a->b, mod_node, rem_ident);
        new_s2_rhs = ast_replace_subtree(new_s2_rhs, div_node, quot_ident);

        new_s1_assign = ast_new(&g_ast_arena, AST_ASSIGN);
        *new_s1_assign = *(s1->a);
        new_s1_assign->b = new_s1_rhs;
        new_s1_stmt = ast_new(&g_ast_arena, AST_EXPR_STMT);
        new_s1_stmt->a = new_s1_assign;

        new_s2_assign = ast_new(&g_ast_arena, AST_ASSIGN);
        *new_s2_assign = *(s2->a);
        new_s2_assign->b = new_s2_rhs;
        new_s2_stmt = ast_new(&g_ast_arena, AST_EXPR_STMT);
        new_s2_stmt->a = new_s2_assign;

        compound = ast_new(&g_ast_arena, AST_COMPOUND);
        *compound = *n;
        compound->list = (struct AstNode **)ast_arena_alloc(&g_ast_arena,
            sizeof(struct AstNode *) * (size_t)(n->list_len + 1));
        compound->list_len = n->list_len + 1;
        compound->list_cap = n->list_len + 1;
        for (j = 0; j < i; ++j)
            compound->list[j] = n->list[j];
        compound->list[i] = call_node;
        compound->list[i + 1] = new_s1_stmt;
        compound->list[i + 2] = new_s2_stmt;
        for (j = i + 2; j < n->list_len; ++j)
            compound->list[j + 1] = n->list[j];
        return compound;
    }
    return NULL;
}

/* Detects a for-loop whose entire body is exactly one assignment (plain '='
 * or arithmetic compound +=/-=/ *=// =) to an array-element lvalue whose
 * address does not depend on the loop's own induction variable and has no
 * side effects anywhere in the statement - i.e. the store target is
 * provably the SAME memory location on every iteration, so its address can
 * be computed once before the loop instead of on every one of it:
 *
 *     for (k = ...; k < BOUND; k++)
 *         C[i][j] += A[i][k] * B[k][j];       (i, j do not involve k)
 *
 * is exactly tests/mm.c's matmult() inner loop: C[i][j]'s address never
 * changes across the k loop (i and j belong to the enclosing loops and are
 * untouched here), yet the ordinary codegen recomputes it from scratch on
 * all `m` iterations. Hoisting it collapses that to the same "compute the
 * address once, then walk" shape the same file's hand-optimised fmatmult()
 * already uses via an explicit local pointer.
 *
 * Conservative on purpose, in every direction that matters for a first cut
 * of this optimisation: the lvalue must be a bare AST_INDEX (no member/
 * deref lvalues yet), the rhs must have zero side effects at all (not just
 * "doesn't touch i/j" - ruling out e.g. a call that could mutate a global
 * i/j through some other path), and the assignment op is restricted to the
 * plain arithmetic set. Declining (0) is always safe: the caller falls
 * back to the ordinary per-iteration address computation. out_ivar_name/
 * out_lhs/out_val_type are only meaningful when this returns 1. */
int ast_for_hoist_lvalue_addr_supported(const struct AstNode *n,
                                               const char **out_ivar_name,
                                               const struct AstNode **out_lhs,
                                               int *out_val_type)
{
    const char *ivar_name;
    const struct AstNode *body_assign;
    const struct AstNode *lhs;
    const struct AstNode *rhs;
    int val_type;

    if (n == NULL || n->c == NULL)
        return 0;
    if ((n->c->kind == AST_UNARY || n->c->kind == AST_POSTFIX) &&
        (n->c->op == TOK_INC || n->c->op == TOK_DEC) &&
        n->c->a != NULL && n->c->a->kind == AST_IDENT) {
        ivar_name = n->c->a->sval;
    } else {
        return 0;
    }

    if (n->d == NULL || n->d->kind != AST_EXPR_STMT || n->d->a == NULL)
        return 0;
    body_assign = n->d->a;
    if (body_assign->kind != AST_ASSIGN)
        return 0;
    if (body_assign->op != '=' && body_assign->op != TOK_ADDEQ &&
        body_assign->op != TOK_SUBEQ && body_assign->op != TOK_MULEQ &&
        body_assign->op != TOK_DIVEQ)
        return 0;

    lhs = body_assign->a;
    rhs = body_assign->b;
    if (lhs == NULL || lhs->kind != AST_INDEX)
        return 0;
    if (!ast_index_lvalue_elem_type(lhs, &val_type))
        return 0;
    if (type_is_struct_object(val_type))
        return 0;

    if (ast_expr_references_ident(lhs, ivar_name))
        return 0;
    if (ast_expr_has_side_effects(lhs))
        return 0;
    if (rhs == NULL || ast_expr_has_side_effects(rhs))
        return 0;
    if (!ast_expr_supported(lhs))
        return 0;

    if (out_ivar_name != NULL) *out_ivar_name = ivar_name;
    if (out_lhs != NULL) *out_lhs = lhs;
    if (out_val_type != NULL) *out_val_type = val_type;
    return 1;
}

/* Same ivar/body shape check as ast_for_hoist_lvalue_addr_supported (a plain
 * "for (...; ...; ivar++/ivar--)" loop whose whole body is one assignment
 * statement with a side-effect-free rhs), but says nothing about the lhs -
 * this fires whether or not the lhs address happens to be hoistable, since a
 * row-invariant 2D array read living in the rhs is a useful hoist
 * on its own, independent of that other optimisation. Declining (0) is
 * always safe: the caller falls back to ordinary per-iteration codegen. */
int ast_for_rhs_hoist_scan_supported(const struct AstNode *n,
                                            const char **out_ivar_name,
                                            const struct AstNode **out_rhs)
{
    const char *ivar_name;
    const struct AstNode *body_assign;

    if (n == NULL || n->c == NULL)
        return 0;
    if ((n->c->kind == AST_UNARY || n->c->kind == AST_POSTFIX) &&
        (n->c->op == TOK_INC || n->c->op == TOK_DEC) &&
        n->c->a != NULL && n->c->a->kind == AST_IDENT) {
        ivar_name = n->c->a->sval;
    } else {
        return 0;
    }

    if (n->d == NULL || n->d->kind != AST_EXPR_STMT || n->d->a == NULL)
        return 0;
    body_assign = n->d->a;
    if (body_assign->kind != AST_ASSIGN)
        return 0;
    if (body_assign->op != '=' && body_assign->op != TOK_ADDEQ &&
        body_assign->op != TOK_SUBEQ && body_assign->op != TOK_MULEQ &&
        body_assign->op != TOK_DIVEQ)
        return 0;
    if (body_assign->b == NULL || ast_expr_has_side_effects(body_assign->b))
        return 0;

    if (out_ivar_name != NULL) *out_ivar_name = ivar_name;
    if (out_rhs != NULL) *out_rhs = body_assign->b;
    return 1;
}

/* Detects a for-loop whose body's FIRST statement is exactly
 *     IDENT = & BASE->FIELD[ INDEX_EXPR ];
 * where BASE is a plain file-scope static global and FIELD is a
 * pointer-typed member - tests/cint.c's run(): `in = &G->code[pc++];`, the
 * first statement of an otherwise call-heavy bytecode-dispatch loop body.
 * BASE->FIELD's VALUE (not its address) is re-fetched - a base-symbol load
 * then a dereference through the field's byte offset - on every iteration,
 * even though it cannot change across the whole loop's execution... which
 * ordinary side-effect analysis can't decide here, since the loop body
 * (the switch after this statement) is full of calls that analysis alone
 * cannot rule out as reassigning BASE.
 *
 * That is instead proven via the whole-file lexical write scan in
 * dcc_global_scan.c: this only fires when BASE is written in EXACTLY ONE
 * place in the entire translation unit and that place is not the function
 * currently being compiled (g_current_compiling_func) - and BASE must be
 * `static`, so (unlike a plain extern global) the whole file the scan
 * covers is *by language guarantee* every place that could possibly write
 * to it, not just everywhere this compiler happens to have looked. See
 * dcc_global_scan.c's header for exactly what this does and does not
 * prove - in particular, it does not verify the one writer function can
 * never be re-entered from this function's own call graph, only that it is
 * not this function itself.
 *
 * Conservative in every other direction too: only the loop's first
 * statement is ever inspected or rewritten - nothing about the rest of the
 * body (the switch) needs to be, or is, examined. Declining (0) is always
 * safe: the caller falls back to ordinary per-iteration codegen for the
 * whole loop, unchanged. */
int ast_for_hoist_global_member_value_supported(const struct AstNode *n,
                                                 const struct AstNode **out_member,
                                                 int *out_val_type)
{
    const struct AstNode *body;
    const struct AstNode *stmt0;
    const struct AstNode *assign;
    const struct AstNode *addr_of;
    const struct AstNode *index;
    const struct AstNode *member;
    struct Sym *base_sym;
    struct FieldDef *field;
    int val_type;

    if (n == NULL || n->d == NULL)
        return 0;
    body = n->d;
    if (body->kind != AST_COMPOUND || body->list_len < 1)
        return 0;

    stmt0 = body->list[0];
    if (stmt0 == NULL || stmt0->kind != AST_EXPR_STMT || stmt0->a == NULL)
        return 0;
    assign = stmt0->a;
    if (assign->kind != AST_ASSIGN || assign->op != '=')
        return 0;
    if (assign->a == NULL || assign->a->kind != AST_IDENT)
        return 0;

    addr_of = assign->b;
    if (addr_of == NULL || addr_of->kind != AST_UNARY || addr_of->op != '&')
        return 0;

    index = addr_of->a;
    if (index == NULL || index->kind != AST_INDEX || index->a == NULL)
        return 0;

    member = index->a;
    if (member->kind != AST_MEMBER || member->op != TOK_ARROW)
        return 0;
    if (member->a == NULL || member->a->kind != AST_IDENT || member->a->sval == NULL)
        return 0;

    base_sym = ast_type_symbol(member->a);
    if (base_sym == NULL || base_sym->storage != SC_GLOBAL || !base_sym->is_static)
        return 0;
    if (!is_global_word_sym(base_sym))
        return 0;

    field = find_field_def(base_struct_id_from_type(base_sym->type), member->sval);
    if (field == NULL || field->is_volatile || base_sym->is_volatile ||
        base_sym->pointee_is_volatile)
        return 0;

    if (global_text_addr_taken_count(base_sym->name) != 0)
        return 0;
    if (global_text_write_count(base_sym->name) != 1)
        return 0;
    if (global_text_written_in_function(base_sym->name, g_current_compiling_func))
        return 0;

    val_type = ast_member_field_value_type(member);
    if (type_ptr_depth(val_type) == 0)
        return 0;

    *out_member = member;
    *out_val_type = val_type;
    return 1;
}
