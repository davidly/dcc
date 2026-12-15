#include <stdio.h>
int g = 3;
int main(void)
{
    int r = 0, v0 = 5;
    { volatile int *vp = &v0; r += *vp; }
    { int *p = &g; r += *p; }
    { int *p = &g; r += *p; }
    printf("%d\n", r);
    return 0;
}
