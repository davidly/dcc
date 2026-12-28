/* A local function pointer hides a function of the same name: calls go through
 * the pointer and have its type, also when the function could be inlined. */
#include <stdio.h>
long ml(int x) { return 100000L + x; }
int mi(int x) { return x + 7; }
signed char mc(int x) { return (char)(x - 9); }
unsigned mu(int x) { return 60000u + x; }
static inline int si(int x) { return x * 3; }
struct P { int a, b, c; };
struct P mp(int x) { struct P r = {x, 2, 3}; return r; }
static void vv(int x) { printf("v%d\n", x); }

int a(int x) { return x; }
long b(int x) { return x * 2L; }
int d(long x) { return (int)(x / 1000); }
float e(int x) { return x / 2.0f; }
int md(int x) { return x + 1; }
typedef struct P (*F)(int);
int f(int n) { struct P x; F f = mp; x = f(n); return x.a + x.c; }
int main(void)
{
    printf("%d\n", f(5));
    int k = 3;
    long r;
    { long (*a)(int) = ml; r = a(k); printf("%ld %ld\n", r, a(k) + 1); }
    { int (*b)(int) = mi; r = b(k); printf("%ld %d\n", r, b(k) + 1); if (b(k) > 5) printf("y\n"); }
    { int (*d)(int) = md; printf("%d\n", d(k)); }
    { unsigned (*a)(int) = mu; r = a(k); printf("%ld %d\n", r, a(k) > 5); }
    { signed char (*a)(int) = mc; r = a(k); printf("%ld %d\n", r, a(k) < 0); }
    { int (*si)(int) = mi; printf("%d\n", si(k)); }
    { void (*a)(int) = vv; a(k); }
    { long (*md)(int) = ml; long (*mi)(int) = ml; { int (*mi)(int) = md == ml ? a : 0; printf("%d %ld\n", mi(k), md(k)); } printf("%ld\n", mi(k)); }
    printf("%d %ld %d %d\n", a(k), b(k), d(5000L), si(k));
    return 0;
}
