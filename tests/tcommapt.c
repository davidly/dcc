/* A comma expression whose value is a pointer or an array. */
#include <stdio.h>
#include <stdint.h>
struct Y { int32_t q; int16_t m; } g = {70000L, 9};
int16_t v[4] = {1, 2, 3, 4}; int32_t l[3] = {5, 60000L, 7}; int n;
int16_t *ip = v;
struct Y *next(void) { n++; return &g; }
int main(void)
{
    struct Y q = {5, 6}, *r = &q; int16_t w[2][3] = {{1,2,3},{4,5,6}};
    printf("%d %d\n", (0, &q)->m, (n++, r)->m); printf("%ld\n", (long)(n += 2, &g)->q);
    printf("%d\n", (n++, v)[2]); printf("%d\n", *(n++, ip)); printf("%ld\n", (long)(n++, l)[1]);
    printf("%d\n", *((n++, ip) + 1)); printf("%d\n", (n, v + 1)[2]);
    (n++, r)->m = 44; (n++, v)[1] = 7; *(n++, ip) = 8; (n, l)[2] += 100000L;
    printf("%d %d %d %ld %d\n", q.m, v[1], v[0], (long)l[2], n);
    { struct Y q = {15, 16}, *r = &q; int16_t v[2] = {70, 80}; printf("%d\n", (0, &q)->m); printf("%d\n", (n++, r)->m); printf("%d\n", (n, v)[1]); }
    printf("%d\n", (next(), next())->m); printf("%d\n", n); printf("%d\n", ((n = 3, r) == r)); printf("%d\n", (int)((n, r) - r));
    if ((n, r)) printf("%d\n", (n == 3 ? (n++, r) : &g)->m);
    ((n, r))->m++; printf("%d\n", q.m); printf("%d\n", ((n, (n++, r)))->m);
    { int b[3] = { 4, 5, 6 }, *q, i = 1; q = (i = 0, b); printf("%d %d\n", q[1], i); }
    return 0;
}
