/* tvacur3.c - every kind of va_list cursor x every fetched type x every use.
 *
 * The cursor is a local, a global, a global array element, a global or local
 * struct member (direct and through a pointer), `*q`, or an array element with
 * a constant or variable index. Each function fetches seven arguments of one
 * type: as a call argument, inside an expression, assigned, as an array
 * subscript, in a condition, discarded, and finally returned. Values exceed 255
 * (and 32767 where the type allows) so a one-byte or mis-sized fetch shows.
 * Fetched types in this file: flt, ptr.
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

FN_F(f_local_flt, 1.25, va_list ap;, va_start(ap, n);, ap, va_end(ap);)
FN_P(f_local_ptr, va_list ap;, va_start(ap, n);, ap, va_end(ap);)
FN_F(f_glob_flt, 1.25, , va_start(g_cur, n);, g_cur, va_end(g_cur);)
FN_P(f_glob_ptr, , va_start(g_cur, n);, g_cur, va_end(g_cur);)
FN_F(f_garr_flt, 1.25, , va_start(g_arr[1], n);, g_arr[1], va_end(g_arr[1]);)
FN_P(f_garr_ptr, , va_start(g_arr[1], n);, g_arr[1], va_end(g_arr[1]);)
FN_F(f_gmem_flt, 1.25, , va_start(g_h.ap, n);, g_h.ap, va_end(g_h.ap);)
FN_P(f_gmem_ptr, , va_start(g_h.ap, n);, g_h.ap, va_end(g_h.ap);)
FN_F(f_gptr_flt, 1.25, , va_start(*g_q, n);, (*g_q), va_end(*g_q);)
FN_P(f_gptr_ptr, , va_start(*g_q, n);, (*g_q), va_end(*g_q);)
FN_F(f_gpm_flt, 1.25, , va_start(g_p->ap, n);, g_p->ap, va_end(g_p->ap);)
FN_P(f_gpm_ptr, , va_start(g_p->ap, n);, g_p->ap, va_end(g_p->ap);)
FN_F(f_lq_flt, 1.25, va_list ap0; va_list *q = &ap0;, va_start(*q, n);, (*q), va_end(*q);)
FN_P(f_lq_ptr, va_list ap0; va_list *q = &ap0;, va_start(*q, n);, (*q), va_end(*q);)
FN_F(f_lpm_flt, 1.25, struct H h; struct H *p = &h;, va_start(p->ap, n);, p->ap, va_end(p->ap);)
FN_P(f_lpm_ptr, struct H h; struct H *p = &h;, va_start(p->ap, n);, p->ap, va_end(p->ap);)
FN_F(f_lvar_flt, 1.25, va_list aps[3]; int i = 2;, va_start(aps[i], n);, aps[i], va_end(aps[i]);)
FN_P(f_lvar_ptr, va_list aps[3]; int i = 2;, va_start(aps[i], n);, aps[i], va_end(aps[i]);)
FN_F(f_lcon_flt, 1.25, va_list aps[3];, va_start(aps[1], n);, aps[1], va_end(aps[1]);)
FN_P(f_lcon_ptr, va_list aps[3];, va_start(aps[1], n);, aps[1], va_end(aps[1]);)

/* An array cursor with a variable index and a long run of float fetches. */
static int32_t o6[6];

static void t12(int n, ...)
{
    va_list aps[3];
    int i_ = 2;
    float f;
    float g;

    va_start(aps[i_], n);
    f = (float)va_arg(aps[i_], vaf);
    f += (float)va_arg(aps[i_], vaf);
    o6[0] = (int32_t)(f * 4.0f);
    g = (float)va_arg(aps[i_], vaf) * 2.0f;
    o6[1] = (int32_t)(g * 100.0f);
    o6[2] = (float)va_arg(aps[i_], vaf) > 100.0f;
    o6[3] = (int32_t)(-(float)va_arg(aps[i_], vaf));
    o6[4] = (int32_t)(2.0f + (float)va_arg(aps[i_], vaf));
    o6[5] = (int32_t)((float)va_arg(aps[i_], vaf) - 0.5f);
    va_end(aps[i_]);
}


static void show(const char *label)
{
    printf("%s %lx %lx %lx %lx %lx", label, (unsigned long)res[0], (unsigned long)res[1],
           (unsigned long)res[2], (unsigned long)res[3], (unsigned long)res[4]);
}

