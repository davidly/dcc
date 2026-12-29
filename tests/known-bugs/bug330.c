/* BUG-330: a call through a pointer to an array of function pointers has no
 * prototype. */
#include <stdint.h>
#include <stdio.h>

int32_t big(int16_t a) { return a * 100000L; }
typedef int32_t (*F)(int16_t);
F f[2] = { big, big };

int main(void)
{
    F (*r)[2] = &f;

    printf("%ld\n", (long)(*r)[1](3));
    return 0;
}
