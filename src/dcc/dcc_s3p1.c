/**
 * @file dcc_s3p1.c
 * @brief Records every declaration of a function body by source position and
 *        proves, in a test build, that the generation pass and every identifier
 *        build agree with the record.
 *
 * @par Role
 * Scan 1 (the frame-sizing scan) already parses every declarator, enumerator,
 * block typedef and tag of a function body, and the AST build it runs for each
 * statement knows where every block and for statement ends. The hooks in the
 * declarator, type, typedef, parameter and AST-build code file each of them
 * here, keyed by (namespace, source position of the name), together with the
 * position where the declarator ends, whether it has an initializer, its
 * declared type and its kind. A block is an interval of source positions, so the
 * extent of a declaration is the end of the innermost interval around it
 * (parameters: the function body). The generation pass stamps every identifier
 * with its row (s3p1_ident_rec) and four readers (s3p1_reader_local) take the
 * local from it; a class the record does not answer for (barriers, scan 1,
 * clones, a rejected statement, an overflowing function) keeps the by-name
 * answer, so the output is unchanged. The ordinary-namespace rows are also
 * exported to dcc_s3p4.c (itself only a shadow check).
 *
 * @par Verification
 * DCC_S3P1_VERIFY=1 (or a file name, to which each process appends its
 * counters) makes the generation pass check every declaration it parses
 * (bind, capture and probe visits alike) against the record, makes every
 * identifier the AST build resolves answer to a lookup by position, and checks
 * the intervals and declaration extents for consistency. Any disagreement is
 * fatal (abort) and names the function, except the counted known classes: the
 * name-keyed barriers of the identity binding, an enumerator that hides a
 * variable the parent's live lookup still finds (enum_shadow), a same-block
 * redeclaration (invalid_redecl) and an incomplete function. Without the
 * variable the table is only
 * filled and costs one hashed insert per declarator.
 *
 * @par Completeness
 * The scan walks every declaration of a valid program: a statement the gate of
 * the sizing scan rejects (it builds the unbound AST, which can disagree with
 * the generation pass's bound AST) still has its declarations replayed
 * record-only (ast_scan_rejected_stmt), restoring every counter it touches. A
 * statement the AST build declines outright leaves the token stream at an
 * arbitrary point; the function is then flagged incomplete
 * (s3p1_incomplete, counter incomplete.<why>) and a consumer of the record must
 * ignore that function's record. dcc rejects such statements in the generation
 * pass too, so valid programs never trigger it.
 *
 * @par Not recorded
 * Labels (one function-wide namespace) and struct or union members (scoped by
 * their aggregate) are never block-scoped names and have no record.
 */
#if defined(_MSC_VER) && !defined(_CRT_SECURE_NO_WARNINGS)
#define _CRT_SECURE_NO_WARNINGS
#endif

#include "dcc.h"
#include "dcc_ast.h"
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { NS_ORD = 1, NS_TAG = 2 };
/* Rows a function may hold before its record stays unread: an AstNode::rec is a
 * short holding the row index plus one. */
#define S3P1_ROWS_MAX 32766
enum { K_PARAM = 1, K_KR, K_LOCAL, K_STATIC, K_EXTERN, K_ENUM, K_TYPEDEF, K_BLOCKFN, K_TAG, K_ASSERT, K_N };
enum { F_FPTR = 1, F_ARRAY = 2, F_PTRDIM = 4, F_REG = 8, F_VLA = 16, F_FUNCRET = 32 };
enum { C_BIND, C_CAP, C_PROBE, C_OTHER };

struct S3Row {
    long gen;
    long pos;
    long decl_end;
    long scope_end;
    int ns;
    int kind;
    int flags;
    int type;
    int has_init;
    int seen_gen;
    int redecl;                 /* an earlier declaration of the name lies in the same block */
    int knext;
    int nnext;
    int iv;                     /* innermost interval, resolved lazily */
    int par;                    /* the interval around it, -1 if none */
    const char *bar;            /* barrier_class, cached once bar_ok (reset by resolve) */
    int bar_ok;
    char name[64];
};

struct S3Iv {
    long open;
    long end;
};

struct S3Bucket {
    unsigned stamp;
    int head;
};

struct S3Count {
    char key[80];
    long n;
};

int g_s3p1_pass;
int g_s3p1_narrow;
long g_s3p1_name_pos;
int g_s3p1_verify;
int g_s3p1_replay;

static int s_verify_init;
static const char *s_verify_path;
static struct S3Row *s_row;
static int s_nrow, s_caprow;
static struct S3Iv *s_iv;
static int s_niv, s_capiv;
static struct S3Bucket *s_kb, *s_nb;
static int s_hmask;
static unsigned s_stamp;
static long s_body_end;
static char s_fn[64];
static int s_resolved_rows, s_resolved_ivs;
static struct S3Count s_cnt[512];
static int s_ncnt;
static const struct S3Row *s_sort_rows;

static void dump_counts(void);

