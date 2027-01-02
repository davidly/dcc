/**
 * @file dcc_func.c
 * @brief Parses file-scope declarations and coordinates function capture.
 *
 * @par Role
 * Handles prototype and K&R parameter lists, typedefs, top-level declaration
 * dispatch, frame-sizing scans, inline and narrowing metadata, debug records,
 * translation-unit-lifetime callable prototypes, deferred static bodies, and
 * the begin/end lifecycle for each MIR function.
 *
 * @par Key entry points
 * parse_translation_unit(), parse_function_or_global(), scan_function_body(),
 * begin_function_mir(), finish_function_mir(), and
 * emit_needed_deferred_bodies(), and capture_funcptr_prototype().
 *
 * @par Boundary
 * dcc_stmt.c traverses compound bodies and dcc_global_init.c records file-scope
 * initializers. This module coordinates MIR capture; selected MIR candidates,
 * never AST or legacy output, supply production function bodies.
 */

#include "dcc.h"
#include "dcc_ast.h"
#include "dcc_mir.h"

static int inline_param_index(struct Sym *s, const char *name)
{
    int i;
    if (s == NULL || name == NULL)
        return -1;
    for (i = 0; i < s->proto_nargs && i < MAX_PROTO_PARAMS; ++i)
        if (!strcmp(s->inline_param_names[i], name))
            return i;
    return -1;
}

static int inline_expr_touches_param(struct Sym *fn, const struct AstNode *n)
{
    int i;

    if (n == NULL)
        return 0;
    if (n->kind == AST_IDENT)
        return inline_param_index(fn, n->sval) >= 0;
    if (inline_expr_touches_param(fn, n->a) || inline_expr_touches_param(fn, n->b) ||
        inline_expr_touches_param(fn, n->c) || inline_expr_touches_param(fn, n->d))
        return 1;
    for (i = 0; i < n->list_len; ++i)
        if (inline_expr_touches_param(fn, n->list[i]))
            return 1;
    return 0;
}

static int inline_expr_is_simple(struct Sym *fn, const struct AstNode *n)
{
    int i;

    if (n == NULL)
        return 0;
    switch (n->kind) {
    case AST_INT_LIT:
    case AST_FLOAT_LIT:
    case AST_STR_LIT:
    case AST_SIZEOF_EXPR:
    case AST_SIZEOF_TYPE:
        return 1;
    case AST_IDENT:
        i = inline_param_index(fn, n->sval);
        if (i >= 0) {
            if (i < MAX_PROTO_PARAMS)
                fn->inline_param_use_count[i]++;
            return 1;
        }
        /* The one leading local declaration try_scan_inline_local_decl may
         * have captured (see struct Sym's inline_local_* fields) - a read
         * of it is simple the same way a parameter read is, since it's
         * always materialized into its own per-call-site temp before this
         * expression runs, exactly like a parameter that needs one. Only
         * ever set once eligibility for it is otherwise fully established,
         * so this can't wrongly accept a name from some other function. */
        if (fn->has_inline_local && !strcmp(n->sval, fn->inline_local_name))
            return 1;
        return find_global(n->sval) != NULL;
    case AST_UNARY:
        /* ++/-- substituted verbatim onto a parameter would mutate the
         * caller's argument expression, so only allow it on operands that
         * don't reach a parameter (e.g. globals). */
        if ((n->op == TOK_INC || n->op == TOK_DEC) && inline_expr_touches_param(fn, n->a))
            return 0;
        /* `&p` would be the address of the caller's variable, or of no
         * object at all: a call gives the parameter its own storage. */
        if (n->op == '&') {
            const struct AstNode *object = n->a;

            while (object != NULL && object->kind == AST_MEMBER && object->op == '.')
                object = object->a;
            if (object != NULL && object->kind == AST_IDENT &&
                inline_param_index(fn, object->sval) >= 0)
                return 0;
        }
        return inline_expr_is_simple(fn, n->a);
    case AST_POSTFIX:
        if (inline_expr_touches_param(fn, n->a))
            return 0;
        return inline_expr_is_simple(fn, n->a);
    case AST_BINARY:
    case AST_LOGAND:
    case AST_LOGOR:
    case AST_INDEX:
    case AST_COMMA:
        return inline_expr_is_simple(fn, n->a) && inline_expr_is_simple(fn, n->b);
    case AST_ASSIGN:
        /* Same hazard as TOK_INC/TOK_DEC just above, for the same reason:
         * substituted verbatim onto a parameter, the assignment target
         * would become the caller's argument EXPRESSION, not an lvalue
         * ("3 = 0" for a call site like f(3)), which is not a valid target
         * for inline substitution. Found via a minimal repro: `static
         * inline int f(int cond,int idx){if(cond)idx=0;return idx+1;}` -
         * the existing guard-capture machinery (inline_return_expr_from_
         * seq's "side-effect-only guard" case, this file) explicitly
         * supports folding `if (cond) idx=0;` ahead of a return into the
         * inlined expression, with no check that `idx` here is a
         * parameter being reassigned rather than some unrelated side
         * effect like the die() call its own comment uses as the
         * motivating example - this is the missing check that makes that
         * substitution sound.
         *
         * Deliberately narrower than inline_expr_touches_param(fn, n->a)
         * (which the TOK_INC/TOK_DEC case above uses): that checks whether
         * a parameter appears ANYWHERE in n->a, but the actual hazard is
         * only when n->a - the assignment target ITSELF - reduces to a
         * bare parameter identifier. `fold_mem[base+idx*esz] = v;` (an
         * array-element target whose INDEX merely reads parameters) is
         * perfectly sound to substitute and must stay eligible - an
         * earlier, broader version of this check (matching the INC/DEC
         * one exactly) wrongly declined it too, regressing several
         * already-working inline candidates (tests/tinline.c, tinlinfb.c,
         * attnc11.c, and others) that never touched the actual crash. */
        if (n->a != NULL && n->a->kind == AST_IDENT &&
            inline_param_index(fn, n->a->sval) >= 0)
            return 0;
        return inline_expr_is_simple(fn, n->a) && inline_expr_is_simple(fn, n->b);
    case AST_MEMBER:
        /* The struct that a call returns needs a #sret local, which only the
         * frame of fn itself has. */
        if (n->op == '.' && n->a != NULL && n->a->kind == AST_CALL)
            return 0;
        return inline_expr_is_simple(fn, n->a);
    case AST_COND:
        return inline_expr_is_simple(fn, n->a) && inline_expr_is_simple(fn, n->b) &&
               inline_expr_is_simple(fn, n->c);
    case AST_CAST:
        return inline_expr_is_simple(fn, n->a);
    case AST_CALL:
        if (n->a == NULL || n->a->kind != AST_IDENT)
            return 0;
        for (i = 0; i < n->list_len; ++i)
            if (!inline_expr_is_simple(fn, n->list[i]))
                return 0;
        return 1;
    default:
        return 0;
    }
}

static struct AstNode *inline_return_expr_from_seq(struct AstNode *body, int index);

static struct AstNode *inline_stmt_return_expr(struct AstNode *n)
{
    if (n == NULL)
        return NULL;
    if (n->kind == AST_RETURN)
        return n->a;
    if (n->kind == AST_COMPOUND)
        return inline_return_expr_from_seq(n, 0);
    return NULL;
}

static struct AstNode *inline_void_seq_to_expr(struct AstNode *n, int index)
{
    struct AstNode *stmt;
    struct AstNode *rest;
    struct AstNode *comma;
    struct AstNode *zero;

    if (n == NULL)
        return NULL;
    if (n->kind != AST_COMPOUND) {
        /* A bare (unbraced) single statement. */
        if (n->kind != AST_EXPR_STMT || n->a == NULL)
            return NULL;
        return n->a;
    }
    if (index >= n->list_len) {
        zero = ast_new(&g_ast_inline_arena, AST_INT_LIT);
        zero->ival = 0;
        zero->type = TYPE_INT;
        return zero;
    }
    stmt = n->list[index];
    if (stmt == NULL || stmt->kind != AST_EXPR_STMT || stmt->a == NULL)
        return NULL;
    rest = inline_void_seq_to_expr(n, index + 1);
    if (rest == NULL)
        return NULL;
    comma = ast_new(&g_ast_inline_arena, AST_COMMA);
    comma->op = ',';
    comma->a = stmt->a;
    comma->b = rest;
    comma->type = 0;
    return comma;
}

static struct AstNode *inline_return_expr_from_seq(struct AstNode *body, int index)
{
    struct AstNode *stmt;
    struct AstNode *then_expr;
    struct AstNode *else_expr;
    struct AstNode *rest_expr;
    struct AstNode *cond;
    struct AstNode *comma;
    struct AstNode *guard_expr;
    struct AstNode *zero;

    if (body == NULL || body->kind != AST_COMPOUND || index >= body->list_len)
        return NULL;

    stmt = body->list[index];
    if (stmt == NULL)
        return NULL;

    if (stmt->kind == AST_RETURN)
        return (index == body->list_len - 1) ? stmt->a : NULL;

    if (stmt->kind == AST_EXPR_STMT && stmt->a != NULL) {
        /* A side-effecting statement ahead of the eventual return: fold it
         * into a comma expression so it still executes exactly once, in
         * order, when the whole sequence is substituted at the call site. */
        rest_expr = inline_return_expr_from_seq(body, index + 1);
        if (rest_expr == NULL)
            return NULL;
        comma = ast_new(&g_ast_inline_arena, AST_COMMA);
        comma->op = ',';
        comma->a = stmt->a;
        comma->b = rest_expr;
        comma->type = 0;
        return comma;
    }

    if (stmt->kind != AST_IF)
        return NULL;

    then_expr = inline_stmt_return_expr(stmt->b);
    if (then_expr == NULL) {
        /* Not a return-producing branch: allow a side-effect-only guard
         * with no else, e.g. `if (sp <= 0) die("empty");` ahead of the
         * real return - folded as `(cond ? (side effects, 0) : 0), rest`
         * so it still runs exactly once, in order. */
        if (stmt->c != NULL)
            return NULL;
        guard_expr = inline_void_seq_to_expr(stmt->b, 0);
        if (guard_expr == NULL)
            return NULL;
        rest_expr = inline_return_expr_from_seq(body, index + 1);
        if (rest_expr == NULL)
            return NULL;
        zero = ast_new(&g_ast_inline_arena, AST_INT_LIT);
        zero->ival = 0;
        zero->type = TYPE_INT;
        cond = ast_new(&g_ast_inline_arena, AST_COND);
        cond->a = stmt->a;
        cond->b = guard_expr;
        cond->c = zero;
        cond->type = 0;
        comma = ast_new(&g_ast_inline_arena, AST_COMMA);
        comma->op = ',';
        comma->a = cond;
        comma->b = rest_expr;
        comma->type = 0;
        return comma;
    }

    if (stmt->c != NULL) {
        if (index != body->list_len - 1)
            return NULL;
        else_expr = inline_stmt_return_expr(stmt->c);
        if (else_expr == NULL)
            return NULL;
    } else {
        rest_expr = inline_return_expr_from_seq(body, index + 1);
        if (rest_expr == NULL)
            return NULL;
        else_expr = rest_expr;
    }

    cond = ast_new(&g_ast_inline_arena, AST_COND);
    cond->a = stmt->a;
    cond->b = then_expr;
    cond->c = else_expr;
    cond->type = 0;
    return cond;
}

/* Whether n is an integer constant, which may have a minus, from min to max. */
static int inline_constant_within(const struct AstNode *n, long min, long max)
{
    const int negative = n->kind == AST_UNARY && n->op == '-';
    long value;

    if (negative)
        n = n->a;
    if (n->kind != AST_INT_LIT)
        return 0;
    value = negative ? -n->ival : n->ival;
    return value >= min && value <= max;
}

/* Whether a `return` chosen by an `if` has a value that an untyped conditional,
 * which is an int, does not give as the type of the function. */
static int inline_return_arm_differs(const struct AstNode *n, int type, int chosen)
{
    int value_type;

    for (; n != NULL && n->type == 0; n = n->kind == AST_COMMA ? n->b : n->c) {
        if (n->kind == AST_COND) {
            chosen = 1;
            if (inline_return_arm_differs(n->b, type, 1))
                return 1;
        } else if (n->kind != AST_COMMA)
            break;
    }
    if (n == NULL || !chosen)
        return 0;
    value_type = ast_expr_type_for_sizeof(n);
    if (type == TYPE_INT)
        return value_type != type && ast_promoted_operand_type(n) != type &&
               !inline_constant_within(n, -32768L, 32767L);
    return type_size(type) > 1 ||
           (value_type != type && !inline_constant_within(n, 0, 127));
}

/* Gives the conditionals made of `if` and `return` the type of the function,
 * to which they convert the value of each `return`. A single one is converted
 * where the call is replaced. */
static void inline_type_return_arms(struct AstNode *n, int type)
{
    for (; n != NULL && n->type == 0; n = n->kind == AST_COMMA ? n->b : n->c) {
        if (n->kind == AST_COND) {
            n->type = type;
            inline_type_return_arms(n->b, type);
        } else if (n->kind != AST_COMMA)
            return;
    }
}

static int inline_void_stmt_seq_is_simple(struct Sym *fn, const struct AstNode *n);

static int inline_void_body_stmt_is_simple(struct Sym *fn, const struct AstNode *stmt)
{
    if (stmt == NULL)
        return 0;
    if (stmt->kind == AST_EXPR_STMT)
        return stmt->a != NULL && inline_expr_is_simple(fn, stmt->a);
    if (stmt->kind == AST_IF) {
        if (!inline_expr_is_simple(fn, stmt->a))
            return 0;
        if (!inline_void_stmt_seq_is_simple(fn, stmt->b))
            return 0;
        if (stmt->c != NULL && !inline_void_stmt_seq_is_simple(fn, stmt->c))
            return 0;
        return 1;
    }
    return 0;
}

static int inline_void_stmt_seq_is_simple(struct Sym *fn, const struct AstNode *n)
{
    int i;

    if (n == NULL)
        return 0;
    if (n->kind != AST_COMPOUND)
        return inline_void_body_stmt_is_simple(fn, n);
    for (i = 0; i < n->list_len; ++i)
        if (!inline_void_body_stmt_is_simple(fn, n->list[i]))
            return 0;
    return 1;
}

static int inline_void_stmt_body_is_simple(struct Sym *fn, const struct AstNode *n)
{
    if (n == NULL || n->kind != AST_COMPOUND || n->list_len <= 0)
        return 0;
    return inline_void_stmt_seq_is_simple(fn, n);
}

/* True if `name` is ever reassigned anywhere in n - a plain AST_ASSIGN
 * targeting it directly, or ++/-- applied to it. Used only to confirm the
 * one local declaration try_scan_inline_local_decl considers capturing is
 * genuinely single-assignment (initialized once, read only thereafter):
 * substituting it with a temp materialized once per call site, the same
 * way a parameter needing one already is, is only sound under that
 * invariant. A write through it (`*s = ...` or `s->f = ...`) is fine and
 * doesn't trip this - only reassigning the pointer/scalar itself does. Not
 * bounded to "after the declaration": scanning the whole tree (decl
 * included) is a harmless superset, since an AST_DECL span's fields are
 * unset (NULL) and the recursion into them immediately terminates. */
static int inline_local_is_reassigned(const char *name, const struct AstNode *n)
{
    int i;

    if (n == NULL || name == NULL)
        return 0;
    if (n->kind == AST_ASSIGN && n->a != NULL && n->a->kind == AST_IDENT &&
        !strcmp(n->a->sval, name))
        return 1;
    if ((n->kind == AST_UNARY || n->kind == AST_POSTFIX) &&
        (n->op == TOK_INC || n->op == TOK_DEC) &&
        n->a != NULL && n->a->kind == AST_IDENT && !strcmp(n->a->sval, name))
        return 1;
    if (inline_local_is_reassigned(name, n->a) || inline_local_is_reassigned(name, n->b) ||
        inline_local_is_reassigned(name, n->c) || inline_local_is_reassigned(name, n->d))
        return 1;
    for (i = 0; i < n->list_len; ++i)
        if (inline_local_is_reassigned(name, n->list[i]))
            return 1;
    return 0;
}

/* Whether n calls the local `name`, or may apply `*` or `[]` to it `levels`
 * times. `outer` counts those applied to n itself, less one for each `&` and
 * for a value that nobody uses. An integer is no address, unless a cast to a
 * pointer (`address`) makes it one. */
static int inline_local_reaches(const char *name, const struct AstNode *n,
                                int levels, int outer, int address)
{
    int first;
    int i;

    if (n == NULL || n->kind == AST_SIZEOF_EXPR)
        return 0;
    if (n->kind == AST_IDENT)
        return outer >= levels && !strcmp(n->sval, name);
    if (n->kind == AST_CALL && n->a != NULL && n->a->kind == AST_IDENT &&
        !strcmp(n->a->sval, name))
        return 1;
    switch (n->kind) {
    case AST_INDEX:
        ++outer;
        address = 0;
        break;
    case AST_UNARY:
        if (n->op == '*') {
            ++outer;
            address = 0;
        } else if (n->op == '&') {
            --outer;
        } else if (n->op == '!' || n->op == '~') {
            outer = 0;
        }
        break;
    case AST_CAST:
        if (type_ptr_depth(n->type) > 0)
            address = 1;
        else if ((n->type & 15) == TYPE_VOID)
            outer = -1;
        else if (!address)
            outer = 0;
        break;
    case AST_BINARY:
        if (n->op != '+' && n->op != '-')
            outer = 0;
        break;
    case AST_CALL: case AST_LOGAND: case AST_LOGOR:
        outer = 0;
        break;
    case AST_EXPR_STMT:
        outer = -1;
        break;
    case AST_ASSIGN: case AST_COMPOUND_LITERAL:     /* these use the value */
        if (outer < 0)
            outer = 0;
        break;
    default:
        break;
    }
    first = n->kind == AST_COND ? 0 : n->kind == AST_COMMA ? -1 : outer;
    if (inline_local_reaches(name, n->a, levels, first, address) ||
        inline_local_reaches(name, n->b, levels, outer, address) ||
        inline_local_reaches(name, n->c, levels, outer, address) ||
        inline_local_reaches(name, n->d, levels, outer, address))
        return 1;
    for (i = 0; i < n->list_len; ++i)
        if (inline_local_reaches(name, n->list[i], levels, outer, address))
            return 1;
    return 0;
}

/* The uses of a local with this type in the body need its symbol: they reach
 * the function that it points to, as a value. */
static int inline_local_needs_symbol(const char *name, int ctype,
                                     const struct AstNode *body)
{
    int levels = 0;

    for (; ct_kind(ctype) == CT_POINTER; ctype = ct_target(ctype))
        ++levels;
    return ct_kind(ctype) == CT_FUNCTION &&
           inline_local_reaches(name, body, levels, 0, 0);
}

/* True if every use of the local `name` in n is a read `*name`. With
 * `param`, each of them becomes a use of that parameter. */
static int inline_local_reads_param(const char *name, struct AstNode *n,
                                    const struct AstNode *param)
{
    int i;

    if (n == NULL)
        return 1;
    if (n->kind == AST_DECL || (n->kind == AST_IDENT && !strcmp(n->sval, name)))
        return 0;
    if (n->kind == AST_UNARY && n->op == '*' && n->a != NULL &&
        n->a->kind == AST_IDENT && !strcmp(n->a->sval, name)) {
        if (param != NULL)
            *n = *param;
        return 1;
    }
    if ((n->kind == AST_ASSIGN || n->kind == AST_POSTFIX ||
         (n->kind == AST_UNARY && (n->op == '&' || n->op == TOK_INC || n->op == TOK_DEC))) &&
        n->a != NULL && n->a->kind == AST_UNARY && n->a->op == '*' &&
        n->a->a != NULL && n->a->a->kind == AST_IDENT && !strcmp(n->a->a->sval, name))
        return 0;
    if (!inline_local_reads_param(name, n->a, param) ||
        !inline_local_reads_param(name, n->b, param) ||
        !inline_local_reads_param(name, n->c, param) ||
        !inline_local_reads_param(name, n->d, param))
        return 0;
    for (i = 0; i < n->list_len; ++i)
        if (!inline_local_reads_param(name, n->list[i], param))
            return 0;
    return 1;
}

/* `T *q = &p;` of a parameter p that only `*q` reads: the body reads p. */
static int inline_local_is_param_alias(struct Sym *fn, const char *name, int type,
                                       const struct AstNode *init, struct AstNode *body)
{
    int i;
    int param;

    if (init->kind != AST_UNARY || init->op != '&' || init->a == NULL ||
        init->a->kind != AST_IDENT)
        return 0;
    param = inline_param_index(fn, init->a->sval);
    if (param < 0 || type_ptr_depth(type) != 1 ||
        type != type_add_ptr(fn->proto_types[param]))
        return 0;
    for (i = 1; i < body->list_len; ++i)
        if (!inline_local_reads_param(name, body->list[i], NULL))
            return 0;
    for (i = 1; i < body->list_len; ++i)
        inline_local_reads_param(name, body->list[i], init->a);
    return 1;
}

/* Builds a new AST_COMPOUND containing body->list[1..] - the statements
 * after a leading local declaration try_scan_inline_local_decl captured -
 * so the void-body eligibility path (inline_void_stmt_body_is_simple) and
 * whatever gets stored as inline_stmt_expr/inline_stmt_body never need to
 * know a declaration preceded them at all. Sub-nodes are reused, not
 * deep-cloned, matching how inline_return_expr/inline_stmt_expr/
 * inline_stmt_body already just point into the one speculatively-built
 * body tree rather than copying out of it. */
static struct AstNode *build_body_skip_first(struct AstArena *ar, struct AstNode *body)
{
    struct AstNode *n;
    int i;

    n = ast_new(ar, AST_COMPOUND);
    for (i = 1; i < body->list_len; ++i)
        ast_list_push(ar, n, body->list[i]);
    return n;
}

/* Speculatively re-parses body->list[0] - already captured elsewhere
 * (ast_build_decl_span) as an opaque "replay this token span later"
 * marker, not a real AST subtree - as a declarator + initializer, using
 * the same building blocks (parse_base_type, ast_build_expr) ordinary
 * declaration codegen uses, but never emitting anything: this only ever
 * runs inside record_inline_function_if_simple's own already-speculative,
 * asm_suppress_depth-guarded body parse. Declines (0) on anything but
 * exactly `TYPE *name = simple-initializer;` - multiple declarators,
 * arrays, function pointers, a missing initializer, a non-pointer type, or
 * an initializer that fails inline_expr_is_simple (e.g. it references a
 * local this same speculative parse hasn't reached yet) - which is always
 * safe: the caller falls back to the function simply not becoming
 * inline-eligible, exactly as before this existed. Only pointer types are
 * accepted for now (type_size 2 on this target, matching the #itmpN slot
 * width every real parameter temp already uses) - not because a scalar
 * local would be unsound, just because no case needing one has come up
 * yet to verify against. A pointer to a parameter that the body only reads
 * through leaves the body instead (inline_local_is_param_alias): returns 1
 * without has_inline_local. */
