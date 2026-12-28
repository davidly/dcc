/* BUG-279: a VLA that hides a VLA of another element type is read with the
 * outer element type through `*(v + i)`. */
#include <stdint.h>
#include <stdio.h>

static int f(int n)
{
    int32_t v[n];
    int r;

    v[0] = 1;
    {
        int16_t v[n];
        int i;

        for (i = 0; i < n; i++)
            v[i] = (int16_t)(10 * i + 3);
        r = *(v + 2);
    }
    return r + (int)v[0];
}

int main(void)
{
    printf("%d\n", f(4));
    return 0;
}
