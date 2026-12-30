/* BUG-323: `++` and `--` of what a pointer with three levels points to, a store
 * through one, and a comma as a condition that yields one of its elements. */
#include <stdint.h>
#include <stdio.h>

typedef int16_t row[3];
struct member { char ***m; };

int32_t cells[4] = { 70000L, 5, 6, 7 }, *one[4] = { cells, cells + 1, 0, cells + 3 };
int32_t **two[3] = { one, one + 1, one + 2 }, ***three = two, **copy[3];
char text[4] = "abc", *words[4] = { text, text + 1, text + 2, text }, **starts[2] = { words, words + 1 };
struct member holder = { starts };
row rows[2] = { { 1, 2, 3 }, { 4, 5, 6 } }, *row_one[2] = { rows, rows + 1 }, **row_two[1] = { row_one };
row ***row_three = row_two;
int calls;

static void steps(char ***v)
{
    int first = *(*v)++ == text;
    int second = *(*v)-- == text + 1;
    int third = *++*v == text + 1;
    int fourth = *--*v == text;

    printf("%d %d %d %d\n", first, second, third, fourth);
    first = **(*v)++;
    second = (*v)--[1] == text + 2;
    third = *(*holder.m)++ == text;
    fourth = *--*holder.m == text;
    printf("%c %d %d %d\n", first, second, third, fourth);
    first = **v++ == text;
    second = *(*v)++ == text + 1;
    printf("%d %d %d\n", first, second, **v == text + 2);
    --*v;
}

static void wide(int32_t ***v)
{
    int first = *(*v)++ == cells;
    int second = **(*v)-- == 5;

    printf("%d %d %d", first, second, ***v == 70000L);
    first = *(v[1])++ == cells + 1;
    second = *v[1] == 0;
    --v[1];
    printf(" %d %d\n", first, second);
    first = (*(*row_three)++)[0][1];
    second = (*--*row_three)[0][2];
    printf("%d %d\n", first, second);
}

static void store(int32_t ***to, int32_t ***from, int i)
{
    *to = *from;
    to[1] = *from;
    to[i] = from[i];
}

static int32_t *element(int i)
{
    return (calls++, three[0][i]);
}

static void conditions(int32_t ***v, int32_t *p, int i, int k)
{
    int first = (calls++, v[0][i]) && k;
    int second = (calls++, v[0][i + 1]) || i - 1;

    printf("%d %d %d\n", first, second, (calls++, *v[1]) ? 3 : 4);
    first = (calls++, p) && k;
    second = !(calls++, v[1][1]);
    printf("%d %d %d\n", first, second, (calls++, p) == v[0][0]);
    if ((calls++, **v) && k)
        printf("%d", (int)(element(3) - cells));
    printf(" %d\n", calls);
}

int main(void)
{
    steps(starts);
    wide(two);
    store(copy, two, 2);
    printf("%d %d %d\n", copy[0] == one, copy[1] == one, copy[2] == one + 2);
    conditions(three, cells, 1, 1);
    return 0;
}
