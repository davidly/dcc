#include <stdio.h>
struct S { int x; int y; };
union U { int i; char nnnnnnnnnnnnnnnnnnnnnnnnnnn_c[4]; };
enum { E1 = 3, E2 = 5 };
int g[8] = { 1, 2, 3, 4, 5, 6, 7, 8 };
int garr[2][4] = { { 1, 2, 3, 4 }, { 5, 6, 7, 8 } };
int acc;
volatile int vsink;
int fnh(int v) { return v + 1; }
static inline int inl(int v) { int s = 0; int j; for (j = 0; j < v; j++) s += j; return s; }

int fn0(int n, int *pp)
{
    int nnnnnnnnnnnnnnnnnnnnnnnnnnn_a = 1;
    if (acc & 4)
    {
        char nnnnnnnnnnnnnnnnnnnnnnnnnnn_a = 3;
        acc += *pp; acc += pp[1];
    }
    else
    {
        int (*nnnnnnnnnnnnnnnnnnnnnnnnnnn_e)[4] = &garr[1];
    }
    switch (n & 1) {
    case 0:
        {
            int (*nnnnnnnnnnnnnnnnnnnnnnnnnnn_a)(int) = fnh;
            for (int i5 = 0; i5 < n; i5++)
            {
                acc += pp[1];
                if (acc & 2)
                {
                    acc += *pp; pp[2] = acc;
                }
            }
        }
        break;
    default:
        {
            struct { int q; } nnnnnnnnnnnnnnnnnnnnnnnnnnn_c = { 1 };
        }
    }
Lend:
    return acc;
}
int fn1(int n, int *pp)
{
    char nnnnnnnnnnnnnnnnnnnnnnnnnnn_b = 3;
    struct { int q; } nnnnnnnnnnnnnnnnnnnnnnnnnnn_a = { 1 };
    struct { int q; } nnnnnnnnnnnnnnnnnnnnnnnnnnn_c = { 1 };
    if (acc > 1000000) goto Lend;
    acc += pp[1]; acc += nnnnnnnnnnnnnnnnnnnnnnnnnnn_a.q;
Lend:
    return acc;
}
int main(void)
{
    int arr[3] = { 1, 2, 3 };
    printf("%nnnnnnnnnnnnnnnnnnnnnnnnnnn_d\n", fn0(3, arr));
    return 0;
}