static int cmp_key(const void *a, const void *b)
{
    return strcmp(((const struct S3Count *)a)->key, ((const struct S3Count *)b)->key);
}

static void count(const char *key)
{
    int i;

    for (i = 0; i < s_ncnt; ++i)
        if (!strcmp(s_cnt[i].key, key)) {
            s_cnt[i].n++;
            return;
        }
    if (s_ncnt < 512) {
        snprintf(s_cnt[s_ncnt].key, sizeof(s_cnt[0].key), "%s", key);
        s_cnt[s_ncnt++].n = 1;
    }
}

static void countf(const char *prefix, const char *a, const char *b)
{
    char key[80];

    snprintf(key, sizeof(key), "%s.%s%s%s", prefix, a, b[0] ? "." : "", b);
    count(key);
}

static void dump_counts(void)
{
    FILE *f;
    int i;

    if (s_verify_path == NULL || s_ncnt == 0)
        return;
    f = fopen(s_verify_path, "a");
    if (f == NULL)
        return;
    qsort(s_cnt, (size_t)s_ncnt, sizeof(s_cnt[0]), cmp_key);
    for (i = 0; i < s_ncnt; ++i)
        fprintf(f, "%s=%ld\n", s_cnt[i].key, s_cnt[i].n);
    fprintf(f, "--\n");
    fclose(f);
}

static char s_pending[512];
static int s_unscanned_enum;
static int s_incomplete;
static int s_overflow;          /* incomplete because the rows outgrew AstNode::rec */

/* Scan 1 could not walk a statement of this function (the AST build declined
 * it and left the token stream at an arbitrary point), so the record may lack
 * declarations after it. The function is counted, and the checks that need a
 * complete record skip it; a consumer of the record must do the same. */
void s3p1_incomplete(const char *why)
{
    if (g_s3p1_pass != S3P1_SCAN1 || s_incomplete)
        return;
    s_incomplete = 1;
    countf("incomplete", why, "");
}

/* Counts a statement scan 1's gate rejected whose declarations were replayed. */
void s3p1_replayed(void)
{
    if (g_s3p1_pass == S3P1_SCAN1)
        countf("scan1", "replayed_rejected", "");
}

/* A disagreement is remembered and becomes fatal when the function ends
 * without a diagnostic: the passes of an invalid function may legitimately
 * recover differently. */
static void fail(const char *what, const char *name, long pos)
{
    countf("FAIL", what, "");
    if (!g_s3p1_verify || s_pending[0])
        return;
    snprintf(s_pending, sizeof(s_pending),
             "internal error: S3p1 record: %s (function %s, name %s, position %ld)", what, s_fn,
             name != NULL ? name : "-", pos);
}

static void fail_pending(void)
{
    if (s_pending[0] && errors == 0) {
        fprintf(stderr, "%s\n", s_pending);
        abort();
    }
    if (s_pending[0])
        count("invalid_function_unchecked");
    s_pending[0] = 0;
}

static void verify_init(void)
{
    const char *v = getenv("DCC_S3P1_VERIFY");

    s_verify_init = 1;
    if (v == NULL || v[0] == 0 || strcmp(v, "0") == 0)
        return;
    g_s3p1_verify = 1;
    if (strcmp(v, "1") != 0) {
        s_verify_path = v;
        atexit(dump_counts);
    }
}

static unsigned hash_name(const char *s)
{
    unsigned h = 2166136261u;

    while (*s)
        h = (h ^ (unsigned char)*s++) * 16777619u;
    return h;
}

static unsigned hash_key(long pos, int ns)
{
    unsigned long long h = (unsigned long long)pos * 11400714819323198485ULL + (unsigned long long)ns;

    return (unsigned)(h >> 32);
}

static void bucket_link(int i)
{
    struct S3Row *r = &s_row[i];
    struct S3Bucket *b = &s_kb[hash_key(r->pos, r->ns) & (unsigned)s_hmask];

    r->knext = b->stamp == s_stamp ? b->head : -1;
    b->stamp = s_stamp;
    b->head = i;
    b = &s_nb[hash_name(r->name) & (unsigned)s_hmask];
    r->nnext = b->stamp == s_stamp ? b->head : -1;
    b->stamp = s_stamp;
    b->head = i;
}

static void grow_tables(void)
{
    int i;
    int size = s_hmask ? (s_hmask + 1) * 2 : 256;

    free(s_kb);
    free(s_nb);
    s_kb = (struct S3Bucket *)calloc((size_t)size, sizeof(*s_kb));
    s_nb = (struct S3Bucket *)calloc((size_t)size, sizeof(*s_nb));
    if (s_kb == NULL || s_nb == NULL)
        fatal("out of memory");
    s_hmask = size - 1;
    s_stamp++;
    for (i = 0; i < s_nrow; ++i)
        bucket_link(i);
}

static int find_row(long pos, int ns)
{
    struct S3Bucket *b;
    int i;

    if (s_hmask == 0)
        return -1;
    b = &s_kb[hash_key(pos, ns) & (unsigned)s_hmask];
    if (b->stamp != s_stamp)
        return -1;
    for (i = b->head; i >= 0; i = s_row[i].knext)
        if (s_row[i].pos == pos && s_row[i].ns == ns)
            return i;
    return -1;
}

