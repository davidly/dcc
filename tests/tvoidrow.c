/* A conditional with a `void *` arm is a `void *`: it steps by one byte, not by
 * the row of the other arm. A null pointer constant keeps the row. */
#include <stdint.h>
#include <stdio.h>

static uint8_t grid[8][10];

static int16_t at(const void *p)
{
    return (int16_t)((const uint8_t *)p - &grid[0][0]);
}

int main(int argc, char **argv)
{
    int16_t k = argc > 100;
    void *v = grid;
    uint8_t (*p)[10] = grid + 1;

    (void)argv;
#ifdef _MSC_VER
    /* MSVC requires an explicit byte pointer for void pointer arithmetic. */
    printf("%d %d\n", at((uint8_t *)(k ? v : p) + 1), at((uint8_t *)(k ? p : v) + 1));
#else
    printf("%d %d\n", at((k ? v : p) + 1), at((k ? p : v) + 1));
#endif
    printf("%d %d\n", at((k ? 0 : p) + 1), at((!k ? p : (void *)0) + 1));
    printf("%d %d\n", at((k ? (void *)0 : p) + 1), at((k ? grid : p) + 1));
    return 0;
}
