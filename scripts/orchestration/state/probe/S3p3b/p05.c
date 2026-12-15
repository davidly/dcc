/* local typedefs, enums, named structs and unions inside bodies and blocks */
#include <stdio.h>

static int types(int n)
{
    typedef unsigned char byte;
    enum Col { RED, GREEN = 5, BLUE };
    struct Pt { byte a; int b; };
    union Cv { int i; byte c[2]; };
    struct Pt p;
    union Cv u;
    int s = 0;

    p.a = (byte)n;
    p.b = GREEN + n;
    u.i = p.b;
    s = u.c[0] + BLUE;
    {
        typedef long word;
        struct Pt { word w; };
        struct Pt q;
        enum Col { X = 9 };
        q.w = X + n;
        s += (int)q.w;
    }
    return s + p.a + RED;
}

int main(void)
{
    printf("%d\n", types(3));
    return 0;
}
