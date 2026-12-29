/* BUG-329: `*` of a function pointer used as a value reads the code. */
#include <stdint.h>
#include <stdio.h>

struct P { int16_t b; } y = { 20 };
struct P *find(void) { return &y; }
typedef struct P *(*F)(void);

int main(void)
{
    F g = find, h;

    h = *g;
    printf("%d\n", h == g);
    return 0;
}
