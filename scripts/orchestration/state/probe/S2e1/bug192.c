/* BUG-192: a for-init variable named like a file-scope enumeration constant
 * (`for (unsigned int n = 1; n < 4; ++n)` with `enum { n = 6 }`) tests and
 * steps the constant, so the loop never runs and the printed value is 2
 * instead of 18. Same trigger as BUG-191; renaming the loop variable gives
 * 18. */
#include <stdio.h>

enum { n = 6 };

static int lp(int a)
{
    int s = 0;

    for (int i = 0; i < a; i++) {
        int j = i + 1;
        s += j;
    }
    return s & 255;
}

static unsigned body(int k)
{
    unsigned r = 0;

    switch (r & 3) {
    for (unsigned k = 0, x = 2; k <= 3; k++) {
    }
    }
    for (r = 0; r < 2u; r++) {
        for (register int x = 5; x > 0; x -= 1) {
            for (unsigned int n = 1; n < 4; ++n) {
                if ((k & 3) < 2) {
                    r += (unsigned)lp((int)(((unsigned)(x & 15) ^ (unsigned)(n & 15)) & 3));
                }
            }
            k -= (int)((unsigned)(n & 15) & 31);
        }
    }
    {
        for (long i = 0; i < 40; i = i + 1) {
            if (k) {
                {
                }
            }
        }
    }
    for (register char i = 1; i < 2; i += 1) {
        if (0) {
            for (register char j = 0; j < 2; j = j + 1) {
                for (unsigned short k = 0; k < 4; ++k) {
                }
            }
            {
                for (unsigned int x = 0; x <= 3; ++x) {
                }
            }
        }
    }
    return r;
}

int main(void)
{
    printf("%u\n", (unsigned)(body(3) & 65535u));
    return 0;
}
