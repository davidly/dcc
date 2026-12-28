#include <stdio.h>
#include <stdint.h>
struct T { int a; int32_t b; }; int32_t x=5; int y=6;
int f(int n){ int t=0; int i; for(i=0;i<n;i++){ struct T { char z; int32_t b; int a; } u; struct T *w=&u; u.b=70000L+i; w->a=i; { struct T *x=w; long y=x->b; t+= (y>70000L) ? x->a : -1; while(t>100){ int32_t *y=&x->b; t-=*y>5; } } } return t; }
int main(void){ printf("%d\n",f(4)); for(int32_t x=70000L;x<70002L;x++){ char y=1; if(x>65536L) printf("%ld %d\n",(long)x,y); for(char *x="ab";*x;x++) putchar(*x);} printf("\n%ld %d\n",(long)x,y); return 0; }
