/* S3p1 PHASE 0 SCRATCH (never committed). DCC_S3P1 bit mask:
 *   1 record declarations per pass, compare them per function at its end
 *   2 run the pre-pass (scan_function_body, narrowing off) before the real passes
 *   4 digest the state image before/after the pre-pass rollback
 *   8 compare every ident build with the range lookup (S3p2)
 *  16 print (to DCC_S3P1_LOG); without it the code computes silently
 *  32 run the pre-pass after scan_function_body_ident_counts instead of first
 */
#include "dcc.h"
#include "dcc_ast.h"
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { P_PRE = 1, P_SCAN1 = 2, P_CAP = 3, P_BIND = 4, P_PROBE = 5, P_PARAM = 6 };
enum { K_PARAM = 1, K_KR = 2, K_LOCAL = 3, K_STATIC = 4, K_EXTERN = 5, K_ENUM = 6,
       K_TYPEDEF = 7, K_BLOCKFN = 8, K_TAG = 9 };
#define OPEN_END LONG_MAX

struct S3Rec {
    int pass;
    long gen;
    long pos;
    char name[64];
    int kind;
    int flags;
    int type;
    long decl_end;
    long scope_end;
    int depth;
    int has_init;
    int fseq;
};

int g_s3p1_mask = -1;
int g_s3p1_pass;
int g_s3p1_narrow;
int g_s3p1_in_def;
int g_s3p1_txn;
long g_s3p1_name_pos, g_s3p1_leave_pos;
static int s_valid;
static FILE *s_log;
static struct S3Rec *s_rec;
static int s_n, s_cap;
static char s_fn[64];
static long s_final_gen;

extern char __data_start, _end;
static unsigned char *s_im[2];
static size_t s_im_n;

static void s3_init(void)
{
    const char *v = getenv("DCC_S3P1");
    const char *l = getenv("DCC_S3P1_LOG");

    g_s3p1_mask = v != NULL ? atoi(v) : 0;
    if ((g_s3p1_mask & 16) && l != NULL)
        s_log = fopen(l, "a");
}

int s3p1_mask(void)
{
    if (g_s3p1_mask < 0)
        s3_init();
    return g_s3p1_mask;
}

#define LOG(...) do { if (s_log) { fprintf(s_log, __VA_ARGS__); } } while (0)

static int eff_pass(int mode_bind, int mode_cap)
{
    int p = g_s3p1_pass;

    if (p == 3) {
        if (mode_bind || g_bind_overlay_on)
            return P_BIND;
        if (scan_mode != 0 || !mode_cap)
            return P_PROBE;
        return P_CAP;
    }
    return p;
}

void s3p1_func_begin(const char *name)
{
    s3p1_mask();
    s_valid = 0;
    snprintf(s_fn, sizeof(s_fn), "%s", name);
}

void s3p1_par_reset(void)
{
    s_n = 0;
    s_valid = 0;
}

static void add_rec(int pass, int kind, const char *name, int type, int flags,
                    int has_init, long pos, long decl_end)
{
    struct S3Rec *r;

    if (s_n >= s_cap) {
        s_cap = s_cap ? s_cap * 2 : 256;
        s_rec = (struct S3Rec *)realloc(s_rec, (size_t)s_cap * sizeof(*s_rec));
        if (s_rec == NULL)
            exit(99);
    }
    r = &s_rec[s_n++];
    memset(r, 0, sizeof(*r));
    r->pass = pass;
    r->gen = g_src_generation;
    r->pos = pos;
    snprintf(r->name, sizeof(r->name), "%s", name);
    r->kind = kind;
    r->flags = flags;
    r->type = type;
    r->decl_end = decl_end;
    r->scope_end = OPEN_END;
    r->depth = g_func_pass.scope_depth;
    r->has_init = has_init;
    r->fseq = g_func_pass.for_decl_seq;
}

/* A declarator resolved (decl_resolve_declarator / _static_declarator). */
void s3p1_decl(int mode, int is_static, int status_function, const struct LocalDeclResult *r,
               long end, int has_init)
{
    int pass;
    int kind;
    int flags = 0;

    if (!(s3p1_mask() & 1) || g_s3p1_narrow > 0 || g_s3p1_pass == 0)
        return;
    pass = eff_pass(mode == DECL_MODE_BIND, mode == DECL_MODE_CAPTURE || (mode < 0 && scan_mode == 0));
    if (status_function)
        kind = K_BLOCKFN;
    else if (is_static)
        kind = K_STATIC;
    else if (r->is_extern)
        kind = K_EXTERN;
    else
        kind = K_LOCAL;
    if (g_func_pass.for_decl_seq >= 0)
        flags |= 1;
    if (r->direct_funcptr)
        flags |= 2;
    if (r->dim_count > 0 || r->arrlen != 0)
        flags |= 4;
    if (r->ptr_dim_count > 0)
        flags |= 8;
    if (r->is_register)
        flags |= 16;
    if (r->vla_pending)
        flags |= 32;
    if (r->funcret)
        flags |= 64;
    add_rec(pass, kind, r->source_name, r->type, flags, has_init, g_s3p1_name_pos, end);
}

