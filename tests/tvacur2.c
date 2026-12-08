/* tvacur2.c - every kind of va_list cursor x every fetched type x every use.
 *
 * The cursor is a local, a global, a global array element, a global or local
 * struct member (direct and through a pointer), `*q`, or an array element with
 * a constant or variable index. Each function fetches seven arguments of one
 * type: as a call argument, inside an expression, assigned, as an array
 * subscript, in a condition, discarded, and finally returned. Values exceed 255
 * (and 32767 where the type allows) so a one-byte or mis-sized fetch shows.
 * Fetched types in this file: i32, u32.
 */
#include <stdio.h>
#include <stdarg.h>
#include <stdint.h>
#include <limits.h>

/* A float variadic argument is promoted to double on the host; dcc has no
 * double and passes the float itself. */
#if INT_MAX > 32767
typedef double vaf;
#else
typedef float vaf;
#endif

struct H { int16_t k; va_list ap; };
struct Q { int32_t a; int32_t b; };

static va_list g_cur;
static va_list g_arr[2];
static struct H g_h;
static va_list g_c2;
static va_list *g_q = &g_c2;
static struct H g_h2;
static struct H *g_p = &g_h2;

static uint32_t res[5];
static const uint32_t tab4[4] = { 10, 20, 30, 40 };
static const struct Q qv[7] = {
    { 70000, 3 }, { 100000, 4 }, { -70000, 5 }, { 65536, 6 },
    { 2147483000, 70001 }, { 123456, 7 }, { -2000000000, -90000 }
};

static int id_int(int x) { return x; }
static unsigned id_uns(unsigned x) { return x; }
static int32_t id_i32(int32_t x) { return x; }
static uint32_t id_u32(uint32_t x) { return x; }
static float id_flt(float x) { return x; }
static int32_t qsum(struct Q q) { return q.a + q.b; }
static int slen(const char *s) { int k = 0; while (s[k]) ++k; return k; }

#define FN_I(NAME, T, ID, E4, DECL, START, C, END) \
static T NAME(int n, ...) \
{ \
    DECL \
    START \
    res[0] = (uint32_t)ID(va_arg(C, T)); \
    res[1] = (uint32_t)(T)(va_arg(C, T) + 1); \
    { T t = va_arg(C, T); res[2] = (uint32_t)t; } \
    res[3] = tab4[va_arg(C, T) & 3]; \
    res[4] = va_arg(C, T) == (T)E4 ? 1 : 2; \
    (void)va_arg(C, T); \
    { T r = va_arg(C, T); END return r; } \
}

#define FN_F(NAME, E4, DECL, START, C, END) \
static float NAME(int n, ...) \
{ \
    DECL \
    START \
    res[0] = (uint32_t)(int32_t)(id_flt(va_arg(C, vaf)) * 4.0f); \
    res[1] = (uint32_t)(int32_t)((float)va_arg(C, vaf) * 4.0f + 1.0f); \
    { float t = va_arg(C, vaf); res[2] = (uint32_t)(int32_t)(t * 4.0f); } \
    res[3] = tab4[(int)va_arg(C, vaf) & 3]; \
    res[4] = va_arg(C, vaf) == E4 ? 1 : 2; \
    (void)va_arg(C, vaf); \
    { float r = va_arg(C, vaf); END return r; } \
}

#define FN_P(NAME, DECL, START, C, END) \
static const char *NAME(int n, ...) \
{ \
    DECL \
    START \
    res[0] = (uint32_t)slen(va_arg(C, const char *)); \
    res[1] = (uint32_t)(va_arg(C, const char *)[1] + 1); \
    { const char *t = va_arg(C, const char *); res[2] = (uint32_t)t[0] * 256u + (uint32_t)t[2]; } \
    res[3] = tab4[va_arg(C, const char *)[0] & 3]; \
    res[4] = va_arg(C, const char *)[0] == 'e' ? 1 : 2; \
    (void)va_arg(C, const char *); \
    { const char *r = va_arg(C, const char *); END return r; } \
}

#define FN_S(NAME, DECL, START, C, END) \
static struct Q NAME(int n, ...) \
{ \
    DECL \
    START \
    res[0] = (uint32_t)qsum(va_arg(C, struct Q)); \
    res[1] = (uint32_t)(va_arg(C, struct Q).a + 1); \
    { struct Q t = va_arg(C, struct Q); res[2] = (uint32_t)t.b; } \
    res[3] = tab4[va_arg(C, struct Q).a & 3]; \
    res[4] = va_arg(C, struct Q).b == 70001 ? 1 : 2; \
    (void)va_arg(C, struct Q); \
    { struct Q r = va_arg(C, struct Q); END return r; } \
}

