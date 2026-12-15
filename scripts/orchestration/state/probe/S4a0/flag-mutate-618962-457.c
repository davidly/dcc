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
    int (*d)[4] = &garr[1];
    volatile int a = 2;
    acc += inl(3);
    { int t4 = 0;
      do { t4++;
        {
            for (int i5 = 0; i5 < n; i5++)
            {
                switch (n & 1) {
                case 0:
                    {
                        acc += inl(3);
                        if (acc & 128) break;
                    }
                    break;
                default:
                    {
                        acc += inl(1);
                        acc += n; n++;
                        int *a = &g[1];
                    }
                }
            }
        }
      } while (t4 < 2); }
Lend:
    return acc;
}
int fn1(int n, int *pp)
{
    long d = 3;
    for (enum { Q8 = 3 } c = Q8; c < 6; c++)
    {
        { int t9 = 0;
          while (t9 < 2) { t9++;
            {
                int (*d)[4] = &garr[1];
                acc += inl(2);
                acc += n; acc += (*d)[3];
                acc += (*d)[1];
            }
          } }
        char c = 2;
    }
    for (int i12 = 0; i12 < n; i12++)
    {
        n = n + 1;
        int (*a)(int) = fnh;
        for (int i14 = 0; i14 < 3; i14++)
        {
            if (acc & 128) break;
            acc += *pp; acc += a(3);
            int (*d)[4] = &garr[1];
            { int t16 = 0;
              do { t16++;
                {
                    char e = 3;
                }
              } while (t16 < 1); }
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
 = 