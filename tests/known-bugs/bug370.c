/* BUG-370: an object of a pointer-to-array typedef is taken for an array. */
#include <stdint.h>
#include <stdio.h>
typedef int16_t row[3];
typedef row *Rp;
int16_t a[6] = { 0, 1, 2, 3, 4, 5 };
Rp p;
int main(void)
{
    p = (row *)a;
    printf("%d\n", p[1][1]);
    return 0;
}
