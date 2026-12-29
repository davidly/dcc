/**
 * @file dcc_array_narrow.c
 * @brief Proves when selected local integers can use unsigned-byte storage.
 *
 * @par Role
 * Conservatively analyzes function-local ASTs for bounded writes, dependency
 * groups, alias escape, simple call results, and exact counting-loop shapes.
 * It covers eligible arrays, register scalars, and for-loop counters and
 * declines unknown, recursive, aliased, or over-limit cases.
 *
 * @par Key entry points
 * narrow_array_is_byte_safe(), narrow_scalar_is_byte_safe(), and
 * narrow_for_counter_is_byte_safe().
 *
 * @par Boundary
 * This module proves safety only; callers choose storage and perform normal
 * byte lowering. It neither mutates the source tree nor emits a production
 * function body.
 */

#include "dcc.h"
#include "dcc_ast.h"
#include "dcc_ast_internal.h"
#include "dcc_preproc_internal.h"

#define MAX_NARROW_GROUP 16
#define MAX_NARROW_CALL_DEPTH 16
#define NARROW_TARGET_BOUND 255
#define NARROW_FAIL(st) do { (st)->ok = 0; } while (0)

struct NarrowGroup {
    char names[MAX_NARROW_GROUP][64];
    int is_array[MAX_NARROW_GROUP];
    int shared[MAX_NARROW_GROUP];   /* can change unseen: no fact lasts */
    int counts[MAX_NARROW_GROUP];   /* a loop can bound it as its counter */
    int needed[MAX_NARROW_GROUP];   /* its size matters, not only its sign */
    int n;
};

static void narrow_copy_name(char *dst, size_t dstsz, const char *src)
{
    size_t len = strlen(src);
    if (len > dstsz - 1)
        len = dstsz - 1;
    memcpy(dst, src, len);
    dst[len] = 0;
}

static int narrow_group_index(struct NarrowGroup *g, const char *name)
{
    int i;
    for (i = 0; i < g->n; ++i)
        if (!strcmp(g->names[i], name))
            return i;
    return -1;
}

static int narrow_group_add(struct NarrowGroup *g, const char *name, int is_array)
{
    int i;
    i = narrow_group_index(g, name);
    if (i >= 0)
        return i;
    if (g->n >= MAX_NARROW_GROUP)
        return -1;
    narrow_copy_name(g->names[g->n], sizeof(g->names[g->n]), name);
    g->is_array[g->n] = is_array;
    return g->n++;
}

/* A no-argument, single-return-statement function, for recursively
 * bounding a call like rndrm(). Mirrors the same "simple substitution body"
 * shape already recognized for static inline functions, but this walk is
 * independent of (and does not require) the inline machinery - it works for
 * any such function, static inline or not. */
static struct Sym *narrow_get_noarg_function(const char *fname)
{
    struct Sym *fn;

    fn = find_global(fname);
    if (fn == NULL || fn->storage != SC_FUNC || fn->narrow_return_expr == NULL)
        return NULL;
    return fn;
}

/* Calls in captured return expressions may be directly or mutually recursive.
 * A cycle cannot prove a finite bound, so decline it rather than recursively
 * walking until the host stack overflows. The depth cap is defensive for a
 * long acyclic chain; declining only loses an optimization. */
static struct Sym *g_narrow_call_stack[MAX_NARROW_CALL_DEPTH];
static int g_narrow_call_depth;

/* A guard fact recording that, at the current point in the walk, `name` is
 * known to be strictly greater than `min_exclusive` - e.g. {N, 9} inside
 * `while (N > 9) { ... }`. Every group member implicitly has min_exclusive
 * -1 (i.e. >= 0, the ordinary nonneg hypothesis) even with no facts in
 * scope; entries here only ever *tighten* that. */
struct NarrowFacts {
    char names[8][64];
    int min_exclusive[8];
    int n;
};

static int narrow_facts_min(struct NarrowFacts *f, const char *name)
{
    int i;
    for (i = 0; i < f->n; ++i)
        if (!strcmp(f->names[i], name))
            return f->min_exclusive[i];
    return -1;
}

/* Replaces what is known of `name`; a negative bound forgets it. A full table
 * only loses facts. */
static void narrow_facts_set(struct NarrowFacts *f, const char *name, int min_exclusive)
{
    int i;

    for (i = 0; i < f->n && strcmp(f->names[i], name) != 0; ++i)
        ;
    if (min_exclusive < 0) {
        if (i < f->n) {
            --f->n;
            memmove(f->names[i], f->names[f->n], sizeof(f->names[i]));
            f->min_exclusive[i] = f->min_exclusive[f->n];
        }
        return;
    }
    if (i == f->n) {
        if (f->n >= 8)
            return;
        narrow_copy_name(f->names[f->n++], sizeof(f->names[0]), name);
    }
    f->min_exclusive[i] = min_exclusive;
}

static int narrow_name_modified_in(const struct AstNode *n, const char *name);

/* Forgets the facts about every name that `tree` writes. */
static void narrow_facts_forget(struct NarrowFacts *f, const struct AstNode *tree)
{
    int i = 0;

    while (i < f->n)
        if (narrow_name_modified_in(tree, f->names[i]))
            narrow_facts_set(f, f->names[i], -1);
        else
            ++i;
}

/* Set once per verification call so narrow_expr_bound's '-' rule (the only
 * rule that needs a numeric fact rather than just group membership) can
 * consult the facts active at that exact point in the walk, without
 * threading a new parameter through the whole recursive rule engine. NULL
 * outside of a walk (e.g. nothing sets it before the top-level entry
 * point's own bookkeeping) makes '-' simply decline, the safe default. */
static struct NarrowFacts *g_narrow_active_facts;

/* A bound is held up to this limit, which is over every bound that passes, so
 * that a product of two bounds never overflows. */
#define NARROW_BOUND_LIMIT 0x7fffffffL

static long narrow_bound_clip(long long bound)
{
    return bound > NARROW_BOUND_LIMIT ? NARROW_BOUND_LIMIT : (long)bound;
}

/* The largest value that an object of `type` holds without a change of its
 * value; of a word that is not narrowed, its sign matters to a '%' or '/'. */
static long narrow_type_max(int type)
{
    if (type_ptr_depth(type) != 0)
        return 0;
    switch (type & 15) {
    case TYPE_BOOL: return 1;
    case TYPE_CHAR: return (type & TYPE_UNSIGNED) != 0 ? 255 : 127;
    case TYPE_INT:  return (type & TYPE_UNSIGNED) != 0 ? 65535L : 32767;
    case TYPE_LONG: return NARROW_BOUND_LIMIT - 1;
    default:        return 0;
    }
}

/* The type of an object or of an element of it, as `n` names it. */
static int narrow_object_type(const struct AstNode *n)
{
    int is_element = n->kind == AST_INDEX;
    const struct Sym *symbol;

    if (is_element)
        n = n->a;
    symbol = n != NULL && n->kind == AST_IDENT ? ast_ident_symbol(n) : NULL;
    if (symbol == NULL)
        return TYPE_VOID;
    return is_element && !symbol->is_array ? type_decay_ptr(symbol->type) : symbol->type;
}

/* Whether a block declares `n` extern, so that other code can write it; only
 * its type can bound it then. */
static int narrow_is_open_extern(const struct AstNode *n, int is_array)
{
    const struct AstBoundDecl *bound = ast_bind_decl(n->decl_id);

    return bound != NULL && bound->r.is_extern &&
           !narrow_dep_is_unsigned_byte(&bound->view, is_array);
}

/* Proves that the value of `n` is in [0, *bound], if every member of the group
 * is in [0, 255] where its size matters and not negative elsewhere. */
