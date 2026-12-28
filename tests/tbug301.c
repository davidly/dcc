/* BUG-301: in an array of rows of structs whose length the initializer gives a
 * brace group is a row (C99 6.7.8p20), also when it holds only scalars. */
#include <stdint.h>
#include <stdio.h>

struct T { int8_t a, b; };
struct A { int8_t m[2]; int8_t z; };

#define LEN(x) (int)(sizeof x / sizeof x[0])
#define SHOW(x) show(LEN(x), (const struct T *)x, (int)(sizeof x / sizeof(struct T)))
#define ROWS { { 1, 2 }, { 3, 4 }, { 5, 6 }, { 7, 8 } }
#define FULL { { 1, 2, 3, 4 }, { 5, 6 } }
#define NEXT { [1] = { 1, 2 }, { 3, 4 } }
#define ELIDED { 1, 2, { 3, 4 }, { 5, 6 } }
#define CUBE { { { 1, 2 }, { 3, 4 } }, { { 5 } } }
#define MEMBER { { { 1, 2 }, 3 }, { 4, 5, 6, 7 } }

static void show(int rows, const struct T *p, int n)
{
    int i;

    printf("%d:", rows);
    for (i = 0; i < n; i++)
        printf(" %d,%d", p[i].a, p[i].b);
    printf("\n");
}

static void member(int rows, const struct A *p)
{
    printf("%d: %d %d %d %d %d\n", rows, p[0].m[1], p[0].z, p[1].m[0], p[2].z, p[3].m[0]);
}

struct T rows[][2] = ROWS;
struct T full[][2] = FULL;
struct T next[][2] = NEXT;
struct T elided[][2] = ELIDED;
struct T cube[][2][2] = CUBE;
struct A a[][2] = MEMBER;

static void fixed(void)
{
    static struct T rows[][2] = ROWS;
    static struct T full[][2] = FULL;
    static struct T next[][2] = NEXT;
    static struct T elided[][2] = ELIDED;
    static struct T cube[][2][2] = CUBE;
    static struct A a[][2] = MEMBER;

    SHOW(rows); SHOW(full); SHOW(next); SHOW(elided); SHOW(cube);
    member(LEN(a), a[0]);
}

static void automatic(void)
{
    struct T rows[][2] = ROWS;
    struct T full[][2] = FULL;
    struct T next[][2] = NEXT;
    struct T elided[][2] = ELIDED;
    struct T cube[][2][2] = CUBE;
    struct A a[][2] = MEMBER;

    SHOW(rows); SHOW(full); SHOW(next); SHOW(elided); SHOW(cube);
    member(LEN(a), a[0]);
}

int main(void)
{
    SHOW(rows); SHOW(full); SHOW(next); SHOW(elided); SHOW(cube);
    member(LEN(a), a[0]);
    fixed();
    automatic();
    return 0;
}