static int try_scan_inline_local_decl(struct Sym *fn, struct AstNode *body)
{
    struct DeclSpanSave save;
    struct AstNode *first;
    int type;
    int ctype;
    char name[64];
    struct AstNode *init_expr;
    int ok;
    int alias = 0;
    int is_volatile;
    long name_pos = 0;
    size_t namelen;

    if (fn->proto_nargs >= MAX_PROTO_PARAMS - 1)
        return 0;
    if (body == NULL || body->kind != AST_COMPOUND || body->list_len < 2)
        return 0;
    first = body->list[0];
    if (first == NULL || first->kind != AST_DECL)
        return 0;
    if (!ast_decl_span_seek(first, &save))
        return 0;
    bind_stat("P6.inline_scan");

    ok = 0;
    name[0] = 0;
    init_expr = NULL;

    type = parse_base_type();
    ctype = g_base_ctype;
    /* A temporary stands for the local and would lose the qualifier. */
    is_volatile = g_decl.is_volatile || g_decl.pointee_is_volatile ||
                  g_decl.pointee_volatile_mask != 0;
    while (accept('*')) {
        type = type_add_ptr(type);
        ctype = ct_pointer(ctype);
    }
    /* The body's uses of a pointer to rows need its symbol. */
    if (!is_volatile && g_lex.tok.kind == TOK_ID && type_size(type) == 2 &&
        g_typedef_array_dim_count == 0 && !ct_has_row(g_base_ctype)) {
        name_pos = g_lex.tok_start_pos;
        strncpy(name, g_lex.tok.text, sizeof(name) - 1);
        name[sizeof(name) - 1] = 0;
        next_token();
        if (!inline_local_needs_symbol(name, ctype, body) && accept('=')) {
            init_expr = ast_build_expr(&g_ast_inline_arena);
            if (init_expr != NULL && g_lex.tok.kind == ';')
                alias = inline_local_is_param_alias(fn, name, type, init_expr, body);
            if (!alias && init_expr != NULL && g_lex.tok.kind == ';' &&
                inline_expr_is_simple(fn, init_expr) &&
                !inline_local_is_reassigned(name, body))
                ok = 1;
        }
    }

    ast_decl_span_restore(&save);

    if (alias)
        return 1;
    if (!ok)
        return 0;
    bind_stat("P6.inline_scan_adopted");

    namelen = strlen(name);
    if (namelen > sizeof(fn->inline_local_name) - 1)
        namelen = sizeof(fn->inline_local_name) - 1;
    memcpy(fn->inline_local_name, name, namelen);
    fn->inline_local_name[namelen] = 0;
    fn->inline_local_init = init_expr;
    fn->inline_local_type = type;
    fn->has_inline_local = 1;
    s3p4_note_local(name_pos);
    return 1;
}

/* Bound automatic substitution to tiny, pure parameter/constant bit trees.
 * Unlike explicit inline functions, these have no locals, memory accesses,
 * calls, branches, or parameter writes. MIR also checks exact argument types
 * and declines side-effecting arguments, so no new temporary homes are needed. */
static int auto_byte_inline_tree(struct Sym *fn, const struct AstNode *node,
                                int *budget, int *bitwise)
{
    if (node == NULL || --*budget < 0)
        return 0;
    switch (node->kind) {
    case AST_IDENT:
        return inline_param_index(fn, node->sval) >= 0;
    case AST_INT_LIT:
        return type_size(ast_expr_type_for_sizeof(node)) <= 2;
    case AST_CAST:
        return type_ptr_depth(node->type) == 0 &&
               !type_is_bool(node->type) && !type_is_float(node->type) &&
               !type_is_struct_object(node->type) && type_size(node->type) <= 2 &&
               auto_byte_inline_tree(fn, node->a, budget, bitwise);
    case AST_BINARY:
        if (node->op == '&' || node->op == '|' || node->op == '^')
            ++*bitwise;
        else if(node->op==TOK_EQ || node->op==TOK_NE) ++*bitwise;
        else if ((node->op != TOK_SHL && node->op != TOK_SHR) ||
                 node->b == NULL || node->b->kind != AST_INT_LIT ||
                 node->b->ival < 0 || node->b->ival > 15)
            return 0;
        else ++*bitwise;
        return auto_byte_inline_tree(fn, node->a, budget, bitwise) &&
               auto_byte_inline_tree(fn, node->b, budget, bitwise);
    default:
        return 0;
    }
}

/* A bounded single return expression cannot allocate nested declarations
 * or hidden aggregate call temporaries during the speculative parse. */
static int looks_like_pure_byte_return(void)
{
    LexState saved=lex_save();
    int tokens=0,previous=0,ok=1;
    next_token();
    if(g_lex.tok.kind!=TOK_RETURN) ok=0;
    next_token();
    while(ok && g_lex.tok.kind!=';' && g_lex.tok.kind!=TOK_EOF && ++tokens<=64) {
        int kind=g_lex.tok.kind;
        if(kind==TOK_ID) {
            struct Sym *symbol=find_local(g_lex.tok.text);
            if((symbol==NULL || symbol->storage!=SC_PARAM) && find_typedef(g_lex.tok.text)<0) ok=0;
        }
        if(kind=='*' || kind=='{' || kind=='}' || kind=='=' || kind==TOK_INC || kind==TOK_DEC ||
           (previous==TOK_ID && kind=='(') || kind==TOK_RETURN || kind==TOK_IF ||
           kind==TOK_FOR || kind==TOK_WHILE || kind==TOK_SIZEOF) ok=0;
        previous=kind; next_token();
    }
    if(g_lex.tok.kind!=';' || tokens>64) ok=0;
    next_token();
    ok=ok && g_lex.tok.kind=='}';
    lex_restore(&saved); return ok;
}

/* Avoid parsing unrelated bodies speculatively: aggregate calls and local
 * declarations can allocate compiler frame metadata even in an inert AST. */
static int looks_like_boolean_leaf(void)
{
    LexState saved=lex_save();
    int tokens=0,ids=0,returns=0,ifs=0,ok=1;
    next_token();
    if (g_lex.tok.kind!=TOK_IF) ok=0;
    while (ok && g_lex.tok.kind!='}' && g_lex.tok.kind!=TOK_EOF && ++tokens<=32) {
        int kind=g_lex.tok.kind;
        if (kind==TOK_ID) ++ids;
        else if (kind==TOK_RETURN) ++returns;
        else if (kind==TOK_IF) ++ifs;
        else if (kind!=TOK_NUM && kind!=TOK_EQ && kind!=TOK_NE &&
                 kind!=TOK_LE && kind!=TOK_GE && kind!='<' && kind!='>' &&
                 kind!='(' && kind!=')' && kind!='!' && kind!=';' && kind!='-' && kind!='+')
            ok=0;
        next_token();
    }
    ok=ok && tokens<=32 && g_lex.tok.kind=='}' && ids==1 && returns==2 && ifs==1;
    lex_restore(&saved);
    return ok;
}

/* Whether a body may hold only what inline_return_expr_from_seq() folds:
 * expressions, `if` and `return`. A declaration or a loop at any depth makes
 * it decline, so such a body need not be parsed for it. */
static int looks_like_return_sequence(void)
{
    LexState saved = lex_save();
    int depth = 0;
    int ok = 1;

    do {
        int kind = g_lex.tok.kind;

        depth += (kind == '{') - (kind == '}');
        if (kind == TOK_FOR || kind == TOK_WHILE || kind == TOK_DO ||
            kind == TOK_SWITCH || kind == TOK_GOTO || kind == TOK_EOF)
            ok = 0;
        next_token();
        if ((kind == '{' || kind == '}' || kind == ';') && depth > 0 && starts_type())
            ok = 0;
    } while (ok && depth > 0);
    lex_restore(&saved);
    return ok;
}

/* Tiny read-only byte predicates are useful to expose at the call site:
 * one byte dereference and pure arithmetic over byte parameters. The token
 * gate excludes declarations/calls before any speculative AST allocation. */
static int looks_like_byte_predicate(void)
{
    LexState saved = lex_save();
    int tokens = 0, returns = 0, conditions = 0, ok = 1;
    next_token();
    if (g_lex.tok.kind != TOK_IF)
        ok = 0;
    while (ok && g_lex.tok.kind != '}' && g_lex.tok.kind != TOK_EOF && ++tokens <= 40) {
        int kind = g_lex.tok.kind;
        if (kind == TOK_RETURN) ++returns;
        else if (kind == TOK_IF) ++conditions;
        else if (kind != TOK_ID && kind != TOK_NUM && kind != '(' && kind != ')' &&
                 kind != '*' && kind != '+' && kind != '-' && kind != '~' &&
                 kind != '!' && kind != '&' && kind != '|' && kind != '^' &&
                 kind != ';' && !is_cmp_op(kind))
            ok = 0;
        next_token();
    }
    ok = ok && tokens <= 40 && returns == 2 && conditions == 1 && g_lex.tok.kind == '}';
    lex_restore(&saved);
    return ok;
}

static int byte_predicate_tree(struct Sym *fn, const struct AstNode *node,
                               int *budget, int *reads)
{
    int parameter;
    if (node == NULL || --*budget < 0)
        return 0;
    if (node->kind == AST_INT_LIT)
        return type_size(node->type) <= 2;
    if (node->kind == AST_IDENT) {
        parameter = inline_param_index(fn, node->sval);
        return parameter >= 0 && fn->proto_types[parameter] == (TYPE_CHAR | TYPE_UNSIGNED);
    }
    if (node->kind == AST_UNARY && node->op == '*' && node->a != NULL &&
        node->a->kind == AST_IDENT) {
        parameter = inline_param_index(fn, node->a->sval);
        if (parameter < 0 || fn->proto_types[parameter] != type_add_ptr(TYPE_CHAR | TYPE_UNSIGNED))
            return 0;
        ++*reads;
        return *reads == 1;
    }
    if (node->kind != AST_BINARY ||
        (node->op != '+' && node->op != '-' && node->op != '&' &&
         node->op != '|' && node->op != '^' && !is_cmp_op(node->op)))
        return 0;
    return byte_predicate_tree(fn, node->a, budget, reads) &&
           byte_predicate_tree(fn, node->b, budget, reads);
}

static void record_inline_function_if_simple(struct Sym *s)
{
    LexState _ls;
    struct AstNode *body;
    struct AstNode *ret_expr;
    int i;
    int nparams;
    size_t namelen;
    int has_local;
    int automatic;
    int boolean_leaf;
    int byte_predicate;

    if (s == NULL || g_lex.tok.kind != '{')
        return;
    automatic = !s->is_inline;
    boolean_leaf = s->type == TYPE_INT && s->proto_nargs == 0 && !s->proto_variadic &&
        looks_like_boolean_leaf();
    byte_predicate = automatic && s->is_static && s->type == TYPE_INT &&
        s->proto_nargs >= 2 && s->proto_nargs <= 3 && !s->proto_variadic &&
        looks_like_byte_predicate();
    if ((!s->is_static && (!boolean_leaf || !automatic)) || (automatic && !boolean_leaf && !byte_predicate &&
        (type_size(s->type)!=1 || type_is_bool(s->type) ||
         s->proto_nargs<1 || s->proto_nargs>3 || !looks_like_pure_byte_return())))
        return;
    if ((s->type & 15) != TYPE_VOID &&
        (!(type_size(s->type) == 1 || type_size(s->type) == 2 || type_size(s->type) == 4) ||
         type_is_struct_object(s->type)))
        return;

    nparams = 0;
    for (i = 0; i < g_frame.nlocals && nparams < MAX_PROTO_PARAMS; ++i) {
        if (locals[i].storage == SC_PARAM) {
            if (automatic && (locals[i].is_volatile ||
                (!boolean_leaf && !byte_predicate && (type_size(locals[i].type)>2 ||
                 type_ptr_depth(locals[i].type)!=0 || type_is_float(locals[i].type))) ||
                (byte_predicate && (locals[i].pointee_volatile_mask != 0 ||
                 (locals[i].type != (TYPE_CHAR | TYPE_UNSIGNED) &&
                  locals[i].type != type_add_ptr(TYPE_CHAR | TYPE_UNSIGNED))))))
                return;
            if (!(type_size(locals[i].type) == 1 || type_size(locals[i].type) == 2 ||
                  type_size(locals[i].type) == 4) ||
                type_is_struct_object(locals[i].type) ||
                locals[i].runtime_stride_name[0] != 0)
                return;
            namelen = strlen(locals[i].name);
            if (namelen > sizeof(s->inline_param_names[nparams]) - 1)
                namelen = sizeof(s->inline_param_names[nparams]) - 1;
            memcpy(s->inline_param_names[nparams], locals[i].name, namelen);
            s->inline_param_names[nparams][namelen] = 0;
            s->inline_param_volatile_masks[nparams] = locals[i].pointee_volatile_mask |
                (unsigned int)(locals[i].pointee_is_volatile != 0);
            s3p4_note_param(nparams, locals[i].s3p1_pos);
            nparams++;
        }
    }
    if (nparams != s->proto_nargs || s->proto_variadic)
        return;

    _ls = lex_save();

    /* This is a throwaway speculative parse of the function's own body,
     * run before any of its locals are declared for this pass - a
     * reference to one of them would otherwise resolve as "not found" and
     * default to int (see ast_expr_type_for_sizeof's AST_IDENT case),
     * which can trip a real type diagnostic (e.g. a bogus "incompatible
     * integer to pointer assignment") for a perfectly valid program.
     * asm_suppress_depth marks the parse as inert so dcc_error_at drops
     * any such false positive. */
    asm_suppress_depth++;
    body = ast_build_stmt(&g_ast_inline_arena);
    asm_suppress_depth--;

    lex_restore(&_ls);
    for (i = 0; i < MAX_PROTO_PARAMS; ++i)
        s->inline_param_use_count[i] = 0;

    if (byte_predicate) {
        struct AstNode *first, *last, *result;
        int budget = 12, reads = 0;
        if (body == NULL || body->kind != AST_COMPOUND || body->list_len != 2)
            return;
        first = body->list[0]; last = body->list[1];
        if (first == NULL || first->kind != AST_IF || first->c != NULL ||
            first->a == NULL || first->a->kind != AST_BINARY || !is_cmp_op(first->a->op) ||
            first->b == NULL || first->b->kind != AST_RETURN || first->b->a == NULL ||
            first->b->a->kind != AST_INT_LIT || last == NULL || last->kind != AST_RETURN ||
            last->a == NULL || last->a->kind != AST_INT_LIT ||
            (first->b->a->ival != 0 && first->b->a->ival != 1) ||
            last->a->ival != 1 - first->b->a->ival ||
            !byte_predicate_tree(s, first->a, &budget, &reads) || reads != 1 ||
            !inline_expr_is_simple(s, first->a))
            return;
        result = first->a;
        if (first->b->a->ival == 0) {
            result = ast_new(&g_ast_inline_arena, AST_UNARY);
            result->op = '!';
            result->a = first->a;
            result->type = TYPE_INT;
        }
        s->inline_return_expr = result;
        s->auto_inline_byte_predicate = 1;
        return;
    }

    if (automatic && boolean_leaf) {
        struct AstNode *first, *last, *condition, *comparison;
        struct Sym *global;
        if (body==NULL || body->kind!=AST_COMPOUND || body->list_len!=2)
            return;
        first=body->list[0]; last=body->list[1];
        if (first==NULL || first->kind!=AST_IF || first->c!=NULL ||
            first->b==NULL || first->b->kind!=AST_RETURN ||
            first->b->a==NULL || first->b->a->kind!=AST_INT_LIT ||
            first->b->a->ival!=1 || last==NULL || last->kind!=AST_RETURN ||
            last->a==NULL || last->a->kind!=AST_INT_LIT || last->a->ival!=0)
            return;
        condition=first->a; comparison=condition;
        if (comparison!=NULL && comparison->kind==AST_UNARY && comparison->op=='!')
            comparison=comparison->a;
        if (comparison==NULL || comparison->kind!=AST_BINARY ||
            !is_cmp_op(comparison->op) || comparison->a==NULL ||
            comparison->a->kind!=AST_IDENT || comparison->b==NULL ||
            comparison->b->kind!=AST_INT_LIT)
            return;
        global=find_global(comparison->a->sval);
        if (global==NULL || (global->storage!=SC_GLOBAL && global->storage!=SC_EXTERN) ||
            type_ptr_depth(global->type)>0 || type_is_float(global->type) ||
            type_size(global->type)!=2)
            return;
        s->auto_inline_boolean=1;
        strncpy(s->inline_boolean_global,global->name,sizeof(s->inline_boolean_global)-1);
        s->inline_boolean_global[sizeof(s->inline_boolean_global)-1]=0;
        s->inline_return_expr=condition;
        return;
    }

    if (automatic) {
        int budget = 16;
        int bitwise = 0;
        if (body == NULL || body->kind != AST_COMPOUND || body->list_len != 1 ||
            body->list[0] == NULL || body->list[0]->kind != AST_RETURN)
            return;
        ret_expr = body->list[0]->a;
        if (ret_expr == NULL || ret_expr->kind != AST_CAST || ret_expr->type != s->type ||
            !auto_byte_inline_tree(s, ret_expr, &budget, &bitwise) || bitwise < 1 ||
            !inline_expr_is_simple(s, ret_expr))
            return;
        s->inline_return_expr = ret_expr;
        s->auto_inline_byte = 1;
        return;
    }

    has_local = try_scan_inline_local_decl(s, body);

    if ((s->type & 15) == TYPE_VOID) {
        struct AstNode *void_body;
        void_body = has_local ? build_body_skip_first(&g_ast_inline_arena, body) : body;
        if (!inline_void_stmt_body_is_simple(s, void_body))
            return;
        if (void_body->list_len == 1 && void_body->list[0]->kind == AST_EXPR_STMT)
            s->inline_stmt_expr = void_body->list[0]->a;
        else
            s->inline_stmt_body = void_body;
        return;
    }

    ret_expr = inline_return_expr_from_seq(body, has_local ? 1 : 0);
    if (ret_expr == NULL)
        return;
    if (!inline_expr_is_simple(s, ret_expr))
        return;
    /* A bool-returning function normally gets its 0/1 canonicalization from
     * AST_RETURN's own codegen (mir_lower_conversion on the return value) -
     * substituting ret_expr directly at a call site bypasses that entirely,
     * so only accept it here when ret_expr already provably yields 0/1 on
     * its own (ast_expr_yields_bool01: a bool-typed subexpression, a 0/1
     * literal, `!`, a comparison, `&&`/`||`, or a cast to bool - the same
     * proof dcc_ast_capture.c already trusts elsewhere for an RHS being
     * stored into a bool). Anything else (e.g. `return some_int_expr;` used
     * where C's implicit bool conversion would normally truncate/canonicalize
     * it) is declined rather than risk splicing in a non-canonical value. */
    if (type_is_bool(s->type) && !ast_expr_yields_bool01(ret_expr))
        return;

    if (type_ptr_depth(s->type) == 0 && !type_is_struct_object(s->type) &&
        !type_is_bool(s->type) && inline_return_arm_differs(ret_expr, s->type, 0))
        inline_type_return_arms(ret_expr, s->type);
    s->inline_return_expr = ret_expr;
}

static void scan_reserve_struct_return_member_temp(void)
{
    LexState _ls;
    struct Sym *fn;
    char name[64];
    int depth;
    int bytes;

    if (g_lex.tok.kind != TOK_ID)
        return;
    fn = find_global(g_lex.tok.text);
    if (fn == NULL || fn->storage != SC_FUNC || !type_is_struct_object(fn->type))
        return;

    _ls = lex_save();

    /* The AST drops the parentheses of `(mk)().f` as well. */
    do
        next_token();
    while (g_lex.tok.kind == ')');
    if (g_lex.tok.kind != '(') {
        lex_restore(&_ls);
        return;
    }

    depth = 0;
    do {
        if (g_lex.tok.kind == TOK_EOF)
            break;
        if (g_lex.tok.kind == '(')
            depth++;
        else if (g_lex.tok.kind == ')')
            depth--;
        next_token();
    } while (depth > 0);

    /* Parentheses around the call are transparent in the AST - `(mk()).f`
     * builds the same member-on-call node as `mk().f` and allocates the same
     * temp - so skip any run of closing parens before looking for the `.`.
     * This can only OVER-reserve (e.g. `f(g(1)).x` also matches at `g`),
     * which merely pads the frame; under-reserving is what corrupts it. */
    while (g_lex.tok.kind == ')')
        next_token();

    if (g_lex.tok.kind == '.') {
        bytes = type_size(fn->type);
        if (bytes <= 0)
            bytes = 2;
        sprintf(name, "#sret%d", g_frame.nlocals);
        add_local_alloc(name, fn->type, bytes);
    }

    lex_restore(&_ls);
}

static int static_inline_body_can_be_buffered(struct Sym *s)
{
    return s != NULL && s->is_static && s->is_inline &&
           (s->inline_return_expr != NULL || s->inline_stmt_expr != NULL ||
            s->inline_stmt_body != NULL);
}

/* Independent of is_inline/is_static: captures a zero-argument function's
 * return expression (bare return, or an early-return if-chain collapsed to
 * a ternary, exactly like the inline substitution shape) purely so
 * dcc_array_narrow.c can recursively bound a call site like rndrm() when
 * proving an array's values are provably in [0,255]. Deliberately does NOT
 * reuse inline_expr_is_simple's gate - that check is about whether an
 * expression is safe to *duplicate at a call site*, a different question
 * from whether dcc_array_narrow.c's own (separate, narrower) rule set can
 * bound it. */
static void record_narrow_return_expr_if_simple(struct Sym *s)
{
    LexState _ls;
    struct AstNode *body;
    struct AstNode *ret_expr;

    if (s == NULL || s->proto_nargs != 0 || s->proto_variadic || g_lex.tok.kind != '{')
        return;
    if ((s->type & 15) == TYPE_VOID || type_size(s->type) != 2 ||
        type_is_bool(s->type) || type_is_struct_object(s->type) ||
        !looks_like_return_sequence())
        return;

    _ls = lex_save();

    /* See the identical comment in record_inline_function_if_simple: this
     * speculatively parses the whole body before any of its own locals are
     * declared for this pass, so a reference to one can misresolve and
     * trip a false-positive diagnostic; asm_suppress_depth marks the parse
     * as inert so dcc_error_at drops it. */
    asm_suppress_depth++;
    body = ast_build_stmt(&g_ast_inline_arena);
    asm_suppress_depth--;

    lex_restore(&_ls);

    ret_expr = inline_return_expr_from_seq(body, 0);
    if (ret_expr == NULL)
        return;

    s->narrow_return_expr = ret_expr;
}

/* Any other static function's body: buffer it too, so it can be dropped at
 * end-of-file if nothing in this translation unit ever calls it or uses its
 * address (see emit_needed_deferred_bodies / the deferred_body_needed
 * marking sites in dcc_ast_capture.c and the global-initializer symbol
 * resolution in this file). `main` is excluded even though it is never
 * `static` in valid, idiomatic C: the CRT startup shim below calls it via a
 * raw fprintf'd `call` that bypasses the AST-based marking entirely, so a
 * static `main` would otherwise look unreferenced and get silently
 * dropped. */
static int plain_static_body_can_be_buffered(struct Sym *s, const char *name)
{
    return s != NULL && s->is_static && strcmp(name, "main") != 0;
}

static void inline_temp_name(char *dst, int dstsz, int index)
{
    sprintf(dst, "#itmp%d", index);
    (void)dstsz;
}

