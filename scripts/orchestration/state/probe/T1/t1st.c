/* T1 row 4: function-scope static in a nested block (SC_GLOBAL view) and its hoisted twin. */
#include <stdio.h>
long r1, r2;

void nested(int n)
{
    int i;
    for (i = 0; i < n; ++i) {
        static long s = 70000L;
        s = s * 3L + 1;
        r1 = s >> 4;
    }
}

void hoisted(int n)
{
    static long s = 70000L;
    int i;
    for (i = 0; i < n; ++i) {
        s = s * 3L + 1;
        r2 = s >> 4;
    }
}

int main(void)
{
    nested(3);
    hoisted(3);
    printf("%ld %ld\n", r1, r2);
    return r1 != r2;
}
