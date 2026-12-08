/* sizeof of a compound literal in a file-scope constant expression uses the
 * same bound extent as inside a function: sized, unsized (extent from the
 * initializer), scalar, struct arrays, with and without the extra parentheses,
 * and as an array bound. */
#include <stdio.h>
#include <stdint.h>

struct T {
    int32_t a;
    int32_t b;
};

static int n1 = sizeof((struct T[3]){ {1, 2}, {3, 4}, {5, 6} });
static int n2 = sizeof((struct T[]){ {1, 2}, {3, 4} });
static int n3 = sizeof((int32_t[3]){ 1, 2, 3 });
static int n4 = sizeof((int32_t[]){ 1, 2, 3, 4 });
static int n5 = sizeof((int32_t){ 1 });
static int n6 = sizeof (int32_t[]){ 1, 2, 3, 4, 5 };
static int n7 = sizeof (int32_t[2]){ 1, 2 } + 1;
static int n8 = sizeof((char[]){"abcd"});
static long n9 = sizeof((struct T){ 1, 2 });
char buf[sizeof((int32_t[]){1, 2, 3})];

int main(void)
{
    printf("%d %d %d %d %d %d %d %d %ld %d\n", n1, n2, n3, n4, n5, n6, n7, n8,
           n9, (int)sizeof(buf));
    printf("%d\n", (int)sizeof((struct T[3]){ {1, 2}, {3, 4}, {5, 6} }));
    return 0;
}
