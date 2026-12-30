/* BUG-398: a member of the struct that a function called through its name in
 * parentheses returns. */
#include <stdio.h>

struct B { int a, b; };
struct B make(void) { struct B r = { 5, 6 }; return r; }

int main(void)
{
    printf("%d\n", (make)().b);
    return 0;
}
