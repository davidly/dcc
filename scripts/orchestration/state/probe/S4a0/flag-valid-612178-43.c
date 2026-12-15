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
    long a = 3;
    acc += inl(2);
    n = n + 3;
    for (int i2 = 0; i2 < 1; i2++)
    {
        a = a + 2;
    }
    { int t3 = 0;
      do { t3++;
        {
            union U e;
            e.i = 1;
            { int t5 = 0;
              while (t5 < 2) { t5++;
                {
                    n = n + 2; acc += e.i;
                }
              } }
            struct { int q; } a = { 1 };
            for (int i7 = 0; i7 < 1; i7++)
            {
                volatile int e = 3;
                int b[n];
                b[0] = 1; b[1] = 2; b[2] = 3;
                b[2] = acc;
            }
        }
      } while (t3 < 2); }
Lend:
    return acc;
}
int fn1(int n, int *pp)
{
    int a[4] = { 1, 2, 3, 4 };
    { int t11 = 0;
      while (t11 < 2) { t11++;
        {
            if (acc & 1)
            {
                int e[n];
                e[0] = 1; e[1] = 2; e[2] = 3;
                struct { int q; } b = { 1 };
            }
        }
      } }
    for (int i14 = 0; i14 < 3; i14++)
    {
        if (acc & 2)
        {
            { int t15 = 0;
              while (t15 < 2) { t15++;
                {
                    acc += n; acc += a[1];
                    acc += pp[1];
                }
              } }
        }
        else
        {
            acc += n; n++; acc += a[1];
        }
        { int t16 = 0;
          do { t16++;
            {
                for (int i17 = 0; i17 < 1; i17++)
                {
                    register int c = 1;
                    pp[2] = acc; a[2] = acc;
                    acc += *pp; acc += n;
                    if (acc > 1000000) goto Lend;
                }
            }
          } while (t16 < 1); }
        for (char e = 3; e < n; e++)
        {
            acc += n;
            int a[n];
            a[0] = 1; a[1] = 2; a[2] = 3;
        }
    }
    if (acc & 4)
    {
        struct S a = { 1, 2 };
    }
    switch (n & 1) {
    case 0:
        {
            { int t22 = 0;
              while (t22 < 2) { t22++;
                {
                    a[2] = acc; acc += n;
                    for (long b = 2; b < 6; b++)
                    {
                        if (acc > 1000000) goto Lend;
                        acc += b;
                    }
                }
              } }
            acc += *pp;
        }
        break;
    default:
        {
            volatile int d = 2;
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