/* A struct id differs between the passes (the tag table is rewound between
 * them), so only the id-free bits of a struct type are comparable. */
static int type_norm(int t)
{
    return (t & TYPE_STRUCT) ? (t & 0xFF) : t;
}

static int same_content(const struct S3Row *a, const struct S3Row *b)
{
    return a->kind == b->kind && a->flags == b->flags && a->has_init == b->has_init &&
           a->decl_end == b->decl_end && !strcmp(a->name, b->name) &&
           (a->kind == K_KR || type_norm(a->type) == type_norm(b->type));
}

static const char *kind_name(int k)
{
    static const char *const n[K_N] = {"?",       "param",   "kr",     "local",  "static",
                                       "extern",  "enum",    "typedef", "blockfn", "tag",
                                       "assert"};

    return k > 0 && k < K_N ? n[k] : "?";
}

static void scan1_row(const struct S3Row *in)
{
    int i = find_row(in->pos, in->ns);

    if (i >= 0) {
        if (same_content(&s_row[i], in))
            count("scan1.revisit_same");
        else
            fail("scan-1 revisit conflicts with the first visit", in->name, in->pos);
        return;
    }
    if (s_nrow >= S3P1_ROWS_MAX && !s_overflow) {
        s_overflow = 1;
        s3p1_incomplete("rows");
    }
    if (s_nrow >= s_caprow) {
        s_caprow = s_caprow ? s_caprow * 2 : 256;
        s_row = (struct S3Row *)realloc(s_row, (size_t)s_caprow * sizeof(*s_row));
        if (s_row == NULL)
            fatal("out of memory");
    }
    if ((s_nrow + 1) * 2 > s_hmask + 1)
        grow_tables();
    s_row[s_nrow] = *in;
    s_row[s_nrow].scope_end = LONG_MAX;
    bucket_link(s_nrow);
    s_nrow++;
    if (g_s3p1_verify)
        countf("scan1.rows", kind_name(in->kind), "");
}

static void gen_row(const struct S3Row *in, int cls)
{
    static const char *const cn[] = {"bind", "cap", "probe", "other"};
    int i = find_row(in->pos, in->ns);
    struct S3Row *r;

    if (i < 0) {
        /* Scan 1 skips over expression statements, so a tag or enumerator
         * defined inside an expression (sizeof, cast, compound literal) is
         * only ever met by the generation pass. */
        if (in->kind == K_TAG || in->kind == K_ENUM || in->kind == K_ASSERT) {
            countf("gen.unscanned", kind_name(in->kind), "");
            if (in->kind == K_ENUM)
                s_unscanned_enum = 1;
        } else if (s_incomplete) {
            count("gen.incomplete_scan1");
        } else {
            fail("generation pass declares what scan 1 did not", in->name, in->pos);
        }
        return;
    }
    r = &s_row[i];
    r->seen_gen = 1;
    if (r->gen != in->gen)
        count("gen.gen_later");
    if (strcmp(r->name, in->name))
        fail("name differs from the scan-1 record", in->name, in->pos);
    else if (r->kind != in->kind)
        fail("kind differs from the scan-1 record", in->name, in->pos);
    else if (r->flags != in->flags)
        fail("shape flags differ from the scan-1 record", in->name, in->pos);
    else if (r->decl_end != in->decl_end) {
        char what[96];

        snprintf(what, sizeof(what), "%s [ends %ld, scan 1 %ld]", in->name, in->decl_end,
                 r->decl_end);
        fail("declarator end differs from the scan-1 record", what, in->pos);
    }
    else if (r->has_init != in->has_init)
        fail("initializer presence differs from the scan-1 record", in->name, in->pos);
    else if (type_norm(r->type) != type_norm(in->type))
        fail("declared type differs from the scan-1 record", in->name, in->pos);
    else
        countf("gen.ok", cn[cls], kind_name(in->kind));
}

static int recording(void)
{
    if (g_s3p1_narrow > 0)
        return 0;
    return g_s3p1_pass == S3P1_SCAN1 || (g_s3p1_pass == S3P1_GEN && g_s3p1_verify);
}

static void file_row(struct S3Row *in, int cls)
{
    in->gen = g_src_generation;
    if (in->pos <= 0)
        fail("declaration without a source position", in->name, in->pos);
    else if (g_s3p1_pass == S3P1_SCAN1)
        scan1_row(in);
    else
        gen_row(in, cls);
}

void s3p1_header_begin(void)
{
    if (!s_verify_init)
        verify_init();
    s_nrow = 0;
    s_niv = 0;
    s_stamp++;
    s_body_end = LONG_MAX;
    s_resolved_rows = -1;
    s_resolved_ivs = -1;
    s_fn[0] = 0;
    s_pending[0] = 0;
    s_unscanned_enum = 0;
    s_incomplete = 0;
    s_overflow = 0;
}

