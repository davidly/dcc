/*
 * ttdgrid.c - a local declared through a multi-dimensional array typedef
 * (`typedef int16_t grid[2][3]; grid q;`) carries the same row geometry as
 * the spelled-out `int16_t q[2][3]`, so `q[i][j]` is indexable in for, while,
 * if and expression statements.  BUG-151: the local was declared with only
 * the typedef's total length, so every statement indexing it was refused with
 * DCC-E1002 (unsupported for / expression statement).  Covers locals, static
 * locals, file scope, 1-D to 3-D typedefs, a typedef of a typedef, several
 * element types, comma lists, a nested block, initializers, sizeof, a row
 * decaying into a call argument, a pointer to the typedef array, an unsized
 * array of typedef arrays and typedef arrays as struct members (also a
 * file-scope initializer).  A pointer to pointer or an array of pointers over
 * a typedef array, and a dimension count past the limit, are diagnosed
 * (tests/diagnostics/typedef-array-*.c).
 */
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static int fails;

static void chk(const char *name, long got, long exp)
{
    if (got != exp) {
        printf("FAIL %s got %ld expected %ld\n", name, got, exp);
        fails++;
    }
}

typedef int16_t grid[2][3];
typedef grid grid2;
typedef int32_t vec[4];
typedef int32_t cube[2][2][3];
typedef char names[3][6];
typedef float fgrid[2][2];
typedef struct pt { int16_t x, y; } pt;
typedef pt ptgrid[2][2];
typedef vec vec2[2];

struct holder {
    int16_t tag;
    grid g;
    vec v, w;
    vec2 x;
    vec t[2];
};

static struct holder gh = {
    1, {{1, 2, 3}, {4, 5, 6}}, {7, 8, 9, 10}, {11, 12, 13, 14},
    {{1, 2, 3, 4}, {5, 6, 7, 8}}, {{9, 9, 9, 9}, {8, 8, 8, 8}}
};

static grid fg;
static vec fv;
static cube fc;

static int sumrow(const int16_t *p, int n)
{
    int s = 0;
    int i;

    for (i = 0; i < n; i++)
        s += p[i];
    return s;
}

static long file_scope(void)
{
    int16_t i, j;
    long s = 0;

    for (i = 0; i < 2; i++)
        for (j = 0; j < 3; j++)
            fg[i][j] = (int16_t)(i * 3 + j + 1);
    for (i = 0; i < 2; i++)
        for (j = 0; j < 3; j++)
            s += fg[i][j];
    for (i = 0; i < 4; i++)
        fv[i] = i * 10;
    for (i = 0; i < 4; i++)
        s += fv[i];
    for (i = 0; i < 2; i++)
        fc[i][1][2] = i + 7;
    s += fc[0][1][2] + fc[1][1][2];
    return s;
}

static long local_cases(void)
{
    grid q;
    grid2 q2;
    vec v;
    int16_t i, j;
    long s = 0;

    for (i = 0; i < 2; i++)
        for (j = 0; j < 3; j++)
            q[i][j] = (int16_t)(i * 3 + j);
    for (i = 0; i < 2; i++)
        for (j = 0; j < 3; j++)
            s += q[i][j];
    chk("for sum", s, 15);

    i = 0;
    while (i < 2) {
        j = 0;
        while (j < 3) {
            q2[i][j] = (int16_t)(q[i][j] * 2);
            j++;
        }
        i++;
    }
    chk("while", q2[1][2], 10);

    i = 1;
    j = 1;
    if (q[i][j] == 4)
        s = 100;
    q[0][0] = 9;
    q[i][j]++;
    chk("if", s, 100);
    chk("expr", q[0][0] + q[1][1], 14);

    for (i = 0; i < 4; i++)
        v[i] = i + 1;
    s = 0;
    for (i = 0; i < 4; i++)
        s += v[i];
    chk("1-D", s, 10);

    chk("sizeof q", (long)sizeof(q), 12);
    chk("sizeof q[0]", (long)sizeof(q[0]), 6);
    chk("sizeof q[0][0]", (long)sizeof(q[0][0]), 2);
    chk("sizeof v", (long)sizeof(v), 16);
    chk("row arg", sumrow(q[1], 3), 3 + 5 + 5);
    chk("row arg 0", sumrow(q[0], 3), 9 + 1 + 2);
    return s;
}

