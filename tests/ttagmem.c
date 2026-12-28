#include <stdio.h>
#include <stdint.h>

/* A member reached through a block-local pointer takes its type from that
 * pointer, also when the block declares a tag with a field of the same name. */

struct A { int8_t c; int32_t l; };

static int32_t deref(int k)
{
    int32_t sum = 0;

    if (k) {
        struct A a = { 3, 70001L };
        struct A *p = &a;
        struct A **pp = &p;

        sum += (*pp)->l;
        sum += (*(pp + 0))->c;
        (*pp)->l += 5;
        {
            struct T { int8_t q; struct A *l; char c[3]; } t;

            t.q = 1;
            t.l = p;
            sum += t.q + (*pp)->l + t.l->l;
        }
    }
    return sum;
}

static int32_t elements(int k)
{
    int32_t sum = 0;

    if (k) {
        struct A a = { 4, 80002L };
        struct A *q[2];

        q[0] = q[1] = &a;
        sum += (*q)->l + (*(q + k))->c;
        {
            enum { two = 2 };
            struct A { char *l; int32_t c; } b = { "xy", 90003L };

            sum += b.c + b.l[1] + two + (*q)->l;
        }
    }
    return sum;
}

static int32_t choose(int k)
{
    int32_t sum = 0;

    if (k) {
        struct A a = { 5, 100003L };
        struct A *p = &a;
        struct A **pp = &p;
        union U { int32_t c; uint8_t l[4]; } u;

        u.c = 0x01020304L;
        sum = (k > 1 ? p : *pp)->l + (k ? *pp : p)->c + u.l[0];
    }
    return sum;
}

static int32_t nested_member(int k)
{
    int32_t sum = 0;

    if (k) {
        enum { c = 3 };
        struct { struct { int16_t y; } in; int16_t c; } q;

        q.in.y = 20;
        q.c = 4;
        sum = q.c * 10 + c + q.in.y;
    }
    return sum;
}

int main(void)
{
    printf("%ld\n", (long)deref(1));
    printf("%ld\n", (long)elements(1));
    printf("%ld %ld\n", (long)choose(1), (long)choose(2));
    printf("%ld\n", (long)nested_member(1));
    return 0;
}
