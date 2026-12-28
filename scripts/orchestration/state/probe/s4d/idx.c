#include <stdio.h>
#include <stdint.h>
typedef struct S { int n; int32_t v[4]; char *s[3]; int32_t (*rp)[2]; } S;
int main(void){ int i=1; { S s; S *p=&s; int32_t r[3][2]; int32_t (*rp)[2]=r; char *names[3]; char **np=names; int32_t *lp[2]; int32_t **lpp=lp; int32_t v[4];
 names[0]="ab"; names[1]="cd"; names[2]="ef"; s.s[1]="xy"; s.rp=r; r[2][1]=70001L; r[1][0]=70002L; v[2]=70003L; lp[1]=v; s.v[3]=70004L;
 printf("%c %c %c\n",np[i][1],names[i+1][0],p->s[i][i]); printf("%ld %ld\n",(long)p->rp[2][i],(long)rp[i][0]); printf("%ld %ld\n",(long)lpp[i][2],(long)(*(lpp+i))[2]); printf("%ld\n",(long)p->v[i+2]); printf("%c\n",(*np)[i]); printf("%c\n",(*(np+1))[i]); printf("%ld\n",(long)(i?rp[2][1]:lpp[1][2])); } return 0; }
