/* A prototype parameter may be named like a typedef. */
#include <stdio.h>
#include <stdint.h>
typedef int32_t T;
typedef uint8_t U;
typedef struct { int16_t m; T (*cb)(T T, U U[2]); } R;
typedef T (*F)(T T, U);
T add(T a, U b) { return a + b; }
T sum(T a, U *b) { return a + b[0] + b[1]; }
T (*fp)(T T, U U) = add;
T (*tab[2])(T T, U) = {add, add};
T run(T (*f)(T T, U U), T x) { T T = 5; return f(x, 3) + T; }
typedef struct { int16_t m; int32_t n; } Q;
Q r2 = {1, 70000L};
T seventy = 70000L;
static U y = 255;
T g(void) { return seventy - 1; }
U h(U a) { a++; return a; }
T sub(T a, U b) { return a - b; }
T (*pick(int T))(T T, U U);
T (*pick2(T (*f)(T, U), int n))(T T, U U) { return n ? f : sub; }
T (*pick(int T))(T T, U U) { return T ? add : sub; }
int main(void)
{
    printf("%ld %ld %ld %ld\n", (long)pick(1)(70000L, 3), (long)pick(0)(70000L, 3), (long)pick2(add, 1)(5L, 6), (long)pick2(add, 0)(5L, 6));
    R r = {1, sum}; U u[2] = {4, 5}; F f = fp; T x = 70000L;
    int32_t (*loc)(T T, U U) = add; T y = 2;
    printf("%ld %ld %ld\n", (long)fp(x, (U)300), (long)tab[1](x, 2), (long)run(add, x));
    printf("%ld %ld %ld %ld\n", (long)r.cb(x, u), (long)f(x, 1), (long)loc(y, 9), (long)((T (*)(T T, U U))fp)(x, 7));
    { T (*in)(U, T U); T z = 80000L; in = 0; printf("%ld %d\n", (long)z, in == 0); }
    y++; printf("%ld %ld %d %ld\n", (long)(seventy + y), (long)g(), h(y), (long)r2.n);
    return 0;
}
