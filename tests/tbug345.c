/* BUG-345: an enumerator that hides an object of a nested block, used in the
 * declaration that defines it. */
#include <stdint.h>
#include <stdio.h>

int main(void)
{
    if (sizeof(int8_t) == 1) {
        int16_t d = -239;
        int8_t a[3];

        a[0] = 7;
        {
            enum U { d = 6 } c = d, v[d] = { d, (enum U)(d + 1) };

            printf("%d %d %d %d\n", (int)c, (int)(sizeof v / sizeof v[0]), (int)v[0], (int)v[1]);
        }
        for (enum { a = 2 } i = a; i < a + 2; ++i)
            printf("%d\n", (int)i);
        {
            int16_t e = d, f;
            enum { d = 3 } g = d;

            f = d;
            printf("%d %d %d\n", e, (int)g, f);
        }
        printf("%d %d\n", d, a[0]);
    }
    return 0;
}
