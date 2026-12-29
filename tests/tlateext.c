/* A register int takes the value of a block extern that is defined later (BUG-379). */
#include <stdio.h>

int same(void)
{
    register int r;
    extern int late;

    r = late;
    return r;
}

int inner(void)
{
    register int r;

    {
        extern int late;
        r = late;
    }
    return r;
}

int late = 700;

int main(void)
{
    printf("%d %d\n", same(), inner());
    late = -3;
    printf("%d %d\n", same(), inner());
    return 0;
}
