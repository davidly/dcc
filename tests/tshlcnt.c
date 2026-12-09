/* tshlcnt (BUG-212): regression - a shift's result has the type of the promoted
 * left operand, never the count's.  The used value of `lv <<= (y, y)` or
 * `lv >>= (y, y)` for a 16-bit memory lvalue (array element, pointer
 * dereference, struct member) was left as the untruncated 32-bit shifted value
 * when `y` was a long or unsigned long declared in a nested block: the count
 * was typed only after lowering, so nothing narrowed it, and the shift took the
 * count's width.  Sibling count shapes that always worked, byte left operands
 * and the same shapes with the count declared at function scope are included.
 * Each function runs 5 inputs x 8 counts and prints one hash of the used value
 * and of the stored lvalue with its neighbours. */
#include <stdio.h>
#include <stdint.h>

static long g_st;

#define NEST(CT, STMT) { CT y = (CT)n; STMT }
#define FLAT(CT, STMT) CT y = (CT)n; STMT

#define DEFV(NAME, T, OP, CT, CNT, SC) \
struct NAME##_S { T pad; T m; T post; }; \
static long NAME##_ar(long v, int n) \
{ \
    T a[3]; \
    long r; \
    a[0] = 0; a[1] = (T)v; a[2] = 0; \
    SC(CT, r = (long)(a[1] OP CNT);) \
    g_st = (long)a[1] + 977L * ((long)a[0] + (long)a[2]); \
    return r; \
} \
static long NAME##_pt(long v, int n) \
{ \
    T x; \
    T *p = &x; \
    long r; \
    x = (T)v; \
    SC(CT, r = (long)(*p OP CNT);) \
    g_st = (long)x; \
    return r; \
} \
static long NAME##_sm(long v, int n) \
{ \
    struct NAME##_S s; \
    long r; \
    s.pad = 0; s.m = (T)v; s.post = 0; \
    SC(CT, r = (long)(s.m OP CNT);) \
    g_st = (long)s.m + 977L * ((long)s.pad + (long)s.post); \
    return r; \
} \
static long NAME##_pm(long v, int n) \
{ \
    struct NAME##_S s; \
    long r; \
    s.pad = 0; s.m = (T)v; s.post = 0; \
    { \
        struct NAME##_S *ps = &s; \
        SC(CT, r = (long)(ps->m OP CNT);) \
    } \
    g_st = (long)s.m + 977L * ((long)s.pad + (long)s.post); \
    return r; \
}

/* _c, _i: comma counts that failed; _p, _k: siblings that did not; _f: function-scope twin */
#define GEN(BASE, T, OP, CT) \
    DEFV(BASE##_c, T, OP, CT, (y, y), NEST) \
    DEFV(BASE##_i, T, OP, CT, (y++, --y), NEST) \
    DEFV(BASE##_p, T, OP, CT, ((y)), NEST) \
    DEFV(BASE##_k, T, OP, CT, (y, (CT)y), NEST) \
    DEFV(BASE##_f, T, OP, CT, (y, y), FLAT)

/* the same without the _i and _k shapes, to keep the code under the 64 KB limit */
#define GENS(BASE, T, OP, CT) \
    DEFV(BASE##_c, T, OP, CT, (y, y), NEST) \
    DEFV(BASE##_p, T, OP, CT, ((y)), NEST) \
    DEFV(BASE##_f, T, OP, CT, (y, y), FLAT)
static const long pos_in[5] = { 0L, 1L, 0x1234L, 0x5a5aL, 0x2d2dL };
static const long gen_in[5] = { 0L, 1L, 0x1234L, -23131L, 0x7fffL };
static const int counts[8] = { 0, 1, 3, 4, 8, 9, 12, 15 };

static void run(const char *name, long (*f)(long, int), int general)
{
    const long *in = general ? gen_in : pos_in;
    uint32_t h = 17u;
    int i;
    int j;

    for (i = 0; i < 5; i++)
        for (j = 0; j < 8; j++) {
            long r = f(in[i], counts[j]);

            h = h * 31u + (uint32_t)r;
            h = h * 31u + (uint32_t)g_st;
        }
    printf("%s %08lx\n", name, (unsigned long)h);
}

#define RUNV(NAME, G) \
    run(#NAME "_ar", NAME##_ar, G); \
    run(#NAME "_pt", NAME##_pt, G); \
    run(#NAME "_sm", NAME##_sm, G); \
    run(#NAME "_pm", NAME##_pm, G);

#define RUNG(BASE, G) \
    RUNV(BASE##_c, G) RUNV(BASE##_i, G) RUNV(BASE##_p, G) RUNV(BASE##_k, G) RUNV(BASE##_f, G)
#define RUNS(BASE, G) RUNV(BASE##_c, G) RUNV(BASE##_p, G) RUNV(BASE##_f, G)

GEN(s16_shl_l, int16_t, <<=, long)
GENS(s16_shr_u, int16_t, >>=, unsigned long)
GENS(u16_shl_u, uint16_t, <<=, unsigned long)
GENS(u16_shr_l, uint16_t, >>=, long)
GENS(u8_shr_l, uint8_t, >>=, long)

int main(void)
{
    RUNG(s16_shl_l, 0)
    RUNS(s16_shr_u, 1)
    RUNS(u16_shl_u, 1)
    RUNS(u16_shr_l, 1)
    RUNS(u8_shr_l, 1)
    return 0;
}
