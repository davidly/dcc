/* BUG-323: steps, subscripts and sizeof below a pointer with three or more
 * levels. What the type code cannot hold is an error, see
 * tests/diagnostics/pointer-three-levels.c. */
#include <stdint.h>
#include <stdio.h>

typedef char *cp;
typedef cp *cpp;
typedef int16_t grid[2][3];

char text[4] = "abc";
cp words[4] = { text, text + 1, text + 2, 0 };
cpp list = words;
cpp *at = &list;
cp *wrap(grid q), **after;
int32_t wide = 70000;
int32_t *wides[2] = { &wide, &wide }, **wp = wides;
struct S { char tag; char ***m; cpp *z[2]; } s;

cp *wrap(grid q) { return words + q[1][0]; }
static cpp *find(void) { return &list; }
static int16_t gap(char ***a, int16_t n) { char **t = *a + n; return (int16_t)(t - words); }
static int16_t count(char ***a)
{
    char **t = *a;
    int16_t n = 0;

    while (*t++)
        ++n;
    return n;
}

/* the levels stay with the copy of an inlined body, also for a `void *` */
static inline char **pick(char ***x, int n) { return x[n] + 1; }
static inline char ***next(char ***x) { return x + 1; }

int main(void)
{
    char ***v = &list, ****w = &v, **t;
    int32_t ***l = &wp;
    cp **both[2];
    char **heads[2];
    void *any;
    int16_t k = 2;

    after = &list;
    printf("%d %d %d\n", *v + 1 == words + 1, *after + k == words + 2, k + *at == words + 2);
    printf("%d %d %d\n", &v[0][1] == words + 1, &(*v)[2] == words + 2, *v + 3 - *v == 3);
    printf("%d %d\n", *v + 2 > words + 1, *l + 1 == wides + 1);
    printf("%d %d\n", *w + 1 == v + 1, *w == at);
    printf("%d %d\n", sizeof **v == sizeof text[0] * sizeof(char *), sizeof(0, **v) == sizeof(char *));
    printf("%d %d\n", sizeof ***v == 1, sizeof v[0][1] == sizeof(char *));
    ++*v;
    *at += 1;
    t = (*v)--;
    printf("%d %d %s\n", t == words + 2, list == words + 1, *list);
    list = words;
    s.m = v;
    s.z[1] = at;
    both[1] = find();
    printf("%d %d\n", *s.m + 1 == words + 1, *s.z[1] + 2 == words + 2);
    printf("%d %d\n", *both[1] + 1 == words + 1, *find() + 1 == words + 1);
    printf("%d %d\n", *(char ***)v + 1 == words + 1, ((k ? *v : *at) + 1) == words + 1);
    printf("%d %d\n", gap(v, 2), count(v));
    heads[0] = words;
    any = heads;
    printf("%d %d %d\n", pick(any, 0) == words + 1, pick(heads, 0) == words + 1, pick(&list, 0) == words + 1);
    printf("%d %d\n", next(any) == heads + 1, next(heads) == heads + 1);
    t = *v;
    printf("%s %c\n", t[1], t[2][0]);
    return 0;
}
