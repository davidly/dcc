#include <stdio.h>
#include <string.h>

static void f(void)
{
    char ac[10];
    char *p;
    char c;

    strcpy(ac, "test");
    p = *&ac;
    c = (*p)++;
    printf("old=%c new=%c\n", c, *p);
}

int main(void)
{
    f();
    return 0;
}
