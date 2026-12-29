/* BUG-377: the initializer of a const local takes the value of an outer
 * enumerator that a local of the same name hides. */
#include <stdio.h>
int main(void)
{
    enum { y = 780 };
    int s = 0, e = 69;

    if (e) {
        int y = e;

        if (e) {
            const int b = y % 7;
            s += b;
        }
    }
    printf("%d\n", s);
    return 0;
}
