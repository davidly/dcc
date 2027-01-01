/* A `long` constant as the offset of a pointer is rejected. */
#include <stdio.h>
#include <stdint.h>

int main(void)
{
    int16_t v[3] = { 4, 5, 6 }, *q = v;

    printf("%d\n", *(q + 1L));
    return 0;
}
