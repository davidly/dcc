#include <stdio.h>
struct M { char m[2][3]; int x; };
struct M t = { {{'a','b',0},{'c','d',0}}, 7 };
int main(void)
{
    struct M l = t;
    char *r = t.m[1];
    char *q;
    int i = 1;
    q = l.m[i];
    printf("%s %s\n", r, q);
    printf("%s\n", t.m[0]);
    return 0;
}
