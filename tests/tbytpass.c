/* A byte-to-byte cast emits no code, so its H is its source's H. When the
 * cast feeds a word comparison or a long conversion, the byte source must
 * still be zero-extended (typed-scope fuzz seed 3000339): dcc loaded the
 * unsigned char parameter without clearing H, and the comparison and the
 * sum then read that garbage. */
#include <stdio.h>

unsigned long g0, g3;

unsigned long hash(unsigned long a0, long a1, unsigned short a2,
                   unsigned long a3, short a4, unsigned char a5)
{
    unsigned char l5;
    long k1 = a1;
    unsigned long h;
    g0 = a0;
    g3 = a3;
    l5 = a5;
    --k1;
    k1 |= g0;
    l5 = ((unsigned short)(l5));
    a4 = (l5 > ((unsigned char *)&a2)[1]);
    h = 0;
    h = h * 31 + (unsigned long)g0;
    h = h * 31 + (unsigned long)k1;
    h = h * 31 + (unsigned long)a2;
    h = h * 31 + (unsigned long)g3;
    h = h * 31 + (unsigned long)a4;
    h = h * 31 + (unsigned long)l5;
    return h & 0xffffffffUL; /* the same on 64-bit hosts */
}

unsigned long pair(unsigned short a2, unsigned char a5)
{
    unsigned char l5;
    short a4;
    l5 = a5;
    l5 = ((unsigned short)(l5));
    a4 = (l5 > ((unsigned char *)&a2)[1]);
    return (unsigned long)a4 * 1000 + (unsigned long)l5;
}

int main(void)
{
    printf("%lx %lx\n", hash(36UL, 113L, 0, 4294967292UL, 256, 249),
           hash(32767UL, 31L, 96, 4294967272UL, 0, 236));
    printf("%lx %lx\n", hash(11UL, -5L, 1, 4294967267UL, 256, 254),
           hash(20UL, 65535L, 256, 7UL, -14, 0));
    printf("%lu %lu %lu %lu\n", pair(0, 249), pair(96, 236), pair(1, 254),
           pair(0x500, 4));
    return 0;
}
