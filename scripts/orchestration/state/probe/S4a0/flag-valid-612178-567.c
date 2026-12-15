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
    char b = 3;
    float a = 3.5f;
    { int t3 = 0;
      while (t3 < 1) { t3++;
        {
            struct { int q; } b = { 1 };
            {
                { int t5 = 0;
                  while (t5 < 2) { t5++;
                    {
                        acc += inl(3);
                    }
                  } }
            }
            acc += (int)a; n = n + 3;
        }
      } }
    {
        { int t6 = 0;
          do { t6++;
            {
                acc += b;
                int (*b)(int) = fnh;
                if (acc & 128) break;
                enum { Q8 = 2 } e = Q8;
            }
          } while (t6 < 2); }
        int (*b)[4] = &garr[1];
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
