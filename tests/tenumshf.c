/* A parameter, local, nested-block local, for-init variable or static of a
 * function that is spelled like a file-scope enumeration constant must not hide
 * the constant once the function has ended: file-scope array bounds,
 * initializers, enumerator chains, struct members, sizeof and the case labels
 * of a later function still read it. Inside the functions the object hides it
 * (a const initializer naming it reads the object). */
#include <stdio.h>

enum { n = 3, m = 4, k = 2, q = 5 };

int proto(int n);
int proto2(int m, int k);
int proto3(int q[n], char k);

static int par(int n)
{
    return n + 1;
}

static int loc(void)
{
    int m = 7;

    {
        int k = 9;

        for (int q = 0; q < 2; q++)
            m += q;
        return m + k;
    }
}

static int stat(void)
{
    static int n = 11;

    return n;
}

static int kr(a, n)
    int a;
    int n;
{
    return a + n;
}

static int cinit(int n, unsigned char m)
{
    const int a = n * 2;
    const int b = m + 1;

    return a + b;
}

int proto(int n)
{
    return n * 2;
}

int proto2(int m, int k)
{
    return m - k;
}

int proto3(int q[n], char k)
{
    return q[0] + k;
}

int g[n];
int h = n;
int tbl[n] = {1, 2, 3};
static char buf[q];
enum { e1 = n + 1, e2 = m + k, e3 = q * k };
struct S {
    int a[n];
    char b[m];
};
static struct S s;
static int sz = sizeof(n) == sizeof(int);
static int arr2[e1 + e2];

static int later(int x)
{
    int local[k];
    int r = 0;

    switch (x) {
    case n:
        r = 30;
        break;
    case e1:
        r = 40;
        break;
    case m + k:
        r = 60;
        break;
    default:
        r = 1;
    }
    local[0] = n;
    local[1] = m;
    return r + local[0] + local[1] + (int)(sizeof(local) / sizeof(int));
}

static int after_for(void)
{
    int r = 0;

    for (int n = 0; n < 2; n++)
        r += n;
    return r + n + h;
}

int main(void)
{
    int i;
    int r = 0;
    int w[3];

    w[0] = 5;
    for (i = 0; i < n; i++)
        g[i] = tbl[i] + i;
    printf("%d %d %d %d %d\n", par(5), loc(), stat(), kr(10, 20), cinit(2, 3));
    printf("%d %d %d %d\n", proto(4), proto2(9, 1), proto3(w, 1), h);
    printf("%d %d %d %d %d %d\n", g[0], g[1], g[2], (int)(sizeof(g) / sizeof(int)),
           (int)sizeof(buf), (int)(sizeof(s.a) / sizeof(int)) + (int)sizeof(s.b));
    printf("%d %d %d %d %d\n", e1, e2, e3, sz, (int)(sizeof(arr2) / sizeof(int)));
    printf("%d %d %d %d %d\n", later(3), later(4), later(6), later(9), after_for());
    for (i = 0; i < k; i++)
        r += s.a[i] + s.b[i];
    printf("%d\n", r);
    return 0;
}
