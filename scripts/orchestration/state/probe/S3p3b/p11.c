/* macros expanding to statements, #define/#undef/#if inside a body */
#include <stdio.h>

#define SWAP(a, b) do { int t_ = (a); (a) = (b); (b) = t_; } while (0)
#define LOOP(i, n) for (i = 0; i < (n); i++)
#define MSG "macro"

static int mac(int x, int y)
{
    int i, s = 0;

#define BUMP(v) ((v) += 3)
    SWAP(x, y);
    LOOP(i, 4)
        s += BUMP(x) + i;
#undef BUMP
#define BUMP(v) ((v) -= 1)
    s += BUMP(y);
#if 1
    s += (int)sizeof(MSG);
#else
    s += 99;
#endif
#ifdef BUMP
    if (s > 10)
        goto out;
#endif
    s++;
out:
    return s;
}

int main(void)
{
    printf("%d\n", mac(1, 2));
    return 0;
}
