/* A variable-length array whose elements are an array type from a typedef:
 * its size, its rows and the objects next to it (BUG-408). */
#include <stdio.h>
#include <string.h>
#include <stdint.h>

typedef char Row[3];
typedef int16_t Mat[2][3];
typedef struct { int16_t a; int16_t b[5]; } Rec;
typedef Rec Recs[2];
typedef int16_t *Ptrs[2];

#define P(x) printf("%ld\n", (long)(x))

extern Row ge[];
extern Mat gm[];

static void fill(int n)
{
    int16_t before = 77;
    Row v[n];
    Mat m[n];
    Recs s[n + 1];
    Ptrs p[n];
    Row w[n][2];
    int16_t after = 88;
    int i;
    Row *q;
    Mat *r;

    memset(v, 1, sizeof v);
    memset(m, 0, sizeof m);
    memset(s, 0, sizeof s);
    memset(w, 2, sizeof w);
    P(sizeof v); P(sizeof v[0]); P(sizeof m); P(sizeof m[0]);
    P(sizeof m[0][1]); P(sizeof s); P(sizeof w); P(sizeof w[0]);
    P(sizeof p == n * sizeof p[0] && sizeof p[0] == 2 * sizeof p[0][0]);
    for (i = 0; i < n; ++i) {
        v[i][2] = i;
        m[i][1][2] = i * 10;
        s[i][1].b[4] = i + 3;
        p[i][1] = m[i][1];
        w[i][1][2] = i + 5;
    }
    for (i = 0; i < n; ++i) {
        P(v[i][2] + v[i][0]); P(m[i][1][2]); P(s[i][1].b[4]);
        P(p[i][1][2]); P(w[i][1][2] + w[i][0][2]);
    }
    q = v;
    ++q;
    P((*q)[2]);
    r = m + 2;
    P((*r)[1][2]);
    P((char *)&v[2] - (char *)v);
    P((char *)(m + 1) - (char *)m);
    P(before); P(after); P(ge[1][2]); P(gm[1][1][0]);
    {
        extern Row ge[];
        extern Mat gm[];

        P(ge[2][0]); P(gm[0][1][2]); P(sizeof ge[0]);
    }
}

static void grow(int n)
{
    int i;

    for (i = 1; i < n; ++i) {
        Mat m[i];

        m[i - 1][1][1] = i;
        P(sizeof m + m[i - 1][1][1]);
    }
}

Row ge[] = { { 1, 2, 3 }, { 4, 5, 6 }, { 7, 8, 9 } };
Mat gm[] = { { { 1, 2, 3 }, { 4, 5, 6 } }, { { 7, 8, 9 }, { 10, 11, 12 } } };

int main(void)
{
    fill(4);
    fill(3);
    grow(4);
    return 0;
}