void s3p1_enum(const char *name, long pos)
{
    if (!(s3p1_mask() & 1) || g_s3p1_narrow > 0 || g_s3p1_pass == 0 ||
        current_tag_scope_depth() <= 0)
        return;
    add_rec(eff_pass(0, 1), K_ENUM, name, TYPE_INT, 0, 0, pos, g_lex.tok_start_pos);
}

void s3p1_typedef(const char *name, int type, long pos)
{
    if (!(s3p1_mask() & 1) || g_s3p1_narrow > 0 || g_s3p1_pass == 0 ||
        g_func_pass.scope_depth <= 0)
        return;
    add_rec(eff_pass(0, 1), K_TYPEDEF, name, type, 0, 0, pos, g_lex.tok_start_pos);
}

void s3p1_tag(const char *name, long pos)
{
    if (!(s3p1_mask() & 1) || g_s3p1_narrow > 0 || g_s3p1_pass == 0 ||
        current_tag_scope_depth() <= 0)
        return;
    add_rec(eff_pass(0, 1), K_TAG, name, 0, 0, 0, pos, pos);
}

void s3p1_param(const char *name, int type, int kr, long pos)
{
    if (!(s3p1_mask() & 1) || g_func_pass.scope_depth != 0 || g_s3p1_pass != 0)
        return;
    add_rec(P_PARAM, kr ? K_KR : K_PARAM, name, type, 0, 0, pos, g_lex.tok_start_pos);
}

void s3p1_kr_type(const char *name, int type)
{
    int i;

    for (i = s_n - 1; i >= 0; --i)
        if (s_rec[i].pass == P_PARAM && !strcmp(s_rec[i].name, name)) {
            s_rec[i].type = type;
            return;
        }
}

void s3p1_scope_leave(void)
{
    int i;
    long end = g_s3p1_leave_pos != 0 ? g_s3p1_leave_pos : g_lex.tok_start_pos;

    g_s3p1_leave_pos = 0;
    if (!(s3p1_mask() & 1) || g_s3p1_pass != P_PRE)
        return;
    for (i = s_n - 1; i >= 0; --i)
        if (s_rec[i].scope_end == OPEN_END && s_rec[i].depth == g_func_pass.scope_depth &&
            s_rec[i].pass == P_PRE && !(s_rec[i].flags & 1))
            s_rec[i].scope_end = end;
}

void s3p1_for_pop(int for_seq)
{
    int i;
    long end = g_s3p1_leave_pos != 0 ? g_s3p1_leave_pos : g_lex.tok_start_pos;

    g_s3p1_leave_pos = 0;
    if (!(s3p1_mask() & 1) || g_s3p1_pass != P_PRE)
        return;
    for (i = s_n - 1; i >= 0; --i)
        if ((s_rec[i].flags & 1) && s_rec[i].scope_end == OPEN_END &&
            s_rec[i].pass == P_PRE && s_rec[i].fseq == for_seq)
            s_rec[i].scope_end = end;
}

/* ---- S3p2: range lookup ------------------------------------------------- */

static long eff_end(const struct S3Rec *r)
{
    long e = r->scope_end;
    int i;

    for (i = 0; i < s_n; ++i)
        if (s_rec[i].pass == r->pass && s_rec[i].pos == r->pos && s_rec[i].scope_end < e)
            e = s_rec[i].scope_end;
    return e;
}

static const struct S3Rec *range_lookup(const char *name, long pos)
{
    const struct S3Rec *best = NULL;
    int i;

    for (i = 0; i < s_n; ++i) {
        const struct S3Rec *r = &s_rec[i];

        if ((r->pass != P_PRE && r->pass != P_PARAM) || r->kind == K_TAG || r->kind == K_TYPEDEF)
            continue;
        if (r->decl_end > pos || strcmp(r->name, name) || eff_end(r) <= pos)
            continue;
        if (best == NULL || r->decl_end >= best->decl_end)
            best = r;
    }
    return best;
}

struct UseCount {
    char key[48];
    long n;
};
static struct UseCount s_use[256];
static int s_nuse;
static int s_use_exit;

