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
    int a = 1;
    acc += c;
    for (char b = 3; b < n; b++)
    {
        {
            acc += pp[1];
            int (*b)[4] = &garr[1];
            if (acc & 128) break;
            acc += pp[1]; acc += c;
        }
    }
Lend:
    return acc;

int fn1(int n, int *pp)
{
    struct { int q; } a = { 1 };
    switch (n & 1) {
    case 0:
        {
            if (acc & 1)
            {
                if (acc & 1)
                {
                    register int e = 2;
                }
                else
                {
                    register int d = 2;
                    acc += a.q; acc += a.q;
                    n = n + 2;
                }
                pp[2] = acc;
                char b = 2;
            }
            else
            {
                acc += n; n++; acc += a.q;
                for (long c = 2; c < 6; c++)
                {
                    c = c + 1; pp[2] = acc;
                    acc += n; acc += a.q;
                    acc += n; n++; c = c + 1;
                }
                for (int *c = &g[1]; c < &g[4]; c++)
                {
                    acc += *pp;
                    if (acc & 64) continue;
                    int (*b)(int) = fnh;
                    acc += a.q; acc += c[1];
                }
            }
            int (*e)[4] = &garr[1];
        }
        break;
    default:
        {
            int (*c)[4] = &garr[1];
            acc += (*c)[3]; acc += (*c)[3];
            pp[2] = acc;
        }
    }
    { int t14 = 0;
      while (t14 < 2) { t14++;
        {
            struct T15 { int q; } d = { 1 };
            for (int i16 = 0; i16 < 1; i16++)
            {
                if (acc > 1000000) goto Lend;
            }
        }
      } }
    acc += *pp; acc += n;
Lend:
    return acc;
}
int main(void)
{
    int arr[3] = { 1, 2, 3 };
    printf("%d\n", fn0(3, arr));
    return 0;
}
