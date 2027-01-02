/* BUG-390: sizeof of an array of pointers to arrays, written as a type name. */
#include <stdio.h>

int main(void)
{
    printf("%d\n", sizeof(char (*[3])[7]) == 3 * sizeof(char *));
    return 0;
}
