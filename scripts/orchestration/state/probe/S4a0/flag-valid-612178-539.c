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
    float a = 2.5f;
    float b = 2.5f;
    register int c = 2;
    switch (n & 1) {
    case 0:
        {
            struct { int q; } b = { 1 };
            acc += n; n++;
            for (int i5 = 0; i5 < 3; i5++)
            {
                char e = 2;
                { int t7 = 0;
                  do { t7++;
                    {
                        acc += b.q; acc += e;
                        int (*b)[4] = &garr[1];
                    }
                  } while (t7 < 2); }
            }
        }
        break;
    default:
        {
            int (*e)[4] = &garr[1];
        }
    }
    acc += n; n++;
    for (float c = 3.5f; c < 3.0f; c = c + 1.0f)
    {
        acc += (int)c; acc += (int)a;
        {
            if (acc & 64) continue;
            acc += n; n++; acc += n; n++;
            a = a + 1.5f;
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
