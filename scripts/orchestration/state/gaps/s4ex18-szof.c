#include <stdio.h>
#include <stdint.h>
struct A { int8_t c; int32_t l; };
int32_t gl[4] = {70001L, 70002L, 70003L, 70004L};
int16_t fb(int16_t x) { return x + 41; }
void out(int32_t v) { printf("%ld\n", (long)v); }
int16_t z = 7;
void f(int k) { for (int32_t z = -70000L; z < 1; z = 5) out((int16_t)sizeof z); }
int main(void) { f(1); return 0; }
