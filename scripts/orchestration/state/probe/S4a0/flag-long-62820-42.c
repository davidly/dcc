#include <stdio.h>
struct S { int x; int y; };
union U { int i; char nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_c[4]; };
enum { E1 = 3, E2 = 5 };
int g[8] = { 1, 2, 3, 4, 5, 6, 7, 8 };
int garr[2][4] = { { 1, 2, 3, 4 }, { 5, 6, 7, 8 } };
int acc;
volatile int vsink;
int fnh(int v) { return v + 1; }
static inline int inl(int v) { int s = 0; int j; for (j = 0; j < v; j++) s += j; return s; }

int fn0(int n, int *pp)
{
    struct { int q; } nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_c = { 1 };
    { int t2 = 0;
      do { t2++;
        {
            acc += nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_c.q;
        }
      } while (t2 < 1); }
    acc += n; n++;
    { int t3 = 0;
      while (t3 < 2) { t3++;
        {
            acc += nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_c.q;
            volatile int nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_b = 2;
            int (*nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_d)(int) = fnh;
            { int t6 = 0;
              do { t6++;
                {
                    enum { Q7 = 1 } nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_e = Q7;
                    for (float nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_d = 3.5f; nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_d < 3.0f; nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_d = nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_d + 1.0f)
                    {
                        acc += inl(2);
                        acc += nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_e; nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_e++; n = n + 3;
                        struct { int q; } nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_e = { 1 };
                    }
                }
              } while (t6 < 1); }
        }
      } }
    { int t10 = 0;
      while (t10 < 2) { t10++;
        {
            if (acc > 1000000) goto Lend;
            { int t11 = 0;
              do { t11++;
                {
                    long nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_d = 3;
                }
              } while (t11 < 1); }
        }
      } }
Lend:
    return acc;
}
int fn1(int n, int *pp)
{
    float nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_d = 1.5f;
    nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_d = nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_d + 1.5f; n = n + 3;
    for (int i14 = 0; i14 < 1; i14++)
    {
        struct { int q; } nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_a = { 1 };
        for (float nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_d = 1.5f; nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_d < 3.0f; nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_d = nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_d + 1.0f)
        {
            enum { Q17 = 2 } nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_d = Q17;
        }
    }
    { int t18 = 0;
      while (t18 < 2) { t18++;
        {
            if (acc & 64) continue;
            if (acc & 4)
            {
                acc += inl(1);
                struct { int q; } nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_c = { 1 };
            }
            else
            {
                if (acc & 64) continue;
                int nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_d = 2;
                for (int i21 = 0; i21 < 1; i21++)
                {
                    acc += pp[1]; pp[2] = acc;
                    int (*nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_e)[4] = &garr[1];
                    acc += *pp;
                    acc += inl(1);
                }
            }
            long nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_c = 2;
            if (acc & 4)
            {
                if (acc > 1000000) goto Lend;
            }
            else
            {
                nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_c = nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_c + 1; acc += pp[1];
                if (acc > 1000000) goto Lend;
                nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_d = nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_d + 1.5f;
            }
        }
      } }
    switch (n & 1) {
    case 0:
        {
            int (*nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_b)(int) = fnh;
            if (acc > 1000000) goto Lend;
        }
        break;
    default:
        {
            int (*nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_a)(int) = fnh;
            if (acc & 2)
            {
                register int nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_d = 1;
            }
            for (int i27 = 0; i27 < 1; i27++)
            {
                switch (n & 1) {
                case 0:
                    {
                        acc += (int)nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_d;
                    }
                    break;
                default:
                    {
                        acc += n; acc += n; n++;
                        nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_d = nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_d + 1.5f; nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_d = nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_d + 1.5f;
                        acc += n;
                    }
                }
                { int t28 = 0;
                  do { t28++;
                    {
                        pp[2] = acc;
                        acc += nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_a(2); acc += *pp;
                    }
                  } while (t28 < 1); }
                for (char nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_a = 1; nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_a < 6; nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_a++)
                {
                    if (acc > 1000000) goto Lend;
                    acc += *pp; acc += (int)nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_d;
                    acc += nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_a;
                }
                struct S nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_d = { 1, 2 };
            }
        }
    }
    acc += n; n++;
Lend:
    return acc;
}
int main(void)
{
    int arr[3] = { 1, 2, 3 };
    printf("%nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn_d\n", fn0(3, arr));
    return 0;
}
