#include <stdio.h>
#include <stdint.h>

static unsigned char *bytes = (unsigned char[4]){ 255, 1 };
static long *word = &(long){ -70000L, };
static uint32_t wide_values[] = { 0, 0xffffffffUL };

struct pair { int a; int b; };
static struct { long word; } widened;
union value { int word; char byte; };
static union value words[] = { { 12 }, { 75 } };

static int read_word();

static int read_word(value)
    union value value;
{
    return value.word;
}

static int next(int *value)
{
    return ++*value;
}

static long local_literals(int value)
{
    unsigned long *array = (unsigned long[3]){ 0x80000001UL, next(&value) };
    int field = ((struct pair){ next(&value), ((struct pair){ 5, 8 }).b }).b;
    return (array[0] == 0x80000001UL) + array[1] + array[2] + field + value;
}

static int branch_literal(int value)
{
    if (((struct pair){ value, 2 }).a) {
        int *item = &(int){ value + 1 };
        const int extra = sizeof(char);
        return *item + extra;
    }
    return 9;
}

static int reversed_compare(void)
{
    return (3["'.Zv\305JP"] < 100) + 2 * (~(1[wide_values] + 8U) == 0xfffffff8UL);
}

static int compound_bound(int value)
{
    unsigned char saved = (unsigned char)(value * 13);
    int entries[(((struct pair){ value, -2 }).a & 3) + 4];
    entries[0] = 7;
    return saved + entries[0] + (int)(sizeof entries / sizeof entries[0]);
}

int main(void)
{
    bytes[1] += 2;
    *word += 3;
    widened.word = 4["Lh:i" "4$"];
    printf("%u %u %u %ld %ld %d %d %d %ld %d %d\n", (unsigned)bytes[0], (unsigned)bytes[1],
           (unsigned)bytes[3], *word, local_literals(10),
           branch_literal(4), branch_literal(0), read_word(words[1]), widened.word,
           reversed_compare(), compound_bound(6));
    return 0;
}