static void use_dump(void)
{
    int i;

    for (i = 0; i < s_nuse; ++i)
        LOG("U %s %ld\n", s_use[i].key, s_use[i].n);
    if (s_log)
        fflush(s_log);
}

static void use_count(const char *key)
{
    int i;

    for (i = 0; i < s_nuse; ++i)
        if (!strcmp(s_use[i].key, key)) {
            s_use[i].n++;
            return;
        }
    if (s_nuse < 256) {
        snprintf(s_use[s_nuse].key, sizeof(s_use[s_nuse].key), "%s", key);
        s_use[s_nuse++].n = 1;
    }
    if (!s_use_exit) {
        s_use_exit = 1;
        atexit(use_dump);
    }
}

static int sym_in(const struct Sym *s, const struct Sym *arr, int n)
{
    return s >= arr && s < arr + n;
}

/* Called at an ident build with the live result (sym; hidden = the symbol a
 * pending same-name declaration hides) and the ident's own position. */
void s3p1_use(const char *name, long pos, const struct Sym *sym, const struct Sym *hidden,
              int bind_arena, int is_enum, int decl_id)
{
    const struct S3Rec *rr;
    const char *ctx;
    const char *lc;
    const char *rc;
    long lkey = 0;
    int agree;
    char key[48];
    static int detail;
    const struct AstBoundDecl *bd = decl_id > 0 ? ast_bind_decl(decl_id) : NULL;

    if (!(s3p1_mask() & 8) || !s_valid)
        return;
    if (g_s3p1_narrow > 0)
        ctx = "narrow";
    else if (g_s3p1_pass == 1)
        ctx = "pre";
    else if (g_s3p1_pass == 2)
        ctx = "scan1";
    else if (g_s3p1_pass == 3)
        ctx = bind_arena ? (decl_id > 0 ? "bind" : "bind0") : "realo";
    else
        ctx = "other";
    rr = range_lookup(name, pos);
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
        if (rr == NULL)
            agree = !strcmp(lc, "none") || !strcmp(lc, "global");
        else if (rr->kind == K_BLOCKFN)
            agree = !strcmp(lc, "none") || !strcmp(lc, "global");
        else if (rr->kind == K_ENUM)
            agree = !strcmp(lc, "none") && find_enum_const(name) >= 0;
        else
            agree = lkey != 0 && lkey == rr->pos;
    }
    rc = rr == NULL ? "none" : rr->kind == K_PARAM || rr->kind == K_KR ? "param"
         : rr->kind == K_ENUM ? "enum" : rr->kind == K_BLOCKFN ? "blockfn"
         : rr->kind == K_STATIC ? "static" : rr->kind == K_EXTERN ? "extern" : "local";
    snprintf(key, sizeof(key), "%s %s %s %s", ctx, agree ? "OK" : "MISMATCH", lc, rc);
    use_count(key);
    if ((s3p1_mask() & 64) && (!strcmp(ctx, "realo") || !strncmp(ctx, "bind", 4)))
        LOG("UA %s fn=%s name=%s pos=%ld %s live=%s/%ld range=%s/%ld\n", ctx, s_fn, name, pos,
            agree ? "OK" : "MISMATCH", lc, lkey, rc, rr != NULL ? rr->pos : -1L);
    if (!agree && detail < 4000)
        {
            detail++;
            LOG("UD %s fn=%s name=%s pos=%ld live=%s/%ld range=%s/%ld\n", ctx, s_fn, name, pos,
                lc, lkey, rc, rr != NULL ? rr->pos : -1L);
        }
}

/* ---- per-function comparison -------------------------------------------- */

static const struct S3Rec *find_in(int pass, long pos)
{
    int i;

    for (i = 0; i < s_n; ++i)
        if (s_rec[i].pass == pass && s_rec[i].pos == pos)
            return &s_rec[i];
    return NULL;
}

static const char *kind_name(int k)
{
    static const char *n[] = {"?", "param", "kr", "local", "static", "extern", "enum", "typedef",
                              "blockfn", "tag"};
    return k >= 0 && k <= 9 ? n[k] : "?";
}