void s3p1_body_begin(const char *name)
{
    snprintf(s_fn, sizeof(s_fn), "%s", name);
}

static int decl_class(int mode, int is_static)
{
    int bind = mode == (int)DECL_MODE_BIND || g_bind_overlay_on;
    int cap = is_static ? scan_mode == 0 : mode == (int)DECL_MODE_CAPTURE;

    if (bind)
        return C_BIND;
    return scan_mode != 0 || !cap ? C_PROBE : C_CAP;
}

void s3p1_decl(int mode, int is_static, int status_function, int declared_type,
               const struct LocalDeclResult *r, long end, int has_init)
{
    struct S3Row in;

    if (!recording())
        return;
    memset(&in, 0, sizeof(in));
    in.ns = NS_ORD;
    in.pos = r->s3p1_pos;
    in.decl_end = end;
    if (status_function) /* the parameter list is parsed by a callback in some modes only */
        in.decl_end = in.pos + (long)strlen(r->source_name);
    in.type = declared_type;
    in.has_init = has_init;
    in.kind = status_function ? K_BLOCKFN : is_static ? K_STATIC : r->is_extern ? K_EXTERN : K_LOCAL;
    if (r->direct_funcptr)
        in.flags |= F_FPTR;
    if (r->dim_count > 0 || r->arrlen != 0)
        in.flags |= F_ARRAY;
    if (r->ptr_dim_count > 0)
        in.flags |= F_PTRDIM;
    if (r->is_register)
        in.flags |= F_REG;
    if (r->vla_pending)
        in.flags |= F_VLA;
    if (r->funcret)
        in.flags |= F_FUNCRET;
    snprintf(in.name, sizeof(in.name), "%s", r->source_name);
    file_row(&in, decl_class(mode, is_static));
}

static void simple_row(const char *name, long pos, int ns, int kind, int type, long end)
{
    struct S3Row in;

    memset(&in, 0, sizeof(in));
    in.ns = ns;
    in.kind = kind;
    in.pos = pos;
    in.decl_end = end;
    in.type = type;
    snprintf(in.name, sizeof(in.name), "%s", name);
    file_row(&in, g_s3p1_pass == S3P1_GEN && (g_bind_overlay_on || scan_mode != 0) ? C_PROBE : C_OTHER);
}

void s3p1_enum(const char *name, long pos)
{
    if (!recording() || current_tag_scope_depth() <= 0)
        return;
    simple_row(name, pos, NS_ORD, K_ENUM, TYPE_INT, g_lex.tok_start_pos);
}

void s3p1_typedef(const char *name, int type, long pos)
{
    if (!recording() || g_func_pass.scope_depth <= 0)
        return;
    simple_row(name, pos, NS_ORD, K_TYPEDEF, type, g_lex.tok_start_pos);
}

void s3p1_tag(const char *name, long pos)
{
    if (!recording() || current_tag_scope_depth() <= 0)
        return;
    simple_row(name, pos, NS_TAG, K_TAG, 0, pos);
}

/* A block-scope _Static_assert makes the identity binding give up on the
 * block (a barrier), like a tag or an enumerator does. */
void s3p1_assert(long pos)
{
    if (!recording() || g_func_pass.scope_depth <= 0)
        return;
    simple_row("_Static_assert", pos, NS_TAG, K_ASSERT, 0, pos);
}

void s3p1_param(const char *name, int type, int kr, long pos)
{
    struct S3Row in;

    if (g_s3p1_pass != S3P1_OUT || g_func_pass.scope_depth != 0)
        return;
    memset(&in, 0, sizeof(in));
    in.ns = NS_ORD;
    in.kind = kr ? K_KR : K_PARAM;
    in.pos = pos;
    in.decl_end = g_lex.tok_start_pos;
    in.type = type;
    in.gen = g_src_generation;
    snprintf(in.name, sizeof(in.name), "%s", name);
    if (pos <= 0)
        fail("parameter without a source position", name, pos);
    else
        scan1_row(&in);
}

void s3p1_kr_type(const char *name, int type)
{
    int i;

    for (i = s_nrow - 1; i >= 0; --i)
        if (s_row[i].kind == K_KR && !strcmp(s_row[i].name, name)) {
            s_row[i].type = type;
            return;
        }
}

static void add_iv(long open, long end)
{
    if (s_niv >= s_capiv) {
        s_capiv = s_capiv ? s_capiv * 2 : 64;
        s_iv = (struct S3Iv *)realloc(s_iv, (size_t)s_capiv * sizeof(*s_iv));
        if (s_iv == NULL)
            fatal("out of memory");
    }
    s_iv[s_niv].open = open;
    s_iv[s_niv].end = end;
    s_niv++;
}

static void resolve(void);

/* The generation pass builds the same blocks again: each must be one scan 1 saw,
 * with the same end. */
