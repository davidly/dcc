#include <stdio.h>
#include <stdint.h>

int main(void)
{
    char *q = (char[]){"abcd"};
    printf("%s %d\n", q, (int)sizeof((char[]){"abcd"}));
    return 0;
}
