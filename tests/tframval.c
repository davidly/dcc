/* Frame-slot value reuse, signed-byte equality and small constant scaling.
 * Each result is also computed the long way through volatile storage. */
#include <stdio.h>

static signed char cells[8] = { 0, 1, -1, 127, -128, 5, -5, 1 };
static volatile int sink;
static int calls;

static void bump(int *cell) { *cell += 3; ++calls; }
static int peek(int *cell) { return *cell; }
static int next(void) { return ++calls; }

static int same_cell(int a, int b)
{
    int left = cells[a];
    int right = cells[b];
    next();
    return left == right;
}

static int differs(int a, signed char piece) { return cells[a] != -piece; }

static int classify(int a)
{
    int piece = cells[a];
    int kind = 0;
    next();
    if (piece == 0) kind |= 1;
    if (!piece) kind |= 2;
    if (piece > 0) kind |= 4;
    if (piece < 0) kind |= 8;
    return kind;
}

static int scale(int x) { return 2 * x + x * 2 + 4 * x; }

/* The address leaves the frame: every call must see and may change it. */
static int escaped(int seed)
{
    int cell = seed;
    int before = cell;
    bump(&cell);
    before += cell;
    cell = 7;
    before += peek(&cell);
    cell = 9;
    return before + peek(&cell);
}

static int through_array(int n)
{
    int slot[3];
    int *at = &slot[n - 1];
    slot[0] = 10;
    slot[1] = 20;
    slot[2] = 30;
    at[1] = 5;
    return slot[0] + slot[1] + slot[2];
}

/* A value known on entry changes on the back edge. */
static int loop(int limit)
{
    int i = 0, total = 0, last = 0;
    while (i < limit) {
        total += last;
        last = i;
        if (i & 1) next();
        ++i;
    }
    return total * 100 + last;
}

static int joined(int flag, int x)
{
    int y = x;
    int z = 4;
    if (flag) { y = x + 1; next(); }
    else z = 6;
    return y * z;
}

static long wide(int x)
{
    long a = x;
    long b = 0;
    next();
    if (x > 2) b = a;
    return a + b * 2;
}

int main(void)
{
    int i, j;
    for (i = 0; i < 8; ++i) {
        int row = 0;
        for (j = 0; j < 8; ++j) row = row * 2 + same_cell(i, j);
        printf("%d: %d %d %d %d\n", i, row, classify(i),
               differs(i, 1), differs(i, -5));
    }
    for (i = -3; i < 4; i += 3)
        printf("%d %d %d %d %ld\n", scale(i), scale(i * 1000), joined(i & 1, i),
               escaped(i), wide(i));
    printf("%d %d %d\n", loop(0), loop(1), loop(9));
    printf("%d %d\n", through_array(0 + 1), through_array(2));
    sink = calls;
    printf("%d\n", sink);
    return 0;
}
