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
    int c = 1, *d = &g[2], e[2];
    e[0] = 1; e[1] = 2;
    int b = 3;
    for (volatile int d = 2; d < 6; d++)
    {
        acc += inl(1);
        switch (n & 1) {
        case 0:
            {
                n = n + 2; c = c + 2;
                acc += d; d = d + 1;
            }
            break;
        default:
            {
                acc += n; n++; d = d + 1;
                if (acc > 1000000) goto Lend;
                acc += b; acc += *pp;
            }
        }
        { int t4 = 0;
          while (t4 < 1) { t4++;
            {
                acc += *pp;
                acc += b; b++; acc += b;
                acc += c; c++;
                acc += c; c++; n = n + 3;
            }
          } }
    }
    for (int i5 = 0; i5 < n; i5++)
    {
        for (int i6 = 0; i6 < 2; i6++)
        {
            { int t7 = 0;
              while (t7 < 1) { t7++;
                {
                    acc += *pp; acc += n;
                    n = n + 2;
                }
              } }
            { int t8 = 0;
              do { t8++;
                {
                    c = c + 2;
                    int (*c)[4] = &garr[1];
                }
              } while (t8 < 2); }
            static int d = 3;
        }
        for (int i11 = 0; i11 < n; i11++)
        {
            {
                int (*e)[4] = &garr[1];
                pp[2] = acc; c = c + 2;
                d[2] = acc; pp[2] = acc;
            }
            int (*a)[4] = &garr[1];
            int (*c)(int) = fnh;
            if (acc & 1)
            {
                acc += (*a)[1]; e[2] = acc;
                int (*c)[4] = &garr[1];
                acc += e[1]; acc += d[1];
            }
        }
        for (volatile int d = 1; d < 6; d++)
        {
            long c = 1;
            b = b + 3; acc += n;
        }
    }
    for (long a = 2; a < 5; a++)
    {
        acc += a; a++; n = n + 1;
        for (int i19 = 0; i19 < n; i19++)
        {
            int b[4] = { 1, 2, 3, 4 };
        }
    }
    for (int i21 = 0; i21 < 2; i21++)
    {
        int (*c)(int) = fnh;
        { int t23 = 0;
          while (t23 < 1) { t23++;
            {
                acc += inl(1);
                int e = 2;
                struct { int q; } d = { 1 };
                { int t26 = 0;
                  do { t26++;
                    {
                        n = n + 3; acc += c(2);
                        acc += inl(1);
                    }
                  } while (t26 < 1); }
            }
          } }
    }
Lend:
    return acc;
}
int main(void)
{
    int arr[3] = { 1, 2, 3 };
    printf("%d\n", fn0(3, arr));
    return 0;
}