void s3p1_func_end(void)
{
    int i;
    int cnt[8] = {0};

    if (!(s3p1_mask() & 1))
        return;
    for (i = 0; i < s_n; ++i) {
        const struct S3Rec *r = &s_rec[i];
        const struct S3Rec *o;
        int p;

        if (r->pass < 1 || r->pass > 6)
            continue;
        if (r->pass != find_in(r->pass, r->pos)->pass)
            continue;
        if (find_in(r->pass, r->pos) != r)
            continue;                          /* duplicate visit of the same declarator */
        cnt[r->pass]++;
        if (r->pass == P_PARAM)
            continue;
        for (p = 1; p <= 4; ++p) {
            if (p == r->pass || (r->pass != P_PRE && p != P_PRE) || r->pass == P_BIND)
                continue;
            o = find_in(p, r->pos);
            if (o == NULL) {
                if (p <= P_CAP && r->pass <= P_CAP)
                    LOG("M %d_not_in_%d fn=%s pos=%ld name=%s kind=%s type=%d\n", r->pass, p,
                        s_fn, r->pos, r->name, kind_name(r->kind), r->type);
            } else if (r->pass < p) {
                if (strcmp(o->name, r->name))
                    LOG("M name fn=%s pos=%ld %s(%d) vs %s(%d)\n", s_fn, r->pos, r->name,
                        r->pass, o->name, p);
                else if (o->type != r->type)
                    LOG("M type fn=%s pos=%ld name=%s %d:%d vs %d:%d\n", s_fn, r->pos, r->name,
                        r->pass, r->type, p, o->type);
                else if (o->kind != r->kind || o->flags != r->flags)
                    LOG("M shape fn=%s pos=%ld name=%s %d:%d/%d vs %d:%d/%d\n", s_fn, r->pos,
                        r->name, r->pass, r->kind, r->flags, p, o->kind, o->flags);
                if (o->gen != r->gen)
                    LOG("M gen fn=%s pos=%ld name=%s %d:%ld vs %d:%ld\n", s_fn, r->pos, r->name,
                        r->pass, r->gen, p, o->gen);
            }
        }
    }
    LOG("F fn=%s pre=%d scan1=%d cap=%d bind=%d probe=%d param=%d final_gen=%ld\n", s_fn,
        cnt[1], cnt[2], cnt[3], cnt[4], cnt[5], cnt[6], (long)g_src_generation);
    LOG("N fn=%s", s_fn);
    for (i = 0; i < s_n; ++i)
        if (s_rec[i].pass == P_PRE || s_rec[i].pass == P_PARAM)
            LOG(" %s:%s:%ld:%ld:%ld:%d:%d:d%d", s_rec[i].name, kind_name(s_rec[i].kind), s_rec[i].pos,
                s_rec[i].decl_end, s_rec[i].scope_end == OPEN_END ? -1L : s_rec[i].scope_end,
                s_rec[i].type, s_rec[i].flags, s_rec[i].depth);
    LOG("\n");
    if (s_log)
        fflush(s_log);
}

/* ---- the pre-pass ------------------------------------------------------- */

static void snap(int k)
{
    if (!s_im_n)
        s_im_n = (size_t)(&_end - &__data_start) & ~(size_t)3;
    if (!s_im[k])
        s_im[k] = (unsigned char *)malloc(s_im_n);
    memcpy(s_im[k], &__data_start, s_im_n);
}

static unsigned long s_live[2][8];
static struct Sym *gsave;

static unsigned long fnv(unsigned long h, const void *p, size_t n)
{
    const unsigned char *b = (const unsigned char *)p;

    while (n--)
        h = (h ^ *b++) * 1099511628211UL;
    return h;
}

extern unsigned long s3p1_global_hash_digest(void);

static void live_digest(unsigned long *out)
{
    unsigned long h;
    int i;

    out[0] = fnv(14695981039346656037UL, locals, (size_t)g_frame.nlocals * sizeof(locals[0]));
    h = 14695981039346656037UL;
    for (i = 0; i < nenum_consts; ++i) {
        h = fnv(h, enum_const_names[i], 64);
        h = fnv(h, &enum_const_values[i], sizeof(int));
    }
    out[1] = h;
    out[2] = fnv(14695981039346656037UL, struct_defs, (size_t)nstruct_defs * sizeof(struct_defs[0]));
    out[3] = fnv(14695981039346656037UL, field_defs, (size_t)nfield_defs * sizeof(field_defs[0]));
    out[4] = fnv(14695981039346656037UL, typedefs, (size_t)ntypedefs * sizeof(typedefs[0]));
    out[5] = fnv(14695981039346656037UL, globals, (size_t)nglobals * sizeof(globals[0]));
    out[6] = s3p1_global_hash_digest();
    h = 14695981039346656037UL;
    for (i = 0; i < nstrings; ++i) {
        h = fnv(h, strings[i], (size_t)string_len[i]);
        h = fnv(h, &string_len[i], sizeof(int));
        h = fnv(h, &string_wide[i], sizeof(int));
    }
    out[7] = h;
}

