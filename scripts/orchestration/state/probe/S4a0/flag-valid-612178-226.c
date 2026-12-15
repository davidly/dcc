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
    const int a = 1;
    int c = 3, *e = &g[2], d[2];
    d[0] = 1; d[1] = 2;
    int b = 2;
    { int t4 = 0;
      do { t4++;
        {
            { int t5 = 0;
              while (t5 < 2) { t5++;
                {
                    e[2] = acc;
                    if (acc > 1000000) goto Lend;
                    { int t6 = 0;
                      do { t6++;
                        {
                            d[2] = acc;
                            int d[4] = { 1, 2, 3, 4 };
                            acc += inl(2);
                            acc += b;
                        }
                      } while (t6 < 1); }
                    for (enum { Q8 = 1 } c = Q8; c < 5; c++)
                    {
                        const int e = 2;
                        acc += c;
                    }
                }
              } }
            struct { int q; } c = { 1 };
        }
      } while (t4 < 1); }
    { int t11 = 0;
      do { t11++;
        {
            int (*c)(int) = fnh;
            int a = 2;
            for (char e = 1; e < 6; e++)
            {
                long c = 2;
                if (acc & 128) break;
            }
        }
      } while (t11 < 1); }
    { int t16 = 0;
      while (t16 < 1) { t16++;
        {
            for (char e = 3; e < n; e++)
            {
                acc += *pp; acc += n; n++;
                int a = 1;
                acc += d[1]; acc += n;
            }
        }
      } }
    { int t19 = 0;
      while (t19 < 1) { t19++;
        {
            { int t20 = 0;
              do { t20++;
                {
                    for (int c = 1; c < 6; c++)
                    {
                        acc += c; acc += b; b++;
                    }
                }
              } while (t20 < 2); }
        }
      } }
    for (int d = 3; d < 5; d++)
    {
        { int t23 = 0;
          while (t23 < 1) { t23++;
            {
                acc += inl(3);
                int (*b)(int) = fnh;
                acc += d; acc += c; c++;
            }
          } }
        for (char e = 2; e < n; e++)
        {
            acc += d; d++; acc += e; e++;
            float a = 1.5f;
            acc += (int)a; acc += b; b++;
        }
        for (long c = 2; c < 6; c++)
        {
            acc += a; n = n + 1;
        }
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
