#include <stdio.h>
#include <stdint.h>
struct A { int8_t c; int32_t l; }; struct B { int16_t i; struct A arr[2]; int32_t v[4]; };
struct W { int16_t w[5]; };
struct F { unsigned a : 3; unsigned b : 5; int16_t c; };
int8_t ga[8] = {5,6,7,8,9,10,11,12};
int cnt; int32_t acc;
int bump(void) { return ++cnt; }
void out(int32_t v) { printf("%ld\n", (long)v); }
int32_t sum(const int32_t *p, int n) { int32_t s = 0; while (n-- > 0) s += *p++; return s; }
struct W mk(int n) { struct W w; int i; for (i = 0; i < 5; i++) w.w[i] = n + i; return w; }
int16_t wsum(struct W w) { return w.w[0] + w.w[1] + w.w[4]; }
#include <stdbool.h>
bool z = 1;
void f(int k, int j) { int32_t s = 0; for (int16_t z = -3; z < 400; z += 50) { s += z; z ^= 1; } out(s + z); }
int main(void) { cnt = 0; f(1, 2); return 0; }
