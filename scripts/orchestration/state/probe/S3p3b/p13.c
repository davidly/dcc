/* labels together with C99 for-init declarations and block-scope declarations */
#include <stdio.h>

static int mix(int n)
{
    int s = 0;

    for (int i = 0; i < n; i++) {
        for (int j = i; j < n; j++) {
            int k = i * j;
            if (k > 12)
                goto out;
            s += k;
        }
        {
            int i = 3;
            s += i;
        }
inner:
        s++;
    }
    for (int i = 0; i < 2; i++)
        goto inner2;
inner2:
    s += 100;
out:
    return s;
}

int main(void)
{
    printf("%d\n", mix(6));
    return 0;
}