int is_inline_substitutable(struct Sym *s)
{
    return s != NULL && s->is_static &&
           (s->is_inline || s->auto_inline_byte_predicate) &&
           (s->inline_return_expr != NULL || s->inline_stmt_expr != NULL ||
            s->inline_stmt_body != NULL);
}

static int inline_function_has_multiuse_param(struct Sym *s)
{
    int i;

    if (!is_inline_substitutable(s))
        return 0;
    for (i = 0; i < s->proto_nargs && i < MAX_PROTO_PARAMS; ++i)
        if (s->inline_param_use_count[i] > 1)
            return 1;
    return 0;
}

/* Lexically scans a call's argument list (tok positioned just after the
 * opening '(') for anything that could make emit_inline_arg_temps
 * materialize a temp under dcc_ast_capture.c's conservative argument rule,
 * independent of whether the callee has a multi-use parameter - the
 * pre-existing case inline_function_has_multiuse_param covers. Only needs
 * to be a safe over-approximation, not exact: a false positive just
 * reserves unused #itmpN stack slots (see reserve_inline_temp_locals); a
 * false negative just means that one call site's emit_inline_arg_temps
 * finds no local reserved (find_local returns NULL) and quietly falls
 * back to a real, non-inlined call - a missed optimization, never a
 * miscompile, since reserving the locals is orthogonal to whether a given
 * call site's arguments actually need one. */
static int call_args_may_need_temps(void)
{
    int depth;

    depth = 1;
    while (g_lex.tok.kind != TOK_EOF && depth > 0) {
        if (g_lex.tok.kind == '(') {
            depth++;
        } else if (g_lex.tok.kind == ')') {
            depth--;
            if (depth == 0)
                break;
        } else if (g_lex.tok.kind == TOK_INC || g_lex.tok.kind == TOK_DEC || g_lex.tok.kind == '=' ||
                   (g_lex.tok.kind >= TOK_ADDEQ && g_lex.tok.kind <= TOK_SHREQ)) {
            return 1;
        } else if (g_lex.tok.kind == TOK_ID) {
            /* Block locals are not in the symbol table during this lexical
             * pre-scan, so it cannot distinguish a private automatic from a
             * global, volatile, or address-taken object. Reserve on any
             * identifier and let AST metadata make the exact decision. */
            return 1;
        }
        next_token();
    }
    return 0;
}

static int function_body_may_need_inline_temps(void)
{
    LexState _ls;
    int depth;
    int result;

    if (g_lex.tok.kind != '{')
        return 0;

    _ls = lex_save();

    depth = 1;
    result = 0;
    next_token();
    while (g_lex.tok.kind != TOK_EOF && depth > 0) {
        if (g_lex.tok.kind == TOK_ID) {
            char name[64];
            struct Sym *s;

            strncpy(name, g_lex.tok.text, sizeof(name) - 1);
            name[sizeof(name) - 1] = 0;
            next_token();
            if (g_lex.tok.kind == '(') {
                s = find_global(name);
                if (inline_function_has_multiuse_param(s)) {
                    result = 1;
                    break;
                }
                if (is_inline_substitutable(s)) {
                    next_token(); /* consume '(', start of argument list */
                    if (call_args_may_need_temps()) {
                        result = 1;
                        break;
                    }
                    continue;
                }
            }
            continue;
        }
        if (g_lex.tok.kind == '{')
            depth++;
        else if (g_lex.tok.kind == '}')
            depth--;
        next_token();
    }

    lex_restore(&_ls);
    return result;
}

static void reserve_inline_temp_locals(void)
{
    int i;

    for (i = 0; i < MAX_PROTO_PARAMS; ++i) {
        char name[64];
        inline_temp_name(name, sizeof(name), i);
        add_local_alloc(name, TYPE_INT, 2);
    }
}

/* Local-array address caching: a local array's address (`&arr`, or the
 * implicit decay when it's passed/used as a pointer) is a compile-time
 * constant offset from IX for the entire life of the function, yet every
 * reference recomputes it from scratch (push ix/pop hl/ld de,N/add hl,de -
 * see emit_load_frame_addr_hl). When an array's address is materialized
 * repeatedly - e.g. passed to two calls in the same loop iteration - that's
 * pure waste: compute it once, unconditionally, right after the prologue
 * allocates locals (so it's valid before any user statement runs, sidestepping
 * any question of which control-flow path reaches which use first), and have
 * every use site just reload the cached pointer.
 *
 * Two-step design, mirroring function_body_may_need_inline_temps():
 *   1. A read-only token scan (this function) counts every identifier's bare
 *      occurrences in the function body, without knowing yet which ones are
 *      local arrays - declarations haven't been processed. For an array,
 *      every bare occurrence except `sizeof`/`&` (which this simple count
 *      doesn't try to distinguish - overcounting only costs an unneeded
 *      cache slot, never correctness) is an address materialization, so
 *      total occurrence count is a direct, if slightly conservative, proxy
 *      for "how many times will this array's address be computed". Scalars
 *      are deliberately excluded from this optimization entirely (see the
 *      declaration hook in decl_install_local): an ordinary scalar's
 *      name is read/written directly via cheap ix-relative access without
 *      ever calling emit_load_frame_addr_hl, so a bare occurrence count would
 *      be a poor proxy for "how many times is its address actually taken".
 *   2. When a local array's own declaration is later processed (in both
 *      passes over the function body - the frame-sizing scan plus the real
 *      codegen pass - the pattern already used by everything else in this
 *      file), if its name's count clears the threshold, reserve a 2-byte
 *      cache slot right there via add_local_alloc (identically in both
 *      passes, since they replay the same declarations in the same order
 *      from the same starting local_size) and record the (array offset,
 *      cache slot offset) pair in g_addr_cache_arrays so the prologue -
 *      emitted before the codegen pass re-declares anything - can still emit
 *      the eager population using the last (identical) pass's values. */
#define ADDR_CACHE_MIN_COUNT 3
#define MAX_IDENT_COUNTS 128

#define MAX_ADDR_CACHE_ARRAYS 16

struct IdentCount { char name[64]; int count; int addr_taken; int declared; };
static struct IdentCount g_ident_counts[MAX_IDENT_COUNTS];
static int g_ident_count_n;

struct AddrCacheArrayInfo { int array_offset; int cache_slot_offset; };
static struct AddrCacheArrayInfo g_addr_cache_arrays[MAX_ADDR_CACHE_ARRAYS];
static int g_addr_cache_array_count;

/* Set for the duration of the current function's two passes when its body
 * directly calls exec()/execv(). Both are hand-written RTL (DCCRTL.MAC,
 * __xmain) that computes a scratch "trampoline" region at a fixed offset (67
 * bytes) below the BDOS entry point and zero-fills it - if the calling
 * function's stack has grown deep enough to reach that region, the zero-fill
 * corrupts the caller's own live stack. This is a pre-existing fragility
 * completely independent of address-caching (confirmed empirically: adding
 * ANY unrelated 2-byte local to such a caller's frame reproduces the same
 * corruption with the optimization fully disabled) - but address-caching's
 * extra 2-byte-per-array slot is exactly the kind of frame growth that can
 * tip a marginal case over that edge, as it did for tests/texec.c. Rather
 * than fix that RTL fragility (a separate, unrelated concern), just decline
 * to grow the frame of any function that directly calls exec()/execv() at
 * all - the narrowest, safest way to avoid ever being the change that
 * triggers it. */
static int g_addr_cache_calls_exec;

static void bump_ident_count(const char *name)
{
    int i;

    for (i = 0; i < g_ident_count_n; ++i) {
        if (strcmp(g_ident_counts[i].name, name) == 0) {
            g_ident_counts[i].count++;
            return;
        }
    }
    if (g_ident_count_n < MAX_IDENT_COUNTS) {
        /* Manual bounded copy, not strncpy: name (63+NUL) is far smaller than
         * a token's text (MAX_TOK_TEXT, 512), and GCC's fortify source flags
         * that size disparity as possible truncation despite the explicit
         * terminator below. */
        size_t namelen = strlen(name);
        size_t cap = sizeof(g_ident_counts[0].name) - 1;
        if (namelen > cap) namelen = cap;
        memcpy(g_ident_counts[g_ident_count_n].name, name, namelen);
        g_ident_counts[g_ident_count_n].name[namelen] = 0;
        g_ident_counts[g_ident_count_n].count = 1;
        g_ident_counts[g_ident_count_n].addr_taken = 0;
        g_ident_counts[g_ident_count_n].declared = 0;
        g_ident_count_n++;
    }
}

/* Called immediately after bump_ident_count for an identifier reached through
 * an address-of token with only parentheses in between - i.e. its address was
 * taken somewhere in the function body. MIR object promotion and the
 * remaining AST metadata/optimization probes use this conservative
 * whole-function fact. */
static void mark_ident_addr_taken(const char *name)
{
    int i;

    for (i = 0; i < g_ident_count_n; ++i) {
        if (strcmp(g_ident_counts[i].name, name) == 0) {
            g_ident_counts[i].addr_taken = 1;
            return;
        }
    }
}


static int ident_count_for(const char *name)
{
    int i;

    for (i = 0; i < g_ident_count_n; ++i)
        if (strcmp(g_ident_counts[i].name, name) == 0)
            return g_ident_counts[i].count;
    return 0;
}

static int ident_addr_taken_for(const char *name)
{
    int i;

    for (i = 0; i < g_ident_count_n; ++i)
        if (strcmp(g_ident_counts[i].name, name) == 0)
            return g_ident_counts[i].addr_taken;
    return 0;
}

/* The identifier-count table above is full in a function with more than
 * MAX_IDENT_COUNTS distinct identifiers, and then cannot say whether a name
 * is declared (local_name_declared_in_function answers yes for every name).
 * S3p4's inline-callee binding needs the exact answer, so such a function
 * also keeps the names it declares here (the lookup answers yes for every
 * name only once this list itself overflows). */
#define MAX_DECL_OVERFLOW 4096
static char (*g_decl_overflow)[64];
static int g_decl_overflow_n;
static int g_decl_overflow_cap;
static int g_decl_overflow_full;

static void note_declared_overflow(const char *name, size_t length)
{
    char key[64];
    int i;

    if (length > sizeof(key) - 1)
        length = sizeof(key) - 1;
    memcpy(key, name, length);
    key[length] = 0;
    for (i = 0; i < g_decl_overflow_n; ++i)
        if (strcmp(g_decl_overflow[i], key) == 0)
            return;
    if (g_decl_overflow_n >= MAX_DECL_OVERFLOW) {
        g_decl_overflow_full = 1;
        return;
    }
    if (g_decl_overflow_n >= g_decl_overflow_cap) {
        int cap = g_decl_overflow_cap ? g_decl_overflow_cap * 2 : 64;
        char (*grown)[64] = realloc(g_decl_overflow, (size_t)cap * sizeof(*grown));

        if (grown == NULL) {
            g_decl_overflow_full = 1;
            return;
        }
        g_decl_overflow = grown;
        g_decl_overflow_cap = cap;
    }
    memcpy(g_decl_overflow[g_decl_overflow_n++], key, length + 1);
}

/* The per-function identifier table as the replay of a rejected statement
 * found it: its `declared` marks are read by local_name_declared_in_function
 * and must not run ahead of the pass that really declares the names. */
struct IdentCountsSave {
    struct IdentCount counts[MAX_IDENT_COUNTS];
    int n;
    int decl_overflow_n;
    int decl_overflow_full;
};

struct IdentCountsSave *ident_counts_save(void)
{
    struct IdentCountsSave *s = (struct IdentCountsSave *)malloc(sizeof(*s));

    if (s == NULL)
        fatal("out of memory");
    memcpy(s->counts, g_ident_counts, sizeof(s->counts));
    s->n = g_ident_count_n;
    s->decl_overflow_n = g_decl_overflow_n;
    s->decl_overflow_full = g_decl_overflow_full;
    return s;
}

void ident_counts_restore(struct IdentCountsSave *s)
{
    memcpy(g_ident_counts, s->counts, sizeof(s->counts));
    g_ident_count_n = s->n;
    /* The overflow list only grows, so truncating it forgets the names the
     * replay declared. */
    g_decl_overflow_n = s->decl_overflow_n;
    g_decl_overflow_full = s->decl_overflow_full;
    free(s);
}

void note_local_name_declared(const char *name)
{
    size_t length=strcspn(name,"#");
    int i;
    int found=0;
    if (length==0) return;
    for (i=0;i<g_ident_count_n;++i)
        if (strlen(g_ident_counts[i].name)==length &&
            !strncmp(g_ident_counts[i].name,name,length)) {
            g_ident_counts[i].declared=1;
            found=1;
        }
    if (!found && g_ident_count_n >= MAX_IDENT_COUNTS)
        note_declared_overflow(name, length);
}

int local_name_declared_in_function(const char *name)
{
    int i;
    if (g_ident_count_n>=MAX_IDENT_COUNTS) return 1;
    for (i=0;i<g_ident_count_n;++i)
        if (!strcmp(g_ident_counts[i].name,name)) return g_ident_counts[i].declared;
    return 0;
}

/* local_name_declared_in_function without the answer-yes-when-full rule. */
int local_name_declared_exact(const char *name)
{
    int i;

    for (i = 0; i < g_ident_count_n; ++i)
        if (!strcmp(g_ident_counts[i].name, name))
            return g_ident_counts[i].declared;
    if (g_ident_count_n < MAX_IDENT_COUNTS)
        return 0;
    if (g_decl_overflow_full)
        return 1;
    for (i = 0; i < g_decl_overflow_n; ++i)
        if (!strcmp(g_decl_overflow[i], name))
            return 1;
    return 0;
}

int local_name_address_taken_in_function(const char *name)
{
    return ident_addr_taken_for(name);
}

/* Conservative variant for range proofs: a name the bounded identifier table
 * could not record (table full) is reported as address-taken. */
int local_name_address_taken_or_unknown(const char *name)
{
    if (ident_count_for(name) == 0 && g_ident_count_n >= MAX_IDENT_COUNTS)
        return 1;
    return ident_addr_taken_for(name);
}

/* Record (or update, on a later pass) that the array at this frame offset got
 * a cache slot. Keyed on array_offset, NOT name: two distinct arrays with the
 * same name can legitimately exist in the same function in separate,
 * non-overlapping scopes (dcc's frame storage is monotonic - see
 * leave_scope() - so they get different, permanent offsets, never reused).
 * Keying on name would conflate them, silently dropping one's entry from this
 * table when the other's got recorded later - its cache slot would then never
 * be populated by the prologue while its use sites still unconditionally read
 * from it (has_addr_cache is set independently per-Sym), reading garbage.
 * Idempotent across the two passes over the same function body for the
 * SAME instance: each pass computes identical offsets for it (array_offset
 * comes from add_local_alloc's monotonic local_size counter, deterministic
 * given identical declaration order each pass), so re-finding it and
 * overwriting with the same values is harmless. */
static void record_addr_cache_array(int array_offset, int cache_slot_offset)
{
    int i;

    for (i = 0; i < g_addr_cache_array_count; ++i) {
        if (g_addr_cache_arrays[i].array_offset == array_offset) {
            g_addr_cache_arrays[i].cache_slot_offset = cache_slot_offset;
            return;
        }
    }
    if (g_addr_cache_array_count < MAX_ADDR_CACHE_ARRAYS) {
        g_addr_cache_arrays[g_addr_cache_array_count].array_offset = array_offset;
        g_addr_cache_arrays[g_addr_cache_array_count].cache_slot_offset = cache_slot_offset;
        g_addr_cache_array_count++;
    }
}

/* Give a local array a cache slot if its name's bare occurrence count (from
 * the pre-scan below) clears the threshold. Called from the ordinary local
 * array declaration path, once per pass; add_local_alloc's own local_size
 * bookkeeping keeps the reserved slot's offset identical across both
 * passes, exactly like every other per-declaration frame reservation in this
 * file. */
void maybe_reserve_addr_cache_for_array(struct Sym *s, const char *name)
{
    struct Sym *cache_slot;
    int would_be_offset;

    if (ident_count_for(name) < ADDR_CACHE_MIN_COUNT)
        return;
    /* See g_addr_cache_calls_exec's comment: a function that directly calls
     * exec()/execv() must not have its frame grown by this optimization at
     * all, regardless of how many arrays would otherwise qualify. */
    if (g_addr_cache_calls_exec)
        return;
    /* The cache slot is read/written via (ix+d) direct addressing (both in
     * the prologue's eager store and at every use site in
     * emit_load_frame_addr_hl), which the Z80 only encodes with a signed
     * 8-bit displacement, -128..127. A function with a large enough frame
     * can push this reservation past that range - confirmed by a real M80
     * "out of range" assembly failure on tarray6.c's large frame - so decline
     * the optimization entirely for this array rather than reserve a slot
     * that can never actually be addressed this way. local_size is the
     * running total BEFORE this reservation, matching what add_local_alloc
     * itself is about to compute (local_size += bytes; offset = -local_size). */
    would_be_offset = -(g_frame.local_size + 2);
    if (would_be_offset < -128)
        return;
    cache_slot = add_local_alloc("#addrcache", TYPE_INT, 2);
    s->has_addr_cache = 1;
    s->addr_cache_offset = cache_slot->offset;
    record_addr_cache_array(s->offset, cache_slot->offset);
}

/* Token-scan pre-pass (read-only, saves/restores lexer position exactly like
 * function_body_may_need_inline_temps): count every identifier's bare
 * occurrences in the function body, and reset the per-function address-cache
 * table for the upcoming two passes over this function; also sets
 * g_addr_cache_calls_exec (declared above) when the body directly calls
 * exec()/execv(). */
static void scan_function_body_ident_counts(void)
{
    LexState _ls;
    int depth;
    int address_pending;

    note_outer_use_begin_function(g_lex.tok_start_pos);
    g_ident_count_n = 0;
    g_decl_overflow_n = 0;
    g_decl_overflow_full = 0;
    g_addr_cache_array_count = 0;
    g_addr_cache_calls_exec = 0;

    if (g_lex.tok.kind != '{')
        return;

    _ls = lex_save();

    depth = 1;
    address_pending = 0;
    next_token();
    while (g_lex.tok.kind != TOK_EOF && depth > 0) {
        if (g_lex.tok.kind == TOK_ID) {
            bump_ident_count(g_lex.tok.text);
            if (address_pending)
                mark_ident_addr_taken(g_lex.tok.text);
            address_pending = 0;
            if (strcmp(g_lex.tok.text, "exec") == 0 || strcmp(g_lex.tok.text, "execv") == 0)
                g_addr_cache_calls_exec = 1;
        } else if (g_lex.tok.kind == '{') {
            depth++;
        } else if (g_lex.tok.kind == '}') {
            depth--;
        }

        if (g_lex.tok.kind == '&')
            address_pending = 1;
        else if (address_pending && g_lex.tok.kind != '(' && g_lex.tok.kind != ')')
            address_pending = 0;
        next_token();
    }

    lex_restore(&_ls);
}

void emit_needed_deferred_bodies(void)
{
    int i;

    for (i = 0; i < nglobals; ++i) {
        struct Sym *s;
        char chunk[16384];
        size_t got;

        s = &globals[i];
        if (s->deferred_body_file == NULL)
            continue;
        if (s->deferred_body_needed) {
            rewind(s->deferred_body_file);
            while ((got = fread(chunk, 1, sizeof(chunk),
                                s->deferred_body_file)) > 0)
                fwrite(chunk, 1, got, g_emit_sink.stream);
        }
        fclose(s->deferred_body_file);
        s->deferred_body_file = NULL;
    }
}

int current_void_is_empty_param_list(void)
{
    LexState _ls;
    int r;

    if (g_lex.tok.kind != TOK_VOID)
        return 0;

    _ls = lex_save();

    next_token();
    r = (g_lex.tok.kind == ')');

    lex_restore(&_ls);

    return r;
}

/* Set while the parameters of a prototype inside a function or its parameter
 * list are parsed: the types are recorded, but the parameters are not registered
 * as locals and their array bounds are not evaluated. */
int g_prototype_params_only;

/* Runtime array-parameter bounds are adjusted away from the parameter's type,
 * but in a function definition their expressions are still evaluated on
 * entry.  Keep their token positions until begin_function_mir(), where the
 * parameter symbols and MIR function are both available. */
#define MAX_PARAM_VLA_BOUNDS (MAX_PROTO_PARAMS * MAX_ARRAY_DIMS)
static LexState param_vla_bound_states[MAX_PARAM_VLA_BOUNDS];
static int param_vla_bound_count;

static int param_array_bound_has_side_effect(void)
{
    LexState saved = lex_save();
    int depth = 0;
    int side_effect = 0;
    int previous_was_id = 0;

    while (g_lex.tok.kind != TOK_EOF &&
           (g_lex.tok.kind != ']' || depth > 0)) {
        int kind = g_lex.tok.kind;
        struct Sym *symbol = kind == TOK_ID ? find_sym(g_lex.tok.text) : NULL;

        if (kind == TOK_INC || kind == TOK_DEC || kind == '=' ||
            (kind >= TOK_ADDEQ && kind <= TOK_SHREQ) ||
            (kind == '(' && previous_was_id) ||
            (symbol != NULL && symbol->is_volatile)) {
            side_effect = 1;
            break;
        }
        if (kind == '(' || kind == '[')
            depth++;
        else if ((kind == ')' || kind == ']') && depth > 0)
            depth--;
        previous_was_id = kind == TOK_ID;
        next_token();
    }
    lex_restore(&saved);
    return side_effect;
}

/* Whether the function body or the array bound at the current token may assign
 * to `name` or take its address. */
static int tokens_may_change(const char *name)
{
    LexState saved = lex_save();
    int depth = g_lex.tok.kind != '{';
    int previous = 0;
    int before = 0;
    int prefixed = 0;
    int postfix = 0;
    int named = 0;
    int changed = 0;

    do {
        int kind = g_lex.tok.kind;

        if (kind == '{' || kind == '[')
            depth++;
        else if (kind == '}' || kind == ']')
            depth--;
        /* `if (c == n) ++i;` does not change n, `(n)++;` does. */
        changed |= postfix && kind != TOK_ID && kind != '(';
        postfix = named && previous == ')' && (kind == TOK_INC || kind == TOK_DEC);
        if (named && !postfix && (kind == '=' || kind == TOK_INC || kind == TOK_DEC ||
                                  (kind >= TOK_ADDEQ && kind <= TOK_SHREQ)))
            changed = 1;
        if (kind == TOK_ID) {
            named = strcmp(g_lex.tok.text, name) == 0;
            changed |= named && prefixed;
        } else if (kind != ')')
            named = 0;
        if (kind == TOK_INC || kind == TOK_DEC)
            prefixed = 1;
        else if (kind == '&')
            prefixed = previous != TOK_ID && previous != TOK_NUM && previous != ']' &&
                       !(previous == ')' && before == TOK_NUM);
        else if (kind != '(')
            prefixed = 0;
        before = previous;
        previous = kind;
        next_token();
    } while (!changed && depth > 0 && g_lex.tok.kind != TOK_EOF);
    lex_restore(&saved);
    return changed;
}

static int row_length_may_change(const char *name)
{
    LexState body = lex_save();
    int changed = tokens_may_change(name);
    int i;

    for (i = 0; i < param_vla_bound_count && !changed; ++i) {
        lex_restore(&param_vla_bound_states[i]);
        changed = tokens_may_change(name);
    }
    lex_restore(&body);
    return changed;
}

