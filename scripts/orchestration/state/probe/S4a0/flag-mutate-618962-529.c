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
    int b = 2;
    { int t2 = 0;
      while (t2 < 1) { t2++;
        {
            {
                if (acc & 4)
                {
                    acc += inl(3);
                    acc += n; acc += b;
                    int a = 3;
                }
                int (*b)[4] = &garr[1];
                for (int a = 1; a < 5; a++)
                {
                    n = n + 3;
                    acc += inl(2);
                    long d = 1;
                }
            }
            { int t7 = 0;
              do { t7++;
                {
                    acc += inl(3);
                }
              } while (t7 < 2); }
            for (int *c = &g[2]; c < &g[4]; c++)
            {
                if (acc & 128) break;
            }
            if (acc > 1000000) goto Lend;
        }
      } }
    for (int c = 3; c < 5; c++)
    {
        for (float d = 3.5f; d < 3.0f; d = d + 1.0f)
        {
            acc += *pp;
            if (acc & 64) continue;
        }
    }
    { int t11 = 0;
      do { t11++;
        {
            switch (n & 1) {
            case 0:
                {
                    { int t12 = 0;
                      while (t12 < 1) { t12++;
                        {
                            acc += n;
                            acc += *a;
                            b = b + 1;
                        }
                      } }
                    acc += pp[1];
                    int b = 2;
                }
                break;
            default:
                {
                    acc += n; n++; acc += b; b++;
                    acc += inl(3);
                }
            }
            if (acc & 128) break;
            int (*e)[4] = &garr[1];
        }
      } while (t11 < 1); }
Lend:
    return acc;
}
int fn1(int n, int *pp)
{
    struct { int q; } b = { 1 };
    int (*c)[4] = &garr[1];
    for (int i17 = 0; i17 < 2; i17++)
    {
        acc += (*c)[1];
    }
    acc += (*c)[1]; acc += (*c)[2];
Lend:
    return acc;
}
int main(void)
{
    int arr[3] = { 1, 2, 3 };
    printf("%d\n", fn0(3, arr));
    return 0;
}
