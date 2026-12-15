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
    int (*c)(int) = fnh;
    float d = 2.5f;
    struct { int q; } b = { 1 };
    ;  {
        for (volatile int a = 1; a < n; a++)
        {
            n = n + 3; acc += n;
            volatile int a = 3;
            acc += c(3);
        }
        acc += c(1);
        struct T6 { int q; } c = { 1 };
    }
    { int t7 = 0;
      do { t7++;
        {
            acc += n; n = n + 1;
            struct { int q; } d = { 1 };
            for (int *c = &g[1]; c < &g[4]; c++)
            {
                if (acc > 1000000) goto Lend;
                int (*a)[4] = &garr[1];
                if (acc > 1000000) goto Lend;
            }
        }
      } while (t7 < 2); }
    acc += c(2);
    if (acc & 2)
    {
        if (acc & 4)
        {
            { int t11 = 0;
              do { t11++;
                {
                    acc += n; n++; pp[2] = acc;
                    if (acc > 1000000) goto Lend;
                    acc += c(2);
                }
              } while (t11 < 2); }
            { int t12 = 0;
              while (t12 < 1) { t12++;
                {
                    acc += inl(3);
                    if (acc > 1000000) goto Lend;
                    acc += c(1); acc += c(3);
                    d = d + 1.5f; acc += c(3);
                }
              } }
        }
        else
        {
            { int t13 = 0;
              while (t13 < 1) { t13++;
                {
                    acc += *pp; acc += *pp;
                    float b = 2.5f;
                    acc += c(3); acc += c(2);
                    int *e = &g[3];
                }
              } }
        }
        for (float e = 2.5f; e < 3.0f; e = e + 1.0f)
        {
            int (*d)[4] = &garr[1];
            acc += c(1); n = n + 2;
            if (acc > 1000000) goto Lend;
        }
        for (float c = 1.5f; c < 3.0f; c = c + 1.0f)
        {
            acc += (int)c;
            acc += (int)c; acc += (int)c;
            acc += *pp; acc += n; n++;
            pp[2] = acc; acc += b.q;
        }
    }
    else
    {
        acc += pp[1]; acc += c(2);
        { int t19 = 0;
          while (t19 < 1) { t19++;
            {
                n = n + 3;
                switch (n & 1) {
                case 0:
                    {
                        acc += n; n++; d = d + 1.5f;
                        if (acc & 128) break;
                    }
                    break;
                default:
                    {
                        acc += n; n++; n = n + 1;
                    }
                }
                { int t20 = 0;
                  do { t20++;
                    {
                        pp[2] = acc; acc += c(1);
                        int e = 2;
                        long b = 3;
                    }
                  } while (t20 < 2); }
                volatile int c = 2;
            }
          } }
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
