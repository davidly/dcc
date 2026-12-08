/* A function returning a pointer to a function, declared inside a function body
 * (BUG-103): the declaration keeps the enclosing locals, declares the global
 * function that is defined at file scope, and can be called through. Covers a
 * plain, a typedef'd and a typedef-parameter form, a declaration among other
 * declarators, a nested block, an ordinary function-pointer local beside it, and a `const` or
 * `register` prototype parameter that must not reach the next declarator. */
#include <stdio.h>
#include <stdint.h>

typedef int16_t (*unary_fn)(int16_t);
typedef int16_t word_t;

static int16_t inc(int16_t x) { return x + 1; }
static int16_t dbl(int16_t x) { return x * 2; }

static int16_t (*pick(int16_t k))(int16_t)
{
    return k ? dbl : inc;
}

static unary_fn choose(word_t k)
{
    return k > 1 ? dbl : inc;
}

static int32_t (*wide(int16_t k))(int32_t, int32_t)
{
    (void)k;
    return 0;
}

static int16_t run(int16_t seed)
{
    int16_t a = seed;
    int16_t b = 7;
    int16_t (*pick(int16_t))(int16_t);
    int16_t r = pick(0)(a);
    int16_t (*fp)(int16_t) = pick(1);

    return (int16_t)(a * 100 + b * 10 + r + fp(b));
}

static int16_t run2(int16_t seed)
{
    int16_t a = seed;
    unary_fn (*unused)(word_t) = 0;
    unary_fn choose(word_t), alias = inc;
    int16_t b = choose(2)(a);

    (void)unused;
    return (int16_t)(a * 10 + b + alias(a));
}

/* A qualifier or storage class on a prototype parameter must not leak into
 * the declarators that follow in the same declaration. */
static int16_t (*cq(const int16_t k))(int16_t) { return k ? inc : 0; }
static int16_t (*rq(register int16_t k))(int16_t) { return k ? 0 : inc; }

static int16_t run3(void)
{
    int16_t (*cq(const int16_t))(int16_t), z = 3;
    int16_t (*rq(register int16_t))(int16_t), w = 5, *pw = &w;

    z = 4;
    *pw += z;
    return (int16_t)(z * 10 + w + (cq(0) == 0) + rq(0)(z));
}

int main(void)
{
    int16_t a = 5;
    int16_t b = 7;
    int16_t (*pick(int16_t))(int16_t);
    int16_t r = pick(0)(a);

    printf("%d %d %d\n", (int)a, (int)b, (int)r);
    printf("%d %d %d\n", (int)run(3), (int)run2(4), (int)run3());
    {
        int32_t (*wide(int16_t))(int32_t, int32_t);
        int16_t inner = 9;

        printf("%d %d\n", (int)inner, wide(1) == 0);
    }
    printf("%d\n", (int)pick(1)(a));
    return 0;
}
