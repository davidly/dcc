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
    int b = 3;
    enum { Q2 = 2 } c = Q2;
    if (acc > 1000000) goto Lend;
    for (int i3 = 0; i3 < 2; i3++)
    {
        { int t4 = 0;
          while (t4 < 2) { t4++;
            {
                pp[2] = acc;
                for (int i5 = 0; i5 < 2; i5++)
                {
                    b = b + 1; n = n + 2;
                    int c = 2;
                }
                int e = 3;
            }
          } }
        for (int i8 = 0; i8 < n; i8++)
        {
            for (int i9 = 0; i9 < 2; i9++)
            {
                acc += c; c++;
            }
            acc += b; acc += n;
            int (*c)(int) = fnh;
            for (volatile int b = 2; b < 5; b++)
            {
                if (acc & 128) break;
                if (acc & 128) break;
                int (*c)[4] = &garr[1];
                char b = 1;
            }
        }
        {
            int a = 2;
            volatile int b = 3;
        }
        int (*d)(int) = fnh;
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
