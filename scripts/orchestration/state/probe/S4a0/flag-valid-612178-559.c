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
    long b = 3;
    for (volatile int a = 3; a < n; a++)
    {
        int (*d)[4] = &garr[1];
        register int e = 1;
    }
    acc += pp[1]; acc += b;
    if (acc & 1)
    {
        b = b + 1; n = n + 2;
    }
    { int t5 = 0;
      do { t5++;
        {
            b = b + 3; acc += n; n++;
            { int t6 = 0;
              while (t6 < 1) { t6++;
                {
                    switch (n & 1) {
                    case 0:
                        {
                            n = n + 2; b = b + 1;
                            acc += n;
                        }
                        break;
                    default:
                        {
                            pp[2] = acc; acc += b;
                            int c = 2;
                            acc += c; c++;
                        }
                    }
                }
              } }
            { int t8 = 0;
              while (t8 < 1) { t8++;
                {
                    int (*b)[4] = &garr[1];
                    {
                        int (*d)(int) = fnh;
                    }
                    for (int i11 = 0; i11 < 2; i11++)
                    {
                        if (acc & 64) continue;
                        acc += *pp; acc += (*b)[3];
                        acc += n; n++; acc += (*b)[1];
                        acc += (*b)[2]; acc += n; n++;
                    }
                    for (enum { Q12 = 1 } e = Q12; e < 6; e++)
                    {
                        if (acc & 64) continue;
                        float e = 1.5f;
                    }
                }
              } }
            int (*a)(int) = fnh;
        }
      } while (t5 < 2); }
Lend:
    return acc;
}
int fn1(int n, int *pp)
{
    int (*a)(int) = fnh;
    int (*c)[4] = &garr[1];
    {
        int e = 1, *c = &g[2], a[2];
        a[0] = 1; a[1] = 2;
    }
    { int t18 = 0;
      while (t18 < 2) { t18++;
        {
            for (int i19 = 0; i19 < n; i19++)
            {
                if (acc & 128) break;
                switch (n & 1) {
                case 0:
                    {
                        acc += *pp;
                    }
                    break;
                default:
                    {
                        int (*c)(int) = fnh;
                        volatile int b = 3;
                    }
                }
                acc += a(3); acc += (*c)[2];
            }
            volatile int d = 1;
            acc += (*c)[3]; acc += n; n++;
            { int t23 = 0;
              do { t23++;
                {
                    acc += n;
                }
              } while (t23 < 2); }
        }
      } }
Lend:
    return acc;
}
int main(void)
{
    int arr[3] = { 1, 2, 3 };
    printf("%d\n", fn0(3, arr));
    return 0;
}
