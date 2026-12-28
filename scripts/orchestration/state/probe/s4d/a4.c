#include <stdio.h>
#include <stdint.h>
int main(void){ int i=2; { int a[4]; int *p=a; (i&3)[a]=5; (i*1)[p]=7; 1[a]=3; (i>>1)[a]+=4; (i&1)[p]=9; printf("%d %d %d\n",a[0],a[1],a[2]); } return 0; }
