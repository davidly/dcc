/* Struct values that are not plain lvalues or direct calls: the result of a
 * call through a function pointer, a comma expression, an assignment, and a
 * pointer conditional chosen by a long or float condition. Each is used as a
 * member base, an initializer, an assignment source, an argument and a
 * discarded statement. */
#include <stdint.h>
#include <stdio.h>

struct S { int32_t a; int16_t c[3]; };

static int calls;
static struct S ga = { 10, { 1, 2, 3 } };
static struct S gb = { 20, { 4, 5, 6 } };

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

static int32_t take(struct S s) { return s.a * 2 + s.c[2]; }
static int32_t take2(struct S s, int32_t k, struct S t) { return s.a * k + t.c[2]; }

static void fnptr_members(struct S (*fp)(int32_t))
{
    printf("fp.a %ld\n", (long)fp(3).a);
    printf("fp.c %d\n", fp(4).c[2]);
    printf("(*fp).a %ld\n", (long)(*fp)(5).a);
    printf("calls %d\n", calls);
}

static void fnptr_values(struct S (*fp)(int32_t))
{
    struct S v;
    struct S arr[2];

    v = fp(6);
    printf("assign %ld %d\n", (long)v.a, v.c[2]);
    arr[0] = fp(7);
    arr[1] = (*fp)(8);
    printf("elems %ld %ld\n", (long)arr[0].a, (long)arr[1].a);
    printf("take %ld\n", (long)take(fp(9)));
    printf("take2 %ld\n", (long)take2(fp(2), 3, (*fp)(4)));
}

static void fnptr_discard(struct S (*fp)(int32_t))
{
    int before = calls;

    fp(1);
    (*fp)(2);
    printf("discard %d\n", calls - before);
}

static void fnptr_init(struct S (*fp)(int32_t))
{
    struct S v = fp(11);
    struct S w = (*fp)(12);

    printf("init %ld %ld\n", (long)v.a, (long)w.a);
}

static void arrow_cond(int32_t n, float f)
{
    printf("arrow %ld\n", (long)(n ? &ga : &gb)->a);
    printf("arrow c %d\n", (n > 1 ? &ga : &gb)->c[2]);
    printf("float %ld\n", (long)(f > 0.5f ? &ga : &gb)->a);
    printf("long %ld\n", (long)((int32_t)n * 100000L ? &ga : &gb)->c[1]);
}

static void comma_member(void)
{
    struct S a = { 5, { 7, 8, 9 } };

    printf("comma %ld\n", (long)(calls++, mk(4)).a);
    printf("comma lv %d\n", (calls++, a).c[1]);
    printf("comma nest %ld\n", (long)(calls++, (calls++, a)).a);
    printf("calls %d\n", calls);
}

static void comma_value(void)
{
    struct S a = { 5, { 7, 8, 9 } };
    struct S v = (calls++, a);
    struct S w;

    w = (calls++, mk(6));
    printf("comma v %ld w %ld %d\n", (long)v.a, (long)w.a, w.c[2]);
}

static void assign_member(int32_t n)
{
    struct S v;
    struct S a = { 1, { 2, 3, 4 } };
    struct S b = { 100, { 20, 30, 40 } };

    printf("assign a %ld\n", (long)(v = n ? a : b).a);
    printf("assign c %d\n", (v = b).c[2]);
    printf("v %ld %d\n", (long)v.a, v.c[0]);
}

static void assign_chain(void)
{
    struct S x;
    struct S y;
    struct S z = { 9, { 8, 7, 6 } };

    x = y = z;
    printf("chain %ld %ld %d\n", (long)x.a, (long)y.a, y.c[2]);
    x = (y = mk(13));
    printf("chain call %ld %ld\n", (long)x.a, (long)y.a);
}

static void nested(int32_t n, struct S (*fp)(int32_t))
{
    struct S a = { 3, { 1, 1, 1 } };

    printf("nest %ld\n", (long)(n ? (calls++, fp(n)) : a).a);
    printf("nest2 %ld\n", (long)(n > 5 ? fp(n) : (calls++, a)).a);
}

int main(void)
{
    struct S (*fp)(int32_t) = mk;

    fnptr_members(fp);
    fnptr_values(fp);
    fnptr_discard(fp);
    fnptr_init(fp);
    arrow_cond(1, 0.25f);
    arrow_cond(0, 0.75f);
    comma_member();
    comma_value();
    assign_member(1);
    assign_member(0);
    assign_chain();
    nested(2, fp);
    nested(7, fp);
    printf("calls %d\n", calls);
    return 0;
}
