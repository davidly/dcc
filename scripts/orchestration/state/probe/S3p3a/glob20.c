#include <stdio.h>

struct { int g; } glob;
typedef struct { int a; } GT;

int f(int k)
{
    GT t;
    struct { int a; GT in; } o;
    glob.g = k;
    t.a = k;
    o.a = 1;
    o.in = t;
    return glob.g + t.a + o.a + o.in.a;
}

int main(void)
{
    printf("%d\n", f(5));
    return 0;
}
