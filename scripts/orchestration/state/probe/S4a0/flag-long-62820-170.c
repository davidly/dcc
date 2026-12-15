#include <stdio.h>
struct S { int x; int y; };
union U { int i; char nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_c[4]; };
enum { E1 = 3, E2 = 5 };
int g[8] = { 1, 2, 3, 4, 5, 6, 7, 8 };
int garr[2][4] = { { 1, 2, 3, 4 }, { 5, 6, 7, 8 } };
int acc;
volatile int vsink;
int fnh(int v) { return v + 1; }
static inline int inl(int v) { int s = 0; int j; for (j = 0; j < v; j++) s += j; return s; }

int fn0(int n, int *pp)
{
    int *nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_c = &g[3];
    int *nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_d = &g[1];
    nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_c[2] = acc; pp[2] = acc;
    for (enum { Q3 = 2 } nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_c = Q3; nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_c < 5; nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_c++)
    {
        for (int i4 = 0; i4 < 3; i4++)
        {
            acc += n;
            nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_c = nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_c + 3;
            acc += n; acc += n; n++;
            acc += nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_c; acc += n; n++;
        }
        struct { int q; } nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_d = { 1 };
        for (volatile int nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_c = 3; nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_c < 5; nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_c++)
        {
            acc += pp[1];
        }
    }
    { int t7 = 0;
      while (t7 < 2) { t7++;
        {
            { int t8 = 0;
              while (t8 < 2) { t8++;
                {
                    acc += *nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_c;
                    pp[2] = acc; n = n + 2;
                }
              } }
            if (acc & 1)
            {
                { int t9 = 0;
                  do { t9++;
                    {
                        int nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_e = 3;
                        if (acc & 64) continue;
                        enum { Q11 = 2 } nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_b = Q11;
                    }
                  } while (t9 < 2); }
                nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_d[2] = acc;
            }
        }
      } }
Lend:
    return acc;
}
int fn1(int n, int *pp)
{
    const int nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_d = 2;
    acc += inl(1);
    {
        int nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_a = 1;
    }
    acc += pp[1];
    acc += n; n++;
    acc += inl(2);
Lend:
    return acc;
}
int main(void)
{
    int arr[3] = { 1, 2, 3 };
    printf("%nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_d\n", fn0(3, arr));
    return 0;
}
