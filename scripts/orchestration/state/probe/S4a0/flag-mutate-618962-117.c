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
    int a = 1, *d = &g[2], b[2];
    b[0] = 1; b[1] = 2;
    int (*d)[4] = &garr[1];
    b[2] = acc;
    { int t3 = 0;
      do { t3++;
        {
            int c = 1;
            struct { int q; } d = { 1 };
            for (enum { Q6 = 1 } e = Q6; e < n; e++)
            {
                pp[2] = acc; acc += a;
                if (acc & 64) continue;
            }
        }
      } while (t3 < 2); }
    for (char b = 3; b < 5; b++)
    {
        for (enum { Q8 = 1 } c = Q8; c < 5; c++)
        {
            int (*d)[4] = &garr[1];
            int (*e)(int) = fnh;
        }
    }
    { int t11 = 0;
      while (t11 < 1) { t11++;
        {
            { int t12 = 0;
              do { t12++;
                {
                    acc += (*d)[1];
                    int a[4] = { 1, 2, 3, 4 };
                    int (*e)(int) = fnh;
                    if (acc & 64) continue;
                }
              } while (t12 < 2); }
        }
      } }
    { int t15 = 0;
      while (t15 < 1) { t15++;
        {
            char d = 3;
            int b = 1, *c = &g[2], a[2];
            a[0] = 1; a[1] = 2;
            for (int i18 = 0; i18 < 3; i18++)
            {
                struct { int q; } a = { 1 };
                acc += *c; acc += a.q;
                { int t20 = 0;
                  do { t20++;
                    {
                        if (acc > 1000000) goto Lend;
                    }
                  } while (t20 < 1); }
            }
        }
      } }
Lend:
    return acc;
}
int fn1(int n, int *pp)
{
    register int d = 2;
    { int t22 = 0;
      while (t22 < 1) { t22++;
        {
            acc += *pp; acc += d;
            for (volatile int c = 1; c < 6; c++)
            {
                acc += d; d++;
                n = n + 2; pp[2] = acc;
                c = c + 1; acc += d; d++;
                pp[2] = acc; d = d + 1;
            }
            struct { int q; } a = { 1 };
            int e = 2;
        }
      } }
    if (acc > 1000000) goto Lend;
    { int t26 = 0;
      while (t26 < 1) { t26++;
        {
            { int t27 = 0;
              while (t27 < 1) { t27++;
                {
                    int c = 1, *b = &g[2], d[2];
                    d[0] = 1; d[1] = 2;
                    for (int i29 = 0; i29 < n; i29++)
                    {
                        acc += *pp; acc += c; c++;
                    }
                    for (char c = 1; c < 6; c++)
                    {
                        acc += n; n++;
                        acc += *pp; acc += b[1];
                        char a = 3;
                        if (acc & 128) break;
                    }
                    { int t32 = 0;
                      while (t32 < 2) { t32++;
                        {
                            volatile int d = 3;
                            enum { Q34 = 1 } b = Q34;
                            acc += inl(2);
                        }
                        }
                      } }
                }
              } }
            d = d + 2; n = n + 3;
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
