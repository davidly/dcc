#include <stdio.h>
int gw = 13;
int main(void){ enum {K,b=13,v=1}; { enum {b}; int K=v; int v[]={[1]=(int)(K|b),[0]=(int)~b}; printf("%d %d\n", v[0], v[1]); } return 0; }
