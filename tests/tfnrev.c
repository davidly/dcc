/* Functions and pointers to them as the arguments of a call that returns a
 * struct, in a local of an expanded inline function, in an array declared
 * again, and returning a pointer to rows of variable length. */
#include <stdint.h>
#include <stdio.h>

typedef int16_t (*F)(int16_t);
typedef int16_t Fn(int16_t);
struct P { int16_t x, y; };
typedef struct P (*Mk)(int16_t);
typedef struct P MkF(int16_t);

static int16_t dbl(int16_t a) { return a * 2; }
static int16_t inc(int16_t a) { return a + 1; }
static struct P mk(int16_t a) { struct P p; p.x = a; p.y = a * 3; return p; }
static struct P mk2(int16_t a) { struct P p; p.x = a; p.y = a * 5; return p; }

int16_t m[2][3] = { { 1, 2, 3 }, { 4, 5, 6 } };
struct P rows[2][2] = { { { 1, 2 }, { 3, 4 } }, { { 5, 6 }, { 7, 8 } } };
MkF *tab[2] = { mk, mk2 };
int16_t *t[] = { m[0], m[1], m[0] };
extern int16_t *t[];
Fn *w[] = { dbl, inc };
extern Fn *w[];
int16_t (*u[])(int16_t) = { dbl, inc, dbl };
extern int16_t (*u[])(int16_t);

static struct P use();
static struct P pick();

static int16_t (*row(int16_t i))[3] { return m + i; }
static int16_t last(int16_t n, int16_t (*(*p)(int16_t))[n])
{
    int16_t *q = (int16_t *)(*p)(1);

    return q[n - 1];
}

int16_t cube[2][2][3] = { { { 1, 2, 3 }, { 4, 5, 6 } } };
static int16_t (*face(void))[2][3] { return cube; }
static int16_t far(int16_t n, int16_t (*(*p)(void))[2][n])
{
    int16_t *q = (int16_t *)(*p)();

    return q[n + 2];
}

static F held;
static int16_t ap(F f, int16_t v) { return f(v); }
static inline int16_t same(F f, F g) { F l = f; return l == g; }
static inline int16_t call(F *f) { F l = f[1]; return ap(l, 3); }
static inline int16_t star(Fn *f) { Fn *l = f; return ap(*l, 3) + ap(**l, 4) + ap(l, 5); }
static inline int16_t test(F f) { F l = f; return m[!l][l ? 1 : 2] + ap(&*l, (int16_t)sizeof((*l)(3))); }
static inline int16_t cast(F f) { F l = f; return ap(*(F)((intptr_t)l + 0), 9) + m[0][(intptr_t)l - (intptr_t)f + 1]; }
static inline int16_t keep(F f) { F l = f; held = *l; return held(6) + (held = *l, *l, held(1)); }
static inline int16_t second(F *f) { F *l = f; return (*l)(3) + l[1](4) + (**l)(5); }

int main(void)
{
    struct P p;

    p = use(mk, 1); printf("%d %d\n", p.x, p.y);
    p = use(&*mk, 2); printf("%d %d\n", p.x, p.y);
    p = use(**mk, 3); printf("%d %d\n", p.x, p.y);
    p = use(tab[1], 4); printf("%d %d\n", p.x, p.y);
    p = use(*tab[1], 5); printf("%d %d\n", p.x, p.y);
    p = pick(rows[1], 1); printf("%d %d\n", p.x, p.y);
    printf("%d %d %d\n", (int)(sizeof t / sizeof t[0]), (int)(sizeof w / sizeof w[0]),
           (int)(sizeof u / sizeof u[0]));
    printf("%d %d %d %d\n", same(w[0], dbl), same(w[1], dbl), call(w), star(w[1]));
    printf("%d\n", second(w));
    printf("%d %d %d\n", last(3, row), far(3, face), test(dbl) + cast(inc) + keep(inc));
    printf("%d %d %d\n", (*&**w)(6), (**w)(7), (***w)(8));
    return 0;
}

static struct P use(f, a) Mk f; int a; { return (*f)(a); }
static struct P pick(r, i) struct P *r; int i; { return r[i]; }
