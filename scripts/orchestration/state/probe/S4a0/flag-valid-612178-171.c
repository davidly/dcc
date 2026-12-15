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
    int (*d)(int) = fnh;
    struct S b = { 1, 2 };
    long a = 3;
    for (char b = 3; b < 6; b++)
    {
        struct { int q; } a = { 1 };
        for (int i6 = 0; i6 < 1; i6++)
        {
            if (acc > 1000000) goto Lend;
        }
        int (*d)[4] = &garr[1];
    }
    if (acc > 1000000) goto Lend;
    acc += b.x; a = a + 2;
    n = n + 3; acc += b.x;
    switch (n & 1) {
    case 0:
        {
            for (int i8 = 0; i8 < 2; i8++)
            {
                { int t9 = 0;
                  while (t9 < 2) { t9++;
                    {
                        pp[2] = acc; acc += d(2);
                    }
                  } }
                for (int i10 = 0; i10 < 3; i10++)
                {
                    int b = 1;
                    int a = 2;
                    if (acc & 64) continue;
                    int c[4] = { 1, 2, 3, 4 };
                }
            }
            acc += n; n++;
            acc += inl(2);
        }
        break;
    default:
        {
            int (*c)[4] = &garr[1];
            int (*a)[4] = &garr[1];
        }
    }
Lend:
    return acc;
}
int fn1(int n, int *pp)
{
    volatile int d = 2;
    struct { int q; } a = { 1 };
    pp[2] = acc; acc += *pp;
    if (acc > 1000000) goto Lend;
    {
        int *e = &g[3];
        int *b = &g[3];
    }
    if (acc > 1000000) goto Lend;
    for (int i20 = 0; i20 < 1; i20++)
    {
        enum { Q21 = 1 } e = Q21;
        for (int i22 = 0; i22 < 1; i22++)
        {
            if (acc & 128) break;
        }
        int c[n];
        c[0] = 1; c[1] = 2; c[2] = 3;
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
