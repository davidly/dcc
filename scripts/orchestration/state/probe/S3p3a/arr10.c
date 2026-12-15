#include <stdio.h>

int f(int k)
{
    struct { int a; int b; } arr[3];
    int i, t = 0;
    for (i = 0; i < 3; i++) {
        arr[i].a = i + k;
        arr[i].b = i * 2;
    }
    for (i = 0; i < 3; i++)
        t += arr[i].a + arr[i].b;
    return t;
}

int main(void)
{
    printf("%d\n", f(5));
    return 0;
}
