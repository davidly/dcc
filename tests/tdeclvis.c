/* A declarator's scope starts after its own initializer: an initializer
 * before it in the same declaration still names the outer object. */
#include <stdio.h>
#include <stdint.h>
int16_t w = 300;
long g = 70000L;
int k = 1;
int id(int x) { return x; }
long f1(void) { { int16_t a = k ? w : 1, w = 5; return a + w; } }
long f2(void) { long s = 0; for (int a = w, w = 0; w < 3; w++) s += a; return s; }
long f3(void) { int w = 7; { int a[2] = {w, id(w)}, *p = &w, w = 9; return a[0] + a[1] + *p * 100L + w; } }
long f4(void) { { long a = g, g = 2, b = g; return a + g + b; } }
long f5(void) { long s = 0; for (int a = k ? w : 2, w = 0; w < 2; w++) { int b = w, w = 4; s += a + b * w; } return s; }
struct P { int x, y; } p = {3, 4};
long f6(void) { { struct P a = p, p = {8, 9}; return a.x * 1000L + a.y * 100 + p.x * 10 + p.y; } }
long f7(void) { { int a = sizeof(g), g = 1; return a * 10 + g + (int)sizeof(g); } }
long f8(void) { int s = 0; switch (k) { case 1: { char a = w & 127, w = 'c'; s = a + w; } } return s; }
long f9(void) { { static int a = 4; int b = a, a2 = w, w = b; return a2 + w; } }
int h1(void) { int16_t a[2] = {1, w}, w = 5; return a[1] + w; }
int h2(void) { { int16_t a[2] = {1, w}, w = 5; return a[1] + w; } }
int h3(void) { { int16_t a = w, w = 5; return a + w; } }
int h4(void) { { int16_t a[2] = {1, w}; int16_t w = 5; return a[1] + w; } }
int h5(void) { int16_t a = w, w = 5; return a + w; }
int main(void)
{
    printf("%d %d %d %d %d\n", h1(), h2(), h3(), h4(), h5());
    printf("%ld %ld %ld %ld %ld\n", f1(), f2(), f3(), f4(), f5());
    printf("%ld %ld %ld\n", f6(), f8(), f9());
    return 0;
}
