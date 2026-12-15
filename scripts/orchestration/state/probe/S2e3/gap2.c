#include <stdio.h>
int g = 3;
int main(void)
{
    int r = 0;
    {
        typedef struct tg { int z; } TG;
        int *p = &g;
        r += *p;
    }
    { int *p = &g; r += *p; }
    printf("%d\n", r);
    return 0;
}
