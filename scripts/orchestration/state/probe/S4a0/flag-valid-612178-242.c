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
    struct { int q; } b = { 1 };
    pp[2] = acc; n = n + 2;
    acc += b.q;
Lend:
    return acc;
}
int fn1(int n, int *pp)
{
    int d = 3;
    int a[4] = { 1, 2, 3, 4 };
    if (acc & 1)
    {
        { int t4 = 0;
          do { t4++;
            {
                int (*d)[4] = &garr[1];
                int c = 2, *b = &g[2], e[2];
                e[0] = 1; e[1] = 2;
                { int t7 = 0;
                  while (t7 < 1) { t7++;
                    {
                        n = n + 2;
                        if (acc > 1000000) goto Lend;
                        acc += c; acc += a[1];
                    }
                  } }
                n = n + 1;
            }
          } while (t4 < 1); }
    }
    pp[2] = acc;
Lend:
    return acc;
}
int main(void)
{
    int arr[3] = { 1, 2, 3 };
    printf("%d\n", fn0(3, arr));
    return 0;
}
