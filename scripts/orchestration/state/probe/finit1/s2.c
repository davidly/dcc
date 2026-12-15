#include <stdio.h>

struct S { short a; short m[2]; };

int main(void)
{
    struct S s4[] = { 1, { 6, 7 }, { 8 } };
    short *p = (short *)s4;
    int i;

    for (i = 0; i < 6; ++i)
        printf("%d ", p[i]);
    printf("\n");
    return 0;
}
