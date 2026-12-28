/* BUG-314: a bound that measures a member of a parenthesized operand is a
 * constant. */
#include <stdint.h>
#include <stdio.h>

struct S { int8_t m[3]; int32_t l; };

int main(void)
{
    struct S e[4];
    static int8_t v[sizeof (*e).m], w[sizeof (*e).m[0]];
    int8_t x[sizeof (e)[1].l + 1];

    e[0].l = 1;
    v[2] = w[0] = x[4] = 1;
    printf("%d %d %d %d\n", (int)sizeof v, (int)sizeof w, (int)sizeof x, v[2] + w[0] + x[4] + (int)e[0].l);
    return 0;
}
