#include <stdio.h>
struct S { int x; int y; };
union U { int i; char nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_c[4]; };
enum { E1 = 3, E2 = 5 };
int g[8] = { 1, 2, 3, 4, 5, 6, 7, 8 };
int garr[2][4] = { { 1, 2, 3, 4 }, { 5, 6, 7, 8 } };
int acc;
volatile int vsink;
int fnh(int v) { return v + 1; }
static inline int inl(int v) { int s = 0; int j; for (j = 0; j < v; j++) s += j; return s; }

int fn0(int n, int *pp)
{
    int *nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_d = &g[3];
    struct S nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_b = { 1, 2 };
    acc += inl(2);
    { int t3 = 0;
      do { t3++;
        {
            int *nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_c = &g[3];
        }
      } while (t3 < 2); }
    for (volatile int nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_a = 1; nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_a < 6; nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_a++)
    {
        acc += nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_a;
        volatile int nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_c = 2;
        for (int i7 = 0; i7 < n; i7++)
        {
            int (*nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_d)[4] = &garr[1];
        }
    }
Lend:
    return acc;
}
int fn1(int n, int *pp)
{
    int (*nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_c)[4] = &garr[1];
    enum { Q10 = 2 } nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_a = Q10;
    struct { int q; } nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_b = { 1 };
    for (int i12 = 0; i12 < 1; i12++)
    {
        float nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_a = 2.5f;
        switch (n & 1) {
        case 0:
            {
                { int t14 = 0;
                  do { t14++;
                    {
                        long nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_a = 2;
                        acc += (*nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_c)[1];
                    }
                  } while (t14 < 2); }
                acc += *pp; acc += n; n++;
                int (*nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_c)(int) = fnh;
            }
            break;
        default:
            {
                { int t17 = 0;
                  while (t17 < 1) { t17++;
                    {
                        acc += nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_b.q; acc += (int)nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_a;
                        if (acc & 64) continue;
                        pp[2] = acc;
                    }
                  } }
            }
        }
    }
    acc += (*nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_c)[2]; acc += nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_a;
    for (int i18 = 0; i18 < 1; i18++)
    {
        acc += nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_b.q;
        int (*nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_a)[4] = &garr[1];
        switch (n & 1) {
        case 0:
            {
                { int t20 = 0;
                  while (t20 < 1) { t20++;
                    {
                        static int nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_b = 3;
                        acc += nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_b; nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_b++;
                        if (acc & 128) break;
                    }
                  } }
            }
            break;
        default:
            {
                for (int i22 = 0; i22 < n; i22++)
                {
                    int nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_c[n];
                    nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_c[0] = 1; nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_c[1] = 2; nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_c[2] = 3;
                    acc += n; n++;
                }
                if (acc & 4)
                {
                    acc += inl(2);
                    int (*nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_c)[4] = &garr[1];
                }
                else
                {
                    acc += inl(2);
                }
                int nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_e = 2;
            }
        }
    }
    acc += inl(2);
Lend:
    return acc;
}
int main(void)
{
    int arr[3] = { 1, 2, 3 };
    printf("%nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_d\n", fn0(3, arr));
    return 0;
}
