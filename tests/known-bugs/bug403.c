/* `*(T *)(p = e)` reads the wrong address when p already has the type T *. */
#include <stdio.h>
#include <stdint.h>

int main(void)
{
    int16_t v[4] = { 0, 3, 6, 9 }, *p;

    printf("%d\n", *(int16_t *)(p = v + 2));
    printf("%d\n", *(int16_t *)(p -= 1));
    return 0;
}
