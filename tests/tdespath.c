#include <stdio.h>

static int grid[3][2] = { [1][1] = 51, [2] = { 22, 29 }, [0][0] = 15 };
static int sparse[1][4] = { { [2] = 17, [0] = 5 } };

struct inner { int x; int y; };
struct outer { struct inner p; int q[3]; };
static struct outer record = { .p.y = 11, .q[1] = 8, .q[2] = 50 };

union variant { int scalar; int array[2]; };
static union variant choice = { .array = { 19, 23 } };
static union variant indexed = { .array[1] = 7 };
typedef unsigned int row[2];

struct bits { int word; unsigned int flag : 3; };
struct pair { struct bits a; int next; };
static struct pair elided = { 1, 5, 27 };

static int sparse_local(int overwrite)
{
    unsigned char values[5] = { [4] = 40, [2] = 20 };
    volatile unsigned char *bytes = values;
    int result = bytes[0] + bytes[1] + bytes[3] + bytes[2] + bytes[4];

    if (overwrite) {
        bytes[0] = 6;
        bytes[1] = 12;
        bytes[3] = 24;
    }
    return result;
}

int main(void)
{
    const row local = { [1] = 156 };
    int first = sparse_local(1);
    printf("%d %d %d %d %d %d\n", grid[0][0], grid[0][1], grid[1][0],
           grid[1][1], grid[2][0], grid[2][1]);
    printf("%d %d %d %d\n", sparse[0][0], sparse[0][1], sparse[0][2], sparse[0][3]);
    printf("%u %u\n", local[0], local[1]);
    printf("%d %d %d %d %d\n", record.p.x, record.p.y,
           record.q[0], record.q[1], record.q[2]);
    printf("%d %d %d %d %d\n", choice.array[0], choice.array[1],
           indexed.array[1], (int)elided.a.flag, elided.next);
    printf("%d %d\n", first, sparse_local(0));
    return 0;
}
