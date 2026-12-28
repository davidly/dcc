/* BUG-298: sizeof of a parameter of an inlined function. */
#include <stdint.h>
#include <stdio.h>

static inline int size(int8_t v) { return (int)sizeof v; }

int main(void)
{
    printf("%d\n", size(1));
    return 0;
}
