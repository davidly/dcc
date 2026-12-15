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
    int (*a)[4] = &garr[1];
    int (*c)(int) = fnh;
    int (*d)(int) = fnh;
    for (volatile int a = 1; a < 6; a++)
    {
        for (int i5 = 0; i5 < 2; i5++)
        {
            acc += d(3); acc += *pp;
            pp[2] = acc;
        }
    }
    for (int i6 = 0; i6 < 3; i6++)
    {
        acc += d(1); acc += d(1);
    }
    switch (n & 1) {
    case 0:
        {
            if (acc > 1000000) goto Lend;
        }
        break;
    default:
        {
            struct { int q; } c = { 1 };
            for (long e = 2; e < 5; e++)
            {
                volatile int a = 2;
                acc += inl(3);
                acc += a; a++; n = n + 3;
            }
        }
    }
    acc += (*a)[2]; acc += d(3);
Lend:
    return acc;
}
int fn1(int n, int *pp)
{
    int *b = &g[3];
    int c = 2;
    int (*a)(int) = fnh;
    for (int i13 = 0; i13 < n; i13++)
    {
        for (int i14 = 0; i14 < 2; i14++)
        {
            { int t15 = 0;
              while (t15 < 1) { t15++;
                {
                    acc += *pp;
                }
              } }
            int (*b)[4] = &garr[1];
        }
        acc += *b;
        if (acc & 64) continue;
        if (acc & 64) continue;
    }
    switch (n & 1) {
    case 0:
        {
            { int t17 = 0;
              while (t17 < 2) { t17++;
                {
                    if (acc & 1)
                    {
                        pp[2] = acc; acc += b[1];
                        int (*a)(int) = fnh;
                    }
                    {
                        register int c = 3;
                        int e[4] = { 1, 2, 3, 4 };
                        int a = 2;
                    }
                    if (acc & 128) break;
                }
              } }
            if (acc & 2)
            {
                switch (n & 1) {
                case 0:
                    {
                        struct { int q; } d = { 1 };
                    }
                    break;
                default:
                    {
                        acc += c; c++;
                        b[2] = acc; acc += a(3);
                    }
                }
                { int t23 = 0;
                  do { t23++;
                    {
                        acc += b[1]; b[2] = acc;
                        int b[n];
                        b[0] = 1; b[1] = 2; b[2] = 3;
                        acc += a(3);
                    }
                  } while (t23 < 2); }
                int b[4] = { 1, 2, 3, 4 };
            }
            else
            {
                acc += n; acc += n;
            }
        }
        break;
    default:
        {
            struct { int q; } c = { 1 };
            acc += pp[1];
            switch (n & 1) {
            case 0:
                {
                    const int c = 2;
                    { int t28 = 0;
                      do { t28++;
                        {
                            acc += c; acc += a(3);
                            acc += *pp;
                            acc += a(1);
                        }
                      } while (t28 < 1); }
                }
                break;
            default:
                {
                    { int t29 = 0;
                      do { t29++;
                        {
                            volatile int b = 3;
                            acc += n; n++; pp[2] = acc;
                        }
                      } while (t29 < 1); }
                    for (int c = 1; c < n; c++)
                    {
                        acc += b[1];
                    }
                }
            }
        }
    }
    { int t32 = 0;
      while (t32 < 1) { t32++;
        {
            acc += n; n++; acc += pp[1];
            c = c + 1;
            c = c + 2;
            { int t33 = 0;
              do { t33++;
                {
                    long d = 1;
                    for (enum { Q35 = 1 } e = Q35; e < 6; e++)
                    {
                        int *c = &g[2];
                    }
                    for (int i37 = 0; i37 < n; i37++)
                    {
                        acc += d; d++;
                        struct T38 { int q; } b = { 1 };
                    }
                    { int t39 = 0;
                      while (t39 < 1) { t39++;
                        {
                            volatile int d = 3;
                            acc += inl(2);
                        }
                      } }
                }
              } while (t33 < 1); }
        }
      } }
    { int t41 = 0;
      while (t41 < 2) { t41++;
        {
            c = c + 3; acc += *b;
        }
      } }
Lend:
    return acc;
}
int main(void)
{
    int arr[3] = { 1, 2, 3 };
    printf("%d\n", fn0(3, arr));
    return 0;
}
