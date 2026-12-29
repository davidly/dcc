/* BUG-351: sizeof of an element behind an array of pointers. */
#include <stdint.h>
#include <stdio.h>

int32_t *t[2];
int8_t *p[2];

int main(void)
{
    printf("%d %d\n", (int)sizeof t[1][0], (int)sizeof p[1][0]);
    return 0;
}
