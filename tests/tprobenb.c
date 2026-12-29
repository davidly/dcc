/* A narrowed array or register scalar of a nested block looks ahead over the
 * rest of its block: tags and functions declared there must not disturb the
 * declaration it belongs to. */
#include <stdint.h>
#include <stdio.h>

static int tags(int n)
{
    int sum = 0;

    {
        enum { K = 5 } k = K, x[K];
        x[0] = K;
        {
            enum { L = 3, M } m = M;
            struct Q { int8_t a[L]; } q = { { 1, 2, 3 } };
            x[1] = L;
            sum += n + m + q.a[2] + x[1] + (int)(sizeof x / sizeof x[0]);
        }
        sum += k + x[0];
    }
    {
        int x[sizeof(struct R { int8_t a[4]; })];
        struct R r = { { 7 } };
        x[3] = 9;
        { union U { int8_t a; int16_t b; } u; u.b = 11; sum += u.b; }
        sum += x[3] + r.a[0] + (int)(sizeof x / sizeof x[0]);
    }
    return sum;
}

static int functions(int n)
{
    int sum = 0;

    {
        int x[4];
        x[0] = 2;
        { int16_t late(int16_t); sum += late((int16_t)n) + x[0]; }
    }
    {
        register int k;
        int32_t wide(int16_t), w;
        k = 3;
        { extern int8_t byte(int8_t); sum += byte(5) + k; }
        w = wide(7);
        sum += (int)(w / 1000);
    }
    return sum;
}

/* The function comes first here and the tag after it. */
static int both(int n)
{
    int sum = 0;

    {
        int d[3];
        { int16_t late(int16_t); enum { X = 1 }; sum += late((int16_t)n) + X; }
        { int8_t byte(int8_t); struct V { int8_t a; } v = { 6 }; sum += byte(1) + v.a; }
        d[2] = sum;
        sum += d[2];
    }
    return sum;
}

int16_t late(int16_t a) { return (int16_t)(a * 3); }
int32_t wide(int16_t a) { return a * 10000L; }
int8_t byte(int8_t a) { return (int8_t)-a; }

int main(void)
{
    printf("%d\n", tags(2));
    printf("%d\n", functions(4));
    printf("%d\n", both(4));
    return 0;
}
