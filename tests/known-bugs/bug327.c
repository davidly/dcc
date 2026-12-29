/* BUG-327: a block enumerator that hides a typedef: `(D)` is taken for a cast. */
#include <stdint.h>
#include <stdio.h>

typedef int8_t D[2];

int main(void)
{
    {
        enum { D = 44 };
        printf("%d\n", (int)(D));
        printf("%d\n", (D) + 1);
    }
    return 0;
}
