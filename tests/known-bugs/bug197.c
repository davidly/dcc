/* BUG-197: a local array that is only stored element by element and read
 * through a pointer local of a nested block (`int *p = arr; p[1]`) is stored
 * as bytes (stride 1) while the pointer reads with stride 2, so the read
 * returns the wrong element. The same code at function scope is correct.
 * The stored values are small, so the output does not depend on the host's
 * int width. */
#include <stdio.h>

int main(void)
{
    int r = 0;
    int arr[3];

    arr[0] = 1;
    arr[1] = 2;
    arr[2] = 3;
    {
        int *p = arr;

        r += p[1];
    }
    printf("%d\n", r);
    return 0;
}
