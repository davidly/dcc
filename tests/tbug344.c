/* BUG-344: an enumerator hides a type name. */
#include <stdint.h>
#include <stdio.h>

typedef int16_t x;
typedef int8_t t[5];

static int nested(int v)
{
    {
        enum { x = 3 } e = x;

        v += (x)-1 + (int)e;
        {
            typedef int32_t x;
            x l = (x)-1;

            v += (int)l + (int)sizeof(x);
        }
        v += (x) + 1;
    }
    {
        x c = (x)-1;

        v += c;
    }
    return v;
}

static inline int inlined(int v)
{
    enum { x = 3 };

    return v * (x) + (x)*2;
}

int main(void)
{
    x n = 2;

    {
        enum { t = 4, x = sizeof(x) + t };
        int8_t a[(x)-1];

        a[0] = 1;
        printf("%d %d %d %d\n", (t)-1, (x), (int)sizeof a, a[0]);
    }
    for (enum { x = 3 } i = 1; i < (x); ++i)
        printf("%d\n", (x)-(int)i);
    {
        struct { enum { x = 3 } e; int16_t v[(x)-1]; } s;

        s.e = (x);
        printf("%d %d\n", (int)(sizeof s.v / sizeof s.v[0]), (int)s.e);
    }
    printf("%d %d %d %d\n", nested(10), inlined(10), (int)sizeof(t), (x)-n);
    return 0;
}
