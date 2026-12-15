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
    long d = 2;
    struct S b = { 1, 2 };
    int a[4] = { 1, 2, 3, 4 };
    if (acc & 1)
    {
        for (int i4 = 0; i4 < 1; i4++)
        {
            int (*d)(int) = fnh;
            pp[2] = acc;
        }
        if (acc > 1000000) goto Lend;
        a[2] = acc; n = n + 2;
    }
    b.y = acc;
    if (acc & 1)
    {
        for (int i6 = 0; i6 < n; i6++)
        {
            acc += n;
            acc += *pp; pp[2] = acc;
        }
        int (*d)[4] = &garr[1];
        { int t8 = 0;
          while (t8 < 1) { t8++;
            {
                switch (n & 1) {
                case 0:
                    {
                        acc += inl(2);
                    }
                    break;
                default:
                    {
                        int (*d)(int) = fnh;
                        acc += d(1); acc += n;
                    }
                }
                { int t10 = 0;
                  while (t10 < 2) { t10++;
                    {
                        acc += inl(3);
                        acc += a[1];
                    }
                  } }
                { int t11 = 0;
                  while (t11 < 2) { t11++;
                    {
                        struct { int q; } a = { 1 };
                        int b[n];
                        b[0] = 1; b[1] = 2; b[2] = 3;
                        if (acc & 64) continue;
                        n = n + 3; acc += n;
                    }
                  } }
                int *a = &g[2];
            }
          } }
    }
    else
    {
        for (int i15 = 0; i15 < n; i15++)
        {
            { int t16 = 0;
              while (t16 < 2) { t16++;
                {
                    if (acc > 1000000) goto Lend;
                    acc += d; d++; d = d + 3;
                    int (*b)[4] = &garr[1];
                }
              } }
        }
        acc += n; acc += n;
    }
Lend:
    return acc;
}
int fn1(int n, int *pp)
{
    char d = 3;
    long a = 1;
    acc += a; a++; acc += a;
    { int t20 = 0;
      while (t20 < 2) { t20++;
        {
            int *b = &g[1];
        }
      } }
    n = n + 2; n = n + 3;
    {
        for (volatile int b = 2; b < 5; b++)
        {
            int (*e)(int) = fnh;
        }
        if (acc > 1000000) goto Lend;
    }
    { int t24 = 0;
      while (t24 < 2) { t24++;
        {
            acc += d; acc += *pp;
            acc += a; acc += n; n++;
            int a = 1, *c = &g[2], e[2];
            e[0] = 1; e[1] = 2;
        }
      } }
Lend:
    return acc;
}
int main(void)
{
    int arr[3] = { 1, 2, 3 };
    printf("%d\n", fn0(3, arr));
    return 0;
}
