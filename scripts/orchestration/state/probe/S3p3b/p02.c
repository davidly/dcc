/* switch inside loops, nested switch, case ranges, labels in cases */
#include <stdio.h>

static int sw(int n)
{
    int i, acc = 0;

    for (i = 0; i < n; i++) {
        switch (i & 7) {
        case 0:
            acc += 1;
            break;
        case 1:
        case 2:
            acc += 2;
            /* fallthrough */
        case 3: {
            int t = acc;
            switch (t & 3) {
            case 0: acc ^= 1; break;
            case 1: goto skip;
            default: acc += 3;
            }
            break;
        }
        case 4:
            continue;
        default:
            acc--;
            break;
        }
        acc <<= 1;
skip:
        acc++;
    }
    return acc;
}

static int dw(int n)
{
    int s = 0;

    do {
        switch (n) {
        case 5: s += 5; break;
        case 6: s += 6; goto leave;
        default: s += 1;
        }
    } while (--n > 0);
leave:
    return s;
}

int main(void)
{
    printf("%d %d\n", sw(20), dw(9));
    return 0;
}
