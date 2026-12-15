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
T10(10) T10(11) T10(12)

static int total(int x)
{
    return 0
        CT10(1) CT10(2) CT10(3) CT10(4) CT10(5) CT10(6) CT10(7) CT10(8) CT10(9)
        CT10(10) CT10(11) CT10(12);
}

int main(void)
{
    printf("%d\n", total(1));
    return 0;
}
