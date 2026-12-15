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
    int a = 1;
    int c = 3, *b = &g[2], a[2];
    a[0] = 1; a[1] = 2;
    pp[2] = acc; acc += c; c++;
    for (int i4 = 0; i4 < 2; i4++)
    {
        {
            int (*a)(int) = fnh;
            char b = 2;
            { int t7 = 0;
              while (t7 < 2) { t7++;
                {
                    struct { int q; } c = { 1 };
                    char b = 3;
                    if (acc > 1000000) goto Lend;
                }
              } }
            acc += n; n++;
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
