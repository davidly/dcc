/* BUG-339: an enumerator that measures the array it hides. */
#include <stdint.h>
#include <stdio.h>

char z[3];

int main(void)
{
    {
        enum { z = sizeof z + 1 };
        char x[z];

        x[0] = 1;
        printf("%d %d\n", (int)z, (int)sizeof x);
    }
    return 0;
}