static void check_iv(long open, long end)
{
    int lo = 0, hi, mid;

    resolve();
    hi = s_niv - 1;
    while (lo <= hi) {
        mid = (lo + hi) / 2;
        if (s_iv[mid].open == open) {
            if (s_iv[mid].end != end)
                fail("a block ends elsewhere than scan 1 recorded", NULL, open);
            else
                count("iv.gen_ok");
            return;
        }
        if (s_iv[mid].open < open)
            lo = mid + 1;
        else
            hi = mid - 1;
    }
    if (s_incomplete)
        count("iv.incomplete_scan1");
    else
        fail("generation pass builds a block scan 1 did not", NULL, open);
}

void s3p1_span(long open, long end)
{
    if (!recording())
        return;
    if (g_s3p1_pass == S3P1_GEN)
        check_iv(open, end);
    else
        add_iv(open, end);
}

void s3p1_body_span(long open, long end)
{
    if (!recording())
        return;
    s_body_end = end;
    if (g_s3p1_pass == S3P1_GEN)
        check_iv(open, end);
    else
        add_iv(open, end);
}

static int cmp_iv(const void *a, const void *b)
{
    const struct S3Iv *x = (const struct S3Iv *)a;
    const struct S3Iv *y = (const struct S3Iv *)b;

    if (x->open != y->open)
        return x->open < y->open ? -1 : 1;
    if (x->end != y->end)
        return x->end > y->end ? -1 : 1;
    return 0;
}

static int cmp_rowpos(const void *a, const void *b)
{
    long x = s_sort_rows[*(const int *)a].pos;
    long y = s_sort_rows[*(const int *)b].pos;

    return x < y ? -1 : x > y ? 1 : 0;
}

/* A second object of the same name in one block is invalid C that the
 * compiler accepts; its live binding is the first, the record's is the
 * latest. */
static void mark_redecl(struct S3Row *r)
{
    struct S3Bucket *b = &s_nb[hash_name(r->name) & (unsigned)s_hmask];
    int i;

    if (b->stamp != s_stamp)
        return;
    for (i = b->head; i >= 0; i = s_row[i].nnext) {
        const struct S3Row *o = &s_row[i];

        if (o->iv == r->iv && o->pos < r->pos && o->ns == NS_ORD &&
            (o->kind == K_LOCAL || o->kind == K_STATIC) && !strcmp(o->name, r->name)) {
            r->redecl = 1;
            count("invalid_redecl");
            return;
        }
    }
}

/* Dedupes the intervals (a same-open pair with another end is a failure),
 * checks they nest, and gives every record the end of its innermost interval. */
static void resolve(void)
{
    int i, ii, sp, n;
    int *order;
    struct S3Iv **stk;

    if (s_resolved_rows == s_nrow && s_resolved_ivs == s_niv)
        return;
    s_resolved_rows = s_nrow;
    s_resolved_ivs = s_niv;
    if (s_niv > 0)
        qsort(s_iv, (size_t)s_niv, sizeof(s_iv[0]), cmp_iv);
    n = 0;
    for (i = 0; i < s_niv; ++i) {
        if (n > 0 && s_iv[n - 1].open == s_iv[i].open) {
            if (s_iv[n - 1].end != s_iv[i].end)
                fail("a block opens twice with different ends", NULL, s_iv[i].open);
            else
                count("iv.revisit_same");
            continue;
        }
        s_iv[n++] = s_iv[i];
    }
    s_niv = n;
    s_resolved_ivs = n;
    stk = (struct S3Iv **)malloc(((size_t)n + 1) * sizeof(*stk));
    order = (int *)malloc(((size_t)s_nrow + 1) * sizeof(*order));
    if (stk == NULL || order == NULL)
        fatal("out of memory");
    sp = 0;
    for (i = 0; i < n; ++i) {
        while (sp > 0 && stk[sp - 1]->end <= s_iv[i].open)
            sp--;
        if (sp > 0 && s_iv[i].end > stk[sp - 1]->end)
            fail("blocks overlap without nesting", NULL, s_iv[i].open);
        if (g_s3p1_verify && src != NULL && s_iv[i].open >= 0 && s_iv[i].end < src_len &&
            src[s_iv[i].open] == '{' && src[s_iv[i].end] != '}')
            fail("a block does not end at its closing brace", NULL, s_iv[i].open);
        stk[sp++] = &s_iv[i];
    }
    for (i = 0; i < s_nrow; ++i) {
        order[i] = i;
        s_row[i].iv = s_row[i].par = -1;
        s_row[i].redecl = 0;
        s_row[i].bar_ok = 0;
    }
    s_sort_rows = s_row;
    if (s_nrow > 0)
        qsort(order, (size_t)s_nrow, sizeof(order[0]), cmp_rowpos);
    ii = 0;
    sp = 0;
    for (i = 0; i < s_nrow; ++i) {
        struct S3Row *r = &s_row[order[i]];

        if (r->kind == K_PARAM || r->kind == K_KR) {
            r->scope_end = s_body_end;
            continue;
        }
        while (ii < n && s_iv[ii].open <= r->pos) {
            while (sp > 0 && stk[sp - 1]->end <= s_iv[ii].open)
                sp--;
            stk[sp++] = &s_iv[ii++];
        }
        while (sp > 0 && stk[sp - 1]->end <= r->pos)
            sp--;
        if (sp == 0)
            fail("a declaration lies outside every block", r->name, r->pos);
        else {
            r->scope_end = stk[sp - 1]->end;
            r->iv = (int)(stk[sp - 1] - s_iv);
            r->par = sp > 1 ? (int)(stk[sp - 2] - s_iv) : -1;
        }
        if (r->kind != K_TAG && r->kind != K_ASSERT && r->decl_end <= r->pos)
            fail("a declaration ends before it starts", r->name, r->pos);
        else if (r->decl_end > r->scope_end)
            fail("a declaration outlives its block", r->name, r->pos);
        if (r->iv >= 0 && (r->kind == K_LOCAL || r->kind == K_STATIC))
            mark_redecl(r);
    }
    free(stk);
    free(order);
}

