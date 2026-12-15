#include <stdio.h>
static unsigned id_of(unsigned v) { return v; }
static unsigned a3(void) { unsigned r = 0; { int q = 2; r += id_of((unsigned)q) + (unsigned)-(-q); } return r; }
int main(void){ printf("%u\n", a3()); return 0; }
