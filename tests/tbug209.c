/* A for-init pointer hides a function-level struct of the same name after a
 * statement precedes the loop (BUG-209). */
#include <stdint.h>
#include <stdio.h>

struct S {
    int32_t x;
    int32_t y;
};

int32_t g[8] = { 1, 2, 3, 4, 5, 6, 7, 8 };

int32_t f(void)
{
    struct S b = { 10, 20 };
    int32_t acc = 0;

    acc = b.x;
    for (int32_t *b = &g[2]; b < &g[4]; b++)
        acc += b[1];
    return acc + 0;
}

int main(void)
{
    printf("%d\n", (int)f());
    return 0;
}
