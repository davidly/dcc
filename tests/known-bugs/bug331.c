/* BUG-331: a cast to a pointer to a function pointer without a typedef loses its
 * outer `*`. */
#include <stdint.h>
#include <stdio.h>

int16_t dbl(int16_t a) { return (int16_t)(a * 2); }

int main(void)
{
    int16_t (*t[1])(int16_t) = { dbl };
    void *v = t;

    printf("%d\n", (*(int16_t (**)(int16_t))v)(5));
    return 0;
}
