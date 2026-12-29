/* BUG-371: a step of a cast to a row pointer in an argument counts elements. */
#include <stdint.h>
#include <stdio.h>
typedef int16_t row[3];
int16_t a[9] = { 0, 1, 2, 3, 4, 5 };
int16_t last(row *r) { return (*r)[2]; }
int main(void)
{
    printf("%d\n", last((row *)a + 1));
    return 0;
}
