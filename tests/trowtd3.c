/* Pointers to arrays of pointers, behind typedefs: in arrays and behind second
 * pointers, in every place of a declaration, as a copy in an inline function,
 * and with a type name in a bound that has rows or parameters of its own. */
#include <stdint.h>
#include <stdio.h>

typedef int16_t (*Fp)(int16_t);
typedef int16_t *P[3];
typedef int16_t **B[3];
typedef B *Q;
typedef B *V[2];
typedef B **W;
typedef int16_t T[3];
typedef Fp F3[3];
typedef struct { int16_t v; } S;
typedef S (*U0)[];
typedef U0 (*U1[2])[];
typedef U1 **U2;

static int16_t f1(int16_t a) { return a + 1; }
static int16_t f2(int16_t a) { return a * 3; }

int16_t x = 5, y = 6, z = 7;
int16_t *px = &x, *py = &y, *pz = &z;
B b[2] = { { &px, &py, &pz }, { &py, &pz, &px } };
P p = { &x, &y, &z }, *pp[2] = { &p, &p };
F3 f3 = { f1, f2, f1 }, *ff[2] = { &f3, &f3 };
T t[2] = { { 1, 2, 3 }, { 4, 5, 6 } };
S s[2] = { { 8 }, { 9 } };
U0 u0[1] = { &s };
U1 u1 = { &u0, &u0 }, *u2[2] = { &u1, &u1 };

Q gq = b;
V gv = { b, &b[1] };
B *bp[2] = { b, &b[1] };
W gw = bp;
U2 gu = u2;
struct { int8_t pad; V v; Q q; } m = { 1, { b, &b[1] }, b };

/* The bounds' own rows and parameters are not those of the declaration. */
typedef int16_t (*D[2 + 0 * sizeof(int8_t (*)[4])])[3];
D gd = { &t[0], &t[1] }, *gp = &gd;
static int16_t row1(T v[2 + 0 * sizeof(int8_t (*)[5])]) { return v[1][2]; }
static int16_t row2(v) T v[2 + 0 * sizeof(Fp)]; { return v[1][1]; }
static int16_t flat(int16_t v[2 + 0 * sizeof(int8_t (*)[9])]) { return v[1]; }

static int16_t old1(v) P *(*v)[]; { return *(*(*v)[1])[2]; }
static int16_t old2(v) P *(*v)[2]; { return *(*(*v)[1])[1]; }
static int16_t old3(v) Q v; { return **v[1][1]; }
static int16_t old4(v) B *v; { return **v[1][2]; }
static int16_t old5(v) W v; { return **(*v[1])[0]; }
static int16_t new1(V v) { return **(*v[1])[1]; }

static inline int16_t copy1(Q v) { Q l = v; return ***l[0] * 10 + **l[1][1]; }
static inline int16_t copy2(Q *v) { Q *l = v; return **(*l)[1][2]; }

static void locals(void)
{
    V v;
    static V sv = { b, &b[1] };
    P *(*l)[2] = &pp, *(*l0)[] = &pp;
    static P *(*sl)[2] = &pp, *(*sl0)[] = &pp;
    F3 *(*fl)[2] = &ff;
    D *dp = &gd;

    v[0] = b;
    v[1] = &b[1];
    printf("%d %d %d\n", **(*v[0])[2], **(*v[1])[1], **(*sv[1])[2]);
    printf("%d %d %d %d\n", *(*(*l)[1])[2], *(*(*l0)[1])[1], *(*(*sl)[1])[2], *(*(*sl0)[1])[0]);
    printf("%d %d\n", (*(*fl)[1])[1](4), (*(*dp)[1])[2]);
}

int main(void)
{
    Q q = b;

    printf("%d %d %d\n", **gq[1][1], **(*gv[1])[2], **(*gw[1])[0]);
    printf("%d %d %d\n", **(*m.v[1])[1], **m.q[1][0], (*(*(*gu[1])[1])[0])[1].v);
    printf("%d %d %d %d\n", (*(*gp)[1])[2], row1(t), row2(t), flat(t[0]));
    printf("%d %d %d %d %d %d\n", old1(&pp), old2(&pp), old3(b), old4(b), old5(bp), new1(gv));
    printf("%d %d\n", copy1(b), copy2(&q));
    printf("%d %d\n", (int)(sizeof(V) / sizeof(char *)), (int)(sizeof *gv[0] / sizeof(char *)));
    locals();
    return 0;
}
