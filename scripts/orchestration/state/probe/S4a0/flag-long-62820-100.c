#include <stdio.h>
struct S { int x; int y; };
union U { int i; char nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_c[4]; };
enum { E1 = 3, E2 = 5 };
int g[8] = { 1, 2, 3, 4, 5, 6, 7, 8 };
int garr[2][4] = { { 1, 2, 3, 4 }, { 5, 6, 7, 8 } };
int acc;
volatile int vsink;
int fnh(int v) { return v + 1; }
static inline int inl(int v) { int s = 0; int j; for (j = 0; j < v; j++) s += j; return s; }

int fn0(int n, int *pp)
{
    int (*nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_a)(int) = fnh;
    int nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_d = 3;
    switch (n & 1) {
    case 0:
        {
            struct { int q; } nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_e = { 1 };
            { int t4 = 0;
              while (t4 < 1) { t4++;
                {
                    if (acc > 1000000) goto Lend;
                }
              } }
        }
        break;
    default:
        {
            { int t5 = 0;
              while (t5 < 2) { t5++;
                {
                    acc += nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_d; acc += nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_a(1);
                    for (enum { Q6 = 2 } nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_e = Q6; nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_e < 5; nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_e++)
                    {
                        acc += nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_e; acc += nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_d; nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_d++;
                        char nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_d = 3;
                        int nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_a = 1;
                    }
                    if (acc & 128) break;
                }
              } }
            if (acc > 1000000) goto Lend;
        }
    }
    switch (n & 1) {
    case 0:
        {
            for (int i9 = 0; i9 < 3; i9++)
            {
                int (*nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_d)[4] = &garr[1];
                if (acc & 1)
                {
                    acc += (*nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_d)[2];
                    acc += (*nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_d)[1];
                }
                { int t11 = 0;
                  while (t11 < 2) { t11++;
                    {
                        n = n + 3; acc += nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_a(1);
                    }
                  } }
            }
        }
        break;
    default:
        {
            int nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_b = 2;
            acc += inl(1);
        }
    }
Lend:
    return acc;
}
int main(void)
{
    int arr[3] = { 1, 2, 3 };
    printf("%nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_d\n", fn0(3, arr));
    return 0;
}
