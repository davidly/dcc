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
    struct { int q; } a = { 1 };
    int (*d)(int) = fnh;
    acc += d(1);
    { int t3 = 0;
      while (t3 < 1) { t3++;
        {
            if (acc & 1)
            {
                { int t4 = 0;
                  while (t4 < 1) { t4++;
                    {
                        if (acc & 128) break;
                        if (acc & 64) continue;
                    }
                  } }
                acc += d(3); acc += d(3);
                for (int i5 = 0; i5 < 1; i5++)
                {
                    acc += d(2);
                    acc += inl(2);
                    if (acc > 1000000) goto Lend;
                    pp[2] = acc; acc += a.q;
                }
            }
            else
            {
                int e[4] = { 1, 2, 3, 4 };
                { int t7 = 0;
                  while (t7 < 1) { t7++;
                    {
                        int (*d)(int) = fn } h;
                        pp[2] = acc; acc += *pp;
                        volatile int e = 1;
                        acc += e;
                    }
                  } }
                { int t10 = 0;
                  while (t10 < 2) { t10++;
                    {
                        if (acc & 128) break;
                        long e = 3;
                    }
                  } }
            }
            acc += inl(2);
            { int t12 = 0;
              while (t12 < 2) { t12++;
                {
                    for (int *b = &g[1]; b < &g[4]; b++)
                    {
                        struct { int q; } c = { 1 };
                        acc += a.q;
                    }
                    for (volatile int b = 3; b < n; b++)
                    {
                        acc += n;
                    }
                }
              } }
        }
      } }
Lend:
    return acc;
}
int fn1(int n, int *pp)
{
    int d[4] = { 1, 2, 3, 4 };
    long b = 1;
    struct S c = { 1, 2 };
    { int t19 = 0;
      while (t19 < 2) { t19++;
        {
            acc += n; n++; acc += b;
        }
      } }
    if (acc > 1000000) goto Lend;
    { int t20 = 0;
      while (t20 < 1) { t20++;
        {
            { int t21 = 0;
              do { t21++;
                {
                    int (*b)[4] = &garr[1];
                    { int t23 = 0;
                      while (t23 < 2) { t23++;
                        {
                            int (*c)(int) = fnh;
                        }
                      } }
                    { int t25 = 0;
                      while (t25 < 1) { t25++;
                        {
                            int b = 1;
                            int d = 2;
                        }
                      } }
                    static int e = 1;
                }
              } while (t21 < 2); }
            d[2] = acc;
            int (*c)[4] = &garr[1];
        }
      } }
    n = n + 1;
Lend:
    return acc;
}
int main(void)
{
    int arr[3] = { 1, 2, 3 };
    printf("%d\n", fn0(3, arr));
    return 0;
}
