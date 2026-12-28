#include <stdio.h>
#include <stdint.h>
struct A { int8_t c; int32_t l; };
int32_t gl[4] = {70001L, 70002L, 70003L, 70004L};
int16_t fb(int16_t x) { return x + 41; }
void out(int32_t v) { printf("%ld\n", (long)v); }
struct A z = {1, 2};
void f(int k) { int32_t s = 0; { int16_t (*z)(int16_t) = fb; s += (*z)(3); } out(s); }
int main(void) { f(1); return 0; }
