/* BUG-456: sizeof of a call through a local copy of `L *f` in a `static inline` function. */
#include <stdio.h>
#include <stdint.h>

typedef int32_t (*L)(int16_t);
static int32_t big(int16_t a) { return a + 100000; }
L t[2] = { big, big };
static inline int16_t size(L *f) { L *l = f; return sizeof((*l)(3)); }

int main(void)
{
    printf("%d\n", size(t));
    return 0;
}
