/* BUG-353: In a nested block the bound of a pointer to an array measures an earlier declarator. */
#include <stdint.h>
#include <stdio.h>

int main(void)
{
    {
        int8_t c[8], (*p)[sizeof c] = &c;

        printf("%d\n", (int)sizeof *p);
    }
    return 0;
}
