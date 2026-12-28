/* Declarations bound once, when the tree is built: more tag bodies in one than
 * the first table held, a tag defined in a block's static assertion, and
 * declarations in code that only a goto or a case reaches. */
#include <stdint.h>
#include <stdio.h>

static int16_t many(void)
{
    {
        struct A {
            struct { int16_t x; } m;
        } a = { { 3 } };
        uint8_t v[sizeof(struct B1 { uint8_t a; }) + sizeof(struct B2 { uint8_t a; }) +
                  sizeof(struct B3 { uint8_t a; }) + sizeof(struct B4 { uint8_t a; }) +
                  sizeof(struct B5 { uint8_t a; }) + sizeof(struct B6 { uint8_t a; }) +
                  sizeof(struct B7 { uint8_t a; }) + sizeof(struct B8 { uint8_t a; }) +
                  sizeof(struct B9 { uint8_t a, b; })];
        struct B9 last = { 4, 5 };

        v[9] = (uint8_t)a.m.x;
        return (int16_t)(v[9] + last.b + sizeof(v));
    }
}

static int16_t asserted(void)
{
    {
        _Static_assert(sizeof(struct W { int16_t a; }) == 2, "size");
        struct W w = { 4 };

        return w.a;
    }
}

static int16_t entered(int16_t n)
{
    int16_t a[4] = { 1, 2, 3, 4 }, i = 7, r = 0;

    if (n > 2)
        goto in;
    if (0) {
in:
        for (int16_t i = 0; i < 3; i++)
            a[i] = (int16_t)(63 + i);
        for (int32_t i = 0; i < 2; i++) {
            int16_t *p = a;
            r += p[i + 1];
        }
        { int16_t i = 5; r += i; }
    }
    return r + a[0] + a[2] + i;
}

static int16_t cases(int16_t n)
{
    int16_t r = 0;

    switch (n) {
    case 1:
        if (0) {
    case 2:
            for (int16_t i = 0, k = 4; i < n; i++)
                r += i * k;
        }
        r += 100;
        break;
    default:
        while (0) {
    case 5:
            {
                int16_t v[2] = { n, 2 };
                for (int16_t n = 0; n < 2; n++)
                    r += v[n];
            }
        }
    }
    return r;
}

int main(void)
{
    printf("%d %d\n", many(), asserted());
    printf("%d %d %d %d %d %d\n", entered(1), entered(3), cases(1), cases(2), cases(5), cases(9));
    return 0;
}
