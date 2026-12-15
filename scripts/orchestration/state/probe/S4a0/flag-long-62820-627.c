#include <stdio.h>
struct S { int x; int y; };
union U { int i; char nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_c[4]; };
enum { E1 = 3, E2 = 5 };
int g[8] = { 1, 2, 3, 4, 5, 6, 7, 8 };
int garr[2][4] = { { 1, 2, 3, 4 }, { 5, 6, 7, 8 } };
int acc;
volatile int vsink;
int fnh(int v) { return v + 1; }
static inline int inl(int v) { int s = 0; int j; for (j = 0; j < v; j++) s += j; return s; }

int fn0(int n, int *pp)
{
    struct { int q; } nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_b = { 1 };
    int (*nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_a)[4] = &garr[1];
    for (int i3 = 0; i3 < n; i3++)
    {
        if (acc & 2)
        {
            {
                if (acc & 64) continue;
            }
            if (acc & 64) continue;
        }
        else
        {
            if (acc & 2)
            {
                acc += inl(3);
            }
        }
        for (int nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_c = 1; nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_c < n; nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_c++)
        {
            acc += (*nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_a)[2];
        }
        for (int i5 = 0; i5 < 3; i5++)
        {
            switch (n & 1) {
            case 0:
                {
                    acc += nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_b.q; n = n + 3;
                    acc += inl(2);
                }
                break;
            default:
                {
                    n = n + 1;
                }
            }
        }
    }
    for (long nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_b = 2; nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_b < 5; nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_b++)
    {
        int *nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_b = &g[1];
        { int t8 = 0;
          while (t8 < 1) { t8++;
            {
                int nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_a[n];
                nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_a[0] = 1; nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_a[1] = 2; nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_a[2] = 3;
            }
          } }
        if (acc & 2)
        {
            int (*nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_b)(int) = fnh;
            acc += (*nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_a)[2];
            acc += *pp; acc += n;
        }
        else
        {
            if (acc & 64) continue;
        }
        if (acc & 1)
        {
            acc += inl(3);
        }
    }
    { int t11 = 0;
      while (t11 < 2) { t11++;
        {
            { int t12 = 0;
              do { t12++;
                {
                    acc += (*nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_a)[3]; acc += n; n++;
                }
              } while (t12 < 2); }
            acc += (*nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_a)[2]; acc += (*nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_a)[2];
            struct { int q; } nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_b = { 1 };
            { int t14 = 0;
              do { t14++;
                {
                    struct S nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_e = { 1, 2 };
                    { int t16 = 0;
                      do { t16++;
                        {
                            acc += (*nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_a)[2];
                            int *nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_e = &g[3];
                            struct { int q; } nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_d = { 1 };
                        }
                      } while (t16 < 2); }
                }
              } while (t14 < 1); }
        }
      } }
    { int t19 = 0;
      while (t19 < 2) { t19++;
        {
            int nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_d = 2;
            int (*nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_c)[4] = &garr[1];
            for (int i22 = 0; i22 < n; i22++)
            {
                acc += *pp; acc += nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_d;
                int (*nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_c)[4] = &garr[1];
                acc += inl(2);
            }
        }
      } }
    pp[2] = acc;
Lend:
    return acc;
}
int fn1(int n, int *pp)
{
    int (*nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_b)[4] = &garr[1];
    int (*nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_a)(int) = fnh;
    register int nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_c = 2;
    acc += (*nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_b)[1];
    acc += (*nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_b)[2]; acc += nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_a(3);
    if (acc > 1000000) goto Lend;
    if (acc > 1000000) goto Lend;
    for (enum { Q27 = 2 } nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_a = Q27; nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_a < 6; nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_a++)
    {
        volatile int nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_c = 3;
        long nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_e = 1;
    }
Lend:
    return acc;
}
int main(void)
{
    int arr[3] = { 1, 2, 3 };
    printf("%nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_d\n", fn0(3, arr));
    return 0;
}
