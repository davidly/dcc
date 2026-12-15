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
    long a = 2;
    volatile int d = 2;
    { int t3 = 0;
      while (t3 < 2) { t3++;
        {
            for (enum { Q4 = 2 } b = Q4; b < 6; b++)
            {
                if (acc & 64) continue;
                acc += b;
                acc += n; n++; pp[2] = acc;
                acc += n;

            int c[4] = { 1, 2, 3, 4 };
            int a[n];
            a[0] = 1; a[1] = 2; a[2] = 3;
            int *e = &g[1];
        }
      } }
    for (int i8 = 0; i8 < n; i8++)
    {
        { int t9 = 0;
          do { t9++;
            {
                if (acc & 4)
                {
                    d = d + 1; acc += *pp;
                    n = n + 2;
                }
            }
          } while (t9 < 2); }
    }
    { int t10 = 0;
      do { t10++;
        {
            int e[4] = { 1, 2, 3, 4 };
        }
      } while (t10 < 1); }
    acc += pp[1]; acc += *pp;
    for (enum { Q12 = 1 } b = Q12; b < 5; b++)
    {
        if (acc > 1000000) goto Lend;
    }
Lend:
    return acc;
}
int fn1(int n, int *pp)
{
    int c = 1, *e = &g[2], a[2];
    a[0] = 1; a[1] = 2;
    int (*a)[4] = &garr[1];
    switch (n & 1) {
    case 0:
        {
            struct { int q; } c = { 1 };
            for (enum { Q16 = 1 } d = Q16; d < n; d++)
            {
                acc += n;
                acc += *pp;
                if (acc & 128) break;
            }
        }
        break;
    default:
        {
            { int t17 = 0;
              while (t17 < 1) { t17++;
                {
                    c = c + 1; acc += pp[1];
                    acc += *e; e[2] = acc;
                }
              } }
            { int t18 = 0;
              while (t18 < 1) { t18++;
                {
                    acc += *e; acc += (*a)[2];
                    if (acc & 2)
                    {
                        float d = 1.5f;
                        acc += c; c++;
                    }
                    else
                    {
                        acc += inl(3);
                    }
                    acc += c; c++; acc += (*a)[1];
                }
              } }
            pp[2] = acc; acc += c;
        }
    }
    { int t20 = 0;
      while (t20 < 1) { t20++;
        {
            int a[4] = { 1, 2, 3, 4 };
        }
      } }
    switch (n & 1) {
    case 0:
        {
            { int t22 = 0;
              while (t22 < 1) { t22++;
                {
                    acc += n; acc += n;
                    if (acc & 128) break;
                    char c = 2;
                    acc += pp[1]; acc += (*a)[1];
                }
              } }
        }
        break;
    default:
        {
            if (acc > 1000000) goto Lend;
            acc += (*a)[3];
            c = c + 2;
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
