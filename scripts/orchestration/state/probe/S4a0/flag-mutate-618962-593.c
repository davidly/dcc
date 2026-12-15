#include <stdio.h>
struct S { int x; int y; };
union U { int i; char c[4]; };
enum { E1 = 3, E2 = 5 };
int g[8] = { 1, 2, 3, 4, 5, 6, 7, 8 };
int garr[2][4] = { { 1, 2, 3, 4 }, { 5, 6, 7, 8 } };
int acc;
volatile int vsink;
int fnh(int v) { return v + 1; }
static inline int inl(int v) { int s = 0; int j; for (j = 0; j < v; j++) s += j; return s; }

int fn0(int n, int *pp)
{
    char c = 2;
    {
        const int d = 2;
        acc += n; n++; acc += pp[1];
        { int t3 = 0;
          while (t3 < 2) { t3++;
            {
                acc += inl(1);
                for (int b = 2; b < 6; b++)
                {
                    struct S e = { 1, 2 };
                    int c[n];
                    c[0] = 1; c[1] = 2; c[2] = 3;
                }
            }
          } }
    }
    {
        { int t7 = 0;
          while (t7 < 2) { t7++;
            {
                acc += n; n++;
                acc += *pp;
                int (*c)[4] = &garr[1];
                { int t9 = 0;
                  while (t9 < 1) { t9++;
                    {
                        int (*c)[4] = &garr[1];
                        int a = 3;
                        int b[n];
                        b[0] = 1; b[1] = 2; b[2] = 3;
                    }
                  } }
            }
          } }
        {
            acc += pp[1]; acc += n; n++;
            if (acc > 1000000) goto Lend;
        }
        { int t13 = 0;
          while (t13 < 1) { t13++;
            {
                acc += *pp; acc += c; c++;
                n = n + 3; c = c + 1;
            }
          } }
        for (volatile int d = 3; d < n; d++)
        {
            n = n + 3;
        }
    }
    pp[2] = acc;
    for (char a = 3; a < 5; a++)
    {
        int c[4] = { 1, 2, 3, 4 };
        int d = 2;
        int (*a)(int) = fnh;
    }
    for (long c = 3; c < n; c++)
    {
        switch (n & 1) {
        case 0:
            {
                acc += n; n = n + 3;
            }
            break;
        default:
            {
                acc += pp[1];
            }
        }
        for (int i20 = 0; i20 < n; i20++)
        {
            int (*d)(int) = fnh;
            acc += c; c++; n = n + 1;
        }
        { int t22 = 0;
          while (t22 < 2) { t22++;
            {
                if (acc & 64) continue;
                long d = 1;
                n = n + 3; n = n + 3;
                acc += n; n++;
            }
          } }
        if (acc & 4)
        {
            acc += c; c++; acc += c; c++;
        }
    }
Lend:
    return acc;
}
int fn1(int n, int *pp)
{
    float c = 3.5f;
    const  } int d = 2;
    int a = 1;
    {
        for (char e = 3; e < 5; e++)
        {
            int a[n];
            a[0] = 1; a[1] = 2; a[2] = 3;
            volatile int b = 1;
        }
    }
    if (acc & 4)
    {
        int (*a)(int) = fnh;
    }
    else
    {
        { int t31 = 0;
          while (t31 < 1) { t31++;
            {
                c = c + 1.5f; acc += d;
                int b = 2;
                switch (n & 1) {
                case 0:
                    {
                        int (*a)(int) = fnh;
                        acc += inl(1);
                    }
                    break;
                default:
                    {
                        if (acc & 64) continue;
                        struct { int q; } a = { 1 };
                    }
                }
            }
          } }
        { int t35 = 0;
          while (t35 < 2) { t35++;
            {
                acc += inl(2);
                for (char b = 3; b < n; b++)
                {
                    acc += (int)c; acc += b;
                }
            }
          } }
        if (acc > 1000000) goto Lend;
    }
    a = a + 3; acc += n; n++;
Lend:
    return acc;
}
int main(void)
{
    int arr[3] = { 1, 2, 3 };
    printf("%d\n", fn0(3, arr));
    return 0;
}
