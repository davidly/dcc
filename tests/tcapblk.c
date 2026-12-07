/* Per-function tables for block declarations, scopes, renames, for
 * statements and pending sizeof have no small fixed limits.  Every shape is
 * produced by preprocessor repetition; each function stays tiny. */
#include <stdio.h>

#define R10(x) x x x x x x x x x x
#define R100(x) R10(R10(x))
#define DIG0(X) X(0) X(1) X(2) X(3) X(4) X(5) X(6) X(7) X(8) X(9)
#define DIG(X, P) X(P##0) X(P##1) X(P##2) X(P##3) X(P##4) \
                  X(P##5) X(P##6) X(P##7) X(P##8) X(P##9)

/* 130 distinct names: 0..9, 10..99, 100..129 */
#define NAMES130(X) DIG0(X) DIG(X, 1) DIG(X, 2) DIG(X, 3) DIG(X, 4) \
    DIG(X, 5) DIG(X, 6) DIG(X, 7) DIG(X, 8) DIG(X, 9) \
    X(100) X(101) X(102) X(103) X(104) X(105) X(106) X(107) X(108) X(109) \
    X(110) X(111) X(112) X(113) X(114) X(115) X(116) X(117) X(118) X(119) \
    X(120) X(121) X(122) X(123) X(124) X(125) X(126) X(127) X(128) X(129)
#define NAMES50(X) DIG0(X) DIG(X, 1) DIG(X, 2) DIG(X, 3) DIG(X, 4)

#define DECL(n) int v##n = (n) * 3 + 1;
#define SUM(n) s += v##n;
#define DECL_B(n) int w##n = (n) * 5 + 2;
#define SUM_B(n) s += w##n;
#define DECL_C(n) int u##n = (n) * 7 + 3;
#define SUM_C(n) s += u##n;
#define SDECL(n) static int q##n = (n) + 7;
#define SSUM(n) s += q##n++;
#define FDECL(n) , f##n = (n) + 1
#define FSUM(n) + f##n

/* GK1: more than 1024 sibling blocks, each declaring a variable */
#define BLK { int v = s; s = v + 1; }

static int sibling_blocks(void)
{
    int s = 0;
    /* a macro expansion is limited to MAX_MACRO_TEXT, so repeat in pieces */
    R100(BLK) R100(BLK) R100(BLK) R100(BLK) R100(BLK)
    R100(BLK) R100(BLK) R100(BLK) R100(BLK) R100(BLK)
    R10(BLK) R10(BLK) R10(BLK)
    return s;
}

/* GK2: 130 declarations in one nested block */
static int wide_block(void)
{
    int s = 1;
    {
        NAMES130(DECL)
        NAMES130(SUM)
        s += v0 + v129;
    }
    return s;
}

/* GK2: three nested blocks of 50 declarations; the innermost one shadows
 * an outer name */
static int nested_blocks(void)
{
    int s = 2;
    {
        NAMES50(DECL)
        {
            NAMES50(DECL_B)
            {
                int v3 = 11;
                NAMES50(DECL_C)
                NAMES50(SUM_B)
                NAMES50(SUM_C)
                s += v3;
            }
            NAMES50(SUM)
            s += v49 + w49;
        }
        s += v7;
    }
    return s;
}

/* GK2: static locals count against the same per-block ordinal */
static int wide_statics(void)
{
    int s = 3;
    {
        NAMES130(SDECL)
        NAMES130(SSUM)
        s += q0 + q129;
    }
    return s;
}

/* GK4: more than 256 for statements that declare their counter */
#define FOR(k) for (volatile int i = 0; i < n; ++i) s += i + k;

static int many_fors(int n)
{
    int s = 0;
    R100(FOR(1)) R100(FOR(2)) R100(FOR(3))
    return s;
}

/* A for-init with more declarators than one scope used to hold */
static int wide_for_init(void)
{
    int s = 0;
    for (int f = 0 DIG0(FDECL) DIG(FDECL, 1); f < 1; ++f)
        s += f0 DIG0(FSUM) DIG(FSUM, 1);
    return s;
}

/* Pending sizeof of not-yet-declared block locals in more than 256 blocks */
#define SZ { char t[7]; short u[3]; s += (int)(sizeof t + sizeof u); }

static int many_sizeofs(void)
{
    int s = 0;
    R100(SZ) R100(SZ) R100(SZ)
    return s;
}

int main(void)
{
    printf("sibling %d\n", sibling_blocks());
    printf("wide %d\n", wide_block());
    printf("nested %d\n", nested_blocks());
    printf("statics %d\n", wide_statics());
    printf("fors %d\n", many_fors(2));
    printf("forinit %d\n", wide_for_init());
    printf("sizeofs %d\n", many_sizeofs());
    return 0;
}
