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
    int nnnnnnnnnnnnnnnnnnnnnnnnnnnn_c = 3;
    int nnnnnnnnnnnnnnnnnnnnnnnnnnnn_a[4] = { 1, 2, 3, 4 };
    int nnnnnnnnnnnnnnnnnnnnnnnnnnnn_d[4] = { 1, 2, 3, 4 };
    if (acc & 2)
    {
        register int nnnnnnnnnnnnnnnnnnnnnnnnnnnn_b = 1;
        for (int nnnnnnnnnnnnnnnnnnnnnnnnnnnn_d = 3; nnnnnnnnnnnnnnnnnnnnnnnnnnnn_d < 6; nnnnnnnnnnnnnnnnnnnnnnnnnnnn_d++)
        {
            acc += nnnnnnnnnnnnnnnnnnnnnnnnnnnn_b; n = n + 3;
            acc += n; acc += nnnnnnnnnnnnnnnnnnnnnnnnnnnn_b; nnnnnnnnnnnnnnnnnnnnnnnnnnnn_b++;
            nnnnnnnnnnnnnnnnnnnnnnnnnnnn_a[2] = acc;
        }
    }
    acc += n;
    acc += nnnnnnnnnnnnnnnnnnnnnnnnnnnn_c; nnnnnnnnnnnnnnnnnnnnnnnnnnnn_c++;
    { int t6 = 0;
      while (t6 < 2) { t6++;
        {
            { int t7 = 0;
              do { t7++;
                {
                    struct { int q; } nnnnnnnnnnnnnnnnnnnnnnnnnnnn_c = { 1 };
                    for (int nnnnnnnnnnnnnnnnnnnnnnnnnnnn_e = 3; nnnnnnnnnnnnnnnnnnnnnnnnnnnn_e < 6; nnnnnnnnnnnnnnnnnnnnnnnnnnnn_e++)
                    {
                        acc += nnnnnnnnnnnnnnnnnnnnnnnnnnnn_c.q; nnnnnnnnnnnnnnnnnnnnnnnnnnnn_e = nnnnnnnnnnnnnnnnnnnnnnnnnnnn_e + 3;
                        int (*nnnnnnnnnnnnnnnnnnnnnnnnnnnn_b)[4] = &garr[1];
                        if (acc & 128) break;
                        int *nnnnnnnnnnnnnnnnnnnnnnnnnnnn_e = &g[1];
                    }
                    {
                        acc += nnnnnnnnnnnnnnnnnnnnnnnnnnnn_a[1];
                        acc += nnnnnnnnnnnnnnnnnnnnnnnnnnnn_d[1]; acc += nnnnnnnnnnnnnnnnnnnnnnnnnnnn_c.q;
                    }
                }
              } while (t7 < 1); }
            int (*nnnnnnnnnnnnnnnnnnnnnnnnnnnn_c)(int) = fnh;
        }
      } }
    acc += pp[1]; nnnnnnnnnnnnnnnnnnnnnnnnnnnn_d[2] = acc;
Lend:
    return acc;
}
int main(void)
{
    int arr[3] = { 1, 2, 3 };
    printf("%nnnnnnnnnnnnnnnnnnnnnnnnnnnn_d\n", fn0(3, arr));
    return 0;
}
