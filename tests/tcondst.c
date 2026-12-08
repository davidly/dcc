/* Struct-valued conditional expressions: as an assignment source, as a call
 * argument, nested, with function-call and comma operands, and with va_arg
 * operands (`n ? va_arg(ap, struct S8) : va_arg(ap, struct S8)`). */
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>

struct S8 { int32_t a, b; };
struct S3 { int8_t x, y, z; };

static int32_t take8(struct S8 s) { return s.a * 3 + s.b; }
static int32_t take3(struct S3 s) { return s.x * 100 + s.y * 10 + s.z; }
static int32_t take2(int16_t k, struct S8 s, struct S8 t) { return k + s.a - t.b; }

static struct S8 mk8(int32_t a, int32_t b)
{
    struct S8 r;

    r.a = a;
    r.b = b;
    return r;
}

static struct S3 mk3(int8_t x, int8_t y, int8_t z)
{
    struct S3 r;

    r.x = x;
    r.y = y;
    r.z = z;
    return r;
}

static int32_t assign_source(int n)
{
    struct S8 p = { 1, 2 };
    struct S8 q = { 30, 40 };
    struct S8 r;

    r = n ? p : q;
    return r.a * 100 + r.b;
}

static int32_t assign_calls(int n)
{
    struct S8 r;
    struct S3 t;

    r = n ? mk8(5, 6) : mk8(7, 8);
    t = n > 1 ? mk3(1, 2, 3) : mk3(4, 5, 6);
    return r.a * 1000 + r.b * 100 + take3(t);
}

static int32_t call_args(int n)
{
    struct S8 p = { 1, 2 };
    struct S8 q = { 30, 40 };

    return take8(n ? p : q) + take2(n, n ? p : q, !n ? p : q) +
           take8(n > 1 ? mk8(9, 8) : q);
}

static int32_t nested(int n, int m)
{
    struct S8 p = { 1, 2 };
    struct S8 q = { 30, 40 };
    struct S8 r = { 500, 600 };

    return take8(n ? (m ? p : q) : (m ? r : p)) + take8(n ? p : m ? q : r);
}

static int32_t comma_operands(int n)
{
    struct S8 p = { 1, 2 };
    struct S8 q = { 30, 40 };
    int k = 0;

    return take8(n ? (k++, p) : (k += 2, q)) * 10 + k;
}

static int32_t va_conditional(int n, ...)
{
    va_list ap;
    int32_t r = 0;
    struct S8 s;

    va_start(ap, n);
    s = n ? va_arg(ap, struct S8) : va_arg(ap, struct S8);
    r += s.a * 10 + s.b;
    r += take8(n ? va_arg(ap, struct S8) : va_arg(ap, struct S8));
    r += take8(n > 1 ? va_arg(ap, struct S8) : va_arg(ap, struct S8));
    va_end(ap);
    return r;
}

int main(void)
{
    struct S8 a = { 2, 3 };
    struct S8 b = { 4, 5 };

    printf("%d %d\n", (int)assign_source(1), (int)assign_source(0));
    printf("%d %d %d\n", (int)assign_calls(0), (int)assign_calls(1), (int)assign_calls(2));
    printf("%d %d %d\n", (int)call_args(0), (int)call_args(1), (int)call_args(2));
    printf("%d %d %d %d\n", (int)nested(0, 0), (int)nested(0, 1), (int)nested(1, 0),
           (int)nested(1, 1));
    printf("%d %d\n", (int)comma_operands(0), (int)comma_operands(1));
    printf("%d\n", (int)va_conditional(0, a, b, a));
    printf("%d\n", (int)va_conditional(1, a, b, b));
    printf("%d\n", (int)va_conditional(2, b, a, a));
    return 0;
}
