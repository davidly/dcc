#include <stdint.h>
#include <stdio.h>

/* The enum constants the inner loops hide make the frame scan reject the outer
 * loop, whose locals still need storage of their own beside the spills. */
uint16_t table[4] = { 1, 2, 3, 4 };
int limit = 0;

static uint32_t scaled(uint32_t a) { return a * 3U + 1U; }

static uint32_t sum(int c)
{
    uint32_t total = 93U;
    uint16_t *row = table;

    {
        uint8_t pass = 0;

        do {
            pass++;
            if ((int32_t)(row[c & 3] + (scaled(row[c & 3]) != table[table[0] & 3])) < (int32_t)limit)
                limit++;
            total += pass;
        } while (pass < 5);
    }
    for (int16_t j = 0; j < 2; j++) {
        enum { m = 21, n = 14 };

        for (unsigned char n = 0; n < 3; n++)
            total += n + j;
    }
    return total ^ (uint32_t)row[1];
}

int main(void)
{
    printf("%lu\n", (unsigned long)sum(3));
    return 0;
}
