#include <stdio.h>
#include <stdint.h>

struct pair { int16_t a, b; };
long gl;
struct { long l; } ml;
uint8_t a5[4][4];
uint32_t a6[8];

static int16_t hsp_blk(int16_t n, struct pair p) { { uint8_t p = n; p += 4; return p; } }
static int16_t hsp_fun(int16_t n, struct pair q) { uint8_t p = n; (void)q; p += 4; return p; }
static long sub_blk(int x) { { long *p = &gl; gl = 0x10000L; *p -= x; return gl; } }
static long sub_fun(int x) { long *p = &gl; gl = 0x10000L; *p -= x; return gl; }
static unsigned uch_blk(void)
{
    unsigned r = 0;
    for (unsigned char n = 253; n != 2; n++)
        r += (unsigned)n;
    return r;
}
static unsigned uch_fun(void)
{
    unsigned r = 0;
    unsigned char n;
    for (n = 253; n != 2; n++)
        r += (unsigned)n;
    return r;
}
static int mmb_blk(long a, unsigned short b) { { unsigned short kb = b; ml.l = a; return (int)(ml.l %= kb); } }
static int mmb_fun(long a, unsigned short b) { unsigned short kb = b; ml.l = a; return (int)(ml.l %= kb); }
static uint8_t above(uint8_t x, uint8_t i) { return (uint8_t)(x + i); }
static uint32_t mark_blk(void)
{
    for (uint8_t i = 3; i < 6; i++)
        a6[above(a5[3][1], i) & 7] = ((uint32_t)1);
    return 1;
}
static uint32_t mark_fun(void)
{
    uint8_t i;
    for (i = 3; i < 6; i++)
        a6[above(a5[3][1], i) & 7] = ((uint32_t)1);
    return 1;
}
static int cnt_blk(const uint8_t *t, int count)
{
    int open = 0;
    for (int i = 0; i < count; ++i)
        if (!t[i])
            ++open;
    return open;
}
static int cnt_fun(const uint8_t *t, int count)
{
    int open = 0;
    int i;
    for (i = 0; i < count; ++i)
        if (!t[i])
            ++open;
    return open;
}

int main(void)
{
    struct pair q = { 1, 2 };
    uint8_t t[4] = { 0, 1, 0, 0 };
    printf("%d %d\n", hsp_blk(2, q), hsp_fun(2, q));
    printf("%ld %ld\n", sub_blk(-1), sub_fun(-1));
    printf("%u %u\n", uch_blk(), uch_fun());
    printf("%d %d\n", mmb_blk(100000L, 7), mmb_fun(100000L, 7));
    printf("%lu %lu\n", (unsigned long)mark_blk(), (unsigned long)mark_fun());
    printf("%d %d\n", cnt_blk(t, 4), cnt_fun(t, 4));
    return 0;
}
