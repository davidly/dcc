/* The value of an inlined call has the type of the function (BUG-360). */
#include <stdio.h>
#include <stdint.h>
#include <stdbool.h>
static inline uint8_t u8(int16_t a) { return a; }
static inline int8_t s8(int16_t a) { return a; }
static inline uint8_t u8s(int16_t a, int16_t b) { return a + b; }
static inline bool bo(int16_t a) { return a; }
static inline bool bm(int16_t a) { return a & 0x300; }
static inline uint16_t u16(int8_t a) { return a; }
static inline int16_t s16(uint8_t a) { return a - 1; }
static inline int32_t s32(int16_t a) { return a; }
static inline uint32_t u32(int16_t a) { return a; }
static inline uint8_t nest(int16_t a) { return u8(a + 1) + s8(a); }
static inline int16_t cut(uint16_t a) { return (uint8_t)a; }
static inline float fl(int16_t a) { return a; }
int32_t f1(int16_t x) { return u8(x) + 1; }
int32_t f2(int16_t x) { return s8(x) - 1; }
int32_t f3(int16_t x) { return u8s(x, 200) * 2; }
int32_t f4(int16_t x) { return bo(x) + bm(x) * 10; }
int32_t f5(int16_t x) { return u16((int8_t)x) / 3u; }
int32_t f6(int16_t x) { return s16((uint8_t)x) >> 1; }
int32_t f7(int16_t x) { return s32(x) * 70000L + (int32_t)u32(x); }
int32_t f8(int16_t x) { return nest(x) ? nest(x) + 5 : -7; }
int32_t f9(int16_t x) { return u8(x) == 44 ? cut(x) : (u8(x) < s8(x)); }
int32_t f10(int16_t x) { return (int32_t)(fl(x) / 4.0f); }
int32_t f11(int16_t x) { int16_t s = 0; while (u8(x)) { s += s8(x); x += 51; if (s > 900 || s < -900) break; } return s; }
static int32_t (*const fs[11])(int16_t) = { f1, f2, f3, f4, f5, f6, f7, f8, f9, f10, f11 };
int main(void) {
    static const int16_t v[] = { 0, 1, -1, 127, 128, 255, 256, 300, 768, -300, 32767, -32767 };
    uint8_t i, j;
    for (i = 0; i < 11; ++i) { printf("%d:", i + 1); for (j = 0; j < 12; ++j) printf(" %ld", (long)fs[i](v[j])); printf("\n"); }
    return 0;
}
