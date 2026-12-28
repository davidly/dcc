/* BUG-300: a postfix operator after a parenthesized sizeof operand. */
#include <stdint.h>
#include <stdio.h>

int main(void)
{
    int16_t a[3];
    int8_t b[sizeof(a) / sizeof((a)[0])];
    a[0] = b[0] = 1;
    printf("%d\n", (int)sizeof b);
    return 0;
}
