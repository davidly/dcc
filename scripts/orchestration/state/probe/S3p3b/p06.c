/* string literals inside bodies: repeated, nested, in loops and initialisers */
#include <stdio.h>
#include <string.h>

static int lens(int n)
{
    const char *a = "alpha";
    const char *b[] = { "beta", "alpha", "gamma" };
    char buf[16] = "init";
    int i, s = 0;

    for (i = 0; i < n; i++) {
        if (!strcmp(b[i % 3], "alpha"))
            s += strlen("alpha") + 1;
        else
            s += (int)strlen(b[i % 3]);
    }
    printf("%s %s\n", a, buf);
    return s;
}

int main(void)
{
    printf("%d %s\n", lens(5), "done");
    return 0;
}
