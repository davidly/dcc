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
    float b = 1.5f;
    float a = 3.5f;
    for (int i4 = 0; i4 < 1; i4++)
    {
        int d = 2;
    }
    if (acc & 2)
    {
        int (*b)(int) = fnh;
        { int t7 = 0;
          while (t7 < 2) { t7++;
            {
                for (char b = 2; b < 5; b++)
                {
                    acc += n; n++; acc += b;
                    if (acc > 1000000) goto Lend;
                }
                switch (n & 1) {
                case 0:
                    {
                        a = a + 1.5f;
                        acc += b(2);
                        int d[4] = { 1, 2, 3, 4 };
                    }
                    break;
                default:
                    {
                        volatile int a = 1;
                        register int b = 2;
                        if (acc > 1000000) goto Lend;
                    }
                }
                acc += inl(1);
            }
          } }
    }
    else
    {
        if (acc > 1000000) goto Lend;
        switch (n & 1) {
        case 0:
            {
                int (*b)[4] = &garr[1];
                struct { int q; } a = { 1 };
                for (int i14 = 0; i14 < 3; i14++)
                {
                    acc += *pp;
                }
            }
            break;
        default:
            {
                if (acc > 1000000) goto Lend;
                a = a + 1.5f;
                { int t15 = 0;
                  while (t15 < 1) { t15++;
                    {
                        int (*b)[4] = &garr[1];
                        acc += c.x; a = a + 1.5f;
                        pp[2] = acc;
                    }
                  } }
            }
        }
        volatile int b = 2;
    }
    acc += (int)a;
    acc += inl(2);
Lend:
    return acc;
}
int fn1(int n, int *pp)
{
    struct { int q; } a = { 1 };
    struct { int q; } b = { 1 };
    for (int i20 = 0; i20 < 3; i20++)
    {
        static int b = 3;
        b = b + 2;
    }
    { int t22 = 0;
      do { t22++;
        {
            struct { int q; } c = { 1 };
        }
      } while (t22 < 1); }
Lend:
    return acc;
}
int main(void)
{
    int arr[3] = { 1, 2, 3 };
    printf("%d\n", fn0(3, arr));
    return 0;
}
