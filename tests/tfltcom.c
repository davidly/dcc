/* A comma expression with a float result is a float operand (BUG-359). */
#include <stdint.h>
#include <stdio.h>

struct P { float x; int16_t n; };

static int16_t calls;

static float next(float v)
{
    calls++;
    return v + 0.5f;
}

static float pass(int16_t a, float b)
{
    return (a++, b);
}

static int32_t scaled(float v)
{
    return (int32_t)(v * 100.0f);
}

int main(void)
{
    int8_t a = 5;
    float b = 2.5f, f[3] = { 1.5f, 2.5f, 3.5f }, *p = f;
    int32_t l = 7;
    int16_t i;
    uint8_t u;
    _Bool t;
    struct P s = { 4.25f, 3 };

    printf("%d %d %d\n", (a, b) > 2, (a, b) < b, 2 > (a++, b));
    l += (a, b) > 2 ? 1 : 0;
    i = (a, b);
    u = (a, b) + 200;
    t = (a, b);
    printf("%ld %d %u %d\n", (long)l, i, u, t);
    printf("%ld %ld\n", (long)scaled((a, b)), (long)scaled(-(a, b)));
    b = (a++, b) * (a, f[1]) + (l, s.x) / 2;
    printf("%ld %d\n", (long)scaled(b), a);
    b += (a, *p++);
    b -= (a, p[1]);
    printf("%ld %d\n", (long)scaled(b), (int)(p - f));
    l = (a, b, s.x);
    printf("%ld %d %d\n", (long)l, (a, b) && a, !(a, b));
    if ((a, b) >= 4 && (next(1), next(2)) == 2.5f)
        puts("both");
    printf("%d %ld\n", calls, (long)scaled((calls = 0, next(b), next(1))));
    printf("%ld\n", (long)scaled(a ? (a, b) : (float)a));
    printf("%ld %ld\n", (long)scaled(pass(3, 1.25f)), (long)(int32_t)(a, f[2]));
    for (i = 0; (a, f[i]) < 3; i++)
        ;
    printf("%d\n", i);
    return 0;
}
