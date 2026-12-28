/* BUG-285: a function that matches an exact kernel printed a literal o or x: the
 * kernel called printf without installing the octal or hex conversion. The two
 * functions match different kernels and each needs its own conversion. */
#include <stdio.h>

static void post_updates(void)
{
    int ai[4];
    ai[0] = 10; ai[1] = 20; ai[2] = 30; ai[3] = 40;
    int *ip = ai;

    int x = (*ip)++;
    printf("post++: old=%x new=%X\n", x, *ip);

    int y = (*ip)--;
    printf("post--: old=%X new=%d\n", y, *ip);
}

static int add1(int x)
{
    if (x == 41)
        post_updates();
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
