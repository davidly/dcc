/* Functions as arguments and results: the name of a function that returns a
 * struct, where no prototype says what it becomes (BUG-452), and pointers to
 * functions that return a pointer to an array (BUG-453). */
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>

typedef struct { int8_t c; int16_t v; } S;
typedef S Fn(int16_t);
typedef Fn *F;
typedef int32_t (*Long)(int32_t);

static S one(int16_t x) { S s; s.c = 1; s.v = x + 1; return s; }
static S two(int16_t x) { S s; s.c = 2; s.v = x * 2; return s; }
static int32_t add(int32_t x) { return x + 1; }
static int32_t mul(int32_t x) { return x * 3; }

F pick[2] = { one, two };
Long ops[2] = { add, mul };
int16_t rows[2][3] = { { 1, 2, 3 }, { 4, 5, 6 } };

static int16_t (*row(int16_t i))[3] { return rows + i; }
int16_t (*(*glob)(int16_t))[3] = row;
struct R { int16_t (*(*f)(int16_t i))[3]; int16_t n; };

static int16_t old(f, n) F f; int16_t n; { return f(n).v; }
static int16_t cell(int16_t (*(*f)(int16_t))[3], int16_t n) { return (*f(1))[n]; }

static int16_t many(int16_t n, ...)
{
    va_list ap;
    int16_t sum = 0;

    va_start(ap, n);
    while (n-- > 0) {
        F f = va_arg(ap, F);
        sum = sum * 10 + f(n).c;
    }
    va_end(ap);
    return sum;
}

int main(void)
{
    F f = two;
    Long *v[2];
    int16_t (*(*local)(int16_t i))[3] = row;
    struct R r;
    int16_t i = 1;

    v[0] = v[1] = ops + 1;
    r.f = row;
    printf("%d %d %d\n", old(one, 5), old(*f, 6), old(*pick[0], 7));
    printf("%d %d\n", old(i ? two : one, 8), old((0, one), 9));
    printf("%d\n", many(4, one, two, *f, &one));
    printf("%d %d %d\n", (*local(0))[1], (*glob(1))[2], (*r.f(1))[0]);
    printf("%d %d\n", cell(row, 1), local == row);
    printf("%ld %ld\n", (long)(*1[v])(70000), (long)(*0[1[v]])(50000));
    return 0;
}
