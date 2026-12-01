/* Float fuzz seed 14131: a for-init counter must not overlap the MIR home
 * of an enclosing float after nested shadowed declarations. */
#include <stdio.h>

static float result;

static float from_call(void)
{
    return 0.5f;
}

static void nested(void)
{
    float value = 1000.0f;
    int n = 2;

    while (n > 0) {
        value = 5.0f;
        {
            float value = 65535.0f;
            {
                float value = from_call();
                result = value;
            }
            for (int i = 0; i < 1; ++i)
                result = ++value;
        }
        n = n - 1;
    }
}

int main(void)
{
    nested();
    printf("shadowed float %ld\n", (long)result);
    return result != 65536.0f;
}
