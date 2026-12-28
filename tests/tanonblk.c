/* Anonymous structs and unions declared in a block, used through their
 * address, as arrays and in a for-init. */
#include <stdio.h>
#include <stdint.h>
struct Z { char pad; int16_t m; } z;
int32_t q = 9;
int k = 1;
/* A member spelled like a typedef name. */
typedef int32_t T;
typedef uint8_t U;
static void typedef_member(void)
{
    int32_t s = 0;
    { struct { int16_t T; T u; } q = {4, 70000L}; s += q.T + q.u; s += (&q)->T; T r = 70001L; s += r; }
    printf("%ld\n", (long)s);
}
int main(void)
{
    typedef_member();
    { struct { int8_t m; } q = {4}; (&q)->m = 3; (&q)->m++; printf("%d %d\n", q.m, (&q)->m); }
    { struct { int32_t p; int16_t m; int8_t a[3]; } q = {70000L, 5, {1, 2, 3}}; printf("%ld %d %d\n", (long)(&q)->p, (&q)->m, (&q)->a[k]); (&q)->a[k] = 7; (&q)->p += 2; printf("%d %ld\n", q.a[1], (long)q.p); }
    { struct { char x; struct { int16_t m; } in; } q = {4, {600}}; printf("%d %d\n", (&q)->in.m, (&q.in)->m); }
    { struct { char x; int16_t m; } q[2] = {{4, 5}, {6, 700}}, *p = q; printf("%d %d %d %d\n", (&q[k])->m, (q + k)->m, (*q).m, (&*p)->m); }
    { union { int32_t l; int16_t m; } q = {70000L}; printf("%d\n", (&q)->m); }
    { static struct { int16_t m; } q = {9}; (&q)->m += k; printf("%d\n", (&q)->m); }
    for (struct { int16_t m; int8_t i; } q = {3, 0}; (&q)->i < 3; (&q)->i++) printf("%d\n", (&q)->m + q.i);
    return 0;
}
