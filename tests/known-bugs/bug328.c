/* BUG-328: `sizeof` of `*&` of an array and of a row in an inlined function. */
#include <stdint.h>
#include <stdio.h>

int8_t h[4], m[2][5];

static inline int16_t whole(void) { return (int16_t)sizeof *&h; }
static inline int16_t row(int8_t (*p)[5]) { return (int16_t)sizeof *p; }

int main(void)
{
    printf("%d %d\n", whole(), row(m));
    return 0;
}
