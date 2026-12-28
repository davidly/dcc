#include <stdio.h>
#include <stdint.h>
int main(void){ int a=3,b=0; { int32_t l; long m; float f; char c; l = a&&b; m = a||b; f = a&&b; c = !a; l = !b; f = a||b; { uint8_t u; u = a||b; u += (a&&b); printf("%ld %ld %d %d %d\n",(long)l,(long)m,(int)f,c,u);} } return 0; }