static void image_diff(void)
{
    size_t i, nw = s_im_n / 4;
    const unsigned *a = (const unsigned *)s_im[0], *b = (const unsigned *)s_im[1];

    for (i = 0; i < nw; ++i)
        if (a[i] != b[i])
            LOG("W fn=%s off=%lx a=%x b=%x\n", s_fn, (unsigned long)(i * 4), a[i], b[i]);
}

extern void s3p1_globals_rollback(int n);

void s3p1_prepass(struct Sym *fn, int type)
{
    LexState ls = lex_save();
    int saved_stack_check = opt_stack_check;
    int saved_nolocals = opt_no_narrow;
    int nl = g_frame.nlocals, lsz = g_frame.local_size, po = g_frame.param_offset;
    int nenum = nenum_consts, lbl = label_id, ng = nglobals, nstr = nstrings;
    int ret = current_return_type, hc = current_function_has_call, hv = current_function_has_vla;
    int fwd = g_vla_fwd_ngoto, sm = scan_mode;
    long gen0 = g_src_generation, len0 = src_len;
    int dig = (s3p1_mask() & 4) != 0;
    int scale = 0;

    s_valid = 0;
    gsave = (struct Sym *)malloc((size_t)(nglobals > 0 ? nglobals : 1) * sizeof(struct Sym));
    memcpy(gsave, globals, (size_t)nglobals * sizeof(struct Sym));
    if (dig) {
        snap(0);
        live_digest(s_live[0]);
    }
    g_s3p1_txn = 1;
    ast_bind_begin(0);
    opt_no_narrow = 1;
    current_return_type = type;
    current_function_has_call = 0;
    current_function_has_vla = 0;
    g_func_pass.static_local_func_index = (int)(fn - globals);
    g_func_pass.static_local_seq = 0;
    g_s3p1_pass = P_PRE;
    scan_function_body();
    g_s3p1_pass = 0;
    opt_no_narrow = saved_nolocals;
    ast_bind_end();
    g_s3p1_txn = 0;
    lex_restore(&ls);
    g_frame.nlocals = nl;
    g_frame.local_size = lsz;
    g_frame.param_offset = po;
    nenum_consts = nenum;
    opt_stack_check = saved_stack_check;
    label_id = lbl;
    if (nglobals != ng)
        s3p1_globals_rollback(ng);
    if (s3p1_mask() & 256)
        memcpy(globals, gsave, (size_t)ng * sizeof(struct Sym));
    if (nstrings != nstr) {
        int i;

        for (i = nstr; i < nstrings; ++i)
            free(strings[i]);
        nstrings = nstr;
    }
    current_return_type = ret;
    current_function_has_call = hc;
    current_function_has_vla = hv;
    g_vla_fwd_ngoto = fwd;
    scan_mode = sm;
    (void)scale;
    s_final_gen = g_src_generation;
    s_valid = 1;
    {
        int i;

        for (i = 0; i < s_n; ++i)
            if (s_rec[i].pass == P_PRE)
                s_rec[i].gen = s_final_gen;
    }
    if (dig) {
        snap(1);
        live_digest(s_live[1]);
        {
            static const char *nm[] = {"locals", "enums", "structs", "fields", "typedefs",
                                       "globals", "ghash", "strings"};
            int t;

            for (t = 0; t < 8; ++t)
                if (s_live[0][t] != s_live[1][t]) {
                    LOG("L fn=%s LIVE_DIFF %s\n", s_fn, nm[t]);
                    if (t == 5) {
                        int gi;

                        for (gi = 0; gi < ng; ++gi)
                            if (memcmp(&gsave[gi], &globals[gi], sizeof(struct Sym))) {
                                const unsigned char *pa = (const unsigned char *)&gsave[gi];
                                const unsigned char *pb = (const unsigned char *)&globals[gi];
                                size_t bo;

                                for (bo = 0; bo < sizeof(struct Sym); ++bo)
                                    if (pa[bo] != pb[bo])
                                        break;
                                LOG("G fn=%s global=%s byteoff=%lu a=%u b=%u\n", s_fn,
                                    globals[gi].name, (unsigned long)bo, pa[bo], pb[bo]);
                            }
                    }
                    if (s3p1_mask() & 128)
                        fprintf(stderr, "S3P1 LIVE_DIFF %s %s\n", s_fn, nm[t]);
                }
            LOG("L fn=%s live_checked\n", s_fn);
        }
        LOG("D fn=%s gen=%ld->%ld srclen=%ld->%ld nglobals=%d->%d nstrings=%d->%d\n", s_fn, gen0,
            (long)g_src_generation, len0, src_len, ng, nglobals, nstr, nstrings);
        image_diff();
    }
    free(gsave);
}
