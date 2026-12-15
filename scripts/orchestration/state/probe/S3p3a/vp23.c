#include <stdio.h>

struct N { int pa; int pb; };

static int via_named(int k)
{
    struct N s;
    s.pa = k;
    s.pb = 5;
    (&s)->pa += 1;
    return (&s)->pa + (&s)->pb;
}

int main(void)
{
    printf("%d\n", via_named(5));
    return 0;
}
