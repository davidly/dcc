#include <stdio.h>
int main(void){ enum {fa=3}; { int fa=11; int q=1; int w=(int)(fa+1); int u=(int)-fa+q; printf("%d %d\n",w,u); } return 0; }
