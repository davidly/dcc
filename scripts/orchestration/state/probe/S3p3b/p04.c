/* local statics: name.N numbering across functions and nested blocks */
#include <stdio.h>

static int counter(void)
{
    static int calls;
    static char tag[4] = "ab";
    {
        static int inner = 5;
        inner += calls;
        calls += inner;
    }
    return calls + tag[1];
}

static int other(int x)
{
    static int calls = 3;
    static int (*fp)(void) = counter;
    int i;

    for (i = 0; i < x; i++) {
        static long acc;
        acc += i;
        calls += (int)acc;
    }
    return calls + fp();
}

int main(void)
{
    static unsigned char hist[8];
    hist[1] = (unsigned char)other(3);
    printf("%d %d\n", counter(), hist[1]);
    return 0;
}
