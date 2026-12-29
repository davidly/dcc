/* BUG-354: A parameter of a block prototype measures an earlier parameter. */
#include <stdint.h>
#include <stdio.h>

int main(void)
{
    int8_t f1(int16_t a, char b[sizeof a]);

    printf("%d\n", (int)sizeof f1(1, 0));
    return 0;
}
