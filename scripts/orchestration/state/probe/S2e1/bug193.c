/* BUG-193: with a function-scope `static int j` and for-init variables named
 * `j`, `k` and `n` in nested blocks and loops, `body` returns 280 instead of
 * 440. Reduced from a clang-oracle program; the cause is not yet known (it is
 * not BUG-190: it needs the `static j` read after the loops and survives the
 * identity pass). */
#include <stdio.h>

enum EE { E_A, E_B, E_C };

static unsigned body(int k)
{
    unsigned r = 0;
    static int j = 2;

    if ((j & 3) < 2) {
        do {
            for (enum EE j = 0; j < 2; j++) {
                if (0) {
                }
            }
        } while (0);
    }
    for (register int n = 0; n <= 19; ++n) {
        if (j) {
            do {
                {
                }
            } while (0);
            switch ((int)(k & 15)) {
            case 1: {
            }
            }
        }
        for (int i = 0; i < 2; i += 1) {
            switch ((int)(i & 15)) {
            case 0:
                for (char k = 0, j = 5; k != 4; ++k) {
                    r += ((unsigned)sizeof(i) + (unsigned)(k & 15));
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
