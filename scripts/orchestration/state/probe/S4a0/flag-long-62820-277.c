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
    register int nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_c = 2;
    int (*nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_a)[4] = &garr[1];
    acc += nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_c; nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_c++; n = n + 2;
    { int t3 = 0;
      while (t3 < 1) { t3++;
        {
            int (*nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_c)[4] = &garr[1];
            if (acc & 1)
            {
                { int t5 = 0;
                  while (t5 < 2) { t5++;
                    {
                        int nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_d = 2;
                    }
                  } }
                { int t7 = 0;
                  do { t7++;
                    {
                        acc += (*nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_c)[1]; acc += (*nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_a)[2];
                    }
                  } while (t7 < 2); }
            }
        }
      } }
    if (acc > 1000000) goto Lend;
Lend:
    return acc;
}
int fn1(int n, int *pp)
{
    long nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_a = 2;
    int nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_c = 3;
    for (int i10 = 0; i10 < n; i10++)
    {
        acc += nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_a;
    }
    for (int i11 = 0; i11 < 2; i11++)
    {
        { int t12 = 0;
          while (t12 < 2) { t12++;
            {
                int nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_a = 2;
                char nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_d = 2;
            }
          } }
        struct { int q; } nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_b = { 1 };
    }
Lend:
    return acc;
}
int main(void)
{
    int arr[3] = { 1, 2, 3 };
    printf("%nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_d\n", fn0(3, arr));
    return 0;
}
