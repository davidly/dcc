#include <stdio.h>
/* callee names a file-scope enumerator or global; caller has a local or a block enum of that name */
enum { K = 5 };
long a = 1000;
static inline int addk(int x) { return x + K; }
static inline long adda(long x) { return x + a; }
int f1(int n)
{
    int K = 100;
    return addk(n) + K;
}
int f2(int n)
{
    int r;
    {
        enum { K = 50 };
        r = addk(n) + K;
    }
    return r;
}
long f3(long n)
{
    long r;
    {
        enum { a = 36 };
        r = adda(n);
    }
    return r;
}
long f4(long n)
{
    long a = 7;
    return adda(n) + a;
}
int main(void)
{
    printf("%d %d %ld %ld\n", f1(1), f2(1), f3(1), f4(1));
    return 0;
}
