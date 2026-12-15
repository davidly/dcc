#include <stdio.h>
#include <stdint.h>

static int16_t stack2[8];
static int16_t sp2;
static int16_t ovf;

static void note_overflow(void)
{
    ovf++;
}

static inline void guard_push(int16_t v)
{
    if (sp2 >= 4)
        note_overflow();
    (*&stack2)[sp2++] = v;
}

static inline int16_t guard_pop(void)
{
    if (sp2 <= 0)
        note_overflow();
    return stack2[--sp2];
}

int main(void)
{
    int16_t a, b;

    guard_push(3);
    guard_push(4);
    b = guard_pop();
    a = guard_pop();
    printf("%d %d %d\n", a, b, ovf);
    return 0;
}
