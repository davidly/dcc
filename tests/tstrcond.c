/* Conditional expressions whose arms are struct values: lvalues, calls and
 * nested conditionals, used to initialize, assign, pass, return, copy into
 * aggregate initializers and select a member. */
#include <stdint.h>
#include <stdio.h>

struct S { int32_t a; int16_t c[3]; };

static int calls;
static struct S gs = { 40, { 4, 5, 6 } };

static struct S mk(int32_t n)
{
    struct S s;
    ++calls;
    s.a = n;
    s.c[0] = 1;
    s.c[1] = 2;
    s.c[2] = (int16_t)(n * 3);
    return s;
}

static int32_t take(struct S s) { return s.a + s.c[2]; }
static int32_t take2(struct S s, int32_t k, struct S t) { return s.a * k + t.c[2]; }
static struct S pick(int32_t n, struct S x, struct S y) { return n ? x : y; }
static struct S pickc(int32_t n) { return n > 1 ? mk(n) : n ? gs : mk(-1); }

static int32_t acc;
static struct S w = { 7, { 1, 2, 3 } };

static void nested(void)
{
    struct S nest = (calls > 100 ? w : (calls > 50 ? mk(9) : mk(8)));

    printf("nest %ld %d calls=%d\n", (long)nest.a, nest.c[2], calls);
}

static void loop(void)
{
    int32_t i;
    struct S v;

    for (i = 0; i < 4; ++i) {
        v = (i & 1) ? mk(i) : w;
        acc += v.a * 10 + v.c[2];
        v = i < 2 ? v : mk(v.a + 1);
        acc += v.a;
        w = i == 2 ? gs : w;
    }
    printf("acc %ld calls=%d w=%ld\n", (long)acc, calls, (long)w.a);
}

static void arguments(void)
{
    printf("take %ld\n", (long)take(acc > 0 ? w : mk(1)));
    printf("take2 %ld\n", (long)take2(acc < 0 ? w : mk(2), 3, acc ? mk(4) : w));
}

static void stores(void)
{
    struct S arr[2];

    arr[0] = acc ? mk(5) : w;
    arr[1] = acc ? w : mk(6);
    printf("arr %ld %ld calls=%d\n", (long)arr[0].a, (long)arr[1].a, calls);
}

static void initializers(void)
{
    struct S init[3] = { acc ? mk(11) : w, w, acc < 0 ? w : mk(12) };

    printf("init %ld %ld %ld\n", (long)init[0].a, (long)init[1].a, (long)init[2].a);
}

static void returns(void)
{
    int32_t first, second, third;

    printf("pick %ld %ld\n", (long)pick(1, w, gs).a, (long)pick(0, w, gs).a);
    first = pickc(5).a;
    second = pickc(1).a;
    third = pickc(0).a;
    printf("pickc %ld %ld %ld calls=%d\n", (long)first, (long)second, (long)third, calls);
}

static void conditions(void)
{
    float f = 0.5f;
    int32_t *p = &w.a;
    struct S a = p ? w : mk(1);
    struct S b = f > 1 ? w : mk(2);

    printf("cond kinds %ld %ld\n", (long)a.a, (long)b.a);
}

static void members(void)
{
    int32_t n = 3;

    printf("member %ld\n", (long)(n ? w : mk(5)).a);
    printf("member2 %d\n", (n < 0 ? w : mk(5)).c[2]);
}

static void tags(void)
{
    int32_t n = 3;
    float f = 0.5f;
    struct S { int16_t q; int16_t r; };
    struct S in = { 4, 5 }, o = { 6, 7 };
    struct S chosen = n ? in : o;

    printf("block tag %d %d\n", chosen.q, chosen.r);
    {
        struct S { int32_t big[2]; };
        struct S b1 = { { 1, 2 } }, b2 = { { 3, 4 } };
        struct S r = f ? b1 : b2;

        printf("inner tag %ld %ld %d\n", (long)r.big[0], (long)r.big[1], (int)sizeof(r));
    }
}

int main(void)
{
    nested();
    loop();
    arguments();
    stores();
    initializers();
    returns();
    conditions();
    members();
    tags();
    return 0;
}
