/* A for-init pointer that hides a function-scope static of the same name reads
 * its own object (BUG-205). */
#include <stdio.h>

int b[8] = { 1, 2, 3, 4, 5, 6, 7, 8 };

int main(void)
{
    int cnt = 0;
    static int r = 9;

    for (int *r = b + 3; r < b + 5; r++)
        cnt += *r;
    printf("%d %d\n", cnt, r);
    return 0;
}
