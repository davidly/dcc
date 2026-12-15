#include <stdio.h>
#include <stdint.h>

struct S { int32_t a, b; };

static int32_t sum(struct S s) { return s.a + s.b; }
static int32_t first(const int32_t *p) { return p[0] + p[1]; }

/* the narrowing look-ahead of k builds the whole rest of the block, and the compound literals in it keep frame slots */
int main(void)
{
    int16_t k;

    for (k = 0; k < 2; ++k) {
        printf("%ld\n", (long)sum((struct S){ first((int32_t[2]){ k, 2 }), 4 + k }));
    }
    if (k == 2) {
        printf("%ld\n", (long)sum((struct S){ first((int32_t[]){ 3, 4, 5 }), first((int32_t[2]){ 6, 7 }) }));
    }
    return 0;
}
