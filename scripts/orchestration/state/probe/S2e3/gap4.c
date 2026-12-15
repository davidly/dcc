#include <stdio.h>
int g = 3;
int main(void)
{
    int r = 0, v0 = 5;
    { int *volatile pv = &v0; r += *pv; }
    { int *p = &g; r += *p; }
    { int *p = &g; r += *p; }
    printf("%d\n", r);
    return 0;
}
