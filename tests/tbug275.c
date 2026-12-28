/* A function pointer declared in a nested block without a typedef has the type
 * of its own declaration, also where it hides a function (BUG-275). */
#include <stdio.h>

float e(int x)
{
    return x / 2.0f;
}

static int mi(int x)
{
    return x + 7;
}

int main(void)
{
    int k = 3;
    int g;

    {
        int (*e)(int) = mi;

        g = e(k) + 2;
    }
    {
        float (*q)(int) = e;

        printf("%d\n", (int)(q(k) * 4));
    }
    printf("%d %d\n", g, (int)e(8));
    return 0;
}
