/* labels and goto in nested loops and blocks */
#include <stdio.h>

static int nested(int n)
{
    int i, j, acc = 0;

    for (i = 0; i < n; i++) {
        for (j = 0; j < n; j++) {
            if (i * j > 20)
                goto done;
            if (j == 3)
                goto next_i;
            acc += i + j;
        }
next_i:
        acc++;
    }
done:
    return acc;
}

static int backward(int n)
{
    int k = 0;

again:
    k += n;
    if (k < 100) {
        {
            int t = k;
            if (t & 1)
                goto again;
        }
        goto again;
    }
    return k;
}

static int multi(int a)
{
    int r = 0;

    if (a == 0)
        goto l0;
    if (a == 1)
        goto l1;
    goto l2;
l0:
    r = 10;
    goto out;
l1:
    r = 20;
    goto out;
l2:
    r = 30;
out:
    while (r > 0) {
        r -= 7;
        if (r == 3)
            goto fin;
    }
fin:
    return r;
}

int main(void)
{
    printf("%d %d %d\n", nested(5), backward(3), multi(1));
    return 0;
}