/* ---- use lookup ---------------------------------------------------------- */

static const struct S3Row *range_lookup(const char *name, long pos)
{
    const struct S3Row *best = NULL;
    struct S3Bucket *b;
    int i;

    if (s_hmask == 0)
        return NULL;
    b = &s_nb[hash_name(name) & (unsigned)s_hmask];
    if (b->stamp != s_stamp)
        return NULL;
    for (i = b->head; i >= 0; i = s_row[i].nnext) {
        const struct S3Row *r = &s_row[i];

        if (r->ns != NS_ORD || r->kind == K_TYPEDEF || strcmp(r->name, name))
            continue;
        if (r->decl_end > pos || r->scope_end <= pos)
            continue;
        if (best == NULL || r->decl_end >= best->decl_end)
            best = r;
    }
    return best;
}

static int sym_in(const struct Sym *s, const struct Sym *arr, int n)
{
    return s >= arr && s < arr + n;
}

int s3p1_ordinary_decls(struct S3p4Rec *out, int max)
{
    int i, n = 0;

    resolve();
    for (i = 0; i < s_nrow; ++i) {
        const struct S3Row *r = &s_row[i];

        if (r->ns != NS_ORD || r->kind == K_TYPEDEF)
            continue;
        if (out != NULL && n < max) {
            out[n].pos = r->pos;
            out[n].decl_end = r->decl_end;
            out[n].scope_end = r->scope_end;
            out[n].kind = r->kind == K_PARAM || r->kind == K_KR ? S3P4_PARAM
                          : r->kind == K_LOCAL                  ? S3P4_LOCAL
                                                                : S3P4_OTHER;
            out[n].index = -1;
            snprintf(out[n].name, sizeof(out[n].name), "%s", r->name);
        }
        n++;
    }
    return n;
}

/* True when the block of the row, the one around it or anything inside its
 * scope holds a row of kind a or b (a tag and an enumerator, or a static
 * assertion): such spans keep the name-keyed barrier of the identity binding. */
static int block_holds(const struct S3Row *rr, int a, int b)
{
    int i;

    for (i = 0; i < s_nrow; ++i)
        if ((s_row[i].kind == a || s_row[i].kind == b) &&
            (s_row[i].iv == rr->iv || s_row[i].iv == rr->par ||
             (s_row[i].pos >= rr->pos && s_row[i].pos < rr->scope_end)))
            return 1;
    return 0;
}

static const char s_tagblock[] = "tagblock";
static const char s_array[] = "array";

static const char *barrier_class_scan(const struct S3Row *rr)
{
    if (rr == NULL)
        return NULL;
    if (rr->kind == K_EXTERN)
        return "extern";
    if (rr->flags & F_FPTR)
        return "funcptr";
    if (rr->flags & F_PTRDIM)
        return "rowptr";
    if (rr->flags & F_ARRAY)
        return s_array;
    if (block_holds(rr, K_TAG, K_ENUM))
        return s_tagblock;
    if (block_holds(rr, K_ASSERT, K_ASSERT))
        return "static_assert";
    return NULL;
}

/* The scan over every row is made once per row: a reader asks per identifier. */
static const char *barrier_class(const struct S3Row *rr)
{
    struct S3Row *w = (struct S3Row *)rr;

    if (rr == NULL)
        return NULL;
    if (!w->bar_ok) {
        w->bar = barrier_class_scan(rr);
        w->bar_ok = 1;
    }
    return w->bar;
}

/* The live symbol a barrier leaves to the name-keyed path. A tag or enumerator
 * in the block says nothing about a data pointer, whose pointee type the member
 * and subscript lowering needs; every other barrier holds. */
static int barrier_holds(const struct S3Row *rr, const struct Sym *live)
{
    const char *bar = barrier_class(rr);

    return bar != NULL &&
           ((bar != s_tagblock && bar != s_array) || live == NULL || type_ptr_depth(live->type) == 0);
}

/* Called as the AST build resolves an identifier: sym is the live symbol,
 * hidden the one a pending declaration of the same name hides, decl_id the
 * bound declaration (0: none), bind_arena whether this is the bind build. */
