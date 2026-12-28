/* BUG-308: sizeof of a prefix increment of a narrow object. */
#include <stdint.h>
#include <stdio.h>

int8_t c = 3;

int main(void)
{
    printf("%d %d %d\n", (int)sizeof ++c, (int)sizeof --c, c);
    return 0;
}
