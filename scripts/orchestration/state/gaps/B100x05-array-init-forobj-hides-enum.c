#include <stdio.h>
int main(void){ enum {fa,N}; { enum {K=2}; for(int fa=K+2,z=0;z<3;z++,fa++){ { int v=1,a=*&v,N[4]={[1]=(int)(fa+1),[0]=v}; printf("%d %d\n",N[1],a); } } } return 0; }
