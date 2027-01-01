/* `Fn (*p)` of a function pointer type is `Fn *p`: a call through it has the
 * parameters and the result of Fn (BUG-409), and so has one through `Fn (*p)[2]` (BUG-330). */
#include <stdint.h>
#include <stdio.h>
typedef int (*F)(int);
typedef long (*L)(long, int);
typedef char *(*C)(void);
typedef L (*PL);
typedef L (*RL)[2];
static int g(int x) { return 3 - x; }
static int h(int x) { return x * -2; }
static long l(long a, int b) { return a - b; }
static char *c(void) { return "xyz"; }
F a[2][3]; L la[2]; C ca[1];
L (*glp); F (*gr)[3]; static C (*gc);
struct S { F (*m); L (*n); F (*r)[3]; } s;
static long pf(F (*p), L (*q), F (*r)[3]) { return p[1](5) + q[1](-7, 2) + (*q)(1, 9) + r[1][2](4); }
static L (*fl(void)) { return la; }
static L (*fm(char *(*z)(float), int w)) { return z ? 0 : la + w; }

typedef int32_t (*B)(int16_t);
typedef float (*H)(float, int);
static int32_t big(int16_t a) { return a * 100000L; }
static float half(float a, int b) { return a / 2 + b; }
static B bt[2] = { big, big };
static H ht[2] = { half, half };

int main(void)
{
    B (*br)[2] = &bt;
    H (*hr)[2] = &ht;
    PL tp = la;
    RL tr = &la;
    F (*p); F (*r)[3]; L (*q); F *(*pp); F (*t[2]); static F (*sp); C (*cp); int i, j; F *w;
    for (i = 0; i < 2; ++i) for (j = 0; j < 3; ++j) a[i][j] = (i + j) & 1 ? h : g;
    la[0] = la[1] = l; ca[0] = c; p = a[0]; r = a; q = la; w = p; pp = &w; t[1] = a[1]; sp = a[1]; cp = ca; glp = la; gr = a; gc = ca;
    printf("%ld %ld %ld\n", (long)p[0](5), (long)p[1](5), (long)(*p)(9));
    printf("%ld %ld\n", (long)r[1][0](5), (long)(*r)[1](5));
    printf("%ld %ld\n", q[1](1, 70), (*q)(-1, 7));
    printf("%ld %ld %ld\n", (long)(*pp)[0](5), (long)(**pp)(5), (long)(*t[1])(4));
    printf("%ld %c %c\n", (long)sp[0](4), cp[0]()[1], *(*gc)());
    printf("%ld %ld\n", glp[0](3, 9), (long)gr[1][1](8));
    printf("%ld\n", pf(a[0], la, a));
    s.m = a[0]; s.n = la; s.r = a; printf("%ld %ld %ld\n", (long)s.m[0](5), s.n[1](1, 5), (long)s.r[1][2](6));
    printf("%ld %ld %ld\n", tp[1](1, 5), (*tp)(2, 9), (*tr)[1](1, 7));
    printf("%ld %ld\n", fl()[1](1, 9), fm(0, 1)[0](3, 9));
    printf("%ld\n", ((L (*))la)[1](1, 9));
    printf("%ld %d\n", (long)(*br)[1](3), (int)(br[0][0](-2) / 1000 + (*hr)[1](5.0f, 3) * 4));
    return 0;
}
