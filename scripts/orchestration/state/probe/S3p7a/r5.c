#include <stdio.h>

struct Item {
    unsigned short length;
    unsigned short kind;
};

static struct Item items[2];

static int blk(struct Item **table)
{
    int index;

    for (index = 0; index < 2; ++index) {
        struct Item *item = table[index];
        if (item)
            table[index] = item + 1;
    }
    return table[1] == &items[1];
}

static int fn(struct Item **table)
{
    int index;
    struct Item *item;

    for (index = 0; index < 2; ++index) {
        item = table[index];
        if (item)
            table[index] = item + 1;
    }
    return table[1] == &items[1];
}

int main(void)
{
    struct Item *t[2];

    t[0] = 0;
    t[1] = &items[0];
    printf("%d ", blk(t));
    t[0] = 0;
    t[1] = &items[0];
    printf("%d\n", fn(t));
    return 0;
}
