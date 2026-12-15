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
    register int c = 2;
    int (*d)(int) = fnh;
    int b = 2;
    acc += b; acc += b;
    switch (n & 1) {
    case 0:
        {
            for (int *c = &g[1]; c < &g[4]; c++)
            {
                acc += n;
            }
            if (acc > 1000000) goto Lend;
            int (*c)(int) = fnh;
        }
        break;
    default:
        {
            for (int e = 1; e < 5; e++)
            {
                if (acc & 64) continue;
                volatile int b = 3;
            }
            if (acc & 4)
            {
                int (*b)[4] = &garr[1];
                { int t9 = 0;
                  while (t9 < 2) { t9++;
                    {
                        n = n + 3;
                        pp[2] = acc; acc += pp[1];
                    }
                  } }
            }
            else
            {
                struct { int q; } b = { 1 };
            }
            { int t11 = 0;
              while (t11 < 2) { t11++;
                {
                    { int t12 = 0;
                      do { t12++;
                        {
                            acc += n; n++;
                            acc += c;
                        }
                      } while (t12 < 1); }
                    int (*e)[4] = &garr[1];
                    int b = 2;
                    struct { int q; } a = { 1 };
                }
              } }
        }
    }
    if (acc > 1000000) goto Lend;
    if (acc & 4)
    {
        int e[4] = { 1, 2, 3, 4 };
        for (int i17 = 0; i17 < 1; i17++)
        {
            enum { Q18 = 3 } a = Q18;
        }
        enum { Q19 = 3 } c = Q19;
    }
    else
    {
        for (char a = 2; a < 5; a++)
        {
            acc += d(3);
            int e = 2;
            volatile int d = 1;
        }
        }
    }
    for (int i23 = 0; i23 < 3; i23++)
    {
        int d = 1;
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
