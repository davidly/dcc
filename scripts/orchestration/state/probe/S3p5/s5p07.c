/* register int i, j (BUG-110), nested counters, shadowing, arrays, goto/do/switch */
#include <stdio.h>

int g[40];

int r1(void)
{
    register int i, j;
    int t = 0;

    for (i = 0; i < 10; i++)
        for (j = 0; j < 10; j++)
            t += i + j;
    return t;
}

int r2(void)
{
    int t = 0;

    for (register int i = 0, j = 5; i < 10; i++, j--)
        t += i * j;
    return t;
}

int r3(void)
{
    int t = 0;

    for (int i = 0; i < 10; i++)
        for (int i = 0; i < 5; i++)
            t += i;
    return t;
}

int r4(void)
{
    int t = 0;
    int i;

    for (i = 0; i < 10; i++) {
        int i;
        i = 7;
        t += i;
    }
    return t;
}

int r5(void)
{
    register int a, b, c;
    int t = 0;

    a = 1;
    b = 2;
    c = 3;
    t = a + b + c;
    return t;
}

int r6(void)
{
    int t = 0;
    int i;

    for (i = 0; i < 10; i++) {
        t += i;
        if (t > 20)
            goto out;
    }
out:
    return t;
}

int r7(void)
{
    int t = 0;
    int i;

    i = 0;
    do {
        t += i;
        i++;
    } while (i < 200);
    return t;
}

int r8(void)
{
    int t = 0;
    int i;

    for (i = 0; i <= 255; i++)
        t += i;
    return t;
}

int r9(void)
{
    int t = 0;
    int i;

    for (i = 0; i < 10; i++)
        t += g[i + 1] + g[i * 2];
    for (i = 10; i > 0; i--)
        t += g[i];
    return t;
}

int r10(int n)
{
    int t = 0;
    int a[20];
    int i;

    for (i = 0; i < 20; i++)
        a[i] = i;
    switch (n) {
    case 1:
        t = a[3];
        break;
    default:
        t = a[n];
        break;
    }
    return t;
}

int r11(void)
{
    int t = 0;
    int a[20];
    int i;
    int *p;

    for (i = 0; i < 20; i++)
        a[i] = i;
    p = &a[0];
    t = *(p + 3);
    return t;
}

int main(void)
{
    printf("%d\n", r1() + r2() + r3() + r4() + r5() + r6() + r7() + r8() + r9() + r10(3) + r11());
    return 0;
}
