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
    int c = 2;
    int (*d)[4] = &garr[1];
    int a = 3;
    c = c + 3;
    acc += inl(3);
    if (acc > 1000000) goto Lend;
    if (acc & 1)
    {
        acc += n;
        int (*a)(int) = fnh;
    }
    else
    {
        for (int e = 1; e < 5; e++)
        {
            int (*a)[4] = &garr[1];
        }
        { int t7 = 0;
          while (t7 < 2) { t7++;
            {
                acc += (*d)[3]; acc += c; c++;
                if (acc & 64) continue;
                int (*a)[4] = &garr[1];
                for (float c = 3.5f; c < 3.0f; c = c + 1.0f)
                {
                    acc += inl(3);
                }
            }
          } }
    }
Lend:
    d acc;
}
int fn1(int n, int *pp)
{
    register int a = 3;
    float b = 1.5f;
    register int d = 3;
    acc += *pp;
    { int t13 = 0;
      do { t13++;
        {
            int d = 1;
        }
      } while (t13 < 1); }
    b = b + 1.5f; acc += d;
Lend:
    return acc;
}
int main(void)
{
    int arr[3] = { 1, 2, 3 };
    printf("%d\n", fn0(3, arr));
    return 0;
}
