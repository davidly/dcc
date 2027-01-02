/* Rows of typedefs: typedefs kept over an offsetof, sizeof or cast in a bound,
 * elements behind a compound literal, typedef'd pointers to an array of
 * pointers to pointers, and pointers to arrays of unknown length. */
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

struct s { int8_t a[3]; int8_t b; };
typedef struct { int16_t v; } S;
typedef int16_t T[3];
typedef int32_t (*Q)(int32_t, int8_t);
typedef int16_t (*Fp)(int16_t);
typedef Fp (*V)[];
typedef int16_t *(*R)[2];
typedef int8_t *(*C)[3];
typedef int16_t **B[3];
typedef B *BP;
typedef R (*RP)[];
typedef S *U[];

static int32_t q(int32_t a, int8_t b) { return a * 3 + b; }
static int16_t f1(int16_t x) { return x * 7; }
static int16_t f2(int16_t x) { return x * 14; }

int16_t x = 6, y = 9;
int16_t *xp = &x, *yp = &y;
B b = { &xp, &yp, &xp };
struct { int16_t pad; BP q; } member = { 1, &b };
int16_t *i[2] = { &x, &y };
R ra[2] = { &i, &i };
Fp fa[2] = { f1, f2 };
V va[2] = { &fa, &fa };
S s0 = { 3 }, s1 = { 4 }, s2 = { 5 };
S *u[3] = { &s0, &s1, &s2 };
U *up = &u;
T t3[2] = { { 1, 2, 3 }, { 4, 5, 6 } };
T (*tp)[] = &t3;
R (*rp)[] = &ra;

static void bounds(void)
{
    T v[offsetof(struct s, b)];
    static T w[offsetof(struct s, b)];
    T c[(int16_t)3], z[sizeof(int8_t) * 2];
    Q h[offsetof(struct s, b)], k[(int8_t)2];

    v[1][2] = 6;
    c[2][1] = 8;
    w[2][2] = 7;
    h[1] = q;
    k[1] = q;
    printf("%d %d %d\n", (int)(sizeof v[1] / sizeof(int16_t)), (int)((char *)&v[2] - (char *)v), v[1][2]);
    printf("%d %d %d\n", (int)(sizeof w / sizeof(int16_t)), (int)(sizeof c[1] / sizeof(int16_t)), c[2][1] + w[2][2]);
    printf("%ld %ld %d\n", (long)h[1](5, 2), (long)k[1](6, 1), (int)(sizeof z / sizeof z[0][0]));
}

static void literals(void)
{
    int8_t *t[3];

    t[0] = NULL;
    printf("%d\n", sizeof ((int8_t **[2]){ t, t })[1][0] == sizeof(int8_t *));
    printf("%d\n", sizeof ((C[2]){ &t, &t })[1][0][0] == sizeof(int8_t *));
}

static int16_t unknown(R (*p)[], V (*v)[]) { return *(*(*p)[1])[1] * 100 + (*(*v)[1])[1](2); }
static int16_t old_style(p, v) R (*p)[]; RP v; { return *(*(*p)[0])[1] * 10 + *(*(*v)[1])[0]; }

int main(void)
{
    BP v = &b, n;
    static BP sv = &b;
    R (*l)[] = &ra;
    static V (*sl)[] = &va;

    bounds();
    literals();
    n = &b;
    printf("%d %d %d %d\n", **(*v)[1], ***v[0], **(*sv)[1], **(*n)[2]);
    printf("%d %d\n", **(*member.q)[1], (int)(sizeof *v / sizeof(char *)));
    printf("%d %d\n", unknown(&ra, &va), old_style(&ra, &ra));
    printf("%d %d\n", *(*(*l)[1])[1], (*(*sl)[1])[0](3));
    printf("%d %d %d %d\n", (*up)[2]->v, (*tp)[1][2], *(*(*rp)[1])[1], (int)(sizeof (*tp)[1] / sizeof(int16_t)));
    return 0;
}
