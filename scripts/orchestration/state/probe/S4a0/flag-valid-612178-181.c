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
    enum { Q1 = 3 } a = Q1;
    struct { int q; } c = { 1 };
    float d = 3.5f;
    if (acc > 1000000) goto Lend;
    for (float e = 1.5f; e < 3.0f; e = e + 1.0f)
    {
        if (acc > 1000000) goto Lend;
        int (*d)[4] = &garr[1];
        for (int i6 = 0; i6 < n; i6++)
        {
            if (acc & 64) continue;
            int a = 2;
        }
        for (int i8 = 0; i8 < n; i8++)
        {
            n = n + 2;
            acc += n;
        }
    }
    {
        n = n + 3;
    }
    acc += c.q; d = d + 1.5f;
Lend:
    return acc;
}
int fn1(int n, int *pp)
{
    struct { int q; } c = { 1 };
    { int t10 = 0;
      do { t10++;
        {
            acc += c.q; acc += *pp;
            int (*e)[4] = &garr[1];
            for (float a = 2.5f; a < 3.0f; a = a + 1.0f)
            {
                acc += (*e)[3]; acc += (*e)[2];
                register int d = 3;
            }
        }
      } while (t10 < 1); }
    { int t14 = 0;
      do { t14++;
        {
            if (acc & 64) continue;
            if (acc & 64) continue;
            pp[2] = acc; acc += c.q;
        }
      } while (t14 < 1); }
    if (acc & 4)
    {
        { int t15 = 0;
          while (t15 < 1) { t15++;
            {
                for (int i16 = 0; i16 < n; i16++)
                {
                    if (acc & 64) continue;
                    acc += n; acc += n; n++;
                    if (acc > 1000000) goto Lend;
                    int c[4] = { 1, 2, 3, 4 };
                }
                for (int i18 = 0; i18 < n; i18++)
                {
                    volatile int a = 2;
                    acc += c.q;
                    acc += inl(2);
                    int (*e)[4] = &garr[1];
                }
            }
          } }
        if (acc > 1000000) goto Lend;
    }
    for (int i21 = 0; i21 < 2; i21++)
    {
        int c = 2, *a = &g[2], d[2];
        d[0] = 1; d[1] = 2;
        switch (n & 1) {
        case 0:
            {
                int (*e)(int) = fnh;
                { int t24 = 0;
                  while (t24 < 1) { t24++;
                    {
                        int d = 1;
                        acc += e(3); acc += *pp;
                        acc += inl(2);
                        acc += n; n++; acc += c; c++;
                    }
                  } }
                int b = 3;
            }
            break;
        default:
            {
                int d = 3;
                acc += d; acc += d; d++;
                acc += c;
            }
        }
        acc += pp[1]; acc += n; n++;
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
