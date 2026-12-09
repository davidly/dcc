/**
 * @file dcc_s3p4.c
 * @brief Gives every identifier of a cloned inline callee body an identity from
 *        the callee's declaration records and proves, in a test build, that it
 *        agrees with the name path the clones classify by.
 *
 * @par Role
 * An inline callee is recorded as an AST before scan 1 declares its locals and
 * every call site clones that AST (`clone_inline_expr` for the metadata walk,
 * `mir_clone_inline_expr` for the lowering), substituting parameters and the one
 * leading local by NAME. Scan 1 of the callee has by then filed the parameters
 * and the local in the S3p1 table by source position. At the end of scan 1 of a
 * function that kept an inline body this module copies those few records, with
 * the declarator position of each parameter and of the local, to the callee's
 * `Sym`. Each cloned identifier is then looked up by (name, source position of
 * the identifier in the callee) in the copy. The result is a parameter (its
 * index), the leading local, or none: the identifier names something outside the
 * callee, whose identity is the file-scope symbol the callee body froze.
 *
 * @par Verification
 * DCC_S3P4_VERIFY=1 (or a file name, to which each process appends its counters)
 * compares the identity with the name path of both clones: a disagreement, an
 * identifier of a callee without a copy, or one without a source position is
 * counted and, with DCC_S3P4_ABORT set, aborts. For identifiers that name
 * something outside the callee the MIR clone also compares the symbol the
 * caller's scope would name with the frozen one and counts the difference by
 * cause (`p10_*`: a caller local, static, parameter or function pointer of the
 * same name would capture the callee's global). Nothing reads the result, so the
 * output is unchanged; without the variable nothing is copied.
 */
#include "dcc.h"
#include "dcc_ast.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { P_AST, P_MIR };
enum {
    CAUSE_SAME_GLOBAL,
    CAUSE_SAME_ENUM,
    CAUSE_SAME_NONE,
    CAUSE_P10_LOCAL,
    CAUSE_P10_LOCAL_NOGLOBAL,
    CAUSE_P10_OTHER_GLOBAL,
    CAUSE_OLD_NULL_NEW_GLOBAL,
    CAUSE_OLD_OTHER_NEW_NULL,
    CAUSE_STALE_SYM,
    CAUSE_N
};
enum {
    C_IDENT = 0,                    /* + path * 3 + depth 0..2 */
    C_INIT = C_IDENT + 6,           /* + path: identifiers of the local's initializer */
    C_OK = C_INIT + 2,              /* + path * 3 + kind 0..2 */
    C_NOREC = C_OK + 6,             /* + path */
    C_NOPOS = C_NOREC + 2,          /* + path */
    C_BAD = C_NOPOS + 2,            /* + path * 24 + old * 8 + new * 2 + no index */
    C_SYM = C_BAD + 48,             /* + cause * 2 + auto boolean leaf */
    C_FN = C_SYM + CAUSE_N * 2,     /* scanned functions */
    C_KEPT = C_FN + 1,              /* functions that kept an inline body */
    C_ROWS = C_KEPT + 1,            /* + copied records 0..8 */
    C_N = C_ROWS + 9
};

int g_s3p4;
static int s_init, s_abort;
static const char *s_path;
static long s_count[C_N];
static long s_ppos[MAX_PROTO_PARAMS];
static int s_nparams;
static long s_lpos;

