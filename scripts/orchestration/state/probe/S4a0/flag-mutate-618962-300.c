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
    char c = 2;
    { int t2 = 0;
      do { t2++;
        {
            acc += inl(2);
            acc += inl(1);
            for (enum { Q3 = 3 } c = Q3; c < 5; c++)
            {
                acc += inl(1);
            }
        }
      } while (t2 < 1); }
    if (acc & 1)
    {
        volatile int d = 3;
    }
    { int t5 = 0;
      do { t5++;
        {
            int (*c)(int) = fnh;
            int e = 1;
            if (acc > 1000000) goto Lend;
            for (int i8 = 0; i8 < 2; i8++)
            {
                char e = 1;
                acc += inl(2);
                { int t10 = 0;
                  while (t10 < 2) { t10++;
                    {
                        acc += e; e++; acc += c(1);
                        if (acc & 64) continue;
                    }
                  } }
                acc += *pp; e = e + 2;
            }
        }
      } while (t5 < 2); }
    for (long b = 3; b < 5; b++)
    {
        int *b = &g[3];
        float e = 2.5f;
        { int t14 = 0;
          do { t14++;
            {
                float d = 2.5f;
                acc += inl(3);
                acc += c;
                acc += n; acc += *b;
            }
          } while (t14 < 2); }
        { int t16 = 0;
          do { t16++;
            {
                acc += c;
                acc += inl(3);
                acc += c; c++;
            }
          } while (t16 < 2); }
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
