/* BUG-397: `*` of a variable-length array of pointers reads a wrong value. */
#include <stdio.h>

char s[4];

void show(int n)
{
    char *va[n];

    va[0] = s + 2;
    printf("%d\n", (int)(*va - s));
}

int main(void)
{
    show(2);
    return 0;
}
