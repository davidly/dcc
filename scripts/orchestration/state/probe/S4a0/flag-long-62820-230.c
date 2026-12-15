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
    union U nnnnnnnnnnnnnnnnnnnnnnnnnnn_d;
    nnnnnnnnnnnnnnnnnnnnnnnnnnn_d.i = 3;
    int nnnnnnnnnnnnnnnnnnnnnnnnnnn_a[4] = { 1, 2, 3, 4 };
    int (*nnnnnnnnnnnnnnnnnnnnnnnnnnn_b)[4] = &garr[1];
    switch (n & 1) {
    case 0:
        {
            { int t4 = 0;
              while (t4 < 2) { t4++;
                {
                    for (int i5 = 0; i5 < 3; i5++)
                    {
                        if (acc & 64) continue;
                        int nnnnnnnnnnnnnnnnnnnnnnnnnnn_c = 3;
                    }
                    for (int i7 = 0; i7 < n; i7++)
                    {
                        acc += inl(3);
                        int (*nnnnnnnnnnnnnnnnnnnnnnnnnnn_a)(int) = fnh;
                        pp[2] = acc; acc += (*nnnnnnnnnnnnnnnnnnnnnnnnnnn_b)[1];
                    }
                    long nnnnnnnnnnnnnnnnnnnnnnnnnnn_a = 2;
                }
              } }
            { int t10 = 0;
              while (t10 < 1) { t10++;
                {
                    long nnnnnnnnnnnnnnnnnnnnnnnnnnn_d = 2;
                    {
                        acc += inl(1);
                        acc += inl(1);
                        enum { Q12 = 2 } nnnnnnnnnnnnnnnnnnnnnnnnnnn_d = Q12;
                        acc += n; n++;
                    }
                    if (acc & 128) break;
                    enum { Q13 = 3 } nnnnnnnnnnnnnnnnnnnnnnnnnnn_e = Q13;
                }
              } }
        }
        break;
    default:
        {
            { int t14 = 0;
              while (t14 < 2) { t14++;
                {
                    if (acc & 64) continue;
                }
              } }
        }
    }
    for (volatile int nnnnnnnnnnnnnnnnnnnnnnnnnnn_b = 2; nnnnnnnnnnnnnnnnnnnnnnnnnnn_b < 5; nnnnnnnnnnnnnnnnnnnnnnnnnnn_b++)
    {
        struct { int q; } nnnnnnnnnnnnnnnnnnnnnnnnnnn_b = { 1 };
        if (acc & 2)
        {
            acc += n; acc += pp[1];
            if (acc & 64) continue;
            struct { int q; } nnnnnnnnnnnnnnnnnnnnnnnnnnn_e = { 1 };
        }
    }
    acc += n;
    { int t18 = 0;
      while (t18 < 1) { t18++;
        {
            { int t19 = 0;
              do { t19++;
                {
                    int nnnnnnnnnnnnnnnnnnnnnnnnnnn_a = 3;
                    int nnnnnnnnnnnnnnnnnnnnnnnnnnn_c[4] = { 1, 2, 3, 4 };
                    acc += (*nnnnnnnnnnnnnnnnnnnnnnnnnnn_b)[1]; nnnnnnnnnnnnnnnnnnnnnnnnnnn_c[2] = acc;
                    acc += inl(2);
                }
              } while (t19 < 1); }
            for (int i22 = 0; i22 < 2; i22++)
            {
                for (int i23 = 0; i23 < 3; i23++)
                {
                    int (*nnnnnnnnnnnnnnnnnnnnnnnnnnn_d)(int) = fnh;
                    int nnnnnnnnnnnnnnnnnnnnnnnnnnn_a[4] = { 1, 2, 3, 4 };
                }
            }
            { int t26 = 0;
              while (t26 < 2) { t26++;
                {
                    for (int nnnnnnnnnnnnnnnnnnnnnnnnnnn_a = 3; nnnnnnnnnnnnnnnnnnnnnnnnnnn_a < 5; nnnnnnnnnnnnnnnnnnnnnnnnnnn_a++)
                    {
                        if (acc & 64) continue;
                        if (acc & 64) continue;
                        acc += (*nnnnnnnnnnnnnnnnnnnnnnnnnnn_b)[3];
                        if (acc & 64) continue;
                    }
                    acc += nnnnnnnnnnnnnnnnnnnnnnnnnnn_a[1]; acc += (*nnnnnnnnnnnnnnnnnnnnnnnnnnn_b)[2];
                    if (acc > 1000000) goto Lend;
                    for (int i28 = 0; i28 < n; i28++)
                    {
                        acc += pp[1]; acc += (*nnnnnnnnnnnnnnnnnnnnnnnnnnn_b)[1];
                        struct { int q; } nnnnnnnnnnnnnnnnnnnnnnnnnnn_b = { 1 };
                        acc += nnnnnnnnnnnnnnnnnnnnnnnnnnn_a[1];
                        char nnnnnnnnnnnnnnnnnnnnnnnnnnn_e = 3;
                    }
                }
              } }
            acc += *pp;
        }
      } }
Lend:
    return acc;
}
int fn1(int n, int *pp)
{
    long nnnnnnnnnnnnnnnnnnnnnnnnnnn_b = 3;
    int (*nnnnnnnnnnnnnnnnnnnnnnnnnnn_a)[4] = &garr[1];
    if (acc & 4)
    {
        int (*nnnnnnnnnnnnnnnnnnnnnnnnnnn_b)(int) = fnh;
        for (long nnnnnnnnnnnnnnnnnnnnnnnnnnn_d = 2; nnnnnnnnnnnnnnnnnnnnnnnnnnn_d < 6; nnnnnnnnnnnnnnnnnnnnnnnnnnn_d++)
        {
            struct T35 { int q; } nnnnnnnnnnnnnnnnnnnnnnnnnnn_b = { 1 };
            acc += inl(1);
            acc += n; n++;
            acc += nnnnnnnnnnnnnnnnnnnnnnnnnnn_b.q; acc += nnnnnnnnnnnnnnnnnnnnnnnnnnn_b.q;
        }
        int (*nnnnnnnnnnnnnnnnnnnnnnnnnnn_a)[4] = &garr[1];
    }
    for (int i37 = 0; i37 < 1; i37++)
    {
        {
            int nnnnnnnnnnnnnnnnnnnnnnnnnnn_e[n];
            nnnnnnnnnnnnnnnnnnnnnnnnnnn_e[0] = 1; nnnnnnnnnnnnnnnnnnnnnnnnnnn_e[1] = 2; nnnnnnnnnnnnnnnnnnnnnnnnnnn_e[2] = 3;
        }
        int (*nnnnnnnnnnnnnnnnnnnnnnnnnnn_e)(int) = fnh;
        acc += nnnnnnnnnnnnnnnnnnnnnnnnnnn_e(1);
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
