/* Static function-pointer locals: a plain pointer, a typedef'd pointer, an
 * array of pointers and a struct-returning pointer, at function level and in
 * nested blocks; initialised and zero-initialised, persisting across calls. */
#include <stdint.h>
#include <stdio.h>

typedef int (*op_t)(int, int);
struct V { int16_t x, y; };

static int add(int a, int b) { return a + b; }
static int sub(int a, int b) { return a - b; }
static int32_t wide(void) { return 100000L; }
static struct V pair(int16_t k)
{
    struct V v;

    v.x = k;
    v.y = (int16_t)(k + 1);
    return v;
}

static int plain(int n)
{
    static int (*fp)(int, int) = add;

    if (n == 2)
        fp = sub;
    return fp(10, n);
}

static int typedefd(int n)
{
    static op_t q = sub;

    if (n == 2)
        q = add;
    return q(10, n);
}

static int table(int i)
{
    static int (*tab[2])(int, int) = { add, sub };

    return tab[i](20, 5);
}

static int zeroed(int set)
{
    static int (*z)(int, int);

    if (set)
        z = add;
    return z != 0 ? z(1, 2) : -1;
}

static int nested(int n)
{
    int r = 0;

    {
        static int (*fp)(int, int) = add;
        static op_t pair_ops[2] = { add, sub };

        if (n == 2)
            fp = sub;
        r = fp(7, n) + pair_ops[n & 1](9, 1);
    }
    return r;
}

static int32_t wide_ptr(void)
{
    static int32_t (*w)(void) = wide;

    return w() + 1;
}

static int struct_ptr(int16_t k)
{
    static struct V (*mk)(int16_t) = pair;

    return mk(k).x * 10 + mk(k).y;
}

int main(void)
{
    int a, b, c;

    a = plain(1); b = plain(2); c = plain(1);
    printf("plain %d %d %d\n", a, b, c);
    a = typedefd(1); b = typedefd(2); c = typedefd(1);
    printf("typedef %d %d %d\n", a, b, c);
    a = table(0); b = table(1);
    printf("table %d %d\n", a, b);
    a = zeroed(0); b = zeroed(1); c = zeroed(0);
    printf("zeroed %d %d %d\n", a, b, c);
    a = nested(1); b = nested(2); c = nested(1);
    printf("nested %d %d %d\n", a, b, c);
    printf("wide %ld\n", (long)wide_ptr());
    printf("struct %d\n", struct_ptr(4));
    return 0;
}
