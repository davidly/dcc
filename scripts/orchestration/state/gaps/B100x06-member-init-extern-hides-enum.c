#include <stdio.h>
int gv = 7;
int main(void){ enum {a=24,b=36,gv=2}; { for(int fa=0;fa<3;fa++){ extern int gv; { struct {int a,gv;} N={.gv=(int)(gv+1),.a=(b==(int)(fa+1)?a:40)}; printf("%d %d\n",N.gv,N.a); } } } return 0; }
