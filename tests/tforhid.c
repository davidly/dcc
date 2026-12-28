#include <stdbool.h>
#include <stdio.h>
#include <stdint.h>

/* A for-init variable that hides an object of another type is read, stepped
 * and converted as its own type. */

struct S { int16_t in; int16_t r[2]; };

struct S st = { 1, { 2, 3 } };
int8_t arr[4] = { 1, 2, 3, 4 };
float fl = 2.5f;
int32_t cell = 77;
int32_t *ptr = &cell;
int32_t wide = 9;
uint8_t narrow = 200;
uint16_t level = 65000U;
bool flag = true;
int8_t a[4] = { 5, 6, 7, 8 };

static int32_t over_struct(void)
{
    int32_t s = 0;

    for (int16_t st = 0; st < 4; st++)
        s += st * 2 + a[st];
    return s + st.in;
}

static int32_t over_array(void)
{
    int32_t s = 0;

    for (int32_t arr = 0; arr < 4; arr += 1)
        s += arr + 70000L;
    return s + arr[3];
}

static int32_t over_float(int k)
{
    int32_t s = 0;

    if (k)
        for (uint8_t fl = 0; fl < 4; ++fl) {
            if (fl == 1)
                continue;
            s += fl * 2 + a[fl];
        }
    return s + (int32_t)fl;
}

static int32_t over_pointer(void)
{
    int32_t s = 0;

    for (int8_t ptr = 0; ptr < 4; ptr = ptr + 1) {
        if (ptr == 2)
            ptr = 3;
        s += ptr > 1 ? ptr : -ptr;
    }
    return s + *ptr;
}

static int32_t over_wider(void)
{
    int32_t s = 0;

    for (uint8_t wide = 250; wide != 2; wide++)
        s += wide;
    return s + wide;
}

static int32_t over_wider_local(int k)
{
    int32_t s = 0;
    int32_t z = 100000L;

    if (k)
        for (int8_t z = 3; z > -3; z--) {
            s += z;
            {
                int8_t *z = a;

                s += z[1];
            }
        }
    return s + z;
}

static int32_t over_narrower(void)
{
    int32_t s = 0;

    for (int32_t narrow = 70000L; narrow < 70003L; narrow++)
        s += narrow;
    return s + narrow;
}

/* A declaration in the body that names nothing like the variable leaves its
 * uses alone. */
static int32_t beside_tags(void)
{
    int32_t s = 0;

    for (int16_t st = 0; st < 3; st++) {
        enum { two = 2 };

        s += st + two;
    }
    for (int16_t ptr = 0; ptr < 3; ptr++) {
        struct { int16_t q; } y;

        y.q = 3;
        s += ptr + y.q;
    }
    for (int16_t arr = 0; arr < 3; arr++) {
        _Static_assert(sizeof(int8_t) == 1, "one byte");
        s += arr;
    }
    for (int16_t st = 0; st < 3; st++) {
        struct { int16_t q; } st = { 5 };

        s += st.q;
    }
    return s;
}

static int32_t over_signs(void)
{
    int32_t s = 0;

    for (int16_t level = -3; level < 2; level++)
        s = s * 3 + level / 2 + (level < 0 ? 100 : 0);
    for (int16_t narrow = -3; narrow < 2; narrow++)
        s = s * 3 + (narrow >> 1);
    for (int16_t flag = -3; flag < 40; flag += 20) {
        s += flag;
        flag ^= 1;
    }
    return s + level + narrow + flag;
}

int main(void)
{
    printf("%ld %ld\n", (long)over_struct(), (long)over_array());
    printf("%ld %ld\n", (long)over_float(1), (long)over_pointer());
    printf("%ld %ld\n", (long)over_wider(), (long)over_wider_local(1));
    printf("%ld\n", (long)over_narrower());
    printf("%ld %ld\n", (long)beside_tags(), (long)over_signs());
    return 0;
}
