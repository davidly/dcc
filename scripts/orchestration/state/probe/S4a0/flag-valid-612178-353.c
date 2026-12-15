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
    struct T1 { int q; } c = { 1 };
    for (int i2 = 0; i2 < 2; i2++)
    {
        int e = 1;
        struct { int q; } c = { 1 };
        acc += inl(3);
        acc += e; e++; e = e + 3;
    }
    acc += c.q;
    if (acc > 1000000) goto Lend;
    for (int e = 3; e < n; e++)
    {
        acc += inl(3);
        int *a = &g[2];
    }
    { int t7 = 0;
      while (t7 < 1) { t7++;
        {
            if (acc > 1000000) goto Lend;
            if (acc & 4)
            {
                { int t8 = 0;
                  while (t8 < 1) { t8++;
                    {
                        acc += c.q; pp[2] = acc;
                        int (*e)(int) = fnh;
                    }
                  } }
            }
        }
      } }
Lend:
    return acc;
}
int fn1(int n, int *pp)
{
    struct { int q; } d = { 1 };
    int a = 3;
    int (*b)(int) = fnh;
    { int t13 = 0;
      while (t13 < 1) { t13++;
        {
            int a[4] = { 1, 2, 3, 4 };
            acc += d.q;
            acc += b(2);
            if (acc & 64) continue;
        }
      } }
    acc += b(2); acc += d.q;
    acc += b(2);
    for (int i15 = 0; i15 < 2; i15++)
    {
        { int t16 = 0;
          do { t16++;
            {
                int (*a)(int) = fnh;
                { int t18 = 0;
                  while (t18 < 2) { t18++;
                    {
                        int (*e)(int) = fnh;
                        acc += pp[1]; acc += e(2);
                        struct T20 { int q; } a = { 1 };
                        acc += e(3); pp[2] = acc;
                    }
                  } }
            }
          } while (t16 < 1); }
        if (acc & 4)
        {
            { int t21 = 0;
              while (t21 < 1) { t21++;
                {
                    if (acc > 1000000) goto Lend;
                    acc += pp[1];
                    acc += *pp;
                    struct { int q; } d = { 1 };
                }
              } }
            switch (n & 1) {
            case 0:
                {
                    acc += pp[1];
                    acc += inl(1);
                }
                break;
            default:
                {
                    acc += pp[1]; acc += n;
                    acc += a;
                }
            }
            for (int i23 = 0; i23 < n; i23++)
            {
                acc += n; n++; acc += a;
                a = a + 2;
                enum { Q24 = 3 } d = Q24;
            }
        }
        { int t25 = 0;
          do { t25++;
            {
                if (acc & 1)
                {
                    int *b = &g[1];
                    b[2] = acc; acc += d.q;
                }
                else
                {
                    long b = 3;
                }
                struct S c = { 1, 2 };
                int b[n];
                b[0] = 1; b[1] = 2; b[2] = 3;
                if (acc & 128) break;
            }
          } while (t25 < 1); }
    }
    acc += inl(1);
Lend:
    return acc;
}
int main(void)
{
    int arr[3] = { 1, 2, 3 };
    printf("%d\n", fn0(3, arr));
    return 0;
}
