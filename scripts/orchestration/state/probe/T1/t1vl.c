/* T1 row 4: VLA in a nested block (slot, size slot unallocated in the view) and its hoisted twin. */
#include <stdio.h>
long r1, r2;

void nested(int n)
{
    int k;
    for (k = 0; k < 2; ++k) {
        long v[n + 1];
        v[0] = 70000L;
        v[n] = v[0] + 5L;
        r1 = v[n] + (long)sizeof(v);
    }
}

void hoisted(int n)
{
    int k;
    long v[n + 1];
    for (k = 0; k < 2; ++k) {
        v[0] = 70000L;
        v[n] = v[0] + 5L;
        r2 = v[n] + (long)sizeof(v);
    }
}

int main(void)
{
    nested(3);
    hoisted(3);
    printf("%ld %ld\n", r1, r2);
    return r1 != r2;
}
