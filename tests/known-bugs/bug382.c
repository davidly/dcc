/* BUG-382: a parameter declared as an array of an array typedef is taken for a
 * pointer to a pointer. */
#include <stdio.h>
#include <stdint.h>

typedef int16_t A[3];

static int16_t row(A z[2]) { return z[1][2]; }

int main(void)
{
    static int16_t m[2][3] = { { 1, 2, 3 }, { 4, 5, 6 } };

    printf("%d\n", row(m));
    return 0;
}
