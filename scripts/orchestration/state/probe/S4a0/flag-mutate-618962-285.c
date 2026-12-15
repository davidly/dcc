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
    struct S c = { 1, 2 };
    long a = 3;
    { int t3 = 0;
      do { t3++;
        {
            if (acc & 4)
            {
                int b[4] = { 1, 2, 3, 4 };
                for (int i5 = 0; i5 < n; i5++)
                {
                    acc += c.x;
                    acc += *pp;
                    acc += c.x; acc += b[1];
                    pp[2] = acc;
                }
            }
            if (acc & 1)
            {
                int b = 2;
                {
                    acc += b; b++;
                }
                acc += n; n++; acc += a; a++;
            }
            else
            {
                int (*b)(int) = fnh;
                for (long d = 2; d < 5; d++)
                {
                    acc += b(3); acc += a;
                    if (acc & 128) break;
                }
                for (int i9 = 0; i9 < 1; i9++)
                {
                    a = a + 2;
                    if (acc > 1000000) goto Lend;
                    if (acc > 1000000) goto Lend;
                    acc += n;
                }
            }
            int *e = &g[3];
            for (int i11 = 0; i11 < 2; i11++)
            {
                int (*a)(int) = fnh;
                { int t13 = 0;
                  do { t13++;
                    {
                        int d[n];
                        d[0] = 1; d[1] = 2; d[2] = 3;
                        if (acc > 1000000) goto Lend;
                    }
                  } while (t13 < 1); }
                for (long c = 1; c < n; c++)
                {
                    if (acc & 128) break;
                }
                int b = 1;
            }
        }
      } while (t3 < 1); }
    a = a + 3;
    switch (n & 1) {
    case 0:
        {
            acc += inl(3);
            { int t17 = 0;
              while (t17 < 1) { t17++;
                {
                    acc += n; c.y = acc;
                    pp[2] = acc; acc += c.x;
                    {
                        if (acc & 128) break;
                        acc += n;
                        acc += n; pp[2] = acc;
                        float d = 1.5f;
                    }
                }
              } }
        }
        break;
    default:
        {
            acc += n; n++;
            pp[2] = acc; acc += a;
        }
    }
    { int t19 = 0;
      while (t19 < 1) { t19++;
        {
            int b = 2;
            switch (n & 1) {
            case 0:
                {
                    int (*d)[4] = &garr[1];
                }
                break;
            default:
                {
                    for (int i22 = 0; i22 < n; i22++)
                    {
                        acc += a; a++;
                        if (acc & 64) continue;
                        char b = 1;
                    }
                }
            }
            if (acc > 1000000) goto Lend;
            {
                acc += *pp; b = b + 2;
                acc += b;
                for (int i24 = 0; i24 < 1; i24++)
                {
                    acc += inl(2);
                }
                for (char e = 3; e < 5; e++)
                {
                    int b[n];
                    b[0] = 1; b[1] = 2; b[2] = 3;
                    acc += e;
                    if (acc & 64) continue;
                    acc += e; e++; acc += n; n++;
                }
            }
        }
      } }
    { int t27 = 0;
      do { t27++;
        {
            { int t28 = 0;
              do { t28++;
                {
                    int *a = &g[3];
                    for (char c = 3; c < n; c++)
                    {
                        int e = 1;
                    }
                    {
                        acc += *a; acc += a[1];
                    }
                }
              } while (t28 < 1); }
            a = a + 1; acc += n;
            acc += n;
        }
      } while (t27 < 1); }
Lend:
    return acc;
}
int fn1(int n, int *pp)
{
    struct S c = { 1, 2 };
    acc += c.x;
    if (acc & 2)
    {
        { int t33 = 0;
          while (t33 < 2) { t33++;
            {
                int c = 2;
                if (acc & 1)
                {
                    acc += n; acc += c; c++;
                    c = c + 1;
                }
                for (int i35 = 0; i35 < 1; i35++)
                {
                    register int c = 3;
                    c = c + 3;
                }
            }
          } }
    }
    else
    {
        for (int i37 = 0; i37 < 3; i37++)
        {
            if (acc & 128) break;
            { int t38 = 0;
              while (t38 < 1) { t38++;
                {
                    c.y = acc; acc += n; n++;
                    if (acc & 128) break;
                }
              } }
            { int t39 = 0;
              do { t39++;
                {
                    acc += *pp; acc += *pp;
                }
              } while (t39 < 2); }
            int (*a)(int) = fnh;
        }
    }
    if (acc > 1000000) goto Lend;
    for (char e = 3; e < 5; e++)
    {
        int d = 3;
        { int t43 = 0;
          while (t43 < 1) { t43++;
            {
                float e = 1.5f;
                if (acc & 64) continue;
                int (*b)[4] = &garr[1];
            }
          } }
        e = e + 1;
        if (acc & 64) continue;
    }
    { int t46 = 0;
      while (t46 < 2) { t46++;
        {
            for (int *b = &g[2]; b < &g[4]; b++)
            {
                n = n + 3;
                if (acc & 64) continue;
                pp[2] = acc;
                acc += pp[1];
            }
            long c = 1;
            for (int i49 = 0; i49 < 2; i49++)
            {
                n = n + 3;
            }
            if (acc & 1)
            {
                { int t50 = 0;
                  while (t50 < 2) { t50++;
                    {
                        acc += c; c++; n = n + 3;
                        if (acc & 128) break;
                        struct T51 { int q; } e = { 1 };
                    }
                  } }
            }
            else
            {
                volatile int b = 2;
                acc += n; n++;
                acc += n; c = c + 1;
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
