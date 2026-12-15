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
    int (*nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_d)[4] = &garr[1];
    int (*nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_b)[4] = &garr[1];
    for (long nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_b = 3; nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_b < 5; nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_b++)
    {
        volatile int nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_d = 3;
        int (*nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_e)[4] = &garr[1];
        { int t6 = 0;
          do { t6++;
            {
                float nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_c = 2.5f;
                if (acc > 1000000) goto Lend;
                volatile int nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_d = 2;
                acc += nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_b; nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_b++;
            }
          } while (t6 < 2); }
        char nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_a = 1;
    }
    if (acc > 1000000) goto Lend;
    for (float nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_b = 1.5f; nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_b < 3.0f; nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_b = nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_b + 1.0f)
    {
        acc += n;
        struct { int q; } nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_d = { 1 };
        { int t12 = 0;
          while (t12 < 1) { t12++;
            {
                acc += nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_d.q;
                acc += nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_d.q;
                if (acc & 64) continue;
            }
          } }
    }
    if (acc > 1000000) goto Lend;
    acc += *pp; acc += n; n++;
Lend:
    return acc;
}
int main(void)
{
    int arr[3] = { 1, 2, 3 };
    printf("%nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_d\n", fn0(3, arr));
    return 0;
}
