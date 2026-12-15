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
    int d = 1;
    acc += inl(3);
    n = n + 2; acc += *pp;
    for (int i2 = 0; i2 < n; i2++)
    {
        d = d + 3; d = d + 2;
        int (*d)(int) = fnh;
        { int t4 = 0;
          while (t4 < 1) { t4++;
            {
                for (char c = 3; c < n; c++)
                {
                    if (acc & 64) continue;
                    acc += d(2); acc += c;
                    if (acc > 1000000) goto Lend;
                }
                int (*c)(int) = fnh;
                { int t7 = 0;
                  do { t7++;
                    {
                        pp[2] = acc; acc += c(2);
                        acc += pp[1]; acc += d(2);
                    }
                  } while (t7 < 2); }
            }
          } }
        if (acc & 4)
        {
            int (*d)[4] = &garr[1];
            for (long c = 1; c < 6; c++)
            {
                acc += c; c++; pp[2] = acc;
            }
        }
        else
        {
            for (enum { Q10 = 3 } c = Q10; c < n; c++)
            {
                acc += d(3); pp[2] = acc;
                acc += inl(2);
                if (acc & 64) continue;
                if (acc > 1000000) goto Lend;
            }
            for (int i11 = 0; i11 < 2; i11++)
            {
                acc += *pp; acc += pp[1];
                int e[4] = { 1, 2, 3, 4 };
                if (acc & 128) break;
            }
            for (int e = 3; e < 5; e++)
            {
                e = e + 1; pp[2] = acc;
            }
        }
    }
    for (int i14 = 0; i14 < n; i14++)
    {
        int d[n];
        d[0] = 1; d[1] = 2; d[2] = 3;
        acc += n;
        d[2] = acc; pp[2] = acc;
    }
    for (int i16 = 0; i16 < n; i16++)
    {
        acc += d; d++;
        { int t17 = 0;
          do { t17++;
            {
                struct { int q; } a = { 1 };
                switch (n & 1) {
                case 0:
                    {
                        int b[4] = { 1, 2, 3, 4 };
                    }
                    break;
                default:
                    {
                        acc += *pp; acc += a.q;
                        acc += n;
                    }
                }
            }
          } while (t17 < 1); }
        for (int i20 = 0; i20 < n; i20++)
        {
            pp[2] = acc; n = n + 3;
            int d = 1;
        }
        const int d = 2;
    }
Lend:
    return acc;
}
int fn1(int n, int *pp)
{
    int b = 2;
    volatile int d = 1;
    for (int i25 = 0; i25 < 1; i25++)
    {
        acc += pp[1];
    }
    for (enum { Q26 = 1 } b = Q26; b < 5; b++)
    {
        switch (n & 1) {
        case 0:
            {
                if (acc & 64) continue;
                float b = 3.5f;
                if (acc > 1000000) goto Lend;
            }
            break;
        default:
            {
                acc += d; d++; acc += b;
                if (acc > 1000000) goto Lend;
            }
        ,  }
        switch (n & 1) {
        case 0:
            {
                char c = 3;
            }
            break;
        default:
            {
                int (*c)[4] = &garr[1];
            }
        }
        for (char d = 3; d < 6; d++)
        {
            n = n + 2; n = n + 1;
            acc += b;
        }
    }
    acc += d; acc += b; b++;
Lend:
    return acc;
}
int main(void)
{
    int arr[3] = { 1, 2, 3 };
    printf("%d\n", fn0(3, arr));
    return 0;
}
