/* Check sizeof, array dimensions and member typing for struct, union and enum
 * tags and enumerators that a nested block defines or shadows; the block is not replayed when the AST is built. */
#include <stdint.h>
#include <stdio.h>

struct a { int16_t m; };
union u { int16_t s; };
enum { K = 3 };

static int32_t block_only_tag(void)
{
    int32_t r = 0;
    {
        struct b { int32_t m; int32_t n; } v = { 70000L, 2 };
        r += (int)sizeof(struct b);
        r += (int)sizeof(struct b[3]);
        r += (int)(sizeof(v) - sizeof(struct b));
    }
    return r;
}

static int32_t shadowed_tags(void)
{
    int32_t r = 0;
    {
        struct a { int32_t m; int32_t n; } v = { 70000L, 2 };
        union u { int32_t s; int16_t b[4]; } w;
        w.b[0] = 5;
        r += (int)sizeof(struct a);
        r += (int)sizeof(union u);
        r += (int)(&v.n - &v.m);
        r += v.n + w.b[0];
    }
    r += (int)sizeof(struct a);
    r += (int)sizeof(union u);
    return r;
}

static int32_t loops_and_enums(void)
{
    int32_t r = 0;
    int i;

    for (i = 0; i < 3; ++i) {
        struct c { int32_t x; int32_t y; } k = { 1L, 2 };
        enum e { E0, E1, E2 };
        r += (int)sizeof(struct c) * (i + 1);
        r += E2;
        r += k.y;
    }
    return r;
}

static int32_t nested_depth(void)
{
    int32_t r = 0;
    {
        struct a { int32_t m; int32_t n; int32_t p; } outer = { 1L, 2L, 3L };
        {
            struct a { int16_t m; } inner = { 4 };
            r += (int)sizeof(struct a);
            r += inner.m;
        }
        r += (int)sizeof(struct a);
        r += (int)(&outer.p - &outer.m);
    }
    return r;
}

static int32_t array_dimension(void)
{
    int32_t r = 0;
    {
        struct d { int32_t m; int32_t n; };
        char buf[sizeof(struct d)];
        r += (int)sizeof(buf);
        switch (sizeof(struct d)) {
        case 8: r += 100; break;
        default: r += 1; break;
        }
    }
    return r;
}

static int32_t shadowed_enum(void)
{
    int32_t r = 0;
    {
        enum { K = 9 };
        r += K;
        r += (int)sizeof(char[K]);
        r += (int)sizeof(int32_t[K]);
    }
    return r + K;
}

int main(void)
{
    printf("%ld\n", (long)block_only_tag());
    printf("%ld\n", (long)shadowed_tags());
    printf("%ld\n", (long)loops_and_enums());
    printf("%ld\n", (long)nested_depth());
    printf("%ld\n", (long)array_dimension());
    printf("%ld\n", (long)shadowed_enum());
    return 0;
}