/* A parameter `p[][n]` has rows of the length n had at entry. A function that
 * may change n keeps that value in a local. */
static void reserve_row_length_copies(void)
{
    const int count = g_frame.nlocals;
    int i;

    for (i = 0; i < count; ++i) {
        char name[sizeof(locals[i].runtime_stride_name) + sizeof(ROW_LENGTH_COPY)];
        const struct Sym *length;

        if (locals[i].runtime_stride_name[0] == 0)
            continue;
        length = find_local(locals[i].runtime_stride_name);
        if (length == NULL || !row_length_may_change(length->name))
            continue;
        snprintf(name, sizeof(name), ROW_LENGTH_COPY "%d.%d", (int)(length - locals),
                 locals[i].row_bound_count);
        if (find_local(name) == NULL)
            add_local_alloc(name, length->type, type_size(length->type));
        strcpy(locals[i].runtime_stride_name, name);
    }
}

/* The copies of which the value is that after `bounds` bounds. */
static void capture_row_length_copies(int bounds)
{
    int i;

    for (i = 0; i < g_frame.nlocals; ++i) {
        int length;
        int after;

        if (sscanf(locals[i].name, ROW_LENGTH_COPY "%d.%d", &length, &after) == 2 &&
            after == bounds)
            ast_capture_copy(&locals[i], &locals[length]);
    }
}

static void capture_param_vla_bound_expressions(void)
{
    LexState body;
    int i;

    capture_row_length_copies(0);
    if (param_vla_bound_count <= 0)
        return;
    body = lex_save();
    for (i = 0; i < param_vla_bound_count; ++i) {
        if (i > 0)
            capture_row_length_copies(i);
        lex_restore(&param_vla_bound_states[i]);
        ast_capture_discarded_expr();
    }
    lex_restore(&body);
    capture_row_length_copies(param_vla_bound_count);
}

void skip_prototype_array_suffixes(int *ptype)
{
    int dims[MAX_ARRAY_DIMS];
    int ndims = 0;
    int i, n, inner, elem_bytes;
    int orig_type = *ptype;
    int rt_count = 0;     /* runtime inner (ndims>0) dimensions seen */
    int rt_dim = -1;      /* dimension index of the first such */
    int rt_simple = 0;    /* first such dimension is a lone identifier `[name]` */
    char rt_name[64];

    rt_name[0] = 0;

    if (g_lex.tok.kind != '[') return;

    /* Reset: we're taking over array suffix parsing from scratch. */
    g_ptr_array_dim_count = 0;
    g_ptr_array_elem_size = 0;
    g_ptr_array_runtime_stride_name[0] = 0;
    memset(g_ptr_array_dims, 0, sizeof(g_ptr_array_dims));

    while (accept('[')) {
        skip_parameter_array_qualifiers();

        if (g_lex.tok.kind == ']') {
            n = 0;
            next_token();
        } else if (g_lex.tok.kind == '*') {
            /* C99 `[*]` unspecified-size VLA marker in a prototype; it decays
             * to a pointer exactly like `[]`. */
            next_token();
            expect(']');
            n = 0;
        } else if (array_dim_has_runtime_identifier()) {
            /* C99 variable-length-array parameter: `T p[n]` (with `n` another
             * parameter or any run-time expression) is equivalent to `T *p`.
             * The bound merely documents the length, so consume the dimension
             * expression and let the array decay to a pointer just like `[]`.
             * An inner (ndims>0) runtime dimension additionally implies a
             * run-time row stride; note it here so the representable
             * `T p[x][col]` shape (single inner bound, a lone identifier) can
             * be lowered, while any other runtime inner shape is rejected
             * below rather than silently miscompiled. */
            if (!g_prototype_params_only && param_array_bound_has_side_effect()) {
                if (param_vla_bound_count >= MAX_PARAM_VLA_BOUNDS)
                    fatal("too many array bounds with side effects in the parameters");
                param_vla_bound_states[param_vla_bound_count++] = lex_save();
            }
            if (ndims > 0) {
                rt_count++;
                if (rt_dim < 0) {
                    rt_dim = ndims;
                    if (g_lex.tok.kind == TOK_ID) {
                        long s_pos = g_lex.posi;
                        long s_ts = g_lex.tok_start_pos;
                        int s_ln = g_lex.line_no;
                        int s_tl = g_lex.tok_line;
                        struct Token s_tk = g_lex.tok;
                        strncpy(rt_name, g_lex.tok.text, sizeof(rt_name) - 1);
                        rt_name[sizeof(rt_name) - 1] = 0;
                        next_token();
                        rt_simple = (g_lex.tok.kind == ']');
                        g_lex.posi = s_pos;
                        g_lex.tok_start_pos = s_ts;
                        g_lex.line_no = s_ln;
                        g_lex.tok_line = s_tl;
                        g_lex.tok = s_tk;
                    }
                }
            }
            skip_array_dim_to_close();
            n = 0;
        } else {
            n = parse_typed_array_bound_expr();
            expect(']');
        }
        if (n < 0) n = 0;
        if (ndims < MAX_ARRAY_DIMS) dims[ndims] = n;
        ndims++;
    }

    if (ndims == 0) return;

    /* A single runtime inner dimension that is a lone identifier and the only
     * inner dimension (`T p[x][col]`) is representable as a pointer to a
     * runtime-width row: keep its bound name for row-stride indexing.  Any
     * other runtime inner shape - an expression bound (`[col+1]`, `[2*n]`), a
     * three-or-more-dimensional array, or a runtime dimension followed by
     * further dimensions - cannot be described by one stride symbol, so reject
     * it rather than emit wrong element addresses. */
    if (rt_count > 0) {
        if (rt_count == 1 && rt_simple && ndims == 2 && rt_dim == 1 &&
            g_typedef_array_dim_count == 0) {
            strncpy(g_ptr_array_runtime_stride_name, rt_name,
                    sizeof(g_ptr_array_runtime_stride_name) - 1);
            g_ptr_array_runtime_stride_name[sizeof(g_ptr_array_runtime_stride_name) - 1] = 0;
        } else {
            error_here("variable inner dimensions in variable-length arrays are not supported; use malloc and an explicit pointer");
        }
    }

    /* Any array parameter decays to a single pointer to its element group.
     * int a[]      -> int *a  (dim_count = 0, no inner dims)
     * int a[N][M]  -> int (*a)[M], stride = M*sizeof(int)
     *                 (dim_count = 1, dims = {M}, elem_size = M*sizeof(int))
     */
    ptype[0] = type_add_ptr(orig_type);

    if (ndims <= 1) return;

    elem_bytes = type_size(orig_type);
    if (elem_bytes <= 0) elem_bytes = 2;

    inner = 1;
    for (i = 1; i < ndims; ++i) {
        if (dims[i] <= 0) { inner = 0; break; }
        inner *= dims[i];
    }

    g_ptr_array_dim_count = ndims - 1;
    g_ptr_array_elem_size = (inner > 0) ? inner * elem_bytes : elem_bytes;
    for (i = 0; i < ndims - 1 && i < MAX_ARRAY_DIMS; ++i)
        g_ptr_array_dims[i] = dims[i + 1];
}

void clear_parsed_prototype(void)
{
    int i;
    g_proto_has = 0;
    g_proto_nargs = 0;
    g_proto_variadic = 0;
    for (i = 0; i < MAX_PROTO_PARAMS; ++i)
        g_proto_types[i] = 0;
}

/* __fastcall eligibility: up to 3 parameters, each a char/short/int/pointer
 * (nothing that needs more than one 16-bit register pair or a hidden
 * pointer - long, float, struct/union by value), no varargs, no struct
 * return, and a real prototype (rules out K&R old-style parameter lists,
 * which never populate proto_types). Call after copy_parsed_prototype_to_sym
 * so proto_nargs/proto_types/proto_variadic are current. See gen_fastcall_
 * user_call in dcc_ast_capture.c for the matching HL/DE/BC codegen. */
void validate_fastcall_prototype(struct Sym *s)
{
    int i;

    if (!s->is_fastcall)
        return;
    if (!s->has_proto)
        error_here("__fastcall function must have a prototyped parameter list");
    if (s->proto_variadic)
        error_here("__fastcall function cannot be variadic");
    if (s->proto_nargs > 3)
        error_here("__fastcall function may have at most 3 parameters");
    for (i = 0; i < s->proto_nargs; ++i) {
        int t = s->proto_types[i];
        if (type_is_struct_object(t) || type_is_long(t) || type_is_float(t) ||
            type_size(t) > 2)
            error_here("__fastcall parameter must be char, short, int, or a pointer");
    }
    if (type_is_struct_object(s->type))
        error_here("__fastcall function cannot return a struct or union");
}

void copy_parsed_prototype_to_sym(struct Sym *s)
{
    int i;
    if (!s) return;
    s->has_proto = g_proto_has;
    s->proto_nargs = g_proto_nargs;
    s->proto_variadic = g_proto_variadic;
    for (i = 0; i < MAX_PROTO_PARAMS; ++i)
        s->proto_types[i] = g_proto_types[i];
}

void funcptr_prototype_snapshot_capture(struct FuncptrProtoSnapshot *snap)
{
    snap->direct_return_type = g_funcptr_return_type;
    snap->direct_result_prototype = g_funcptr_result_prototype;
    snap->direct_has_proto = g_funcptr_has_proto;
    snap->direct_nargs = g_funcptr_proto_nargs;
    snap->direct_variadic = g_funcptr_proto_variadic;
    memcpy(snap->direct_types, g_funcptr_proto_types, sizeof(snap->direct_types));
    snap->typedef_has_proto = g_typedef_has_proto;
    snap->typedef_return_type = g_typedef_funcptr_return_type;
    snap->typedef_result_prototype = g_typedef_funcptr_result_prototype;
    snap->typedef_nargs = g_typedef_proto_nargs;
    snap->typedef_variadic = g_typedef_proto_variadic;
    memcpy(snap->typedef_types, g_typedef_proto_types, sizeof(snap->typedef_types));
}

static void funcptr_direct_prototype_restore(const struct FuncptrProtoSnapshot *snap)
{
    g_funcptr_return_type = snap->direct_return_type;
    g_funcptr_result_prototype = snap->direct_result_prototype;
    g_funcptr_has_proto = snap->direct_has_proto;
    g_funcptr_proto_nargs = snap->direct_nargs;
    g_funcptr_proto_variadic = snap->direct_variadic;
    memcpy(g_funcptr_proto_types, snap->direct_types, sizeof(g_funcptr_proto_types));
}

void copy_funcptr_prototype_snapshot_to_sym(struct Sym *s, int direct_declarator,
                                            const struct FuncptrProtoSnapshot *snap)
{
    int i;

    if (s == NULL || type_ptr_depth(s->type) <= 0)
        return;
    s->is_funcptr = direct_declarator || snap->typedef_has_proto ||
        snap->typedef_return_type != 0;
    /* `Fn (*p)` and `Fn (*p)[2]` have no parameter list of their own. */
    if (direct_declarator &&
        (snap->direct_return_type != 0 || snap->typedef_return_type == 0)) {
        s->funcptr_return_type = snap->direct_return_type;
        s->funcptr_result_prototype = snap->direct_result_prototype;
        s->has_proto = snap->direct_has_proto;
        s->proto_nargs = snap->direct_nargs;
        s->proto_variadic = snap->direct_variadic;
        for (i = 0; i < MAX_PROTO_PARAMS; ++i)
            s->proto_types[i] = snap->direct_types[i];
    } else if (snap->typedef_has_proto || snap->typedef_return_type != 0) {
        s->funcptr_return_type = snap->typedef_return_type;
        s->funcptr_result_prototype = snap->typedef_result_prototype;
        s->has_proto = snap->typedef_has_proto;
        s->proto_nargs = snap->typedef_nargs;
        s->proto_variadic = snap->typedef_variadic;
        for (i = 0; i < MAX_PROTO_PARAMS; ++i)
            s->proto_types[i] = snap->typedef_types[i];
    }
}

void copy_funcptr_prototype_to_sym(struct Sym *s, int direct_declarator)
{
    struct FuncptrProtoSnapshot snap;

    funcptr_prototype_snapshot_capture(&snap);
    copy_funcptr_prototype_snapshot_to_sym(s, direct_declarator, &snap);
}

struct Sym *capture_funcptr_prototype(int type, int direct_declarator)
{
    static struct AstArena prototype_arena;
    static int initialized;
    struct Sym *prototype;

    if (type_ptr_depth(type) == 0 ||
        ((!direct_declarator || g_funcptr_return_type == 0) &&
         g_typedef_funcptr_return_type == 0))
        return NULL;
    if (!initialized) {
        ast_arena_init(&prototype_arena);
        initialized = 1;
    }
    prototype = (struct Sym *)ast_arena_alloc(&prototype_arena, sizeof(*prototype));
    memset(prototype, 0, sizeof(*prototype));
    prototype->type = type;
    prototype->pointee_volatile_mask = g_decl.pointee_volatile_mask |
        (unsigned int)(g_decl.pointee_is_volatile != 0);
    copy_funcptr_prototype_to_sym(prototype, direct_declarator);
    return prototype;
}

void remember_proto_param_type(int type)
{
    g_proto_has = 1;
    if (g_proto_nargs < MAX_PROTO_PARAMS)
        g_proto_types[g_proto_nargs] = type;
    g_proto_nargs++;
}

/* Apply array-to-pointer and function-to-pointer parameter adjustment in
 * both ordinary prototypes and nested function-pointer prototypes. */
/* adjust_parameter_declarator() for a base type that may name an array: leaves
 * the row that the parameter points to in g_ptr_array_*. */
int adjust_typedef_parameter(const TypedefParseState *base, int *type, int *direct_funcptr)
{
    int base_depth = type_ptr_depth(base->base_type);
    int is_function = *direct_funcptr && g_funcptr_return_type != 0;
    /* What the typedef's array is the element of: `A z[2]`, `A (*p)[2]`. */
    int of_array = type_ptr_depth(*type) - (*direct_funcptr != 0) == base_depth;
    int depth = type_ptr_depth(*type);
    int skip = 0;
    int result = adjust_parameter_declarator(type, direct_funcptr);
    int i;

    if (base->array_dim_count <= 0 || is_function || g_typedef_is_func)
        return result;
    if (type_ptr_depth(*type) == base_depth && depth == base_depth) {
        *type = type_add_ptr(*type);
        skip = 1;
    } else if (type_ptr_depth(*type) != base_depth + 1 || (g_ptr_array_dim_count > 0 && !of_array)) {
        return result;
    }
    if (skip) {
        /* `A z`: a pointer to the array's first element. */
        for (i = 1; i < base->array_dim_count; ++i)
            g_ptr_array_dims[g_ptr_array_dim_count++] = base->array_dims[i];
        if (g_ptr_array_dim_count > 0)
            g_ptr_array_elem_size = row_bytes(base->base_type, g_ptr_array_dims, g_ptr_array_dim_count);
    } else {
        append_typedef_row(base);
    }
    return result;
}

int adjust_parameter_declarator(int *type, int *direct_funcptr)
{
    if (*direct_funcptr && g_funcptr_decl_is_array)
        *type = type_add_ptr(*type);
    if (!*direct_funcptr && g_lex.tok.kind == '(') {
        LexState saved = lex_save();
        next_token();
        /* int ([4]) groups the array declarator, without a parameter name. */
        if (g_lex.tok.kind == '[') {
            skip_prototype_array_suffixes(type);
            expect(')');
            return 0;
        }
        lex_restore(&saved);
    }
    skip_prototype_array_suffixes(type);
    if (*direct_funcptr)
        return 0;
    if (accept('(')) {
        struct Sym *result = capture_funcptr_prototype(*type, 0);
        parse_funcptr_prototype_suffix();
        g_funcptr_return_type = *type;
        g_funcptr_result_prototype = result;
        *type = type_add_ptr(*type);
        *direct_funcptr = 1;
        return 1;
    }
    if (g_typedef_is_func && *type == g_typedef_base_type) {
        *type = type_add_ptr(*type);
        return 1;
    }
    return 0;
}

int old_style_param_list_starts(void)
{
    LexState _ls;
    int r;

    if (g_lex.tok.kind != TOK_ID || find_typedef(g_lex.tok.text) >= 0)
        return 0;

    _ls = lex_save();

    r = 1;
    for (;;) {
        if (g_lex.tok.kind != TOK_ID || find_typedef(g_lex.tok.text) >= 0) {
            r = 0;
            break;
        }
        next_token();
        if (g_lex.tok.kind == ')')
            break;
        if (g_lex.tok.kind != ',') {
            r = 0;
            break;
        }
        next_token();
    }

    lex_restore(&_ls);
    return r;
}

/* Byte offset of the first parameter from IX. IX points at the saved caller
 * IX, so the return address sits at +2 and the first argument at +4; a
 * struct-returning function has a hidden result pointer ahead of them, making
 * it +6. */
static int frame_first_param_offset(void)
{
    return ((parse_function_return_type & TYPE_STRUCT) &&
            type_ptr_depth(parse_function_return_type) == 0) ? 6 : 4;
}

static void recompute_param_offsets(void)
{
    int i;
    int off;
    int sz;

    off = frame_first_param_offset();

    for (i = 0; i < g_frame.nlocals; ++i) {
        if (locals[i].storage != SC_PARAM)
            continue;
        sz = type_size(locals[i].type);
        if (sz < 2) sz = 2;
        locals[i].offset = off;
        locals[i].size = sz;
        off += sz;
    }
    g_frame.param_offset = off;
}

void typedef_parse_save(TypedefParseState *t)
{
    t->array_len = g_typedef_array_len;
    t->array_dim_count = g_typedef_array_dim_count;
    memcpy(t->array_dims, g_typedef_array_dims, sizeof(t->array_dims));
    t->base_type = g_typedef_base_type;
    t->is_func = g_typedef_is_func;
    t->has_proto = g_typedef_has_proto;
    t->funcptr_return_type = g_typedef_funcptr_return_type;
    t->funcptr_result_prototype = g_typedef_funcptr_result_prototype;
    t->proto_nargs = g_typedef_proto_nargs;
    t->proto_variadic = g_typedef_proto_variadic;
    memcpy(t->proto_types, g_typedef_proto_types, sizeof(t->proto_types));
}

void typedef_parse_restore(const TypedefParseState *t)
{
    g_typedef_array_len = t->array_len;
    g_typedef_array_dim_count = t->array_dim_count;
    memcpy(g_typedef_array_dims, t->array_dims, sizeof(t->array_dims));
    g_typedef_base_type = t->base_type;
    g_typedef_is_func = t->is_func;
    g_typedef_has_proto = t->has_proto;
    g_typedef_funcptr_return_type = t->funcptr_return_type;
    g_typedef_funcptr_result_prototype = t->funcptr_result_prototype;
    g_typedef_proto_nargs = t->proto_nargs;
    g_typedef_proto_variadic = t->proto_variadic;
    memcpy(g_typedef_proto_types, t->proto_types, sizeof(t->proto_types));
}

/* What the declarator parser has collected so far. */
void declarator_parse_save(DeclaratorParseState *s)
{
    s->ptr_array_dim_count = g_ptr_array_dim_count;
    memcpy(s->ptr_array_dims, g_ptr_array_dims, sizeof(s->ptr_array_dims));
    s->ptr_array_elem_size = g_ptr_array_elem_size;
    memcpy(s->ptr_array_runtime_stride_name, g_ptr_array_runtime_stride_name,
           sizeof(s->ptr_array_runtime_stride_name));
    funcptr_prototype_snapshot_capture(&s->funcptr_proto);
    typedef_parse_save(&s->typedef_state);
    s->current_field_array_elem_size = current_field_array_elem_size;
    s->last_array_dim_count = g_last_array_dim_count;
    memcpy(s->last_array_dims, g_last_array_dims, sizeof(s->last_array_dims));
    s->funcptr_decl_array_len = g_funcptr_decl_array_len;
    s->funcptr_decl_is_array = g_funcptr_decl_is_array;
    s->funcptr_is_funcret_decl = g_funcptr_is_funcret_decl;
}

void declarator_parse_restore(const DeclaratorParseState *s)
{
    g_ptr_array_dim_count = s->ptr_array_dim_count;
    memcpy(g_ptr_array_dims, s->ptr_array_dims, sizeof(g_ptr_array_dims));
    g_ptr_array_elem_size = s->ptr_array_elem_size;
    memcpy(g_ptr_array_runtime_stride_name, s->ptr_array_runtime_stride_name,
           sizeof(g_ptr_array_runtime_stride_name));
    funcptr_direct_prototype_restore(&s->funcptr_proto);
    typedef_parse_restore(&s->typedef_state);
    current_field_array_elem_size = s->current_field_array_elem_size;
    g_last_array_dim_count = s->last_array_dim_count;
    memcpy(g_last_array_dims, s->last_array_dims, sizeof(g_last_array_dims));
    g_funcptr_decl_array_len = s->funcptr_decl_array_len;
    g_funcptr_decl_is_array = s->funcptr_decl_is_array;
    g_funcptr_is_funcret_decl = s->funcptr_is_funcret_decl;
}

void parse_old_style_param_id_list(void)
{
    char name[64];

    for (;;) {
        long name_pos;

        if (g_lex.tok.kind != TOK_ID) {
            error_here("parameter name expected");
            break;
        }
        name_pos = g_lex.tok_start_pos;
        strncpy(name, g_lex.tok.text, sizeof(name) - 1);
        name[sizeof(name) - 1] = 0;
        next_token();
        if (!g_prototype_params_only) {
            struct Sym *kp = add_param_alloc(name, TYPE_INT);

            kp->s3p1_pos = name_pos;
            s3p1_param(name, TYPE_INT, 1, name_pos);
        }
        if (!accept(','))
            break;
    }
}

/* Gives a parameter the rows its declarator left, and clears them. */
static void set_parameter_rows(struct Sym *ps, int ctype)
{
    ct_settle_row(ctype);
    if (ps != NULL && ct_is_kept(ctype))
        ps->ctype = ctype;
    if (ps != NULL && g_ptr_array_dim_count > 0) {
        int i;

        ps->elem_size = g_ptr_array_elem_size;
        ps->dim_count = g_ptr_array_dim_count;
        for (i = 0; i < MAX_ARRAY_DIMS; ++i)
            ps->dims[i] = i < g_ptr_array_dim_count ? g_ptr_array_dims[i] : 0;
        ps->row_bound_count = param_vla_bound_count;
        snprintf(ps->runtime_stride_name, sizeof(ps->runtime_stride_name), "%s",
                 g_ptr_array_runtime_stride_name);
    }
    g_ptr_array_dim_count = 0;
    g_ptr_array_elem_size = 0;
    g_ptr_array_runtime_stride_name[0] = 0;
}

/* adjust_typedef_parameter() for a parameter with a symbol: what an array
 * parameter says of its elements, it says of what the pointer points to. */
static int adjust_symbol_parameter(const TypedefParseState *base, int *type, int *direct_funcptr)
{
    int depth = type_ptr_depth(*type);
    int is_function = adjust_typedef_parameter(base, type, direct_funcptr);

    if (!is_function && !*direct_funcptr && type_ptr_depth(*type) == depth + 1)
        advance_pointer_qualifiers();
    return is_function;
}