void s3p1_use(const char *name, long pos, const struct Sym *sym, const struct Sym *hidden,
              int bind_arena, int is_enum, int decl_id)
{
    const struct S3Row *rr;
    const struct AstBoundDecl *bd;
    const char *ctx;
    const char *lc;
    const char *rc;
    const char *cause = NULL;
    long lkey = 0;
    int agree;
    char key[80];

    if (!g_s3p1_verify || g_s3p1_pass != S3P1_GEN || g_s3p1_narrow > 0)
        return;
    resolve();
    ctx = bind_arena ? (decl_id > 0 ? "bind" : "bind0") : "realo";
    rr = range_lookup(name, pos);
    bd = decl_id > 0 ? ast_bind_decl(decl_id) : NULL;
    if (is_enum) {
        lc = "enum";
        agree = rr != NULL && rr->kind == K_ENUM;
    } else {
        const struct Sym *s = sym != NULL ? sym : hidden;

        if (bd != NULL && bd->r.s3p1_pos != 0) {
            lc = "bound";
            lkey = bd->r.s3p1_pos;
        } else if (s == NULL) {
            lc = "none";
        } else if (sym_in(s, globals, MAX_SYMS)) {
            lc = "global";
        } else if (s->s3p1_pos != 0) {
            lc = sym != NULL ? "local" : "hidden";
            lkey = s->s3p1_pos;
        } else if (sym_in(s, locals, MAX_LOCALS)) {
            lc = "localnokey";
        } else {
            lc = "viewnokey";
        }
        if (rr == NULL || rr->kind == K_BLOCKFN)
            agree = !strcmp(lc, "none") || !strcmp(lc, "global");
        else if (rr->kind == K_ENUM)
            agree = !strcmp(lc, "none") && find_enum_const(name) >= 0;
        else
            agree = lkey != 0 && lkey == rr->pos;
    }
    rc = rr == NULL ? "none" : kind_name(rr->kind);
    snprintf(key, sizeof(key), "use.%s.%s.%s.%s", ctx, agree ? "ok" : "BAD", lc, rc);
    count(key);
    if (agree)
        return;
    if (bind_arena && decl_id <= 0)
        cause = barrier_class(rr);
    if (is_enum && s_unscanned_enum)
        cause = "unscanned_enum";
    /* The record is right: a block enumerator hides the variable, but the
     * live lookup of the parent still finds the variable. */
    if (!is_enum && rr != NULL && rr->kind == K_ENUM)
        cause = "enum_shadow";
    if (rr != NULL && rr->redecl)
        cause = "invalid_redecl";
    if (s_incomplete)
        cause = "incomplete_scan1";
    if (cause != NULL) {
        countf("use.barrier", cause, "");
        return;
    }
    {
        char what[120];

        snprintf(what, sizeof(what), "%s [live %s/%ld, record %s/%ld]", name, lc, lkey, rc,
                 rr != NULL ? rr->pos : -1L);
        fail("an identifier resolves differently from the position lookup", what, pos);
    }
}

void s3p1_func_end(void)
{
    int i;

    if (!g_s3p1_verify)
        return;
    resolve();
    for (i = 0; i < s_nrow; ++i)
        if (!s_row[i].seen_gen && s_row[i].kind != K_PARAM && s_row[i].kind != K_KR)
            countf("scan1.not_in_gen", kind_name(s_row[i].kind), "");
    count("functions");
    fail_pending();
}

/* ---- S3p6a: the record as the identity of an identifier ------------------ */

/* The record an identifier the generation pass builds names, for AstNode::rec.
 * 0 when there is none to name: any other pass, a speculative narrowing parse,
 * or a function whose record is incomplete (including more rows than rec holds).
 * AST_REC_NONE when no row covers the position (a global, an enumerator of the
 * file, an undeclared name). */
short s3p1_ident_rec(const char *name, long pos)
{
    const struct S3Row *rr;

    if (g_s3p1_pass != S3P1_GEN || g_s3p1_narrow > 0 || s_incomplete)
        return 0;
    resolve();
    rr = range_lookup(name, pos);
    if (rr == NULL || rr->kind == K_BLOCKFN)
        return AST_REC_NONE;
    return (short)(rr - s_row + 1);
}

enum {
    RD_HIT, RD_NONE, RD_BARRIER, RD_SCAN1, RD_REJECTED, RD_NARROW, RD_CLONE, RD_INCOMPLETE,
    RD_OVERFLOW, RD_UNBORN, RD_ENUM, RD_REDECL, RD_STALE, RD_OTHER, RD_N
};

#define RD_KEYS(site) \
    { "S3p6a." site ".hit", "S3p6a." site ".none", "S3p6a." site ".barrier", \
      "S3p6a." site ".scan1", "S3p6a." site ".rejected", "S3p6a." site ".narrow", \
      "S3p6a." site ".clone", "S3p6a." site ".incomplete", "S3p6a." site ".overflow", \
      "S3p6a." site ".unborn", "S3p6a." site ".enum", "S3p6a." site ".redecl", \
      "S3p6a." site ".stale", "S3p6a." site ".other" }