static int narrow_expr_bound(const struct AstNode *n, struct NarrowGroup *g, long *bound)
{
    long ab, bb;
    int idx;

    if (n == NULL)
        return 0;

    switch (n->kind) {
    case AST_INT_LIT:
        if (n->ival < 0)
            return 0;
        *bound = narrow_bound_clip(n->ival);
        return 1;

    case AST_IDENT:
        idx = narrow_group_index(g, n->sval);
        *bound = NARROW_TARGET_BOUND;
        return idx >= 0 && !g->is_array[idx] && !narrow_is_open_extern(n, 0);

    case AST_INDEX:
        /* The index does not matter to the value that is read. */
        if (n->a == NULL || n->a->kind != AST_IDENT)
            return 0;
        idx = narrow_group_index(g, n->a->sval);
        *bound = NARROW_TARGET_BOUND;
        return idx >= 0 && g->is_array[idx] && !narrow_is_open_extern(n->a, 1);

    case AST_BINARY:
        if (n->op == '+' || n->op == '*') {
            if (!narrow_expr_bound(n->a, g, &ab) || !narrow_expr_bound(n->b, g, &bb))
                return 0;
            *bound = narrow_bound_clip(n->op == '+' ? (long long)ab + bb : (long long)ab * bb);
            return 1;
        }
        if (n->op == '/') {
            /* A division only shrinks a dividend that is not negative; the
             * divisor is a member, so not negative, and not 0 either. */
            return n->b != NULL && n->b->kind == AST_IDENT &&
                   narrow_expr_bound(n->b, g, &bb) && narrow_expr_bound(n->a, g, bound);
        }
        if (n->op == '%') {
            /* Less than the divisor, and not negative if the dividend is not. */
            if (!narrow_expr_bound(n->a, g, &ab) || !narrow_expr_bound(n->b, g, &bb) || bb <= 0)
                return 0;
            *bound = bb - 1;
            return 1;
        }
        if (n->op == '-' && n->a != NULL && n->a->kind == AST_IDENT &&
            n->b != NULL && n->b->kind == AST_INT_LIT) {
            /* Needs a fact that the member is at least as large as the literal:
             * a loop guard, or the constant it was just set to. */
            int fmin;

            if (g_narrow_active_facts == NULL || !narrow_expr_bound(n->a, g, bound))
                return 0;
            fmin = narrow_facts_min(g_narrow_active_facts, n->a->sval);
            return fmin >= 0 && n->b->ival >= 0 && n->b->ival <= (long)fmin + 1;
        }
        return 0;

    case AST_CALL: {
        struct Sym *fn;
        struct NarrowGroup empty;
        int i;
        int bounded;

        if (n->a == NULL || n->a->kind != AST_IDENT || n->list_len != 0)
            return 0;
        fn = narrow_get_noarg_function(n->a->sval);
        if (fn == NULL || ast_ident_symbol(n->a) != fn || g_narrow_call_depth >= MAX_NARROW_CALL_DEPTH)
            return 0;
        for (i = 0; i < g_narrow_call_depth; ++i)
            if (g_narrow_call_stack[i] == fn)
                return 0;
        /* No name of the caller means anything in the callee, which has no
         * parameters: its result must stand on its own. */
        empty.n = 0;
        g_narrow_call_stack[g_narrow_call_depth++] = fn;
        bounded = narrow_expr_bound(fn->narrow_return_expr, &empty, bound);
        g_narrow_call_depth--;
        return bounded && *bound <= narrow_type_max(fn->type);
    }

    default:
        return 0;
    }
}

/* Does `cond` recognizably establish `name > K` for some nonneg literal K,
 * for the duration of whatever it guards (a while/for body, or a for's own
 * increment clause)? Only the two textual orderings `name > K` / `K < name`
 * are recognized. */
static int narrow_cond_lower_bounds(const struct AstNode *cond, const char *name, int *out_min)
{
    if (cond == NULL || cond->kind != AST_BINARY)
        return 0;
    if (cond->op == '>' && cond->a != NULL && cond->a->kind == AST_IDENT &&
        !strcmp(cond->a->sval, name) && cond->b != NULL && cond->b->kind == AST_INT_LIT &&
        cond->b->ival >= 0 && cond->b->ival <= 32767) {
        *out_min = (int)cond->b->ival;
        return 1;
    }
    if (cond->op == '<' && cond->b != NULL && cond->b->kind == AST_IDENT &&
        !strcmp(cond->b->sval, name) && cond->a != NULL && cond->a->kind == AST_INT_LIT &&
        cond->a->ival >= 0 && cond->a->ival <= 32767) {
        *out_min = (int)cond->a->ival;
        return 1;
    }
    return 0;
}

/* Does `cond` recognizably establish `name < K` (strict) for some positive
 * literal K? Used only for the narrow "for (name = 0; name < K; name++)"
 * shape in the AST_FOR case below - the one place this engine bounds an
 * increment from above at all (see narrow_increment_target's comment on why
 * it declines everywhere else). Only the two textual orderings `name < K` /
 * `K > name` are recognized, and deliberately NOT `<=`/`>=`: that one-off
 * difference is exactly the shape of the real, previously-reproduced bug
 * narrow_increment_target's comment describes (K==255 with `<=` lets the
 * counter reach 256, wrapping an unsigned char back to 0 and never exiting)
 * - out of scope by construction here, not by a fallible arithmetic
 * adjustment. */
static int narrow_cond_upper_bounds_lt(const struct AstNode *cond, const char *name, int *out_max)
{
    if (cond == NULL || cond->kind != AST_BINARY)
        return 0;
    if (cond->op == '<' && cond->a != NULL && cond->a->kind == AST_IDENT &&
        !strcmp(cond->a->sval, name) && cond->b != NULL && cond->b->kind == AST_INT_LIT &&
        cond->b->ival > 0 && cond->b->ival <= 32767) {
        *out_max = (int)cond->b->ival;
        return 1;
    }
    if (cond->op == '>' && cond->b != NULL && cond->b->kind == AST_IDENT &&
        !strcmp(cond->b->sval, name) && cond->a != NULL && cond->a->kind == AST_INT_LIT &&
        cond->a->ival > 0 && cond->a->ival <= 32767) {
        *out_max = (int)cond->a->ival;
        return 1;
    }
    return 0;
}

/* Is `n` a decrement (`--X`/`X--`) of a plain identifier, and if so, which
 * name? Returns NULL if not a decrement of a bare identifier. */
static const char *narrow_decrement_target(const struct AstNode *n)
{
    if (n == NULL)
        return NULL;
    if (n->kind == AST_UNARY && n->op == TOK_DEC && n->a != NULL && n->a->kind == AST_IDENT)
        return n->a->sval;
    if (n->kind == AST_POSTFIX && n->op == TOK_DEC && n->a != NULL && n->a->kind == AST_IDENT)
        return n->a->sval;
    return NULL;
}

/* Is `n` an increment (`++X`/`X++`) of a plain identifier, and if so,
 * which name? Mirrors narrow_decrement_target. Unlike a decrement (which
 * has a recognized self-guarding "counts down to a known floor" idiom),
 * this engine has no rule anywhere that bounds an increment from above -
 * it only ever tracks lower bounds from loop guards (see
 * narrow_cond_lower_bounds). Every caller of this function must therefore
 * treat a match as an unconditional decline, never something to verify
 * further. */
static const char *narrow_increment_target(const struct AstNode *n)
{
    if (n == NULL)
        return NULL;
    if (n->kind == AST_UNARY && n->op == TOK_INC && n->a != NULL && n->a->kind == AST_IDENT)
        return n->a->sval;
    if (n->kind == AST_POSTFIX && n->op == TOK_INC && n->a != NULL && n->a->kind == AST_IDENT)
        return n->a->sval;
    return NULL;
}

#define MAX_NARROW_WRITES 48

struct NarrowWrite {
    char name[64];
    int is_array;
    int type;                  /* of the object */
    const struct AstNode *rhs;
    struct NarrowFacts facts;  /* snapshot of facts active when recorded, for
                                * narrow_expr_bound's '-' rule during final
                                * verification (see g_narrow_active_facts) */
};

struct NarrowWalkState {
    struct NarrowGroup *group;
    const struct AstNode *scope;
    struct NarrowWrite writes[MAX_NARROW_WRITES];
    int has_entry;  /* the scope has a label or a case */
    int nwrites;
    int nseen;      /* writes to members this walk understands, see narrow_count_writes */
    int ok;
    /* Discovery-phase walks (the group is still growing) must not fail
     * just because some name isn't a group member yet or lacks a guard
     * fact yet - the same statement is re-walked, with a larger group and
     * fresh facts, once fixpoint discovery adds it. Only structurally
     * unsupported shapes (compound assignment, wrong array-ness, an
     * unrecognized preceding-statement shape) fail regardless of this
     * flag. The final verification walk (once the group is stable) runs
     * with this cleared, so anything still unresolved at that point is a
     * genuine decline. */
    int discovery;
};

static void narrow_record_write(struct NarrowWalkState *st, const char *name, int is_array,
                                int type, const struct AstNode *rhs,
                                const struct NarrowFacts *facts)
{
    if (st->nwrites >= MAX_NARROW_WRITES) {
        NARROW_FAIL(st);
        return;
    }
    narrow_copy_name(st->writes[st->nwrites].name, sizeof(st->writes[st->nwrites].name), name);
    st->writes[st->nwrites].is_array = is_array;
    st->writes[st->nwrites].type = type;
    st->writes[st->nwrites].rhs = rhs;
    st->writes[st->nwrites].facts = *facts;
    st->nwrites++;
}

static void narrow_walk_seq(struct NarrowWalkState *st, const struct AstNode *body,
                            struct NarrowFacts *facts);

/* The member that `target` of a write is, or an element of; -1 if none. */
static int narrow_write_target(struct NarrowGroup *g, const struct AstNode *target)
{
    while (target != NULL && target->kind == AST_INDEX)
        target = target->a;
    return target != NULL && target->kind == AST_IDENT ? narrow_group_index(g, target->sval) : -1;
}

/* `a[i]++`, `a[i] += V` and the like, inside an expression. No rule bounds
 * them, but they do not stop the narrowing of an array yet: BUG-376. */
