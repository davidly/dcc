#include <stdio.h>

static int param_shadow(int p)
{
    int got = 0;
    for (int p = 0; p < 3; p++)
        got += p;
    return got * 100 + p;
}

int main(void)
{
    printf("%d\n", param_shadow(7));
    return 0;
}
