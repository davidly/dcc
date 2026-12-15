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
    char a = 3;
    long c = 1;
    struct S b = { 1, 2 };
    acc += n; n++;
    if (acc > 1000000) goto Lend;
    for (int a = 2; a < 6; a++)
    {
        int (*c)(int) = fnh;
        for (volatile int a = 1; a < 5; a++)
        {
            b.y = acc;
            n = n + 3; pp[2] = acc;
            acc += pp[1]; a = a + 1;
        }
        for (int i7 = 0; i7 < n; i7++)
        {
            a = a + 1;
            acc += pp[1]; acc += b.x;
            acc += inl(3);
            int b[4] = { 1, 2, 3, 4 };
        }
    }
    for (int i9 = 0; i9 < 1; i9++)
    {
        if (acc & 128) break;
    }
    if (acc & 4)
    {
        if (acc > 1000000) goto Lend;
    }
Lend:
    return acc;
}
int fn1(int n, int *pp)
{

    acc += a.q;
    acc += a.q;
    acc += n; n = n + 1;
    for (int i11 = 0; i11 < 1; i11++)
    {
        {
            acc += a.q; acc += n;
            int e = 3, *d = &g[2], c[2];
            c[0] = 1; c[1] = 2;
            struct { int q; } b = { 1 };
        }
        if (acc > 1000000) goto Lend;
        { int t14 = 0;
          while (t14 < 1) { t14++;
            {
                { int t15 = 0;
                  while (t15 < 2) { t15++;
                    {
                        float a = 1.5f;
                        enum { Q17 = 1 } e = Q17;
                        n = n + 1; acc += *pp;
                    }
                  } }
                for (float c = 1.5f; c < 3.0f; c = c + 1.0f)
                {
                    acc += a.q; acc += n;
                    acc += n; n++; acc += (int)c;
                    acc += a.q;
                    n = n + 3; c = c + 1.5f;
                }
                for (int i19 = 0; i19 < 3; i19++)
                {
                    int (*d)[4] = &garr[1];
                }
                int d = 1;
            }
          } }
    }
    acc += n; n++; acc += a.q;
Lend:
    return acc;
}
int main(void)
{
    int arr[3] = { 1, 2, 3 };
    printf("%d\n", fn0(3, arr));
    return 0;
}
