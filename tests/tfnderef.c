/* `*` of a function pointer is the function itself, whatever leads to the
 * pointer (BUG-329, BUG-331, BUG-333, BUG-395, BUG-435, BUG-450). */
#include <stdint.h>
#include <stdio.h>

struct P { int16_t x, y; };
typedef int16_t (*F)(int16_t);
typedef struct P (*Make)(int16_t);
typedef int32_t (*Long)(int32_t);
typedef float (*Real)(float);

static int16_t dbl(int16_t a) { return a * 2; }
static int16_t inc(int16_t a) { return a + 1; }
static struct P make(int16_t a) { struct P p; p.x = a; p.y = a * 3; return p; }
static int32_t big(int32_t a) { return a * 100000L; }
static float half(float a) { return a / 2; }

F t[2] = { dbl, inc };
F *row[2] = { t, t };
F *(*deep[2])[2] = { &row, &row };
struct S { F f; F *q; F a[2]; } s = { dbl, t, { inc, dbl } };

static int16_t apply(F f) { return f(6); }
static inline int16_t through(F g) { F l = g; return l(5); }
static inline int16_t second(F *g) { F *l = g; return apply(*l[1]); }
static F choose(int16_t i) { return i ? *t[1] : *t[0]; }

int main(void)
{
    int16_t zero = 0;
    F f = dbl, h;
    F *q = t;
    Make m = make;
    Long l = big;
    Real r = half;
    void *v = t;

    h = *f;
    printf("%d %d %d\n", h == f, *f == dbl, f == **dbl);
    h = &*t[1];
    printf("%d %d %d\n", h(5), (*h)(6), (***h)(7));
    printf("%d %d\n", (*(int16_t (**)(int16_t))v)(5), (*(zero ? &t[0] : &t[1]))(5));
    printf("%d %d %d\n", (*(*&t))(5), (&**dbl)(5), (zero ? *f : *h)(5));
    printf("%d %d\n", (*(&f + zero))(9), (*(*1[deep])[1][0])(4));
    printf("%d %d %d\n", (*s.f)(3), (**s.q)(4), (*s.a[1])(5));
    printf("%d %d\n", (*choose(1))(3), (*choose(zero))(3));
    printf("%d %d\n", (**q)(8), (***&q)(8));
    ++q;
    printf("%d %d %d\n", (**q)(8), (*(0, &f))(9), (0, *f)(1));
    *q = *f;
    s.f = *inc;
    printf("%d %d\n", (*t[1])(20), s.f(20));
    printf("%d %d\n", (*m)(4).y, (**m)(5).x);
    printf("%ld %d\n", (long)(**l)(3), (int)((*r)(9.0f) * 10));
    printf("%d %d\n", through(inc), second(s.a));
    if (*f && !(*f == *h))
        printf("values\n");
    return 0;
}
