#include <stdio.h>
#include <stdint.h>
struct A { int8_t c; int32_t l; };
int8_t ga[8] = {5,6,7,8,9,10,11,12};
void out(int32_t v) { printf("%ld\n", (long)v); }

void f(int k, int j) { int32_t s = 0; if (k) { int a[2] = {40, 50}; int32_t e = 9; enum { c = 3 }; struct { struct { int y; } in; int c; } q; q.c = 4; s = q.c + c; out(s + a[1] + e); } }
int main(void) { f(1, 2); return 0; }