static void dump(void)
{
    static const char *const path[2] = { "ast", "mir" };
    static const char *const cause[CAUSE_N] = { "same_global", "same_enum", "same_none",
                                                "p10_caller_local", "p10_caller_local_noglobal",
                                                "p10_other_global", "old_null_new_global",
                                                "old_other_new_null", "stale_sym" };
    static const char *const kind[4] = { "none", "param", "local", "other" };
    FILE *f;
    int i, p, k, o;

    f = s_path != NULL ? fopen(s_path, "a") : NULL;
    if (f == NULL)
        return;
    for (p = 0; p < 2; ++p) {
        for (i = 0; i < 3; ++i)
            if (s_count[C_IDENT + p * 3 + i])
                fprintf(f, "cl.%s.idents.d%d=%ld\n", path[p], i, s_count[C_IDENT + p * 3 + i]);
        if (s_count[C_INIT + p])
            fprintf(f, "cl.%s.in_local_init=%ld\n", path[p], s_count[C_INIT + p]);
        for (k = 0; k < 3; ++k)
            if (s_count[C_OK + p * 3 + k])
                fprintf(f, "cl.%s.ok.%s=%ld\n", path[p], kind[k], s_count[C_OK + p * 3 + k]);
        if (s_count[C_NOREC + p])
            fprintf(f, "cl.%s.NOREC=%ld\n", path[p], s_count[C_NOREC + p]);
        if (s_count[C_NOPOS + p])
            fprintf(f, "cl.%s.NOPOS=%ld\n", path[p], s_count[C_NOPOS + p]);
        for (o = 0; o < 3; ++o)
            for (k = 0; k < 4; ++k)
                for (i = 0; i < 2; ++i) {
                    long n = s_count[C_BAD + p * 24 + o * 8 + k * 2 + i];

                    if (n)
                        fprintf(f, "cl.%s.BAD.old_%s.new_%s%s=%ld\n", path[p], kind[o], kind[k],
                                i ? "_noindex" : "", n);
                }
    }
    for (i = 0; i < CAUSE_N; ++i)
        for (k = 0; k < 2; ++k)
            if (s_count[C_SYM + i * 2 + k])
                fprintf(f, "cl.mir.sym.%s%s=%ld\n", cause[i], k ? ".boolleaf" : "",
                        s_count[C_SYM + i * 2 + k]);
    if (s_count[C_FN])
        fprintf(f, "fn=%ld\nfn.kept=%ld\n", s_count[C_FN], s_count[C_KEPT]);
    for (i = 0; i < 9; ++i)
        if (s_count[C_ROWS + i])
            fprintf(f, "kept.records.%d=%ld\n", i, s_count[C_ROWS + i]);
    fprintf(f, "--\n");
    fclose(f);
}

static void init(void)
{
    const char *v = getenv("DCC_S3P4_VERIFY");

    s_init = 1;
    if (v == NULL || v[0] == 0 || strcmp(v, "0") == 0)
        return;
    g_s3p4 = 1;
    s_abort = getenv("DCC_S3P4_ABORT") != NULL;
    if (strcmp(v, "1") != 0) {
        s_path = v;
        atexit(dump);
    }
}

void s3p4_begin(void)
{
    if (!s_init)
        init();
    s_nparams = 0;
    s_lpos = 0;
}

void s3p4_note_param(int index, long pos)
{
    if (index >= 0 && index < MAX_PROTO_PARAMS) {
        s_ppos[index] = pos;
        if (index >= s_nparams)
            s_nparams = index + 1;
    }
}

void s3p4_note_local(long pos)
{
    s_lpos = pos;
}

void s3p4_capture(struct Sym *fn)
{
    struct S3p4Rec *rec;
    int i, k, n;

    if (!g_s3p4)
        return;
    s_count[C_FN]++;
    if (fn->inline_return_expr == NULL && fn->inline_stmt_expr == NULL &&
        fn->inline_stmt_body == NULL)
        return;
    s_count[C_KEPT]++;
    n = s3p1_ordinary_decls(NULL, 0);
    rec = (struct S3p4Rec *)malloc(((size_t)n + 1) * sizeof(*rec));
    if (rec == NULL)
        fatal("out of memory");
    s3p1_ordinary_decls(rec, n);
    for (i = 0; i < n; ++i) {
        for (k = 0; rec[i].kind == S3P4_PARAM && k < s_nparams; ++k)
            if (s_ppos[k] == rec[i].pos)
                rec[i].index = k;
        /* Only the one leading local is part of a kept body. */
        if (rec[i].kind == S3P4_LOCAL && rec[i].pos != s_lpos)
            rec[i].kind = S3P4_OTHER;
    }
    free(fn->s3p4_rec);
    fn->s3p4_rec = rec;
    fn->s3p4_nrec = n;
    s_count[C_ROWS + (n > 8 ? 8 : n)]++;
}

