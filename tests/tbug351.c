/* BUG-351: sizeof of an element reached through an element of an array of pointers. */
#include <stdint.h>
#include <stdio.h>

struct S { char b[5]; };
int32_t *t[2];
int8_t *p[2];
struct S *s[3];
int32_t *u[2][3];
int32_t v[2][3];
char ***w[2];
char **x[2];
int32_t *(*c[2])[1];
int8_t size[sizeof t[1][0]];

int main(void)
{
    int32_t *l[4];

    printf("%d %d %d %d\n", (int)sizeof t[1][0], (int)sizeof p[1][0],
           (int)sizeof s[2][1], (int)sizeof l[3][1]);
    printf("%d %d %d\n", (int)sizeof u[1][2][0], (int)(sizeof u[1] / sizeof(int32_t *)),
           (int)(sizeof u[1][1] / sizeof(int32_t *)));
    printf("%d %d %d\n", (int)sizeof v[1], (int)sizeof v[1][0], (int)sizeof size);
    printf("%d %d %d\n", (int)(sizeof w[1][0][0] / sizeof(char *)),
           (int)(sizeof x[1][0] / sizeof(char *)), (int)(sizeof c[1][0] / sizeof(char *)));
    return 0;
}
