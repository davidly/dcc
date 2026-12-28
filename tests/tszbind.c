/* sizeof measures the declaration its operand is bound to: hidden names,
 * nested statics, members, tags, enumerators and unevaluated operands. */
#include <stdio.h>
#include <stdint.h>
struct S { int16_t a[4]; int8_t c; int32_t l[2][3]; };
union U { int32_t l; int8_t b[10]; };
int32_t x[5];
static inline int16_t sz(int8_t *p) { return (int16_t)sizeof *p; }
static int16_t arg(int16_t p[7]) { return (int16_t)(sizeof *p + sizeof p[0]); }
int main(void)
{
    int8_t x[3] = { 1, 2, 3 };
    int32_t t = (int32_t)sizeof x;
    enum { E = 4 };
    { extern int32_t x[5]; t = t * 3 + (int32_t)sizeof x; }
    { static int16_t x[] = { 1, 2, 3, 4, 5, 6 }; t = t * 3 + (int32_t)(sizeof x / sizeof x[0]) + x[5]; }
    { char x[] = "hello"; t = t * 3 + (int32_t)sizeof x; { int32_t x = (int32_t)sizeof x; t += x; } }
    for (int32_t x = 0; x < (int32_t)sizeof x; x++) t += (int32_t)sizeof x;
    { struct S s, *q = &s; s.a[0] = 1; t = t * 3 + (int32_t)(sizeof q->l + sizeof q->l[1] + sizeof *q->a + sizeof q->c); t += (int32_t)(sizeof s.l / sizeof s.l[0]); t += q->a[0]; }
    { union U x[3]; x[0].l = 1; t = t * 3 + (int32_t)(sizeof x[1].b + sizeof(x[0].l)) + x[0].l; }
    { int8_t E = 1; t = t * 3 + (int32_t)sizeof E + E; }
    { int8_t b = 1; float d = 2; int32_t w = 3; t = t * 3 + (int32_t)(sizeof(b + w) + sizeof(d * w) + sizeof(b, w) + sizeof(b ? w : b)) + (int32_t)d; t += b; }
    { int8_t (*p)[6] = 0; int16_t (*fp)(int16_t *) = arg; int16_t a[7] = { 0 }; t = t * 3 + (int32_t)sizeof *p + fp(a) + (p == 0); }
    { int16_t n = 5; int16_t k = 0; t = t * 3 + (int32_t)sizeof(k = n) + k; t += (int32_t)sizeof((int8_t)n); }
    { typedef int32_t T[3]; T y = { 1 }; t = t * 3 + (int32_t)(sizeof y + sizeof(T)) + y[0]; }
    { int16_t a[3], b[sizeof a]; b[0] = 1; a[0] = 1; t = t * 3 + (int32_t)sizeof b + a[0] + b[0]; }
    printf("%ld %d %d\n", (long)t, sz(x), (int)(sizeof x + E));
    return 0;
}
