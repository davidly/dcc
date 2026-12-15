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
    float c = 2.5f;
    char a = 1;
    register int d = 3;
    { int t4 = 0;
      while (t4 < 2) { t4++;
        {
            float d = 2.5f;
            { int t6 = 0;
              while (t6 < 2) { t6++;
                {
                    for (float c = 3.5f; c < 3.0f; c = c + 1.0f)
                    {
                        acc += a; n = n + 1;
                    }
                    { int t8 = 0;
                      while (t8 < 2) { t8++;
                        {
                            struct { int q; } b = { 1 };
                            acc += n; n++;
                            if (acc & 128) break;
                        }
                      } }
                    int *e = &g[2];
                }
              } }
            { int t11 = 0;
              do { t11++;
                {
                    if (acc & 128) break;
                }
              } while (t11 < 2); }
            if (acc & 4)
            {
                for (enum { Q12 = 2 } a = Q12; a < n; a++)
                {
                    acc += pp[1];
                    d = d + 1.5f; d = d + 1.5f;
                }
                acc += (int)d; c = c + 1.5f;
                acc += a; acc += a;
            }
            else
            {
                if (acc & 64) continue;
            }
        }
      } }
    d = d + 3; acc += n;
    {
        int (*c)(int) = fnh;
        { int t14 = 0;
          while (t14 < 1) { t14++;
            {
                if (acc & 64) continue;
            }
          } }
        { int t15 = 0;
          do { t15++;
            {
                acc += *pp; acc += pp[1];
            }
          } while (t15 < 2); }
    }
    { int t16 = 0;
      do { t16++;
        {
            int d[n];
            d[0] = 1; d[1] = 2; d[2] = 3;
            int (*c)(int) = fnh;
        }
      } while (t16 < 1); }
    for (volatile int a = 3; a < 6; a++)
    {
        if (acc & 2)
        {
            if (acc & 128) break;
        }
        for (int b = 3; b < 6; b++)
        {
            acc += a;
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
