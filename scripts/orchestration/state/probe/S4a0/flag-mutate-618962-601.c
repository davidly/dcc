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
    int c = 1;
    int b = 1, *e = &g[2], a[2];
    a[0] = 1; a[1] = 2;
    int (*d)(int) = fnh;
    { int t4 = 0;
      while (t4 < 1) { t4++;
        {
            int b[4] = { 1, 2, 3, 4 };
            int (*c)[4] = &garr[1];
            switch (n & 1) {
            case 0:
                {
                    switch (n & 1) {
                    case 0:
                        {
                            int e = 1;
                            acc += pp[1];
                        }
                        break;
                    default:
                        {
                            struct { int q; } c = { 1 };
                            acc += c.q; acc += a[1];
                        }
                    }
                    {
                        a[2] = acc; acc += e[1];
                    }
                }
                break;
            default:
                {
                    for (long b = 2; b < 6; b++)
                    {
                        float b = 2.5f;
                    }
                    float a = 1.5f;
                }
            }
            acc += d(2); n = n + 2;
        }
      } }
    a[2] = acc;
Lend:
    return acc;
}
int fn1(int n, int *pp)
{
    float c = 3.5f;
    long a = 3;
    int (*b)[4] = &garr[1];
    for (volatile int e = 1; e < 6; e++)
    {
        { int t16 = 0;
          do { t16++;
            {
                acc += inl(3);
            }
          } while (t16 < 2); }
    }
    c = c + 1.5f; acc += (*b)[2];
    { int t17 = 0;
      while (t17 < 2) { t17++;
        {
            for (volatile int b = 1; b < n; b++)
            {
                if (acc > 1000000) goto Lend;
                int d[4] = { 1, 2, 3, 4 };
            }
            }
            int *a = &g[3];
            acc += a[1];
        }
      } }
    for (int i21 = 0; i21 < 2; i21++)
    {
        struct S d = { 1, 2 };
        for (int i23 = 0; i23 < n; i23++)
        {
            for (int i24 = 0; i24 < n; i24++)
            {
                acc += (*b)[3];
                if (acc & 128) break;
                acc += inl(2);
                acc += (*b)[3];
            }
            { int t25 = 0;
              while (t25 < 1) { t25++;
                {
                    struct { int q; } a = { 1 };
                    const int e = 1;
                    acc += inl(3);
                }
              } }
            int a = 2, *e = &g[2], b[2];
            b[0] = 1; b[1] = 2;
            switch (n & 1) {
            case 0:
                {
                    int (*a)(int) = fnh;
                    char c = 3;
                }
                break;
            default:
                {
                    acc += b[1];
                    a = a + 3; acc += *e;
                }
            }
        }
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