void parse_old_style_param_declarations(void)
{
    int base;
    int base_ctype;
    int ctype;
    TypedefParseState base_typedef;
    TypedefParseState param_typedef;
    int base_is_register;
    int base_is_volatile;
    int base_pointee_is_volatile;
    unsigned int base_volatile_mask;
    int type;
    int direct_funcptr;
    char name[64];
    struct Sym *s;

    while (g_lex.tok.kind != TOK_EOF && g_lex.tok.kind != '{' && starts_type()) {
        base = parse_base_type();
        base_ctype = g_base_ctype;
        typedef_parse_save(&base_typedef);
        base_is_register = g_decl.is_register;
        base_is_volatile = g_decl.is_volatile;
        base_pointee_is_volatile = g_decl.pointee_is_volatile;
        base_volatile_mask = g_decl.pointee_volatile_mask;

        for (;;) {
            type = base;
            direct_funcptr = 0;
            g_decl.is_volatile = base_is_volatile;
            g_decl.pointee_is_volatile = base_pointee_is_volatile;
            g_decl.pointee_volatile_mask = base_volatile_mask;
            typedef_parse_restore(&base_typedef);
            ctype = ct_declarator_if_needed(base_ctype);
            ct_hide_typedef_array(base_ctype, ctype);
            ctype = ct_parameter(ctype);
            typedef_parse_save(&param_typedef);
            while (accept('*')) {
                advance_pointer_qualifiers();
                type = type_add_ptr(type);
            }

            if (parse_funcptr_declarator(&type, name, sizeof(name))) {
                direct_funcptr = 1;
            } else if (g_lex.tok.kind != TOK_ID) {
                error_here("parameter declaration name expected");
                while (g_lex.tok.kind != ';' && g_lex.tok.kind != TOK_EOF && g_lex.tok.kind != '{')
                    next_token();
                break;
            } else {
                strncpy(name, g_lex.tok.text, sizeof(name) - 1);
                name[sizeof(name) - 1] = 0;
                next_token();
            }

            adjust_symbol_parameter(&param_typedef, &type, &direct_funcptr);

            s = find_local(name);
            if (!s || s->storage != SC_PARAM) {
                error_here("old-style parameter declaration does not match parameter list");
            } else {
                s->type = type;
                s3p1_kr_type(name, type);
                s->is_register = base_is_register;
                s->is_volatile = g_decl.is_volatile;
                s->pointee_is_volatile = g_decl.pointee_is_volatile;
                s->pointee_volatile_mask = g_decl.pointee_volatile_mask;
                copy_funcptr_prototype_to_sym(s, direct_funcptr);
                set_parameter_rows(s, ctype);
            }

            if (!accept(','))
                break;
        }

        expect(';');
    }

    recompute_param_offsets();
}

void parse_param_list(void)
{
    int type;
    int ctype;
    int base_ctype;
    int direct_funcptr;
    char name[64];
    int unnamed_id;
    TypedefParseState param_typedef;
    int bank_base_const;
    int bank_function_parameter;
    long param_pos = 0;

    if (!g_prototype_params_only) {
        g_frame.nlocals = 0;
        g_frame.local_size = 0;
        g_frame.param_offset = frame_first_param_offset();
        param_vla_bound_count = 0;
    }
    clear_parsed_prototype();

    if (current_void_is_empty_param_list()) {
        g_proto_has = 1;
        next_token();
        return;
    }

    /* Empty parentheses in C89 mean old-style/no prototype. */
    if (g_lex.tok.kind == ')') return;

    if (old_style_param_list_starts()) {
        parse_old_style_param_id_list();
        return;
    }

    for (;;) {
        if (g_lex.tok.kind == TOK_ELLIPSIS) {
            g_proto_has = 1;
            g_proto_variadic = 1;
            next_token();
            break;
        }

        type = parse_type();
        for (base_ctype = g_base_ctype; ct_kind(base_ctype) == CT_POINTER; )
            base_ctype = ct_target(base_ctype);    /* parse_type() has read them */
        ctype = ct_declarator_if_needed(ct_base(type));
        ct_hide_typedef_array(base_ctype, ctype);
        ctype = ct_parameter(ctype);
        bank_base_const = g_decl.is_const || g_decl.bank_typedef_const;
        bank_function_parameter = 0;
        direct_funcptr = 0;
        typedef_parse_save(&param_typedef);
        unnamed_id = 0;

        while (accept('*')) {
            advance_pointer_qualifiers();
            type = type_add_ptr(type);
        }
        skip_type_qualifiers();

        if (parse_funcptr_declarator(&type, name, sizeof(name))) {
            direct_funcptr = 1;
            param_pos = g_s3p1_name_pos;
        } else if (parse_abstract_funcptr_declarator(&type)) {
            direct_funcptr = g_funcptr_return_type != 0;
            sprintf(name, "__p%d", g_frame.param_offset);
            unnamed_id = 1;
            param_pos = g_lex.tok_start_pos;
        } else if (g_lex.tok.kind == TOK_ID) {
            param_pos = g_lex.tok_start_pos;
            strncpy(name, g_lex.tok.text, sizeof(name) - 1);
            name[sizeof(name) - 1] = 0;
            next_token();
        } else {
            /* Prototype declarations may omit parameter names:
             *     int f(int, char *);
             * Give such parameters private dummy names so function
             * definitions using named parameters continue to work exactly
             * as before, while header prototypes are accepted. */
            param_pos = g_lex.tok_start_pos;
            sprintf(name, "__p%d", g_frame.param_offset);
            unnamed_id = 1;
        }

        /* Parameter arrays decay to pointers.  This makes both named and
         * unnamed forms work:
         *     char *argv[]
         *     char *[]
         */
        bank_function_parameter = adjust_symbol_parameter(&param_typedef, &type, &direct_funcptr);

        remember_proto_param_type(type);
        {
            struct Sym *ps = NULL;
            if (!g_prototype_params_only) {
                add_param_alloc(name, type);
                ps = find_local(name);
                if (ps != NULL)
                    ps->s3p1_pos = param_pos;
                s3p1_param(name, type, 0, param_pos);
            }
            if (ps != NULL) {
                ps->bank_pointee_const = bank_base_const;
                ps->bank_function_parameter = bank_function_parameter;
                ps->is_register = g_decl.is_register;
                ps->is_volatile = g_decl.is_volatile;
                ps->pointee_is_volatile = g_decl.pointee_is_volatile;
                ps->pointee_volatile_mask = g_decl.pointee_volatile_mask;
            }
            copy_funcptr_prototype_to_sym(ps, direct_funcptr);
            set_parameter_rows(ps, ctype);
            if (ps != NULL && ct_audit_enabled())
                ct_audit("parameter", name, ctype, type, ps->dims, ps->dim_count);
        }
        (void)unnamed_id;

        if (!accept(',')) break;
    }
}

static char current_debug_function[66];
static char current_debug_function_source_name[64];
static int debug_types_emitted;

static void emit_debug_dims(const int *dims, int count)
{
    int i;
    fputc('"', g_emit_sink.stream);
    for (i = 0; i < count; ++i)
        fprintf(g_emit_sink.stream, "%s%d", i ? "," : "", dims[i]);
    fputc('"', g_emit_sink.stream);
}

void emit_debug_types_once(void)
{
    int i;
    if (!DEBUG_METADATA_ENABLED || scan_mode || debug_types_emitted)
        return;
    debug_types_emitted = 1;
    for (i = 0; i < nstruct_defs; ++i)
        fprintf(g_emit_sink.stream, ";@dcc-struct %d %d %d \"%s\"\n", i + 1,
                struct_defs[i].size, struct_defs[i].is_union,
                struct_defs[i].name);
    for (i = 0; i < nfield_defs; ++i) {
        struct FieldDef *f = &field_defs[i];
        if (f->is_promoted)
            continue;
        fprintf(g_emit_sink.stream, ";@dcc-field %d \"%s\" %d %d %d %d %d %d %d ",
                f->parent_struct_id, f->name, f->type, f->offset, f->size,
                f->is_array, f->elem_size, f->bit_width, f->bit_shift);
        emit_debug_dims(f->dims, f->dim_count);
        fputc('\n', g_emit_sink.stream);
    }
}

void emit_debug_global(struct Sym *s)
{
    if (!DEBUG_METADATA_ENABLED || scan_mode || s == NULL || s->storage == SC_FUNC ||
        s->storage == SC_EXTERN || s->name[0] == '#')
        return;
    emit_debug_types_once();
    fprintf(g_emit_sink.stream, ";@dcc-global \"%s\" \"%s\" %d %d %d %d %d %d ",
            asm_name_for(sym_asm_name(s)), s->name, s->type, s->size,
            s->is_array, s->is_vla, s->elem_size, s->is_funcptr);
    emit_debug_dims(s->dims, s->dim_count);
    fputc('\n', g_emit_sink.stream);
}

void emit_debug_variable(struct Sym *s)
{
    char variable_name[64];
    if (!DEBUG_METADATA_ENABLED || scan_mode || current_debug_function[0] == 0 || s == NULL ||
        (s->storage != SC_LOCAL && s->storage != SC_PARAM) ||
        s->name[0] == '#' || (s->is_const_value && !opt_debug_lines))
        return;
    if (mir_capture_debug_variable(current_debug_function, s, 0))
        return;
    debug_symbol_name(s, variable_name, sizeof(variable_name));
    fprintf(g_emit_sink.stream, ";@dcc-var \"%s\" \"%s\" %d %d %d %d %d %d %d %d ",
            current_debug_function, variable_name, s->type, s->storage,
            s->offset, s->size, s->is_array, s->is_vla, s->elem_size,
            s->is_funcptr);
    emit_debug_dims(s->dims, s->dim_count);
    fputc('\n', g_emit_sink.stream);
}

void emit_debug_variable_end(struct Sym *s)
{
    char variable_name[64];
    if (!DEBUG_METADATA_ENABLED || scan_mode || current_debug_function[0] == 0 || s == NULL ||
        (s->storage != SC_LOCAL && s->storage != SC_PARAM) ||
        s->name[0] == '#' || (s->is_const_value && !opt_debug_lines))
        return;
    if (mir_capture_debug_variable(current_debug_function, s, 1))
        return;
    debug_symbol_name(s, variable_name, sizeof(variable_name));
    fprintf(g_emit_sink.stream, ";@dcc-var-end \"%s\" \"%s\" %d\n",
            current_debug_function, variable_name, s->offset);
}

/* Set while beginning a main() that takes no parameters: start: enters it
 * directly through a second public label, __mrun. */
static int g_mrun_is_main;

void begin_function_mir(const char *name, int local_bytes)
{
    struct Sym *s;
    const char *aname;
    int function_type;
    int i;

    flush_pending_asm();

    s = find_global(name);
    function_type = current_return_type != 0
        ? current_return_type : s != NULL ? s->type : TYPE_INT;
    aname = asm_name_for(name);
    emit_debug_types_once();
    strncpy(current_debug_function, aname, sizeof(current_debug_function) - 1);
    current_debug_function[sizeof(current_debug_function) - 1] = 0;
    strncpy(current_debug_function_source_name, name, sizeof(current_debug_function_source_name) - 1);
    current_debug_function_source_name[sizeof(current_debug_function_source_name) - 1] = 0;

    if (!scan_mode)
        fprintf(g_emit_sink.stream, ";@dcc.lto begin %s\n", aname);
    if (DEBUG_METADATA_ENABLED && !scan_mode)
        fprintf(g_emit_sink.stream, ";@dcc-func-begin \"%s\" \"%s\"\n",
                current_debug_function, current_debug_function_source_name);

    if (!s || !s->is_static) {
        asm_name_check_public_collision(name);
        fprintf(g_emit_sink.stream, "\n\tpublic %s\n", aname);
    } else {
        /* File-scope static functions are mangled to avoid M80/L80 short-name
         * collisions.  Emit the original C spelling beside the generated label
         * so .mac listings remain readable during debugging. */
        fprintf(g_emit_sink.stream, "\n; static function %s\n", name);
    }

    if (g_mrun_is_main)
        fprintf(g_emit_sink.stream, "\tpublic __mrun\n__mrun:\n");
    fprintf(g_emit_sink.stream, "%s:\n", aname);
    mir_begin_function(
        name, aname, g_emit_sink.purpose, current_function_has_vla, local_bytes,
        strcmp(name, "main") == 0 &&
            (function_type & 15) == TYPE_INT &&
            type_ptr_depth(function_type) == 0);
    capture_param_vla_bound_expressions();
    for (i = 0; i < g_frame.nlocals; ++i)
        if (locals[i].storage == SC_PARAM)
            emit_debug_variable(&locals[i]);
}

void finish_function_mir(int implicit_zero_return)
{
    (void)implicit_zero_return;
    if (opt_debug_lines) {
        mir_end_function();
        if (!scan_mode) {
            ast_bind_function_end();
            bind_stats_flush(current_debug_function_source_name);
        }
        if (!scan_mode && g_func_close_line > 0)
            ast_record_debug_location(g_func_close_file, g_func_close_line);
        g_func_close_line = 0;
        if (!scan_mode && current_debug_function[0])
            fprintf(g_emit_sink.stream, ";@dcc-func-end \"%s\" \"%s\"\n",
                    current_debug_function, current_debug_function_source_name);
        if (!scan_mode && current_debug_function[0])
            fprintf(g_emit_sink.stream, ";@dcc.lto end %s\n",
                    current_debug_function);
        current_debug_function[0] = 0;
        current_debug_function_source_name[0] = 0;
        flush_pending_asm();
        return;
    }
    /* Map the shared return label to the function's closing brace when the
     * body always exits, so an early `return` that jumps here shows the
     * closing brace instead of inheriting the previous statement's line. */
    if (DEBUG_METADATA_ENABLED && !scan_mode && g_func_close_line > 0)
        ast_record_debug_location(g_func_close_file, g_func_close_line);
    g_func_close_line = 0;
    if (DEBUG_METADATA_ENABLED && !scan_mode && current_debug_function[0] &&
        !mir_capture_debug_function_end(
            current_debug_function, current_debug_function_source_name))
        fprintf(g_emit_sink.stream, ";@dcc-func-end \"%s\" \"%s\"\n",
                current_debug_function, current_debug_function_source_name);
    mir_end_function();
    if (!scan_mode) {
        ast_bind_function_end();
        bind_stats_flush(current_debug_function_source_name);
    }
    if (!scan_mode && current_debug_function[0])
        fprintf(g_emit_sink.stream, ";@dcc.lto end %s\n",
                current_debug_function);
    current_debug_function[0] = 0;
    current_debug_function_source_name[0] = 0;
    flush_pending_asm();
}

void skip_initializer_or_decl_tail(void)
{
    int depth;

    depth = 0;

    while (g_lex.tok.kind != TOK_EOF) {
        if (depth == 0 && (g_lex.tok.kind == ',' || g_lex.tok.kind == ';')) return;

        if (g_lex.tok.kind == '(' || g_lex.tok.kind == '[' || g_lex.tok.kind == '{') depth++;
        else if (g_lex.tok.kind == ')' || g_lex.tok.kind == ']' || g_lex.tok.kind == '}') {
            if (depth > 0) depth--;
        }

        next_token();
    }
}

static int scan_compound_literal_if_present(void)
{
    LexState _ls;
    int save_long_suffix;
    int save_unsigned_suffix;
    int type;
    int size;
    int depth;
    int dims[MAX_ARRAY_DIMS];
    int dim_count;

    if (g_lex.tok.kind != '(' || !paren_starts_cast())
        return 0;

    _ls = lex_save();
    save_long_suffix = g_tok_long_suffix;
    save_unsigned_suffix = g_tok_unsigned_suffix;

    depth = 1;
    next_token();
    while (g_lex.tok.kind != TOK_EOF && depth > 0) {
        if (g_lex.tok.kind == '(')
            depth++;
        else if (g_lex.tok.kind == ')')
            depth--;
        next_token();
    }

    if (g_lex.tok.kind != '{') {
        lex_restore(&_ls);
        g_tok_long_suffix = save_long_suffix;
        g_tok_unsigned_suffix = save_unsigned_suffix;
        return 0;
    }
    bind_stat("P6.compound_literal_scan");

    lex_restore(&_ls);
    g_tok_long_suffix = save_long_suffix;
    g_tok_unsigned_suffix = save_unsigned_suffix;

    next_token();
    dim_count = parse_type_name_dimensions(&type, &size, dims);
    expect(')');

    if (g_lex.tok.kind != '{') {
        lex_restore(&_ls);
        return 0;
    }

    compound_literal_open_dimension(type, &size, dims, dim_count);
    add_compound_literal_local(type, size, dims, dim_count);

    /* Walk the braced initializer, recursing into nested compound literals so
     * each reserves its own frame slot in source order. The codegen pass
     * re-parses this same initializer at emit time and allocates one frame
     * slot per nested compound literal (add_compound_literal_local, reached
     * through ast_capture_initializer_expr for each non-constant field). Emit consumes
     * the initializer tokens in source order, so a source-order recursive walk
     * here reserves exactly the same slots at the same offsets. Skipping the
     * body (the old behavior) under-reserved the frame: the prologue is sized
     * from this scan, so the nested literals then landed below SP where an
     * intervening push/call clobbers them. */
    depth = 0;
    do {
        if (g_lex.tok.kind == TOK_EOF)
            break;
        if (depth >= 1 && g_lex.tok.kind == '(' && scan_compound_literal_if_present())
            continue;
        /* Non-constant fields are re-parsed at emit time through
         * ast_capture_initializer_expr, whose AST build allocates a hidden temp for a
         * struct-return call member base (`mk(...).f`); reserve the same
         * slot here so the scan-derived frame size matches. */
        if (depth >= 1 && g_lex.tok.kind == TOK_ID)
            scan_reserve_struct_return_member_temp();
        if (g_lex.tok.kind == '{')
            depth++;
        else if (g_lex.tok.kind == '}')
            depth--;
        next_token();
    } while (depth > 0);

    return 1;
}

static void scan_initializer_or_decl_tail(int bound)
{
    int depth;

    depth = 0;

    while (g_lex.tok.kind != TOK_EOF) {
        if (depth == 0 &&
            (g_lex.tok.kind == ',' || g_lex.tok.kind == ';' ||
             (bound && g_lex.tok.kind == ']')))
            return;

        if (g_lex.tok.kind == '(' && scan_compound_literal_if_present())
            continue;

        /* A struct-return call member access `mk(...).field` inside a
         * declaration initializer reserves a hidden temp during codegen's
         * AST build (ast_add_struct_return_member_temp); reserve the same
         * slot here so the scan-derived frame size matches, exactly as the
         * statement-level else-branch in scan_function_body does. */
        if (g_lex.tok.kind == TOK_ID)
            scan_reserve_struct_return_member_temp();

        if (g_lex.tok.kind == '(' || g_lex.tok.kind == '[' || g_lex.tok.kind == '{') depth++;
        else if (g_lex.tok.kind == ')' || g_lex.tok.kind == ']' || g_lex.tok.kind == '}') {
            if (depth > 0) depth--;
        }

        next_token();
    }
}

void scan_vla_bound_temporaries(const struct VlaBoundSnapshot *bound)
{
    LexState saved = lex_save();
    DeclState saved_decl = g_decl;
    int saved_long = g_tok_long_suffix;
    int saved_unsigned = g_tok_unsigned_suffix;

    /* The declarator scan skipped the dynamic bound. Code generation
     * evaluates it after allocating the pointer, size and SP-save slots. */
    g_lex.posi = bound->posi;
    g_lex.tok_start_pos = bound->tok_start_pos;
    g_lex.line_no = bound->line_no;
    g_lex.tok_line = bound->tok_line;
    g_lex.tok = bound->tok;
    scan_initializer_or_decl_tail(1);
    lex_restore(&saved);
    g_decl = saved_decl;
    g_tok_long_suffix = saved_long;
    g_tok_unsigned_suffix = saved_unsigned;
}

int local_name_address_taken_ahead(const char *name)
{
    long p;
    int depth;
    int c;
    int n;

    /* Conservative forward scan of the rest of the current function body.
     * Local consts optimized as immediates have no stack address.  If the
     * source later forms &name, keep normal storage instead.  This deliberately
     * ignores strings/comments and stops at the function's closing brace.
     */
    p = g_lex.posi;
    depth = 1;
    n = (int)strlen(name);

    while (p < src_len && depth > 0) {
        c = (unsigned char)src[p];

        if (c == '"') {
            p++;
            while (p < src_len) {
                c = (unsigned char)src[p++];
                if (c == '\\' && p < src_len) { p++; continue; }
                if (c == '"') break;
            }
            continue;
        }

        if (c == '\'') {
            p++;
            while (p < src_len) {
                c = (unsigned char)src[p++];
                if (c == '\\' && p < src_len) { p++; continue; }
                if (c == '\'') break;
            }
            continue;
        }

        if (c == '/' && p + 1 < src_len && src[p + 1] == '*') {
            p += 2;
            while (p + 1 < src_len && !(src[p] == '*' && src[p + 1] == '/'))
                p++;
            if (p + 1 < src_len)
                p += 2;
            continue;
        }

        if (c == '/' && p + 1 < src_len && src[p + 1] == '/') {
            p += 2;
            while (p < src_len && src[p] != '\n')
                p++;
            continue;
        }

        if (c == '{') {
            depth++;
            p++;
            continue;
        }
        if (c == '}') {
            depth--;
            p++;
            continue;
        }

        if (c == '&') {
            long q;
            q = p + 1;
            while (q < src_len && (src[q] == ' ' || src[q] == '\t' || src[q] == '\r' || src[q] == '\n'))
                q++;
            if (q + n <= src_len && strncmp(src + q, name, (size_t)n) == 0) {
                int before_ok;
                int after_ok;
                before_ok = 1;
                after_ok = (q + n >= src_len) || !is_ident_char((unsigned char)src[q + n]);
                if (before_ok && after_ok)
                    return 1;
            }
        }

        p++;
    }

    return 0;
}

/* Is `name` ever referenced again before the end of the block that
 * currently encloses the parser's position? Scans forward from here,
 * tracking brace depth so a name used only in a later, unrelated sibling
 * block (after this one closes) correctly does not count - the same name
 * there is out of scope for this declaration regardless of whether it
 * happens to be a shadowing declaration. A crude "not immediately preceded
 * by '.' or '->'" guard avoids miscounting a struct/union member access
 * that merely shares this local's name as a use of the local itself.
 *
 * This is a lexical scan (not symbol-table-based, matching
 * scan_global_write_info's approach for the analogous whole-file
 * question), so it necessarily overcounts in some cases - a same-named
 * member access with the guard defeated by an intervening comment or
 * macro, for instance. Overcounting only means a genuinely-unused local
 * gets kept (a missed optimization); it can never cause a used local to be
 * dropped, which is the only direction that would be unsafe. */
int local_name_used_ahead(const char *name)
{
    LexState _ls;
    int depth;
    int prev_was_member_access;
    int found;

    _ls = lex_save();

    depth = 0;
    found = 0;
    prev_was_member_access = 0;
    while (g_lex.tok.kind != TOK_EOF) {
        if (g_lex.tok.kind == '{') {
            depth++;
        } else if (g_lex.tok.kind == '}') {
            if (depth == 0)
                break;
            depth--;
        } else if (g_lex.tok.kind == TOK_ID && !strcmp(g_lex.tok.text, name)) {
            if (!prev_was_member_access) {
                found = 1;
                break;
            }
        }
        prev_was_member_access = (g_lex.tok.kind == '.' || g_lex.tok.kind == TOK_ARROW);
        next_token();
    }

    lex_restore(&_ls);
    return found;
}

