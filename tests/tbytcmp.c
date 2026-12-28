/* A byte against a byte constant is compared by its low byte alone, whether
   the comparison is signed or not. Every operator is checked over all byte
   values, and a negative int against a sizeof must stay unsigned. */
#include <stdint.h>
#include <stdio.h>

static uint16_t sum;
static void hit(uint8_t v) { sum = (uint16_t)(sum * 31u + v + 1u); }

static void param0(uint8_t v)
{
    if (v < 0) hit(0);
    if (v < 1) hit(1);
    if (v < 15) hit(2);
    if (v < 127) hit(3);
    if (v < 128) hit(4);
    if (v < 254) hit(5);
    if (v < 255) hit(6);
    if (v < 256) hit(7);
}

static void local0(int n)
{
    while (n > 0) {
        char pad[16];
        uint8_t v = (uint8_t)(n * 7);
        pad[0] = (char)v;
        if (v < 0) hit(0);
        if (v < 1) hit(1);
        if (v < 15) hit(2);
        if (v < 127) hit(3);
        if (v < 128) hit(4);
        if (v < 254) hit(5);
        if (v < 255) hit(6);
        if (v < 256) hit(7);
        if (v < sizeof(pad) - 1) hit(20);
        if (v < sizeof(pad)) hit(21);
        if ((v & 31) < 9) hit(22);
        sum += (uint16_t)(v < 100) + (uint16_t)pad[0];
        --n;
    }
}

static void param1(uint8_t v)
{
    if (v <= 0) hit(0);
    if (v <= 1) hit(1);
    if (v <= 15) hit(2);
    if (v <= 127) hit(3);
    if (v <= 128) hit(4);
    if (v <= 254) hit(5);
    if (v <= 255) hit(6);
    if (v <= 256) hit(7);
}

static void local1(int n)
{
    while (n > 0) {
        char pad[16];
        uint8_t v = (uint8_t)(n * 7);
        pad[0] = (char)v;
        if (v <= 0) hit(0);
        if (v <= 1) hit(1);
        if (v <= 15) hit(2);
        if (v <= 127) hit(3);
        if (v <= 128) hit(4);
        if (v <= 254) hit(5);
        if (v <= 255) hit(6);
        if (v <= 256) hit(7);
        if (v <= sizeof(pad) - 1) hit(20);
        if (v <= sizeof(pad)) hit(21);
        if ((v & 31) <= 9) hit(22);
        sum += (uint16_t)(v <= 100) + (uint16_t)pad[0];
        --n;
    }
}

static void param2(uint8_t v)
{
    if (v > 0) hit(0);
    if (v > 1) hit(1);
    if (v > 15) hit(2);
    if (v > 127) hit(3);
    if (v > 128) hit(4);
    if (v > 254) hit(5);
    if (v > 255) hit(6);
    if (v > 256) hit(7);
}

static void local2(int n)
{
    while (n > 0) {
        char pad[16];
        uint8_t v = (uint8_t)(n * 7);
        pad[0] = (char)v;
        if (v > 0) hit(0);
        if (v > 1) hit(1);
        if (v > 15) hit(2);
        if (v > 127) hit(3);
        if (v > 128) hit(4);
        if (v > 254) hit(5);
        if (v > 255) hit(6);
        if (v > 256) hit(7);
        if (v > sizeof(pad) - 1) hit(20);
        if (v > sizeof(pad)) hit(21);
        if ((v & 31) > 9) hit(22);
        sum += (uint16_t)(v > 100) + (uint16_t)pad[0];
        --n;
    }
}

static void param3(uint8_t v)
{
    if (v >= 0) hit(0);
    if (v >= 1) hit(1);
    if (v >= 15) hit(2);
    if (v >= 127) hit(3);
    if (v >= 128) hit(4);
    if (v >= 254) hit(5);
    if (v >= 255) hit(6);
    if (v >= 256) hit(7);
}

