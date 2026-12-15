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
    float c = 2.5f;
    int d = 3;
    acc += d; d++;
    { int t4 = 0;
      while (t4 < 2) { t4++;
        {
            char e = 1;
        }
      } }
    if (acc & 4)
    {
        { int t6 = 0;
          while (t6 < 2) { t6++;
            {
                {
                    pp[2] = acc;
                    acc += d; d++; d = d + 3;
                    if (acc & 64) continue;
                }
                int (*c)[4] = &garr[1];
                for (volatile int d = 2; d < 5; d++)
                {
                    acc += inl(2);
                    acc += n; n++;
                    pp[2] = acc;
                    int a = 2;
                }
                long a = 1;
            }
          } }
        for (char c = 2; c < 5; c++)
        {
            acc += n; acc += b.q;
            acc += inl(1);
            int a = 3;
            int b = 1;
        }
        c = c + 1.5f;
    }
    { int t14 = 0;
      while (t14 < 2) { t14++;
        {
            switch (n & 1) {
            case 0:
                {
                    int e[n];
                    e[0] = 1; e[1] = 2; e[2] = 3;
                    char a = 2;
                    acc += (int)c; acc += b.q;
                }
                break;
            default:
                {
                    int a = 3;
                    for (int i18 = 0; i18 < 2; i18++)
                    {
                        n = n + 3;
                        if (acc & 64) continue;
                        acc += d;
                    }
                    { int t19 = 0;
                      do { t19++;
                        {
                            if (acc > 1000000) goto Lend;
                            d = d + 2; pp[2] = acc;
                            acc += (int)c; acc += n; n++;
                        }
                      } while (t19 < 1); }
                }
            }
            for (int b = 2; b < 6; b++)
            {
                int b = 2;
                acc += inl(1);
                pp[2] = acc; c = c + 1.5f;
            }
            { int t22 = 0;
              while (t22 < 2) { t22++;
                {
                    struct { int q; } b = { 1 };
                    acc += inl(2);
                }
              } }
        }
      } }
    acc += d;
Lend:
    return acc;
}
int fn1(int n, int *pp)
{
    int (*b)(int) = fnh;
    int (*c)(int) = fnh;
    int *a = &g[3];
    for (int i27 = 0; i27 < 1; i27++)
    {
        acc += n; n++;
    }
    if (acc & 1)
    {
        acc += inl(1);
        struct { int q; } d = { 1 };
    }
    { int t29 = 0;
      while (t29 < 1) { t29++;
        {
            if (acc & 64) continue;
            int a = 2;
            acc += b(1); acc += b(1);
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
