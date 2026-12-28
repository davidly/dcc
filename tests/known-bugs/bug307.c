/* BUG-307: a cast of a row of a two-dimensional array as an argument. */
#include <stdint.h>
#include <stdio.h>

int main(void)
{
    int8_t names[2][4] = { "abc", "de" };
    printf("%s\n", (char *)names[1]);
    return 0;
}
