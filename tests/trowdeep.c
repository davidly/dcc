/* Rows of pointers and rows behind two and more pointers: inlined parameters
 * (BUG-385), steps through `*t`, a row of structs passed to a function without
 * a prototype (BUG-384), and typedefs that use two pointer levels up. */
#include <stdint.h>
#include <stdio.h>

typedef struct { int16_t x, y; } St;
typedef St srow[2];
typedef int32_t lrow[3];
typedef int8_t brow[3];
typedef int16_t *prow[2];
typedef int16_t **pprow[3];
typedef prow *Prp;

St n[3] = { { 1, 2 }, { 3, 4 }, { 5, 6 } };
St *b[2] = { n + 2, n };
char *names[2] = { "ab", "cd" };
int32_t longs[3] = { 7, 8, 9 };
int32_t *lb[2] = { longs, longs + 1 };
srow sa[3] = { { { 1, 2 }, { 3, 4 } }, { { 5, 6 }, { 7, 8 } } };
lrow la[4] = { { 1, 2, 3 }, { 4, 5, 6 }, { 7, 8, 9 }, { 10, 11, 12 } };
brow ba[3] = { { 1, 2, 3 }, { 4, 5, 6 }, { 7, 8, 9 } };
int16_t e = 70, f = 71;
prow pa[2] = { { &e, &f }, { &f, &e } };
Prp pq;
pprow *deep;
brow **bpp;
lrow *(*rg)[2], *rt[4];

static inline int member(St *(*p)[2]) { return (**p)->y; }
static inline int second(St *(*p)[2]) { return (*p)[1]->x; }
static inline char letter(char *(*p)[2]) { return (*p)[1][0]; }
static inline int32_t wide(int32_t *(*p)[2]) { return (*(*p + 1))[1]; }
static int middle(lrow *p) { return (int)(*p)[1]; }
static int stepped(pprow *v) { return (int)((char *)&v[1] - (char *)v) == (int)sizeof *v; }
static int unproto(p)
    St *p;
{
    return p->y;
}

static int off(const void *p, const void *from)
{
    return (int)((const char *)p - (const char *)from);
}

int main(void)
{
    lrow *t[2];
    srow *s[2];
    Prp *pp = &pq;
    pprow *ld;
    static pprow *sd;
    struct { pprow *m; } st;
    brow *bp = ba + 1;
    int k = 1;

    printf("%d %d %c %ld\n", member(&b), second(&b), letter(&names), (long)wide(&lb));

    t[0] = t[1] = la + 1;
    printf("%d %d %d\n", middle((&t)[0][1]), middle((*&t)[k]), middle(*(*&t)));
    (*t)++;
    printf("%d ", off(t[0], la) / (int)sizeof(lrow));
    ++*t;
    printf("%d ", off(t[0], la) / (int)sizeof(lrow));
    *t -= k;
    printf("%d\n", off(t[0], la) / (int)sizeof(lrow));
    s[0] = sa;
    *s = *s + 1;
    printf("%d ", off(s[0], sa) / (int)sizeof(srow));
    (*s)++;
    printf("%d\n", off(s[0], sa) / (int)sizeof(srow));
    printf("%d %d %d\n", unproto(sa[1]), unproto(*sa), unproto(*(sa + k)));

    pq = pa;
    (*pp)++;
    printf("%d %d\n", pq == pa + 1, *(**pp)[1]);
    bpp = &bp;
    printf("%d %d\n", (int)(*(&bpp)[0] - ba), (*(*(&bpp + 0)))[1][0]);

    /* Rows of pointers to rows, at file scope. */
    rt[0] = la;
    rt[3] = la + 2;
    rg = (lrow *(*)[2])(void *)rt;
    printf("%d %d %d %d\n", off(&rg[1][1], rt) / (int)sizeof rt[0], off(rg + k, rt) / (int)sizeof rt[0],
           (int)(*rg[k][k])[1], (int)(sizeof *rg / sizeof rt[0]));

    deep = ld = sd = st.m = (pprow *)(void *)la;
    printf("%d %d %d %d %d\n", off(deep + 1, la) == (int)sizeof(pprow), off(ld + k, la) == (int)sizeof *ld,
           off(&sd[1], la) == (int)sizeof *sd, off(st.m + 1, la) == (int)sizeof *st.m, stepped(deep));
    return 0;
}
