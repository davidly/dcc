#include <stdio.h>
struct S { int x; int y; };
union U { int i; char nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_c[4]; };
enum { E1 = 3, E2 = 5 };
int g[8] = { 1, 2, 3, 4, 5, 6, 7, 8 };
int garr[2][4] = { { 1, 2, 3, 4 }, { 5, 6, 7, 8 } };
int acc;
volatile int vsink;
int fnh(int v) { return v + 1; }
static inline int inl(int v) { int s = 0; int j; for (j = 0; j < v; j++) s += j; return s; }

int fn0(int n, int *pp)
{
    int *nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_d = &g[1];
    n = n + 3; acc += nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_d[1];
    acc += *nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_d; acc += nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_d[1];
    { int t2 = 0;
      while (t2 < 1) { t2++;
        {
            for (char nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_c = 1; nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_c < 6; nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_c++)
            {
                acc += nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_c; acc += *pp;
                struct { int q; } nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_b = { 1 };
                acc += nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_b.q;
                acc += nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_c; pp[2] = acc;
            }
            for (int i5 = 0; i5 < 1; i5++)
            {
                { int t6 = 0;
                  do { t6++;
                    {
                        pp[2] = acc;
                        if (acc & 128) break;
                        if (acc > 1000000) goto Lend;
                        struct { int q; } nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_e = { 1 };
                    }
                  } while (t6 < 2); }
                { int t8 = 0;
                  while (t8 < 1) { t8++;
                    {
                        acc += inl(1);
                    }
                  } }
            }
        }
      } }
    acc += inl(1);
    { int t9 = 0;
      do { t9++;
        {
            n = n + 2;
            if (acc & 2)
            {
                for (int nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_a = 1; nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_a < n; nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_a++)
                {
                    int *nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_c = &g[2];
                }
                for (int i12 = 0; i12 < n; i12++)
                {
                    n = n + 1; acc += *nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_d;
                    acc += n; n++;
                }
            }
            pp[2] = acc; acc += *nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_d;
        }
      } while (t9 < 2); }
Lend:
    return acc;
}
int fn1(int n, int *pp)
{
    struct S nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_c = { 1, 2 };
    for (int i14 = 0; i14 < n; i14++)
    {
        acc += n;
    }
    { int t15 = 0;
      while (t15 < 2) { t15++;
        {
            acc += pp[1];
            struct { int q; } nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_d = { 1 };
            { int t17 = 0;
              while (t17 < 2) { t17++;
                {
                    long nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_b = 1;
                    acc += n;
                }
              } }
        }
      } }
    switch (n & 1) {
    case 0:
        {
            { int t19 = 0;
              while (t19 < 2) { t19++;
                {
                    long nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_c = 2;
                    struct { int q; } nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_a = { 1 };
                    int (*nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_e)(int) = fnh;
                }
              } }
        }
        break;
    default:
        {
            struct { int q; } nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_c = { 1 };
        }
    }
Lend:
    return acc;
}
int main(void)
{
    int arr[3] = { 1, 2, 3 };
    printf("%nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_d\n", fn0(3, arr));
    return 0;
}
