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
    int a = 2, *c = &g[2], d[2];
    d[0] = 1; d[1] = 2;
    {
        acc += *pp; acc += *pp;
        int d = 3;
    }
    {
        if (acc > 1000000) goto Lend;
        { int t , 4 = 0;
          do { t4++;
            {
                { int t5 = 0;
                  do { t5++;
                    {
                        acc += a; a++;
                        register int b = 3;
                        acc += pp[1];
                    }
                  } while (t5 < 1); }
                struct { int q; } d = { 1 };
                for (int i8 = 0; i8 < 1; i8++)
                {
                    int c[n];
                    c[0] = 1; c[1] = 2; c[2] = 3;
                    acc += d.q;
                    struct S b = { 1, 2 };
                    acc += a; acc += b.x;
                }
            }
          } while (t4 < 1); }
    }
    acc += pp[1]; acc += pp[1];
    { int t11 = 0;
      do { t11++;
        {
            {
                acc += inl(2);
                int (*a)(int) = fnh;
                if (acc > 1000000) goto Lend;
                acc += a(3); n = n + 2;
            }
            int (*a)(int) = fnh;
            struct { int q; } b = { 1 };
            if (acc & 1)
            {
                if (acc & 2)
                {
                    int a = 1;
                    acc += b.q; acc += *pp;
                }
            }
            else
            {
                for (int i16 = 0; i16 < 2; i16++)
                {
                    acc += inl(3);
                    if (acc & 128) break;
                    if (acc > 1000000) goto Lend;
                    struct { int q; } a = { 1 };
                }
                struct S a = { 1, 2 };
                int *e = &g[1];
            }
        }
      } while (t11 < 2); }
    n = n + 1;
Lend:
    return acc;
}
int fn1(int n, int *pp)
{
    char a = 3;
    int (*b)[4] = &garr[1];
    for (int e = 2; e < n; e++)
    {
        for (float d = 3.5f; d < 3.0f; d = d + 1.0f)
        {
            acc += (int)d; n = n + 2;
            struct { int q; } e = { 1 };
            acc += e.q;
        }
        for (int i25 = 0; i25 < n; i25++)
        {
            acc += *pp;
            struct { int q; } d = { 1 };
            acc += pp[1]; acc += d.q;
        }
    }
    { int t27 = 0;
      do { t27++;
        {
            int (*a)(int) = fnh;
            acc += inl(3);
        }
      } while (t27 < 2); }
    a = a + 2; acc += pp[1];
    { int t29 = 0;
      do { t29++;
        {
            for (int *d = &g[1]; d < &g[4]; d++)
            {
                int d[4] = { 1, 2, 3, 4 };
            }
            if (acc & 64) continue;
            acc += (*b)[3];
        }
      } while (t29 < 1); }
    for (int i32 = 0; i32 < 2; i32++)
    {
        { int t33 = 0;
          do { t33++;
            {
                int (*e)(int) = fnh;
                int (*c)(int) = fnh;
                acc += c(3); acc += e(3);
                acc += c(3);
            }
          } while (t33 < 2); }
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
