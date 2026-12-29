/* An int is not kept in a byte on the strength of a value that a pointer taken
 * outside the analysed text, or a longjmp, can change (BUG-375). */
#include <setjmp.h>
#include <stdint.h>
#include <stdio.h>

jmp_buf env;

static void set(uint8_t *p, int v)
{
    *p = (uint8_t)v;
}

/* The address is taken before the int is declared. */
static int before(void)
{
    uint8_t m;
    uint8_t *p = &m;
    register int r;

    m = 9;
    m--;
    *p = 1;
    r = m - 5;
    return r;
}

static int param(uint8_t m)
{
    uint8_t *p = &m;
    register int r;

    m = 9;
    m--;
    *p = 1;
    r = m - 5;
    return r;
}

static int element(void)
{
    uint8_t m;
    uint8_t *p = &m;
    int a[3];

    m = 9;
    m--;
    set(p, 1);
    a[1] = m - 5;
    return a[1];
}

static int loop(void)
{
    uint8_t m;
    uint8_t *p = &m;
    register int r;

    r = 0;
    m = 9;
    while (m > 6) {
        m--;
        *p = 1;
        r = m - 5;
    }
    return r;
}

/* The address is taken after the block of the int, in a loop around it. */
static int after(void)
{
    uint8_t m;
    uint8_t other;
    uint8_t *p;
    int i;
    int sum;

    p = &other;
    sum = 0;
    for (i = 0; i < 2; i++) {
        {
            register int r;

            m = 9;
            m--;
            *p = 1;
            r = m - 5;
            sum += r;
        }
        p = &m;
    }
    return sum;
}

static int jump(void)
{
    uint8_t m;
    uint8_t other;
    uint8_t *p;
    int sum;

    p = &other;
    sum = 0;
again:
    {
        int a[3];

        m = 9;
        m--;
        set(p, 2);
        a[2] = m - 5;
        sum += a[2];
    }
    if (p == &other) {
        p = &m;
        goto again;
    }
    return sum;
}

/* A longjmp brings back a volatile local that was changed after the setjmp. */
static int back(void)
{
    register int r;
    volatile int m;

    r = 0;
    m = 9;
    m--;
    if (setjmp(env)) {
        r = m - 5;
        return r;
    }
    m = 3;
    longjmp(env, 1);
    return r;
}

/* A call or a longjmp changes the counter of a loop. */
static int count_up(int n)
{
    register int r;
    static int m;
    int k;

    if (n == 0) {
        m = k = 255;
        return k;
    }
    for (m = 0; m < 20; m++)
        if (n == 2)
            count_up(0);
    r = m;
    return r;
}

static int count_down(int n)
{
    register int r;
    static int m;
    int k;

    k = 9;
    k--;
    r = k - 7;
    m = 5;
    while (m--) {
        if (n)
            count_down(0);
        r = m;
        if (n)
            break;
    }
    return r;
}

static int count_first(int n)
{
    int a[2];
    static int m;

    a[1] = 1;
    m = 5;
    while (--m) {
        if (n)
            count_first(0);
        a[1] = m;
        if (n)
            break;
    }
    return a[1];
}

static int count_back(void)
{
    int a[2];
    volatile int m;
    int k;

    k = 9;
    k--;
    a[0] = k - 7;
    m = 5;
    while (m--)
        if (setjmp(env)) {
            a[1] = m;
            return a[1];
        }
    longjmp(env, 1);
    return a[0];
}

int main(void)
{
    printf("%d %d %d %d\n", before(), param(4), element(), loop());
    printf("%d %d %d\n", after(), jump(), back());
    printf("%d %d %d %d\n", count_up(2), count_down(1), count_first(1), count_back());
    return 0;
}
