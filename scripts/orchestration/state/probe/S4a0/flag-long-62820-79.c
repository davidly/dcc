#include <stdio.h>
struct S { int x; int y; };
union U { int i; char nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_c[4]; };
enum { E1 = 3, E2 = 5 };
int g[8] = { 1, 2, 3, 4, 5, 6, 7, 8 };
int garr[2][4] = { { 1, 2, 3, 4 }, { 5, 6, 7, 8 } };
int acc;
volatile int vsink;
int fnh(int v) { return v + 1; }
static inline int inl(int v) { int s = 0; int j; for (j = 0; j < v; j++) s += j; return s; }

int fn0(int n, int *pp)
{
    int nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_b = 3, *nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_e = &g[2], nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_d[2];
    nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_d[0] = 1; nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_d[1] = 2;
    struct S nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_a = { 1, 2 };
    int nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_c = 1;
    if (acc > 1000000) goto Lend;
    for (int *nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_e = &g[3]; nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_e < &g[4]; nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_e++)
    {
        for (long nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_b = 1; nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_b < 5; nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_b++)
        {
            int (*nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_d)(int) = fnh;
            acc += inl(1);
            struct { int q; } nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_e = { 1 };
            n = n + 1; n = n + 1;
        }
        if (acc & 128) break;
        for (long nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_c = 3; nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_c < 6; nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_c++)
        {
            char nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_a = 1;
            if (acc & 64) continue;
            acc += *nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_e;
        }
    }
    nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_c = nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_c + 2; acc += nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_d[1];
    for (int i10 = 0; i10 < 3; i10++)
    {
        struct { int q; } nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_c = { 1 };
        int (*nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_a)(int) = fnh;
        switch (n & 1) {
        case 0:
            {
                acc += pp[1];
                int (*nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_a)[4] = &garr[1];
            }
            break;
        default:
            {
                { int t14 = 0;
                  do { t14++;
                    {
                        acc += nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_e[1]; acc += nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_c.q;
                        if (acc > 1000000) goto Lend;
                        acc += nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_c.q;
                    }
                  } while (t14 < 2); }
                for (long nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_a = 3; nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_a < n; nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_a++)
                {
                    acc += nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_b;
                }
                int nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_d[n];
                nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_d[0] = 1; nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_d[1] = 2; nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_d[2] = 3;
            }
        }
        switch (n & 1) {
        case 0:
            {
                { int t17 = 0;
                  while (t17 < 1) { t17++;
                    {
                        if (acc & 64) continue;
                        n = n + 2; acc += nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_a(3);
                        nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_d[2] = acc; acc += nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_b;
                    }
                  } }
                float nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_b = 1.5f;
                { int t19 = 0;
                  while (t19 < 1) { t19++;
                    {
                        acc += inl(3);
                    }
                  } }
            }
            break;
        default:
            {
                { int t20 = 0;
                  while (t20 < 2) { t20++;
                    {
                        struct { int q; } nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_d = { 1 };
                    }
                  } }
            }
        }
    }
    acc += nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_c; nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_c++;
Lend:
    return acc;
}
int main(void)
{
    int arr[3] = { 1, 2, 3 };
    printf("%nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_d\n", fn0(3, arr));
    return 0;
}
