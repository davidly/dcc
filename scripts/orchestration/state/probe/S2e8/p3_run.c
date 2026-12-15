/* S2e8 Phase 0 probe: runtime check of the for-init enumerator-hiding miscompile (expected "3 3"). */
#include <stdio.h>

enum { B = 6 };

int g(int n)
{
    int r = 0;
    for (enum { Q = 1 } B = Q; B < n; ++B)
        r += B;
    return r;
}

int h(int n)
{
    int r = 0;
    for (int B = 1; B < n; ++B)
        r += B;
    return r;
}

int main(void)
{
    printf("%d %d\n", g(3), h(3));
    return 0;
}
