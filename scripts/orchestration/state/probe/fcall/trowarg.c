/* Regression test (BUG-106): a row of a multi-dimensional array member used
 * as a value (call argument, initializer, assignment, pointer arithmetic)
 * decays to a pointer to its first element, like a row of a plain array. */
#include <stdio.h>
#include <string.h>

struct M {
    char m[2][3];
    int x;
};

struct W {
    int i[3][2];
    short s[2][3];
    char c3[2][2][3];
};

struct O {
    struct M in;
    int tag;
};

struct M gt = { {{'a', 'b', 0}, {'c', 'd', 0}}, 7 };
struct W gw = { {{1, 2}, {3, 4}, {5, 6}}, {{10, 20, 30}, {40, 50, 60}},
                {{{'p', 'q', 0}, {'r', 's', 0}}, {{'t', 'u', 0}, {'v', 'w', 0}}} };
struct O go = { { {{'x', 'y', 0}, {'z', 'w', 0}}, 3 }, 9 };
struct M garr[2] = { { {{'1', '2', 0}, {'3', '4', 0}}, 1 },
                     { {{'5', '6', 0}, {'7', '8', 0}}, 2 } };

static int sumi(const int *p) { return p[0] * 10 + p[1]; }
static int sums(short *p) { return p[0] + p[1] + p[2]; }
static int len(char *p) { return (int)strlen(p); }
static int clen(const char *p) { return (int)strlen(p); }
static char first(const char *p) { return *p; }

static void local_case(void)
{
    struct M t = { {{'e', 'f', 0}, {'g', 'h', 0}}, 5 };
    struct W w = { {{1, 2}, {3, 4}, {5, 6}}, {{1, 2, 3}, {4, 5, 6}},
                   {{{'a', 'b', 0}, {'c', 'd', 0}}, {{'e', 'f', 0}, {'g', 'h', 0}}} };
    struct O o = { { {{'m', 'n', 0}, {'o', 'p', 0}}, 4 }, 8 };
    struct M arr[2] = { { {{'A', 'B', 0}, {'C', 'D', 0}}, 1 },
                        { {{'E', 'F', 0}, {'G', 'H', 0}}, 2 } };
    struct M *p = &t;
    char buf[8];
    char *r = t.m[1];
    char *q;
    int i = 1;
    int k = 1;

    q = t.m[0];
    printf("%s %s\n", r, q);
    printf("%s %s %s\n", t.m[0], t.m[i], p->m[i]);
    printf("%d %d\n", len(t.m[1]), clen(p->m[0]));
    printf("%c %c\n", first(t.m[i]), first(o.in.m[1]));
    printf("%s %s\n", o.in.m[0], o.in.m[i]);
    printf("%s %s\n", arr[k].m[1], arr[0].m[i]);
    printf("%s\n", t.m[1] + 1);
    printf("%c %c\n", *(t.m[1] + 1), *t.m[1]);
    strcpy(buf, t.m[1]);
    printf("%s %d\n", buf, (int)strlen(t.m[0]));
    printf("%d %d %d\n", sumi(w.i[1]), sumi(w.i[i + 1]), sums(w.s[1]));
    printf("%s %s\n", w.c3[1][0], w.c3[i][i]);
    printf("%d\n", (int)sizeof(t.m[1]));
}

static void global_case(void)
{
    struct M *p = &garr[1];
    struct W *pw = &gw;
    char buf[8];
    char *r = gt.m[1];
    char *q;
    int i = 1;

    q = gt.m[0];
    printf("%s %s\n", r, q);
    printf("%s %s\n", gt.m[0], gt.m[i]);
    printf("%d %d\n", len(gt.m[1]), clen(p->m[0]));
    printf("%s %s\n", go.in.m[1], go.in.m[i - 1]);
    printf("%s %s\n", garr[1].m[i], garr[0].m[0]);
    printf("%s\n", gt.m[1] + 1);
    strcpy(buf, gt.m[0]);
    printf("%s %d\n", buf, (int)strlen(go.in.m[0]));
    printf("%d %d %d\n", sumi(gw.i[2]), sumi(pw->i[i]), sums(pw->s[0]));
    printf("%s %s\n", gw.c3[0][1], pw->c3[i][0]);
}

int main(void)
{
    local_case();
    global_case();
    return 0;
}
