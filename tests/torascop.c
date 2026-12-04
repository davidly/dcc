#include <stdio.h>

struct item { int value; };

static int scoped_tag(int n)
{
    struct item outer = { n };
    int total = outer.value;
    {
        struct item { long x, y; } inner = { 28, 2 };
        total += (int)(inner.x + inner.y) + (sizeof(inner) == 2 * sizeof(long));
    }
    {
        union item { long x; enum { extra = 3 } y; } inner = { 4 };
        total += (int)inner.x + extra;
    }
    return total + (sizeof(struct item) == sizeof(int));
}

static int switch_with_vla(int i)
{
    int values[("abc"[i & 3] & 3) + 4];
    int result = 0;
    values[i] = 7;
    switch (i) {
        case 2: result = (int)(sizeof values / sizeof values[0]); break;
        default: result = 10; break;
    }
    (i)[values] += result;
    return values[i];
}

static int large_frame(int n)
{
    volatile char padding[160];
    char array[n];
    padding[159] = 3;
    array[n - 1] = padding[159];
    return (int)sizeof array + array[n - 1];
}

static int bool_update(void)
{
    _Bool flag = 0;
    _Bool *pointer = &flag;
    int result;
    *pointer += 256;
    result = *pointer;
    *pointer <<= 8;
    result = result * 10 + *pointer;
    ++*pointer;
    result = result * 10 + flag;
    --*pointer;
    return result * 10 + flag;
}

static int through_pointer(int value)
{
    int *pointer = &value;
    int **indirect = &pointer;
    return (*(*(*&indirect))) % 31;
}

static long fixed_rows(int row, short value)
{
    long result;
    {
        long grid[(2L & 3) + 8][4] = {{0}};
        grid[row][3] = value;
        result = grid[row][3] + grid[0][0];
    }
    return result;
}

struct shadow { long a, b, c, d; };
static struct shadow shadowed[2];

static int vla_shadows_global(int n)
{
    int result;
    {
        short shadowed[(n & 1) + 2];
        int i;
        for (i = 0; i < 2; i++)
            shadowed[1] = 5;
        result = shadowed[1];
    }
    return result + (sizeof shadowed[0] == 4 * sizeof(long));
}

int main(void)
{
    printf("%d %d %d %d %d %d %d\n", scoped_tag(27),
           sizeof(struct item) == sizeof(int), switch_with_vla(2),
           switch_with_vla(1), large_frame(9), bool_update(), through_pointer(97));
    printf("%ld\n", fixed_rows(2, -123));
    printf("%d\n", vla_shadows_global(1));
    return 0;
}
