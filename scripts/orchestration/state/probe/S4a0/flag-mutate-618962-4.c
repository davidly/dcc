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
    long a = 3;
    int c = 3;
    int (*b)[4] = &garr[1];
    { int t4 = 0;
      while (t4 < 2) { t4++;
        {
            for (long d = 1; d < 5; d++)
            {
                if (acc & 128) break;
                acc += (*b)[2]; acc += (*b)[1];
                acc += a;
                float a = 2.5f;
            }
            { int t7 = 0;
              do { t7++;
                {
                    acc += pp[1];
                    volatile int c = 3;
                }
              } while (t7 < 2); }
            int *d = &g[2];
        }
      } }
    for (int i10 = 0; i10 < 2; i10++)
    {
        int (*c)(int) = fnh;
        for (int i12 = 0; i12 < n; i12++)
        {
            acc += *pp;
            if (acc > 1000000) goto Lend;
        }
        int (*a)(int) = fnh;
    }
    if (acc & 1)
    {
        if (acc & 1)
        {
            {
                if (acc > 1000000) goto Lend;
                acc += c; c++;
                int (*a)(int) = fnh;
                acc += a(2); c = c + 3;
            }
        }
        else
        {
            int a = 3;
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
