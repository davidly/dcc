#include <stdint.h>
#include <stdio.h>
int32_t g, a[2];
static void direct(int16_t x) { g=x; a[1]=x; }
static void viacopy(int16_t x) { int16_t b=x; g=b; a[1]=b; }
static void viacast(uint16_t x) { int16_t b=x; g=b; a[1]=b; }
static void viablk(uint16_t x) { { int16_t b=x; g=b; a[1]=b; } }
int main(void) {
 direct(-5); viacopy(-5); viacast(0x8000); viablk(0x8000);
 printf("%ld %ld\n",(long)g,(long)a[1]);
 return 0;
}
