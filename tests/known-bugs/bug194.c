/* BUG-194: a function with a `struct T` declared in a nested block and a local
 * `int m` of the same spelling as a field (`t.m`, `p->m`) fails with
 * "dcc: fatal: MIR emission is required" on valid C: the legacy M1 range
 * rewrite renames the field operand together with the local. */
#include <stdio.h>
#include <stdint.h>

int32_t fa(int32_t k)
{
    int32_t r = 0;
    if (k) {
        struct T { int32_t m; int32_t n; } t;
        int32_t m = k + 1;
        t.m = m;
        t.n = 1;
        r = t.m + t.n;
    }
    return r;
}

int32_t fb(int32_t k)
{
    int32_t r = 0;
    int32_t i;
    for (i = 0; i < 3; ++i) {
        struct T { int32_t m; int32_t n; } t = { 1, 2 };
        struct T *p = &t;
        int32_t m = k + i;
        r += p->m + p->n + t.m + m;
    }
    return r;
}

int main(void)
{
    printf("%d %d\n", (int)fa(3), (int)fb(5));
    return 0;
}
