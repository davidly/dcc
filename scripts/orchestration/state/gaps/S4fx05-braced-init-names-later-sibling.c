#include <stdio.h>
#include <stdint.h>
int16_t w = 300;
int f1(void) { int16_t a[2] = {1, w}, w = 5; return a[1] + w; }
int f2(void) { { int16_t a[2] = {1, w}, w = 5; return a[1] + w; } }
int f3(void) { { int16_t a = w, w = 5; return a + w; } }
int f4(void) { { int16_t a[2] = {1, w}; int16_t w = 5; return a[1] + w; } }
int f5(void) { int16_t a = w, w = 5; return a + w; }
int main(void)
{
    printf("%d\n%d\n%d\n%d\n%d\n", f1(), f2(), f3(), f4(), f5());
    return 0;
}
