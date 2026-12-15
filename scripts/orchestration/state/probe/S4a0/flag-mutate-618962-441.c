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
    static int d = 1;
    pp[2] = acc; d = d + 1;
    pp[2] = acc; acc += d;
    for (int e = 1; e < n; e++)
    {
        for (long c = 1; c < 6; c++)
        {
            int (*d)[4] = &garr[1];
            int (*a)(int) = fnh;
            acc += a(2);
            int b = 2;
        }
        int *d = &g[3];
        switch (n & 1) {
        case 0:
            {
                if (acc & 128) break;
            }
            break;
        default:
            {
                register int e = 2;
                acc += inl(3);
                if (acc > 1000000) goto Lend;
            }
        }
        if (acc & 2)
        {
            struct { int q; } b = { 1 };
            acc += inl(1);
        }
        else
        {
            float a = 1.5f;
        }
    }
    if (acc & 2)
    {
        acc += b;
    }
Lend:
    return acc;
}
int fn1(int n, int *pp)
{
    int a = 2;
    int (*d)[4] = &garr[1];
    struct { int q; } c = { 1 };
    { int t15 = 0;
      do { t15++;
        {
            for (int i16 = 0; i16 < n; i16++)
            {
                if (acc & 128) break;
                for (volatile int b = 2; b < 5; b++)
                {
                    volatile int c = 1;
                    pp[2] = acc; acc += a;
                    acc += a;
                    acc += (*d)[3]; acc += c;
                }
                volatile int b = 2;
                { int t20 = 0;
                  do { t20++;
                    {
                        struct S e = { 1, 2 };
                        acc += (*d)[2]; acc += c.q;
                    }
                  } while (t20 < 2); }
            }
        }
      } while (t15 < 1); }
    { int t22 = 0;
      while (t22 < 1) { t22++;
        {
            long d = 1;
            for (int i24 = 0; i24 < 1; i24++)
            {
                long c = 1;
                int (*b)[4] = &garr[1];
                int d = 2;
            }
        }
      } }
    if (acc & 1)
    {
        { int t28 = 0;
          do { t28++;
            {
                { int t29 = 0;
                  while (t29 < 1) { t29++;
                    {
                        acc += (*d)[1]; pp[2] = acc;
                        if (acc & 64) continue;
                        acc += c.q; acc += n; n++;
                        pp[2] = acc; acc += (*d)[2];
                    }
                  } }
                int (*a)(int) = fnh;
                for (enum { Q31 = 2 } e = Q31; e < 6; e++)
                {
                    acc += (*d)[3]; acc += *pp;
                    float b = 3.5f;
                }
                if (acc & 128) break;
            }
          } while (t28 < 2); }
        n = n + 1;
    }
    else
    {
        acc += *pp; acc += pp[1];
        if (acc > 1000000) goto Lend;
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
