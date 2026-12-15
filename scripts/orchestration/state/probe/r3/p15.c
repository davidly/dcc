#include <stdio.h>
#include <stdarg.h>
#include <stdint.h>
#include <limits.h>
#if INT_MAX > 32767
typedef double vaf;
#else
typedef float vaf;
#endif

struct S8 { int32_t a; int32_t b; };
struct H { int16_t k; va_list ap; };
static va_list g;
static va_list *np(void) { return &g; }

#define LOOP(C, START) \
    int32_t s1 = 0, s2 = 1, s3 = 2, s4 = 3, t; uint32_t u1 = 5, u2 = 7; float f1 = 0.5f, f2 = 1.5f; \
    int i; struct S8 q; \
    START; \
    for (i = 0; i < n; i++) { \
        t = va_arg(C, int32_t); \
        s1 += t * s2; \
        u1 += va_arg(C, uint32_t) ^ (uint32_t)s3; \
        q = va_arg(C, struct S8); \
        s2 += q.a - s4; \
        f1 += (float)va_arg(C, vaf) * f2; \
        s3 += (int32_t)(va_arg(C, int16_t)) + t; \
        u2 += (uint32_t)va_arg(C, uint16_t) * u1; \
        s4 += q.b ^ s1; \
        f2 += 0.25f; \
        (void)va_arg(C, int32_t); \
        s2 ^= va_arg(C, int32_t); \
    } \
    return s1 + s2 * 3 + s3 * 5 + s4 * 7 + (int32_t)u1 + (int32_t)(u2 * 3u) + (int32_t)(f1 * 4.0f) + (int32_t)(f2 * 4.0f);

static int32_t l1(int32_t n, ...) { va_list ap; LOOP(ap, va_start(ap, n)) }
static int32_t l2(int32_t n, ...) { LOOP(g, va_start(g, n)) }
static int32_t l3(int32_t n, ...) { va_list ap; va_list *q2 = &ap; LOOP(*q2, va_start(*q2, n)) }
static int32_t l4(int32_t n, ...) { struct H h; LOOP(h.ap, va_start(h.ap, n)) }
static int32_t l5(int32_t n, ...) { va_list a[2]; int j = 1; LOOP(a[j], va_start(a[j], n)) }
static int32_t l6(int32_t n, ...) { va_list a; LOOP(*np(), va_start(g, n)) }

#define ARGS n, \
  (int32_t)7, (uint32_t)100000, s, (vaf)1.25, (int16_t)-3, (uint16_t)40000, (int32_t)11, (int32_t)6, \
  (int32_t)-2, (uint32_t)3000000, s, (vaf)2.5, (int16_t)5, (uint16_t)60000, (int32_t)12, (int32_t)9, \
  (int32_t)3, (uint32_t)9, s, (vaf)0.75, (int16_t)1, (uint16_t)7, (int32_t)13, (int32_t)15

int main(void)
{
    struct S8 s = {70000, -5};
    int32_t n = 3;
    printf("%ld\n", (long)l1(ARGS));
    printf("%ld\n", (long)l2(ARGS));
    printf("%ld\n", (long)l3(ARGS));
    printf("%ld\n", (long)l4(ARGS));
    printf("%ld\n", (long)l5(ARGS));
    printf("%ld\n", (long)l6(ARGS));
    return 0;
}
