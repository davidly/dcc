/* BUG-316: a store through `*` of an array of struct pointers. */
#include <stdint.h>
#include <stdio.h>

struct P { int8_t a; };

struct P x = { 1 }, y = { 2 };
struct P *t[2] = { &x, &x };

int main(void)
{
    *t = &y;
    printf("%d\n", t[0]->a);
    return 0;
}
