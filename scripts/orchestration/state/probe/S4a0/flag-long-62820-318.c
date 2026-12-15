#include <stdio.h>
struct S { int x; int y; };
union U { int i; char nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_c[4]; };
enum { E1 = 3, E2 = 5 };
int g[8] = { 1, 2, 3, 4, 5, 6, 7, 8 };
int garr[2][4] = { { 1, 2, 3, 4 }, { 5, 6, 7, 8 } };
int acc;
volatile int vsink;
int fnh(int v) { return v + 1; }
static inline int inl(int v) { int s = 0; int j; for (j = 0; j < v; j++) s += j; return s; }

int fn0(int n, int *pp)
{
    int (*nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_c)(int) = fnh;
    int nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_b = 3;
    pp[2] = acc; acc += nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_c(1);
    { int t3 = 0;
      while (t3 < 1) { t3++;
        {
            if (acc & 1)
            {
                acc += nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_c(3);
                int nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_b[n];
                nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_b[0] = 1; nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_b[1] = 2; nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_b[2] = 3;
                { int t5 = 0;
                  do { t5++;
                    {
                        acc += pp[1]; acc += n;
                        int (*nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_b)(int) = fnh;
                    }
                  } while (t5 < 2); }
            }
            else
            {
                { int t7 = 0;
                  do { t7++;
                    {
                        struct { int q; } nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_a = { 1 };
                    }
                  } while (t7 < 1); }
                int nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_c = 1;
                struct T10 { int q; } nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_d = { 1 };
            }
            pp[2] = acc;
        }
      } }
    { int t11 = 0;
      do { t11++;
        {
            int (*nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_c)(int) = fnh;
            for (long nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_c = 3; nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_c < n; nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_c++)
            {
                acc += nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_b; nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_b++; acc += pp[1];
                acc += nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_c; acc += *pp;
            }
            { int t14 = 0;
              while (t14 < 1) { t14++;
                {
                    int nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_d = 1;
                }
              } }
        }
      } while (t11 < 1); }
    { int t16 = 0;
      do { t16++;
        {
            { int t17 = 0;
              while (t17 < 1) { t17++;
                {
                    for (char nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_d = 1; nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_d < 5; nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_d++)
                    {
                        if (acc & 128) break;
                        int (*nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_e)(int) = fnh;
                        int (*nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_c)[4] = &garr[1];
                        acc += nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_b;
                    }
                    if (acc & 64) continue;
                    n = n + 2; acc += nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_b;
                    float nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_e = 1.5f;
                }
              } }
            for (int i22 = 0; i22 < n; i22++)
            {
                float nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_a = 2.5f;
                for (int i24 = 0; i24 < n; i24++)
                {
                    nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_a = nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_a + 1.5f; acc += n;
                }
                { int t25 = 0;
                  while (t25 < 1) { t25++;
                    {
                        if (acc > 1000000) goto Lend;
                        nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_a = nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_a + 1.5f; acc += pp[1];
                        if (acc & 128) break;
                    }
                  } }
            }
            { int t26 = 0;
              while (t26 < 1) { t26++;
                {
                    char nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_b = 2;
                }
              } }
        }
      } while (t16 < 1); }
    { int t28 = 0;
      do { t28++;
        {
            for (float nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_a = 1.5f; nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_a < 3.0f; nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_a = nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_a + 1.0f)
            {
                int (*nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_e)[4] = &garr[1];
                pp[2] = acc;
                acc += nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_c(2);
            }
            char nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_d = 1;
            {
                acc += n; n++;
            }
            switch (n & 1) {
            case 0:
                {
                    if (acc & 2)
                    {
                        register int nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_c = 1;
                        volatile int nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_a = 2;
                    }
                    union U nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_a;
                    nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_a.i = 1;
                    if (acc > 1000000) goto Lend;
                }
                break;
            default:
                {
                    for (int i35 = 0; i35 < 1; i35++)
                    {
                        int nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_c = 1;
                        pp[2] = acc; nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_d = nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_d + 3;
                    }
                    { int t37 = 0;
                      while (t37 < 1) { t37++;
                        {
                            if (acc > 1000000) goto Lend;
                            if (acc & 64) continue;
                            int (*nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_e)(int) = fnh;
                            acc += pp[1];
                        }
                      } }
                    union U nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_c;
                    nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_c.i = 2;
                }
            }
        }
      } while (t28 < 2); }
Lend:
    return acc;
}
int fn1(int n, int *pp)
{
    register int nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_c = 2;
    struct { int q; } nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_b = { 1 };
    int (*nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_a)[4] = &garr[1];
    { int t43 = 0;
      do { t43++;
        {
            struct { int q; } nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_e = { 1 };
            for (int i45 = 0; i45 < n; i45++)
            {
                int (*nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_d)(int) = fnh;
                for (int i47 = 0; i47 < n; i47++)
                {
                    int nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_a = 2;
                    if (acc > 1000000) goto Lend;
                    acc += n;
                }
                acc += inl(2);
            }
            if (acc & 64) continue;
        }
      } while (t43 < 2); }
    for (float nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_d = 2.5f; nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_d < 3.0f; nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_d = nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_d + 1.0f)
    {
        {
            if (acc > 1000000) goto Lend;
            acc += nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_c; nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_c++;
        }
        for (int i50 = 0; i50 < n; i50++)
        {
            if (acc & 64) continue;
            n = n + 3;
            register int nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_b = 1;
        }
        acc += nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_b.q; n = n + 1;
    }
Lend:
    return acc;
}
int main(void)
{
    int arr[3] = { 1, 2, 3 };
    printf("%nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_d\n", fn0(3, arr));
    return 0;
}
