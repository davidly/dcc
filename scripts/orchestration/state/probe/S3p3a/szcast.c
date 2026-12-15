#include <stdio.h>

int f(int k)
{
    char buf[8];
    int n = sizeof(struct { int a; char b; });
    struct { int a; char b; } *p = (struct { int a; char b; } *)buf;
    p->a = k;
    p->b = 5;
    return n + p->a + (int)sizeof(*p) + p->b;
}

int main(void)
{
    printf("%d\n", f(2));
    return 0;
}