/* Purely lexical skip of one declaration statement with NO initializer,
 * tracking paren/bracket/brace depth to find the terminating top-level
 * ';' - no symbol-table side effects, no attempt to understand the
 * declaration. Used only so the speculative narrow-safety walk (see
 * narrow_build_speculative_scope) can step past a LATER declaration that
 * ast_build_stmt cannot itself handle.
 *
 * Returns 1 (and leaves the token stream just past the ';') only for a
 * plain, uninitialized declaration - its only content besides the name is
 * compile-time-constant array dimensions, which by C89 rules cannot
 * reference a local variable, so it truly cannot alias or escape any name
 * this analysis cares about. Returns 0 if a top-level '=' is seen anywhere
 * in the statement: an initializer CAN reference (and so alias/escape) one
 * of the names being proven narrow-safe - e.g. `int *ip = ai;` aliases
 * `ai` - and that reference would never reach narrow_name_escapes if this
 * function silently skipped past it. On a 0 return the token position is
 * unspecified; the caller aborts the whole speculative parse either way,
 * so nothing needs to resync it. */
static int narrow_skip_declaration_statement(void)
{
    int depth = 0;
    while (g_lex.tok.kind != TOK_EOF) {
        if (depth == 0 && g_lex.tok.kind == ';') {
            next_token();
            return 1;
        }
        if (depth == 0 && g_lex.tok.kind == '=')
            return 0;
        if (g_lex.tok.kind == '(' || g_lex.tok.kind == '[' || g_lex.tok.kind == '{')
            depth++;
        else if (g_lex.tok.kind == ')' || g_lex.tok.kind == ']' || g_lex.tok.kind == '}') {
            if (depth > 0) depth--;
        }
        next_token();
    }
    return 0;
}

/* Shared by try_narrow_local_int_array and try_narrow_register_scalar:
 * speculatively parses the rest of the enclosing block, from the current
 * position, into an AST. A further local declaration in between (common -
 * neither the array nor the scalar being proven need be the last local in
 * the block) only has its names and types noted rather than requiring
 * ast_build_stmt to handle it (declarations are parsed by this file, not the
 * AST builder). `name`, of type `base`, is the declarator being proven.
 * A typedef, or any other construct ast_build_stmt itself declines, still
 * aborts the whole speculative parse (returns NULL) rather than guessing. */
static struct AstNode *narrow_build_rest_of_block(struct AstArena *ar, const char *name, int type,
                                                  int arrlen, int total_elems)
{
    int bind_mark = ast_bind_scope_mark();
    struct AstNode *seq;
    LexState lex;

    /* The caller's current position may be mid-declaration - e.g. proving
     * the FIRST name in `register int i, j;` or `int a[200], b[200];`
     * narrow-safe leaves the token stream sitting at the comma before the
     * next declarator, not at a fresh statement boundary. Lexically skip
     * whatever remains of the CURRENT declaration statement first (exactly
     * like the loop below already does for a LATER, separate declaration -
     * narrow_skip_declaration_statement bails safely on a top-level '=' the
     * same way there too) so the loop always starts at a genuine statement
     * boundary. A no-op past the ';' when the caller's declarator was
     * already the last, or only, one in its statement. Without this, every
     * declarator except the last in a comma-separated declaration silently
     * failed to narrow at all (returned NULL here, so the caller always
     * saw "not safe to narrow" regardless of the actual proof). */
    lex = lex_save();
    if (!narrow_skip_declaration_statement())
        return NULL;
    lex_restore(&lex);
    if (!ast_lookahead_siblings(ar, name, type, arrlen, total_elems, bind_mark))
        return NULL;

    seq = ast_new(ar, AST_COMPOUND);
    while (g_lex.tok.kind != '}' && g_lex.tok.kind != TOK_EOF) {
        struct AstNode *stmt;

        if (starts_type() && g_lex.tok.kind != TOK_TYPEDEF) {
            lex = lex_save();
            if (!narrow_skip_declaration_statement())
                return NULL;
            lex_restore(&lex);
            if (!ast_lookahead_decl(ar, bind_mark))
                return NULL;
            continue;
        }
        stmt = ast_build_stmt(ar);
        if (stmt == NULL)
            return NULL;
        ast_list_push(ar, seq, stmt);
    }
    return seq;
}

/* Whether a `sizeof` operand between the current token and `end` names `name`:
 * its value shows the width of the object. The operand can stand in a
 * declaration, a type name or a constant expression, which the speculative
 * tree does not contain, so this reads the tokens. Leaves the lexer at `end`. */
static int narrow_sizeof_names(const char *name, const LexState *end)
{
    int in_operand = 0;
    int depth = 0;
    int found = 0;

    while (!found && g_lex.tok.kind != TOK_EOF &&
           g_lex.tok_start_pos < end->tok_start_pos) {
        int kind = g_lex.tok.kind;

        if (kind == TOK_SIZEOF)
            in_operand = 1;
        else if (in_operand) {
            depth += (kind == '(') - (kind == ')');
            found = kind == TOK_ID && !strcmp(g_lex.tok.text, name);
            if (depth <= 0 && kind != '*' && kind != '&' && kind != '+' &&
                kind != '-' && kind != '!' && kind != '~') {
                in_operand = 0;
                depth = 0;
            }
        }
        next_token();
    }
    lex_restore(end);
    return found;
}

static struct AstNode *narrow_build_speculative_scope(struct AstArena *ar, const char *name,
                                                      int type, int arrlen, int total_elems)
{
    int mark = ast_lookahead_decls_begin();
    LexState start = lex_save();
    struct AstNode *seq;

    g_s3p1_narrow++;
    ast_bind_probe_enter(ar);
    enter_tag_scope();
    seq = narrow_build_rest_of_block(ar, name, type, arrlen, total_elems);
    leave_tag_scope();
    ast_bind_probe_leave();
    g_s3p1_narrow--;
    if (seq != NULL) {
        LexState end = lex_save();

        lex_restore(&start);
        if (narrow_sizeof_names(name, &end))
            seq = NULL;
    }
    ast_lookahead_decls_end(mark);
    return seq;
}

/*
 * Snapshot of the per-function speculative-parse state that the narrow-analysis
 * probes below must leave unchanged. Each probe runs a throwaway forward parse
 * (narrow_build_speculative_scope -> ast_build_stmt) that mutates for-scope
 * sequencing, label, block-scope-depth, compound-literal/LICM sequence,
 * declaration-qualifier state and the declarator parser globals (array
 * geometry, function-pointer declarator flags, VLA bound); capturing and restoring
 * them as one unit keeps every field in lockstep so a newly added piece of
 * speculative state cannot be forgotten at one of the (identical) restore
 * sites. The g_ptr_array_* family, the base-type typedef facts (TypedefParseState:
 * array geometry, base type, prototype) and the direct function-pointer
 * prototype globals (g_funcptr_*proto*, g_funcptr_return_type)
 * are restored too, so a probe's nested `int (*pa)[4];` cannot leak its row
 * geometry into a later scalar's -g metadata (BUG-111), and its nested block
 * cannot make a later declarator of `row a, b;` (typedef row[4]) a scalar
 * (BUG-150). g_decl beyond the three
 * volatile fields (is_register, is_const, is_extern, ...) is INTENTIONALLY still
 * left clobbered by the probe's base-type parses: restoring it makes the second
 * declarator of `register int i, j;` narrow too (BUG-110), which loses the exact
 * schedule of tests/mm.c's fillar/fillbr and regresses its perf row until the
 * MIR selectors accept a byte inner counter there. The lexer cursor is a
 * separate concern captured by lex_save()/lex_restore().
 */
typedef struct SpecParseState {
    int nulabels;
    int for_seq;
    int forren_n;
    int for_decl_seq;
    int for_decl_rename_index;
    int for_decl_recording;
    int scope_depth;
    int block_seq;
    int static_local_seq;
    int compound_literal_seq;
    int licm_seq;
    int decl_is_volatile;
    int decl_pointee_is_volatile;
    unsigned int decl_volatile_mask;
    DeclaratorParseState declarator;
    int for_decl_saw_nonobject;
    int vla_pending;
    struct VlaBoundSnapshot vla_bound;
} SpecParseState;

static SpecParseState spec_parse_save(void)
{
    SpecParseState s;
    s.nulabels = nulabels;
    s.for_seq = g_func_pass.for_seq;
    s.forren_n = g_func_pass.forren_n;
    s.for_decl_seq = g_func_pass.for_decl_seq;
    s.for_decl_rename_index = g_func_pass.for_decl_rename_index;
    s.for_decl_recording = g_func_pass.for_decl_recording;
    s.scope_depth = g_func_pass.scope_depth;
    s.block_seq = g_func_pass.block_seq;
    s.static_local_seq = g_func_pass.static_local_seq;
    s.compound_literal_seq = g_func_pass.compound_literal_seq;
    s.licm_seq = g_func_pass.licm_seq;
    s.decl_is_volatile = g_decl.is_volatile;
    s.decl_pointee_is_volatile = g_decl.pointee_is_volatile;
    s.decl_volatile_mask = g_decl.pointee_volatile_mask;
    declarator_parse_save(&s.declarator);
    s.for_decl_saw_nonobject = g_for_decl_saw_nonobject;
    s.vla_pending = g_vla_pending;
    s.vla_bound.posi = g_vla_dim_posi;
    s.vla_bound.tok_start_pos = g_vla_dim_tok_start;
    s.vla_bound.line_no = g_vla_dim_line;
    s.vla_bound.tok_line = g_vla_dim_tok_line;
    s.vla_bound.tok = g_vla_dim_tok;
    return s;
}

static void spec_parse_restore(const SpecParseState *s)
{
    nulabels = s->nulabels;
    g_func_pass.for_seq = s->for_seq;
    g_func_pass.forren_n = s->forren_n;
    g_func_pass.for_decl_seq = s->for_decl_seq;
    g_func_pass.for_decl_rename_index = s->for_decl_rename_index;
    g_func_pass.for_decl_recording = s->for_decl_recording;
    g_func_pass.scope_depth = s->scope_depth;
    g_func_pass.block_seq = s->block_seq;
    g_func_pass.static_local_seq = s->static_local_seq;
    g_func_pass.compound_literal_seq = s->compound_literal_seq;
    g_func_pass.licm_seq = s->licm_seq;
    g_decl.is_volatile = s->decl_is_volatile;
    g_decl.pointee_is_volatile = s->decl_pointee_is_volatile;
    g_decl.pointee_volatile_mask = s->decl_volatile_mask;
    declarator_parse_restore(&s->declarator);
    g_for_decl_saw_nonobject = s->for_decl_saw_nonobject;
    g_vla_pending = s->vla_pending;
    g_vla_dim_posi = s->vla_bound.posi;
    g_vla_dim_tok_start = s->vla_bound.tok_start_pos;
    g_vla_dim_line = s->vla_bound.line_no;
    g_vla_dim_tok_line = s->vla_bound.tok_line;
    g_vla_dim_tok = s->vla_bound.tok;
}

/* The common part of the three look-aheads below: builds the rest of the block
 * and asks dcc_array_narrow.c for the proof. Later declarations are bound but not
 * installed, so a reference to one can trip a false diagnostic: the parse is
 * inert (asm_suppress_depth). Probes do not nest (see DECL_ENV_PROBE), so one
 * arena serves all. */
enum NarrowProof { NARROW_ARRAY, NARROW_REGISTER, NARROW_COUNTER };

static int narrow_prove(const char *name, int type, int arrlen, int total_elems,
                        enum NarrowProof proof)
{
    static struct AstArena arena;
    static int inited;
    LexState lex = lex_save();
    SpecParseState parser = spec_parse_save();
    struct NarrowWindow win;
    struct AstNode *seq;
    int result = 0;

    if (!inited) {
        ast_arena_init(&arena);
        inited = 1;
    }
    ast_arena_reset(&arena);
    win.start = g_lex.tok_start_pos;
    asm_suppress_depth++;
    seq = narrow_build_speculative_scope(&arena, name, type, arrlen, total_elems);
    asm_suppress_depth--;
    win.end = g_lex.tok_start_pos;
    if (seq != NULL)
        result = proof == NARROW_ARRAY ? narrow_array_is_byte_safe(seq, name, &win)
               : proof == NARROW_REGISTER ? narrow_scalar_is_byte_safe(seq, name, &win)
               : narrow_for_counter_is_byte_safe(seq, name, (type & TYPE_UNSIGNED) != 0);
    ast_bind_session_drop();
    lex_restore(&lex);
    spec_parse_restore(&parser);
    return result;
}

/* Speculatively parses the rest of the enclosing block (from the current
 * position, which must be right after an eligible array declarator with no
 * initializer) into an AST, then asks dcc_array_narrow.c whether every
 * value ever stored into `name` is provably in [0,255]. Always rewinds the
 * lexer position and every per-function counter that must stay in sync
 * between this (scan) pass and the later, independent codegen pass
 * (the capture pass of decl_resolve_declarator must reach the identical
 * conclusion using the identical scratch parse, since both determine the
 * same array's frame size/offset independently - see the frame-sizing comments in
 * parse_function_or_global).
 *
 * Bails (returns 0, the safe default) if the speculative parse cannot
 * reach the block's closing brace - e.g. some construct ast_build_stmt
 * cannot handle at all - rather than guess. */
int try_narrow_local_int_array(const char *name, int type, int arrlen, int total_elems)
{
    if (opt_no_narrow)
        return 0;
    if ((type & 15) != TYPE_INT || type_ptr_depth(type) != 0 || type_is_struct_object(type) ||
        (arrlen <= 0 && total_elems <= 0) || g_lex.tok.kind == '=' || g_last_array_dim_count > 1)
        return 0;
    return narrow_prove(name, type, arrlen, total_elems, NARROW_ARRAY);
}

/* Scalar counterpart of try_narrow_local_int_array: proves a plain
 * register-qualified int local's own value (not an array's elements) is
 * always in [0,255], so its storage can narrow to unsigned char - e.g.
 * e.c's `register int n`, which this same engine already has to bound
 * anyway as a dependency of proving `a[]` narrow-safe (n is a %-divisor).
 * is_register is captured by the caller (from g_decl.is_register) rather
 * than read here, since nothing this function calls is expected to touch
 * that global, but relying on a value already in hand is more robust than
 * re-reading a global after a speculative parse.
 *
 * Tried relaxing this to any plain int local (not just register-qualified)
 * to narrow tests/00040.c's loop counter `i`: the regression suite
 * immediately caught real problems that is_register had incidentally been
 * shielding, not just scope-limiting.
 *   1. tfloat4 silently truncated an unrelated ~60000-valued `unsigned ui`
 *      to a byte - narrow_member_needs_bound (dcc_array_narrow.c) never
 *      required checking the narrowing TARGET's own bound unless some
 *      other write also depended on it. Fixed by making it unconditional
 *      (every group member's writes are checked, matching this file's own
 *      header comment) - kept, only makes the existing path stricter.
 *   2. tpromo32 failed to compile outright ("unsupported AST statement").
 *      Root cause: a dependency (e.g. `u16 = e;`) pulled in by name via
 *      narrow_collect_deps is trusted as bounded with NO write ever
 *      checked when that name was already declared BEFORE the speculative
 *      scan's own starting point (e's `int32_t e = 123456L;` initializer,
 *      declared earlier in the same function, lies outside the
 *      forward-only scan and is invisible to it) - a vacuously "verified"
 *      dependency. Fixed in narrow_is_byte_safe_impl: decline outright if
 *      a newly discovered dependency name already resolves via
 *      find_local() (i.e. was declared before this scan began). Kept.
 *   3. Even with #1 and #2 fixed, a broader regression-suite run still
 *      showed 12 failures, including tests/a1.c (the 6502 emulator test)
 *      hanging outright. This turned out to be a THIRD, unrelated bug -
 *      not in either narrowing proof at all, but in the former direct
 *      assignment emitter: assigning a constant to a byte-sized ix-direct
 *      local (`byteVar = K;`) took a fast path that stored the byte
 *      directly and returned WITHOUT ever leaving the (possibly
 *      sign/zero-extended) value in HL - fine when the assignment's own
 *      result is unused (the overwhelmingly common case), but wrong when
 *      it's a subexpression of an enclosing one, e.g. exactly
 *      tests/00040.c's `for (r=i=0; ...)` once `i` narrows to a byte: HL
 *      still held unrelated leftover register contents from the frame
 *      setup, and that leaked into `r`. This bug is completely general -
 *      reproduced identically with the plain `register` keyword too - and
 *      was simply never exercised before, since narrowing a byte-sized
 *      scalar used inside a chained assignment was rare. Fixed by emitting
 *      a value reload after the store,
 *      whenever expr_result_dead is false. This resolved #3 (a1 and the
 *      rest of the 12 all pass now) with no further fallout found across
 *      the full fast/nopeep/extended-C89/extended-C99 suites.
 * Given all three are understood and fixed, try_narrow_for_counter below
 * takes the narrower, purpose-built path the investigation converged on
 * (see its own comment in dcc_array_narrow.c) rather than reusing this
 * function's general dependency-closure machinery for non-register locals -
 * this function's own trigger stays register-gated. */
int try_narrow_register_scalar(const char *name, int type, int is_register,
                               int arrlen, int total_elems)
{
    if (opt_no_narrow)
        return 0;
    if (!is_register || (type & 15) != TYPE_INT || type_ptr_depth(type) != 0 ||
        type_is_struct_object(type) || arrlen > 0 || total_elems > 0 || g_lex.tok.kind == '=')
        return 0;
    return narrow_prove(name, type, arrlen, total_elems, NARROW_REGISTER);
}

/* Third narrowing trigger, independent of both of the above: proves a plain
 * int local (register-qualified or not - unlike try_narrow_register_scalar,
 * this does not require the keyword) is used solely as one simple counting
 * for-loop's own induction variable, via narrow_for_counter_is_byte_safe's
 * self-contained structural match (dcc_array_narrow.c) rather than the
 * general dependency-closure proof. Motivated by tests/00040.c's
 * `for (r=i=0; i<8; i++)`, after the general "narrow any plain scalar"
 * relaxation attempt kept surfacing new soundness gaps (see the long
 * comment on try_narrow_register_scalar above) - this is deliberately much
 * smaller in scope than that attempt, so it carries none of that risk. */
int try_narrow_for_counter(const char *name, int type, int arrlen, int total_elems)
{
    if (opt_no_narrow)
        return 0;
    if ((type & 15) != TYPE_INT || type_ptr_depth(type) != 0 ||
        type_is_struct_object(type) || arrlen > 0 || total_elems > 0 || g_lex.tok.kind == '=')
        return 0;
    return narrow_prove(name, type, arrlen, total_elems, NARROW_COUNTER);
}

void scan_local_decl_after_type(int base)
{
    struct Sym *s;
    struct DeclBase decl_base;
    struct LocalDeclResult decl;

    decl_base_capture(&decl_base, base);
    for (;;) {
        enum DeclResolveStatus status = decl_resolve_declarator(&DECL_ENV_LIVE, &decl_base, DECL_MODE_SCAN, &decl);

        if (status == DECL_RESOLVE_ABORT)
            return;
        if (status == DECL_RESOLVE_STOP)
            break;
        if (status == DECL_RESOLVE_FUNCTION) {
            if (!accept(','))
                break;
            continue;
        }
        s = decl_install_local(&decl, DECL_MODE_SCAN);

        if (s && !s->is_const_value && accept('='))
            scan_initializer_or_decl_tail(0);
        else
            decl_prune_unreferenced_local(&decl);

        if (!accept(',')) break;
    }

    expect(';');
}

/* Function-scope static declarations are backed by normal global storage,
 * but are entered in the local symbol table so ordinary references inside
 * the function resolve correctly.  This is enough for forms such as:
 *
 *     static int knight_dir[8] = { 17, 15, ... };
 *
 * and also supports uninitialized local static arrays.
 *
 * The install is published before the initializer is parsed, but the MIR alias
 * note (decl_finish_static) comes after it: mir_publish_decl() holds a static's
 * id slot until that note links it (S2e7).
 */
void scan_static_local_decl_after_type(int base)
{
    struct DeclBase decl_base;
    struct LocalDeclResult decl;

    decl_base_capture(&decl_base, base);

    for (;;) {
        if (decl_resolve_static_declarator(&DECL_ENV_LIVE, &decl_base, &decl) == DECL_RESOLVE_ABORT)
            return;
        decl_install_static(&decl);
        ast_bind_publish(&decl, find_local_decl(decl.name), DECL_RESOLVE_OBJECT, 1);
        parse_global_init_list(decl.global);
        decl_finish_static(&decl);

        if (!accept(',')) break;
    }

    expect(';');
}

/* The bounds are evaluated before the body (capture_param_vla_bound_expressions). */
static void scan_param_vla_bound_temporaries(void)
{
    LexState body = lex_save();
    int i;

    for (i = 0; i < param_vla_bound_count; ++i) {
        lex_restore(&param_vla_bound_states[i]);
        scan_initializer_or_decl_tail(1);
    }
    lex_restore(&body);
}

/* The frame is reserved from the sizing scan, so a pass that placed more
 * locals than the scan counted would write below the stack pointer. */
static void check_frame_size(void)
{
    if (g_frame.local_size > current_local_bytes && g_diag_error_count == 0)
        fatal("internal: function has more locals than its frame scan counted");
}

void scan_function_body(void)
{
    int brace;
    int can_decl;
    long body_open;

    /* Restart the per-function for-loop counter so the frame-sizing scan and
     * the real codegen agree on which for-loop is which. */
    g_func_pass.for_seq = 0;
    g_func_pass.forren_n = 0;
    g_func_pass.for_decl_seq = -1;
    g_func_pass.for_decl_rename_index = 0;
    g_func_pass.for_decl_recording = 0;
    g_func_pass.scope_depth = 0;
    g_func_pass.block_seq = 0;
    g_func_pass.compound_literal_seq = 0;
    g_func_pass.licm_seq = 0;
    g_vla_fwd_ngoto = 0;

    scan_param_vla_bound_temporaries();
    body_open = g_lex.tok_start_pos;
    expect('{');
    enter_scope();              /* function body block */
    brace = 1;
    can_decl = 1;

    while (g_lex.tok.kind != TOK_EOF && brace > 0) {
        if (g_lex.tok.kind == '{') {
            ast_scan_for_stmt();
            can_decl = 1;
        } else if (g_lex.tok.kind == '}') {
            brace--;
            if (brace == 0)
                s3p1_body_span(body_open, g_lex.tok_start_pos);
            next_token();
            leave_scope();
            can_decl = 1;
        } else if (g_lex.tok.kind == TOK_FOR || g_lex.tok.kind == TOK_WHILE ||
                   g_lex.tok.kind == TOK_DO ||
                   g_lex.tok.kind == TOK_IF || g_lex.tok.kind == TOK_SWITCH) {
            /* Use the same AST parser and metadata walk as MIR capture so
             * declarations, for-init renaming, and synthesized #dmq/#dmr
             * temporaries agree with the final frame. This sizing pass emits
             * no body instructions. Malformed input is diagnosed by the
             * ordinary function pass. */
            ast_scan_for_stmt();
            can_decl = 1;
        } else if (can_decl && g_lex.tok.kind == TOK_STATIC_ASSERT) {
            parse_static_assert_decl();
            can_decl = 1;
        } else if (can_decl && g_lex.tok.kind == TOK_TYPEDEF) {
            parse_typedef_decl();
            can_decl = 1;
        } else if (can_decl && starts_type()) {
            int t;
            int is_static_local;
            g_decl.is_extern = 0;
            g_decl.is_static = 0;
            g_decl.is_inline = 0;
            g_decl.is_noreturn = 0;
            g_decl.is_const = 0;
            is_static_local = (g_lex.tok.kind == TOK_STATIC);
            t = parse_base_type();
            if (g_lex.tok.kind == ';') {
                next_token();
            } else if (is_static_local) {
                scan_static_local_decl_after_type(t);
            } else {
                scan_local_decl_after_type(t);
            }
            can_decl = 1;
        } else {
            int k;
            if (g_lex.tok.kind == '(' && scan_compound_literal_if_present()) {
                can_decl = 0;
                continue;
            }
            k = g_lex.tok.kind;
            if (k == TOK_ID)
                scan_reserve_struct_return_member_temp();
            next_token();

            if (k == ';' || k == ':')
                can_decl = 1;
            else
                can_decl = 0;
        }
    }
}

