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
    struct { int q; } c = { 1 };
    pp[2] = acc;
    { int t3 = 0;
      while (t3 < 1) { t3++;
        {
            switch (n & 1) {
            case 0:
                {
                    switch (n & 1) {
                    case 0:
                        {
                            int c[n];
                            c[0] = 1; c[1] = 2; c[2] = 3;
                        }
                        break;
                    default:
                        {
                            int c = 2, *b = &g[2], d[2];
                            d[0] = 1; d[1] = 2;
                        }
                    }
                    long a = 1;
                    for (int d = 2; d < 5; d++)
                    {
                        acc += b.q; acc += a;
                    }
                }
                break;
            default:
                {
                    acc += n; n++; pp[2] = acc;
                    acc += b.q; acc += c.q;
                }
            }
            acc += c.q; acc += b.q;
            acc += b.q;
            int e = 1;
        }
      } }
    { int t9 = 0;
      do { t9++;
        {
            for (long a = 1; a < 6; a++)
            {
                acc += inl(3);
                acc += c.q; acc += c.q;
                n = n + 3; acc += pp[1];
                acc += inl(2);
            }
        }
      } while (t9 < 1); }
    for (char c = 2; c < 6; c++)
    {
        { int t12 = 0;
          while (t12 < 1) { t12++;
            {
                acc += b.q; n = n + 3;
                int (*e)[4] = &garr[1];
                if (acc > 1000000) goto Lend;
            }
          } }
        for (char a = 1; a < 5; a++)
        {
            acc += n;
            acc += n; acc += b.q;
            a = a + 1; a = a + 2;
        }
    }
Lend:
    return acc;
}
int fn1(int n, int *pp)
{
    float d = 3.5f;
    char a = 1;
    long b = 3;
    { int t18 = 0;
      while (t18 < 2) { t18++;
        {
            int (*d)(int) = fnh;
            { int t20 = 0;
              while (t20 < 2) { t20++;
                {
                    enum { Q21 = 1 } b = Q21;
                    int *e = &g[1];
                }
              } }
            for (enum { Q23 = 3 } e = Q23; e < n; e++)
            {
                acc += b; b = b + 2;
            }
            int e = 3;
        }
      } }
    for (int i25 = 0; i25 < 3; i25++)
    {
        { int t26 = 0;
          while (t26 < 2) { t26++;
            {
                { int t27 = 0;
                  while (t27 < 1) { t27++;
                    {
                        acc += n;
                        acc += n; acc += b; b++;
                    }
                  } }
                { int t28 = 0;
                  do { t28++;
                    {
                        acc += (int)d; d = d + 1.5f;
                        acc += inl(3);
                        acc += inl(1);
                        b = b + 3;
                    }
                  } while (t28 < 1); }
                {
                    int *e = &g[2];
                    b = b + 1;
                    int (*a)(int) = fnh;
                }
                long b = 2;
            }
          } }
    }
    for (int *b = &a[1]; b < &g[4]; b++)
    {
        acc += b[1];
        for (int i33 = 0; i33 < 3; i33++)
        {
            int a[n];
            a[0] = 1; a[1] = 2; a[2] = 3;
            if (acc & 64) continue;
            acc += (int)d; acc += n;
        }
        acc += n; acc += a; a++;
    }
    acc += n; n++; acc += a; a++;
    acc += pp[1]; n = n + 2;
Lend:
    return acc;
}
int main(void)
{
    int arr[3] = { 1, 2, 3 };
    printf("%d\n", fn0(3, arr));
    return 0;
}
