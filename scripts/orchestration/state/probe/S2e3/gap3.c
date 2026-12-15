#include <stdio.h>
int g = 3;
int main(void)
{
    int r = 0;
    { int *a[2]; a[0] = &g; r += *a[0]; }
    {
        typedef struct tg { int z; } TG;
        int *p = &g;
        r += *p;
    }
    { int *p = &g; r += *p; }
    printf("%d\n", r);
    return 0;
}
