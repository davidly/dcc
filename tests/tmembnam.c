/* A member, or a label, spelled like a block local is not that local. */
#include <stdint.h>
#include <stdio.h>

int16_t w = 300, vv[3] = {400, 5, 6};
static void out(int32_t v) { printf("%ld\n", (long)v); }
static int32_t outer_name(void)
{
    int32_t s = 0;
    { int16_t i = 0, a[2] = {0, w}, w = 5; struct { uint8_t a, b; int16_t w; } v = {1, 2, 500};
      i = w; s += i; i = a[1]; s += i; i = v.w; s += i; i = v.a; s += i; for (i = 0; i < 9; i++) s += i; }
    return s;
}
static int32_t inner_name(void)
{
    int32_t s = 0;
    { uint16_t ar[6] = {0}; register uint16_t i = 0; struct { uint8_t m; int16_t n; } vv = {255, 700};
      i = vv.m; s += i; i = vv.n; s += i; for (i = 0; i <= 255; i++) s++;
      { uint8_t vv = 200, m = 9; ar[1] = vv + m; s += ar[1]; } s += i; }
    return s + vv[0];
}
static int32_t later_struct(int k)
{
    int32_t s = 0;
    if (k) { int a[2] = {40, 50}; int32_t e = 9; struct { int8_t e; } q; q.e = 4; s = q.e + e; s += a[1] + e; }
    return s;
}
static int32_t enum_name(int k)
{
    int32_t s = 0;
    if (k) { int a[2] = {40, 50}; int32_t e = 9; enum { c = 3 }; struct { struct { int y; } in; int c; } q;
             q.c = 4; q.in.y = 20; s = q.c + c + q.in.y + a[1] + e; }
    return s;
}
static int forward_label(int n)
{
    int s = 0;
    { int out = 3, i; int a[n]; for (i = 0; i < n; i++) { a[i] = i; s += a[i]; if (s > 7) goto out; } s += out; }
out:
    return s;
}
static int backward_label(int n) { int s = 0; { int back = 3; back: s += back; if (s < n) goto back; } return s; }

int main(void)
{
    out(outer_name()); out(inner_name()); out(later_struct(1)); out(enum_name(1));
    printf("%d %d %d %d\n", forward_label(3), forward_label(9), backward_label(2), backward_label(20));
    return 0;
}
