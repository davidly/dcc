#include <stdio.h>
struct S { int x; int y; };
union U { int i; char nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_c[4]; };
enum { E1 = 3, E2 = 5 };
int g[8] = { 1, 2, 3, 4, 5, 6, 7, 8 };
int garr[2][4] = { { 1, 2, 3, 4 }, { 5, 6, 7, 8 } };
int acc;
volatile int vsink;
int fnh(int v) { return v + 1; }
static inline int inl(int v) { int s = 0; int j; for (j = 0; j < v; j++) s += j; return s; }

int fn0(int n, int *pp)
{
    int (*nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_a)(int) = fnh;
    register int nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_d = 3;
    float nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_b = 3.5f;
    for (volatile int nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_b = 3; nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_b < 5; nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_b++)
    {
        int (*nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_c)[4] = &garr[1];
        acc += nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_d; nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_d++; nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_b = nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_b + 3;
    }
    for (int i6 = 0; i6 < 1; i6++)
    {
        int (*nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_d)(int) = fnh;
        switch (n & 1) {
        case 0:
            {
                acc += n; n++;
            }
            break;
        default:
            {
                n = n + 2; acc += (int)nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_b;
                { int t8 = 0;
                  do { t8++;
                    {
                        struct { int q; } nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_d = { 1 };
                        n = n + 2; pp[2] = acc;
                    }
                  } while (t8 < 1); }
            }
        }
    }
    if (acc > 1000000) goto Lend;
    pp[2] = acc;
Lend:
    return acc;
}
int main(void)
{
    int arr[3] = { 1, 2, 3 };
    printf("%nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_d\n", fn0(3, arr));
    return 0;
}
