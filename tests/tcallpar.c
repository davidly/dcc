/* A member of the struct that a function called through its name in
 * parentheses returns (BUG-398). */
#include <stdio.h>
#include <stdint.h>

struct B { int16_t a, b; char c[3]; };
struct W { char pad[17]; int16_t w; };

struct B make(void)
{
    struct B r = { 5, 6, { 7, 8, 9 } };
    return r;
}

struct B step(int16_t x)
{
    struct B r = { 0, 0, { 1, 2, 3 } };
    r.a = x;
    r.b = x + 1;
    return r;
}

struct W wide(int16_t x)
{
    struct W r = { { 0 }, 0 };
    r.w = x;
    return r;
}

int16_t twice(int16_t x) { return 2 * x; }

int16_t result(void)
{
    return (make)().a;
}

int main(void)
{
    int16_t guard = 77;
    int16_t x = (make)().b;
    int16_t both = (make)().a + ((make))().b;
    int16_t list[2] = { (step)(3).b, ((wide)(40)).w };
    int i;

    printf("%d %d %d %d\n", x, both, list[0], list[1]);
    x = (make)().c[1];
    printf("%d", x);
    x = ((step))((step)((make)().b).b).b;
    printf(" %d", x);
    x = (twice)((step)(4).b) + (wide)((make)().a).w;
    printf(" %d", x);
    x = (make)().a == 5 ? (step)(1).b : (wide)(3).w;
    printf(" %d %d\n", x, result());
    for (i = (make)().a; i < (step)(6).b; i++)
        printf("%d ", (*make)().b + (&make)().a + i);
    {
        int16_t inner = (wide)(9).w;

        while (inner > (make)().b)
            inner--;
        printf("%d %d\n", inner, guard);
    }
    return 0;
}