int main(void)
{

    { float r = f_local_flt(0, 300.5, 70000.25, 2.5, 32768.5, 1.25, 1000.75, -6.5); show("local flt"); printf(" %lx\n", (unsigned long)(uint32_t)(int32_t)(r * 4.0f)); }
    { const char *r = f_local_ptr(0, "abc", "defgh", "ijk", "lmnop", "eel", "qrs", "tuvwxyz"); show("local ptr"); printf(" %s\n", r); }
    { float r = f_glob_flt(0, 300.5, 70000.25, 2.5, 32768.5, 1.25, 1000.75, -6.5); show("glob flt"); printf(" %lx\n", (unsigned long)(uint32_t)(int32_t)(r * 4.0f)); }
    { const char *r = f_glob_ptr(0, "abc", "defgh", "ijk", "lmnop", "eel", "qrs", "tuvwxyz"); show("glob ptr"); printf(" %s\n", r); }
    { float r = f_garr_flt(0, 300.5, 70000.25, 2.5, 32768.5, 1.25, 1000.75, -6.5); show("garr flt"); printf(" %lx\n", (unsigned long)(uint32_t)(int32_t)(r * 4.0f)); }
    { const char *r = f_garr_ptr(0, "abc", "defgh", "ijk", "lmnop", "eel", "qrs", "tuvwxyz"); show("garr ptr"); printf(" %s\n", r); }
    { float r = f_gmem_flt(0, 300.5, 70000.25, 2.5, 32768.5, 1.25, 1000.75, -6.5); show("gmem flt"); printf(" %lx\n", (unsigned long)(uint32_t)(int32_t)(r * 4.0f)); }
    { const char *r = f_gmem_ptr(0, "abc", "defgh", "ijk", "lmnop", "eel", "qrs", "tuvwxyz"); show("gmem ptr"); printf(" %s\n", r); }
    { float r = f_gptr_flt(0, 300.5, 70000.25, 2.5, 32768.5, 1.25, 1000.75, -6.5); show("gptr flt"); printf(" %lx\n", (unsigned long)(uint32_t)(int32_t)(r * 4.0f)); }
    { const char *r = f_gptr_ptr(0, "abc", "defgh", "ijk", "lmnop", "eel", "qrs", "tuvwxyz"); show("gptr ptr"); printf(" %s\n", r); }
    { float r = f_gpm_flt(0, 300.5, 70000.25, 2.5, 32768.5, 1.25, 1000.75, -6.5); show("gpm flt"); printf(" %lx\n", (unsigned long)(uint32_t)(int32_t)(r * 4.0f)); }
    { const char *r = f_gpm_ptr(0, "abc", "defgh", "ijk", "lmnop", "eel", "qrs", "tuvwxyz"); show("gpm ptr"); printf(" %s\n", r); }
    { float r = f_lq_flt(0, 300.5, 70000.25, 2.5, 32768.5, 1.25, 1000.75, -6.5); show("lq flt"); printf(" %lx\n", (unsigned long)(uint32_t)(int32_t)(r * 4.0f)); }
    { const char *r = f_lq_ptr(0, "abc", "defgh", "ijk", "lmnop", "eel", "qrs", "tuvwxyz"); show("lq ptr"); printf(" %s\n", r); }
    { float r = f_lpm_flt(0, 300.5, 70000.25, 2.5, 32768.5, 1.25, 1000.75, -6.5); show("lpm flt"); printf(" %lx\n", (unsigned long)(uint32_t)(int32_t)(r * 4.0f)); }
    { const char *r = f_lpm_ptr(0, "abc", "defgh", "ijk", "lmnop", "eel", "qrs", "tuvwxyz"); show("lpm ptr"); printf(" %s\n", r); }
    { float r = f_lvar_flt(0, 300.5, 70000.25, 2.5, 32768.5, 1.25, 1000.75, -6.5); show("lvar flt"); printf(" %lx\n", (unsigned long)(uint32_t)(int32_t)(r * 4.0f)); }
    { const char *r = f_lvar_ptr(0, "abc", "defgh", "ijk", "lmnop", "eel", "qrs", "tuvwxyz"); show("lvar ptr"); printf(" %s\n", r); }
    { float r = f_lcon_flt(0, 300.5, 70000.25, 2.5, 32768.5, 1.25, 1000.75, -6.5); show("lcon flt"); printf(" %lx\n", (unsigned long)(uint32_t)(int32_t)(r * 4.0f)); }
    { const char *r = f_lcon_ptr(0, "abc", "defgh", "ijk", "lmnop", "eel", "qrs", "tuvwxyz"); show("lcon ptr"); printf(" %s\n", r); }
    t12(1, 12345.5f, 2.25f, 1.5f, 200.0f, 30000.5f, 70000.0f, 300.5f);
    printf("t12 %lx %lx %lx %lx %lx %lx\n", (unsigned long)(uint32_t)o6[0], (unsigned long)(uint32_t)o6[1],
           (unsigned long)(uint32_t)o6[2], (unsigned long)(uint32_t)o6[3], (unsigned long)(uint32_t)o6[4],
           (unsigned long)(uint32_t)o6[5]);

    return 0;
}
