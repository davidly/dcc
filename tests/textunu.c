/* An unused block-scope extern reserves no frame space, so dropping it must
 * not shrink the frame: `int f(void) { extern int a; }` was left with a -2
 * byte frame and stopped with "MIR emission is required" (syntax-crash-fuzz
 * seed 3149545, an #include of extern declarations inside a function). */
#include <stdio.h>

int a = 5;

/* Falls off the end; the caller does not use the value. */
int only_extern(void) { extern int a; }

int extern_then_locals(int p)
{
    extern int a;
    int y;
    int z;

    y = p + 1;
    z = p * 3;
    return y + z;
}

int main(void)
{
    only_extern();
    printf("%d %d\n", extern_then_locals(4), a);
    return 0;
}
