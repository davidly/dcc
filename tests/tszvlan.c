/* sizeof of variable-length arrays of one name in nested blocks, loops and
 * switch cases reads the size of its own array. */
#include <stdio.h>
#include <stdint.h>
static int32_t f(int16_t n)
{
    int32_t r = 0;
    int8_t a[n];
    a[0] = 1;
    r += (int32_t)sizeof a;
    { int32_t a[n + 1]; a[0] = 2; r += 100 * (int32_t)sizeof a; { int16_t a[3]; a[0] = 0; r += (int32_t)sizeof a + a[0]; } r += (int32_t)sizeof a; }
    { int16_t a[n][3]; a[0][0] = 1; r += 7 * (int32_t)(sizeof a) + 11 * (int32_t)(sizeof a[0]) + (int32_t)sizeof a[0][0]; }
    for (int16_t i = 1; i < 4; i++) { int16_t a[i]; a[0] = i; r += 1000 * (int32_t)(sizeof a / sizeof a[0]); }
    return r + (int32_t)sizeof a;
}
static int16_t g(int16_t k)
{
    int16_t t = 0;
again:
    { int32_t v[k]; v[0] = k; t += (int16_t)sizeof v; if (--k > 0) goto again; }
    switch (t & 1) { case 0: { int8_t v[t]; v[0] = 0; t += (int16_t)sizeof(v); break; } default: t = -1; }
    return t;
}
int main(void) { printf("%ld %ld %d\n", (long)f(4), (long)f(9), g(5)); return 0; }
