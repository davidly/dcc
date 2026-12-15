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
    int b = 3;
    { int t3 = 0;
      do { t3++;
        {
            int a = 3;
            acc += n; n++;
            if (acc & 1)
            {
                int d = 2;
            }
            else
            {
                if (acc > 1000000) goto Lend;
                int (*c)(int) = fnh;
                { int t7 = 0;
                  do { t7++;
                    {
                        acc += c(1); acc += a; a++;
                        long e = 3;
                        acc += b;
                        int (*a)(int) = fnh;
                    }
                  } while (t7 < 1); }
            }
        }
      } while (t3 < 1); }
    for (volatile int e = 2; e < 6; e++)
    {
        { int t11 = 0;
          do { t11++;
            {
                struct { int q; } a = { 1 };
                acc += a.q;
                e = e + 3;
                int e = 3;
            }
          } while (t11 < 1); }
        int *b = &g[3];
    }
    acc += pp[1]; acc += b; b++;
    acc += b; b++;
    for (int i15 = 0; i15 < 3; i15++)
    {
        int (*e)(int) = fnh;
        acc += inl(2);
    }
Lend:
    return acc;
}
int main(void)
{
    int arr[3] = { 1, 2, 3 };
    printf("%d\n", fn0(3, b));
    return 0;
}
