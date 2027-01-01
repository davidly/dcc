/* Differences of byte pointers behind `?:` widened to long (BUG-404). */
#include <stdio.h>
#include <stdint.h>
int8_t g[9]; struct S { int16_t a, b, c; } s[5];
#define P(x) printf("%ld\n", (long)(x))
int main(void)
{
    int8_t v[3][3] = { { 0 } }, *p = g + 1, *q = g + 5; int16_t i = 1; int32_t l;
    P(p - (i ? q : p)); P((i ? p : q) - q); P((i ? p : q) - (i ? q : p));
    P(v[0] - (i ? v[2] : v[1])); P(&v[0][0] - &(i ? v : v)[2][1]); P((i ? g : p) - &g[4]);
    l = p - (i ? q : q); P(l); P((i ? s : s + 1) - (i ? s + 3 : s)); P(s - &(i ? s : s)[2]);
    l = 5; l += (i ? p : q) - q; P(l); P((0, p) - (0, q)); P(((p - (i ? q : p)) < 0) ? 1 : 2);
    return 0;
}
