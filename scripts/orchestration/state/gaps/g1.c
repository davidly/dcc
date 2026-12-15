#include <stdio.h>
#include <stdint.h>

int main(void)
{
    char s[5] = {"abcd"};
    static char t[5] = {"wxyz"};
    char *p = (char[5]){"wxyz"};
    char *q = (char[]){"abcd"};
    printf("%s %s %s %s\n", s, t, p, q);
    printf("%d\n", (int)sizeof((char[]){"abcd"}));
    return 0;
}
