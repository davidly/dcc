#include <stdint.h>
struct M { int16_t t; int16_t m[2][2]; };
int main(void){ struct M c[2] = { [1].m[1] = 3 }; struct M d = { .m[1] = 3 }; return c[1].m[1][0] + d.m[1][0]; }
