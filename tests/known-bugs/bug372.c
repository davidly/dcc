/* BUG-372: an inlined if/return chain keeps the type of the returned value. */
#include <stdint.h>
#include <stdio.h>
int16_t a = 300;
static inline uint8_t low(void) { if (a) return a; return 5; }
int main(void)
{
    int16_t t = low();
    printf("%d\n", t);
    return 0;
}