FN_I(f_local_i32, int32_t, id_i32, (int32_t)2147483000, va_list ap;, va_start(ap, n);, ap, va_end(ap);)
FN_I(f_local_u32, uint32_t, id_u32, (uint32_t)2500000000u, va_list ap;, va_start(ap, n);, ap, va_end(ap);)
FN_I(f_glob_i32, int32_t, id_i32, (int32_t)2147483000, , va_start(g_cur, n);, g_cur, va_end(g_cur);)
FN_I(f_glob_u32, uint32_t, id_u32, (uint32_t)2500000000u, , va_start(g_cur, n);, g_cur, va_end(g_cur);)
FN_I(f_garr_i32, int32_t, id_i32, (int32_t)2147483000, , va_start(g_arr[1], n);, g_arr[1], va_end(g_arr[1]);)
FN_I(f_garr_u32, uint32_t, id_u32, (uint32_t)2500000000u, , va_start(g_arr[1], n);, g_arr[1], va_end(g_arr[1]);)
FN_I(f_gmem_i32, int32_t, id_i32, (int32_t)2147483000, , va_start(g_h.ap, n);, g_h.ap, va_end(g_h.ap);)
FN_I(f_gmem_u32, uint32_t, id_u32, (uint32_t)2500000000u, , va_start(g_h.ap, n);, g_h.ap, va_end(g_h.ap);)
FN_I(f_gptr_i32, int32_t, id_i32, (int32_t)2147483000, , va_start(*g_q, n);, (*g_q), va_end(*g_q);)
FN_I(f_gptr_u32, uint32_t, id_u32, (uint32_t)2500000000u, , va_start(*g_q, n);, (*g_q), va_end(*g_q);)
FN_I(f_gpm_i32, int32_t, id_i32, (int32_t)2147483000, , va_start(g_p->ap, n);, g_p->ap, va_end(g_p->ap);)
FN_I(f_gpm_u32, uint32_t, id_u32, (uint32_t)2500000000u, , va_start(g_p->ap, n);, g_p->ap, va_end(g_p->ap);)
FN_I(f_lq_i32, int32_t, id_i32, (int32_t)2147483000, va_list ap0; va_list *q = &ap0;, va_start(*q, n);, (*q), va_end(*q);)
FN_I(f_lq_u32, uint32_t, id_u32, (uint32_t)2500000000u, va_list ap0; va_list *q = &ap0;, va_start(*q, n);, (*q), va_end(*q);)
FN_I(f_lpm_i32, int32_t, id_i32, (int32_t)2147483000, struct H h; struct H *p = &h;, va_start(p->ap, n);, p->ap, va_end(p->ap);)
FN_I(f_lpm_u32, uint32_t, id_u32, (uint32_t)2500000000u, struct H h; struct H *p = &h;, va_start(p->ap, n);, p->ap, va_end(p->ap);)
FN_I(f_lvar_i32, int32_t, id_i32, (int32_t)2147483000, va_list aps[3]; int i = 2;, va_start(aps[i], n);, aps[i], va_end(aps[i]);)
FN_I(f_lvar_u32, uint32_t, id_u32, (uint32_t)2500000000u, va_list aps[3]; int i = 2;, va_start(aps[i], n);, aps[i], va_end(aps[i]);)
FN_I(f_lcon_i32, int32_t, id_i32, (int32_t)2147483000, va_list aps[3];, va_start(aps[1], n);, aps[1], va_end(aps[1]);)
FN_I(f_lcon_u32, uint32_t, id_u32, (uint32_t)2500000000u, va_list aps[3];, va_start(aps[1], n);, aps[1], va_end(aps[1]);)

static void show(const char *label)
{
    printf("%s %lx %lx %lx %lx %lx", label, (unsigned long)res[0], (unsigned long)res[1],
           (unsigned long)res[2], (unsigned long)res[3], (unsigned long)res[4]);
}

