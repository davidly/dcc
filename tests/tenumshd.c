/* Regression test for BUG-191 and BUG-192: a local declared in a nested block
 * or in a for-init, with the name of a file-scope (or outer) enumeration
 * constant, hides the constant. Each function reads the declared object,
 * never the enumerator; a use before the declaration in the same block, and an
 * enumerator declared in a block nearer than a variable, still read the
 * enumerator. A for-init declaration hides a nested-block enumerator that
 * itself hides an outer variable, and a const initializer that names a
 * parameter or local reads it, not a same-spelled file-scope enumerator. */
#include <stdio.h>

enum { n = 6, m = 9, k = 3 };

struct pt {
    int x;
    int y;
};

static unsigned id_of(unsigned v)
{
    return v;
}

static unsigned blk_int(void)
{
    unsigned r = 0;

    {
        int n = 1;

        if (n < 4)
            r = 1;
        r += (unsigned)n;
        n += 2;
        r = r * 10u + (unsigned)(n * n);
    }
    return r;
}

static unsigned blk_uchar(void)
{
    unsigned r = 0;

    {
        unsigned char n = 250;

        n = (unsigned char)(n + 10);
        r = (unsigned)n;
        r += (unsigned)(n < 20);
    }
    return r;
}

static unsigned blk_long(void)
{
    unsigned r = 0;

    {
        long n = 100000L;

        r = (unsigned)(n / 1000L);
        n -= 99990L;
        r += (unsigned)n;
    }
    return r;
}

static unsigned blk_ptr(void)
{
    int v[3];
    unsigned r = 0;

    v[0] = 4;
    v[1] = 5;
    v[2] = 7;
    {
        int *n = v;

        r = (unsigned)(n[1] + *n);
        n++;
        r = r * 10u + (unsigned)*n;
    }
    return r;
}

static unsigned blk_arr(void)
{
    unsigned r = 0;

    {
        int n[3];

        n[0] = 2;
        n[1] = 3;
        n[2] = 8;
        r = (unsigned)(n[0] + n[1] * n[2]);
    }
    return r;
}

static unsigned blk_struct(void)
{
    unsigned r = 0;

    {
        struct pt n;

        n.x = 3;
        n.y = 4;
        r = (unsigned)(n.x * 10 + n.y);
    }
    return r;
}

static unsigned blk_float(void)
{
    unsigned r = 0;

    {
        float n = 2.5f;

        n = n * 2.0f;
        r = (unsigned)n;
        r += (unsigned)(n < 5.5f) * 10u;
    }
    return r;
}

static unsigned blk_typedef(void)
{
    unsigned r = 0;

    {
        typedef int n;
        n v = 7;

        r = (unsigned)v;
    }
    return r;
}

static unsigned blk_static(void)
{
    unsigned r = 0;
    int i;

    for (i = 0; i < 3; i++) {
        static int n = 3;

        n++;
        r = (unsigned)n;
    }
    return r;
}

static unsigned blk_nested(void)
{
    unsigned r = 0;

    {
        int k = 1;

        {
            int n = 2;

            {
                r = (unsigned)(n + k);
            }
        }
    }
    return r + (unsigned)n;
}

static unsigned blk_loops(void)
{
    unsigned r = 0;

    {
        int n = 1;

        while (n < 4)
            r += (unsigned)n++;
        do {
            n--;
            r += 10u;
        } while (n > 1);
        r += (unsigned)(n ? n : 100);
    }
    return r;
}

static unsigned blk_index(void)
{
    int v[4];
    unsigned r = 0;

    v[0] = 1;
    v[1] = 20;
    v[2] = 30;
    v[3] = 40;
    {
        int n = 2;

        r = (unsigned)v[n] + (unsigned)v[n - 1];
        r += (unsigned)*(v + n + 1);
        r += id_of((unsigned)n) + (unsigned)-(-n);
    }
    return r;
}

static unsigned blk_addr(void)
{
    unsigned r = 0;

    {
        int n = 5;
        int *p = &n;

        *p += 3;
        r = (unsigned)n + (unsigned)*&n;
    }
    return r;
}

