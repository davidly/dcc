/* BUG-445: sizeof of what the elements of a compound literal of typedef'd
 * pointers to arrays lead to. A size of a pointer is printed as -1. */
#include <stdint.h>
#include <stdio.h>

typedef int8_t (*I)[3];
typedef int8_t *(*C)[3];
typedef C (*D)[2];
typedef int16_t (*Fp)(int16_t);
typedef Fp (*V)[2];

static int16_t triple(int16_t x) { return x * 3; }

int8_t g[2][3] = { { 1, 2, 3 }, { 4, 5, 6 } };
int8_t *t[3] = { g[0], g[1], g[0] + 1 };
C c[2] = { &t, &t };
Fp fa[2] = { triple, triple };

#define SIZE(x) (sizeof(x) == sizeof(char *) ? -1 : (int)sizeof(x))
#define POINTERS(x) ((int)(sizeof(x) / sizeof(char *)))

int main(void)
{
    printf("%d %d %d\n", SIZE(*((I[2]){ g, g + 1 })[1]), SIZE(**((I[2]){ g, g + 1 })[1]),
           SIZE(((I[2]){ g, g + 1 })[1]));
    printf("%d %d\n", SIZE(((I[]){ g, g + 1, g })[1][0]),
           (int)(sizeof(I[]){ g, g + 1, g } / sizeof(I)));
    printf("%d %d %d\n", POINTERS(((C[2]){ &t, &t })[1][0]), SIZE(((C[2]){ &t, &t })[1][0][0]),
           SIZE(*((C[2]){ &t, &t })[1][0][0]));
    printf("%d %d\n", POINTERS(*((D[1]){ &c })[0]), SIZE(((V[1]){ &fa })[0][0][1]));
    printf("%d %d\n", POINTERS(*(C){ &t }), SIZE(*(I){ g }));
    return 0;
}
