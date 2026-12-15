#include <stdio.h>
struct S { int x; int y; };
union U { int i; char nnnnnnnnnnnnnnnnnnnnnnnnnnn_c[4]; };
enum { E1 = 3, E2 = 5 };
int g[8] = { 1, 2, 3, 4, 5, 6, 7, 8 };
int garr[2][4] = { { 1, 2, 3, 4 }, { 5, 6, 7, 8 } };
int acc;
volatile int vsink;
int fnh(int v) { return v + 1; }
static inline int inl(int v) { int s = 0; int j; for (j = 0; j < v; j++) s += j; return s; }

int fn0(int n, int *pp)
{
    int nnnnnnnnnnnnnnnnnnnnnnnnnnn_b[4] = { 1, 2, 3, 4 };
    struct S nnnnnnnnnnnnnnnnnnnnnnnnnnn_a = { 1, 2 };
    if (acc & 1)
    {
        nnnnnnnnnnnnnnnnnnnnnnnnnnn_a.y = acc; n = n + 2;
        int (*nnnnnnnnnnnnnnnnnnnnnnnnnnn_e)[4] = &garr[1];
    }
    else
    {
        pp[2] = acc; acc += n; n++;
        int (*nnnnnnnnnnnnnnnnnnnnnnnnnnn_b)(int) = fnh;
        for (int i5 = 0; i5 < 3; i5++)
        {
            for (volatile int nnnnnnnnnnnnnnnnnnnnnnnnnnn_a = 1; nnnnnnnnnnnnnnnnnnnnnnnnnnn_a < n; nnnnnnnnnnnnnnnnnnnnnnnnnnn_a++)
            {
                acc += inl(2);
                acc += nnnnnnnnnnnnnnnnnnnnnnnnnnn_a; n = n + 1;
                nnnnnnnnnnnnnnnnnnnnnnnnnnn_a = nnnnnnnnnnnnnnnnnnnnnnnnnnn_a + 1; acc += nnnnnnnnnnnnnnnnnnnnnnnnnnn_a;
            }
            for (char nnnnnnnnnnnnnnnnnnnnnnnnnnn_a = 2; nnnnnnnnnnnnnnnnnnnnnnnnnnn_a < n; nnnnnnnnnnnnnnnnnnnnnnnnnnn_a++)
            {
                acc += n; n++; nnnnnnnnnnnnnnnnnnnnnnnnnnn_a = nnnnnnnnnnnnnnnnnnnnnnnnnnn_a + 2;
                static int nnnnnnnnnnnnnnnnnnnnnnnnnnn_c = 3;
                struct { int q; } nnnnnnnnnnnnnnnnnnnnnnnnnnn_d = { 1 };
                nnnnnnnnnnnnnnnnnnnnnnnnnnn_c = nnnnnnnnnnnnnnnnnnnnnnnnnnn_c + 1; acc += *pp;
            }
            acc += nnnnnnnnnnnnnnnnnnnnnnnnnnn_b(1); nnnnnnnnnnnnnnnnnnnnnnnnnnn_a.y = acc;
        }
    }
    acc += nnnnnnnnnnnnnnnnnnnnnnnnnnn_a.x;
Lend:
    return acc;
}
int fn1(int n, int *pp)
{
    int nnnnnnnnnnnnnnnnnnnnnnnnnnn_c = 1;
    struct S nnnnnnnnnnnnnnnnnnnnnnnnnnn_a = { 1, 2 };
    for (int i12 = 0; i12 < 1; i12++)
    {
        for (int i13 = 0; i13 < n; i13++)
        {
            int nnnnnnnnnnnnnnnnnnnnnnnnnnn_d[n];
            nnnnnnnnnnnnnnnnnnnnnnnnnnn_d[0] = 1; nnnnnnnnnnnnnnnnnnnnnnnnnnn_d[1] = 2; nnnnnnnnnnnnnnnnnnnnnnnnnnn_d[2] = 3;
            acc += nnnnnnnnnnnnnnnnnnnnnnnnnnn_c;
            for (enum { Q15 = 1 } nnnnnnnnnnnnnnnnnnnnnnnnnnn_d = Q15; nnnnnnnnnnnnnnnnnnnnnnnnnnn_d < n; nnnnnnnnnnnnnnnnnnnnnnnnnnn_d++)
            {
                int (*nnnnnnnnnnnnnnnnnnnnnnnnnnn_e)[4] = &garr[1];
                acc += inl(1);
            }
            { int t17 = 0;
              do { t17++;
                {
                    acc += n;
                    pp[2] = acc; nnnnnnnnnnnnnnnnnnnnnnnnnnn_a.y = acc;
                    acc += n; acc += nnnnnnnnnnnnnnnnnnnnnnnnnnn_d[1];
                    nnnnnnnnnnnnnnnnnnnnnnnnnnn_c = nnnnnnnnnnnnnnnnnnnnnnnnnnn_c + 1;
                }
              } while (t17 < 2); }
        }
        volatile int nnnnnnnnnnnnnnnnnnnnnnnnnnn_b = 3;
    }
    for (int i19 = 0; i19 < n; i19++)
    {
        acc += n; acc += *pp;
        acc += nnnnnnnnnnnnnnnnnnnnnnnnnnn_a.x;
        for (int i20 = 0; i20 < 2; i20++)
        {
            for (float nnnnnnnnnnnnnnnnnnnnnnnnnnn_e = 2.5f; nnnnnnnnnnnnnnnnnnnnnnnnnnn_e < 3.0f; nnnnnnnnnnnnnnnnnnnnnnnnnnn_e = nnnnnnnnnnnnnnnnnnnnnnnnnnn_e + 1.0f)
            {
                acc += n; n++;
                acc += (int)nnnnnnnnnnnnnnnnnnnnnnnnnnn_e;
                struct { int q; } nnnnnnnnnnnnnnnnnnnnnnnnnnn_e = { 1 };
                acc += nnnnnnnnnnnnnnnnnnnnnnnnnnn_a.x;
            }
        }
        switch (n & 1) {
        case 0:
            {
                nnnnnnnnnnnnnnnnnnnnnnnnnnn_c = nnnnnnnnnnnnnnnnnnnnnnnnnnn_c + 1;
                acc += inl(3);
                int (*nnnnnnnnnnnnnnnnnnnnnnnnnnn_c)(int) = fnh;
            }
            break;
        default:
            {
                struct { int q; } nnnnnnnnnnnnnnnnnnnnnnnnnnn_b = { 1 };
                int nnnnnnnnnnnnnnnnnnnnnnnnnnn_c = 3, *nnnnnnnnnnnnnnnnnnnnnnnnnnn_d = &g[2], nnnnnnnnnnnnnnnnnnnnnnnnnnn_e[2];
                nnnnnnnnnnnnnnnnnnnnnnnnnnn_e[0] = 1; nnnnnnnnnnnnnnnnnnnnnnnnnnn_e[1] = 2;
            }
        }
    }
    { int t26 = 0;
      do { t26++;
        {
            int nnnnnnnnnnnnnnnnnnnnnnnnnnn_b = 1;
            { int t28 = 0;
              while (t28 < 1) { t28++;
                {
                    struct { int q; } nnnnnnnnnnnnnnnnnnnnnnnnnnn_c = { 1 };
                    for (int i30 = 0; i30 < 2; i30++)
                    {
                        struct { int q; } nnnnnnnnnnnnnnnnnnnnnnnnnnn_e = { 1 };
                        pp[2] = acc; acc += nnnnnnnnnnnnnnnnnnnnnnnnnnn_e.q;
                        int nnnnnnnnnnnnnnnnnnnnnnnnnnn_b = 3;
                    }
                    int (*nnnnnnnnnnnnnnnnnnnnnnnnnnn_d)[4] = &garr[1];
                }
              } }
            for (int i34 = 0; i34 < 3; i34++)
            {
                int nnnnnnnnnnnnnnnnnnnnnnnnnnn_e = 1;
                { int t36 = 0;
                  while (t36 < 2) { t36++;
                    {
                        nnnnnnnnnnnnnnnnnnnnnnnnnnn_c = nnnnnnnnnnnnnnnnnnnnnnnnnnn_c + 2; acc += nnnnnnnnnnnnnnnnnnnnnnnnnnn_a.x;
                        acc += inl(1);
                        acc += *pp;
                    }
                  } }
            }
            acc += n; n++; acc += nnnnnnnnnnnnnnnnnnnnnnnnnnn_a.x;
        }
      } while (t26 < 1); }
    if (acc > 1000000) goto Lend;
    switch (n & 1) {
    case 0:
        {
            for (int i37 = 0; i37 < 3; i37++)
            {
                for (char nnnnnnnnnnnnnnnnnnnnnnnnnnn_e = 2; nnnnnnnnnnnnnnnnnnnnnnnnnnn_e < 6; nnnnnnnnnnnnnnnnnnnnnnnnnnn_e++)
                {
                    int nnnnnnnnnnnnnnnnnnnnnnnnnnn_b[4] = { 1, 2, 3, 4 };
                    acc += nnnnnnnnnnnnnnnnnnnnnnnnnnn_c;
                    nnnnnnnnnnnnnnnnnnnnnnnnnnn_b[2] = acc;
                }
                struct { int q; } nnnnnnnnnnnnnnnnnnnnnnnnnnn_d = { 1 };
                if (acc & 2)
                {
                    const int nnnnnnnnnnnnnnnnnnnnnnnnnnn_d = 3;
                    if (acc & 128) break;
                }
            }
            int (*nnnnnnnnnnnnnnnnnnnnnnnnnnn_d)[4] = &garr[1];
            { int t43 = 0;
              while (t43 < 1) { t43++;
                {
                    acc += (*nnnnnnnnnnnnnnnnnnnnnnnnnnn_d)[1];
                }
              } }
        }
        break;
    default:
        {
            for (int i44 = 0; i44 < 3; i44++)
            {
                acc += nnnnnnnnnnnnnnnnnnnnnnnnnnn_a.x; n = n + 1;
            }
            if (acc > 1000000) goto Lend;
            for (int i45 = 0; i45 < n; i45++)
            {
                int (*nnnnnnnnnnnnnnnnnnnnnnnnnnn_a)(int) = fnh;
            }
        }
    }
Lend:
    return acc;
}
int main(void)
{
    int arr[3] = { 1, 2, 3 };
    printf("%nnnnnnnnnnnnnnnnnnnnnnnnnnn_d\n", fn0(3, arr));
    return 0;
}
