/* A function-local anonymous struct whose member bound names a block-local
 * object that shadows a file-scope one: every pass over the function must
 * size the struct from the declaration the block really sees (1 byte here,
 * not the 2-byte file-scope one).  Shapes: plain block, nested block, for-init,
 * switch case, bit-field width, two blocks reusing the name with different
 * sizes, and two functions. */
#include <stdint.h>
#include <stdio.h>

static int16_t gg;

static int plain_block(int k)
{
    int r = k;
    {
        char gg;
        struct { char c[sizeof(gg)]; } t;
        r += (int)sizeof(t);
    }
    return r;
}

static int nested_block(int k)
{
    int r = k;
    {
        char gg;
        {
            struct { char c[sizeof(gg)]; } t;
            r += (int)sizeof(t);
        }
    }
    return r;
}

static int for_init(int k)
{
    int r = k;
    {
        char gg = 1;
        for (struct { char c[sizeof(gg)]; } t = { { 0 } }; t.c[0] < 1; t.c[0]++)
            r += (int)sizeof(t) + gg;
    }
    return r;
}

static int switch_case(int k)
{
    int r = k;
    switch (k) {
    case 5: {
        int32_t gg;
        struct { char c[sizeof(gg)]; } t;
        r += (int)sizeof(t);
        break;
    }
    default:
        break;
    }
    return r;
}

static int bit_width(int k)
{
    int r = k;
    {
        char gg;
        struct { unsigned a : sizeof(gg) * 4; unsigned b : 3; } t;
        t.a = 15;
        r += (int)t.a;
    }
    return r;
}

static int two_sizes(int k)
{
    int r = k;
    {
        char gg;
        struct { char c[sizeof(gg)]; } t;
        r += (int)sizeof(t);
        {
            int32_t gg;
            struct { char c[sizeof(gg)]; } u;
            r += (int)sizeof(u);
        }
    }
    return r;
}

static int first_fn(int k)
{
    int r = k;
    {
        uint32_t gg;
        struct { char c[sizeof(gg)]; } t, *pt = &t;
        r += (int)sizeof(*pt);
    }
    return r;
}

static int second_fn(int k)
{
    int r = k;
    {
        char gg;
        struct { char c[sizeof(gg)]; } t, *pt = &t;
        r += (int)sizeof(*pt);
    }
    return r;
}

int main(void)
{
    (void)gg;
    printf("%d %d %d %d\n", plain_block(5), nested_block(5), for_init(5),
           switch_case(5));
    printf("%d %d %d\n", bit_width(5), two_sizes(5), first_fn(5));
    printf("%d\n", second_fn(5));
    return 0;
}
