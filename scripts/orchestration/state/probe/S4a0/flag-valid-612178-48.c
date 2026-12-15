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
    long a = 1;
    {
        pp[2] = acc; acc += n; n++;
        int (*a)(int) = fnh;
        { int t3 = 0;
          do { t3++;
            {
                acc += a(3); pp[2] = acc;
            }
          } while (t3 < 1); }
    }
    for (int d = 2; d < 5; d++)
    {
        if (acc & 128) break;
        int e = 1;
    }
Lend:
    return acc;
}
int fn1(int n, int *pp)
{
    int (*c)(int) = fnh;
    int d = 3;
    struct { int q; } b = { 1 };
    { int t9 = 0;
      while (t9 < 2) { t9++;
        {
            for (int i10 = 0; i10 < n; i10++)
            {
                for (int c = 3; c < 5; c++)
                {
                    acc += d; d++;
                    acc += *pp;
                    int a = 1;
                }
                { int t13 = 0;
                  do { t13++;
                    {
                        if (acc & 128) break;
                        acc += d; d++;
                        struct { int q; } d = { 1 };
                    }
                  } while (t13 < 2); }
                acc += n; n++;
                for (int i15 = 0; i15 < n; i15++)
                {
                    if (acc & 64) continue;
                    acc += c(2); pp[2] = acc;
                }
            }
        }
      } }
    acc += b.q; acc += b.q;
    switch (n & 1) {
    case 0:
        {
            char c = 2;
            { int t17 = 0;
              while (t17 < 2) { t17++;
                {
                    acc += inl(3);
                    { int t18 = 0;
                      do { t18++;
                        {
                            d = d + 2; acc += d;
                            struct S e = { 1, 2 };
                            int (*c)[4] = &garr[1];
                        }
                      } while (t18 < 2); }
                    acc += inl(3);
                }
              } }
        }
        break;
    default:
        {
            acc += pp[1];
        }
    }
    for (int i21 = 0; i21 < 1; i21++)
    {
        acc += n; n++;
        d = d + 1;
        {
            { int t22 = 0;
              do { t22++;
                {
                    acc += c(1);
                    if (acc & 128) break;
                    acc += n; acc += n;
                }
              } while (t22 < 2); }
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
