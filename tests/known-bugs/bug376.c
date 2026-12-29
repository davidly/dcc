/* BUG-376: an int array is kept in bytes although a[i]++ or a compound
 * assignment inside an expression takes an element over 255. */
#include <stdio.h>
int main(void)
{
    int a[3], b[3], r;

    a[1] = 255;
    a[1]++;
    b[1] = 250;
    r = (b[1] += 10);
    printf("%d %d %d\n", a[1], b[1], r);
    return 0;
}
