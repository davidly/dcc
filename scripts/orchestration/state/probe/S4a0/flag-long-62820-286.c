#include <stdio.h>
struct S { int x; int y; };
union U { int i; char nnnnnnnnnnnnnnnnnnnnnnnnnn_c[4]; };
enum { E1 = 3, E2 = 5 };
int g[8] = { 1, 2, 3, 4, 5, 6, 7, 8 };
int garr[2][4] = { { 1, 2, 3, 4 }, { 5, 6, 7, 8 } };
int acc;
volatile int vsink;
int fnh(int v) { return v + 1; }
static inline int inl(int v) { int s = 0; int j; for (j = 0; j < v; j++) s += j; return s; }

int fn0(int n, int *pp)
{
    char nnnnnnnnnnnnnnnnnnnnnnnnnn_d = 2;
    volatile int nnnnnnnnnnnnnnnnnnnnnnnnnn_c = 3;
    { int t3 = 0;
      while (t3 < 2) { t3++;
        {
            for (int i4 = 0; i4 < n; i4++)
            {
                { int t5 = 0;
                  do { t5++;
                    {
                        if (acc > 1000000) goto Lend;
                        if (acc & 64) continue;
                        if (acc & 64) continue;
                    }
                  } while (t5 < 1); }
                int (*nnnnnnnnnnnnnnnnnnnnnnnnnn_c)[4] = &garr[1];
            }
            switch (n & 1) {
            case 0:
                {
                    { int t7 = 0;
                      while (t7 < 2) { t7++;
                        {
                            n = n + 2;
                            pp[2] = acc; n = n + 2;
                            struct { int q; } nnnnnnnnnnnnnnnnnnnnnnnnnn_a = { 1 };
                        }
                      } }
                }
                break;
            default:
                {
                    {
                        if (acc > 1000000) goto Lend;
                        acc += n; n++;
                    }
                    volatile int nnnnnnnnnnnnnnnnnnnnnnnnnn_e = 1;
                }
            }
            { int t10 = 0;
              do { t10++;
                {
                    int nnnnnnnnnnnnnnnnnnnnnnnnnn_a = 1;
                    int (*nnnnnnnnnnnnnnnnnnnnnnnnnn_d)(int) = fnh;
                }
              } while (t10 < 2); }
        }
      } }
    { int t13 = 0;
      while (t13 < 2) { t13++;
        {
            { int t14 = 0;
              while (t14 < 1) { t14++;
                {
                    int nnnnnnnnnnnnnnnnnnnnnnnnnn_c = 2;
                }
              } }
        }
      } }
    { int t16 = 0;
      while (t16 < 2) { t16++;
        {
            int (*nnnnnnnnnnnnnnnnnnnnnnnnnn_d)[4] = &garr[1];
            for (int i18 = 0; i18 < 2; i18++)
            {
                acc += (*nnnnnnnnnnnnnnnnnnnnnnnnnn_d)[2]; acc += (*nnnnnnnnnnnnnnnnnnnnnnnnnn_d)[2];
            }
        }
      } }
Lend:
    return acc;
}
int main(void)
{
    int arr[3] = { 1, 2, 3 };
    printf("%nnnnnnnnnnnnnnnnnnnnnnnnnn_d\n", fn0(3, arr));
    return 0;
}
