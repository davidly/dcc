#include <stdio.h>
struct C { char name[2][4]; int n; };
void f(const struct C *c){
    const char *p = &c->name[1][0];
    printf("%s\n", p);
}
int main(void){ struct C c; c.name[1][0]=0; f(&c); return 0; }
