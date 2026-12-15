#include <stdio.h>
#include <stdint.h>

int main(void)
{
    static char t[5] = {"wxyz"};
    printf("%s\n", t);
    return 0;
}
