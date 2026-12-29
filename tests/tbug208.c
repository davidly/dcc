/* BUG-208: an object declared in a for-init in the same declaration as an
 * enum definition (`for (enum { Q = 1 } B = Q; ...)`) does not hide a
 * file-scope enumerator of the same name in the loop's condition and body:
 * the loop reads the enumerator (6) instead of the loop variable, never runs,
 * and the output differs from a host compiler. Without the enum in the
 * declaration (h) the program is correct. */
#include <stdio.h>

enum { B = 6 };

int g(int n)
{
    int r = 0;

#ifdef DCC_HOST_VALIDATE_PRELUDE_H
    /* GCC rejects enumerator definitions in a for initializer. */
    {
        enum loop_enum { Q = 1 };
        for (enum loop_enum B = Q; B < n; ++B)
            r += B;
    }
#else
    for (enum { Q = 1 } B = Q; B < n; ++B)
        r += B;
#endif
    return r;
}

int h(int n)
{
    int r = 0;

    for (int B = 1; B < n; ++B)
        r += B;
    return r;
}

int main(void)
{
    printf("%d %d\n", g(3), h(3));
    return 0;
}
