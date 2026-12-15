#include <stdio.h>
/* automatic byte-return inline (non-inline static) with colliding names */
unsigned char lowm = 15;
static unsigned char lownib(unsigned char x)
{
    return (unsigned char)(x & 15);
}
static unsigned char mixb(unsigned char x, unsigned char y)
{
    return (unsigned char)((x & lowm) | y);
}
int run(unsigned char lowm, unsigned char x)
{
    return lownib(x) + mixb(x, lowm);
}
int main(void)
{
    printf("%d\n", run(3, 0x5a));
    return 0;
}
