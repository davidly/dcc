#include <stdio.h>
int gk = 44;
int ge = 40;
#define gk 7
int fk(int n)
{
    return n + gk;
}
#undef gk
int fe(int n)
{
    enum { ge = 1000 };
    return n + ge;
}
int main(void)
{
    printf("%d %d\n", fk(1), fe(1));
    return 0;
}
