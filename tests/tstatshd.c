#include <stdint.h>
#include <stdio.h>

static uint16_t words[4] = { 10, 20, 30, 40 };
static uint8_t bytes[4] = { 7, 11, 13, 17 };

static int32_t shadow_store(void)
{
    static int32_t index = 255;
    {
        uint32_t index;
        index = 1;
        words[index & 3] = 77;
    }
    words[index & 3] = 127;
    return index;
}

static int shadow_pointer(void)
{
    static int8_t end = -2;
    int total = 0;
    int steps = 0;
    {
        uint8_t *p = bytes;
        uint8_t *end = bytes + 4;
        while (p != end && steps < 4) {
            total += *p++;
            ++steps;
        }
        total += p == end;
    }
    return total + end;
}

static unsigned nested_byte(void)
{
    unsigned result;
    {
        uint8_t value = 7;
        {
            uint8_t value;
            value = 3;
        }
        result = value;
    }
    return result;
}

static unsigned long nested_pointer(void)
{
    unsigned long storage[4] = { 0xffffffffUL, 0, 0, 0 };
    if (1) {
        {
            unsigned long *p = storage;
            unsigned long *end = storage + 4;
            *p = 1;
            {
                signed char p = 2;
            }
        }
    } else {
        int unused = 1;
    }
    return storage[0];
}

int main(void)
{
    printf("%d\n", (int)shadow_store());
    printf("%u %u\n", (unsigned)words[1], (unsigned)words[3]);
    printf("%d\n", shadow_pointer());
    printf("%u %lu\n", nested_byte(), nested_pointer());
    return 0;
}
