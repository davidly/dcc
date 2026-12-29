/* 255 structs, the most a program may have, with a local one without a tag,
 * which every pass over its function parses again (BUG-381). */
#include <stdio.h>
#include <stdint.h>

#define S(n) struct T##n { char c; };
#define TEN(n) S(n##0) S(n##1) S(n##2) S(n##3) S(n##4) S(n##5) S(n##6) S(n##7) S(n##8) S(n##9)
#define FIFTY(n) TEN(n##0) TEN(n##1) TEN(n##2) TEN(n##3) TEN(n##4)
FIFTY(1)
FIFTY(2)
FIFTY(3)
FIFTY(4)
FIFTY(5)
S(600) S(601) S(602)
struct Last { char c[9]; int16_t k; } last[2];

static int local(int n)
{
    struct { char c[9]; int16_t k; } a[2];

    a[0].k = 1;
    a[1].k = n;
    a[1].c[8] = 2;
    return a[0].k + a[1].k + a[1].c[8];
}

int main(void)
{
    struct Last *p = last;

    p++;
    p->k = 5;
    p->c[8] = 7;
    printf("%d %d %d\n", last[1].k, last[1].c[8], local(30));
    return 0;
}
