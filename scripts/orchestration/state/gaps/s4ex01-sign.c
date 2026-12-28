#include <stdio.h>
#include <stdint.h>
struct A { int8_t c; int32_t l; };
int8_t ga[8] = {5,6,7,8,9,10,11,12};
void out(int32_t v) { printf("%ld\n", (long)v); }
int16_t z = 7;
void f(int k, int j) { int32_t s = 0; int n = 0; for (uint16_t z = 65530u; z > 5 && n < 20; z++) { n++; s += z / 2; s += (int32_t)(z >> 1) + (z < 1) + (z == 0) * 5; } out(s); out(n); out(z); }
int main(void) { f(1, 2); return 0; }
