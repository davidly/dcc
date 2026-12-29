/* BUG-352: The bound of a pointer to an array measures a member of the struct that the pointer hides. */
#include <stdint.h>
#include <stdio.h>

struct G { char b[5], w; };

int main(void)
{
    struct G s;

    s.w = 1;
    {
        int8_t (*s)[sizeof s.b] = 0;

        printf("%d\n", (int)sizeof *s);
    }
    return s.w - 1;
}