static unsigned blk_sizeof(void)
{
    unsigned r = 0;

    {
        char n = 1;

        r += (unsigned)(sizeof(n) == sizeof(char));
        r += (unsigned)(sizeof n == 1u) * 2u;
    }
    {
        long n = 1;

        r += (unsigned)(sizeof(n) == sizeof(long)) * 4u;
        r += (unsigned)(sizeof(n) != sizeof(int)) * 8u;
    }
    r += (unsigned)(sizeof(n) == sizeof(int)) * 16u;
    return r;
}

static unsigned before_decl(void)
{
    unsigned r = 0;

    {
        r = (unsigned)n;
        {
            int n = 2;

            r = r * 10u + (unsigned)n;
        }
        r = r * 10u + (unsigned)n;
    }
    return r;
}

static unsigned before_decl_same_block(void)
{
    unsigned r = 0;

    {
        r = (unsigned)n;

        int n = 2;

        r = r * 10u + (unsigned)n;
    }
    return r;
}

static unsigned for_int(void)
{
    unsigned r = 0;

    for (int n = 1; n < 2; n++)
        r++;
    for (unsigned int n = 1; n < 4; ++n)
        r += (unsigned)(n & 15u);
    return r;
}

static unsigned for_uchar(void)
{
    unsigned r = 0;

    for (unsigned char n = 253; n != 2; n++)
        r += (unsigned)n;
    return r;
}

static unsigned for_long(void)
{
    unsigned r = 0;

    for (long n = 100000L; n < 100003L; n++)
        r += (unsigned)(n - 99999L);
    return r;
}

static unsigned for_ptr(void)
{
    int v[3];
    unsigned r = 0;

    v[0] = 1;
    v[1] = 2;
    v[2] = 4;
    for (int *n = v; n < v + 3; n++)
        r += (unsigned)*n;
    return r;
}

static unsigned for_struct(void)
{
    unsigned r = 0;

    for (struct pt n = { 1, 2 }; n.x < 4; n.x++)
        r += (unsigned)(n.x * n.y);
    return r;
}

static unsigned for_float(void)
{
    unsigned r = 0;

    for (float n = 0.5f; n < 3.0f; n += 1.0f)
        r += (unsigned)(n * 2.0f);
    return r;
}

static unsigned for_nested(void)
{
    unsigned r = 0;

    for (int n = 0; n < 2; n++)
        for (int k = 0; k < 2; k++)
            r += (unsigned)(n * 10 + k);
    for (int i = 0; i < 2; i++) {
        for (unsigned int n = 1; n < 3; ++n)
            r += (unsigned)n;
        r += (unsigned)n;
    }
    return r;
}

static unsigned param_hides(int n)
{
    unsigned r = 0;

    {
        int j = n + 1;

        r = (unsigned)(n < 4) + (unsigned)j;
    }
    for (int i = 0; i < n; i++)
        r += 10u;
    return r;
}

static unsigned fn_enum_hidden(void)
{
    unsigned r = 0;
    enum { n = 7 };

    {
        int n = 1;

        r = (unsigned)n;
    }
    for (int n = 0; n < 2; n++)
        r += 10u;
    return r * 10u + (unsigned)n;
}

static unsigned fn_enum_inner_after_local(void)
{
    unsigned r = 0;

    {
        int n = 1;

        {
            enum { n = 7 };

            r = (unsigned)n;
        }
        r = r * 10u + (unsigned)n;
    }
    return r;
}

static unsigned fn_enum_inner_before_local(void)
{
    unsigned r = 0;

    {
        enum { n = 7 };

        r = (unsigned)n;
        {
            int n = 2;

            r = r * 10u + (unsigned)n;
        }
        r = r * 10u + (unsigned)n;
    }
    return r;
}

static unsigned fn_enum_over_outer_local(void)
{
    unsigned r = 0;
    int n = 1;

    {
        enum { n = 7 };

        r = (unsigned)n;
    }
    r = r * 10u + (unsigned)n;
    return r;
}

static unsigned sw(int x)
{
    unsigned r = 0;

    switch (x) {
    case n:
        r = 60;
        break;
    case m: {
        int n = 1;

        r = (unsigned)n + 90u;
        break;
    }
    case k:
        for (int n = 0; n < 2; n++)
            r += 30u;
        break;
    default:
        r = 1;
        break;
    }
    return r;
}

