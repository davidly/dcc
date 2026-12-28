/* BUG-294: a function declared in a block has external linkage, whatever the
 * specifiers of the function around it. */
#include <stdio.h>
#include <stdlib.h>

static int in_static(void)
{
    int a = 1;
    { extern int puts(const char *); a += puts("static") >= 0; }
    return a;
}

static inline int in_inline(const char *s)
{
    int atoi(const char *);
    return atoi(s) + 1;
}

static int later(int n)
{
    extern int outside(int);
    return outside(n) * 2;
}

_Noreturn static void done(void)
{
    extern int puts(const char *);
    puts("one");
    puts("two");
    exit(0);
}

int main(void)
{
    printf("%d %d %d\n", in_static(), in_inline("41"), later(3));
    done();
}

int outside(int n) { return n + 4; }
