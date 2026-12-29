/* BUG-289: a local or a parameter named like a standard stream is that object,
 * not the stream. */
#include <stdio.h>

#ifdef _MSC_VER
/* Hide the CRT stream macros while testing local stream names. */
#pragma push_macro("stdin")
#pragma push_macro("stdout")
#pragma push_macro("stderr")
#undef stdin
#undef stdout
#undef stderr
#endif

static int param(int stdin) { return stdin + 1; }

static long wide(long stderr) { return stderr * 2; }

static int loop(void)
{
    int sum = 0;
    for (int stderr = 1; stderr < 4; stderr++) sum += stderr;
    return sum;
}

static int nested(int n)
{
    int r = 0;
    if (n) {
        int stdout = 5;
        r = stdout;
        {
            char stdin = 9;
            static int stderr = 7;
            r += stdin + stderr++;
        }
        stdout += 2;
        r += stdout;
    }
    return r;
}

static int pointer(void)
{
    int v[3] = { 11, 22, 33 };
    int *stdout = v;
    int stdin[2] = { 3, 4 };
    return stdout[1] + *(stdout + 2) + stdin[1];
}

static int constant(void)
{
    enum { stdin = 40, stdout = 41 };
    return stdin + stdout;
}

#ifdef _MSC_VER
#pragma pop_macro("stderr")
#pragma pop_macro("stdout")
#pragma pop_macro("stdin")
#endif

int main(void)
{
    printf("%d %ld\n", param(20), wide(70000L));
#ifdef DCC_HOST_VALIDATE_PRELUDE_H
    int first = nested(1);
    printf("%d %d %d\n", loop(), first, nested(1));
#else
    printf("%d %d %d\n", loop(), nested(1), nested(1));
#endif
    printf("%d %d\n", pointer(), constant());
    fprintf(stdout, "out\n");
    fputs("still out\n", stdout);
    return 0;
}