static unsigned enum_over_param(int n)
{
    unsigned r = 0;

    {
        enum { n = 7 };

        r = (unsigned)n;
    }
    return r * 10u + (unsigned)n;
}

static unsigned enum_over_for_init(void)
{
    unsigned r = 0;

    for (int n = 3; n < 5; n++) {
        enum { n = 8 };

        r += (unsigned)n;
    }
    return r;
}

static unsigned enum_over_static(void)
{
    unsigned r = 0;
    static int n = 2;

    {
        enum { n = 5 };

        r = (unsigned)n;
    }
    return r * 10u + (unsigned)n;
}

static unsigned ptr_and_param(int *p)
{
    unsigned r = 0;

    {
        int n = 1;

        r = (unsigned)(*p + n);
    }
    {
        const char *n = "ab";

        r += (unsigned)n[1];
    }
    return r;
}

static unsigned uchar_tests(void)
{
    unsigned r = 0;

    {
        unsigned char n = 3;

        r = n < 4 ? 40u : 50u;
        r += (unsigned)(n == 3);
        r += n ? 100u : 0u;
    }
    return r;
}

static unsigned logic_and_shift(void)
{
    unsigned r = 0;
    int q = 0;

    {
        int n = 1;

        q = n;
        q += n > 0 && n < 3;
    }
    r = (unsigned)q;
    {
        long n = 2L;

        r += (unsigned)(n << 3);
    }
    return r;
}

static int j = 4;

/* An enumerator of a nested block hides the outer j, and a for-init j hides
 * that enumerator in turn; once the loop ends the enumerator is visible. */
static unsigned for_over_enum_local(void)
{
    unsigned r = 7;
    long j = 0;

    {
        enum { j = 5 };

        for (int j = 0; r < 12; r++)
            r += (unsigned)j;
        r += j;
    }
    return r + (unsigned)j;
}

static unsigned for_over_enum_param(int j)
{
    unsigned r = 7;

    {
        enum { j = 5 };

        for (int j = 0; r < 12; r++)
            r += (unsigned)j;
        r += j;
    }
    return r + (unsigned)j;
}

static unsigned for_over_enum_global(void)
{
    unsigned r = 7;

    {
        enum { j = 5 };

        for (int j = 0; r < 12; r++)
            r += (unsigned)j;
        r += j;
    }
    return r + (unsigned)j;
}

static unsigned for_over_enum_static(void)
{
    unsigned r = 7;
    static int j = 2;

    {
        enum { j = 5 };

        for (unsigned char j = 1; r < 12; r++)
            r += j;
        r += j;
    }
    return r + (unsigned)j;
}

/* A const initializer naming a parameter or local that hides a file-scope
 * enumerator reads that object. */
static unsigned const_init_hides(int n, unsigned char m)
{
    unsigned r = 0;
    const int a = n + 1;
    const int b = (m & 63) * 2;

    {
        enum { k = 4 };
        int k_local = k;

        r = (unsigned)(a + b + k_local);
    }
    return r;
}

int main(void)
{
    int z = 4;

    printf("%u %u %u %u %u %u\n", blk_int(), blk_uchar(), blk_long(), blk_ptr(),
           blk_arr(), blk_struct());
    printf("%u %u %u %u %u %u\n", blk_float(), blk_typedef(), blk_static(),
           blk_nested(), blk_loops(), blk_index());
    printf("%u %u %u %u %u\n", blk_addr(), blk_sizeof(), before_decl(),
           before_decl_same_block(), for_int());
    printf("%u %u %u %u %u %u\n", for_uchar(), for_long(), for_ptr(),
           for_struct(), for_float(), for_nested());
    printf("%u %u %u %u %u\n", param_hides(2), param_hides(7), fn_enum_hidden(),
           fn_enum_inner_after_local(), fn_enum_inner_before_local());
    printf("%u %u %u %u %u\n", fn_enum_over_outer_local(), sw(6), sw(9), sw(3),
           sw(5));
    printf("%u %u %u %u %u %u\n", enum_over_param(2), enum_over_for_init(),
           enum_over_static(), ptr_and_param(&z), uchar_tests(),
           logic_and_shift());
    printf("%u %u %u %u %u\n", for_over_enum_local(), for_over_enum_param(2),
           for_over_enum_global(), for_over_enum_static(),
           const_init_hides(2, 3));
    return 0;
}
