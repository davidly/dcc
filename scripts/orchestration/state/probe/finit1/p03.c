#include <stdio.h>
struct C { char name[2][4]; int n; };
void f(const struct C *c){
    printf("%s\n", c->name[0]);
}
int main(void){ struct C c; c.name[0][0]=0; f(&c); return 0; }
