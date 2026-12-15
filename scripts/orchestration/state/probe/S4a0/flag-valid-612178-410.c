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
    int (*d)[4] = &garr[1];
    int b = 3;
    long c = 1;
    b = b + 2;
    { int t4 = 0;
      while (t4 < 2) { t4++;
        {
            for (int i5 = 0; i5 < n; i5++)
            {
                enum { Q6 = 2 } c = Q6;
                struct { int q; } b = { 1 };
                n = n + 1; acc += *pp;
            }
            for (int i8 = 0; i8 < 2; i8++)
            {
                acc += b; b++; acc += (*d)[1];
                struct { int q; } b = { 1 };
                register int e = 3;
                for (enum { Q11 = 1 } c = Q11; c < 5; c++)
                {
                    struct S a = { 1, 2 };
                    c = c + 2;
                }
            }
        }
      } }
    { int t13 = 0;
      while (t13 < 2) { t13++;
        {
            {
                if (acc & 64) continue;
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
