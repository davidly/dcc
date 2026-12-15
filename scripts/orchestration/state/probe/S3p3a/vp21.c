#include <stdio.h>

static int via_pointer(int k)
{
    int t = 0;
    {
        struct { int pa; int pb; } s;
        s.pa = k;
        s.pb = 5;
        (&s)->pa = k + 1;
        t += s.pa + s.pb;
    }
    return t;
}

int main(void)
{
    printf("%d\n", via_pointer(5));
    return 0;
}
