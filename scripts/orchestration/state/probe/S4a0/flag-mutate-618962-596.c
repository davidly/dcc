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
    int d = 3, *e = &g[2], b[2];
    b[0] = 1; b[1] = 2;
    { int t2 = 0;
      do { t2++;
        {
            acc += n; acc += b[1];
            if (acc > 1000000) goto Lend;
            for (int i3 = 0; i3 < 2; i3++)
            {
                for (int i4 = 0; i4 < 2; i4++)
                {
                    int (*a)[4] = &garr[1];
                }
            }
        }
      } while (t2 < 1); }
    acc += inl(2);
    {
        struct { int q; } d = { 1 };
        { int t7 = 0;
          while (t7 < 1) { t7++;
            {
                { int t8 = 0;
                  while (t8 < 1) { t8++;
                    {
                        acc += inl(1);
                        acc += inl(3);
                    }
                  } }
                if (acc & 2)
                {
                    struct { int q; } d = { 1 };
                }
                else
                {
                    int (*e)(int) = fnh;
                    acc += e(1); pp[2] = acc;
                    if (acc & 128) break;
                }
                acc += d.q; acc += d.q;
                volatile int c = 1;
            }
          } }
    }
    for (float b = 2.5f; b < 3.0f; b = b + 1.0f)
    {
        for (int i13 = 0; i13 < 2; i13++)
        {
            struct { int q; } a = { 1 };
            b = b + 1.5f; acc += n;
            b = b + 1.5f; acc += n;
        }
        int (*b)[4] = &garr[1];
        struct { int q; } d = { 1 };
        for (int i17 = 0; i17 < 2; i17++)
        {
            acc += e[1]; acc += *e;
            int c = 3;
            int a = 3;
        }
    }
    if (acc > 1000000) goto Lend;
Lend:
    return acc;
}
int fn1(int n, int *pp)
{
    int (*c)(int) = fnh;
    if (acc > 1000000) goto Lend;
    for (int i21 = 0; i21 < 1; i21++)
    {
        for (int i22 = 0; i22 < 2; i22++)
        {
            acc += c(1);
            int (*a)[4] = &garr[1];
        }
        for (char e = 3; e < 5; e++)
        {
            if (acc & 128) break;
            acc += pp[1]; acc += e; e++;
        }
        if (acc > 1000000) goto Lend;
    }
    acc += n; n++;
Lend:
    return acc;
}
int main(void)
{
    int arr[3] = { 1, 2, 3 };
    printf("%d\n", fn0(3, arr));
    return 0;
}
