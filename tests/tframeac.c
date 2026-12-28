/* Direct frame accesses: members, bit-fields and arrays of block locals. */
#include <stdint.h>
#include <stdio.h>

struct bits { unsigned a : 3, b : 5, c : 7, d : 1; int s : 4, t : 6; unsigned w : 16; _Bool f : 1; };
struct mix { uint8_t c; int8_t sc; int16_t i; int32_t l; float f; uint8_t arr[3]; };
static int k = 1;
static uint8_t byte_of(uint16_t v) { return (uint8_t)v; }

static void bit_fields(int n)
{
    struct bits x = {0};
    int i;
    x.a = 5; x.b = 21; x.c = 99; x.d = 1; x.s = -3; x.t = 31; x.w = 0xbeef; x.f = 7;
    printf("%u %u %u %u %d %d %u %d\n", x.a, x.b, x.c, x.d, x.s, x.t, x.w, x.f);
    x.a = n; x.b = n * 3; x.c = n + 100; x.d = n; x.s = n; x.t = -n; x.w = n; x.f = 0;
    printf("%u %u %u %u %d %d %u %d\n", x.a, x.b, x.c, x.d, x.s, x.t, x.w, x.f);
    for (i = 0; i < 20; i++) { x.a += 3; x.b ^= i; x.c -= 5; x.s++; x.t |= i; x.d = !x.d; }
    printf("%u %u %u %u %d %d\n", x.a, x.b, x.c, x.d, x.s, x.t);
    if (x.b == 21 || x.s < 0) printf("neg %d\n", x.s);
}
static void members(int n)
{
    struct mix m, *p = &m;
    m.c = 200; m.sc = -7; m.i = n; m.l = 70000L; m.f = 1.5f; m.arr[0] = 1; m.arr[2] = 255; m.arr[1] = n;
    m.c ^= 1; m.sc ^= 3; m.i |= 0x100; m.i ^= 0x55ff; m.l += m.c; m.arr[k] ^= 0xff; p->arr[2]++;
    printf("%u %d %d %ld %d %u %u %u\n", m.c, m.sc, m.i, (long)m.l, (int)(m.f * 2), m.arr[0], m.arr[1], m.arr[2]);
    if (m.c == 201 && m.sc < 0 && m.arr[0] != 2) printf("bytes\n");
    { uint8_t local[2]; local[0] = (uint8_t)(n + 250); local[0] ^= 1; local[1] = local[0]; local[1] |= 0x80;
      printf("%u %u %d\n", local[0], local[1], local[0] == (uint8_t)((n + 250) ^ 1)); }
}
static void high_bytes(uint16_t v, int s)
{
    uint8_t out[4];
    out[0] = v >> 8; out[1] = v; out[2] = (uint16_t)s >> 8; out[3] = byte_of(v) ^ (v >> 8);
    printf("%u %u %u %u %u %d %u\n", out[0], out[1], out[2], out[3], v >> 8, s >> 8, (v | 0xff00) ^ 0xffff);
}
int main(void)
{
    bit_fields(6); bit_fields(-1); members(9); members(-300);
    high_bytes(0x1234, -2); high_bytes(0xfedc, 0x7fff);
    return 0;
}
