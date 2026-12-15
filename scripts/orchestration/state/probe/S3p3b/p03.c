/* compound literals, statement-expression-like constructs, comma expressions */
#include <stdio.h>

struct P { int x, y; };

static int sum(const int *a, int n)
{
    int i, s = 0;
    for (i = 0; i < n; i++)
        s += a[i];
    return s;
}

static int cl(int k)
{
    struct P p = (struct P){ k, k + 1 };
    int s = sum((int[]){ 1, 2, 3, 4 }, 4);
    const struct P *q = &(struct P){ p.y, p.x };

    if (k > 3) {
        int t = sum((int[3]){ k, k, k }, 3);
        s += t;
    }
    for (int i = 0; i < 2; i++)
        s += sum((int[]){ i, i + 1 }, 2);
    return s + q->x + (p.x, p.y);
}

int main(void)
{
    printf("%d\n", cl(5));
    return 0;
}
