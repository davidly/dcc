#include <stdio.h>
#include <stdint.h>
struct S { char m[2][3]; int16_t i[2][2]; };
struct S s = { {{'a', 'b', 0}, {'c', 'd', 0}}, {{11, 12}, {13, 14}} };
int main(void)
{
    struct S *p = &s;
    printf("%s\n", *s.m);
    printf("%s\n", *p->m);
    printf("%d\n", **p->i);
    printf("%d\n", (int)(*(p->m + 1) - *p->m));
    return 0;
}
