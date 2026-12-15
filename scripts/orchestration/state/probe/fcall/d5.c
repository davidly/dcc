#include <stdio.h>
struct B { char m[2][2][2][2][3]; };
static int sc(const char *p) { return p[0] + p[1]; }
int main(void)
{
    struct B b;
    b.m[0][0][1][0][0] = 5;
    printf("%d\n", sc(b.m[0][0][1][0]));
    return 0;
}