static void local3(int n)
{
    while (n > 0) {
        char pad[16];
        uint8_t v = (uint8_t)(n * 7);
        pad[0] = (char)v;
        if (v >= 0) hit(0);
        if (v >= 1) hit(1);
        if (v >= 15) hit(2);
        if (v >= 127) hit(3);
        if (v >= 128) hit(4);
        if (v >= 254) hit(5);
        if (v >= 255) hit(6);
        if (v >= 256) hit(7);
        if (v >= sizeof(pad) - 1) hit(20);
        if (v >= sizeof(pad)) hit(21);
        if ((v & 31) >= 9) hit(22);
        sum += (uint16_t)(v >= 100) + (uint16_t)pad[0];
        --n;
    }
}

static void param4(uint8_t v)
{
    if (v == 0) hit(0);
    if (v == 1) hit(1);
    if (v == 15) hit(2);
    if (v == 127) hit(3);
    if (v == 128) hit(4);
    if (v == 254) hit(5);
    if (v == 255) hit(6);
    if (v == 256) hit(7);
}

static void local4(int n)
{
    while (n > 0) {
        char pad[16];
        uint8_t v = (uint8_t)(n * 7);
        pad[0] = (char)v;
        if (v == 0) hit(0);
        if (v == 1) hit(1);
        if (v == 15) hit(2);
        if (v == 127) hit(3);
        if (v == 128) hit(4);
        if (v == 254) hit(5);
        if (v == 255) hit(6);
        if (v == 256) hit(7);
        if (v == sizeof(pad) - 1) hit(20);
        if (v == sizeof(pad)) hit(21);
        if ((v & 31) == 9) hit(22);
        sum += (uint16_t)(v == 100) + (uint16_t)pad[0];
        --n;
    }
}

static void param5(uint8_t v)
{
    if (v != 0) hit(0);
    if (v != 1) hit(1);
    if (v != 15) hit(2);
    if (v != 127) hit(3);
    if (v != 128) hit(4);
    if (v != 254) hit(5);
    if (v != 255) hit(6);
    if (v != 256) hit(7);
}

static void local5(int n)
{
    while (n > 0) {
        char pad[16];
        uint8_t v = (uint8_t)(n * 7);
        pad[0] = (char)v;
        if (v != 0) hit(0);
        if (v != 1) hit(1);
        if (v != 15) hit(2);
        if (v != 127) hit(3);
        if (v != 128) hit(4);
        if (v != 254) hit(5);
        if (v != 255) hit(6);
        if (v != 256) hit(7);
        if (v != sizeof(pad) - 1) hit(20);
        if (v != sizeof(pad)) hit(21);
        if ((v & 31) != 9) hit(22);
        sum += (uint16_t)(v != 100) + (uint16_t)pad[0];
        --n;
    }
}

static void negative(int x)
{
    while (x < 0) {
        char buf[16];
        signed char s = (signed char)x;
        buf[0] = 1;
        printf("%d %d %d ", x < sizeof(buf) - 1, x < sizeof(buf), x > sizeof(buf) - 1);
        printf("%d %d %d\n", s < sizeof(buf), s < 15, x < 15);
        x += 100 + buf[0];
    }
}

int main(void)
{
    int i;

    sum = 0;
    for (i = 0; i < 256; ++i) param0((uint8_t)i);
    printf("%u ", (unsigned)sum);
    sum = 0;
    local0(256);
    printf("%u\n", (unsigned)sum);
    sum = 0;
    for (i = 0; i < 256; ++i) param1((uint8_t)i);
    printf("%u ", (unsigned)sum);
    sum = 0;
    local1(256);
    printf("%u\n", (unsigned)sum);
    sum = 0;
    for (i = 0; i < 256; ++i) param2((uint8_t)i);
    printf("%u ", (unsigned)sum);
    sum = 0;
    local2(256);
    printf("%u\n", (unsigned)sum);
    sum = 0;
    for (i = 0; i < 256; ++i) param3((uint8_t)i);
    printf("%u ", (unsigned)sum);
    sum = 0;
    local3(256);
    printf("%u\n", (unsigned)sum);
    sum = 0;
    for (i = 0; i < 256; ++i) param4((uint8_t)i);
    printf("%u ", (unsigned)sum);
    sum = 0;
    local4(256);
    printf("%u\n", (unsigned)sum);
    sum = 0;
    for (i = 0; i < 256; ++i) param5((uint8_t)i);
    printf("%u ", (unsigned)sum);
    sum = 0;
    local5(256);
    printf("%u\n", (unsigned)sum);
    negative(-1);
    negative(-300);
    return 0;
}