static int narrow_is_element_update(const struct AstNode *n)
{
    return n->a != NULL && n->a->kind == AST_INDEX &&
           (n->kind == AST_ASSIGN ? n->op != '='
                                  : (n->kind == AST_UNARY || n->kind == AST_POSTFIX) &&
                                    (n->op == TOK_INC || n->op == TOK_DEC));
}

/* Counts all writes to members in a tree. The walk understands few shapes; a
 * proof holds only if it has met every write. */
static int narrow_count_writes(const struct AstNode *n, struct NarrowGroup *g)
{
    int count;
    int i;

    if (n == NULL)
        return 0;
    count = (n->kind == AST_ASSIGN ||
             ((n->kind == AST_UNARY || n->kind == AST_POSTFIX) &&
              (n->op == TOK_INC || n->op == TOK_DEC))) && !narrow_is_element_update(n) &&
            narrow_write_target(g, n->a) >= 0;
    count += narrow_count_writes(n->a, g) + narrow_count_writes(n->b, g) +
             narrow_count_writes(n->c, g) + narrow_count_writes(n->d, g);
    for (i = 0; i < n->list_len; ++i)
        count += narrow_count_writes(n->list[i], g);
    return count;
}

/* Can a jump from outside reach the inside of a statement? The cases of a switch
 * in it do not count, except with NARROW_ANY_CASE. */
enum { NARROW_IN_SWITCH = 1, NARROW_ANY_CASE = 2 };

static int narrow_has_entry(const struct AstNode *n, int in_switch)
{
    int i;

    if (n == NULL)
        return 0;
    if (n->kind == AST_LABEL ||
        (in_switch != NARROW_IN_SWITCH && (n->kind == AST_CASE || n->kind == AST_DEFAULT)))
        return 1;
    if (n->kind == AST_SWITCH && in_switch == 0)
        in_switch = NARROW_IN_SWITCH;
    if (narrow_has_entry(n->a, in_switch) || narrow_has_entry(n->b, in_switch) ||
        narrow_has_entry(n->c, in_switch) || narrow_has_entry(n->d, in_switch))
        return 1;
    for (i = 0; i < n->list_len; ++i)
        if (narrow_has_entry(n->list[i], in_switch))
            return 1;
    return 0;
}

static int narrow_count_name(const struct AstNode *n, const char *name)
{
    int count;
    int i;

    if (n == NULL)
        return 0;
    count = (n->kind == AST_IDENT && !strcmp(n->sval, name)) +
            narrow_count_name(n->a, name) + narrow_count_name(n->b, name) +
            narrow_count_name(n->c, name) + narrow_count_name(n->d, name);
    for (i = 0; i < n->list_len; ++i)
        count += narrow_count_name(n->list[i], name);
    return count;
}

/* Whether a declaration in the tree names `name`: its text is not in the tree. */
static int narrow_span_names(const struct AstNode *n, const char *name)
{
    int i;

    if (n == NULL)
        return 0;
    if (n->kind == AST_DECL)
        return ast_decl_span_names(n, name);
    if (narrow_span_names(n->a, name) || narrow_span_names(n->b, name) ||
        narrow_span_names(n->c, name) || narrow_span_names(n->d, name))
        return 1;
    for (i = 0; i < n->list_len; ++i)
        if (narrow_span_names(n->list[i], name))
            return 1;
    return 0;
}

/* Is fmin (a min_exclusive fact, or -1 if none) strong enough to guarantee
 * strictly positive (> 0), as opposed to merely nonneg (>= 0)? Only used to
 * validate the self-guarding while(--X)/while(X--) idiom, which needs the
 * stronger guarantee - see the AST_WHILE case below. */
static int narrow_is_strictly_positive_fact(int fmin)
{
    return fmin >= 0;
}

/* A bare expression that is not itself a statement - a for-loop's init or
 * post clause, or an ordinary expression-statement's expression. Handles
 * these shapes for a group member:
 *   - `X--` / `--X`: a guarded decrement (needs a lower-bound fact in scope
 *     for X already, from an enclosing while/for condition).
 *   - `X = Y--;` / `X = --Y;`: X takes Y's value (pre- or post-decrement
 *     respectively - both are bounded the same way, via Y's own group
 *     membership) while Y is separately decremented (same guard
 *     requirement as the bare-decrement case above).
 *   - `X = EXPR;` (any other RHS): recorded for later verification via
 *     narrow_expr_bound.
 *   - `X = Y = EXPR` and `A, B`: each part in turn.
 * Any other write to a member is not counted in nseen, so the proof fails. */
static void narrow_walk_bare_expr(struct NarrowWalkState *st, const struct AstNode *e,
                                  struct NarrowFacts *facts)
{
    const char *dec_name;
    int idx;

    if (e == NULL || !st->ok)
        return;

    if (e->kind == AST_COMMA) {
        narrow_walk_bare_expr(st, e->a, facts);
        narrow_facts_forget(facts, e->a);
        narrow_walk_bare_expr(st, e->b, facts);
        return;
    }

    dec_name = narrow_decrement_target(e);
    if (dec_name != NULL) {
        idx = narrow_group_index(st->group, dec_name);
        if (idx < 0 || st->group->is_array[idx])
            return; /* decrementing something outside our group: irrelevant */
        if (narrow_facts_min(facts, dec_name) < 0) {
            /* No guard in scope proving dec_name > (some K >= 0): cannot
             * show this decrement stays nonneg. */
            NARROW_FAIL(st);
        }
        st->nseen++;
        return;
    }

    {
        const char *inc_name = narrow_increment_target(e);
        if (inc_name != NULL) {
            idx = narrow_group_index(st->group, inc_name);
            if (idx >= 0) {
                /* No rule anywhere in this engine bounds an increment from
                 * above (see narrow_increment_target) - e.g. `for (i = 0;
                 * i <= SIZE; i++)` can carry i arbitrarily far past 255
                 * even though every write TO i "looks" like just 0. This
                 * was a real, reproduced bug: a plain incrementing loop
                 * counter got silently narrowed to unsigned char and wrapped,
                 * corrupting the loop entirely. Always decline. */
                NARROW_FAIL(st);
            }
            return;
        }
    }

    if (e->kind == AST_ASSIGN) {
        const char *target_name;
        int is_array;

        if (e->op != '=') {
            if (e->a != NULL && (e->a->kind == AST_IDENT || e->a->kind == AST_INDEX)) {
                const struct AstNode *base = (e->a->kind == AST_INDEX) ? e->a->a : e->a;
                if (base != NULL && base->kind == AST_IDENT &&
                    narrow_group_index(st->group, base->sval) >= 0)
                    NARROW_FAIL(st); /* compound assignment: not a recognized rule */
            }
            return;
        }

        if (e->a != NULL && e->a->kind == AST_IDENT) {
            target_name = e->a->sval;
            is_array = 0;
        } else if (e->a != NULL && e->a->kind == AST_INDEX &&
                   e->a->a != NULL && e->a->a->kind == AST_IDENT) {
            target_name = e->a->a->sval;
            is_array = 1;
        } else {
            return;
        }

        idx = narrow_group_index(st->group, target_name);
        if (idx < 0) {
            if (e->b != NULL && !narrow_is_element_update(e->b))
                narrow_walk_bare_expr(st, e->b, facts);
            return; /* assignment to something outside our group */
        }
        if (st->group->is_array[idx] != is_array) {
            NARROW_FAIL(st);
            return;
        }

        {
            const char *rhs_dec = narrow_decrement_target(e->b);
            if (rhs_dec != NULL) {
                /* `target = OTHER--;` / `target = --OTHER;`: two effects -
                 * target takes OTHER's value (pre- or post-, both bounded
                 * identically via OTHER's own group membership), and OTHER
                 * itself is decremented (same guard requirement as a bare
                 * decrement). If OTHER is not yet a discovered group
                 * member, do not fail here - record the write anyway (as
                 * OTHER's own identifier, so the dependency-discovery step
                 * finds it) and defer the guard check to a later fixpoint
                 * pass, once OTHER has been added and this same statement
                 * is walked again with it recognized. */
                int ridx = narrow_group_index(st->group, rhs_dec);
                if (ridx >= 0) {
                    if (st->group->is_array[ridx]) {
                        NARROW_FAIL(st);
                        return;
                    }
                    if (narrow_facts_min(facts, rhs_dec) < 0) {
                        NARROW_FAIL(st);
                        return;
                    }
                }
                st->nseen += 1 + (ridx >= 0);
                narrow_record_write(st, target_name, is_array, narrow_object_type(e->a), e->b->a, facts);
                return;
            }
        }

        st->nseen++;
        if (e->b != NULL && e->b->kind == AST_ASSIGN)
            narrow_walk_bare_expr(st, e->b, facts);
        /* The value of `Y = V` is that of V if Y can hold it: then Y is a
         * member whose own write proves this, or V is a small constant. */
        {
            const struct AstNode *value = e->b;
            int holds = 1;

            while (value != NULL && value->kind == AST_ASSIGN && value->op == '=' &&
                   value->a != NULL) {
                holds &= narrow_type_max(narrow_object_type(value->a)) >= NARROW_TARGET_BOUND ||
                         (value->b != NULL && value->b->kind == AST_INT_LIT &&
                          value->b->ival >= 0 && value->b->ival <= narrow_type_max(narrow_object_type(value->a)));
                value = value->b;
            }
            narrow_record_write(st, target_name, is_array, narrow_object_type(e->a), holds ? value : e->b, facts);
        }
        return;
    }

