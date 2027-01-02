/* BUG-454: a `static inline` function that copies an `int8_t ***` parameter to a local. */
#include <stdint.h>
#include <stdio.h>
int8_t a[3] = { 1, 2, 3 };
int8_t *p = a; int8_t **q = &p;
static inline int16_t f(int8_t ***w) { int8_t ***l = w; return (**l)[2]; }
int main(void) { printf("%d\n", f(&q)); return 0; }
