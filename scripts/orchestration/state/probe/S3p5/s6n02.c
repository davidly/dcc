#include <stdio.h>

struct S { int a, b; };

static int sum(struct S s) { return s.a + s.b; }

/* the narrowing probe of i/a[] builds the later compound literals speculatively and leaves their frame slots behind */
int f(int n)
{
    int i;
    unsigned char a[4];
    int t = 0;

    for (i = 0; i < 4; i++)
        a[i] = (unsigned char)i;
    for (i = 0; i < 4; i++)
        t += sum((struct S){ a[i], n });
    return t;
}

int main(void)
{
    printf("%d\n", f(3));
    return 0;
}