    /* Any other bare expression: only a concern if it references a group
     * member's address; the escape scan (run separately, see
     * try_narrow_int_array) already covers that across the whole scope. */
}

/* Adds what the condition of a loop says about a member. */
static void narrow_facts_guard(struct NarrowWalkState *st, struct NarrowFacts *facts,
                               const struct AstNode *cond)
{
    int min_ex;
    int i;

    for (i = 0; i < st->group->n; ++i)
        if (!st->group->shared[i] &&
            narrow_cond_lower_bounds(cond, st->group->names[i], &min_ex)) {
            if (min_ex > narrow_facts_min(facts, st->group->names[i]))
                narrow_facts_set(facts, st->group->names[i], min_ex);
            return;
        }
}

/* A single statement, with access to its immediate predecessor in the same
 * sequence (prev may be NULL) - needed only for the self-guarding
 * while(--X)/while(X--) case, which must look at "what was X set to just
 * before this loop". */
static void narrow_walk_stmt(struct NarrowWalkState *st, const struct AstNode *stmt,
                             const struct AstNode *prev, struct NarrowFacts *facts)
{
    if (stmt == NULL || !st->ok)
        return;

    switch (stmt->kind) {
    case AST_COMPOUND:
        narrow_walk_seq(st, stmt, facts);
        return;

    case AST_IF: {
        struct NarrowFacts saved;

        narrow_facts_forget(facts, stmt->a);
        saved = *facts;
        narrow_walk_stmt(st, stmt->b, NULL, facts);
        *facts = saved;
        narrow_walk_stmt(st, stmt->c, NULL, facts);
        *facts = saved;
        narrow_facts_forget(facts, stmt);
        return;
    }

    case AST_DOWHILE:
    case AST_SWITCH: {
        struct NarrowFacts saved;

        narrow_facts_forget(facts, stmt);
        saved = *facts;
        narrow_walk_stmt(st, stmt->b, NULL, facts);
        *facts = saved;
        return;
    }

    case AST_LABEL:
    case AST_CASE:
    case AST_DEFAULT:
        facts->n = 0;
        narrow_walk_stmt(st, stmt->b, NULL, facts);
        return;

    case AST_WHILE: {
        const char *dec_name;
        struct NarrowFacts saved;

        dec_name = narrow_decrement_target(stmt->a);
        if (dec_name != NULL && narrow_group_index(st->group, dec_name) >= 0) {
            /* Self-guarding count-down loop: safe only if dec_name is
             * already proven strictly positive by the statement right
             * before this loop (its own value entering the loop). The
             * shape check (is the preceding statement even the right
             * form?) is structural and never becomes true or false later,
             * so it always fails hard; the bound/fact checks depend on
             * OTHER group members being discovered yet, so during
             * discovery they only skip re-verification (still walking the
             * body, so nested writes are found) rather than failing the
             * whole analysis - the final strict pass enforces them. */
            long bound;
            int prev_min;
            const struct AstNode *rhs_for_bound;
            const char *prev_dec;
            int guard_ok;

            if (prev == NULL || prev->kind != AST_EXPR_STMT || prev->a == NULL ||
                prev->a->kind != AST_ASSIGN || prev->a->op != '=' ||
                prev->a->a == NULL || prev->a->a->kind != AST_IDENT ||
                strcmp(prev->a->a->sval, dec_name) != 0) {
                NARROW_FAIL(st);
                return;
            }
            /* Nothing else may set the counter in the loop, by a write or by a
             * jump into it. `while (X--)` leaves -1, so nothing may read it. */
            if (!st->group->counts[narrow_group_index(st->group, dec_name)] ||
                narrow_name_modified_in(stmt->b, dec_name) ||
                (st->has_entry && narrow_has_entry(stmt, 0)) ||
                (stmt->a->kind == AST_POSTFIX &&
                 (narrow_span_names(st->scope, dec_name) ||
                  narrow_count_name(st->scope, dec_name) !=
                      narrow_count_name(stmt, dec_name) + narrow_count_name(prev, dec_name)))) {
                NARROW_FAIL(st);
                return;
            }
            st->nseen++;

            /* prev->a->b (the preceding assignment's RHS) may itself be a
             * bundled decrement (`n = N--;`) rather than a plain
             * identifier - narrow_expr_bound has no AST_POSTFIX/AST_UNARY
             * case (it is not a value-bearing shape in general), so bound
             * the decremented identifier directly in that case, exactly
             * as narrow_walk_bare_expr already records it. */
            prev_dec = narrow_decrement_target(prev->a->b);
            rhs_for_bound = (prev_dec != NULL) ? prev->a->b->a : prev->a->b;

            guard_ok = narrow_expr_bound(rhs_for_bound, st->group, &bound);
            if (guard_ok) {
                /* The preceding assignment's RHS must itself be known
                 * strictly positive, not merely nonneg - a bare
                 * group-member hypothesis alone only gives nonneg. A
                 * plain copy (`n = N;`) and the bundled `n = N--;` shape
                 * both reduce to "look up N's own fact" here; a literal
                 * (`n = 5;`) is simplest of all - its own value IS the
                 * fact, encoded the same way narrow_seq_update_literal_fact
                 * would (min_exclusive = literal - 1), needing no lookup. */
                if (prev->a->b->kind == AST_IDENT)
                    prev_min = narrow_facts_min(facts, prev->a->b->sval);
                else if (prev_dec != NULL)
                    prev_min = narrow_facts_min(facts, prev_dec);
                else if (prev->a->b->kind == AST_INT_LIT)
                    prev_min = bound > 0 ? 0 : -1;
                else
                    prev_min = -1;
                guard_ok = narrow_is_strictly_positive_fact(prev_min);
            }
            if (!guard_ok && !st->discovery) {
                NARROW_FAIL(st);
                return;
            }
            /* Either validated, or still discovering (dependencies not
             * fully known this pass) - walk the body regardless, so
             * writes/dependencies inside it still get found. */
            narrow_facts_forget(facts, stmt);
            saved = *facts;
            narrow_walk_stmt(st, stmt->b, NULL, facts);
            *facts = saved;
            return;
        }

        narrow_facts_forget(facts, stmt);
        saved = *facts;
        narrow_facts_guard(st, facts, stmt->a);
        narrow_walk_stmt(st, stmt->b, NULL, facts);
        *facts = saved;
        return;
    }

    case AST_FOR: {
        struct NarrowFacts saved;
        struct NarrowFacts top;
        int max_ex;
        int inc_bounded;

        narrow_walk_bare_expr(st, stmt->a, facts);

        /* `for (i = 0; i < K; i++)`: the guard proves the increment can
         * never carry i past K, so - unlike every other increment in this
         * engine, which is always declined (see narrow_walk_bare_expr) -
         * this one narrow, structurally-verified shape validates the
         * increment inline instead of calling narrow_walk_bare_expr on it
         * (which would otherwise unconditionally decline it). The init
         * clause (`i = 0`) needs no special handling here: it is an
         * ordinary literal assignment, already proven nonneg-and-bounded by
         * the standard narrow_expr_bound path below. */
        inc_bounded = 0;
        {
            const char *inc_name = narrow_increment_target(stmt->c);
            if (inc_name != NULL) {
                int idx = narrow_group_index(st->group, inc_name);
                if (idx >= 0 && !st->group->is_array[idx] && st->group->counts[idx] &&
                    narrow_cond_upper_bounds_lt(stmt->b, inc_name, &max_ex) &&
                    max_ex <= NARROW_TARGET_BOUND &&
                    max_ex <= narrow_type_max(narrow_object_type(stmt->c->a)) &&
                    !narrow_name_modified_in(stmt->d, inc_name) &&
                    !(st->has_entry && narrow_has_entry(stmt->d, 0)))
                    inc_bounded = 1;
            }
        }

        narrow_facts_forget(facts, stmt);
        saved = *facts;
        narrow_facts_guard(st, facts, stmt->b);
        top = *facts;
        narrow_walk_stmt(st, stmt->d, NULL, facts);
        /* A `continue` reaches the third clause from any place of the body. */
        *facts = top;
        narrow_facts_forget(facts, stmt->d);
        if (st->has_entry && narrow_has_entry(stmt->d, 0))
            facts->n = 0;
        if (inc_bounded)
            st->nseen++;
        else
            narrow_walk_bare_expr(st, stmt->c, facts);
        *facts = saved;
        return;
    }

    case AST_EXPR_STMT:
        narrow_walk_bare_expr(st, stmt->a, facts);
        return;

    default:
        return;
    }
}

