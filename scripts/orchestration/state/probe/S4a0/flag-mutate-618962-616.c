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
    enum { Q1 = 2 } a = Q1;
    int c = 2;
    for (float a = 1.5f; a < 3.0f; a = a + 1.0f)
    {
        acc += c; c++;
    }
    if (acc > 1000000) goto Lend;
    {
        struct { int q; } c = { 1 };
        for (char b = 3; b < n; b++)
        {
            acc += n; b = b + 1;
            acc += c.q;
            int (*a)[4] = &garr[1];
            acc += c.q; acc += (*a)[3];
        }
        }
        for (int i7 = 0; i7 < n; i7++)
        {
            int d[n];
            d[0] = 1; d[1] = 2; d[2] = 3;
        }
    }
    { int t9 = 0;
      do { t9++;
        {
            { int t10 = 0;
              do { t10++;
                {
                    for (int i11 = 0; i11 < 2; i11++)
                    {
                        long d = 1;
                    }
                }
              } while (t10 < 1); }
            if (acc > 1000000) goto Lend;
        }
      } while (t9 < 1); }
    n = n + 3;
Lend:
    return acc;
}
int main(void)
{
    int arr[3] = { 1, 2, 3 };
    printf("%d\n", fn0(3, arr));
    return 0;
}
