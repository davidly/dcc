#include <stdio.h>
struct S { int x; int y; };
union U { int i; char nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_c[4]; };
enum { E1 = 3, E2 = 5 };
int g[8] = { 1, 2, 3, 4, 5, 6, 7, 8 };
int garr[2][4] = { { 1, 2, 3, 4 }, { 5, 6, 7, 8 } };
int acc;
volatile int vsink;
int fnh(int v) { return v + 1; }
static inline int inl(int v) { int s = 0; int j; for (j = 0; j < v; j++) s += j; return s; }

int fn0(int n, int *pp)
{
    float nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_d = 3.5f;
    int (*nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_a)(int) = fnh;
    int (*nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_c)(int) = fnh;
    acc += nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_c(1);
    { int t4 = 0;
      do { t4++;
        {
            for (char nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_d = 1; nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_d < 5; nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_d++)
            {
                acc += inl(2);
            }
            for (int i6 = 0; i6 < 3; i6++)
            {
                for (char nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_a = 2; nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_a < n; nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_a++)
                {
                    pp[2] = acc;
                }
            }
        }
      } while (t4 < 2); }
    switch (n & 1) {
    case 0:
        {
            int (*nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_c)[4] = &garr[1];
        }
        break;
    default:
        {
            if (acc & 2)
            {
                { int t9 = 0;
                  do { t9++;
                    {
                        acc += pp[1];
                    }
                  } while (t9 < 2); }
                { int t10 = 0;
                  while (t10 < 1) { t10++;
                    {
                        acc += (int)nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_d;
                        acc += inl(1);
                        acc += inl(2);
                    }
                  } }
                { int t11 = 0;
                  while (t11 < 1) { t11++;
                    {
                        n = n + 1;
                        if (acc & 64) continue;
                        char nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_d = 3;
                        if (acc > 1000000) goto Lend;
                    }
                  } }
            }
            else
            {
                acc += inl(1);
                int nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_e = 2;
            }
            { int t14 = 0;
              while (t14 < 1) { t14++;
                {
                    float nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_d = 3.5f;
                    acc += nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_a(2);
                    acc += (int)nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_d;
                }
              } }
            int (*nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_d)(int) = fnh;
        }
    }
    { int t17 = 0;
      while (t17 < 2) { t17++;
        {
            if (acc & 128) break;
            { int t18 = 0;
              while (t18 < 2) { t18++;
                {
                    long nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_b = 3;
                    int (*nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_d)[4] = &garr[1];
                    { int t21 = 0;
                      do { t21++;
                        {
                            acc += nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_a(2); acc += nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_a(2);
                            int (*nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_e)[4] = &garr[1];
                            acc += inl(3);
                        }
                      } while (t21 < 2); }
                    switch (n & 1) {
                    case 0:
                        {
                            acc += n; n++;
                        }
                        break;
                    default:
                        {
                            acc += nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_a(2);
                            if (acc > 1000000) goto Lend;
                            int (*nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_a)[4] = &garr[1];
                        }
                    }
                }
              } }
            acc += nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_c(3);
            for (int i24 = 0; i24 < 3; i24++)
            {
                struct { int q; } nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_c = { 1 };
                for (float nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_c = 2.5f; nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_c < 3.0f; nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_c = nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_c + 1.0f)
                {
                    if (acc & 64) continue;
                }
                struct { int q; } nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_b = { 1 };
            }
        }
      } }
Lend:
    return acc;
}
int main(void)
{
    int arr[3] = { 1, 2, 3 };
    printf("%nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_d\n", fn0(3, arr));
    return 0;
}
