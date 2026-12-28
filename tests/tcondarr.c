/* In `k ? p->v : la` both operands may be arrays: a member and an array
 * declared in a nested block decay to pointers to their elements. */
#include <stdio.h>
#include <stdint.h>

struct Pair {
    int8_t c;
    int32_t l;
};

struct Box {
    int16_t i;
    struct Pair pair[2];
    int32_t v[4];
};

static void show(int k)
{
    if (k >= 0) {
        int32_t la[4];
        struct Pair sa[3];
        struct Box b = { 7, { { 1, 2 }, { 3, 4 } }, { 10, 70001L, 70002L, 70003L } };
        struct Box *pb = &b;
        int i;

        for (i = 0; i < 4; i++)
            la[i] = 80000L + i;
        sa[1].l = 9;
        printf("%ld %ld\n", (long)(k ? pb->v : la)[1], (long)*((k ? la : pb->v) + 2));
        printf("%ld\n", (long)(k ? pb->pair : sa)[1].l);
    }
}

int main(void)
{
    show(0);
    show(1);
    return 0;
}
