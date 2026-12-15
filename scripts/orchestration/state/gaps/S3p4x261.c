#include <stdio.h>
static inline int szp(short x)
{
    return (int)sizeof(x);
}
int main(void)
{
    char c = 1;
    printf("%d\n", szp(c));
    return 0;
}
