/* BUG-368, BUG-369: lists of typedefs, a pointer to an array of an array
 * typedef, and a declaration without a type after a list of row pointers. */
#include <stdint.h>
#include <stdio.h>

typedef int16_t row[3];
typedef struct { int16_t x, y; } St;
typedef int8_t brow[3];

typedef int16_t (*Fr)(row *), Num, *Ptr, Four[4];
typedef St *(*Fs)(row *, int), Pt, *Ppt;
typedef int16_t (*Tab[2])(row *), Plain;
typedef row *Rp, Copy;

static int16_t buf[24];
static row *none(int16_t k), (*two)[2], *one, three;
brow (*b2)[2] = (brow (*)[2])buf, *b1 = (brow *)buf;
row *a2 = (row *)(int16_t *)buf, *a3;
#ifdef _DCC_
implicit = 5, second = 6;
#else
int implicit = 5, second = 6; /* native compilers reject the form without a type */
#endif

static int16_t middle(row *r) { return (*r)[1]; }
static St *cast(row *r, int k) { return (St *)*r + k; }

static int off(const void *p) { return (int)((const char *)p - (const char *)buf); }

int main(void)
{
    Fr f = middle;
    Num n = 7;
    Ptr p = buf;
    Four four;
    Fs s = cast;
    Pt pt;
    Ppt pp = &pt;
    Tab t;
    Plain plain = 8;
    Copy c;
    int k = 2, i;

    for (i = 0; i < 24; ++i)
        buf[i] = i;
    t[1] = middle;
    pt.y = 9;
    p += k;
    c[2] = 4;
    four[3] = 3;
    printf("%d %d %d %d %d\n", f((row *)buf), n, *p, four[3], (int)(sizeof four / sizeof n));
    printf("%d %d %d %d %d\n", s((row *)buf, 1)->y, pp->y, t[1]((row *)buf), plain, c[2]);

    two = (row (*)[2])buf;
    one = (row *)buf;
    a3 = one;
    three[2] = 1;
    printf("%d %d %d %d\n", off(two + 1), off(&two[k][1]), two[1][1][2], (int)(sizeof *two / sizeof(int16_t)));
    printf("%d %d %d %d\n", off(b2 + k), off(b1 + k), off(&b2[1][1][2]), (int)sizeof *b2);
    printf("%d %d %d %d\n", off(one + 1), off(a2 + 1), off(a3 + k), (int)(sizeof three / sizeof(int16_t)));
    printf("%d %d %d\n", implicit, second, three[2]);
    return 0;
}
