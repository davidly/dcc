/* BUG-285: a function that matches an exact kernel prints a literal o or x: the
 * kernel calls printf without installing the octal or hex conversion. */
#include <stdio.h>

static int add1(int x)
{
    return x + 1;
}

static int callit(int (*fp)(int), int x)
{
    return fp(x);
}

int main(void)
{
    int (*fp)(int);
    char msg[] = "core";

    fp = add1;
    printf("%s %o %o\n", msg, fp(41), callit(fp, 9));
    return 0;
}
