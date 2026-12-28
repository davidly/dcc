#include <stdio.h>
#include <stdint.h>
struct A { int32_t l; int c; }; struct B { int c; int32_t l; struct A *p; struct A in; struct A arr[3]; int32_t g[2][3]; };
int main(void){ int k=1; { struct A x; struct B b; struct B *q; struct A **pp; struct A *z; x.l=70000L; x.c=4; b.p=&x; b.l=80000L; b.in=x; b.arr[1]=x; b.c=2; b.g[1][2]=99999L; q=&b; z=&x; pp=&z;
 printf("%ld %d\n",(long)q->p->l,q->p->c); printf("%ld\n",(long)(k?q->p->l:q->l)); printf("%d\n", q->p->l > 65536L); printf("%d\n",(q->p->l+1) > 70000L);
 printf("%ld %d\n",(long)(*pp)->l, (*pp)->c); { _Bool t; t = q->p->l - 4464; printf("%d\n",t); t = q->p->l & 65536L; printf("%d\n",t);} { int32_t r; r = q->p->l / 7; printf("%ld\n",(long)r); r = q->arr[k].l * 2; printf("%ld\n",(long)r); r = (k ? q->p->c : q->p->l); printf("%ld\n",(long)r); r=q->g[k][k+1]; printf("%ld\n",(long)r);} } return 0; }
