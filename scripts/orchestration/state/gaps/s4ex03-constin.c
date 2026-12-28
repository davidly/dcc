#include <stdio.h>
#include <stdint.h>
struct A { int8_t c; int32_t l; };
int8_t ga[8] = {5,6,7,8,9,10,11,12};
void out(int32_t v) { printf("%ld\n", (long)v); }
int32_t z[2] = {1, 2};
void f(int k, int j) { int32_t s = 0; int n = 0; for (const int16_t z = 2; n < 4; n++) { s += z * 3; s += ga[z]; } out(s); }
int main(void) { f(1, 2); return 0; }
