#include <stdio.h>
struct S { int x; int y; };
union U { int i; char nnnnnnnnnnnnnnnnnnnnnnnnnnnn_c[4]; };
enum { E1 = 3, E2 = 5 };
int g[8] = { 1, 2, 3, 4, 5, 6, 7, 8 };
int garr[2][4] = { { 1, 2, 3, 4 }, { 5, 6, 7, 8 } };
int acc;
volatile int vsink;
int fnh(int v) { return v + 1; }
static inline int inl(int v) { int s = 0; int j; for (j = 0; j < v; j++) s += j; return s; }

int fn0(int n, int *pp)
{
    struct S nnnnnnnnnnnnnnnnnnnnnnnnnnnn_b = { 1, 2 };
    char nnnnnnnnnnnnnnnnnnnnnnnnnnnn_d = 1;
    { int t3 = 0;
      do { t3++;
        {
            for (float nnnnnnnnnnnnnnnnnnnnnnnnnnnn_d = 2.5f; nnnnnnnnnnnnnnnnnnnnnnnnnnnn_d < 3.0f; nnnnnnnnnnnnnnnnnnnnnnnnnnnn_d = nnnnnnnnnnnnnnnnnnnnnnnnnnnn_d + 1.0f)
            {
                static int nnnnnnnnnnnnnnnnnnnnnnnnnnnn_a = 3;
                acc += *pp;
                nnnnnnnnnnnnnnnnnnnnnnnnnnnn_a = nnnnnnnnnnnnnnnnnnnnnnnnnnnn_a + 2; acc += (int)nnnnnnnnnnnnnnnnnnnnnnnnnnnn_d;
            }
            long nnnnnnnnnnnnnnnnnnnnnnnnnnnn_e = 3;
            { int t7 = 0;
              while (t7 < 2) { t7++;
                {
                    acc += nnnnnnnnnnnnnnnnnnnnnnnnnnnn_e; acc += n;
                    int *nnnnnnnnnnnnnnnnnnnnnnnnnnnn_b = &g[3];
                    {
                        int nnnnnnnnnnnnnnnnnnnnnnnnnnnn_b = 2;
                        if (acc & 128) break;
                        acc += n;
                        int nnnnnnnnnnnnnnnnnnnnnnnnnnnn_c = 3;
                    }
                }
              } }
        }
      } while (t3 < 2); }
    for (int nnnnnnnnnnnnnnnnnnnnnnnnnnnn_d = 2; nnnnnnnnnnnnnnnnnnnnnnnnnnnn_d < 6; nnnnnnnnnnnnnnnnnnnnnnnnnnnn_d++)
    {
        if (acc & 1)
        {
            int nnnnnnnnnnnnnnnnnnnnnnnnnnnn_a = 3, *nnnnnnnnnnnnnnnnnnnnnnnnnnnn_d = &g[2], nnnnnnnnnnnnnnnnnnnnnnnnnnnn_e[2];
            nnnnnnnnnnnnnnnnnnnnnnnnnnnn_e[0] = 1; nnnnnnnnnnnnnnnnnnnnnnnnnnnn_e[1] = 2;
            nnnnnnnnnnnnnnnnnnnnnnnnnnnn_b.y = acc; nnnnnnnnnnnnnnnnnnnnnnnnnnnn_e[2] = acc;
        }
        nnnnnnnnnnnnnnnnnnnnnnnnnnnn_b.y = acc;
        switch (n & 1) {
        case 0:
            {
                struct { int q; } nnnnnnnnnnnnnnnnnnnnnnnnnnnn_d = { 1 };
                if (acc & 128) break;
            }
            break;
        default:
            {
                acc += n; n++;
                n = n + 1;
            }
        }
        { int t14 = 0;
          do { t14++;
            {
                acc += n; nnnnnnnnnnnnnnnnnnnnnnnnnnnn_d = nnnnnnnnnnnnnnnnnnnnnnnnnnnn_d + 3;
            }
          } while (t14 < 2); }
    }
    for (int i15 = 0; i15 < n; i15++)
    {
        acc += *pp; acc += pp[1];
        nnnnnnnnnnnnnnnnnnnnnnnnnnnn_b.y = acc; nnnnnnnnnnnnnnnnnnnnnnnnnnnn_b.y = acc;
    }
    for (int nnnnnnnnnnnnnnnnnnnnnnnnnnnn_b = 2; nnnnnnnnnnnnnnnnnnnnnnnnnnnn_b < 5; nnnnnnnnnnnnnnnnnnnnnnnnnnnn_b++)
    {
        int nnnnnnnnnnnnnnnnnnnnnnnnnnnn_a[4] = { 1, 2, 3, 4 };
    }
Lend:
    return acc;
}
int fn1(int n, int *pp)
{
    int nnnnnnnnnnnnnnnnnnnnnnnnnnnn_c = 3;
    { int t19 = 0;
      do { t19++;
        {
            { int t20 = 0;
              do { t20++;
                {
                    for (long nnnnnnnnnnnnnnnnnnnnnnnnnnnn_a = 3; nnnnnnnnnnnnnnnnnnnnnnnnnnnn_a < n; nnnnnnnnnnnnnnnnnnnnnnnnnnnn_a++)
                    {
                        pp[2] = acc;
                    }
                    int nnnnnnnnnnnnnnnnnnnnnnnnnnnn_d = 2;
                    for (int i23 = 0; i23 < 2; i23++)
                    {
                        acc += nnnnnnnnnnnnnnnnnnnnnnnnnnnn_c; nnnnnnnnnnnnnnnnnnnnnnnnnnnn_c++;
                        register int nnnnnnnnnnnnnnnnnnnnnnnnnnnn_b = 1;
                        acc += nnnnnnnnnnnnnnnnnnnnnnnnnnnn_c; pp[2] = acc;
                        acc += nnnnnnnnnnnnnnnnnnnnnnnnnnnn_d; nnnnnnnnnnnnnnnnnnnnnnnnnnnn_d++;
                    }
                    int (*nnnnnnnnnnnnnnnnnnnnnnnnnnnn_c)[4] = &garr[1];
                }
              } while (t20 < 2); }
        }
      } while (t19 < 2); }
    { int t26 = 0;
      while (t26 < 1) { t26++;
        {
            int (*nnnnnnnnnnnnnnnnnnnnnnnnnnnn_c)(int) = fnh;
            { int t28 = 0;
              do { t28++;
                {
                    if (acc & 128) break;
                    acc += nnnnnnnnnnnnnnnnnnnnnnnnnnnn_c(1); acc += pp[1];
                    for (int i29 = 0; i29 < 2; i29++)
                    {
                        int nnnnnnnnnnnnnnnnnnnnnnnnnnnn_b = 3, *nnnnnnnnnnnnnnnnnnnnnnnnnnnn_a = &g[2], nnnnnnnnnnnnnnnnnnnnnnnnnnnn_c[2];
                        nnnnnnnnnnnnnnnnnnnnnnnnnnnn_c[0] = 1; nnnnnnnnnnnnnnnnnnnnnnnnnnnn_c[1] = 2;
                    }
                    acc += nnnnnnnnnnnnnnnnnnnnnnnnnnnn_c(1); acc += nnnnnnnnnnnnnnnnnnnnnnnnnnnn_c(3);
                }
              } while (t28 < 2); }
            for (int i31 = 0; i31 < 3; i31++)
            {
                float nnnnnnnnnnnnnnnnnnnnnnnnnnnn_c = 1.5f;
                for (char nnnnnnnnnnnnnnnnnnnnnnnnnnnn_d = 2; nnnnnnnnnnnnnnnnnnnnnnnnnnnn_d < n; nnnnnnnnnnnnnnnnnnnnnnnnnnnn_d++)
                {
                    acc += n; n++; acc += n; n++;
                    pp[2] = acc; acc += (int)nnnnnnnnnnnnnnnnnnnnnnnnnnnn_c;
                    const int nnnnnnnnnnnnnnnnnnnnnnnnnnnn_d = 3;
                    acc += inl(1);
                }
                int (*nnnnnnnnnnnnnnnnnnnnnnnnnnnn_a)[4] = &garr[1];
                acc += inl(3);
            }
        }
      } }
Lend:
    return acc;
}
int main(void)
{
    int arr[3] = { 1, 2, 3 };
    printf("%nnnnnnnnnnnnnnnnnnnnnnnnnnnn_d\n", fn0(3, arr));
    return 0;
}
