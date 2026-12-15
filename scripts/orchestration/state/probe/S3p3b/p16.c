/* while/do loops with labels reused across functions, same label names per function */
#include <stdio.h>

static int f1(int n)
{
    int s = 0;
loop:
    s += n;
    if (--n > 0)
        goto loop;
    return s;
}

static int f2(int n)
{
    int s = 0;
loop:
    s -= n;
    if (++n < 0)
        goto loop;
    while (n < 5) {
        n++;
        if (n == 3)
            goto loop2;
    }
loop2:
    return s + n;
}

static int f3(int n)
{
    int s = 0;
    do {
        s += n;
        if (s > 50)
            goto loop;
    } while (--n);
loop:
    return s;
}

int main(void)
{
    printf("%d %d %d\n", f1(5), f2(-3), f3(9));
    return 0;
}