/* Updates the facts after a statement of a block: `X = LITERAL;` says what X is
 * until its next write, so `N = 209; n = N - 1;` proves n not negative, and a
 * decrement lowers what is known by one. */
static void narrow_seq_update_facts(struct NarrowWalkState *st, const struct AstNode *stmt,
                                    struct NarrowFacts *facts)
{
    const struct AstNode *e = stmt != NULL && stmt->kind == AST_EXPR_STMT ? stmt->a : NULL;
    const char *dec_name = narrow_decrement_target(e);
    int dec_min = -1;
    int idx;

    if (dec_name == NULL && e != NULL && e->kind == AST_ASSIGN && e->op == '=')
        dec_name = narrow_decrement_target(e->b);
    if (dec_name != NULL)
        dec_min = narrow_facts_min(facts, dec_name);
    narrow_facts_forget(facts, stmt);
    if (st->has_entry && narrow_has_entry(stmt, 0))
        facts->n = 0;
    if (dec_min > 0)
        narrow_facts_set(facts, dec_name, dec_min - 1);
    if (e != NULL && e->kind == AST_ASSIGN && e->op == '=' && e->a != NULL &&
        e->a->kind == AST_IDENT) {
        idx = narrow_group_index(st->group, e->a->sval);
        if (idx >= 0 && !st->group->shared[idx])
            narrow_facts_set(facts, e->a->sval,
                             e->b != NULL && e->b->kind == AST_INT_LIT && e->b->ival > 0 &&
                             e->b->ival <= 32767 ? (int)e->b->ival - 1 : -1);
    }
}

static void narrow_walk_seq(struct NarrowWalkState *st, const struct AstNode *body,
                            struct NarrowFacts *facts)
{
    int i;
    if (body == NULL || body->kind != AST_COMPOUND)
        return;
    for (i = 0; i < body->list_len && st->ok; ++i) {
        narrow_walk_stmt(st, body->list[i], (i > 0) ? body->list[i - 1] : NULL, facts);
        narrow_seq_update_facts(st, body->list[i], facts);
    }
}

/* Whether `n` is computed in signed words, where a value out of range cannot
 * occur in a valid program. */
static int narrow_is_word_value(const struct AstNode *n)
{
    switch (n->kind) {
    case AST_INT_LIT:
        return (n->type & 15) == TYPE_INT && (n->type & TYPE_UNSIGNED) == 0 && n->ival <= 32767;
    case AST_IDENT:
    case AST_INDEX:
        return narrow_type_max(narrow_object_type(n)) <= 32767;
    case AST_BINARY:
        return narrow_is_word_value(n->a) && narrow_is_word_value(n->b);
    default:
        return 0;
    }
}

/* Marks the members whose size, not only whose sign, goes into the value of
 * `n`: all but the dividend of a '%'. e.c's `x` in `a[n] = x % n;` and
 * `x = 10 * a[n-1] + x / n;` grows without a limit and is not marked. With
 * `wide_only`, for a value that is not narrowed itself, a signed word is left
 * out: it cannot exceed what the object holds, unless the arithmetic is wider. */
static int narrow_mark_needed(const struct AstNode *n, struct NarrowGroup *g, int wide_only)
{
    int idx;

    if (n == NULL)
        return 0;
    if (n->kind == AST_IDENT) {
        idx = narrow_group_index(g, n->sval);
        if (idx < 0 || g->needed[idx] || (wide_only && narrow_type_max(narrow_object_type(n)) <= 32767))
            return 0;
        g->needed[idx] = 1;
        return 1;
    }
    if (n->kind != AST_BINARY)
        return 0;
    if (n->op == '%')
        return narrow_mark_needed(n->b, g, wide_only);
    if (n->op == '/')
        return narrow_mark_needed(n->a, g, wide_only);
    wide_only = wide_only && narrow_is_word_value(n);
    return narrow_mark_needed(n->a, g, wide_only) | narrow_mark_needed(n->b, g, wide_only);
}

/* Does `name` appear anywhere at all in this subtree? Used only to check
 * under a `&` - any reference there is an escape regardless of shape. */
static int narrow_tree_references_name(const struct AstNode *n, const char *name)
{
    int i;
    if (n == NULL)
        return 0;
    if (n->kind == AST_IDENT && !strcmp(n->sval, name))
        return 1;
    if (narrow_tree_references_name(n->a, name) || narrow_tree_references_name(n->b, name) ||
        narrow_tree_references_name(n->c, name) || narrow_tree_references_name(n->d, name))
        return 1;
    for (i = 0; i < n->list_len; ++i)
        if (narrow_tree_references_name(n->list[i], name))
            return 1;
    return 0;
}

/* Whether all uses of `name` in the tree mean one object, which goes to
 * *symbol: the group and the facts are kept by name. */
static int narrow_is_one_object(const struct AstNode *n, const char *name,
                                const struct Sym **symbol, int *found)
{
    int i;

    if (n == NULL)
        return 1;
    if (n->kind == AST_IDENT && !strcmp(n->sval, name)) {
        const struct Sym *named = ast_ident_symbol(n);

        if (*found && named != *symbol)
            return 0;
        *symbol = named;
        *found = 1;
        return 1;
    }
    if (!narrow_is_one_object(n->a, name, symbol, found) ||
        !narrow_is_one_object(n->b, name, symbol, found) ||
        !narrow_is_one_object(n->c, name, symbol, found) ||
        !narrow_is_one_object(n->d, name, symbol, found))
        return 0;
    for (i = 0; i < n->list_len; ++i)
        if (!narrow_is_one_object(n->list[i], name, symbol, found))
            return 0;
    return 1;
}

/* Does `name` ever escape as a writable alias this analysis cannot see -
 * `&name` anywhere (scalars and arrays alike), or (arrays only) a bare
 * occurrence not immediately indexed, which decays to a pointer? A nested
 * declaration's initializer, and that of a compound literal, is not in the tree:
 * its text answers. */
static int narrow_name_escapes(const struct AstNode *n, const char *name, int is_array)
{
    int i;
    if (n == NULL)
        return 0;

    if (n->kind == AST_DECL)
        return ast_decl_span_may_write(n, name, is_array);
    if (n->kind == AST_COMPOUND_LITERAL)
        return ast_compound_literal_names(n, name);

    if (n->kind == AST_UNARY && n->op == '&' && narrow_tree_references_name(n->a, name))
        return 1;

    if (n->kind == AST_IDENT && !strcmp(n->sval, name))
        return is_array;

    if (is_array && n->kind == AST_INDEX && n->a != NULL && n->a->kind == AST_IDENT &&
        !strcmp(n->a->sval, name))
        return narrow_name_escapes(n->b, name, is_array);

    if (narrow_name_escapes(n->a, name, is_array) || narrow_name_escapes(n->b, name, is_array) ||
        narrow_name_escapes(n->c, name, is_array) || narrow_name_escapes(n->d, name, is_array))
        return 1;
    for (i = 0; i < n->list_len; ++i)
        if (narrow_name_escapes(n->list[i], name, is_array))
            return 1;
    return 0;
}

/* Collects identifiers referenced by `n` that are not yet in `known`, for
 * worklist-style dependency discovery. An AST_INDEX's base is recorded as
 * an array dependency; any other identifier as a scalar. A no-argument
 * call's own body is analyzed in isolation by narrow_expr_bound, so it
 * contributes no dependency here. */
static void narrow_collect_deps(const struct AstNode *n, struct NarrowGroup *known,
                                char deps[][64], int *dep_is_array, int *n_deps, int max_deps)
{
    int i;
    if (n == NULL || *n_deps >= max_deps)
        return;

    if (n->kind == AST_IDENT) {
        if (narrow_group_index(known, n->sval) < 0) {
            for (i = 0; i < *n_deps; ++i)
                if (!strcmp(deps[i], n->sval))
                    return;
            narrow_copy_name(deps[*n_deps], 64, n->sval);
            dep_is_array[*n_deps] = 0;
            (*n_deps)++;
        }
        return;
    }

    if (n->kind == AST_INDEX) {
        if (n->a != NULL && n->a->kind == AST_IDENT && narrow_group_index(known, n->a->sval) < 0) {
            int dup = 0;
            for (i = 0; i < *n_deps; ++i)
                if (!strcmp(deps[i], n->a->sval)) { dup = 1; break; }
            if (!dup && *n_deps < max_deps) {
                narrow_copy_name(deps[*n_deps], 64, n->a->sval);
                dep_is_array[*n_deps] = 1;
                (*n_deps)++;
            }
        }
        narrow_collect_deps(n->b, known, deps, dep_is_array, n_deps, max_deps);
        return;
    }

    if (n->kind == AST_CALL || n->kind == AST_VA_ARG)
        return;

    narrow_collect_deps(n->a, known, deps, dep_is_array, n_deps, max_deps);
    narrow_collect_deps(n->b, known, deps, dep_is_array, n_deps, max_deps);
}

