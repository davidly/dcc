/*
 * tfisttc.c - a for-init variable that shares its name with a static of the
 * enclosing function or block.
 *
 * The declaration-range rewrite of a block-scope static used to run to the end
 * of the function, so a later for-init variable of the same name (and its
 * nested loops) was rewritten to the static's storage. The for-init variable
 * is its own object: the static keeps its value across the loop.
 */
#include <stdio.h>

static unsigned fst(int k)
{
    static int i = 1;
    unsigned r = 0;

    (void)k;
    for (unsigned short i = 0; i <= 2; i++)
        for (register int x = 0; x < 4; x++) {
            r++;
        }
    return r + i;
}

static unsigned fblk(int k)
{
    unsigned r = 0;

    {
        static int x = 2;
        r += x;
    }
    for (int x = 0; x < 4; x++) {
        r += 2;
        k += x;
    }
    return r + k;
}

static unsigned v1(int k)
{
    unsigned r = 0;

    {
        static int i = 5;
        for (int i = 0; i < k; i++)
            r += (unsigned)i;
        r += (unsigned)i;
        i++;
    }
    return r;
}

static unsigned v2(int k)
{
    unsigned r = 0;

    for (int i = 0; i < k; i++)
        r += (unsigned)i;
    {
        static int i = 7;
        r += (unsigned)i;
        for (int i = 1; i < k; i++)
            r += (unsigned)i;
    }
    return r;
}

static unsigned v3(int k)
{
    unsigned r = 0;
    static int j = 2;

    for (unsigned char j = 0; j < 200; j++)
        r += j;
    for (short j = 0; j < k; j++)
        r += (unsigned)j;
    return r + (unsigned)j++;
}

static unsigned v4(int k)
{
    unsigned r = 0;
    static char c = 3;

    for (int c = 0; c < k; c++) {
        for (long c = 0; c < 2; c++)
            r += (unsigned)c;
        r += (unsigned)c;
    }
    return r + (unsigned)c;
}

int main(void)
{
    printf("%u %u\n", fst(3), fst(3));
    printf("%u %u\n", fblk(3), fblk(5));
    printf("%u %u %u %u\n", v1(3), v2(3), v3(3), v4(3));
    printf("%u %u %u %u\n", v1(3), v2(3), v3(3), v4(3));
    return 0;
}
