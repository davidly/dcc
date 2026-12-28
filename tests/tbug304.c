/* BUG-304: sizeof in a constant expression measures the innermost object of a
 * name, also where its block is still being built. */
#include <stdint.h>
#include <stdio.h>

int main(void)
{
    int32_t a[4];
    a[0] = 1;
    {
        int8_t a[3];
        a[0] = 1;
        { typedef int8_t T[sizeof a]; printf("%d ", (int)sizeof(T)); }
        { enum { K = sizeof a }; printf("%d ", (int)K); }
        { static int16_t w = sizeof a; printf("%d ", (int)w); }
        printf("%d ", (int)sizeof(int8_t[sizeof a]));
        switch (3) {
        case sizeof a: printf("inner\n"); break;
        default: printf("outer\n"); break;
        }
    }
    for (int16_t a = 0; a < 1; a++) {
        typedef int8_t T[sizeof a];
        printf("%d\n", (int)sizeof(T));
    }
    printf("%d\n", (int)sizeof(int8_t[sizeof a]));
    return 0;
}
