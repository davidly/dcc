/* BUG-387: a global that is tested three times in a row was kept in BC while
 * BC held the address of the format string. */
#include <stdint.h>
#include <stdio.h>
#include <string.h>

int32_t a[3] = { 11, 22, 33 };
int16_t o = 1;
char text[8];

#define PICK(q) (o ? (o ? (o ? q : q) : (o ? q : q)) : (o ? (o ? q : q) : (o ? q : q)))

static int16_t copies(char *d)
{
    if (o) if (o) if (o) strcpy(d, "ok");
    return (int16_t)strlen(d);
}

int main(void)
{
    int32_t *q = a + 1;
    static int32_t *r = a + 2;
    int16_t k = 7;

    printf("%ld\n", (long)*PICK(q));
    printf("%d %ld\n", k, (long)*PICK(r));
    if (o && o && o)
        printf("%d %s\n", copies(text), text);
    if (o) if (o) if (o) putchar('x');
    putchar('\n');
    return 0;
}