void parse_typedef_decl(void)
{
    int base_type;
    int base_ctype;
    TypedefParseState base_typedef;
    int bank_base_const;
    int base_is_volatile;
    int base_pointee_is_volatile;
    unsigned int base_volatile_mask;
    int done;

    expect(TOK_TYPEDEF);

    /* Parse C89 typedef declarator lists with per-declarator pointer and
     * suffix handling:
     *     typedef unsigned long UL, *PUL;
     *     typedef int A4[4], FN(int), (*PF)(int);
     */
    base_type = parse_base_type();
    base_ctype = g_base_ctype;
    typedef_parse_save(&base_typedef);
    bank_base_const = g_decl.is_const || g_decl.bank_typedef_const;
    base_is_volatile = g_decl.is_volatile;
    base_pointee_is_volatile = g_decl.pointee_is_volatile;
    base_volatile_mask = g_decl.pointee_volatile_mask;
    done = 0;

    while (!done && g_lex.tok.kind != TOK_EOF) {
        int type;
        int ctype;
        int typedef_array_len;
        int typedef_dim_count;
        int typedef_dims[MAX_ARRAY_DIMS];
        int array_base_type;
        int is_func;
        int is_volatile;
        int pointee_is_volatile;
        unsigned int volatile_mask;
        char name[64];
        long typedef_name_pos;

        ctype = ct_declarator(base_ctype);
        type = base_type;
        typedef_array_len = 0;
        typedef_dim_count = 0;
        /* The parameters or the bound of the last declarator replaced them. */
        typedef_parse_restore(&base_typedef);
        is_func = base_typedef.is_func;
        is_volatile = base_is_volatile;
        pointee_is_volatile = base_pointee_is_volatile;
        volatile_mask = base_volatile_mask;
        name[0] = 0;

        while (accept('*')) {
            is_func = 0;
            volatile_mask = ((volatile_mask |
                (unsigned int)(pointee_is_volatile != 0)) << 1) |
                (unsigned int)(is_volatile != 0);
            pointee_is_volatile = is_volatile;
            is_volatile = skip_type_qualifiers_volatile();
            type = type_add_ptr(type);
        }

        g_decl.is_volatile = is_volatile;
        g_decl.pointee_is_volatile = pointee_is_volatile;
        g_decl.pointee_volatile_mask = volatile_mask;
        if (parse_funcptr_declarator(&type, name, sizeof(name))) {
            /* Parenthesized function-pointer typedef. */
            is_func = 0;
            is_volatile = g_decl.is_volatile;
            pointee_is_volatile = g_decl.pointee_is_volatile;
            volatile_mask = g_decl.pointee_volatile_mask;
        } else {
            if (g_lex.tok.kind != TOK_ID) {
                error_here("identifier expected in typedef");
                while (g_lex.tok.kind != ';' && g_lex.tok.kind != TOK_EOF) next_token();
                expect(';');
                return;
            }
            g_s3p1_name_pos = g_lex.tok_start_pos;
            strncpy(name, g_lex.tok.text, sizeof(name) - 1);
            name[sizeof(name) - 1] = 0;
            next_token();
        }
        typedef_name_pos = g_s3p1_name_pos;

        if (g_lex.tok.kind == '[') {
            while (g_lex.tok.kind == '[') {
                next_token();
                if (g_lex.tok.kind != ']')
                    parse_typed_array_bound_expr();
                expect(']');
                if (++typedef_dim_count > MAX_ARRAY_DIMS)
                    error_here("too many array dimensions");
            }
        } else if (accept('(')) {
            parse_funcptr_prototype_suffix();
            g_funcptr_return_type = type;
            g_funcptr_result_prototype = NULL;
            is_func = 1;
        }

        {
            int ti;
            int product = 1;
            int di;
            int array = ct_kind(ctype) == CT_POINTER ? ct_target(ctype) : ctype;

            /* The dimensions of the array, or of the row behind a pointer. The
             * type code has no third level: `T **(*P)[N]` looks like a `T **`
             * array, and its row is in the table alone. */
            typedef_dim_count = 0;
            array_base_type = type;
            if (array == ctype || type_ptr_depth(ct_code(array)) < 2)
                for (; ct_kind(array) == CT_ARRAY && typedef_dim_count < MAX_ARRAY_DIMS;
                     array = ct_target(array))
                    typedef_dims[typedef_dim_count++] = ct_count(array) > 0 ? ct_count(array) : 0;
            if (typedef_dim_count > 0 && ct_kind(ctype) == CT_POINTER)
                array_base_type = type_decay_ptr(type);
            for (di = 0; di < typedef_dim_count; ++di) {
                if (typedef_dims[di] <= 0 ||
                    !target_size_multiply(product, typedef_dims[di], &product)) {
                    product = 0;
                    break;
                }
            }
            typedef_array_len = typedef_dim_count > 0 && array_base_type == type ? product : 0;
            add_typedef_name_ex(name, type, typedef_array_len, is_func,
                    is_volatile, pointee_is_volatile);
            s3p1_typedef(name, type, typedef_name_pos);
            ti = find_typedef(name);
            if (ti >= 0) {
                typedefs[ti].ctype = ctype;
                if (ct_audit_enabled())
                    ct_audit("typedef", name, ctype, type, typedef_dims, typedef_dim_count);
                typedefs[ti].bank_is_const = bank_base_const;
                typedefs[ti].pointee_volatile_mask = volatile_mask;
                typedefs[ti].array_base_type = array_base_type;
                typedefs[ti].dim_count = typedef_dim_count;
                for (di = 0; di < MAX_ARRAY_DIMS; ++di)
                    typedefs[ti].dims[di] = di < typedef_dim_count
                        ? typedef_dims[di] : 0;
            }
        }

        if (accept(','))
            continue;
        expect(';');
        done = 1;
    }
}

static const char *bank_scalar_type(int type)
{
    if (type_ptr_depth(type) || (type & TYPE_STRUCT))
        return "unsupported";
    switch (type & 15) {
    case TYPE_VOID: return "void";
    case TYPE_CHAR: return (type & TYPE_UNSIGNED) ? "u8" : "i8";
    case TYPE_INT: return (type & TYPE_UNSIGNED) ? "u16" : "i16";
    case TYPE_LONG: return (type & TYPE_UNSIGNED) ? "u32" : "i32";
    default: return "unsupported";
    }
}

static unsigned char bank_record_used[MAX_STRUCTS];

void bank_api_records(void)
{
    int sid, i;
    for (sid = 1; sid <= nstruct_defs; ++sid) {
        struct StructDef *record = &struct_defs[sid - 1];
        int flat = !record->is_union && record->size > 0;
        int count = 0, offset = 0;
        if (!bank_record_used[sid - 1])
            continue;
        for (i = 0; i < nfield_defs; ++i) {
            struct FieldDef *field = &field_defs[i];
            int elements;
            if (field->parent_struct_id != sid || field->is_promoted)
                continue;
            ++count;
            elements = field->is_array ? field->array_len : 1;
            if (field->is_anonymous || field->bit_width || field->is_const || field->is_volatile ||
                field->funcptr_prototype || field->dim_count > 1 ||
                elements <= 0 || !strcmp(bank_scalar_type(field->type), "unsupported") ||
                type_size(field->type) <= 0 ||
                field->size != elements * type_size(field->type) ||
                field->offset != offset)
                flat = 0;
            offset += field->size;
        }
        if (offset != record->size || !count)
            flat = 0;
        fprintf(bank_api_file, "R %s %d %d %d\n",
                record->name, record->size, count, flat);
        for (i = 0; i < nfield_defs; ++i) {
            struct FieldDef *field = &field_defs[i];
            if (field->parent_struct_id != sid || field->is_promoted)
                continue;
            fprintf(bank_api_file, "M %s %s %d %d\n",
                    field->name[0] ? field->name : "_",
                    bank_scalar_type(field->type), field->offset,
                    field->is_array ? field->array_len : 0);
        }
    }
}

void bank_api_record(struct Sym *s, int definition)
{
    int i, j;
    if (!bank_api_file || s->is_static)
        return;
    fprintf(bank_api_file, "F %s %d %s %d %d", s->name, definition,
            s->funcptr_result_prototype ? "unsupported" : bank_scalar_type(s->type),
            s->proto_nargs, s->proto_variadic || !s->has_proto);
    for (i = 0; i < s->proto_nargs; ++i) {
        int t = s->proto_types[i];
        int ordinal = 0;
        struct Sym *param = NULL;
        const char *kind = bank_scalar_type(t);
        if (type_ptr_depth(t) == 1 && !(t & TYPE_STRUCT) &&
            (t & 15) == TYPE_CHAR)
            kind = (t & TYPE_UNSIGNED) ? "pu8" : "pi8";
        for (j = 0; j < g_frame.nlocals; ++j) {
            if (locals[j].storage == SC_PARAM && ordinal++ == i) {
                param = &locals[j];
                break;
            }
        }
        if (param && (param->is_funcptr || param->bank_function_parameter ||
                      param->dim_count || param->ctype))
            kind = "unsupported";
        else if (param && param->bank_pointee_const && type_ptr_depth(t) == 1 &&
                 (t & 15) == TYPE_CHAR && !(t & TYPE_STRUCT))
            kind = (t & TYPE_UNSIGNED) ? "pcu8" : "pci8";
        if (type_ptr_depth(t) == 1 && (t & TYPE_STRUCT) &&
            !(param && (param->is_funcptr || param->bank_function_parameter ||
                        param->dim_count || param->ctype ||
                        param->pointee_is_volatile || param->pointee_volatile_mask))) {
            int sid = type_struct_id(t);
            if (sid > 0 && sid <= nstruct_defs &&
                strncmp(struct_defs[sid - 1].name, "__anon_", 7)) {
                bank_record_used[sid - 1] = 1;
                fprintf(bank_api_file, " %s:%s",
                        param && param->bank_pointee_const ? "pcr" : "pr",
                        struct_defs[sid - 1].name);
                continue;
            }
        }
        fprintf(bank_api_file, " %s", kind);
    }
    fputc('\n', bank_api_file);
    if (definition) {
        fprintf(bank_api_file, "N %s", s->name);
        for (i = 0; i < s->proto_nargs; ++i) {
            int ordinal = 0;
            const char *name = NULL;
            for (j = 0; j < g_frame.nlocals; ++j) {
                if (locals[j].storage == SC_PARAM && ordinal++ == i) {
                    name = locals[j].name;
                    break;
                }
            }
            if (name && name[0])
                fprintf(bank_api_file, " %s", name);
            else
                fprintf(bank_api_file, " arg%d", i + 1);
        }
        fputc('\n', bank_api_file);
    }
}

/* A file-scope name declared both as a function and as an object is a
 * constraint violation (C99 6.7p3). add_global() would silently turn the
 * object into a function, so its later uses failed with an unrelated
 * "unsupported" error; report the redefinition where it happens instead. */
static void check_global_symbol_kind(const char *name, int is_function)
{
    struct Sym *prior = find_global(name);
    char msg[128];

    if (prior == NULL || (prior->storage == SC_FUNC) == is_function)
        return;
    snprintf(msg, sizeof(msg),
             "redefinition of '%s' as different kind of symbol", name);
    error_here(msg);
}

/* True when a prior declaration of function `prior` disagrees with the one
 * just parsed (C99 6.7p4): result type, or, when both carry a prototype,
 * parameter count, variadic-ness or parameter types. */
static long g_conflict_reported_pos = -1;

static int function_declaration_conflicts(const struct Sym *prior, int type)
{
    int i;

    if (prior->type != type)
        return 1;
    if (!prior->has_proto || !g_proto_has)
        return 0;
    if (prior->proto_nargs != g_proto_nargs ||
        prior->proto_variadic != g_proto_variadic)
        return 1;
    for (i = 0; i < g_proto_nargs && i < MAX_PROTO_PARAMS; ++i)
        if (prior->proto_types[i] != g_proto_types[i])
            return 1;
    return 0;
}

/* Declares function `name` for a declarator whose '(' was just consumed (or
 * whose function-returning-pointer declarator was already parsed) and parses
 * its prototype through the closing ')'.  File scope and block scope share
 * this routine, so a prototype inside a function body declares the same
 * global symbol, with the same kind and type checks, as one outside it.
 * `block_scope` keeps the enclosing function intact: parameters are not
 * registered as its locals, the declaration state is preserved for the
 * remaining declarators, and an earlier prototype is not downgraded by a
 * later `T f();`. */
static struct Sym *declare_function_declarator(const char *name, int type,
                                               int is_funcret_funcptr_decl,
                                               int pointee_is_volatile,
                                               unsigned int volatile_mask,
                                               int block_scope)
{
    struct Sym *s;
    struct Sym *prior;
    int prior_is_function;
    int saved_prototype_only = g_prototype_params_only;
    DeclState saved_decl = g_decl;
    TypedefParseState saved_typedef;

    check_global_symbol_kind(name, 1);
    prior = find_global(name);
    prior_is_function = prior != NULL && prior->storage == SC_FUNC;
    s = add_global(name, type, SC_FUNC);
    s->pointee_is_volatile = pointee_is_volatile;
    s->pointee_volatile_mask = volatile_mask;
    s->funcptr_result_prototype = capture_funcptr_prototype(type, is_funcret_funcptr_decl);
    /* Unlike is_inline (an optimization hint dcc tolerates picking up
     * from any one declaration), a __fastcall mismatch between
     * declarations is a real ABI disagreement between call sites
     * compiled against each one - so it's checked, not OR'd in,
     * once a prototype already exists for this symbol. */
    if (s->has_proto && s->is_fastcall != g_decl.is_fastcall)
        error_here("__fastcall specifier does not match previous declaration");
    s->is_inline |= g_decl.is_inline;
    s->is_noreturn |= g_decl.is_noreturn;
    s->is_fastcall |= g_decl.is_fastcall;
    if (!block_scope)
        parse_function_return_type = type;
    if (g_ptr_array_dim_count > 0) {
        int pi;
        s->elem_size = g_ptr_array_elem_size;
        s->dim_count = g_ptr_array_dim_count;
        for (pi = 0; pi < MAX_ARRAY_DIMS; ++pi)
            s->dims[pi] = (pi < g_ptr_array_dim_count) ? g_ptr_array_dims[pi] : 0;
        g_ptr_array_dim_count = 0;
        g_ptr_array_elem_size = 0;
    }
    if (g_decl.is_static && !block_scope) {
        s->is_static = 1;
        s->needs_extrn = 0;
    }
    if (block_scope)
        typedef_parse_save(&saved_typedef);
    if (!is_funcret_funcptr_decl) {
        g_prototype_params_only = block_scope;
        parse_param_list();
        g_prototype_params_only = saved_prototype_only;
    }
    if (block_scope && prior_is_function && !is_funcret_funcptr_decl &&
        function_declaration_conflicts(prior, type)) {
        char msg[96];

        /* The same declaration is walked by the bind, replay and scan
         * passes; report it once per source position. */
        if (g_conflict_reported_pos != g_lex.tok_start_pos) {
            g_conflict_reported_pos = g_lex.tok_start_pos;
            snprintf(msg, sizeof(msg), "conflicting types for '%.60s'", name);
            error_here(msg);
        }
    }
    if (!block_scope || g_proto_has || !s->has_proto)
        copy_parsed_prototype_to_sym(s);
    /* A function declared without a body has external linkage whether or not
     * it names `extern`; parse_function_or_global does the same for a file
     * scope declaration. */
    if (block_scope && !s->is_static && !s->is_defined)
        s->needs_extrn = 1;
    validate_fastcall_prototype(s);
    if (!is_funcret_funcptr_decl)
        expect(')');
    if (block_scope) {
        typedef_parse_restore(&saved_typedef);
        g_decl = saved_decl;
    }
    return s;
}

/* Declares the function a block-scope declarator names.  `name(...)` has its
 * '(' as the current token; a function returning a pointer to function
 * (IS_FUNCRET) was already parsed whole by parse_block_funcptr_declarator. */
void declare_block_function(const char *name, int type, int is_funcret)
{
    if (!is_funcret && !accept('('))
        return;
    (void)declare_function_declarator(name, type, is_funcret, g_decl.pointee_is_volatile,
                                      g_decl.pointee_volatile_mask, 1);
}

/* parse_funcptr_declarator for a block-scope declarator: the parameters of
 * `T (*name(params))(...)` are a prototype, so they must not replace the
 * enclosing function's locals.  *IS_FUNCRET tells the caller the declarator
 * names a function, not a function-pointer object. */
int parse_block_funcptr_declarator(int *ptype, char *name, int namesz, int *is_funcret)
{
    TypedefParseState saved_typedef;
    DeclState saved_decl = g_decl;
    int saved_only = g_prototype_params_only;
    int ok;

    typedef_parse_save(&saved_typedef);
    g_prototype_params_only = 1;
    ok = parse_funcptr_declarator(ptype, name, namesz);
    g_prototype_params_only = saved_only;
    /* Parameter qualifiers and storage classes must not reach later
     * declarators; the volatile fields are the declarator's own result. */
    saved_decl.is_volatile = g_decl.is_volatile;
    saved_decl.pointee_is_volatile = g_decl.pointee_is_volatile;
    saved_decl.pointee_volatile_mask = g_decl.pointee_volatile_mask;
    g_decl = saved_decl;
    typedef_parse_restore(&saved_typedef);
    *is_funcret = ok && g_funcptr_is_funcret_decl;
    g_funcptr_is_funcret_decl = 0;
    return ok;
}

