#include <stdio.h>
struct S { int x; int y; };
union U { int i; char nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_c[4]; };
enum { E1 = 3, E2 = 5 };
int g[8] = { 1, 2, 3, 4, 5, 6, 7, 8 };
int garr[2][4] = { { 1, 2, 3, 4 }, { 5, 6, 7, 8 } };
int acc;
volatile int vsink;
int fnh(int v) { return v + 1; }
static inline int inl(int v) { int s = 0; int j; for (j = 0; j < v; j++) s += j; return s; }

int fn0(int n, int *pp)
{
    int (*nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_c)(int) = fnh;
    if (acc & 4)
    {
        if (acc > 1000000) goto Lend;
        {
            struct { int q; } nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_c = { 1 };
            struct { int q; } nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_e = { 1 };
            { int t4 = 0;
              do { t4++;
                {
                    int nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_e = 2;
                    volatile int nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_c = 2;
                    pp[2] = acc;
                    acc += inl(3);
                }
              } while (t4 < 2); }
        }
        { int t7 = 0;
          do { t7++;
            {
                struct T8 { int q; } nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_e = { 1 };
                for (int i9 = 0; i9 < n; i9++)
                {
                    acc += n;
                    register int nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_e = 2;
                }
            }
          } while (t7 < 1); }
    }
    else
    {
        { int t11 = 0;
          do { t11++;
            {
                acc += inl(2);
                struct { int q; } nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_d = { 1 };
                int nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_a[4] = { 1, 2, 3, 4 };
            }
          } while (t11 < 2); }
    }
    { int t14 = 0;
      do { t14++;
        {
            { int t15 = 0;
              do { t15++;
                {
                    pp[2] = acc; pp[2] = acc;
                    long nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_d = 2;
                    acc += inl(1);
                }
              } while (t15 < 2); }
        }
      } while (t14 < 2); }
    if (acc & 2)
    {
        for (int i17 = 0; i17 < 1; i17++)
        {
            if (acc > 1000000) goto Lend;
        }
        int nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_a = 1;
        int nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_e = 2;
    }
Lend:
    return acc;
}
int main(void)
{
    int arr[3] = { 1, 2, 3 };
    printf("%nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_d\n", fn0(3, arr));
    return 0;
}
