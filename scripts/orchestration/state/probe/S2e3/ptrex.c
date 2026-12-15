#include <stdio.h>

int g = 3;
int sink(int *p) { return *p; }

int main(void)
{
    int m[2][3];
    int r = 0, v0 = 5, k;
    for (k = 0; k < 3; k++) { m[0][k] = k + 1; m[1][k] = k + 4; }
    { int (*p)[3] = m; r += (*p)[1]; }
    { volatile int *vp = &v0; r += *vp; }
    { int *volatile pv = &v0; r += *pv; }
    { int (*fp)(int *) = sink; r += fp(&v0); }
    { int *a[2]; a[0] = &g; a[1] = &v0; r += *a[0] + *a[1]; }
    {
        typedef struct tg { int z; } TG;
        int *p = &g;
        r += *p;
    }
    { int *p = &g; r += *p; }
    printf("%d\n", r);
    return 0;
}
