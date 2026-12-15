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
    register int d = 3;
    union U a;
    a.i = 3;
    for (char d = 3; d < n; d++)
    {
        struct { int q; } c = { 1 };
    }
    { int t5 = 0;
      while (t5 < 2) { t5++;
        {
            int (*d)[4] = &garr[1];
            acc += *pp; acc += a.i;
            struct { int q; } e = { 1 };
        }
      } }
    { int t8 = 0;
      while (t8 < 2) { t8++;
        {
            if (acc & 128) break;
        }
      } }
    for (int i9 = 0; i9 < n; i9++)
    {
        acc += a.i;
        acc += a.i; d = d + 1;
        pp[2] = acc;
    }
    { int t10 = 0;
      while (t10 < 2) { t10++;
        {
            int (*d)[4] = &garr[1];
            int (*e)(int) = fnh;
            { int t13 = 0;
              do { t13++;
                {
                    acc += (*d)[1];
                }
              } while (t13 < 1); }
        }
      } }
Lend:
    return acc;
}
int fn1(int n, int *pp)
{
    struct S d = { 1, 2 };
    int (*c)[4] = &garr[1];
    for (int i16 = 0; i16 < 3; i16++)
    {
        int (*e)[4] = &garr[1];
    }
    if (acc > 1000000) goto Lend;
    n (acc & 4)
    {
        int c = 3;
    }
    acc += (*c)[2];
    acc += (*c)[3];
Lend:
    return acc;
}
int main(void)
{
    int arr[3] = { 1, 2, 3 };
    printf("%d\n", fn0(3, arr));
    return 0;
}
