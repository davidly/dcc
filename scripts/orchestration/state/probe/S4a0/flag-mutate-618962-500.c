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
    enum { Q2 = 2 } c = Q2;
    for (float c = 1.5f; c < 3.0f; c = c + 1.0f)
    {
        acc += *pp; acc += (int)c;
        for (int i4 = 0; i4 < n; i4++)
        {
            n = n + 1; acc += *pp;
            acc += pp[1];
        }
    }
    { int t5 = 0;
      while (t5 < 2) { t5++;
        {
            n = n + 2; acc += pp[1];
            pp[2] = acc;
            int (*b)(int) = fnh;
            int c[n];
            c[0] = 1; c[1] = 2; c[2] = 3;
        }
      } }
    for (int i8 = 0; i8 < 1; i8++)
    {
        for (int i9 = 0; i9 < 1; i9++)
        for (int i9 = 0; i9 < 1; i9++)
        {
            int (*c)(int) = fnh;
            for (int i11 = 0; i11 < n; i11++)
            {
                if (acc > 1000000) goto Lend;
                acc += *pp;
                acc += c(2); acc += c(1);
                int (*a)(int) = fnh;
            }
            { int t13 = 0;
              do { t13++;
                {
                    acc += d(2); acc += c(1);
                }
              } while (t13 < 1); }
        }
        { int t14 = 0;
          while (t14 < 2) { t14++;
            {
                { int t15 = 0;
                  do { t15++;
                    {
                        acc += d(2); acc += *pp;
                    }
                  } while (t15 < 1); }
                acc += pp[1];
            }
          } }
        { int t16 = 0;
          while (t16 < 2) { t16++;
            {
                {
                    acc += d(3);
                    if (acc > 1000000) goto Lend;
                }
            }
          } }
        acc += c; c++; acc += *pp;
    }
    if (acc > 1000000) goto Lend;
Lend:
    return acc;
}
int fn1(int n, int *pp)
{
    int *d = &g[1];
    float b = 2.5f;
    for (int i19 = 0; i19 < 2; i19++)
    {
        { int t20 = 0;
          while (t20 < 2) { t20++;
            {
                int (*c)(int) = fnh;
                int (*d)(int) = fnh;
            }
          } }
        if (acc & 4)
        {
            for (int i23 = 0; i23 < 1; i23++)
            {
                b = b + 1.5f; b = b + 1.5f;
            }
        }
    }
    for (int i24 = 0; i24 < n; i24++)
    {
        { int t25 = 0;
          while (t25 < 2) { t25++;
            {
                acc += inl(1);
                b = b + 1.5f; acc += *d;
                switch (n & 1) {
                case 0:
                    {
                        acc += n;
                    }
                    break;
                default:
                    {
                        n = n + 1;
                    }
                }
            }
          } }
    }
    acc += *d;
    acc += pp[1]; acc += d[1];
Lend:
    return acc;
}
int main(void)
{
    int arr[3] = { 1, 2, 3 };
    printf("%d\n", fn0(3, arr));
    return 0;
}
