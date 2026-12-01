/* BUG-098: a nested initializer runs at its declaration in full debug. */
#include <stdint.h>
#include <stdio.h>

static int16_t switch_init(int16_t n)
{
    static int16_t value = 10;

    switch (n) {
    case 0: break;
    default: { uint32_t unused = value--; } break;
    }
    return value;
}

static int16_t else_init(int16_t n)
{
    int16_t value = 10;

    if (n == 0) {
        value += 2;
    } else {
        { uint32_t unused = (value += 3); }
    }
    return value;
}

static int16_t loop_init(int16_t n)
{
    int16_t value = 10;

    while (n--) {
        { volatile uint32_t unused = ++value; }
    }
    return value;
}

int main(void)
{
    printf("switch skipped %d\n", switch_init(0));
    printf("switch entered %d\n", switch_init(1));
    printf("switch skipped again %d\n", switch_init(0));
    printf("else skipped %d\n", else_init(0));
    printf("else entered %d\n", else_init(1));
    printf("loop skipped %d\n", loop_init(0));
    printf("loop repeated %d\n", loop_init(2));
    return 0;
}
