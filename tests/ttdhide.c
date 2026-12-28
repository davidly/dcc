/* An object that hides a typedef name is an expression, not a type name, and
 * the typedef is back when the object's scope ends. */
#include <stdio.h>
#include <stdint.h>

typedef int32_t T;

typedef struct { int16_t m; } Node;

static void out(int32_t v) { printf("%ld\n", (long)v); }

/* A parameter hides the typedef only in its own prototype or function. */
int32_t twice(T T), bytes[sizeof(T)];
T after_prototype = 70001L;
int32_t twice(T T) { return T * 2; }
T after_function = 70002L;

/* The specifiers of a declaration come before the name it declares. */
static void named_like_type(void)
{
    static int32_t cells[3] = { 70003L, 70004L, 70005L };

    { Node Node = { 7 }; out(Node.m); Node.m += (Node.m) + 1; out(Node.m); }
    { T; T q = 9; out(q); }
    { Node *Node = 0; out(Node == 0); }
    { T *T = cells; out(T[1]); out(*(T) + 1); }
    { T T[2] = { 5, 6 }; out(T[1] + (int32_t)(sizeof T / sizeof T[0])); }
    { T q = 5, T = 70006L; out(q + T); }
    { static T T = 200; T++; out(T); }
    { T (*T)[3] = &cells; out(T == &cells); }
    for (T T = 0; T < 3; T++)
        out((T) - 1);
    for (T a = 1, T = 3; a < T; a++)
        out(a);
}

static void in_block(void)
{
    {
        uint8_t T = 4;

        out((T) + 1);
        out((T) - 1);
        out((int32_t)sizeof(T));
        T *= 2;
        out(T);
    }
    { T q = 70000L; out(q); out((int32_t)sizeof(T)); }
}

static void as_parameter(uint8_t T)
{
    out((T) + 1);
    out((T) - 1);
}

static void after_parameter(T T)
{
    T = T * 2;
    out((T) - 1);
}

static void in_function(void)
{
    uint8_t T = 9;

    out((T) + 1);
    { out((T) - 1); }
}

static void in_for(int k)
{
    int32_t s = 0;

    if (k)
        for (uint8_t T = 1; T < 5; ++T) {
            s += (T) + 1;
            s += sizeof T;
            s += (T) - 1;
        }
    { T q = 70000L; out(s + q); }
    out((T)-1);
}

static void nested(void)
{
    typedef uint8_t T;
    T a = 250;

    a += 10;
    {
        int16_t T = 300;

        out((T) + a);
        { typedef int16_t T; T b = -5; out(b); }
        out((T) - a);
    }
    out((int32_t)sizeof(T));
}

int main(void)
{
    in_block();
    as_parameter(6);
    after_parameter(40000L);
    in_function();
    in_for(1);
    nested();
    named_like_type();
    out(twice(after_prototype) + after_function + (int32_t)sizeof bytes);
    return 0;
}
