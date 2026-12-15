#include <stdio.h>

int f(int k)
{
    int t = 0;
    int i;
    for (i = 0; i < 3; i++) {
        struct { int a; int b; } s = { 1, 2 };
        s.a += i + k;
        t += s.a + s.b;
    }
    while (t < 100) {
        union { int i; char c; } u;
        u.i = t;
        t += u.c + 20;
    }
    return t;
}

int main(void)
{
    printf("%d\n", f(5));
    return 0;
}
