#include <stdio.h>
#include <string.h>

static void f(void)
{
    char ac[10];

    strcpy(ac, "test");
    char *p = *&ac;
    char c = (*p)++;
    printf("old=%c new=%c\n", c, *p);
}

int main(void)
{
    f();
    return 0;
}
