/* Byte shifts to the right, comparisons of pointers with null as values, and
 * values that change places on the way into a loop. */
#include <stdio.h>
#include <stdint.h>

static uint8_t gb;
static int8_t gs;
char *gp;
static uint16_t sum;

static void add(uint16_t v) { sum = (uint16_t)(sum * 31u + v); }

static uint16_t masked(int16_t a) { return (uint16_t)((a & 0xf3) >> 2); }
static int16_t wide(uint8_t a, uint8_t b) { return ((a | b) >> 3) - 40; }
static uint8_t mixed(uint8_t a) { return (uint8_t)(~a >> 1); }
static int16_t minus(uint8_t a) { return (a - 200) >> 1; }

static void shifts(uint8_t v)
{
    int8_t s = (int8_t)v;

    add(v >> 1); add(v >> 2); add(v >> 3); add(v >> 4);
    add(v >> 5); add(v >> 6); add(v >> 7);
    add((uint16_t)(s >> 1)); add((uint16_t)(s >> 3)); add((uint16_t)(s >> 6));
    gb = v; gb >>= 1; add(gb); gb >>= 2; add(gb); gb >>= 3; add(gb);
    gs = s; gs >>= 1; add((uint8_t)gs); gs >>= 3; add((uint8_t)gs);
    add(masked(v)); add((uint16_t)wide(v, 17)); add(mixed(v)); add((uint16_t)minus(v));
}

int is_null(void) { return gp == 0; }
int not_null(void) { return gp != 0; }
int null_left(const int *p) { return 0 == p; }
int counted(char *p, char *q) { return (p == 0) * 2 + (q != 0); }
int by_not(char *p) { return !p; }

static int gcd(int a, int b)
{
    while (b != 0) {
        int t = a % b;
        a = b;
        b = t;
    }
    return a;
}

static int swaps(int a, int b, int n)
{
    while (n-- > 0) {
        int t = a;
        a = b;
        b = t;
        if (a > b)
            a -= 3;
    }
    return a * 100 + b;
}

static int fib(int n)
{
    int a = 0, b = 1, c;

    for (; n > 0; --n) {
        c = a + b;
        a = b;
        b = c;
    }
    return a;
}

static int turn(int a, int b, int c, int n)
{
    while (n--) {
        int t = a;
        a = b;
        b = c;
        c = t;
    }
    return a * 100 + b * 10 + c;
}

int main(void)
{
    int16_t i;
    char here;

    for (i = 0; i < 256; ++i)
        shifts((uint8_t)i);
    printf("%u\n", sum);
    printf("%d %d %d ", is_null(), not_null(), by_not(gp));
    gp = &here;
    printf("%d %d %d\n", is_null(), not_null(), by_not(gp));
    printf("%d %d ", null_left(0), null_left((const int *)&i));
    printf("%d %d %d %d\n", counted(0, 0), counted(0, gp), counted(gp, 0), counted(gp, gp));
    printf("%d %d %d\n", gcd(1071, 462), swaps(7, 9, 5), swaps(-7, 9, 4));
    printf("%d %d %d\n", fib(20), turn(1, 2, 3, 4), turn(1, 2, 3, 6));
    return 0;
}