static void reader_count(int site, int cls)
{
    static const char *const key[S3P6A_SITES][RD_N] = {
        RD_KEYS("cap"), RD_KEYS("szcnt"), RD_KEYS("szfor"), RD_KEYS("mir")
    };

    bind_stat(key[site][cls]);
}

/* The symbol the row declares, when its declaration is live: the frame's locals
 * hold it, or the bind overlay does (a declaration the bind pre-installs). */
static struct Sym *live_sym(const struct S3Row *rr)
{
    struct Sym *o;
    int i;

    for (i = g_frame.nlocals - 1; i >= 0; --i)
        if (locals[i].s3p1_pos == rr->pos)
            return &locals[i];
    o = ast_bind_overlay_find(rr->name);
    return o != NULL && o->s3p1_pos == rr->pos ? o : NULL;
}

/* The local symbol an identifier names, from its record. Answers the live
 * scope's lookup by name (find_local) for every identifier the record cannot
 * stand in for, counting why: a barrier row (a block that declares a tag or an
 * enumerator, an extern, function pointer or array: the identity binding keeps
 * its name-keyed answer for those), an identifier of scan 1 or a narrowing parse
 * (no record is attached), an inline clone, an incomplete or overlong record, an
 * enumerator, a redeclaration, or a declaration that is not live (a span the
 * identity binding never installs). With DCC_S3P1_VERIFY the answers are checked
 * against the lookup by name. */
struct Sym *s3p1_reader_local(const struct AstNode *n, int site)
{
    const struct S3Row *rr = NULL;
    struct Sym *ans = NULL;
    int cls;

    if (n->rec == AST_REC_NONE) {
        cls = RD_NONE;
    } else if (n->rec == AST_REC_CLONE) {
        cls = RD_CLONE;
    } else if (n->rec == 0) {
        if (g_s3p1_pass == S3P1_SCAN1)
            cls = g_s3p1_replay ? RD_REJECTED : RD_SCAN1;
        else if (g_s3p1_narrow > 0)
            cls = RD_NARROW;
        else if (s_overflow)
            cls = RD_OVERFLOW;
        else if (s_incomplete)
            cls = RD_INCOMPLETE;
        else
            cls = RD_OTHER;
    } else if (n->rec > s_nrow || strcmp(s_row[n->rec - 1].name, n->sval)) {
        cls = RD_STALE;
    } else {
        rr = &s_row[n->rec - 1];
        if (rr->kind == K_ENUM)
            cls = RD_ENUM;
        else if (rr->redecl)
            cls = RD_REDECL;
        else if (barrier_class(rr) != NULL)
            cls = RD_BARRIER;
        else if ((ans = live_sym(rr)) == NULL)
            cls = RD_UNBORN;
        else
            cls = RD_HIT;
    }
    reader_count(site, cls);
    if (cls != RD_HIT && cls != RD_NONE)
        return find_local(n->sval);
    if (g_s3p1_verify && find_local(n->sval) != ans)
        fail("a reader's local symbol differs from the position lookup", n->sval, n->pos);
    return ans;
}

/* Bind n->sym to the live Sym named by a block-local record. */
void s3p1_ident_use(struct AstNode *n, const struct AstArena *ar)
{
    const struct S3Row *rr;
    struct Sym *live;

    if (n->rec <= 0 || n->sym != NULL || ar != &g_ast_arena || s_incomplete)
        return;
    if (n->rec > s_nrow || strcmp(s_row[n->rec - 1].name, n->sval) != 0)
        return;
    rr = &s_row[n->rec - 1];
    if (rr->kind == K_ENUM || rr->redecl)
        return;
    live = live_sym(rr);
    if (live != NULL && !barrier_holds(rr, live) && !type_is_struct_object(live->type))
        n->sym = live;
}

/* Return the live symbol identified by the declaration record. */
struct Sym *s3p1_ident_sym(const struct AstNode *n, struct Sym *old)
{
    const struct S3Row *rr;
    struct Sym *live;

    if (n->rec == 0)
        return old;
    if (n->rec == AST_REC_NONE)
        return sym_in(old, globals, MAX_SYMS) ? old : NULL;
    if (n->rec == AST_REC_CLONE || n->rec < 0)
        return old;
    if (n->rec > s_nrow || s_incomplete || strcmp(s_row[n->rec - 1].name, n->sval) != 0)
        return old;
    rr = &s_row[n->rec - 1];
    live = live_sym(rr);
    if (barrier_holds(rr, live))
        return old;
    if (rr->kind == K_BLOCKFN)
        return sym_in(old, globals, MAX_SYMS) ? old : NULL;
    if (rr->kind == K_ENUM)
        return NULL;
    if (rr->redecl)
        return sym_in(old, globals, MAX_SYMS) ? old : NULL;
    if (live != NULL)
        return live;
    return sym_in(old, globals, MAX_SYMS) ? old : NULL;
}
