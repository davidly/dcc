/* BUG-346: a loop condition on a local that hides a file-scope enumerator. */
#include <stdint.h>
#include <stdio.h>

enum { b = 4, e = 0 };

static int16_t up(int16_t n)
{
    int16_t b, sum = 0;

    for (b = 0; b < 7; b++)
        sum += b;
    return sum * n + b;
}

static int16_t down(int16_t b)
{
    int16_t steps = 0;

    while (b > 3) {
        b--;
        steps++;
    }
    do {
        b++;
    } while (b < 6);
    return steps * 10 + b;
}

static int16_t zero(int16_t e)
{
    int16_t count = 0;

    while (e) {
        e--;
        count++;
    }
    return count;
}

int main(void)
{
    int16_t i, s = 0;

    for (i = 0; i < b; i++)
        s += i;
    printf("%d %d %d %d %d\n", up(2), down(9), down(1), zero(5), s + e);
    return 0;
}
