/* BUG-165: in a function-scope non-static array of structs, an initializer
 * that follows a designator naming a member (`[0][1].a = 1, 2`) starts the
 * next struct instead of continuing with the next member `b`, so the 2 lands
 * in the following element. The one- and two-dimensional forms are both wrong;
 * file-scope and static arrays are correct. */
#include <stdio.h>
#include <stdint.h>

struct P {
    int16_t a;
    int16_t b;
};

int main(void)
{
    struct P u[2][2] = { [0][1].a = 1, 2, 3, 4 };
    struct P v[3] = { [0].a = 5, 6, 7, 8 };
    const int16_t *pu = &u[0][0].a;
    const int16_t *pv = &v[0].a;
    int i;

    for (i = 0; i < 8; ++i)
        printf("%s%d", i ? " " : "", (int)pu[i]);
    printf("\n");
    for (i = 0; i < 6; ++i)
        printf("%s%d", i ? " " : "", (int)pv[i]);
    printf("\n");
    return 0;
}
