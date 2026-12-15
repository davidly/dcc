/* Local, static local and file-scope structs whose two-dimensional char member
 * is initialised with plain, braced and mixed string rows (BUG-105). */
#include <stdio.h>
#include <stdint.h>

struct S {
    char m[2][3];
    int16_t x;
};

struct N {
    int16_t a;
    struct S s;
    char tail[2][2];
};

struct T {
    unsigned char t[2][2][3];
    int16_t y;
};

struct S g1 = { {"ab", "cd"}, 1 };
struct S g2 = { {{"ab"}, {"cd"}}, 2 };
struct S g3 = { {"a", {"cd"}}, 3 };
struct S ga[2] = { { {"ab", "c"}, 4 }, { {{"d"}, "ef"}, 5 } };
struct N gn = { 6, { {"gh", "ij"}, 7 }, {"k", "l"} };

static void dump(const char *tag, const char *p, int n, int x)
{
    int i;

    printf("%s:", tag);
    for (i = 0; i < n; i++)
        printf(" %d", p[i]);
    printf(" | %d\n", x);
}

static void dumps(const char *tag, const struct S *s)
{
    dump(tag, &s->m[0][0], 6, s->x);
}

static void dumpn(const char *tag, const struct N *n)
{
    dump(tag, &n->s.m[0][0], 6, n->a * 10 + n->s.x);
    dump(tag, &n->tail[0][0], 4, 0);
}

int main(void)
{
    struct S a = { {"ab", "cd"}, 11 };
    struct S b = { {{"ab"}, {"cd"}}, 12 };
    struct S c = { {"a", {"cd"}}, 13 };
    struct S d = { {{"ab"}, "c"}, 14 };
    struct S e = { {"ab"}, 15 };
    struct S f = { { {'a', 'b', 0}, "cd" }, 16 };
    struct S g = { { [1] = "xy" }, 17 };
    struct S h = { { "ab", "cd" } };
    struct S i = { {"ab", "cd"}, 18, };
    static struct S st = { {"ab", "cd"}, 19 };
    static struct S st2 = { {{"ab"}, "c"}, 20 };
    struct S arr[2] = { { {"ab", "cd"}, 21 }, { {"e", {"fg"}}, 22 } };
    struct N n = { 6, { {"gh", "ij"}, 7 }, {"k", "l"} };
    struct T t = { { {"ab", "cd"}, {{"ef"}, "gh"} }, 23 };
    struct S exact = { {"abc", "def"}, 24 };

    dumps("a", &a);
    dumps("b", &b);
    dumps("c", &c);
    dumps("d", &d);
    dumps("e", &e);
    dumps("f", &f);
    dumps("g", &g);
    dumps("h", &h);
    dumps("i", &i);
    dumps("st", &st);
    dumps("st2", &st2);
    dumps("arr0", &arr[0]);
    dumps("arr1", &arr[1]);
    dumpn("n", &n);
    dump("t", (const char *)&t.t[0][0][0], 12, t.y);
    dumps("exact", &exact);
    dumps("g1", &g1);
    dumps("g2", &g2);
    dumps("g3", &g3);
    dumps("ga0", &ga[0]);
    dumps("ga1", &ga[1]);
    dumpn("gn", &gn);
    return 0;
}
