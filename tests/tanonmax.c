/* Every function-local anonymous struct stays one struct definition however
 * often the compiler re-parses the function, so a few dozen such functions
 * do not exhaust the 256-entry struct table. */
#include <stdio.h>

#define F(n) \
    static int f##n(int x) \
    { \
        struct { int a; int b; } s; \
        s.a = x; \
        s.b = n; \
        return s.a + s.b; \
    }
#define T10(p) F(p##0) F(p##1) F(p##2) F(p##3) F(p##4) \
               F(p##5) F(p##6) F(p##7) F(p##8) F(p##9)
#define C(n) + f##n(x)
#define CT10(p) C(p##0) C(p##1) C(p##2) C(p##3) C(p##4) \
                C(p##5) C(p##6) C(p##7) C(p##8) C(p##9)

T10(1) T10(2) T10(3) T10(4) T10(5) T10(6) T10(7) T10(8) T10(9)
T10(10) T10(11) T10(12) T10(13) T10(14) T10(15) T10(16) T10(17) T10(18)

static int total(int x)
{
    return 0
        CT10(1) CT10(2) CT10(3) CT10(4) CT10(5) CT10(6) CT10(7) CT10(8) CT10(9)
        CT10(10) CT10(11) CT10(12) CT10(13) CT10(14) CT10(15) CT10(16)
        CT10(17) CT10(18);
}

int main(void)
{
    printf("%d\n", total(1));
    return 0;
}