/* Whether every value of `s`, or of an element when `is_array`, fits an
 * unsigned byte by its declared type alone. */
int narrow_dep_is_unsigned_byte(const struct Sym *s, int is_array)
{
    int type = s->type;

    if (is_array && !s->is_array)
        type = type_decay_ptr(type);
    return type_ptr_depth(type) == 0 &&
           ((type & 15) == TYPE_BOOL ||
            ((type & 15) == TYPE_CHAR && (type & TYPE_UNSIGNED) != 0));
}

enum NarrowTextHit {
    NARROW_TEXT_NONE,
    NARROW_TEXT_MENTION,
    NARROW_TEXT_MACRO,
    NARROW_TEXT_END
};

/* Reads raw source text in [from, to) as code, skipping comments, literals and
 * directives, and reports the first mention of `name` as an identifier (not a
 * member name). *depth tracks the braces crossed; with `stop_at_close` the walk
 * ends where *depth would drop below zero (NARROW_TEXT_END). With
 * `check_macros` a defined macro name is reported instead, because text the
 * lexer has not reached yet is not macro-expanded and cannot be trusted. */
static enum NarrowTextHit narrow_scan_text(const char *name, long from, long to, int *depth,
                                           int stop_at_close, int check_macros)
{
    size_t n = strlen(name);
    long lim = to < 0 || to > src_len ? src_len : to;
    long p = from;
    int bol = 0;
    char prev = 0;

    while (p < lim) {
        unsigned char c = (unsigned char)src[p];

        if (c == '\n') {
            bol = 1;
            ++p;
            continue;
        }
        if (c == ' ' || c == '\t' || c == '\r' || c == '\f' || c == '\v') {
            ++p;
            continue;
        }
        if (c == '#' && bol) {
            while (p < lim && src[p] != '\n') {
                if (src[p] == '\\' && p + 1 < lim)
                    ++p;
                ++p;
            }
            continue;
        }
        bol = 0;
        if (c == '/' && p + 1 < lim && (src[p + 1] == '*' || src[p + 1] == '/')) {
            if (src[p + 1] == '/') {
                while (p < lim && src[p] != '\n')
                    ++p;
            } else {
                p += 2;
                while (p + 1 < lim && !(src[p] == '*' && src[p + 1] == '/'))
                    ++p;
                p += 2;
            }
            continue;
        }
        if (c == '"' || c == '\'') {
            ++p;
            while (p < lim && src[p] != (char)c && src[p] != '\n') {
                if (src[p] == '\\')
                    ++p;
                ++p;
            }
            ++p;
            prev = (char)c;
            continue;
        }
        if (isalnum(c) || c == '_') {
            long q = p;
            int is_number = isdigit(c);

            while (q < lim && (isalnum((unsigned char)src[q]) || src[q] == '_' ||
                               (is_number && src[q] == '.')))
                ++q;
            if (!is_number) {
                size_t len = (size_t)(q - p);

                if (len == n && prev != '.' && memcmp(src + p, name, n) == 0)
                    return NARROW_TEXT_MENTION;
                if (check_macros && len < 64) {
                    char id[64];

                    memcpy(id, src + p, len);
                    id[len] = 0;
                    if (find_define(id) >= 0)
                        return NARROW_TEXT_MACRO;
                }
            }
            prev = 'a';
            p = q;
            continue;
        }
        if (c == '{') {
            ++*depth;
        } else if (c == '}') {
            --*depth;
            if (stop_at_close && *depth < 0)
                return NARROW_TEXT_END;
        }
        prev = (c == '>' && prev == '-') ? '.' : (char)c;
        ++p;
    }
    return NARROW_TEXT_NONE;
}

/* Can a local be used outside the window: between its declaration and the start,
 * or, if the window is in a nested block, in the rest of the local's block? */
static int narrow_is_named_outside(const struct Sym *local, const char *name,
                                   const struct NarrowWindow *win)
{
    int depth = 0;

    if (local->decl_pos <= 0 || win == NULL || win->start <= local->decl_pos)
        return 0;
    if (narrow_scan_text(name, local->decl_pos, win->start, &depth, 0, 0) != NARROW_TEXT_NONE)
        return 1;
    if (depth <= 0)
        return depth < 0;
    return narrow_scan_text(name, win->end, -1, &depth, 1, 1) != NARROW_TEXT_END;
}

/* The speculative scan sees only writes inside its own window, so a local that
 * flows into the narrowed object is trusted only if every use of its name lies
 * in that window: an earlier assignment (`e = 300;` above the block), a later
 * one reached through a loop or a goto, or a static that keeps a value from a
 * previous call would all be invisible. Statics and block externs are therefore
 * accepted only as unsigned bytes. */
static int narrow_dep_has_unseen_write(const struct Sym *dep, const char *name, int is_array,
                                       const struct NarrowWindow *win)
{
    if (narrow_dep_is_unsigned_byte(dep, is_array))
        return 0;
    if (dep->storage != SC_LOCAL)
        return 1;
    if (dep->is_const_value)
        return dep->const_value > 255;
    return dep->init_over_byte || narrow_is_named_outside(dep, name, win);
}

/* Can the object change where the walk sees no write: in a call, through a
 * pointer taken outside the window, or by a longjmp? A _Bool does not hold the
 * constant that it is set to. */
static int narrow_is_shared(const struct Sym *symbol, const char *name,
                            const struct NarrowWindow *win)
{
    return symbol->storage != SC_LOCAL || symbol->is_volatile || type_is_bool(symbol->type) ||
           narrow_is_named_outside(symbol, name, win);
}

/* Shared engine for both narrow_array_is_byte_safe and
 * narrow_scalar_is_byte_safe: attempt to prove every value ever stored into
 * `name` (an array if is_array, else a plain scalar) within `scope` (a
 * compound statement - the enclosing function's body) is in [0,255].
 * Returns 1 if safe to narrow to unsigned char, 0 if declined. The only
 * difference the is_array flag makes to the proof itself is in the escape
 * check (narrow_name_escapes): a bare, non-indexed occurrence of an array
 * name decays to a pointer and is an escape, but a bare occurrence of a
 * scalar name is an ordinary read/use, not an escape. */
static int narrow_is_byte_safe_impl(const struct AstNode *scope, const char *name,
                                    int is_array, const struct NarrowWindow *win)
{
    struct NarrowGroup group;
    struct NarrowWalkState st;
    struct NarrowFacts facts;
    int checked = 0;
    int marked;
    int pass;
    int i;

    if (scope == NULL || scope->kind != AST_COMPOUND)
        return 0;

    group.n = 0;
    st.scope = scope;
    st.has_entry = narrow_has_entry(scope, NARROW_ANY_CASE);
    if (narrow_group_add(&group, name, is_array) < 0)
        return 0;

    for (pass = 0; pass < MAX_NARROW_GROUP + 1; ++pass) {
        char deps[MAX_NARROW_GROUP][64];
        int dep_is_array[MAX_NARROW_GROUP];
        int n_deps;
        int j;
        int group_grew;

        st.group = &group;
        for (; checked < group.n; ++checked) {
            const struct Sym *symbol = NULL;
            int found = 0;

            if (!narrow_is_one_object(scope, group.names[checked], &symbol, &found))
                return 0;
            group.shared[checked] = symbol != NULL &&
                                    narrow_is_shared(symbol, group.names[checked], win);
            /* A step of an unsigned byte stays a byte wherever it starts. */
            group.counts[checked] = !group.shared[checked] ||
                                    narrow_dep_is_unsigned_byte(symbol, 0);
        }
        st.nwrites = 0;
        st.nseen = 0;
        st.ok = 1;
        st.discovery = 1;
        facts.n = 0;
        narrow_walk_seq(&st, scope, &facts);
        if (!st.ok)
            return 0;

        n_deps = 0;
        for (i = 0; i < st.nwrites; ++i)
            if (st.writes[i].rhs != NULL)
                narrow_collect_deps(st.writes[i].rhs, &group, deps, dep_is_array, &n_deps,
                                    MAX_NARROW_GROUP);

        group_grew = 0;
        for (j = 0; j < n_deps; ++j) {
            int before;
            int enum_index = find_enum_const(deps[j]);
            struct Sym *dep_sym;

            if (enum_index >= 0 &&
                (enum_const_values[enum_index] < 0 || enum_const_values[enum_index] > 255))
                return 0;
            /* The walk starts after the declaration of a dependency that is
             * already declared, so it never sees the initializer, and a
             * vacuous proof would follow (tests/tpromo32.c: `int32_t e =
             * 123456L;` and then `uint16_t u16; u16 = e;`). One without an
             * initializer is safe to trust: its assignments all lie in this
             * scan's own window (e.c: `int x;` before array `a[]`). */
            dep_sym = find_local(deps[j]);
            if (dep_sym != NULL && dep_sym->storage != SC_PARAM) {
                if (narrow_dep_has_unseen_write(dep_sym, deps[j], dep_is_array[j], win))
                    return 0;
            } else {
                /* A parameter or static object takes values this scan never
                 * sees (`len[0] = n;` with n == 300), so only its own type
                 * can bound it. */
                if (dep_sym == NULL)
                    dep_sym = find_global(deps[j]);
                if (dep_sym != NULL &&
                    !narrow_dep_is_unsigned_byte(dep_sym, dep_is_array[j]))
                    return 0;
            }
            before = group.n;
            if (narrow_group_add(&group, deps[j], dep_is_array[j]) < 0)
                return 0;
            if (group.n > before)
                group_grew = 1;
        }
        if (!group_grew)
            break;
    }

    for (i = 0; i < group.n; ++i)
        if (narrow_name_escapes(scope, group.names[i], group.is_array[i]))
            return 0;

    st.group = &group;
    st.nwrites = 0;
    st.nseen = 0;
    st.ok = 1;
    st.discovery = 0;
    facts.n = 0;
    narrow_walk_seq(&st, scope, &facts);
    if (!st.ok || st.nseen != narrow_count_writes(scope, &group))
        return 0;

    for (i = 0; i < group.n; ++i)
        group.needed[i] = i == 0 || group.is_array[i];
    do {
        marked = 0;
        for (i = 0; i < st.nwrites; ++i) {
            int idx = narrow_group_index(&group, st.writes[i].name);

            marked |= narrow_mark_needed(st.writes[i].rhs, &group,
                                         idx >= 0 && !group.needed[idx]);
        }
    } while (marked);

    for (i = 0; i < st.nwrites; ++i) {
        int idx = narrow_group_index(&group, st.writes[i].name);
        long limit = narrow_type_max(st.writes[i].type);
        long bound;
        int bounded;

        if (type_is_bool(st.writes[i].type))
            continue;
        if (idx >= 0 && group.needed[idx] && limit > NARROW_TARGET_BOUND)
            limit = NARROW_TARGET_BOUND;
        g_narrow_active_facts = &st.writes[i].facts;
        bounded = narrow_expr_bound(st.writes[i].rhs, &group, &bound);
        g_narrow_active_facts = NULL;
        if (!bounded || bound > limit)
            return 0;
    }
    return 1;
}

