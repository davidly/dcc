#include <stdio.h>

long term[4];

int main(void)
{
    int i;

    for (i = 0; i < 4; i++) {
        long rem = 2;

        term[i] = rem / 3;
        rem %= 3;
        printf("%ld %ld\n", term[i], rem);
    }
    return 0;
}
