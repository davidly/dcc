/* BUG-350: `sum += 1` right after the branches of an if join, in a function with a
 * variable-length array, updated a frame slot that neither branch had written. */
#include <stdint.h>
#include <stdio.h>

static void step(int16_t n)
{
    int16_t sum = 2, i, k;

    {
        char s[n + 5];

        s[0] = 1;
        if (n > 3) sum++; else printf("else ");
        sum += 1;
    }
    for (k = 0; k < 2; k++) for (i = 0; i < 4; i++) sum += i;
    printf("%d\n", sum);
}

static void adjust(int16_t n)
{
    int16_t sum = 2, i, k;

    {
        char s[n + 5];

        s[0] = 1;
        if (n > 3) sum++; else printf("else ");
        sum -= 7;
    }
    for (k = 0; k < 2; k++) for (i = 0; i < 4; i++) sum += i;
    printf("%d\n", sum);
}

int main(void)
{
    step(3);
    step(4);
    adjust(3);
    adjust(4);
    return 0;
}