/* Proves all visible writes preserve [0,255] and no writable alias escapes.
 * Returns 0 conservatively for any unsupported, recursive, or over-limit
 * shape; callers must then keep the original 16-bit representation. */
int narrow_array_is_byte_safe(const struct AstNode *scope, const char *arr_name,
                              const struct NarrowWindow *win)
{
    return narrow_is_byte_safe_impl(scope, arr_name, 1, win);
}

/* Same proof, seeded with a plain scalar instead of an array - e.g. e.c's
 * loop counter `n`, which this analysis already has to bound anyway as a
 * dependency of proving `a[]` narrow-safe (n is a %-divisor, so it already
 * needs the same nonneg-and-<=255 property). Exposed separately so a
 * scalar can be proven byte-safe on its own, without requiring some other
 * array in the same scope to be the one asking. */
int narrow_scalar_is_byte_safe(const struct AstNode *scope, const char *name,
                               const struct NarrowWindow *win)
{
    return narrow_is_byte_safe_impl(scope, name, 0, win);
}

/* ------------------------------------------------------------------------- *
 * narrow_for_counter_is_byte_safe: a second, much narrower and completely
 * independent scalar-narrowing proof, purpose-built for exactly one shape -
 * a plain (not necessarily register-qualified) local used solely as a
 * simple counting for-loop's own induction variable, e.g. tests/00040.c's
 * `for (r=i=0; i<8; i++) { ... }`.
 *
 * This deliberately does NOT reuse narrow_is_byte_safe_impl's general
 * dependency-closure machinery above. That machinery is designed to trust a
 * dependency's value once it is hypothesized into the group, verified only
 * by checking whatever writes happen to be visible in the scanned scope -
 * a design that (as its own history in this file records) has repeatedly
 * had soundness gaps once broadened past its original register-qualified
 * scope (a vacuous-dependency bug already found and fixed here, plus a
 * wider regression - including tests/a1.c hanging outright - found but not
 * fully triaged when tried more broadly). Rather than keep chasing gaps in
 * a general mechanism, this is a small, self-contained, structurally exact
 * match: no dependency closure, no hypothesize-then-verify, nothing to
 * trust vacuously.
 *
 * Requires ALL of the following, declining (0) otherwise:
 *   1. `scope` (everything from just after `name`'s own declaration to the
 *      end of its enclosing block) contains exactly one `for` statement
 *      whose init sets `name`, and `name` is never referenced anywhere
 *      else in `scope` - not before that for statement, not after it.
 *   2. The for's init sets `name` to a compile-time-constant literal >= 0,
 *      either directly (`name = K;`) or through a chained assignment
 *      (`other = name = K;`, matching tests/00040.c's `r = i = 0`).
 *   3. The for's condition is exactly `name < K`, `name <= K`, `K > name`,
 *      or `K >= name` for a literal K (either operand order, since C
 *      allows writing the constant on either side).
 *   4. The for's increment is exactly `name++` or `++name` - nothing else.
 *   5. Nothing within the for's init/cond/incr/body declares anything
 *      (no nested AST_DECL anywhere in it), so a shadowing inner variable
 *      of the same name can never be misread as the outer counter by the
 *      modification scan in #6.
 *   6. `name` is not assigned, incremented/decremented, or address-taken
 *      anywhere in the for's body - only the sanctioned increment clause
 *      itself may ever change it.
 *
 * Given all six, `name`'s value is confined to [init_const, bound] (or
 * [init_const, bound+1] for an inclusive <=/>= condition) for the rest of
 * the enclosing scope's lifetime - narrowing to unsigned char is safe
 * exactly when that whole range fits in [0,255].
 * ------------------------------------------------------------------------- */

/* Unwraps a (possibly chained, e.g. `r = i = 0`) assignment looking for an
 * innermost `name = <literal>`. Declines (0) if `name` is assigned anything
 * other than a literal, or isn't assigned at all. */
static int narrow_for_init_const(const struct AstNode *init, const char *name, long *out_const)
{
    if (init == NULL || init->kind != AST_ASSIGN || init->op != '=')
        return 0;
    if (init->a != NULL && init->a->kind == AST_IDENT && init->a->sval != NULL &&
        !strcmp(init->a->sval, name)) {
        if (init->b != NULL && init->b->kind == AST_INT_LIT) {
            *out_const = (long)init->b->ival;
            return 1;
        }
        return 0;
    }
    return narrow_for_init_const(init->b, name, out_const);
}

/* Recognises `name < K`, `name <= K`, `K > name`, or `K >= name` for a
 * literal K, in either operand order. *out_bound is K itself; *out_inclusive
 * is 1 for <=/>=  (name can reach K itself before the loop stops) or 0 for
 * </> (name stops strictly before K). */
static int narrow_for_cond_bound(const struct AstNode *cond, const char *name,
                                 long *out_bound, int *out_inclusive)
{
    if (cond == NULL || cond->kind != AST_BINARY)
        return 0;
    if (cond->a != NULL && cond->a->kind == AST_IDENT && cond->a->sval != NULL &&
        !strcmp(cond->a->sval, name) && cond->b != NULL && ast_const_scalar_fold(cond->b, out_bound)) {
        if (cond->op == '<') { *out_inclusive = 0; return 1; }
        if (cond->op == TOK_LE) { *out_inclusive = 1; return 1; }
        return 0;
    }
    if (cond->b != NULL && cond->b->kind == AST_IDENT && cond->b->sval != NULL &&
        !strcmp(cond->b->sval, name) && cond->a != NULL && ast_const_scalar_fold(cond->a, out_bound)) {
        if (cond->op == '>') { *out_inclusive = 0; return 1; }
        if (cond->op == TOK_GE) { *out_inclusive = 1; return 1; }
        return 0;
    }
    return 0;
}

/* Recognises exactly `name++` or `++name` - nothing else (not `name += K`,
 * not `--name`, not anything on a different name). */
static int narrow_for_incr_is_increment(const struct AstNode *incr, const char *name)
{
    if (incr == NULL)
        return 0;
    if ((incr->kind == AST_POSTFIX || incr->kind == AST_UNARY) && incr->op == TOK_INC &&
        incr->a != NULL && incr->a->kind == AST_IDENT && incr->a->sval != NULL &&
        !strcmp(incr->a->sval, name))
        return 1;
    return 0;
}

/* Does `n`'s subtree contain a declaration anywhere (an AST_DECL span, as
 * captured for a nested block's own locals - see ast_build_decl_span in
 * dcc_ast_build.c)? Used only to rule out a nested shadowing declaration of
 * `name` before trusting the modification scan below to mean what it says. */
static int narrow_tree_contains_decl(const struct AstNode *n)
{
    int i;
    if (n == NULL)
        return 0;
    if (n->kind == AST_DECL)
        return 1;
    if (narrow_tree_contains_decl(n->a) || narrow_tree_contains_decl(n->b) ||
        narrow_tree_contains_decl(n->c) || narrow_tree_contains_decl(n->d))
        return 1;
    for (i = 0; i < n->list_len; ++i)
        if (narrow_tree_contains_decl(n->list[i]))
            return 1;
    return 0;
}

