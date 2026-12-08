/* BUG-107: a two-level designator on a multi-dimensional array initializer
 * (`[1][0] = 3`) is rejected with DCC-E1107 "expected '='". A one-level
 * designator on a one-dimensional array and the nested brace form work. */
#include <stdio.h>
#include <stdint.h>

int main(void)
{
    int16_t a[2][2] = { [1][0] = 3 };

    printf("%d %d\n", (int)a[1][0], (int)a[0][0]);
    return 0;
}