static int sym_in(const struct Sym *s, const struct Sym *arr, int n)
{
    return s >= arr && s < arr + n;
}

static void bad(int path, int idx)
{
    s_count[idx]++;
    if (s_abort) {
        fprintf(stderr, "internal error: S3p4 identity map disagrees (%s clone)\n",
                path ? "MIR" : "AST");
        abort();
    }
}

/* The symbol the caller's scope names against the one the callee froze. */
static void compare_symbol(const struct Sym *fn, const struct AstNode *src)
{
    struct Sym *old_sym = find_sym(src->sval);
    const struct Sym *new_sym = NULL;
    int frozen = src->sym != NULL && sym_in(src->sym, globals, MAX_SYMS) &&
                 !strcmp(src->sym->name, src->sval);
    int cause;

    if (frozen)
        new_sym = src->sym;
    else if (src->sym == NULL)
        new_sym = find_global(src->sval);
    if (old_sym == NULL && frozen)
        old_sym = src->sym;
    if (new_sym == NULL && src->sym != NULL && !frozen)
        cause = CAUSE_STALE_SYM;
    else if (old_sym == new_sym)
        cause = new_sym != NULL                    ? CAUSE_SAME_GLOBAL
                : find_enum_const(src->sval) >= 0 ? CAUSE_SAME_ENUM
                                                   : CAUSE_SAME_NONE;
    else if (old_sym != NULL && sym_in(old_sym, locals, MAX_LOCALS))
        cause = new_sym != NULL ? CAUSE_P10_LOCAL : CAUSE_P10_LOCAL_NOGLOBAL;
    else if (old_sym != NULL && new_sym != NULL)
        cause = CAUSE_P10_OTHER_GLOBAL;
    else
        cause = old_sym == NULL ? CAUSE_OLD_NULL_NEW_GLOBAL : CAUSE_OLD_OTHER_NEW_NULL;
    s_count[C_SYM + cause * 2 + (fn->auto_inline_boolean ? 1 : 0)]++;
    if (cause == CAUSE_STALE_SYM && s_abort) {
        fprintf(stderr, "internal error: S3p4 frozen symbol of '%s' is stale\n", src->sval);
        abort();
    }
}

void s3p4_ident(int path, const struct Sym *fn, const struct AstNode *src, int old_kind,
                int old_index, int in_local_init, int depth)
{
    const struct S3p4Rec *best = NULL;
    int new_kind = 0, new_index = -1, i;

    if (!g_s3p4 || src->sval == NULL)
        return;
    s_count[C_IDENT + path * 3 + (depth > 2 ? 2 : depth)]++;
    if (in_local_init)
        s_count[C_INIT + path]++;
    if (fn->s3p4_rec == NULL) {
        bad(path, C_NOREC + path);
        return;
    }
    if (src->pos <= 0) {
        bad(path, C_NOPOS + path);
        return;
    }
    for (i = 0; i < fn->s3p4_nrec; ++i) {
        const struct S3p4Rec *r = &fn->s3p4_rec[i];

        if (strcmp(r->name, src->sval) || r->decl_end > src->pos || r->scope_end <= src->pos)
            continue;
        if (best == NULL || r->decl_end >= best->decl_end)
            best = r;
    }
    if (best != NULL) {
        new_kind = best->kind == S3P4_PARAM ? 1 : best->kind == S3P4_LOCAL ? 2 : 3;
        new_index = new_kind == 1 ? best->index : -1;
    }
    if (new_kind != old_kind || (new_kind == 1 && new_index != old_index)) {
        bad(path, C_BAD + path * 24 + old_kind * 8 + new_kind * 2 + (new_kind == 1 && new_index < 0));
        return;
    }
    s_count[C_OK + path * 3 + new_kind]++;
    if (new_kind == 0 && path == P_MIR)
        compare_symbol(fn, src);
}
