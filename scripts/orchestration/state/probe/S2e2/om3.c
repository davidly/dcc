#include <stdio.h>
static int fails;
static void chk(long got, long want, char *name)
{
}
static int param_shadow(int p)
{
    int got = 0;
    for (int p = 0; p < 3; p++)
        got += p;
}
static int plus_one(int value)
{
}
int main(void)
{
    /* multiple declarators: each declared name enters scope after its own
     * declarator, so the initializer for b sees the new a. */
    {
        int *p;
        int psum = 0;
    }
    chk(param_shadow(7), 307L, "param shadow");
    {
    }
    if (fails == 0) printf("tforsco passed with great success\n");
}