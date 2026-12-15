/* BUG-208 (pre-existing, preserved by S2e8a): an object declared in a for-init next to an enum definition does not
   hide a file-scope enumerator of the same name in the loop's own condition and body. Expected "3 3" (host gcc);
   dcc prints "0 3" because g() reads the enumerator B (6) instead of the loop variable. */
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
