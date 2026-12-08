/* tmdarr2: designators that subscript a multi-dimensional array member
 * (BUG-108): `.m[1][0] = 3`, `.m[1] = {...}`, `[i].m[j][k] = v` and a
 * brace group with its own `[j][k]` designators, for local, static and
 * file-scope structs, with and without the unsized outer dimension. */
#include <stdio.h>
#include <stdint.h>

struct T {
    int16_t k;
    int16_t m[2][2];
};

struct U {
    int16_t k;
    int16_t m[2][3];
    int16_t z;
};

struct C {
    char name[2][4];
    int16_t n;
};

static void dump_t(const char *label, const struct T *t)
{
    printf("%s k=%d m=%d %d %d %d\n", label, (int)t->k, (int)t->m[0][0], (int)t->m[0][1],
           (int)t->m[1][0], (int)t->m[1][1]);
}

static void dump_u(const char *label, const struct U *u)
{
    int i;
    int j;

    printf("%s k=%d z=%d m=", label, (int)u->k, (int)u->z);
    for (i = 0; i < 2; ++i)
        for (j = 0; j < 3; ++j)
            printf(i + j ? " %d" : "%d", (int)u->m[i][j]);
    printf("\n");
}

static void dump_c(const char *label, const struct C *c)
{
    printf("%s n=%d [%s]", label, (int)c->n, &c->name[0][0]);
    printf(" [%s] %d\n", &c->name[1][0], (int)c->name[1][3]);
}

struct T g_t1 = { .m[1][0] = 3 };
struct T g_t2 = { .k = 7, .m[1] = { 4, 5 } };
struct T g_t3 = { .m = { [1][1] = 9, [0][1] = 8 } };
struct T g_t4 = { 1, { { 2, 3 }, { 4, 5 } } };
struct T g_ta[2] = { [1].m[1][0] = 6, [0].m[0][1] = 7 };
struct T g_tb[] = { [2].m[1] = { 1, 2 }, { .k = 5 } };
struct U g_u1 = { .m[1][2] = 1, .z = 2, .m[0][1] = 3 };
struct U g_ua[] = { { .m[1] = { 9 } }, [2].m[0][2] = 4 };
struct C g_c1 = { .name[1] = "ab", .n = 3 };
const struct T g_ct = { .m[0][1] = 1, .m[1][1] = 2 };

int main(void)
{
    struct T t1 = { .m[1][0] = 3 };
    struct T t2 = { .k = 7, .m[1] = { 4, 5 } };
    struct T t3 = { .m = { [1][1] = 9, [0][1] = 8 } };
    struct T t4 = { 1, { { 2, 3 }, { 4, 5 } } };
    struct T ta[2] = { [1].m[1][0] = 6, [0].m[0][1] = 7 };
    struct T tb[] = { [2].m[1] = { 1, 2 }, { .k = 5 } };
    struct U u1 = { .m[1][2] = 1, .z = 2, .m[0][1] = 3 };
    struct U ua[] = { { .m[1] = { 9 } }, [2].m[0][2] = 4 };
    struct C c1 = { .name[1] = "ab", .n = 3 };
    static struct T st = { .m[1][1] = 5, .k = 1 };
    const struct T ct = { .m[0][1] = 1, .m[1][1] = 2 };
    int i;

    dump_t("t1", &t1);
    dump_t("t2", &t2);
    dump_t("t3", &t3);
    dump_t("t4", &t4);
    dump_t("ta0", &ta[0]);
    dump_t("ta1", &ta[1]);
    printf("tb %d\n", (int)(sizeof tb / sizeof tb[0]));
    for (i = 0; i < 4; ++i)
        dump_t("tb", &tb[i]);
    dump_u("u1", &u1);
    printf("ua %d\n", (int)(sizeof ua / sizeof ua[0]));
    for (i = 0; i < 3; ++i)
        dump_u("ua", &ua[i]);
    dump_c("c1", &c1);
    dump_t("st", &st);
    dump_t("ct", &ct);

    dump_t("g_t1", &g_t1);
    dump_t("g_t2", &g_t2);
    dump_t("g_t3", &g_t3);
    dump_t("g_t4", &g_t4);
    dump_t("g_ta0", &g_ta[0]);
    dump_t("g_ta1", &g_ta[1]);
    printf("g_tb %d\n", (int)(sizeof g_tb / sizeof g_tb[0]));
    for (i = 0; i < 4; ++i)
        dump_t("g_tb", &g_tb[i]);
    dump_u("g_u1", &g_u1);
    printf("g_ua %d\n", (int)(sizeof g_ua / sizeof g_ua[0]));
    for (i = 0; i < 3; ++i)
        dump_u("g_ua", &g_ua[i]);
    dump_c("g_c1", &g_c1);
    dump_t("g_ct", &g_ct);
    return 0;
}
