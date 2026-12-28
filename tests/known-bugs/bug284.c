/* BUG-284: the difference of two row pointers is counted in elements when the
 * left one is a cast. */
#include <stdio.h>
#include <stdint.h>
int16_t ga[4][5];

int main(void)
{
    int16_t (*p)[5] = ga;
    void *v = ga + 1;

    printf("%d\n", (int)((int16_t (*)[5])v - p));
    return 0;
}
