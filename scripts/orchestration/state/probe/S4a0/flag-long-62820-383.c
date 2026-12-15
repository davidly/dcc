#include <stdio.h>
struct S { int x; int y; };
union U { int i; char nnnnnnnnnnnnnnnnnnnnnnnnnn_c[4]; };
enum { E1 = 3, E2 = 5 };
int g[8] = { 1, 2, 3, 4, 5, 6, 7, 8 };
int garr[2][4] = { { 1, 2, 3, 4 }, { 5, 6, 7, 8 } };
int acc;
volatile int vsink;
int fnh(int v) { return v + 1; }
static inline int inl(int v) { int s = 0; int j; for (j = 0; j < v; j++) s += j; return s; }

int fn0(int n, int *pp)
{
    const int nnnnnnnnnnnnnnnnnnnnnnnnnn_a = 3;
    float nnnnnnnnnnnnnnnnnnnnnnnnnn_d = 2.5f;
    acc += n; n++; acc += n; n++;
    acc += inl(1);
Lend:
    return acc;
}
int fn1(int n, int *pp)
{
    struct S nnnnnnnnnnnnnnnnnnnnnnnnnn_a = { 1, 2 };
    static int nnnnnnnnnnnnnnnnnnnnnnnnnn_d = 1;
    int nnnnnnnnnnnnnnnnnnnnnnnnnn_c = 1;
    { int t6 = 0;
      while (t6 < 2) { t6++;
        {
            for (int i7 = 0; i7 < n; i7++)
            {
                int nnnnnnnnnnnnnnnnnnnnnnnnnn_a = 3, *nnnnnnnnnnnnnnnnnnnnnnnnnn_b = &g[2], nnnnnnnnnnnnnnnnnnnnnnnnnn_c[2];
                nnnnnnnnnnnnnnnnnnnnnnnnnn_c[0] = 1; nnnnnnnnnnnnnnnnnnnnnnnnnn_c[1] = 2;
                for (int i9 = 0; i9 < 1; i9++)
                {
                    int (*nnnnnnnnnnnnnnnnnnnnnnnnnn_c)[4] = &garr[1];
                }
                pp[2] = acc;
            }
            for (long nnnnnnnnnnnnnnnnnnnnnnnnnn_e = 3; nnnnnnnnnnnnnnnnnnnnnnnnnn_e < 6; nnnnnnnnnnnnnnnnnnnnnnnnnn_e++)
            {
                int (*nnnnnnnnnnnnnnnnnnnnnnnnnn_b)[4] = &garr[1];
                pp[2] = acc; acc += n;
                acc += nnnnnnnnnnnnnnnnnnnnnnnnnn_d; nnnnnnnnnnnnnnnnnnnnnnnnnn_d++; acc += nnnnnnnnnnnnnnnnnnnnnnnnnn_a.x;
                acc += nnnnnnnnnnnnnnnnnnnnnnnnnn_e; nnnnnnnnnnnnnnnnnnnnnnnnnn_e++;
            }
            for (int i13 = 0; i13 < 2; i13++)
            {
                struct { int q; } nnnnnnnnnnnnnnnnnnnnnnnnnn_c = { 1 };
                struct { int q; } nnnnnnnnnnnnnnnnnnnnnnnnnn_b = { 1 };
                { int t16 = 0;
                  do { t16++;
                    {
                        nnnnnnnnnnnnnnnnnnnnnnnnnn_a.y = acc;
                        acc += nnnnnnnnnnnnnnnnnnnnnnnnnn_d;
                    }
                  } while (t16 < 2); }
            }
            nnnnnnnnnnnnnnnnnnnnnnnnnn_a.y = acc; acc += n;
        }
      } }
    acc += *pp; acc += nnnnnnnnnnnnnnnnnnnnnnnnnn_c; nnnnnnnnnnnnnnnnnnnnnnnnnn_c++;
    if (acc > 1000000) goto Lend;
Lend:
    return acc;
}
int main(void)
{
    int arr[3] = { 1, 2, 3 };
    printf("%nnnnnnnnnnnnnnnnnnnnnnnnnn_d\n", fn0(3, arr));
    return 0;
}
