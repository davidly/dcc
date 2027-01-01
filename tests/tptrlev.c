/* BUG-323: the value of every level of a pointer with three or four: read,
 * stored, stepped, compared, cast, tested and passed. */
#include <stdint.h>
#include <stdio.h>

typedef int32_t row[3];
struct member { char **m; char **a[2]; char ***(*find)(int); void ***v; };

int32_t cells[3], *one[2] = { cells + 1, cells + 2 }, **two[2] = { one, one + 1 };
int32_t ***three = two, ***list[1] = { two }, ****four = list;
char text[3] = "ab", *words[4] = { text, text + 1, text, text + 1 };
char **starts[3] = { words, words + 1, words + 2 }, **(*starts_at)[3] = &starts;
void *any[2] = { cells + 1, cells + 2 }, **anys[2] = { any, any + 1 }, ***deep_any = anys;
void **(*any_at)[2] = &anys;
row rows[2], *row_list[3] = { rows, rows + 1, rows }, **row_two[2] = { row_list, row_list + 1 };
row ***row_three = row_two, **row_starts[3];
int16_t number = 5, *to_number = &number, **to_pointer[2] = { &to_number, &to_number };

static char ***find(int k) { return starts + k; }
static char ***(*find_at)(int) = find;
static int at(int32_t *p) { return (int)(p - cells); }
static int is_one(void *p) { return p == cells + 1; }
static int gap(row ***x) { return (int)(&x[0][1] - *x); }

static void values(void)
{
    int32_t *p, **pp = **four;
    void **v = **any_at;

    cells[1] = 70000L;
    cells[2] = 9;
    printf("%d %d %d %d\n", at(**three), at(*three[1]), at(three[0][1]), is_one(**three));
    printf("%d %d %d\n", (int)((char *)**three - (char *)cells) / 4, !**three, **three == one[0]);
    printf("%d %d %d\n", ***three == 70000L, (int)three[0][1][0], (int)(**three)[1]);
    printf("%d %d %d\n", **three ? 3 : 4, **three && 1, (int)(&(**three)[1] - cells));
    printf("%d %d %d\n", at(pp[1]), at(***four), (int)(**four + 2 - **four));
    printf("%d %d\n", v[1] == cells + 2, *(*deep_any + 1) == cells + 2);
    v = (*any_at)[1];
    printf("%d %d\n", *v == cells + 2, **any_at + 1 == any + 1);
    p = **three;
    ++**three;
    printf("%d %d", at(p), at(one[0]));
    **three -= 1;
    --*three[0];
    printf(" %d", at(one[0]));
    three[0][0] = cells + 1;
    (**three)[1] = 5;
    printf(" %d", at((**three)++));
    printf(" %d\n", (int)***three);
}

static void steps(void)
{
    struct member s = { words, { words, words + 1 }, find, anys };
    int k = 1;

    ++starts[1];
    starts[1] += k;
    printf("%d", (int)(starts[1] - words));
    starts[1]--;
    s.a[1] += 2;
    printf(" %d %d\n", (int)(starts[1] - words), (int)(s.a[1] - words));
    printf("%d %d %d\n", *(starts + 1) + 1 == words + 3, *&s.m + 1 == words + 1, (&s.m)[0] + 1 == words + 1);
    printf("%d %d %d\n", *find_at(1) - 1 == words + 1, *s.find(k) - 1 == words + 1, (*&find_at)(2) == starts + 2);
    printf("%d %d %d\n", **starts_at + 1 == words + 1, *(s.a + 1) - words == 3, (int)(*s.v + 2 - *s.v));
}

static void of_rows(void)
{
    row_starts[1] = row_list + 1;
    printf("%d %d %d\n", (int)(&row_three[0][1] - *row_three), gap(row_three), *(*(row_starts + 1) + 1) == rows);
    printf("%d %d\n", *(*&row_starts[1] + 1) == rows, (*(row_three + 1))[0] == rows + 1);
}

int main(void)
{
    int16_t ***q = to_pointer;

    values();
    steps();
    of_rows();
    printf("%d %d %d\n", ***q, *q[1][0], ***(to_pointer + 1));
    return 0;
}
