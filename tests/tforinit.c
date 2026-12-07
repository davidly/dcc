/* For-init declarations that define a tag or enum without declaring an object
 * (a compatibility extension), and nested for statements that redefine the
 * enumerators of an enclosing for-init. The tags and enumerators are scoped
 * to their for statement. */
#include <stdint.h>
#include <stdio.h>

struct t { int8_t a; };
union u { int8_t s; };
enum { A = 100, B = 200 };

static int32_t tag_only_enum(void)
{
    int32_t r = 0;
    int n = 0;

    for (enum { P = 3, Q, R }; n < 3; n++)
        r += P + Q * R + n;
    return r;
}

static int32_t tag_only_struct(void)
{
    int32_t r = 0;
    int n;

    for (n = 0; n < 3; n++) {
        for (struct t { int32_t a, b; }; n < 2; n++)
            r += (int)sizeof(struct t) + n;
        r += (int)sizeof(struct t);
    }
    return r;
}

static int32_t tag_only_union(void)
{
    int32_t r = 0;
    int n = 0;

    for (union u { int32_t l; int16_t w[2]; }; n < 2; n++)
        r += (int)sizeof(union u) * 10 + n;
    return r + (int)sizeof(union u);
}

static int32_t enum_uses(void)
{
    int32_t r = 0;
    int n = 0;

    for (enum { LOW = 2, HIGH = 5 }; n < HIGH; n += LOW)
        r += LOW * 10 + HIGH;
    return r + A;
}

static int32_t nested_redefinition(void)
{
    int32_t r = 0;

    for (enum { A = 1, B } e = A; e <= B; e++) {
        for (enum { A = 10, B = 20 } f = A; f <= B; f += 10)
            r += f + e;
        r += B;
    }
    return r;
}

static int32_t sibling_and_block(void)
{
    int32_t r = 0;

    for (enum { A = 3, B } e = A; e <= B; e++)
        r += e;
    for (enum { A = 5, B } e = A; e <= B; e++)
        r += e;
    {
        enum { A = 7, B };
        r += A + B;
        for (enum { A = 11, B } e = A; e <= B; e++)
            r += e;
        r += A + B;
    }
    return r + A + B;
}

static int32_t triple_nesting(void)
{
    int32_t r = 0;

    for (enum { A = 1, B } i = A; i <= B; i++)
        for (enum { A = 2, B } j = A; j <= B; j++)
            for (enum { A = 4, B } k = A; k <= B; k++)
                r += i * 100 + j * 10 + k;
    return r;
}

static int32_t nested_tag_only(void)
{
    int32_t r = 0;
    int n = 0;

    for (enum { A = 6 }; n < 2; n++)
        for (enum { A = 9 }; r < 40; r += A)
            ;
    return r + n;
}

int main(void)
{
    printf("%ld\n", (long)tag_only_enum());
    printf("%ld\n", (long)tag_only_struct());
    printf("%ld\n", (long)tag_only_union());
    printf("%ld\n", (long)enum_uses());
    printf("%ld\n", (long)nested_redefinition());
    printf("%ld\n", (long)sibling_and_block());
    printf("%ld\n", (long)triple_nesting());
    printf("%ld\n", (long)nested_tag_only());
    printf("%d %d\n", (int)sizeof(struct t), (int)sizeof(union u));
    return 0;
}
