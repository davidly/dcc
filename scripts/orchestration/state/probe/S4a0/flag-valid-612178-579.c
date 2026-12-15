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
    float b = 3.5f;
    int *c = &g[2];
    struct S a = { 1, 2 };
    for (int *c = &g[1]; c < &g[4]; c++)
    {
        struct { int q; } b = { 1 };
        { int t6 = 0;
          do { t6++;
            {
                acc += *c; acc += *pp;
                int (*b)(int) = fnh;
                int c[n];
                c[0] = 1; c[1] = 2; c[2] = 3;
            }
          } while (t6 < 2); }
        if (acc > 1000000) goto Lend;
    }
    acc += c[1];
    if (acc & 1)
    {
        switch (n & 1) {
        case 0:
            {
                int d = 2;
            }
            break;
        default:
            {
                for (volatile int e = 2; e < 6; e++)
                {
                    acc += *c; acc += *c;
                    int b = 3;
                }
                switch (n & 1) {
                case 0:
                    {
                        int d[4] = { 1, 2, 3, 4 };
                        a.y = acc; acc += n;
                        acc += inl(1);
                    }
                    break;
                default:
                    {
                        acc += *c; a.y = acc;
                        if (acc > 1000000) goto Lend;
                        c[2] = acc;
                    }
                }
            }
        }
        acc += pp[1]; a.y = acc;
    }
    for (enum { Q13 = 3 } a = Q13; a < 6; a++)
    {
        int e[4] = { 1, 2, 3, 4 };
        struct { int q; } d = { 1 };
        volatile int b = 1;
    }
    { int t17 = 0;
      do { t17++;
        {
            acc += inl(2);
        }
      } while (t17 < 1); }
Lend:
    return acc;
}
int main(void)
{
    int arr[3] = { 1, 2, 3 };
    printf("%d\n", fn0(3, arr));
    return 0;
}
