/* BUG-302: a parenthesized string in a static initializer. */
#include <stdint.h>
#include <stdio.h>

struct N { char s[4]; int16_t v; };

int main(void)
{
    static struct N n = { ("abc"), 5 };
    printf("%s %d\n", n.s, n.v);
    return 0;
}
