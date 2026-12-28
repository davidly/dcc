/* Byte counters that live in memory: stepped by one in place at the end of the
 * loop and compared with constants, and word steps of plus or minus two. */
#include <stdio.h>
#include <stdint.h>

static int32_t total;
static uint8_t from = 250;

static void add(int16_t v) { total += v; }
static void show(const char *what) { printf("%s %ld\n", what, (long)total); total = 0; }

static void up(void)
{
    for (uint8_t i = 0; i < 5; i++) { int32_t q = total; add(i); total += q & 1; }
    show("up <");
    for (uint8_t i = 1; i <= 5; i++) { int32_t q = total; add(i); total += q & 1; }
    show("up <=");
    for (uint8_t i = from; i != 3; i++) { int32_t q = total; add(i); total += q & 1; }
    show("up wrap");
    for (uint8_t i = 200; i < 255; i++) { int32_t q = total; add(i); total += q & 1; }
    show("up 255");
    for (uint8_t i = from; i <= 254; i++) { int32_t q = total; add(i); total += q & 1; }
    show("up <= 254");
}

static void down(void)
{
    for (uint8_t i = 5; i > 0; i--) { int32_t q = total; add(i); total += q & 1; }
    show("down >");
    for (uint8_t i = 5; i >= 1; i--) { int32_t q = total; add(i); total += q & 1; }
    show("down >=");
    for (uint8_t i = 2; i < 250; i--) { int32_t q = total; add(i); total += q & 1; }
    show("down wrap");
    for (uint8_t i = 255; i >= 251; i--) { int32_t q = total; add(i); total += q & 1; }
    show("down 255");
}

static void with_sign(void)
{
    for (int8_t i = -3; i < 3; i++) { int32_t q = total; add(i); total += q & 1; }
    show("signed up");
    for (int8_t i = 2; i > -4; i--) { int32_t q = total; add(i); total += q & 1; }
    show("signed down");
}

/* The old value is still needed after the step. */
static void previous(void)
{
    uint8_t last = 9;

    for (uint8_t i = 0; i < 6; last = i, i++) { int32_t q = total; add(last * 10 + i); total += q & 1; }
    add(last);
    show("previous");
    for (uint8_t i = 0, j = 9; i < j; i++, j--) { int32_t q = total; add(i * j); total += q & 1; }
    show("pair");
}

static void nested(int16_t n)
{
    for (int16_t k = 0; k < n; k++) {
        uint8_t i = 0;

        do {
            if (i == 2)
                continue;
            for (uint8_t j = i; j < 4; ++j) { int32_t q = total; add(i + j * k); total += q & 1; }
        } while (++i < 4);
        add(i);
    }
    show("nested");
}

static int16_t step_down(int16_t n) { return n - 1; }
static int16_t step_down2(int16_t n) { return n - 2; }
static int16_t step_minus(int16_t n) { return n + -1; }
static int16_t step_minus2(int16_t n) { return n - -2; }
static int step_test(int16_t n, int32_t w) { total = w; if (n - 1) return 1; if (n - 2 < 0) return 2; return 3; }

int main(void)
{
    up();
    down();
    with_sign();
    previous();
    nested(3);
    printf("%d %d %d %d\n", step_down(0), step_down2(1), step_minus(256), step_minus2(255));
    printf("%d %d %d\n", step_test(1, 5), step_test(2, 6), step_test(0, 7));
    return 0;
}
