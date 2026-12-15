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
    register int d = 2;
    int c[4] = { 1, 2, 3, 4 };
    struct { int q; } b = { 1 };
    { int t4 = 0;
      while (t4 < 2) { t4++;
        {
            { int t5 = 0;
              while (t5 < 2) { t5++;
                {
                    int (*e)[4] = &garr[1];
                    int (*c)[4] = &garr[1];
                    int (*d)(int) = fnh;
                    for (float c = 3.5f; c < 3.0f; c = c + 1.0f)
                    {
                        acc += b.q; acc += (int)c;
                        acc += d(3);
                        if (acc > 1000000) goto Lend;
                        acc += b.q; pp[2] = acc;
                    }
                }
              } }
            acc += inl(3);
            int *d = &g[1];
        }
      } }
    c[2] = acc;
    { int t11 = 0;
      do { t11++;
        {
            for (char b = 1; b < 6; b++)
            {
                static int b = 1;
                int *d = &g[3];
                c[2] = acc; pp[2] = acc;
                if (acc > 1000000) goto Lend;
            }
        }
      } while (t11 < 2); }
Lend:
    return acc;
}
int main(void)
{
    int arr[3] = { 1, 2, 3 };
    printf("%d\n", fn0(3, arr));
    return 0;
}
