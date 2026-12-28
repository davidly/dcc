/* A function declared in a block hides an object of an outer block, a for-init
 * variable, a parameter or a static, and gives the name back at the end. */
#include <stdint.h>
#include <stdio.h>

int16_t two(int16_t x) { return x + 2; }

static int16_t nested(int16_t n)
{
    {
        int16_t two = n;

        {
            extern int16_t two(int16_t);
            n = two(5) + (two)(6);
            {
                int16_t two = 9;
                n += two;
            }
        }
        n += two;
    }
    for (int16_t two = 0; two < 2; two++) {
        int16_t two(int16_t);
        n += two(3) * 10;
    }
    return n;
}

static int16_t own(int16_t two)
{
    int16_t r = two;

    {
        extern int16_t two(int16_t);
        r += (two)(20) + two(30);
    }
    return r + two;
}

static int16_t kept(void)
{
    static int16_t two = 4;

    {
        extern int16_t two(int16_t);
        return two(40);
    }
    return two;
}

int main(void)
{
    printf("%d %d %d\n", nested(1), own(1), kept());
    return 0;
}
