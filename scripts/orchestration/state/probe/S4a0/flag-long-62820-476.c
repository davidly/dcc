#include <stdio.h>
struct S { int x; int y; };
union U { int i; char nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_c[4]; };
enum { E1 = 3, E2 = 5 };
int g[8] = { 1, 2, 3, 4, 5, 6, 7, 8 };
int garr[2][4] = { { 1, 2, 3, 4 }, { 5, 6, 7, 8 } };
int acc;
volatile int vsink;
int fnh(int v) { return v + 1; }
static inline int inl(int v) { int s = 0; int j; for (j = 0; j < v; j++) s += j; return s; }

int fn0(int n, int *pp)
{
    struct S nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_c = { 1, 2 };
    enum { Q2 = 2 } nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_a = Q2;
    { int t3 = 0;
      while (t3 < 2) { t3++;
        {
            if (acc & 64) continue;
        }
      } }
    { int t4 = 0;
      while (t4 < 2) { t4++;
        {
            { int t5 = 0;
              do { t5++;
                {
                    for (int i6 = 0; i6 < n; i6++)
                    {
                        acc += nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_c.x; acc += n; n++;
                    }
                    acc += n;
                }
              } while (t5 < 1); }
            if (acc & 4)
            {
                for (int i7 = 0; i7 < 1; i7++)
                {
                    if (acc & 128) break;
                }
                struct { int q; } nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_b = { 1 };
                for (int i9 = 0; i9 < 3; i9++)
                {
                    int (*nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_a)[4] = &garr[1];
                    nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_c.y = acc; n = n + 3;
                    acc += nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_c.x; n = n + 3;
                    struct { int q; } nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_c = { 1 };
                }
            }
            else
            {
                struct { int q; } nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_b = { 1 };
                int nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_d = 1;
                if (acc & 128) break;
            }
            int (*nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_c)[4] = &garr[1];
        }
      } }
    {
        for (int i15 = 0; i15 < 2; i15++)
        {
            { int t16 = 0;
              while (t16 < 1) { t16++;
                {
                    if (acc & 64) continue;
                    if (acc > 1000000) goto Lend;
                    volatile int nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_d = 2;
                    const int nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_c = 3;
                }
              } }
            if (acc & 128) break;
            for (int i19 = 0; i19 < 1; i19++)
            {
                acc += n;
                acc += inl(1);
            }
        }
        acc += pp[1];
        acc += n;
    }
    switch (n & 1) {
    case 0:
        {
            { int t20 = 0;
              do { t20++;
                {
                    switch (n & 1) {
                    case 0:
                        {
                            n = n + 1; acc += nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_a;
                            int (*nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_a)[4] = &garr[1];
                            acc += (*nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_a)[2]; n = n + 3;
                        }
                        break;
                    default:
                        {
                            n = n + 1; acc += *pp;
                        }
                    }
                }
              } while (t20 < 1); }
        }
        break;
    default:
        {
            int (*nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_d)(int) = fnh;
            acc += pp[1];
            acc += nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_a;
        }
    }
    nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_c.y = acc;
Lend:
    return acc;
}
int main(void)
{
    int arr[3] = { 1, 2, 3 };
    printf("%nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_d\n", fn0(3, arr));
    return 0;
}
