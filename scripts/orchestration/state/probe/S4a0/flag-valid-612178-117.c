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
    struct S d = { 1, 2 };
    if (acc & 2)
    {
        for (volatile int a = 2; a < 5; a++)
        {
            acc += pp[1]; acc += d.x;
            pp[2] = acc;
        }
        for (int i3 = 0; i3 < n; i3++)
        {
            d.y = acc; acc += d.x;
            { int t4 = 0;
              while (t4 < 1) { t4++;
                {
                    char a = 2;
                    int (*c)(int) = fnh;
                }
              } }
        }
    }
    for (int i7 = 0; i7 < n; i7++)
    {
        switch (n & 1) {
        case 0:
            {
                { int t8 = 0;
                  while (t8 < 1) { t8++;
                    {
                        int *e = &g[3];
                        d.y = acc; acc += pp[1];
                        acc += e[1]; e[2] = acc;
                        int (*d)[4] = &garr[1];
                    }
                  } }
            }
            break;
        default:
            {
                for (float e = 3.5f; e < 3.0f; e = e + 1.0f)
                {
                    acc += d.x;
                }
                { int t12 = 0;
                  while (t12 < 2) { t12++;
                    {
                        pp[2] = acc;
                    }
                  } }
            }
        }
        long c = 1;
    }
    d.y = acc; acc += d.x;
    { int t14 = 0;
      while (t14 < 2) { t14++;
        {
            if (acc > 1000000) goto Lend;
            { int t15 = 0;
              while (t15 < 2) { t15++;
                {
                    struct { int q; } d = { 1 };
                    char e = 3;
                }
              } }
        }
      } }
Lend:
    return acc;
}
int fn1(int n, int *pp)
{
    int d = 3;
    for (int i19 = 0; i19 < n; i19++)
    {
        { int t20 = 0;
          do { t20++;
            {
                struct { int q; } d = { 1 };
                char c = 3;
                { int t23 = 0;
                  while (t23 < 2) { t23++;
                    {
                        char c = 3;
                    }
                  } }
            }
          } while (t20 < 1); }
        n = n + 2;
    }
    { int t25 = 0;
      while (t25 < 2) { t25++;
        {
            for (int i26 = 0; i26 < 2; i26++)
            {
                pp[2] = acc; acc += d;
                acc += inl(3);
                int (*d)[4] = &garr[1];
                if (acc & 4)
                {
                    static int b = 1;
                }
                else
                {
                    acc += inl(2);
                    int (*b)(int) = fnh;
                }
            }
            { int t30 = 0;
              while (t30 < 2) { t30++;
                {
                    acc += n; n++; acc += *pp;
                    if (acc & 2)
                    {
                        acc += d; d++; acc += n; n++;
                    }
                    else
                    {
                        struct T31 { int q; } a = { 1 };
                        int (*b)(int) = fnh;
                        struct { int q; } d = { 1 };
                    }
                }
              } }
            acc += *pp;
            if (acc & 1)
            {
                acc += *pp; acc += *pp;
            }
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
