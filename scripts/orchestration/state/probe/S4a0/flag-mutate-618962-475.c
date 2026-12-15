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
    float a = 2.5f;
    float b = 2.5f;
    {
        acc += inl(2);
        int (*b)[4] = &garr[1];
        {
            acc += n;
            int a = 2;
            { int t5 = 0;
              do { t5++;
                {
                    acc += a; n = n + 2;
                    pp[2] = acc; acc += n; n++;
                    acc += (*b)[3];
                }
              } while (t5 < 1); }
        }
    }
    acc += n; n++; acc += (int)a;
    for (int i6 = 0; i6 < 1; i6++)
    {
        for (int i7 = 0; i7 < n; i7++)
        {
            int *a = &g[2];
            for (int *c = &g[1]; c < &g[4]; c++)
            {
                acc += n; n++; acc += (int)b;
                enum { Q10 = 1 } c = Q10;
            }
            for (int i11 = 0; i11 < 2; i11++)
            {
                acc += pp[1];
                if (acc > 1000000) goto Lend;
                acc += inl(1);
            }
        }
        float d = 1.5f;
        pp[2] = acc;
        if (acc & 4)
        {
            for (int i13 = 0; i13 < n; i13++)
            {
                if (acc > 1000000) goto Lend;
            }
            struct { int q; } a = { 1 };
        }
    }
    a = a + 1.5f;
Lend:
    return acc;
}
int fn1(int n, int *pp)
{
    struct { int q; } d = { 1 };
    char c = 1;
    for (char a = 2; a < n; a++)
    {
        { int t18 = 0;
          while (t18 < 2) { t18++;
            {
                if (acc & 128) break;
                if (acc & 128) break;
                int (*e)[4] = &garr[1];
                if (acc & 64) continue;
            }
          } }
    }
    acc += *pp;
    for (char d = 1; d < 5; d++)
    {
        acc += inl(2);
        float c = 1.5f;
        if (acc > 1000000) goto Lend;
    }
    if (acc > 1000000) goto Lend;
    c = c + 2;
Lend:
    return acc;
}
int main(void)
{
    int arr[3] = { 1, 2, 3 };
    printf("%d\n", fn0(3, arr));
    return 0;
}
