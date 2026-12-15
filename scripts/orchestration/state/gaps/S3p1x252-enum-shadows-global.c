#include <stdio.h>
long a = 1000;
long f(long n)
{
    long r = 0;
    if (n != 2) {
        enum { a = 36 };
        long c = a + 1;
        r = c;
    }
    return r;
}
int main(void)
{
    printf("%ld\n", f(1));
    return 0;
}
