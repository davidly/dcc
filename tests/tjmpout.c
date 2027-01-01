/* A call in tail position behind a test becomes a conditional jump to another
   function. Its arguments in HL and DE are then read, though no later
   instruction of this function reads them (BUG-426). */
#include <stdio.h>
#include <stdint.h>

static int16_t unequal(int16_t a, int16_t b)
{
    if (a != b)
        return a * b;
    return 7;
}

static int16_t equal(int16_t a, int16_t b)
{
    if (a == b)
        return a * b;
    return 7;
}

static uint16_t divide(uint16_t a, uint16_t b)
{
    if (a == b)
        return 1;
    return a / b;
}

static int16_t twice(int16_t a)
{
    return (int16_t)(a * 2 + 1);
}

static int16_t (*volatile call)(int16_t) = twice;

static int16_t below(int16_t a)
{
    if (a < 2)
        return call(a);
    return 10;
}

int main(void)
{
    int16_t i;

    for (i = 3; i < 6; i++)
        printf("%d %d %u\n", unequal(i, 4), equal(i, 4), divide((uint16_t)(i * 9), 4));
    for (i = 0; i < 4; i++)
        printf("%d\n", below(i));
    return 0;
}
