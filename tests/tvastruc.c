/* Check struct values read by va_arg, struct values used as elements of an
 * automatic struct or struct array initializer, an enum defined in a for
 * initializer, and a struct initializer with side effects inside a loop. */
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>

struct p2 { int32_t a, b; };
struct c3 { int8_t a, b, c; };
struct c1 { int8_t a; };
struct w1 { int16_t a; };
struct m { int32_t a; int16_t b; };
struct o { struct m in; int16_t c; struct m two[2]; };
struct u { int16_t k; struct m in; };
union un { struct m x; int32_t y; };
typedef struct m M;

static int32_t take(struct p2 s) { return s.a * 3 + s.b; }

static int32_t va_members(int32_t n, ...)
{
    va_list ap;
    int32_t r = 0;

    va_start(ap, n);
    r += va_arg(ap, struct p2).a;
    r += va_arg(ap, int32_t);
    r += take(va_arg(ap, struct p2));
    r += va_arg(ap, struct c3).b;
    r += va_arg(ap, struct c1).a;
    r += va_arg(ap, struct w1).a;
    r += va_arg(ap, int);
    r += va_arg(ap, int32_t);
    va_end(ap);
    return r;
}

static int32_t va_loop(int32_t n, ...)
{
    va_list ap;
    int32_t r = 0;
    struct p2 q;

    va_start(ap, n);
    while (n-- > 0) {
        q = va_arg(ap, struct p2);
        r += q.a * 2 + q.b;
    }
    va_end(ap);
    return r;
}

static int32_t va_decl(const char *fmt, ...)
{
    va_list ap;
    int32_t r = 0;

    va_start(ap, fmt);
    for (; *fmt; ++fmt) {
        if (*fmt == 'p') {
            struct p2 q = va_arg(ap, struct p2);
            r += q.a + q.b;
        } else if (*fmt == 'i')
            r += va_arg(ap, int);
        else if (*fmt == 'l')
            r += (int32_t)va_arg(ap, long);
    }
    va_end(ap);
    return r;
}

static struct m g = { 100, 200 };

static struct m mk(int32_t a, int16_t b)
{
    struct m r;

    r.a = a;
    r.b = b;
    return r;
}

static int32_t sum(const struct m *p, int n)
{
    int32_t t = 0;
    int i;

    for (i = 0; i < n; ++i)
        t += p[i].a * 10 + p[i].b;
    return t;
}

static int32_t value_elements(void)
{
    struct m v = { 3, 4 };
    struct m w = { 5, 6 };
    struct m *pv = &w;
    struct m src[2] = { { 9, 8 }, { 7, 6 } };
    struct m arr[2] = { v, { 7, 8 } };
    struct m brr[3] = { { 1, 2 }, v, { 11, 12 } };
    struct m crr[4] = { *pv, mk(21, 22), g, src[1] };
    struct m drr[3] = { v, w };
    struct m err[3] = { [2] = v, [0] = w };
    struct m typed[3] = { (M){ 1, 2 }, v, (M){ 5, 6 } };
    struct m grouped[2] = { (v), (struct m){ 8, 9 } };
    struct o oo = { v, 5, { w, { 1, 2 } } };
    struct o o2 = { { 1, 2 }, 3, { { 4, 5 }, v } };
    struct u uu = { 1, w };
    struct u u2[2] = { { 1, v }, { 2, w } };
    union un un1 = { v };
    struct m flat[3] = { 1, 2, 3, 4, 5, 6 };
    int x = 5;
    struct m casts[2] = { (int)x, (int16_t)7, (int32_t){ 9 }, (x + 1) };
    int32_t r = 0;
    int i;

    r += sum(arr, 2) + sum(brr, 3) + sum(crr, 4) + sum(drr, 3);
    r += sum(err, 3) + sum(typed, 3) + sum(grouped, 2) + sum(flat, 3);
    r += sum(casts, 2);
    r += sum(&oo.in, 1) + oo.c + sum(oo.two, 2) + sum(&o2.in, 1);
    r += sum(o2.two, 2) + sum(&uu.in, 1) + sum(&u2[0].in, 1);
    r += sum(&u2[1].in, 1) + sum(&un1.x, 1);
    for (i = 0; i < 2; ++i) {
        struct m lp[2] = { { i, i }, w };
        struct m lq[2] = { src[i], v };

        r += sum(lp, 2) * 3 + sum(lq, 2);
    }
    return r;
}

enum { K = 100 };

static int32_t for_init_enum(int32_t x)
{
    int32_t r = 0;
    int32_t i;

#ifdef DCC_HOST_VALIDATE_PRELUDE_H
    {
        enum loop_enum { K = 3, L };
        for (enum loop_enum e = K; e < L + x; e++)
#else
    for (enum { K = 3, L } e = K; e < L + x; e++)
#endif
        r += e + K;
#ifdef DCC_HOST_VALIDATE_PRELUDE_H
    }
#endif
    r += K;
    for (i = 0; i < x; i++) {
#ifdef DCC_HOST_VALIDATE_PRELUDE_H
        {
            enum loop_enum { A = 2, B = A * 2 };
            for (enum loop_enum e = A; e < B; e++)
#else
        for (enum { A = 2, B = A * 2 } e = A; e < B; e++)
#endif
            r += e * A + B;
#ifdef DCC_HOST_VALIDATE_PRELUDE_H
        }
#endif
        r += K;
    }
#ifdef DCC_HOST_VALIDATE_PRELUDE_H
    {
        enum loop_enum { P = 5, Q };
        for (enum loop_enum e = P; e < Q + x; e++) {
#else
    for (enum { P = 5, Q } e = P; e < Q + x; e++) {
#endif
        int32_t P2 = e;

        {
            int32_t Q = 7;
            r += Q + P2 + P;
        }
        r += (int32_t)sizeof(int32_t[Q]);
    }
#ifdef DCC_HOST_VALIDATE_PRELUDE_H
    }
#endif
    return r;
}

static int32_t decl_side_effects(void)
{
    struct p2 data[3] = { { 1, 2 }, { 3, 4 }, { 5, 6 } };
    struct p2 *pp = data;
    int32_t r = 0;
    int i;

    for (i = 0; i < 3; ++i) {
        struct p2 q = *pp++;

        r = r * 10 + q.a + q.b;
    }
    return r + (int32_t)(pp - data);
}

int main(void)
{
    struct p2 u = { 3, 4 }, w = { 5, 6 };
    struct c3 c = { 1, 2, 3 };
    struct c1 d = { 9 };
    struct w1 e = { 7 };

    printf("%ld\n", (long)va_members(0, u, (int32_t)100, w, c, d, e, 4,
                                     (int32_t)77));
    printf("%ld\n", (long)va_loop(2, u, w));
    printf("%ld\n", (long)va_decl("pipl", u, 10, w, 1000L));
    printf("%ld\n", (long)value_elements());
    printf("%ld\n", (long)for_init_enum(2));
    printf("%ld\n", (long)decl_side_effects());
    return 0;
}
