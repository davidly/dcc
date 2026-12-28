/* BUG-287: a function that matches an exact kernel called plain printf for a
 * %ld and printed a literal ld, because the kernel gave both calls the entry
 * the second one needs. */
#include <stdio.h>
#include <stdlib.h>

int main(void)
{
    static char obuf[1024];
    int i;
    long total;

    if (setvbuf(stdout, obuf, _IOFBF, sizeof obuf) != 0) {
        puts("setvbuf failed");
        return 1;
    }

    total = 0;
    for (i = 1; i <= 20; i = i + 1) {
        printf("row %2d: %ld\n", i, total);
        total = total + (long) i * i;
    }

    fflush(stdout);

    printf("done\n", total);

    fflush(stdout);

    setvbuf(stdout, (char *) 0, _IOLBF, 0);

    return 0;
}
