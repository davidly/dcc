/* Names and types that are decided where the code is made: steps through
 * pointers to pointers, string subscripts with the index first, struct
 * results in block objects, locals of inline bodies, and volatile objects
 * that share an initializer. */
#include <stdint.h>
#include <stdio.h>

struct R { int16_t a, b, c; };
typedef int16_t Fn(int16_t);
typedef Fn *F;
enum { TWO = 2 };

static struct R global_r;

/* 1: the row comes from a pointer, so a step has the size of the element. */
static int16_t step8(char **v, int16_t i, int16_t j) { return v[i][j] + i[v][j]; }
static int32_t step32(int32_t **v, int16_t i, int16_t j) { v[i][j] += 7; return v[i][j] - *(v[i] + j) + v[i][j + 1]; }
static int16_t steprow(struct R (*v[])[2], int16_t i, int16_t j) { return v[i][0][j].b + (*v[i])[j].c; }

/* 2 */
static int16_t strings(int16_t k)
{
    struct { char c; uint8_t u; int16_t w; } s;
    char c;
    _Bool b;
    uint8_t last;

    s.c = 1["ab\0c"];
    s.u = TWO["ab\0c"];
    s.w = 0["\377x"];
    last = 3["abc"];
    b = 2["ab\0c"];
    if ((c = 2["ab\0c"]))
        return -1;
    return s.c + s.u + s.w + b + last + (c = k["xyz"]) + (c = 1["a"]);
}

/* 3 */
static struct R make(int16_t a) { struct R r; r.a = a; r.b = a * 2; r.c = -a; return r; }
static struct R swap(struct R r) { struct R t; t.a = r.c; t.b = r.a; t.c = r.b; return t; }
static struct R from(struct R *p) { struct R t; t.a = p->b; t.b = p->c; t.c = p->a; return t; }
static int16_t results(int16_t n, struct R (*fp)(int16_t))
{
    int16_t sum = 0;

    while (n-- > 0) {
        struct R r;
        static struct R kept;

        r = make(n);
        r = swap(r);
        r = from(&r);
        sum += r.a * 100 + r.b * 10 + r.c;
        kept = fp(n + 1);
        {
            struct R r, q;

            q = r = fp(n + 3);
            r = swap((r = make(r.a), r));
            sum += r.a + q.b + kept.c;
        }
        global_r = (r = from(&kept), r);
        sum += global_r.a - r.b;
    }
    return sum;
}

/* 4 */
static int16_t twice(int16_t x) { return x * 2; }
static inline int16_t pair(int16_t x) { struct { int16_t lo, hi; } t; t.lo = x; t.hi = x + 1; return t.lo * t.hi; }
static inline int16_t one(int16_t x) { int16_t t = twice(x); return t * t + x; }
static inline int16_t word(int16_t x) { struct { int16_t v; } t = { 5 }; t.v += x; return t.v; }
static inline int16_t branch(int16_t x) { int16_t *p = &x; if (*p > 3) { int16_t y = *p; return y + 1; } return *p; }
static inline int16_t deref(F f) { Fn *l = f; return (*l)(3) + (**l)(4) + l(5); }
static inline int16_t same(F f) { F l = f; return (l == twice) + (int16_t)sizeof((*l)(3)) + (&*l == f); }
static inline int16_t loop(int16_t x) { int16_t s = 0; for (; x > 0; --x) { int16_t s2 = x; s += s2; } return s; }
static inline int16_t outer(int16_t x) { struct R *r = &global_r; r->a = x; return r->a + global_r.a; }

static inline int16_t size(int16_t x) { return x + (int16_t)sizeof(struct { int16_t a; int16_t b; }); }
static inline int16_t listed(int16_t x) { enum { LO = 1, HI } t = x; return t + HI; }

/* 5 */
static int16_t shared(int16_t n)
{
    int16_t i;

    for (i = 0; i < 1; ++i) { int16_t j = (i = 5); n += j; }
    for (i = 0; i < 2; ++i) { volatile int16_t j = 1; n += j; j = n; }
    for (i = 0; i < 2; ++i) { volatile _Bool j = i; n = n * 2 + j; }
    for (i = 0; i < 2; ++i) { int16_t j = (i += 2); n += j; }
    return n;
}

static int16_t nested(int16_t n)
{
    int16_t i = 0;

    for (; i;) { uint8_t j = i; n += j; }
    { volatile uint8_t j = 0; if (i) j = 0; { volatile uint8_t j = n; } n += j; }
    return n;
}

int main(void)
{
    static int32_t l0[3] = { 1, 70000, -3 }, l1[3] = { 100000, 5, 6 };
    static struct R rows[2][2] = { { { 1, 2, 3 }, { 4, 5, 6 } }, { { 7, 8, 9 }, { 10, 11, 12 } } };
    char *names[2];
    int32_t *longs[2];
    struct R (*tables[2])[2];

    names[0] = "first"; names[1] = "second";
    longs[0] = l0; longs[1] = l1;
    tables[0] = rows + 1; tables[1] = rows;
    printf("%d %d\n", step8(names, 0, 3), step8(names, 1, 5));
    printf("%ld %ld\n", (long)step32(longs, 0, 1), (long)step32(longs, 1, 0));
    printf("%d %d\n", steprow(tables, 0, 1), steprow(tables, 1, 0));
    printf("%d %d\n", strings(0), strings(2));
    printf("%d\n", results(3, make));
    printf("%d %d %d %d %d\n", pair(6), one(4), word(8), branch(2), branch(9));
    printf("%d %d %d %d\n", deref(twice), same(twice), loop(5), outer(21));
    printf("%d %d\n", size(1), listed(4));
    printf("%d %d\n", shared(1), nested(1));
    return 0;
}
