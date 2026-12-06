/* Regressions from a shape matrix over lvalue shapes, contexts and integer
 * types, each declared in a nested block where lowering cannot yet see the
 * type: unprototyped (K&R) 32-bit arguments read through `**pp`, `s.m` and
 * `*q`; a narrow store through a member name shared by two structs used as a
 * value; used prefix ++/-- of a narrow element; `&1[a]`; `*(q += n)` as an
 * operand; and used narrow assignments and compound assignments through
 * `**pp`, `*q++`, `*++q`, `*(1+q)` and member-array elements. */

#include <stdint.h>
#include <stdio.h>

struct SA {
    uint8_t m;
    uint8_t arr[3];
};
struct SB {
    int32_t m;
    int16_t arr[3];
};

static uint32_t kr();
static uint32_t kr(x)
uint32_t x;
{
    return x + 1;
}
static uint32_t kr2();
static uint32_t kr2(a, b, c)
uint32_t a;
int b;
uint32_t c;
{
    return a + (uint32_t)b * 3 + c;
}

static uint32_t unprototyped_arguments(void)
{
    uint32_t r;
    {
        uint32_t v = 0x10203040UL;
        uint32_t *p = &v;
        uint32_t **pp = &p;
        struct SB s = { 0x01020304L, { 1, 2, 3 } };
        struct SB *sp = &s;
        uint32_t a[3] = { 0x11111111UL, 0x22222222UL, 0x33333333UL };
        uint32_t *q = a + 1;

        r = kr(**pp);
        r += kr((uint32_t)s.m);
        r += kr((uint32_t)sp->m);
        r += kr(*q);
        r += kr2(**pp, 1, (uint32_t)sp->m);
    }
    return r;
}

static uint32_t shared_member_store(void)
{
    uint32_t r;
    {
        struct SA a = { 1, { 2, 3, 4 } };
        struct SA *ap = &a;
        struct SB b = { 5, { 6, 7, 8 } };
        struct SB *bp = &b;
        uint32_t x;

        x = (ap->m = 0x1ff5);
        r = x;
        x = (ap->arr[1] = 0x1ff5);
        r = r * 31 + x;
        x = (ap->m += 0x1ff5);
        r = r * 31 + x;
        x = (bp->arr[1] = 0x1ff5ff);
        r = r * 31 + (uint32_t)x;
        x = (uint32_t)(bp->m = 0x1ff5ff);
        r = r * 31 + x;
    }
    return r;
}

static uint32_t used_prefix_incdec(void)
{
    uint32_t r;
    {
        uint8_t b[3] = { 0xff, 0x05, 0x00 };
        uint8_t *bp = b;
        int16_t w[3] = { 0x7fff, -1, 0 };
        int16_t *wp = w;
        struct SA s = { 0xff, { 0xff, 1, 2 } };
        struct SA *sp = &s;
        uint32_t x;

        x = ++bp[0];
        r = x;
        x = --bp[2];
        r = r * 31 + x;
        x = ++wp[0];
        r = r * 31 + x;
        x = --wp[1];
        r = r * 31 + x;
        x = ++sp->m;
        r = r * 31 + x;
        x = ++sp->arr[0];
        r = r * 31 + x;
        x = --s.arr[2];
        r = r * 31 + x;
    }
    return r;
}

static uint32_t address_of_reversed_subscript(void)
{
    uint32_t r;
    {
        uint16_t a[4] = { 10, 20, 30, 40 };
        uint16_t *p = &1[a];
        uint32_t x = (&(1[a]) != 0);

        r = *p + x + (uint32_t)(&2[a] - a) + *&3[a];
    }
    return r;
}

static uint32_t step_operand(void)
{
    uint32_t r;
    {
        uint8_t a[5] = { 1, 2, 3, 4, 5 };
        uint8_t *q = a;
        int32_t w[5] = { 10, 20, 30, 40, 50 };
        int32_t *v = w;
        uint32_t x;

        x = *(q += 1);
        r = x;
        *(q += 2) = 9;
        r = r * 31 + a[3];
        (*(q -= 1))++;
        r = r * 31 + a[2];
        x = ++*(q += 1);
        r = r * 31 + x + (uint32_t)(q - a);
        x = (uint32_t)*(v += 2);
        r = r * 31 + x;
        (*(v -= 1))--;
        r = r * 31 + (uint32_t)w[1];
        *(v += 2) += 5;
        r = r * 31 + (uint32_t)w[3] + (uint32_t)(v - w);
    }
    return r;
}

static uint32_t used_narrow_assignment(void)
{
    uint32_t r;
    {
        uint8_t v = 5;
        uint8_t *p = &v;
        uint8_t **pp = &p;
        uint8_t a[4] = { 1, 2, 3, 4 };
        uint8_t *q = a;
        int16_t h[4] = { 1, 2, 3, 4 };
        int16_t *hq = h;
        uint32_t x;

        x = (**pp = 0x1ff5);
        r = x;
        x = (**pp += 0x1ff5);
        r = r * 31 + x;
        x = (*q++ = 0x1ff5);
        r = r * 31 + x;
        x = (*++q = 0x2ff6);
        r = r * 31 + x;
        x = (*(1 + q) += 0x1ff5);
        r = r * 31 + x;
        x = (*--q <<= 3);
        r = r * 31 + x;
        x = (uint32_t)(*++hq = 0x1ff5ff);
        r = r * 31 + x;
        x = (uint32_t)(*(hq + 1) -= 0x1ff5ff);
        r = r * 31 + x;
    }
    return r;
}

int main(void)
{
    printf("%lx\n", (unsigned long)unprototyped_arguments());
    printf("%lx\n", (unsigned long)shared_member_store());
    printf("%lx\n", (unsigned long)used_prefix_incdec());
    printf("%lx\n", (unsigned long)address_of_reversed_subscript());
    printf("%lx\n", (unsigned long)step_operand());
    printf("%lx\n", (unsigned long)used_narrow_assignment());
    return 0;
}
