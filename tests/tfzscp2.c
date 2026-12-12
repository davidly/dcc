/* A block local that hides a global array or pointer of another element
 * width: `*(p + 3)`, `p[3]`, `p += n` and `p - q` take the stride of the
 * block local, not the hidden global's. Each shape also runs at function
 * scope under a fresh name, which must print the same hash. */
#include <stdint.h>
#include <stdio.h>

union U0 {
    int8_t m0[2];
    uint32_t m2;
};

static union U0 u1[2] = { { { 3, 4 } }, { { 5, 6 } } };
static uint32_t wtab[4] = { 0x11223344UL, 0x55667788UL, 0x99aabbccUL, 0xddeeff00UL };
static int16_t htab[4] = { 100, -200, 300, -400 };
static uint8_t *bpg;
static int g[8];
static unsigned gk = 3;

static uint32_t step(uint32_t h, int32_t v)
{
    return h * 31u + (uint32_t)v;
}

static uint32_t blk_union(void)
{
    uint32_t h = 0;
    {
        uint16_t *u1 = (uint16_t[4]){ 27700, 0x8000, 0, 5 };

        u1[gk & 3] += 1;
        g[0] = *(u1 + 3);
        g[1] = u1[3];
        h = step(h, g[0]);
        h = step(h, g[1]);
        h = step(h, *(u1 + 1));
        h = step(h, u1[0] + (int32_t)u1[1]);
        h = step(h, (int32_t)(u1 + 3 - u1));
    }
    h = step(h, u1[1].m0[0]);
    return h;
}

static uint32_t fn_union(void)
{
    uint32_t h = 0;
    uint16_t *v1 = (uint16_t[4]){ 27700, 0x8000, 0, 5 };

    v1[gk & 3] += 1;
    g[0] = *(v1 + 3);
    g[1] = v1[3];
    h = step(h, g[0]);
    h = step(h, g[1]);
    h = step(h, *(v1 + 1));
    h = step(h, v1[0] + (int32_t)v1[1]);
    h = step(h, (int32_t)(v1 + 3 - v1));
    h = step(h, u1[1].m0[0]);
    return h;
}

static uint32_t blk_wide(void)
{
    uint32_t h = 0;
    {
        uint8_t *wtab = (uint8_t[8]){ 1, 2, 3, 4, 5, 6, 7, 8 };
        uint8_t *e = wtab + 6;

        h = step(h, *(wtab + 3));
        h = step(h, wtab[5]);
        *(wtab + 2) += 250;
        h = step(h, wtab[2]);
        wtab += 2;
        h = step(h, *wtab + wtab[1]);
        h = step(h, (int32_t)(e - wtab));
        h = step(h, wtab[gk & 3]);
    }
    h = step(h, wtab[1] >> 16);
    return h;
}

static uint32_t fn_wide(void)
{
    uint32_t h = 0;
    uint8_t *wt = (uint8_t[8]){ 1, 2, 3, 4, 5, 6, 7, 8 };
    uint8_t *e = wt + 6;

    h = step(h, *(wt + 3));
    h = step(h, wt[5]);
    *(wt + 2) += 250;
    h = step(h, wt[2]);
    wt += 2;
    h = step(h, *wt + wt[1]);
    h = step(h, (int32_t)(e - wt));
    h = step(h, wt[gk & 3]);
    h = step(h, wtab[1] >> 16);
    return h;
}

static uint32_t blk_half(void)
{
    uint32_t h = 0;
    {
        int32_t *htab = (int32_t[4]){ 70000L, -70000L, 5, 6 };
        int32_t *p = htab + 1;

        htab[gk & 3] += 1;
        h = step(h, *(htab + 3));
        h = step(h, htab[1]);
        h = step(h, *p + p[-1]);
        h = step(h, (int32_t)(p - htab));
        *(htab + 2) -= 70000L;
        h = step(h, htab[2]);
    }
    h = step(h, htab[1] * 1000L);
    return h;
}

static uint32_t fn_half(void)
{
    uint32_t h = 0;
    int32_t *ht = (int32_t[4]){ 70000L, -70000L, 5, 6 };
    int32_t *p = ht + 1;

    ht[gk & 3] += 1;
    h = step(h, *(ht + 3));
    h = step(h, ht[1]);
    h = step(h, *p + p[-1]);
    h = step(h, (int32_t)(p - ht));
    *(ht + 2) -= 70000L;
    h = step(h, ht[2]);
    h = step(h, htab[1] * 1000L);
    return h;
}

static uint32_t blk_pointer(void)
{
    uint32_t h = 0;

    bpg = (uint8_t *)wtab;
    h = step(h, bpg[1]);
    {
        uint16_t bpg[4] = { 1000, 2000, 3000, 4000 };
        uint16_t *q = bpg + 1;

        h = step(h, bpg[2]);
        h = step(h, *(bpg + 3));
        h = step(h, (int32_t)sizeof(bpg));
        h = step(h, *q + q[1]);
        q++;
        h = step(h, (int32_t)(q - bpg));
    }
    h = step(h, bpg[2]);
    return h;
}

int main(void)
{
    uint32_t x;
    uint32_t y;

    x = blk_union();
    y = fn_union();
    printf("union %08lx %08lx same=%d\n", (unsigned long)x, (unsigned long)y, x == y);
    x = blk_wide();
    y = fn_wide();
    printf("wide %08lx %08lx same=%d\n", (unsigned long)x, (unsigned long)y, x == y);
    x = blk_half();
    y = fn_half();
    printf("half %08lx %08lx same=%d\n", (unsigned long)x, (unsigned long)y, x == y);
    printf("pointer %08lx\n", (unsigned long)blk_pointer());
    printf("%d %d\n", g[0], g[1]);
    return 0;
}
