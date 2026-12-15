#include <stdio.h>
int g = 3;
int sink(int *p) { return *p; }
int main(void)
{
    int r = 0, v0 = 5;
    { int (*fp)(int *) = sink; r += fp(&v0); }
    { int *p = &g; r += *p; }
    { int *p = &g; r += *p; }
    printf("%d\n", r);
    return 0;
}
