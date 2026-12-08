/* tvatyp.c - va_start/va_arg/va_end/va_copy on any va_list lvalue.
 *
 * The cursor need not be a plain local: it may be `*q` (a va_list passed by
 * pointer to a helper), a struct member, an array element, or a member
 * reached through a pointer. va_copy duplicates a cursor so both can be read
 * independently. Struct and pointer results are used in every context.
 */
#include <stdio.h>
#include <stdarg.h>
#include <stdint.h>
#include <limits.h>

/* A float variadic argument is promoted to double on the host; dcc has no
 * double and passes the float itself. */
#if INT_MAX > 32767
typedef double vaf;
#else
typedef float vaf;
#endif

struct P { int32_t a; int32_t b; };
struct H { int16_t k; va_list ap; };

static int32_t take(va_list *q)
{
    int32_t x = va_arg(*q, int32_t);
    int32_t y = va_arg(*q, int32_t);

    return x * 10 + y;
}

static int32_t via_pointer(int32_t n, ...)
{
    va_list ap;
    va_list *q = &ap;
    int32_t t;

    va_start(*q, n);
    t = take(q);
    t += va_arg(*q, int32_t);
    va_end(*q);
    return t;
}

static int32_t via_member(int32_t n, ...)
{
    struct H s;
    int32_t t, u;

    va_start(s.ap, n);
    t = va_arg(s.ap, int32_t);
    u = va_arg(s.ap, int32_t);
    va_end(s.ap);
    return t * 10 + u;
}

static int32_t via_element(int32_t n, ...)
{
    va_list aps[2];
    int32_t t;

    va_start(aps[1], n);
    t = va_arg(aps[1], int32_t);
    va_end(aps[1]);
    return t;
}

static int32_t via_arrow(int32_t n, ...)
{
    struct H s;
    struct H *pc = &s;
    int32_t t;

    va_start(pc->ap, n);
    t = va_arg(pc->ap, int32_t);
    va_end(pc->ap);
    return t;
}

static int32_t copied(int32_t n, ...)
{
    va_list ap, cp;
    int32_t first, again, rest;

    va_start(ap, n);
    first = va_arg(ap, int32_t);
    va_copy(cp, ap);
    rest = va_arg(ap, int32_t);
    again = va_arg(cp, int32_t);
    va_end(cp);
    va_end(ap);
    return first * 100 + rest * 10 + (again == rest);
}

static int32_t copied_member(int32_t n, ...)
{
    va_list ap;
    struct H s;
    int32_t a, b;

    va_start(ap, n);
    va_copy(s.ap, ap);
    a = va_arg(s.ap, int32_t);
    b = va_arg(ap, int32_t);
    va_end(s.ap);
    va_end(ap);
    return a == b ? a : -1;
}

static int32_t pointer_args(const char *tag, ...)
{
    va_list ap;
    va_list *q = &ap;
    int32_t sum = 0;
    const char *s;

    va_start(*q, tag);
    while ((s = va_arg(*q, const char *)) != 0)
        sum += *s;
    va_end(*q);
    return sum;
}

static int32_t deref_pointer(int32_t n, ...)
{
    va_list ap;
    int32_t v;
    int32_t w;

    va_start(ap, n);
    v = *va_arg(ap, int32_t *);
    w = va_arg(ap, struct P *)->a;
    va_end(ap);
    return v * 1000 + w;
}

static int32_t sum_p(struct P p)
{
    return p.a + p.b;
}

static int32_t structs(int32_t n, ...)
{
    va_list ap;
    va_list *q = &ap;
    struct P first;
    struct P second;
    int32_t t;

    va_start(ap, n);
    first = va_arg(*q, struct P);
    second = va_arg(ap, struct P);
    t = sum_p(va_arg(*q, struct P));
    t += va_arg(ap, struct P).a;
    va_end(ap);
    return first.a * 1000 + second.b * 100 + t;
}

static int32_t cursor_struct_init(int32_t n, ...)
{
    va_list ap;
    va_list *q = &ap;

    va_start(ap, n);
    {
        struct P v = va_arg(*q, struct P);

        va_end(ap);
        return v.a + v.b;
    }
}

static int32_t member_structs(int32_t n, ...)
{
    struct H s;
    struct P v;

    va_start(s.ap, n);
    v = va_arg(s.ap, struct P);
    va_end(s.ap);
    return v.a * 10 + v.b;
}

