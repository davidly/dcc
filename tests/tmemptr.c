/* BUG-388: `*s.z[i]` of a member `char **z[2]` read one character of the pointer. */
#include <stdio.h>
char t0[4]="abc"; char *p=t0; char **q=&p; int i5=5,*ip=&i5;
struct A { char c; char **z[2]; char *y[2]; int **iz[2]; char *w[2][2]; } a, *pa=&a, aa[2];
char **gz[2];
int main(void)
{
    int k=1;
    gz[1]=q; a.z[1]=q; a.y[1]=p; a.iz[1]=&ip; a.w[1][1]=p; aa[1].z[1]=q;
    printf("%d %d %d\n", *gz[1]==p, *a.z[1]==p, *a.z[k]==p);
    printf("%d %d %d\n", *a.y[1]=='a', *a.iz[1]==ip, *a.w[1][1]=='a');
    printf("%d %d %d\n", *pa->z[1]==p, *aa[1].z[1]==p, *(a.z[1])==p);
    printf("%d %d %d\n", a.z[1][0]==p, a.z[1]==q, *a.z[1]+1==p+1);
    { char **s=a.z[1]; struct A *r=aa+1; printf("%d %d %d\n", *s==p, *r->z[k]==p, **a.z[1]=='a'); }
    printf("%d %d %d\n", *a.iz[k]==ip, **a.iz[1], (*a.z[1])[1]=='b');
    *a.iz[1]+=1; ++*a.z[1]; printf("%d %d\n", ip==&i5+1, *p=='b');
    return 0;
}