/* Does `name` get assigned, incremented/decremented, or have its address
 * taken anywhere in `n`? Recurses through every shape uniformly (including
 * AST_CALL args, nested ifs/loops, everything) rather than declining
 * outright on anything unrecognized - unlike dcc_licm.c's analogous
 * licm_scan_modified, this only needs a single yes/no answer for one name,
 * not a modified-name set, so there is no "unrecognized shape" case to
 * conservatively bail out of: whatever the node kind, checking its
 * children/list for a match is always correct and always terminates. */
static int narrow_name_modified_in(const struct AstNode *n, const char *name)
{
    int i;
    if (n == NULL)
        return 0;
    switch (n->kind) {
    case AST_ASSIGN:
        if (n->a != NULL && n->a->kind == AST_IDENT && !strcmp(n->a->sval, name))
            return 1;
        return narrow_name_modified_in(n->a, name) || narrow_name_modified_in(n->b, name);
    case AST_UNARY:
        if ((n->op == TOK_INC || n->op == TOK_DEC || n->op == '&') &&
            n->a != NULL && n->a->kind == AST_IDENT && !strcmp(n->a->sval, name))
            return 1;
        return narrow_name_modified_in(n->a, name);
    case AST_POSTFIX:
        if ((n->op == TOK_INC || n->op == TOK_DEC) &&
            n->a != NULL && n->a->kind == AST_IDENT && !strcmp(n->a->sval, name))
            return 1;
        return narrow_name_modified_in(n->a, name);
    default:
        if (narrow_name_modified_in(n->a, name) || narrow_name_modified_in(n->b, name) ||
            narrow_name_modified_in(n->c, name) || narrow_name_modified_in(n->d, name))
            return 1;
        for (i = 0; i < n->list_len; ++i)
            if (narrow_name_modified_in(n->list[i], name))
                return 1;
        return 0;
    }
}

static int narrow_single_for_counter_is_byte_safe(const struct AstNode *scope, const char *name)
{
    int i;
    int for_idx;
    const struct AstNode *for_node;
    long init_const = 0, bound;
    int inclusive;

    if (scope == NULL || scope->kind != AST_COMPOUND)
        return 0;

    for_idx = -1;
    for_node = NULL;
    for (i = 0; i < scope->list_len; ++i) {
        const struct AstNode *stmt = scope->list[i];
        long trial_const;

        if (stmt != NULL && stmt->kind == AST_FOR && narrow_for_init_const(stmt->a, name, &trial_const)) {
            if (for_idx >= 0)
                return 0;   /* more than one candidate - decline, don't guess which */
            for_idx = i;
            for_node = stmt;
            init_const = trial_const;
        } else if (narrow_tree_references_name(stmt, name)) {
            return 0;       /* name referenced outside the sanctioned for-loop shape */
        }
    }
    if (for_node == NULL)
        return 0;

    /* Keep single-loop word-work heuristics unchanged. Constant-expression
     * bounds are enabled by the separately profitable byte/float sequence. */
    if (for_node->b==NULL ||
        !((for_node->b->a!=NULL && for_node->b->a->kind==AST_INT_LIT) ||
          (for_node->b->b!=NULL && for_node->b->b->kind==AST_INT_LIT))) return 0;
    if (!narrow_for_cond_bound(for_node->b, name, &bound, &inclusive))
        return 0;
    if (!narrow_for_incr_is_increment(for_node->c, name))
        return 0;
    if (narrow_tree_contains_decl(for_node->a) || narrow_tree_contains_decl(for_node->b) ||
        narrow_tree_contains_decl(for_node->c) || narrow_tree_contains_decl(for_node->d))
        return 0;
    if (narrow_name_modified_in(for_node->d, name))
        return 0;

    if (init_const < 0 || init_const > NARROW_TARGET_BOUND)
        return 0;
    if (inclusive)
        bound = bound + 1;
    if (bound < 0 || bound > NARROW_TARGET_BOUND)
        return 0;

    return 1;
}

/* Prefer widening-free byte-data loops. Merely having a small trip count
 * does not make a word loop cheaper when its body performs word work. */
static int narrow_counter_has_byte_cast(const struct AstNode *n,const char *name)
{
    int i;
    if(n==NULL) return 0;
    if(n->kind==AST_CAST && n->type==(TYPE_CHAR|TYPE_UNSIGNED) && n->a!=NULL) {
        const struct AstNode *v=n->a;
        if(v->kind==AST_IDENT && v->sval!=NULL && !strcmp(v->sval,name)) return 1;
        if(v->kind==AST_BINARY && (v->op=='+' || v->op=='-' || v->op=='&' ||
                                  v->op=='|' || v->op=='^')) {
            if(v->a!=NULL && v->b!=NULL &&
               ((v->a->kind==AST_IDENT && v->a->sval!=NULL && !strcmp(v->a->sval,name) && v->b->kind==AST_INT_LIT) ||
                (v->b->kind==AST_IDENT && v->b->sval!=NULL && !strcmp(v->b->sval,name) && v->a->kind==AST_INT_LIT))) return 1;
        }
    }
    if(narrow_counter_has_byte_cast(n->a,name) || narrow_counter_has_byte_cast(n->b,name) ||
       narrow_counter_has_byte_cast(n->c,name) || narrow_counter_has_byte_cast(n->d,name)) return 1;
    for(i=0;i<n->list_len;++i) if(narrow_counter_has_byte_cast(n->list[i],name)) return 1;
    return 0;
}

static int narrow_counter_has_float_cast(const struct AstNode *n,const char *name)
{
    int i;
    if(n==NULL) return 0;
    if(n->kind==AST_CAST && type_is_float(n->type) && n->a!=NULL &&
       n->a->kind==AST_IDENT && n->a->sval!=NULL && !strcmp(n->a->sval,name)) return 1;
    if(narrow_counter_has_float_cast(n->a,name) || narrow_counter_has_float_cast(n->b,name) ||
       narrow_counter_has_float_cast(n->c,name) || narrow_counter_has_float_cast(n->d,name)) return 1;
    for(i=0;i<n->list_len;++i) if(narrow_counter_has_float_cast(n->list[i],name)) return 1;
    return 0;
}

static int narrow_counter_has_jump(const struct AstNode *n)
{
    int i;
    if(n==NULL) return 0;
    if(n->kind==AST_GOTO || n->kind==AST_LABEL) return 1;
    if(narrow_counter_has_jump(n->a) || narrow_counter_has_jump(n->b) ||
       narrow_counter_has_jump(n->c) || narrow_counter_has_jump(n->d)) return 1;
    for(i=0;i<n->list_len;++i) if(narrow_counter_has_jump(n->list[i])) return 1;
    return 0;
}

/* Each use must belong to a separately initialized bounded loop. Branches
 * and nested blocks may contain more such loops, but cannot observe the
 * counter between them. Reject arbitrary jumps and nested declarations. */
static int narrow_for_counter_scope(const struct AstNode *node,
                                    const char *name, int *loops)
{
    int i, inclusive;
    long initial, bound;
    if(node==NULL) return 1;
    if(node->kind==AST_GOTO || node->kind==AST_LABEL) return 0;
    if(node->kind==AST_FOR && narrow_for_init_const(node->a,name,&initial)) {
        if(!narrow_for_cond_bound(node->b,name,&bound,&inclusive) ||
           !narrow_for_incr_is_increment(node->c,name) ||
           narrow_tree_contains_decl(node) || narrow_name_modified_in(node->d,name))
            return 0;
        if(initial<0 || initial>NARROW_TARGET_BOUND || bound<0 ||
           bound>NARROW_TARGET_BOUND-inclusive) return 0;
        ++*loops;
        return 1;
    }
    if(node->kind==AST_COMPOUND) {
        for(i=0;i<node->list_len;++i)
            if(!narrow_for_counter_scope(node->list[i],name,loops)) return 0;
        return 1;
    }
    if(node->kind==AST_IF) {
        if(narrow_tree_references_name(node->a,name)) return 0;
        return narrow_for_counter_scope(node->b,name,loops) &&
               narrow_for_counter_scope(node->c,name,loops);
    }
    return !narrow_tree_references_name(node,name);
}

int narrow_for_counter_is_byte_safe(const struct AstNode *scope, const char *name, int allow_sequence)
{
    int loops=0;
    if(narrow_single_for_counter_is_byte_safe(scope,name)) return 1;
    if(!((allow_sequence && narrow_counter_has_byte_cast(scope,name)) ||
         narrow_counter_has_float_cast(scope,name)) ||
       narrow_tree_contains_decl(scope) || narrow_counter_has_jump(scope)) return 0;
    if(scope==NULL || scope->kind!=AST_COMPOUND) return 0;
    return narrow_for_counter_scope(scope,name,&loops) && loops>0;
}
