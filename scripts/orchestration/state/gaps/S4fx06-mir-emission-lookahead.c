#include <stdio.h>
#include <stdint.h>
typedef int32_t T;
typedef uint8_t U;
typedef struct { int16_t m; int32_t n; } R;
void out(int32_t v) { printf("%ld\n", (long)v); }
int32_t gl[4] = {70001L, 70002L, 70003L, 70004L};
int16_t gs[4] = {301, 302, 303, 304};
int16_t fb(int16_t x) { return x + 41; }
int16_t w = 300;
void f(int k)
{
    int32_t s = 0;
    { int16_t i = 0, a[2] = {0, w}, w = 5; i = w; s += i; i = a[1]; s += i; struct { uint8_t a, b; int16_t w; } v = {1, 2, 500}; i = v.w; s += i; i = v.a; s += i; for (i = 0; i < 9; i++) s += i; }
    out(s);
}
int main(void) { f(1); return 0; }
