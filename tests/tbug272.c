/* BUG-272: a function declared in a nested block does not hide a local object
 * of the same name, so calling it is rejected with DCC-E0808. */
#include <stdio.h>

int f(int x)
{
    return x + 1;
}

int main(void)
{
    int f = 3;
    int r;

    {
        extern int f(int);

        r = f(2);
    }
    printf("%d %d\n", f, r);
    return 0;
}