static int32_t wide_long(va_list *q) { return va_arg(*q, int32_t); }
static unsigned wide_unsigned(va_list *q) { return va_arg(*q, unsigned); }
static int wide_int(va_list *q) { return va_arg(*q, int); }
static float wide_float(va_list *q) { return (float)va_arg(*q, vaf); }
static int wide_byte(va_list *q) { return (unsigned char)va_arg(*q, int); }
static uint32_t wide_ulong(va_list *q) { return va_arg(*q, uint32_t); }
static struct P wide_struct(va_list *q) { return va_arg(*q, struct P); }

/* Every scalar width through every cursor shape: values above one byte, so a
 * one-byte read would show. */
static void wide(int32_t n, ...)
{
    va_list ap;
    va_list aps[2];
    struct H s;
    struct H t;
    struct H *pc = &t;
    struct P a, b, c, d;

    va_start(ap, n);
    va_start(s.ap, n);
    va_start(aps[1], n);
    va_start(pc->ap, n);
    printf("long %ld %ld %ld %ld\n", (long)wide_long(&ap), (long)va_arg(s.ap, int32_t),
           (long)va_arg(aps[1], int32_t), (long)va_arg(pc->ap, int32_t));
    printf("unsigned %u %u %u %u\n", wide_unsigned(&ap), va_arg(s.ap, unsigned),
           va_arg(aps[1], unsigned), va_arg(pc->ap, unsigned));
    printf("int %d %d %d %d\n", wide_int(&ap), va_arg(s.ap, int),
           va_arg(aps[1], int), va_arg(pc->ap, int));
    printf("float %d %d %d %d\n", (int)(wide_float(&ap) * 2.0f),
           (int)((float)va_arg(s.ap, vaf) * 2.0f), (int)((float)va_arg(aps[1], vaf) * 2.0f),
           (int)((float)va_arg(pc->ap, vaf) * 2.0f));
    printf("byte %d %d %d %d\n", wide_byte(&ap), (int)(unsigned char)va_arg(s.ap, int),
           (int)(unsigned char)va_arg(aps[1], int), (int)(unsigned char)va_arg(pc->ap, int));
    printf("ulong %lu %lu %lu %lu\n", (unsigned long)wide_ulong(&ap),
           (unsigned long)va_arg(s.ap, uint32_t), (unsigned long)va_arg(aps[1], uint32_t),
           (unsigned long)va_arg(pc->ap, uint32_t));
    a = wide_struct(&ap);
    b = va_arg(s.ap, struct P);
    c = va_arg(aps[1], struct P);
    d = va_arg(pc->ap, struct P);
    printf("struct %ld %ld %ld %ld %ld %ld %ld %ld\n", (long)a.a, (long)a.b, (long)b.a,
           (long)b.b, (long)c.a, (long)c.b, (long)d.a, (long)d.b);
    va_end(ap);
    va_end(s.ap);
    va_end(aps[1]);
    va_end(pc->ap);
}

int main(void)
{
    struct P p1 = { 4, 5 };
    struct P p2 = { 6, 7 };
    struct P p3 = { 8, 9 };
    struct P p4 = { 10, 11 };
    int32_t pv = 12;
    struct P wide_p = { 70000, -300 };

    printf("pointer %ld\n", (long)via_pointer(1, (int32_t)1, (int32_t)2, (int32_t)3));
    printf("member %ld\n", (long)via_member(1, (int32_t)3, (int32_t)4));
    printf("element %ld\n", (long)via_element(1, (int32_t)5));
    printf("arrow %ld\n", (long)via_arrow(1, (int32_t)6));
    printf("copy %ld\n", (long)copied(1, (int32_t)7, (int32_t)8));
    printf("copymember %ld\n", (long)copied_member(1, (int32_t)9));
    printf("strings %ld\n", (long)pointer_args("t", "A", "BC", "D", (const char *)0));
    printf("deref %ld\n", (long)deref_pointer(1, &pv, &p1));
    printf("structs %ld\n", (long)structs(1, p1, p2, p3, p4));
    printf("cursorinit %ld\n", (long)cursor_struct_init(1, p2));
    printf("memberstruct %ld\n", (long)member_structs(1, p3));
    wide(1, (int32_t)70000, (unsigned)65000, 1234, 2.5f, 300, (uint32_t)4000000000u,
         wide_p);
    return 0;
}
