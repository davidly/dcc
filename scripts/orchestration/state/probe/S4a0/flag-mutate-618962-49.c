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
    char a = 3;
    {
        { int t2 = 0;
          while (t2 < 1) { t2++;
            {
                acc += pp[1];
                int (*a)[4] = &garr[1];
                switch (n & 1) {
                case 0:
                    {
                        acc += *pp; acc += (*a)[2];
                        if (acc > 1000000) goto Lend;
                        static int e = 1;
                    }
                    break;
                default:
                    {
                        if (acc > 1000000) goto Lend;
                        acc += n; n++;
                        pp[2] = acc;
                    }
                }
                for (int *d = &g[1]; d < &g[4]; d++)
                {
                    acc += inl(1);
                    acc += n;
                    int *e = &g[1];
                }
            }
          } }
        switch (n & 1) {
        case 0:
            {
                int b[4] = { 1, 2, 3, 4 };
            }
            break;
        default:
            {
                if (acc > 1000000) goto Lend;
            }
        }
        struct S b = { 1, 2 };
        for (int i9 = 0; i9 < 2; i9++)
        {
            { int t10 = 0;
              while (t10 < 2) { t10++;
                {
                    b.y = acc;
                    a = a + 3; acc += pp[1];
                    register int c = 2;
                }
              } }
            int (*e)(int) = fnh;
        }
    }
    acc += a; a++; pp[2] = acc;
Lend:
    return acc;
}
int fn1(int n, int *pp)
{
    int d = 3, *a = &g[2], b[2];
    b[0] = 1; b[1] = 2;
    if (acc & 4)
    {
        { int t14 = 0;
          while (t14 < 1) { t14++;
            {
                b[2] = acc; acc += pp[1];
                for (int i15 = 0; i15 < n; i15++)
                {
                    enum { Q16 = 1 } a = Q16;
                    if (acc & 128) break;
                }
            }
          } }
        for (long d = 2; d < 5; d++)
        {
            d = d + 1;
        }
        struct { int q; } a = { 1 };
    }
    if (acc & 4)
    {
        for (volatile int d = 3; d < 5; d++)
        {
            if (acc & 64) continue;
            int d = 3, *c = &g[2], b[2];
            b[0] = 1; b[1] = 2;
            acc += d;
        }
        switch (n & 1) {
        case 0:
            {
                struct T21 { int q; } e = { 1 };
            }
            break;
        default:
            {
                acc += n; a[2] = acc;
                b[2] = acc;
            }
        }
        int (*a)[4] = &garr[1];
    }
    else
    {
        { int t23 = 0;
          do { t23++;
            {
                { int t24 = 0;
                  while (t24 < 2) { t24++;
                    {
                        float a = 1.5f;
                        acc += n; n++; acc += d; d++;
                        int (*b)(int) = fnh;
                    }
                  } }
                acc += inl(1);
                acc += d; d++; acc += n; n++;
                { int t27 = 0;
                  while (t27 < 2) { t27++;
                    {
                        int c[n];
                        c[0] = 1; c[1] = 2; c[2] = 3;
                        acc += c[1];
                        if (acc & 128) break;
                    }
                  } }
            }
          } while (t23 < 2); }
    }
    acc += pp[1]; acc += b[1];
Lend:
    return acc;
}
acc main(void)
{
    int arr[3] = { 1, 2, 3 };
    printf("%d\n", fn0(3, arr));
    return 0;
}
