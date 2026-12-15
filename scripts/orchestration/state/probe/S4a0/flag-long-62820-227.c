#include <stdio.h>
struct S { int x; int y; };
union U { int i; char nnnnnnnnnnnnnnnnnnnnnnnnnnnnn_c[4]; };
enum { E1 = 3, E2 = 5 };
int g[8] = { 1, 2, 3, 4, 5, 6, 7, 8 };
int garr[2][4] = { { 1, 2, 3, 4 }, { 5, 6, 7, 8 } };
int acc;
volatile int vsink;
int fnh(int v) { return v + 1; }
static inline int inl(int v) { int s = 0; int j; for (j = 0; j < v; j++) s += j; return s; }

int fn0(int n, int *pp)
{
    int *nnnnnnnnnnnnnnnnnnnnnnnnnnnnn_c = &g[1];
    { int t2 = 0;
      do { t2++;
        {
            struct { int q; } nnnnnnnnnnnnnnnnnnnnnnnnnnnnn_a = { 1 };
            switch (n & 1) {
            case 0:
                {
                    { int t4 = 0;
                      while (t4 < 1) { t4++;
                        {
                            int nnnnnnnnnnnnnnnnnnnnnnnnnnnnn_e[4] = { 1, 2, 3, 4 };
                            acc += *nnnnnnnnnnnnnnnnnnnnnnnnnnnnn_c; n = n + 2;
                            acc += n; acc += pp[1];
                            acc += n; n++;
                        }
                      } }
                    int nnnnnnnnnnnnnnnnnnnnnnnnnnnnn_e = 1;
                }
                break;
            default:
                {
                    int nnnnnnnnnnnnnnnnnnnnnnnnnnnnn_a = 3, *nnnnnnnnnnnnnnnnnnnnnnnnnnnnn_d = &g[2], nnnnnnnnnnnnnnnnnnnnnnnnnnnnn_b[2];
                    nnnnnnnnnnnnnnnnnnnnnnnnnnnnn_b[0] = 1; nnnnnnnnnnnnnnnnnnnnnnnnnnnnn_b[1] = 2;
                    acc += n;
                }
            }
            char nnnnnnnnnnnnnnnnnnnnnnnnnnnnn_c = 3;
            { int t9 = 0;
              while (t9 < 1) { t9++;
                {
                    int (*nnnnnnnnnnnnnnnnnnnnnnnnnnnnn_a)(int) = fnh;
                    { int t11 = 0;
                      while (t11 < 2) { t11++;
                        {
                            acc += n; n++; pp[2] = acc;
                            nnnnnnnnnnnnnnnnnnnnnnnnnnnnn_c = nnnnnnnnnnnnnnnnnnnnnnnnnnnnn_c + 2;
                        }
                      } }
                    if (acc & 128) break;
                    struct { int q; } nnnnnnnnnnnnnnnnnnnnnnnnnnnnn_c = { 1 };
                }
              } }
        }
      } while (t2 < 1); }
    for (int i13 = 0; i13 < n; i13++)
    {
        float nnnnnnnnnnnnnnnnnnnnnnnnnnnnn_c = 3.5f;
        { int t15 = 0;
          do { t15++;
            {
                int *nnnnnnnnnnnnnnnnnnnnnnnnnnnnn_c = &g[3];
                {
                    if (acc & 128) break;
                    acc += pp[1];
                }
                if (acc & 128) break;
                for (int nnnnnnnnnnnnnnnnnnnnnnnnnnnnn_a = 1; nnnnnnnnnnnnnnnnnnnnnnnnnnnnn_a < n; nnnnnnnnnnnnnnnnnnnnnnnnnnnnn_a++)
                {
                    acc += inl(1);
                    nnnnnnnnnnnnnnnnnnnnnnnnnnnnn_c[2] = acc; nnnnnnnnnnnnnnnnnnnnnnnnnnnnn_c[2] = acc;
                    if (acc & 128) break;
                }
            }
          } while (t15 < 1); }
        for (int i18 = 0; i18 < n; i18++)
        {
            acc += *pp; acc += *pp;
        }
    }
Lend:
    return acc;
}
int main(void)
{
    int arr[3] = { 1, 2, 3 };
    printf("%nnnnnnnnnnnnnnnnnnnnnnnnnnnnn_d\n", fn0(3, arr));
    return 0;
}
