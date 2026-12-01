#include <stdio.h>

static unsigned char buffer[32768U];
static unsigned char *volatile begin = buffer;
static unsigned char *volatile limit = buffer + sizeof(buffer);

static int ordered(void)
{
    int result;
    {
        unsigned char *left = begin;
        unsigned char *right = limit;
        result = (left < right) + 2 * (right > left);
    }
    return result;
}

int main(void)
{
    printf("%d\n", ordered());
    return 0;
}
