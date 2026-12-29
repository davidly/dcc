/* BUG-380: the counter of a loop is kept in a byte although a goto from behind
 * the loop, or a compound literal in the loop, takes it over 255. */
#include <stdio.h>

struct S { int a, b; };

static int again(void)
{
    int i, t, c;

    t = 0;
    c = 0;
    for (i = 0; i < 254; i++) {
x:
        t++;
    }
    if (c++ < 3)
        goto x;
    return t;
}

static int literal(void)
{
    int i, t;
    struct S s;

    t = 0;
    for (i = 0; i < 20; i++) {
        s = (struct S){ i = i + 256, 2 };
        t += s.b;
    }
    return t;
}

int main(void)
{
    printf("%d %d\n", again(), literal());
    return 0;
}
