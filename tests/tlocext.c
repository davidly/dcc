/* A block's `extern` function declaration hides an outer block's pointer of
 * that name, or one of the function's own block. */
#include <stdint.h>
#include <stdio.h>

int16_t inc(int16_t x) { return x + 1; }
int16_t dbl(int16_t x) { return x * 2; }

static int16_t body(void)
{
    int16_t (*inc)(int16_t) = dbl;
    int16_t r = inc(7);

    {
        extern int16_t inc(int16_t);
        r = r * 100 + inc(7);
    }
    return r;
}

int main(void)
{
    printf("%d\n", body());
    {
        int16_t (*inc)(int16_t) = dbl;

        printf("%d\n", inc(4));
        {
            extern int16_t inc(int16_t);

            printf("%d\n", inc(3));
            {
                int16_t inc = 9;
                printf("%d\n", inc);
            }
            printf("%d\n", inc(5));
        }
        printf("%d\n", inc(5));
    }
    return 0;
}
