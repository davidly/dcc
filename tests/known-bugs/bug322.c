/* BUG-322: *q of a pointer to void pointers is taken for a char. */
#include <stdint.h>
#include <stdio.h>

int16_t w = 300;
void *v[2] = { 0, &w };

int main(void)
{
    void **q = v;

    printf("%d\n", *++q == v[1]);
    printf("%d\n", (int)(sizeof *q == sizeof q));
    return 0;
}
