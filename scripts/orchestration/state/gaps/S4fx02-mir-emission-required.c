#include <stdio.h>
#include <stdint.h>
int32_t gl[4] = {70001L, -70002L, 3, 2147483647L};
int16_t gs[8] = {301, 302, 303, 304, 5, 6, 7, 8};
uint8_t gb[8] = {201, 202, 203, 204, 1, 2, 3, 4};
volatile int32_t vl = 65536L;
int32_t gz = 1000000L;
int16_t w = 300;
int32_t fl(int32_t x) { return x ^ 1; }
int16_t fb(int16_t x) { return x + 41; }
void out(int32_t v) { printf("%ld\n", (long)v); }
static uint8_t inl(uint8_t x) { return x + 1; }
int32_t f0(int k, int32_t v)
{
    int32_t s = 0;
    int16_t i0 = 300, w2 = 400; int16_t ar[6] = {0}; register int16_t i = 0, (*b)(int16_t) = fb; int16_t vv[3] = {400, 5, 6}; i = vv[k - 1]; i = b(3); for (i = 0; i < 300; i++) s += i; for (i = 0; i < 4; i++) ar[i] = i * 2; s += ar[3]; s += i;
    return s;
}
static inline int32_t f1(int k, int32_t v)
{
    int32_t s = 0;
    { int16_t i0 = 300, w2 = 400; uint16_t ar[6] = {0}; register uint16_t i = 0, n = w; struct { uint8_t m; int16_t n; } vv = {255, 700}; i = vv.m; s += i; i = vv.n; i = n & 15; for (i = 0; i <= 255; i++) s++; { uint8_t vv = 200; ar[1] = vv + 100; s += ar[1]; } s += i; }
    return s;
}
int32_t f2(int k, int32_t v)
{
    int32_t s = 0;
    int32_t *p = gl; int32_t u = v / 3; int16_t n = 0; if (v <= 1L) s += 6; else s -= 7; n = !((v ^ u) > 65535L); s += n; while (-(v >> 1) < -65535L) { n++; u = u / 2 + 1; if (n > 5) break; } s += n;
    return s;
}
int32_t f3(int k, int32_t v)
{
    int32_t s = 0; int16_t x = 0; uint8_t m = 3;
    uint8_t p = 7; for (int8_t i = 1; i < 127; i++) { s += p; p = i + 1; if (gl[i & 3] < 65535L) s += 3; s += m; s += i * 3; m += 2; } s += p;
    return s;
}
static inline int32_t f4(int k, int32_t v)
{
    int32_t s = 0;
    int32_t *p = gl; int32_t u = v / 3; int16_t n = 0; if ((int32_t)k >= -65535L && u <= 256L) s += 4; n = v < -65535L; s += n; if ((v ^ 0) != 1L || -(v >> 1) != -2147483647L) s += 4;
    return s;
}
static inline int32_t f5(int k, int32_t v)
{
    int32_t s = 0;
    int16_t i0 = 300, w2 = 400; uint16_t ar[6] = {0}; uint16_t i = 0, b[2] = {1, w2}; uint8_t vv[4] = {1, 2}; i = vv[1]; i = b[1]; for (i = 0; i < 300; i++) s += i; ar[0] = 0; ar[1] = 255; s += ar[1] + 1; s += ar[0] - 1; s += i;
    return s;
}
int main(void)
{
    out(f0(1, 5L));
    out(f1(1, 5L));
    out(f2(1, 1L));
    out(f2(1, 70000L));
    out(f2(1, 2147483646L));
    out(f2(1, 255L));
    out(f2(1, -65537L));
    out(f2(1, 32767L));
    out(f3(1, 5L));
    out(f4(1, -256L));
    out(f4(1, 256L));
    out(f4(1, 70000L));
    out(f4(1, -65535L));
    out(f4(1, -70000L));
    out(f4(1, 1L));
    out(f5(1, 5L));
    return 0;
}
