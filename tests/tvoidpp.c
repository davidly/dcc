/* BUG-322: `*q` of a `void **` is a pointer: compared, tested, stored, stepped
 * past and measured. */
#include <stdint.h>
#include <stdio.h>

struct member { void **m; void *a[2]; };

int16_t cells[3] = { 1, 2, 3 };
void *list[3] = { cells + 1, cells + 2, 0 }, **v = list;
struct member s = { list, { cells, cells + 1 } }, *ps = &s;

static void **all(void) { return list; }
static int is_set(void **q) { return *q != 0; }
static int is_second(void *p) { return p == cells + 1; }
static void swap(void **x, void **y) { void *t = *x; *x = *y; *y = t; }

int main(void)
{
    void **l = list, *t;
    int16_t *i = *v;
    int k = 0;

    while (*l) {
        ++l;
        ++k;
    }
    printf("%d %d %d %d\n", k, *v == cells + 1, !*v, !v[2]);
    printf("%d %d %d\n", sizeof *v == sizeof(void *), sizeof v[1] == sizeof(void *), *(v + 1) == cells + 2);
    printf("%d %d %d %d\n", *i, *(int16_t *)*v, ((int16_t *)*v)[1], is_second(*v));
    printf("%d %d %d %d\n", *s.m == cells + 1, *ps->m == list[0], *s.a == cells, *all() == cells + 1);
    printf("%d %d %d %d\n", is_set(list), is_set(list + 2), *v && v[1], *v ? 5 : 6);
    t = *v ? *v : 0;
    printf("%d %d", t == cells + 1, *v++ == cells + 1);
    printf(" %d\n", *v == cells + 2);
    printf("%d %d\n", *--v == t, *(k ? list : list + 1) == t);
    swap(list, list + 1);
    *++v = cells;
    printf("%d %d\n", *list == cells + 2, list[1] == cells);
    return 0;
}
