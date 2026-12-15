#include <stdio.h>
struct S { int x; int y; };
union U { int i; char nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_c[4]; };
enum { E1 = 3, E2 = 5 };
int g[8] = { 1, 2, 3, 4, 5, 6, 7, 8 };
int garr[2][4] = { { 1, 2, 3, 4 }, { 5, 6, 7, 8 } };
int acc;
volatile int vsink;
int fnh(int v) { return v + 1; }
static inline int inl(int v) { int s = 0; int j; for (j = 0; j < v; j++) s += j; return s; }

int fn0(int n, int *pp)
{
    register int nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_d = 1;
    const int nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_c = 1;
    { int t3 = 0;
      while (t3 < 2) { t3++;
        {
            const int nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_c = 3;
            acc += nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_c; acc += nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_d; nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_d++;
            for (int i5 = 0; i5 < 2; i5++)
            {
                for (float nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_b = 3.5f; nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_b < 3.0f; nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_b = nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_b + 1.0f)
                {
                    int nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_d[4] = { 1, 2, 3, 4 };
                    static int nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_b = 2;
                    acc += *pp;
                }
                for (int i9 = 0; i9 < 1; i9++)
                {
                    struct { int q; } nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_e = { 1 };
                    struct { int q; } nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_b = { 1 };
                    acc += nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_e.q; pp[2] = acc;
                }
            }
        }
      } }
    switch (n & 1) {
    case 0:
        {
            long nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_e = 2;
        }
        break;
    default:
        {
            for (int i13 = 0; i13 < n; i13++)
            {
                { int t14 = 0;
                  do { t14++;
                    {
                        int nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_d[n];
                        nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_d[0] = 1; nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_d[1] = 2; nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_d[2] = 3;
                        acc += n; n++;
                        int nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_e[4] = { 1, 2, 3, 4 };
                    }
                  } while (t14 < 2); }
                if (acc & 64) continue;
            }
        }
    }
    { int t17 = 0;
      while (t17 < 1) { t17++;
        {
            for (int i18 = 0; i18 < 1; i18++)
            {
                {
                    acc += pp[1];
                    pp[2] = acc; acc += nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_c;
                    acc += pp[1]; acc += nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_d;
                }
                {
                    if (acc > 1000000) goto Lend;
                    acc += n; n++; pp[2] = acc;
                }
                for (int i19 = 0; i19 < 1; i19++)
                {
                    acc += nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_d; acc += *pp;
                    acc += nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_c; acc += nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_d; nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_d++;
                    acc += nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_c; n = n + 1;
                    if (acc & 128) break;
                }
                switch (n & 1) {
                case 0:
                    {
                        if (acc & 128) break;
                        acc += nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_d;
                    }
                    break;
                default:
                    {
                        pp[2] = acc; acc += nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_d;
                    }
                }
            }
            for (long nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_b = 2; nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_b < n; nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_b++)
            {
                acc += n;
            }
            { int t21 = 0;
              do { t21++;
                {
                    acc += inl(2);
                }
              } while (t21 < 2); }
        }
      } }
Lend:
    return acc;
}
int fn1(int n, int *pp)
{
    int nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_b = 1;
    int (*nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_a)(int) = fnh;
    int nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_c = 2;
    for (int i25 = 0; i25 < 2; i25++)
    {
        struct { int q; } nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_b = { 1 };
        int nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_c = 2;
    }
    if (acc & 2)
    {
        struct { int q; } nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_a = { 1 };
        if (acc > 1000000) goto Lend;
        if (acc & 2)
        {
            acc += pp[1];
            int nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_b[4] = { 1, 2, 3, 4 };
            { int t30 = 0;
              while (t30 < 2) { t30++;
                {
                    int (*nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_e)[4] = &garr[1];
                    acc += nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_c; nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_c++;
                }
              } }
        }
    }
    { int t32 = 0;
      do { t32++;
        {
            for (int i33 = 0; i33 < 3; i33++)
            {
                int (*nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_a)[4] = &garr[1];
            }
            for (int i35 = 0; i35 < 2; i35++)
            {
                { int t36 = 0;
                  do { t36++;
                    {
                        pp[2] = acc;
                        acc += inl(3);
                        if (acc & 128) break;
                        int (*nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_c)[4] = &garr[1];
                    }
                  } while (t36 < 1); }
                for (int i38 = 0; i38 < 3; i38++)
                {
                    acc += *pp;
                    if (acc & 128) break;
                    if (acc > 1000000) goto Lend;
                    acc += nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_a(2); acc += nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_b; nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_b++;
                }
                struct { int q; } nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_c = { 1 };
                { int t40 = 0;
                  do { t40++;
                    {
                        if (acc & 64) continue;
                    }
                  } while (t40 < 2); }
            }
        }
      } while (t32 < 1); }
Lend:
    return acc;
}
int main(void)
{
    int arr[3] = { 1, 2, 3 };
    printf("%nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_d\n", fn0(3, arr));
    return 0;
}
