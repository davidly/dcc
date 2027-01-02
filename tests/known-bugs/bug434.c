/* BUG-434: a null pointer constant in `?:` loses the element of the other side. */
#include <stdint.h>
#include <stdio.h>

int16_t m[3][1] = { { 1 }, { 2 }, { 3 } };
int16_t x[3] = { 5, 6, 7 };
int16_t zero;

int main(void)
{
    printf("%d %d\n", (zero ? (void *)0 : m)[2][0], *((zero ? (void *)0 : x) + 1));
    return 0;
}
