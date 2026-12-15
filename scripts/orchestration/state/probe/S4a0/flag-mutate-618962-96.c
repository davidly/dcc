#include <stdio.h>
struct S { int x; int y; };
union U { int i; char c[4]; };
enum { E1 = 3, E2 = 5 };
int g[8] = { 1, 2, 3, 4, 5, 6, 7, 8 };
int garr[2][4] = { { 1, 2, 3, 4 }, { 5, 6, 7, 8 } };
int acc;
volatile int vsink;
int fnh(int v) { return v + 1; }
static inline int inl(int v) { int s = 0; int j; for (j = 0; j < v; j++) s += j; return s; }

int fn0(int n, int *pp)
{
    struct S b = { 1, 2 };
    static int d = 1;
    int c = 2;
    if (acc > 1000000) goto Lend;
    { int t4 = 0;
      do { t4++;
        {
            if (acc > 1000000) goto Lend;
            if (acc > 1000000) goto Lend;
            n = n + 1;
        }
      } while (t4 < 2); }
    { int t5 = 0;
      while (t5 < 2) { t5++;
        {
            switch (n & 1) {
            case 0:
                {
                    int (*c)[4] = &garr[1];
                    for (int i7 = 0; i7 < n; i7++)
                    {
                        if (acc > 1000000) goto Lend;
                        if (acc & 64) continue;
                        d = d + 2; acc += pp[1];
                    }
                }
                break;
            default:
                {
                    int b = 1;
                }
            }
            acc += inl(1);
            volatile int c = 3;
        }
      } }
    if (acc & 2)
    {
        int c = 1;
    }
    else
    {
        acc += pp[1];
    }
Lend:
    return acc;
}
int fn1(int n, int *pp)
{
    int (*c)[4] = &garr[1];
    { int t12 = 0;
      while (t12 < 1) { t12++;
        {
            acc += n;
            for (int *d = &g[2]; d < &g[4]; d++)
            {
                pp[2] = acc; acc += n;
            }
            char c = 1;
            if (acc > 1000000) goto Lend;
        }
      } }
    for (long e = 2; e < 6; e++)
    {
        for (long d = 3; d < 6; d++)
        {
            int (*c)[4] = &garr[1];
            struct { int q; } e = { 1 };
            acc += pp[1]; acc += e.q;
            acc += e.q;
            acc += e.q;
        }
    }
Lend:
    return acc;
}
int main(void)
{
    int arr[3] = { 1, 2, 3 };
    printf("%d\n", fn0(3, arr));
    return 0;
}