void parse_function_or_global(int base_type)
{
    int done;
    int base_is_volatile;
    int base_pointee_is_volatile;
    unsigned int base_volatile_mask;
    int base_ctype = g_base_ctype;
    int first = 1;
    TypedefParseState base_typedef;

    done = 0;
    typedef_parse_save(&base_typedef);
    base_is_volatile = g_decl.is_volatile;
    base_pointee_is_volatile = g_decl.pointee_is_volatile;
    base_volatile_mask = g_decl.pointee_volatile_mask;

    while (!done && g_lex.tok.kind != TOK_EOF) {
        int type;
        int ctype;
        char name[64];
        int arrlen;
        struct Sym *s;
        LexState _le;
        LexState _ls;
        int saved_nlocals;
        int saved_local_size;
        int saved_param_offset;
        int saved_nenum_consts;
        int saved_enum_scope;
        int saved_label_id;
        int saved_stack_check;

        int base_is_func_typedef;
        int is_funcret_funcptr_decl;
        int direct_funcptr_decl;
        int pointer_over_array_typedef;
        int has_pointer = 0;
        TypedefParseState array_typedef;
        int object_is_volatile;
        int pointee_is_volatile;
        unsigned int volatile_mask;

        g_frame.nlocals = 0;
        /* The parameters or the initializer of the last declarator replaced them. */
        typedef_parse_restore(&base_typedef);
        ctype = ct_declarator_if_needed(base_ctype);
        type = base_type;
        object_is_volatile = base_is_volatile;
        pointee_is_volatile = base_pointee_is_volatile;
        volatile_mask = base_volatile_mask;
        s3p1_header_begin();
        base_is_func_typedef = base_typedef.is_func;
        is_funcret_funcptr_decl = 0;
        direct_funcptr_decl = 0;
        name[0] = 0;
        /* __fastcall is per-declarator (like MSVC placement, between the
         * return type/pointers and the function name), not a shared
         * declaration specifier like static/inline/extern above - reset it
         * fresh for each comma-separated declarator so `int foo(int),
         * __fastcall bar(int);` doesn't leak __fastcall onto foo. */
        g_decl.is_fastcall = 0;

        /* Each declarator starts again from the shared declaration-specifier
         * base type.  This is the important C declarator rule for forms like:
         *     int *a, b, c[10];
         * where only a is a pointer. */
        while (accept('*')) {
            volatile_mask = ((volatile_mask |
                (unsigned int)(pointee_is_volatile != 0)) << 1) |
                (unsigned int)(object_is_volatile != 0);
            pointee_is_volatile = object_is_volatile;
            object_is_volatile = skip_type_qualifiers_volatile();
            type = type_add_ptr(type);
            base_is_func_typedef = 0;
            has_pointer = 1;
        }
        first = 0;

        /* MSVC placement: RETTYPE __fastcall name(...), after any pointers
         * and before the declarator name - not a storage-class-style prefix
         * specifier, so it is not accepted in parse_base_type. */
        if (g_lex.tok.kind == TOK_FASTCALL) {
            g_decl.is_fastcall = 1;
            next_token();
        }

        g_decl.is_volatile = object_is_volatile;
        g_decl.pointee_is_volatile = pointee_is_volatile;
        g_decl.pointee_volatile_mask = volatile_mask;
        if (parse_funcptr_declarator(&type, name, sizeof(name))) {
            direct_funcptr_decl = 1;
            object_is_volatile = g_decl.is_volatile;
            pointee_is_volatile = g_decl.pointee_is_volatile;
            volatile_mask = g_decl.pointee_volatile_mask;
        } else {
            if (g_lex.tok.kind != TOK_ID) {
                error_here("identifier expected");
                while (g_lex.tok.kind != ';' && g_lex.tok.kind != TOK_EOF) next_token();
                expect(';');
                return;
            }

            strncpy(name, g_lex.tok.text, sizeof(name) - 1);
            name[sizeof(name) - 1] = 0;
            next_token();
        }

        if (g_funcptr_is_funcret_decl) {
            g_funcptr_is_funcret_decl = 0;
            is_funcret_funcptr_decl = 1;
        }

        /* From here on the array of the typedef, not that of a parameter or a
         * bound. What a function pointer returns is not its own. */
        array_typedef = base_typedef;
        if (direct_funcptr_decl && g_funcptr_return_type != 0)
            array_typedef.array_dim_count = 0;
        pointer_over_array_typedef = array_typedef.array_dim_count > 0 &&
            (type_ptr_depth(type) > type_ptr_depth(array_typedef.base_type) ||
             has_pointer || (direct_funcptr_decl && g_funcptr_return_type == 0));
        if (!(direct_funcptr_decl && g_funcptr_decl_is_array) && g_lex.tok.kind != '[') {
            if (pointer_over_array_typedef && typedef_row(&array_typedef, type))
                append_typedef_row(&array_typedef);
            ct_settle_row(ctype);
        }

        /* A typedef-name that denotes a function type can declare a function
         *     typedef int fn_t(int);
         *     extern fn_t foo;
         * Treat this as a function declaration.  Pointer declarators such as
         * fn_t *fp have already cleared base_is_func_typedef above. */
        if (base_is_func_typedef && g_funcptr_decl_array_len == 0) {
            check_global_symbol_kind(name, 1);
            s = add_global(name, type, SC_FUNC);
            s->pointee_is_volatile = pointee_is_volatile;
            s->pointee_volatile_mask = volatile_mask;
            s->is_inline |= g_decl.is_inline;
            s->is_noreturn |= g_decl.is_noreturn;
            parse_function_return_type = type;
            if (g_decl.is_static) {
                s->is_static = 1;
                s->needs_extrn = 0;
            } else if (!s->is_defined)
                s->needs_extrn = 1;
            if (accept(','))
                continue;
            expect(';');
            return;
        }

        /* Function declarator or definition. */
        if (is_funcret_funcptr_decl || (g_funcptr_decl_array_len == 0 && accept('('))) {
            s = declare_function_declarator(name, type, is_funcret_funcptr_decl,
                                            pointee_is_volatile, volatile_mask, 0);
            if (ct_is_kept(ctype))
                s->ctype = ctype;
            if (ct_audit_enabled())
                ct_audit("function", name, ct_target(ctype), type, s->dims, s->dim_count);

            /* Snapshot nlocals after prototype params are registered but before
             * K&R declarations: used to detect main() with no parameters. */
            int pre_params_nlocals = g_frame.nlocals;

            if (!g_proto_has && g_lex.tok.kind != '{' && g_lex.tok.kind != ';' && g_lex.tok.kind != ',')
                parse_old_style_param_declarations();

            bank_api_record(s, g_lex.tok.kind == '{');
            if (g_lex.tok.kind == '{') {
                /* Phase 1 of __fastcall: dcc does not yet generate a
                 * register-argument-aware prologue for a compiled C body, so
                 * a __fastcall function must be declared extern and defined
                 * out of line as hand-written #asm reading HL/DE/BC directly
                 * (see _get_mem in tests/a1.c for the established pattern
                 * this mirrors - an extern prototype with the real body in a
                 * freestanding #asm block, never seen here as a '{' body). */
                if (s->is_fastcall)
                    error_here("__fastcall function bodies are not yet supported; "
                               "declare it extern and define it as a hand-written #asm block");
                /* A definition needs its struct or union result complete;
                 * `struct Item f(void) { }` stopped with "MIR emission is
                 * required" (syntax-crash-fuzz seed 3123050). */
                if (type_is_incomplete_struct(type)) {
                    char msg[160];
                    const struct StructDef *def =
                        &struct_defs[type_struct_id(type) - 1];

                    snprintf(msg, sizeof(msg),
                             "incomplete result type '%s %s' in function definition",
                             def->is_union ? "union" : "struct", def->name);
                    error_here(msg);
                }
                /* Set once here, covering the frame-sizing scan below
                 * and the real codegen pass later in this same block, so a
                 * hoist decision keyed on "am I compiling function X" (see
                 * ast_for_hoist_global_member_value_supported) is identical
                 * across all passes over this function - required for the
                 * scan pass to reserve the same frame space the real pass
                 * allocates. */
                strncpy(g_current_compiling_func, name, sizeof(g_current_compiling_func) - 1);
                g_current_compiling_func[sizeof(g_current_compiling_func) - 1] = 0;
                enum_file_count = nenum_consts;
                dcc_copy_str(g_current_compiling_func_file,
                             sizeof(g_current_compiling_func_file),
                             g_lex.tok.file[0] ? g_lex.tok.file
                                 : (input_name ? input_name : "<input>"));
                g_current_compiling_func_line = g_lex.tok_line;

                /* Capture the stack-check state in effect at the function's
                 * opening brace.  This is the value baked into THIS function's
                 * prologue and VLA guards (stored in s->stack_check_enabled
                 * below and re-applied before the real codegen pass).
                 *
                 * Every body-inspection helper and frame-sizing scan below
                 * tokenizes past the body, which processes any later
                 * `#pragma stack_check(...)` and mutates the global
                 * opt_stack_check as a side effect. Sizing/metadata work
                 * emits no runtime calls, so a
                 * single restore after the group re-synchronizes the flag with
                 * the rewound source position; the rewind block further
                 * below restores it again alongside posi/tok/nlocals. */
                saved_stack_check = opt_stack_check;
                saved_enum_scope = enum_scope_base;
                enum_scope_base = nenum_consts;
                s3p1_body_begin(name);
                s3p4_begin();
                record_inline_function_if_simple(s);
                record_narrow_return_expr_if_simple(s);
                if (function_body_may_need_inline_temps())
                    reserve_inline_temp_locals();
                reserve_row_length_copies();
                scan_function_body_ident_counts();
                opt_stack_check = saved_stack_check;
                /* The inspection may leave constants of the body behind, which
                 * the passes below would find before their own. */
                nenum_consts = enum_file_count;
                enum_scope_base = saved_enum_scope;

                _ls = lex_save();
                saved_nlocals = g_frame.nlocals;
                saved_local_size = g_frame.local_size;
                saved_param_offset = g_frame.param_offset;
                saved_nenum_consts = nenum_consts;
                saved_label_id = label_id;

                current_return_type = type;
                current_function_has_vla = 0;
                g_func_pass.static_local_func_index = (int)(s - globals);
                g_func_pass.static_local_seq = 0;
                asm_suppress_depth++;
                g_s3p1_pass = S3P1_SCAN1;
                scan_function_body();
                g_s3p1_pass = S3P1_OUT;
                s3p4_capture(s);
                asm_suppress_depth--;
                _le = lex_save();
                current_local_bytes = g_frame.local_size;
                if (current_local_bytes > max_function_local_bytes)
                    max_function_local_bytes = current_local_bytes;

                lex_restore(&_ls);
                g_frame.nlocals = saved_nlocals;
                g_frame.local_size = saved_local_size;
                g_frame.param_offset = saved_param_offset;
                nenum_consts = saved_nenum_consts;
                opt_stack_check = saved_stack_check;
                /* The frame-sizing scan allocates internal labels (for-loop
                 * bodies via ast_scan_for_stmt, labeled statements) that the
                 * real pass then numbers on top of.  A second scan used to
                 * consume exactly as many again; keep the label numbering of
                 * the emitted code by advancing label_id by that amount. */
                label_id += label_id - saved_label_id;

                s->is_defined = 1;
                s->needs_extrn = 0;
                s->stack_check_enabled = saved_stack_check;

                nulabels = 0;
                (void)new_label();
                current_return_type = type;
                /* Restart the for-loop counter for the codegen pass so it
                 * lines up with the frame-sizing scan. */
                g_func_pass.for_seq = 0;
                g_func_pass.forren_n = 0;
                g_func_pass.for_decl_seq = -1;
                g_func_pass.for_decl_rename_index = 0;
                g_func_pass.for_decl_recording = 0;
                /* Codegen rebuilds the local table exactly as the frame-sizing
                 * scan did - block scopes truncate nlocals as they close - so
                 * restart from just the parameters with an empty scope stack.
                 * Both passes therefore assign identical frame offsets. */
                g_frame.nlocals = saved_nlocals;
                g_frame.local_size = saved_local_size;
                g_func_pass.scope_depth = 0;
                g_func_pass.block_seq = 0;
                g_func_pass.static_local_func_index = (int)(s - globals);
                g_func_pass.static_local_seq = 0;
                g_func_pass.compound_literal_seq = 0;
                g_func_pass.licm_seq = 0;
                opt_stack_check = s->stack_check_enabled;
                g_s3p1_pass = S3P1_GEN;
                if (static_inline_body_can_be_buffered(s) ||
                    plain_static_body_can_be_buffered(s, name)) {
                    EmitSink saved_sink;

                    s->deferred_body_file = tmpfile();
                    if (s->deferred_body_file == NULL)
                        fatal("cannot create deferred body temp file");
                    saved_sink = g_emit_sink;
                    g_emit_sink.stream = s->deferred_body_file;
                    g_emit_sink.purpose = EMIT_SINK_DEFERRED;
                    g_inline_body_buffering++;
                    g_buffering_epoch++;
                    begin_function_mir(name, current_local_bytes);
                    process_compound();
                    check_frame_size();
                    check_undefined_user_labels();
                    finish_function_mir(0);
                    g_inline_body_buffering--;
                    g_emit_sink = saved_sink;
                } else {
                    /* main() with no parameters is entered directly as
                     * __mrun (see begin_function_mir). */
                    g_mrun_is_main =
                        strcmp(name, "main") == 0 &&
                        ((s->has_proto && s->proto_nargs == 0) ||
                         (!s->has_proto && pre_params_nlocals == 0));
                    begin_function_mir(name, current_local_bytes);
                    g_mrun_is_main = 0;
                    process_compound();
                    check_frame_size();
                    check_undefined_user_labels();
                    finish_function_mir(strcmp(name, "main") == 0 &&
                                           (type & 15) == TYPE_INT &&
                                           type_ptr_depth(type) == 0);
                }
                g_s3p1_pass = S3P1_OUT;
                s3p1_func_end();
                nenum_consts = saved_nenum_consts;
                enum_file_count = 0;

                /* Emit the __mrun shim that start: dispatches to when main
                 * takes argc/argv.  When main has no args, __mrun is a second
                 * label on main itself, so nothing references
                 * __build_argv/__argc/argv and dccrtlstrip drops those runtime
                 * blocks (~350 bytes). */
                if (strcmp(name, "main") == 0) {
                    int has_args = !((s->has_proto  && s->proto_nargs == 0) ||
                                     (!s->has_proto && pre_params_nlocals == 0));
                    g_main_has_args = has_args;
                    if (has_args) {
                        fprintf(g_emit_sink.stream,
                                "\n;@dcc.lto begin __mrun\n\tpublic __mrun\n");
                        fprintf(g_emit_sink.stream, "\textrn __build_argv\n");
                        fprintf(g_emit_sink.stream, "\textrn __argc\n");
                        fprintf(g_emit_sink.stream, "__mrun:\n");
                        fprintf(g_emit_sink.stream, "\tcall __build_argv\n");
                        fprintf(g_emit_sink.stream, "\tld hl,__bsse\n");
                        fprintf(g_emit_sink.stream, "\tpush hl\n");
                        fprintf(g_emit_sink.stream, "\tld hl,(__argc)\n");
                        fprintf(g_emit_sink.stream, "\tpush hl\n");
                        fprintf(g_emit_sink.stream, "\tcall _main\n");
                        fprintf(g_emit_sink.stream, "\tpop de\n");
                        fprintf(g_emit_sink.stream, "\tpop de\n");
                        fprintf(g_emit_sink.stream, "\tret\n");
                        fprintf(g_emit_sink.stream,
                                ";@dcc.lto end __mrun\n");
                    }
                }

                lex_restore(&_le);
                return;
            }

            /*
             * C89: a file-scope function declaration has external linkage even
             * without the 'extern' keyword.  Record it as a possible external,
             * but the M80 EXTRN is emitted only if actually referenced and not
             * later defined in this translation unit.
             */
            if (g_decl.is_static) {
                s->is_static = 1;
                s->needs_extrn = 0;
            } else if (!s->is_defined)
                s->needs_extrn = 1;

            if (accept(','))
                continue;
            expect(';');
            return;
        }

        {
            int total_count = 1;
            int first_dim = g_funcptr_decl_array_len;
            int base_size = type_size(type);
            int dim_count = 0;
            int dims[MAX_ARRAY_DIMS];
            int i;
            int inner_count;
            int object_size;

            for (i = 0; i < MAX_ARRAY_DIMS; ++i)
                dims[i] = 0;
            if (base_size <= 0)
                base_size = 2;

            /* `(*table[])(int)` is an array whose initializer gives the length. */
            if (g_funcptr_decl_array_len > 0 ||
                (direct_funcptr_decl && g_funcptr_decl_is_array)) {
                total_count = g_funcptr_decl_array_len;
                dim_count = 1;
                dims[0] = g_funcptr_decl_array_len;
            }
            g_funcptr_decl_array_len = 0;

            while (g_lex.tok.kind == '[') {
                int d;
                next_token();
                if (g_lex.tok.kind == ']') {
                    d = 0;
                    next_token();
                } else {
                    d = parse_typed_array_bound_expr();
                    expect(']');
                }
                if (dim_count < MAX_ARRAY_DIMS) {
                    dims[dim_count++] = d;
                } else {
                    /* Array rank exceeds the supported maximum (C99/C11
                     * 5.2.4.1 guarantees at least 12); keep dim_count capped
                     * so dims[] is never indexed out of range. */
                    error_here("too many array dimensions");
                }
            }

            if (dim_count > 0) {
                if (dims[0] == 0)
                    dims[0] = declared_array_length(find_global(name));
                first_dim = dims[0];

                total_count = 1;
                for (i = 0; i < dim_count; ++i) {
                    if (dims[i] <= 0) {
                        total_count = 0;
                        break;
                    }
                    if (!target_size_multiply(total_count, dims[i], &total_count)) {
                        error_here("object size exceeds 16-bit address space");
                        break;
                    }
                }
            }

            arrlen = first_dim;
            if (arrlen == 0 && dim_count == 0 &&
                array_typedef.array_dim_count > 0 && !pointer_over_array_typedef) {
                total_count = 1;
                for (i = 0; i < array_typedef.array_dim_count; ++i) {
                    dims[i] = array_typedef.array_dims[i];
                    if (i == 0 && dims[0] == 0)
                        dims[0] = declared_array_length(find_global(name));
                    ++dim_count;
                    if (!target_size_multiply(total_count, dims[i], &total_count))
                        total_count = 0;
                }
                arrlen = dims[0];
                first_dim = dims[0];
            } else if (dim_count > 0 && array_typedef.array_dim_count > 0 &&
                       !pointer_over_array_typedef &&
                       dim_count < MAX_ARRAY_DIMS) {
                /* `ARR2 table[2]` where `typedef T ARR2[N]` composes the
                 * typedef's own array length as an extra trailing dimension,
                 * so the declaration behaves exactly like `T table[2][N]` (a
                 * typedef name is just another spelling of its type - C89
                 * 6.5.6).  Without this the typedef's dimension is silently
                 * dropped and only this declarator's own `[2]` survives. */
                for (i = 0; i < array_typedef.array_dim_count &&
                            dim_count < MAX_ARRAY_DIMS; ++i) {
                    dims[dim_count++] = array_typedef.array_dims[i];
                    if (!target_size_multiply(total_count,
                                              array_typedef.array_dims[i],
                                              &total_count)) {
                        error_here("object size exceeds 16-bit address space");
                        total_count = 0;
                    }
                }
            }

            if (ct_audit_enabled()) {
                if (dim_count > 0)
                    ct_audit("global", name, ctype, type, dims, dim_count);
                else
                    ct_audit("global", name, ctype, type, g_ptr_array_dims, g_ptr_array_dim_count);
            }

            inner_count = 1;
            if (dim_count > 1) {
                for (i = 1; i < dim_count; ++i) {
                    if (dims[i] <= 0) {
                        inner_count = 1;
                        break;
                    }
                    if (!target_size_multiply(inner_count, dims[i], &inner_count))
                        break;
                }
            }

            object_size = 0;
            if (total_count > 0 &&
                !target_size_multiply(total_count, base_size, &object_size)) {
                error_here("object size exceeds 16-bit address space");
                total_count = 0;
            }

            if (g_decl.is_extern) {
                int already_declared = (find_global(name) != NULL);
                check_global_symbol_kind(name, 0);
                s = add_global(name, type, SC_EXTERN);
                s->ctype = ct_is_kept(ctype) ? ctype : 0;
                s->is_volatile = object_is_volatile;
                s->pointee_is_volatile = pointee_is_volatile;
                s->pointee_volatile_mask = volatile_mask;
                copy_funcptr_prototype_to_sym(s, direct_funcptr_decl);
                /* Keep the same array-shape metadata as a definition.  The
                 * expression parser needs it immediately for declarations
                 * such as `extern fn_ptr dispatch[];`: without is_array and
                 * elem_size, dispatch[i] is lowered as indexing the pointed-to
                 * function's return type (void in particular has size zero),
                 * rather than indexing a table of two-byte function pointers.
                 * A later definition cannot repair functions already parsed. */
                if (dim_count > 0 || arrlen || total_count == 0) {
                    s->is_array = 1;
                    s->array_len = arrlen;
                    s->dim_count = dim_count;
                    for (i = 0; i < MAX_ARRAY_DIMS; ++i)
                        s->dims[i] = (i < dim_count) ? dims[i] : 0;

                    if (dim_count > 1) {
                        if (!target_size_multiply(inner_count, base_size,
                                                  &s->elem_size))
                            s->elem_size = 0;
                    } else
                        s->elem_size = base_size;
                    if (s->elem_size <= 0)
                        s->elem_size = 2;
                } else if (g_ptr_array_dim_count > 0) {
                    int pi;
                    s->elem_size = g_ptr_array_elem_size;
                    s->dim_count = g_ptr_array_dim_count;
                    for (pi = 0; pi < MAX_ARRAY_DIMS; ++pi)
                        s->dims[pi] = pi < g_ptr_array_dim_count
                            ? g_ptr_array_dims[pi] : 0;
                }
                g_ptr_array_dim_count = 0;
                g_ptr_array_elem_size = 0;
                if (!already_declared && !asm_name_is_internal_public(name))
                    s->needs_extrn = 1;
                else if (asm_name_is_internal_public(name))
                    s->needs_extrn = 0;

                /* Extern declarations may also be declarator lists:
                 *     extern int a, *b, f(void);
                 * Do not skip to ';' after the first one. */
                if (accept(','))
                    continue;
                expect(';');
                return;
            }

            check_global_symbol_kind(name, 0);
            s = add_global(name, type, SC_GLOBAL);
            s->ctype = ct_is_kept(ctype) ? ctype : 0;
            copy_funcptr_prototype_to_sym(s, direct_funcptr_decl);
            if (s->storage == SC_EXTERN)
                s->storage = SC_GLOBAL;
            s->is_defined = 1;
            s->needs_extrn = 0;
            s->is_volatile = object_is_volatile;
            s->pointee_is_volatile = pointee_is_volatile;
            s->pointee_volatile_mask = volatile_mask;
            if (g_decl.is_static)
                s->is_static = 1;

            if (dim_count > 0 || arrlen || total_count == 0) {
                s->is_array = 1;
                s->array_len = arrlen;
                s->dim_count = dim_count;
                for (i = 0; i < MAX_ARRAY_DIMS; ++i)
                    s->dims[i] = (i < dim_count) ? dims[i] : 0;

                if (dim_count > 1) {
                    if (!target_size_multiply(inner_count, base_size, &s->elem_size))
                        s->elem_size = 0;
                } else
                    s->elem_size = base_size;
                if (s->elem_size <= 0) s->elem_size = 2;


                if (total_count > 0)
                    s->size = object_size;
                else
                    s->size = 0;
            } else if (g_ptr_array_dim_count > 0) {
                int pi;
                s->elem_size = g_ptr_array_elem_size;
                s->dim_count = g_ptr_array_dim_count;
                for (pi = 0; pi < MAX_ARRAY_DIMS; ++pi)
                    s->dims[pi] = (pi < g_ptr_array_dim_count) ? g_ptr_array_dims[pi] : 0;
            }
            g_ptr_array_dim_count = 0;
            g_ptr_array_elem_size = 0;

            parse_global_init_list(s);
        }

        if (accept(','))
            continue;

        expect(';');
        done = 1;
    }
    /* The file ended inside the declaration (`int *p,` or `unsigned`). */
    if (!done)
        error_here("identifier expected");
}

void add_predefined_extern(const char *name, int type, int storage)
{
    struct Sym *s;

    s = add_global(name, type, storage);
    if (!asm_name_is_internal_public(name))
        s->needs_extrn = 1;
}

void parse_translation_unit(void)
{
    static const TypedefParseState no_typedef;

    emit("\t; dcc stage-1d output\n\n      cseg\n");

    /*
     * Do not predeclare C library/runtime functions here.  In C89, file-scope
     * prototypes in headers already have external linkage even without the
     * 'extern' keyword; parse_function_or_global() records those prototypes.
     * If no prototype is visible, call codegen can still create an implicit
     * extern function symbol.  M80 EXTRN records are deferred until end of
     * translation unit and only emitted for symbols that were actually used and
     * not defined here.
     */

    /* Predefined linker-visible bounds of the final app's BSS.
     * Compile-only helper modules must not define or reference these, or
     * multiple independently compiled modules will collide at link time. */
    if (!opt_module) {
        add_global("__bssb", TYPE_CHAR, SC_EXTERN);
        add_global("__bsse", TYPE_CHAR, SC_EXTERN);
        add_global("__hstart", TYPE_CHAR, SC_EXTERN);
        add_global("__data_end", TYPE_CHAR, SC_EXTERN);
    }

    add_predefined_extern("stdin", TYPE_INT, SC_EXTERN);
    add_predefined_extern("stdout", TYPE_INT, SC_EXTERN);
    add_predefined_extern("stderr", TYPE_INT, SC_EXTERN);
    add_predefined_extern("errno", TYPE_INT, SC_EXTERN);

    next_token();

    while (g_lex.tok.kind != TOK_EOF) {
        g_frame.nlocals = 0;    /* the parameters of the last prototype or function */
        if (g_lex.tok.kind == TOK_STATIC_ASSERT) {
            parse_static_assert_decl();
        } else if (g_lex.tok.kind == TOK_TYPEDEF) {
            parse_typedef_decl();
        } else if (starts_type()) {
            int t;
            g_decl.is_extern = 0;
            g_decl.is_static = 0;
            g_decl.is_inline = 0;
            g_decl.is_noreturn = 0;
            g_decl.is_const = 0;
            t = parse_base_type();
            if (g_lex.tok.kind == ';') {
                next_token();
            } else {
                parse_function_or_global(t);
            }
        } else if (g_lex.tok.kind == TOK_ID && is_unsupported_target_type_name(g_lex.tok.text)) {
            int t;
            g_decl.is_extern = 0;
            g_decl.is_static = 0;
            g_decl.is_inline = 0;
            g_decl.is_noreturn = 0;
            g_decl.is_const = 0;
            t = parse_base_type();
            if (g_lex.tok.kind == ';')
                next_token();
            else
                parse_function_or_global(t);
        } else if (g_lex.tok.kind == TOK_ID) {
            /* C89: implicit int return type for function definition/declaration. */
            g_decl.is_extern = 0;
            g_decl.is_static = 0;
            g_decl.is_inline = 0;
            g_decl.is_noreturn = 0;
            g_decl.is_const = 0;
            g_base_ctype = ct_from_code(TYPE_INT);
            typedef_parse_restore(&no_typedef);
            parse_function_or_global(TYPE_INT);
        } else {
            error_here("external declaration expected");
            next_token();
        }
    }
}
