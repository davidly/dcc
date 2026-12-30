/* BUG-394: the value of `=`, `+=` and `-=` to a pointer that is an element, a
 * member or `*x` is a pointer in a condition, a comparison and `?:`.
 * BUG-316, BUG-324: `*t` of an array of struct pointers is a pointer. */
#include <stdint.h>
#include <stdio.h>

struct item { int8_t tag; int32_t value; };
struct box { char c; struct item *one, *list[2], *grid[2][2], row[2]; char **text; };

struct item x = { 1, 10 }, y = { 2, 20 }, items[8], *table[2] = { &x, &x };
struct item *grid[2][2];
struct box box;
char text[8], *texts[2], **groups[2] = { texts, texts + 1 };

static void bytes(char ***v, char **t, int k)
{
    int n = 0;

    texts[0] = text + 1;
    texts[1] = text + 2;
    k ? (**v += 1) : (**v -= 1);
    n = (**v += 1) != 0;
    printf("%d %d", n, (int)(*t - text));
    k ? (v[1][0] -= k) : (v[1][0] += k);
    if (t[1] += k)
        n += 2;
    if ((*t = text) == 0)
        n += 4;
    while ((t[k] -= 1) != text)
        n += 8;
    printf(" %d %d %d\n", n, (int)(t[0] - text), (int)(t[1] - text));
}

static void structs(struct item **t, struct box *b, int k)
{
    int n = 0;
    struct item *p;

    b->one = items;
    b->list[1] = items + 4;
    t[1] = items + 6;
    if ((b->one += 2) != items)
        n += 1;
    p = k ? (b->list[k] -= 3) : (*t += 1);
    if ((*t = 0) == 0)
        n += 2;
    printf("%d %d", n, (int)(p - items));
    n = (t[1] -= k) == items + 5;
    printf(" %d %d %d\n", n, (int)(b->one - items), (int)(t[1] - items));
}

static void arrays(int k)
{
    struct item *local[2], *square[2][2], row[2], *p;
    static struct item *kept[2];

    *local = &y;
    *(local + k) = &x;
    *kept = &y;
    *square[1] = &y;
    **square = &x;
    *grid[1] = &y;
    *box.list = &y;
    *box.grid[1] = &x;
    *row = x;
    *(row + k) = y;
    *box.row = y;
    *table = p = &y;
    printf("%ld %ld %ld", (long)local[0]->value, (long)local[1]->value, (long)kept[0]->value);
    printf(" %ld %ld %ld", (long)square[1][0]->value, (long)square[0][0]->value, (long)grid[1][0]->value);
    printf(" %ld %ld %ld", (long)box.list[0]->value, (long)box.grid[1][0]->value, (long)row[0].value);
    printf(" %ld %ld %ld\n", (long)row[1].value, (long)box.row[0].value, (long)table[0]->value);
    *local = items + 3;
    *local += k;
    printf("%d %ld", (int)(*local - items), (long)p->value);
    printf(" %ld %ld\n", (long)(table[1] = &y)->value, (long)(*table = &x)->value);
}

int main(void)
{
    bytes(groups, texts, 1);
    structs(table, &box, 1);
    arrays(1);
    return 0;
}
