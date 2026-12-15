#include <stdint.h>
#include <stdio.h>
static int32_t g[8][8];
static void fill(void){ register int i, j;
 for (i = 0; i < 8; i++)
 for (j = 0; j < 8; j++)
 g[i][j] = i+j+2; }
int main(void){fill();printf("%d\n",(int)g[3][4]);return 0;}
