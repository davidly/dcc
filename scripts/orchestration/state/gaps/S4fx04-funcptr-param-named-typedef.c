#include <stdio.h>
#include <stdint.h>
typedef int32_t T;
typedef uint8_t U;
typedef struct { int16_t m; int32_t n; } R;
void out(int32_t v) { printf("%ld\n", (long)v); }
int32_t gl[4] = {70001L, 70002L, 70003L, 70004L};
int16_t gs[4] = {301, 302, 303, 304};
int16_t fb(int16_t x) { return x + 41; }
int32_t (*fp)(T T, U U);
T x = 70000L;
static U y = 255;
T g(void) { return x - 1; }
U h(U a) { a++; return a; }
R r = {1, 70000L};
int main(void) { y++; out(x + y); out(g()); out(h(y)); out(r.n); return 0; }