int main(void)
{

    { int32_t r = f_local_i32(0, (int32_t)70000, (int32_t)100000, (int32_t)-70000, (int32_t)65536, (int32_t)2147483000, (int32_t)123456789, (int32_t)-2000000000); show("local i32"); printf(" %lx\n", (unsigned long)(uint32_t)r); }
    { uint32_t r = f_local_u32(0, (uint32_t)3000000000u, (uint32_t)4000000000u, (uint32_t)70000u, (uint32_t)65536u, (uint32_t)2500000000u, (uint32_t)99999u, (uint32_t)1234567890u); show("local u32"); printf(" %lx\n", (unsigned long)(uint32_t)r); }
    { int32_t r = f_glob_i32(0, (int32_t)70000, (int32_t)100000, (int32_t)-70000, (int32_t)65536, (int32_t)2147483000, (int32_t)123456789, (int32_t)-2000000000); show("glob i32"); printf(" %lx\n", (unsigned long)(uint32_t)r); }
    { uint32_t r = f_glob_u32(0, (uint32_t)3000000000u, (uint32_t)4000000000u, (uint32_t)70000u, (uint32_t)65536u, (uint32_t)2500000000u, (uint32_t)99999u, (uint32_t)1234567890u); show("glob u32"); printf(" %lx\n", (unsigned long)(uint32_t)r); }
    { int32_t r = f_garr_i32(0, (int32_t)70000, (int32_t)100000, (int32_t)-70000, (int32_t)65536, (int32_t)2147483000, (int32_t)123456789, (int32_t)-2000000000); show("garr i32"); printf(" %lx\n", (unsigned long)(uint32_t)r); }
    { uint32_t r = f_garr_u32(0, (uint32_t)3000000000u, (uint32_t)4000000000u, (uint32_t)70000u, (uint32_t)65536u, (uint32_t)2500000000u, (uint32_t)99999u, (uint32_t)1234567890u); show("garr u32"); printf(" %lx\n", (unsigned long)(uint32_t)r); }
    { int32_t r = f_gmem_i32(0, (int32_t)70000, (int32_t)100000, (int32_t)-70000, (int32_t)65536, (int32_t)2147483000, (int32_t)123456789, (int32_t)-2000000000); show("gmem i32"); printf(" %lx\n", (unsigned long)(uint32_t)r); }
    { uint32_t r = f_gmem_u32(0, (uint32_t)3000000000u, (uint32_t)4000000000u, (uint32_t)70000u, (uint32_t)65536u, (uint32_t)2500000000u, (uint32_t)99999u, (uint32_t)1234567890u); show("gmem u32"); printf(" %lx\n", (unsigned long)(uint32_t)r); }
    { int32_t r = f_gptr_i32(0, (int32_t)70000, (int32_t)100000, (int32_t)-70000, (int32_t)65536, (int32_t)2147483000, (int32_t)123456789, (int32_t)-2000000000); show("gptr i32"); printf(" %lx\n", (unsigned long)(uint32_t)r); }
    { uint32_t r = f_gptr_u32(0, (uint32_t)3000000000u, (uint32_t)4000000000u, (uint32_t)70000u, (uint32_t)65536u, (uint32_t)2500000000u, (uint32_t)99999u, (uint32_t)1234567890u); show("gptr u32"); printf(" %lx\n", (unsigned long)(uint32_t)r); }
    { int32_t r = f_gpm_i32(0, (int32_t)70000, (int32_t)100000, (int32_t)-70000, (int32_t)65536, (int32_t)2147483000, (int32_t)123456789, (int32_t)-2000000000); show("gpm i32"); printf(" %lx\n", (unsigned long)(uint32_t)r); }
    { uint32_t r = f_gpm_u32(0, (uint32_t)3000000000u, (uint32_t)4000000000u, (uint32_t)70000u, (uint32_t)65536u, (uint32_t)2500000000u, (uint32_t)99999u, (uint32_t)1234567890u); show("gpm u32"); printf(" %lx\n", (unsigned long)(uint32_t)r); }
    { int32_t r = f_lq_i32(0, (int32_t)70000, (int32_t)100000, (int32_t)-70000, (int32_t)65536, (int32_t)2147483000, (int32_t)123456789, (int32_t)-2000000000); show("lq i32"); printf(" %lx\n", (unsigned long)(uint32_t)r); }
    { uint32_t r = f_lq_u32(0, (uint32_t)3000000000u, (uint32_t)4000000000u, (uint32_t)70000u, (uint32_t)65536u, (uint32_t)2500000000u, (uint32_t)99999u, (uint32_t)1234567890u); show("lq u32"); printf(" %lx\n", (unsigned long)(uint32_t)r); }
    { int32_t r = f_lpm_i32(0, (int32_t)70000, (int32_t)100000, (int32_t)-70000, (int32_t)65536, (int32_t)2147483000, (int32_t)123456789, (int32_t)-2000000000); show("lpm i32"); printf(" %lx\n", (unsigned long)(uint32_t)r); }
    { uint32_t r = f_lpm_u32(0, (uint32_t)3000000000u, (uint32_t)4000000000u, (uint32_t)70000u, (uint32_t)65536u, (uint32_t)2500000000u, (uint32_t)99999u, (uint32_t)1234567890u); show("lpm u32"); printf(" %lx\n", (unsigned long)(uint32_t)r); }
    { int32_t r = f_lvar_i32(0, (int32_t)70000, (int32_t)100000, (int32_t)-70000, (int32_t)65536, (int32_t)2147483000, (int32_t)123456789, (int32_t)-2000000000); show("lvar i32"); printf(" %lx\n", (unsigned long)(uint32_t)r); }
    { uint32_t r = f_lvar_u32(0, (uint32_t)3000000000u, (uint32_t)4000000000u, (uint32_t)70000u, (uint32_t)65536u, (uint32_t)2500000000u, (uint32_t)99999u, (uint32_t)1234567890u); show("lvar u32"); printf(" %lx\n", (unsigned long)(uint32_t)r); }
    { int32_t r = f_lcon_i32(0, (int32_t)70000, (int32_t)100000, (int32_t)-70000, (int32_t)65536, (int32_t)2147483000, (int32_t)123456789, (int32_t)-2000000000); show("lcon i32"); printf(" %lx\n", (unsigned long)(uint32_t)r); }
    { uint32_t r = f_lcon_u32(0, (uint32_t)3000000000u, (uint32_t)4000000000u, (uint32_t)70000u, (uint32_t)65536u, (uint32_t)2500000000u, (uint32_t)99999u, (uint32_t)1234567890u); show("lcon u32"); printf(" %lx\n", (unsigned long)(uint32_t)r); }
    return 0;
}
