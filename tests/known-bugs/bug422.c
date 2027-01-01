#include <stdio.h>
#include <stdint.h>
static int16_t gn = 4;
int16_t f(int16_t p[][gn]) { return p[1][1]; }
int main(void) { static int16_t a[3][4] = { { 1, 2, 3, 4 }, { 5, 6, 7, 8 } }; printf("%d\n", f(a)); return 0; }