static void elem_types(void)
{
    cube c;
    names nm;
    fgrid f;
    ptgrid p;
    int i, j, k;
    long s = 0;

    for (i = 0; i < 2; i++)
        for (j = 0; j < 2; j++)
            for (k = 0; k < 3; k++)
                c[i][j][k] = (long)i * 100000L + j * 1000 + k;
    for (i = 0; i < 2; i++)
        for (j = 0; j < 2; j++)
            for (k = 0; k < 3; k++)
                s += c[i][j][k];
    chk("3-D long", s, 100000L * 6 + 1000 * 6 + 2 * 3 + 6);
    chk("sizeof cube", (long)sizeof(c), 48);
    chk("sizeof c[1]", (long)sizeof(c[1]), 24);
    chk("sizeof c[1][1]", (long)sizeof(c[1][1]), 12);
    chk("int32 elem", (long)sizeof(c[1][1][1]), 4);

    for (i = 0; i < 3; i++) {
        strcpy(nm[i], "ab");
        nm[i][2] = (char)('x' + i);
        nm[i][3] = 0;
    }
    chk("char rows", (long)strlen(nm[2]), 3);
    chk("char elem", nm[1][2], 'y');

    for (i = 0; i < 2; i++)
        for (j = 0; j < 2; j++)
            f[i][j] = (float)(i * 2 + j) + 0.5f;
    chk("float", (long)(f[1][1] * 2.0f), 7);

    for (i = 0; i < 2; i++)
        for (j = 0; j < 2; j++) {
            p[i][j].x = (int16_t)(i + 1);
            p[i][j].y = (int16_t)(j + 5);
        }
    chk("struct elem", p[1][0].x * 100 + p[1][1].y, 206);
    chk("sizeof ptgrid", (long)sizeof(p), 16);
}

static long statics_and_blocks(void)
{
    static grid sg;
    static vec sv;
    long s = 0;
    int i, j;

    for (i = 0; i < 2; i++)
        for (j = 0; j < 3; j++)
            sg[i][j] += (int16_t)(i + j + 1);
    for (i = 0; i < 2; i++)
        for (j = 0; j < 3; j++)
            s += sg[i][j];
    for (i = 0; i < 4; i++)
        sv[i] += (int)i;
    for (i = 0; i < 4; i++)
        s += sv[i];
    {
        grid inner;
        int a;

        for (a = 0; a < 3; a++)
            inner[1][a] = (int16_t)(a + 20);
        for (a = 0; a < 3; a++)
            s += inner[1][a];
    }
    return s;
}

static void comma_and_init(void)
{
    grid a, b;
    grid g = {{1, 2, 3}, {4, 5, 6}};
    vec v = {5, 6, 7, 8};
    int i, j;
    long s = 0;

    for (i = 0; i < 2; i++)
        for (j = 0; j < 3; j++) {
            a[i][j] = (int16_t)(i + j);
            b[i][j] = (int16_t)(i * j);
        }
    for (i = 0; i < 2; i++)
        for (j = 0; j < 3; j++)
            s += a[i][j] * 10 + b[i][j];
    chk("comma list", s, 90 + 3);

    s = 0;
    for (i = 0; i < 2; i++)
        for (j = 0; j < 3; j++)
            s += g[i][j] * (i + 1);
    chk("init", s, 6 + 30);
    chk("init elem", g[1][2], 6);

    s = 0;
    for (i = 0; i < 4; i++)
        s += v[i];
    chk("init 1-D", s, 26);
}

static void member_case(void)
{
    struct holder h;
    int i, j;
    long s = 0;

    h.tag = 3;
    for (i = 0; i < 2; i++)
        for (j = 0; j < 3; j++)
            h.g[i][j] = (int16_t)(h.tag + i * 3 + j);
    for (i = 0; i < 2; i++)
        for (j = 0; j < 3; j++)
            s += h.g[i][j];
    chk("member", s, 18 + 15);
    for (i = 0; i < 4; i++) {
        h.v[i] = (int32_t)i;
        h.w[i] = (int32_t)(10 + i);
    }
    s = 0;
    for (i = 0; i < 4; i++)
        s += h.v[i] * h.w[i];
    chk("1-D members", s, 0 + 11 + 24 + 39);
    for (i = 0; i < 2; i++)
        for (j = 0; j < 4; j++) {
            h.x[i][j] = (int32_t)(i + j);
            h.t[i][j] = (int32_t)(i * j);
        }
    s = 0;
    for (i = 0; i < 2; i++)
        for (j = 0; j < 4; j++)
            s += h.x[i][j] * 3 + h.t[i][j];
    chk("2-D members", s, 3 * (6 + 10) + 6);
    chk("sizeof member", (long)sizeof(h.g), 12);
    chk("sizeof row", (long)sizeof(h.x[1]), 16);
    chk("file member", gh.g[1][2] + gh.x[1][3] + gh.t[1][0], 6 + 8 + 8);
}

