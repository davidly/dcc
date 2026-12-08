/* BUG-170: the dereference of a multi-dimensional array member (`*s.m`,
 * `*p->m`) is not the row it designates: it prints garbage, and the
 * difference of two rows (`*(p->m + 1) - *p->m`) is wrong. */
#include <stdio.h>

struct S {
    char m[2][3];
};

struct S s = { {{'a', 'b', 0}, {'c', 'd', 0}} };

int main(void)
{
    struct S *p = &s;

    printf("%s\n", *s.m);
    printf("%s\n", *p->m);
    printf("%d\n", (int)(*(p->m + 1) - *p->m));
    return 0;
}
