/* A member of a struct result in an inline function: the struct needs a
 * place in the frame of the function that makes the call (BUG-401). */
#include <stdio.h>
#include <stdint.h>
struct B { int16_t m; int16_t a[8]; };
struct P { int16_t x, y; };
static int16_t g = 100;
static struct B f(int16_t x) { struct B b; int16_t i; for (i = 0; i < 8; i++) b.a[i] = x + i; b.m = x; return b; }
static struct P pt(int16_t x) { struct P p; p.x = x; p.y = -x; return p; }
static struct B *fp(int16_t x) { static struct B s; s = f(x); return &s; }
static int16_t take(struct B b, int16_t k) { return b.m + b.a[k]; }
static inline int16_t r1(int16_t x) { return f(x).m; }
static inline int16_t r2(int16_t x) { return (f)(x).a[3]; }
static inline int16_t r3(int16_t x) { return take(f(x), 2); }
static inline int16_t r4(int16_t x) { return fp(x)->a[1]; }
static inline int16_t r5(int16_t x) { int16_t t = f(x).a[2]; return t * t + x; }
static inline void r6(int16_t x) { g += pt(x).y; }
static inline int16_t r7(int16_t x) { if (x > 3) return pt(x).x; return f(x).a[7]; }
static inline int16_t r8(int16_t x) { return (pt(x).x ? f(x).m : pt(x).y) + *f(x).a; }
static inline int16_t r9(int16_t x) { struct B b = f(x); return b.m + b.a[1]; }
static inline struct P q1(int16_t x) { return pt(x + 1); }
static inline int16_t q2(int16_t x) { return q1(x).x + r1(x); }
static inline void q3(int16_t x) { if (pt(x).x) g++; while (pt(x--).x > 2) g += 2; }
int main(void)
{
    int16_t a = 11, b = 22, c = 33;
    printf("%d %d %d %d %d\n", r1(4), r2(5), r3(6), r4(7), r5(8));
    r6(9); q3(6);
    printf("%d %d %d %d %d %d\n", r7(2), r7(5), r8(3), r9(4), q1(5).x, q2(6));
    printf("%d %d %d %d\n", a, b, c, g);
    return 0;
}
