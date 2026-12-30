/* BUG-317: a call through `*` of an array of function pointers. */
#include <stdio.h>

int twice(int a) { return a * 2; }

int (*f[2])(int) = { twice, twice };

static int first(int (*a[2])(int)) { return (*a)(6); }

int main(void)
{
    printf("%d\n", (*f)(5));
    printf("%d\n", first(f));
    return 0;
}
