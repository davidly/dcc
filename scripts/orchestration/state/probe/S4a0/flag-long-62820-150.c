#include <stdio.h>
struct S { int x; int y; };
union U { int i; char nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_c[4]; };
enum { E1 = 3, E2 = 5 };
int g[8] = { 1, 2, 3, 4, 5, 6, 7, 8 };
int garr[2][4] = { { 1, 2, 3, 4 }, { 5, 6, 7, 8 } };
int acc;
volatile int vsink;
int fnh(int v) { return v + 1; }
static inline int inl(int v) { int s = 0; int j; for (j = 0; j < v; j++) s += j; return s; }

int fn0(int n, int *pp)
{
    long nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_b = 2;
    float nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_c = 1.5f;
    acc += *pp; n = n + 1;
    if (acc & 4)
    {
        for (long nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_c = 3; nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_c < 6; nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_c++)
        {
            if (acc > 1000000) goto Lend;
            acc += nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_c; acc += nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_b; nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_b++;
            acc += nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_b; nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_b++;
        }
    }
    acc += *pp; nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_c = nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_c + 1.5f;
    acc += inl(1);
Lend:
    return acc;
}
int fn1(int n, int *pp)
{
    int nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_a = 1;
    struct S nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_b = { 1, 2 };
    int (*nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_c)[4] = &garr[1];
    { int t7 = 0;
      while (t7 < 2) { t7++;
        {
            struct { int q; } nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_b = { 1 };
            {
                { int t9 = 0;
                  while (t9 < 2) { t9++;
                    {
                        int nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_d = 3, *nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_e = &g[2], nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_c[2];
                        nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_c[0] = 1; nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_c[1] = 2;
                    }
                  } }
            }
            acc += inl(2);
            int nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_c = 3;
        }
      } }
    acc += nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_a; nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_a++;
Lend:
    return acc;
}
int main(void)
{
    int arr[3] = { 1, 2, 3 };
    printf("%nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_d\n", fn0(3, arr));
    return 0;
}
