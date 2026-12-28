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

void f(int k, int j) { if (k) { int32_t la[6]; int32_t *q = la + 1; struct A sa[4]; struct A *sp = sa + 3; struct B b = {7, {{1, 2}, {3, 4}}, {10, 70001L, 70002L, 70003L}}; struct B *pb = &b; struct W wa[5]; char ca[9] = "abcdefgh"; char *cp = ca + 5; float fa[4] = {1.5f, 2.5f, 3.5f, 4.5f}; float *fp = fa + 2; int i; for (i = 0; i < 6; i++) la[i] = i + 70000L; sa[0].l = 1; wa[4].w[2] = 6; (void)q; (void)sp; (void)pb; (void)cp; (void)fp; (void)wa; out(*(k ? q : la)); out((k ? pb->v : la)[1]); out(*((k ? q : la) + 1)); out((k ? sp : sa) - sa); out((k ? pb->arr : sa)[1].l); } }
int main(void) { cnt = 0; f(1, 2); return 0; }
