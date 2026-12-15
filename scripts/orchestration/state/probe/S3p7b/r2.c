#include <stdio.h>

long term[4];

int main(void)
{
    int i;
    long rem = 2;

    for (i = 0; i < 4; i++) {
        term[i] = rem / 3;
        rem %= 3;
        printf("%ld %ld\n", term[i], rem);
    }
    return 0;
}
