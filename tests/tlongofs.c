/* A word that uses a known 32-bit constant takes its low half. */
#include <stdint.h>
#include <stdio.h>

uint8_t by[6] = { 1, 2, 3, 200, 5, 6 };
int16_t w[4] = { 1, -2, 3, -4 };

static int f1(void) { uint8_t *p = by; int32_t o = 2; return *(p + o); }
static int f2(void) { uint8_t *p = by; int32_t o = 2; return *(o + p); }
static int f3(void) { uint8_t *p = by + 5; int32_t o = 2; return *(p - o); }
static int f4(void) { int32_t o = 3; return *(by + o); }
static int f5(void) { int16_t *p = w; int32_t o = 3; return *(p + o); }
static int32_t f6(void) { uint8_t *p = by; int32_t o = 2; return *(p + o) + o; }
static void f7(void) { uint8_t *p = by; uint32_t o = 4; *(p + o) = 77; }

int main(void)
{
    printf("%d %d %d %d %d %ld\n", f1(), f2(), f3(), f4(), f5(), (long)f6());
    f7();
    printf("%d\n", by[4]);
    return 0;
}
