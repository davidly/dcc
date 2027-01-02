/* BUG-448: the rows of a compound literal whose elements are a typedef'd array. */
#include <stdint.h>
#include <stdio.h>

typedef int16_t T[3];

int main(void)
{
    printf("%d\n", (int)(sizeof(T[]){ { 1 }, { 2 }, { 3 } } / sizeof(int16_t)));
    printf("%d\n", (int)(sizeof((T[2]){ { 1 }, { 2 } })[1] / sizeof(int16_t)));
    return 0;
}