static void ptr_case(void)
{
    grid q;
    grid *p = &q;
    grid pa[2];
    grid *pp = pa;
    vec v4;
    vec *pv = &v4;
    int i, j;

    for (i = 0; i < 2; i++)
        for (j = 0; j < 3; j++)
            (*p)[i][j] = (int16_t)(i * 10 + j);
    chk("ptr to typedef array", q[1][2] + (*p)[0][1], 13);
    for (i = 0; i < 2; i++)
        for (j = 0; j < 3; j++)
            pa[i][1][j] = (int16_t)(i * 100 + j);
    chk("ptr stride", pp[1][1][2] + pp[1][1][1], 102 + 101);
    for (i = 0; i < 4; i++)
        (*pv)[i] = i * 3;
    chk("ptr to 1-D", (*pv)[3] + v4[2], 15);
}

static void unsized_case(void)
{
    grid ui[] = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12};
    grid vi[] = {{{1, 2, 3}, {4, 5, 6}}, {{7, 8, 9}, {10, 11, 12}}, {{1, 1, 1}, {2, 2, 2}}};
    grid wi[] = {{1, 2, 3, 4, 5, 6}, {7, 8, 9, 10, 11, 12}};

    chk("sizeof ui", (long)sizeof(ui), 24);
    chk("ui elem", ui[1][1][2], 12);
    chk("sizeof vi", (long)sizeof(vi), 36);
    chk("vi elem", vi[2][1][0], 2);
    chk("sizeof wi", (long)sizeof(wi), 24);
    chk("wi elem", wi[1][0][1], 8);
}

typedef char name[8];
typedef int16_t v4[4];
typedef struct { int16_t k; name n; } Last;
typedef struct { int16_t k; v4 v; } T2;
typedef union { int16_t k; v4 v; } U2;
struct tagged { int16_t k; v4 v; };
static Last fl;
static struct { int16_t k; v4 v; } fanon;

/* A last member that is an array typedef must not make the struct itself an
 * array typedef. */
static void last_member_case(void)
{
    Last a;
    T2 b[2];
    U2 u;
    struct tagged t;
    struct { int16_t k; v4 v; } loc;
    struct { int16_t k; struct { int16_t m; v4 v; } in; } nest;
    static T2 sb;
    int i;

    chk("sizeof Last", (long)sizeof(Last), 10);
    chk("sizeof T2", (long)sizeof(T2), 10);
    chk("sizeof U2", (long)sizeof(U2), 8);
    chk("sizeof tagged", (long)sizeof(struct tagged), 10);
    chk("sizeof loc", (long)sizeof(loc), 10);
    chk("sizeof nest", (long)sizeof(nest), 12);
    chk("sizeof array of T2", (long)sizeof(b), 20);
    a.k = 3;
    strcpy(a.n, "abcdefg");
    chk("Last", a.k + a.n[6], 3 + 'g');
    for (i = 0; i < 2; i++) {
        b[i].k = (int16_t)i;
        b[i].v[3] = (int16_t)(i + 10);
    }
    chk("T2 array", b[1].k + b[1].v[3] + b[0].v[3], 1 + 11 + 10);
    u.v[2] = 7;
    chk("union", u.v[2], 7);
    t.k = 4;
    t.v[1] = 5;
    chk("tagged", t.k + t.v[1], 9);
    loc.k = 1;
    loc.v[0] = 2;
    chk("anonymous local", loc.k + loc.v[0], 3);
    nest.k = 1;
    nest.in.m = 2;
    nest.in.v[3] = 3;
    chk("nested", nest.k + nest.in.m + nest.in.v[3], 6);
    sb.k = 8;
    sb.v[2] = 9;
    fl.k = 5;
    fl.n[7] = 2;
    fanon.k = 6;
    fanon.v[3] = 1;
    chk("static and file scope", sb.k + sb.v[2] + fl.k + fl.n[7] + fanon.k + fanon.v[3], 8 + 9 + 5 + 2 + 6 + 1);
}

int main(void)
{
    chk("file scope", file_scope(), 21 + 60 + 7 + 8);
    chk("local cases", local_cases(), 10);
    elem_types();
    chk("statics", statics_and_blocks(), 15 + 6 + 63);
    comma_and_init();
    unsized_case();
    member_case();
    last_member_case();
    ptr_case();
    if (fails == 0)
        printf("ttdgrid ok\n");
    return fails != 0;
}
