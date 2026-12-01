#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Allocator placement regression test.  Every returned pointer is hashed
   relative to the first heap address, so the expected output changes only
   if malloc, calloc, realloc or free place a block differently.  Block
   contents are verified on every release, and the out-of-memory boundary
   is checked against meminfo() rather than a fixed heap capacity. */
#define NS 96
static unsigned char *slot[NS];
static unsigned int len[NS];
static unsigned char tag[NS];
static unsigned int seed;
static unsigned int base;
static unsigned long hash;
static unsigned int bad;

static unsigned int rnd(void)
{
    seed = seed * 25173U + 13849U;
    return seed >> 3;
}

static unsigned int rsize(void)
{
    unsigned int r = rnd() & 31U;
    if (r == 0U) return 0U;
    if (r < 3U) return (rnd() % 600U) + 1U;
    if (r < 12U) return (rnd() & 7U) + 1U;
    return (rnd() & 63U) + 1U;
}

static void mix(void *p)
{
    unsigned int v = p ? (unsigned int)p - base : 0xffffU;
    hash = hash * 31UL + (unsigned long)v;
}

static void check(unsigned int k, unsigned int n)
{
    unsigned int i;
    for (i = 0; i < n; ++i)
        if (slot[k][i] != tag[k]) { ++bad; return; }
}

static void take(unsigned int k, unsigned char *p, unsigned int n)
{
    slot[k] = p;
    len[k] = n;
    tag[k] = (unsigned char)(rnd() | 1U);
    if (p) memset(p, tag[k], n);
    mix(p);
}

static void drop(unsigned int k)
{
    if (slot[k]) {
        check(k, len[k]);
        free(slot[k]);
        slot[k] = 0;
    }
}

static void phase(unsigned int s, unsigned int ops)
{
    unsigned int i, k, n, keep, j;
    unsigned char *p;

    seed = s;
    for (i = 0; i < ops; ++i) {
        k = rnd() % NS;
        switch (rnd() & 7U) {
        case 0: case 1: case 2:
            if (slot[k]) drop(k);
            else { n = rsize(); take(k, (unsigned char *)malloc(n), n); }
            break;
        case 3:
            drop(k);
            n = rsize();
            take(k, (unsigned char *)malloc(n), n);
            break;
        case 4: case 5:
            n = rsize();
            if (!slot[k]) { take(k, (unsigned char *)realloc(0, n), n); break; }
            keep = len[k] < n ? len[k] : n;
            p = (unsigned char *)realloc(slot[k], n);
            if (n == 0U) { slot[k] = 0; mix(p); break; }
            if (!p) { mix(p); break; }
            slot[k] = p;
            check(k, keep);
            len[k] = n;
            memset(p, tag[k], n);
            mix(p);
            break;
        case 6:
            drop(k);
            n = rsize();
            p = (unsigned char *)calloc(n ? 1U + (rnd() & 3U) : 1U, n);
            if (p) for (j = 0; j < n; ++j) if (p[j]) { ++bad; break; }
            take(k, p, n);
            break;
        default:
            drop(k);
            break;
        }
    }
    printf("seed %u hash %lx bad %u\n", s, hash, bad);
    for (k = 0; k < NS; ++k) drop(k);
    p = (unsigned char *)malloc(1U);
    printf("  drained %s\n", (unsigned int)p == base ? "to base" : "NOT TO BASE");
    free(p);
}

static void *big[70];

int main(void)
{
    meminfo_t mi;
    unsigned int i, n, first, last, room, brk0, past, exact;
    void *p, *a, *b, *c, *g;
    unsigned char *t, *u;

    p = malloc(1U);
    base = (unsigned int)p;
    free(p);

    phase(1U, 3000U);
    phase(4242U, 3000U);
    phase(60001U, 3000U);

    /* Exact out-of-memory boundary.  Every check below is relative to
       meminfo(), so it holds for any heap capacity, stack reserve or
       program size (including a bank-1 library heap). */
    for (n = 0; n < 70U; ++n) {
        big[n] = malloc(1024U);
        if (!big[n]) break;
    }
    meminfo(&mi);
    printf("fill %s\n", (n >= 2U && n < 70U && mi.heap_growth < 1028U) ? "exact" : "WRONG");
    /* Consume the remaining growth exactly, when a minimal block still fits. */
    p = 0;
    last = 1;
    if (mi.heap_growth >= 6U) {
        p = malloc((mi.heap_growth - 4U) & 0xfffeU);
        meminfo(&mi);
        last = p != 0 && mi.heap_growth <= 1U;
    }
    printf("last %s\n", last ? "exact" : "WRONG");
    printf("full %s\n", malloc(1U) == 0 ? "null" : "WRONG");
    free(p);
    /* Free alternate blocks but keep the top one live, so no hole can merge
       with unused heap above the break whatever the parity of n. */
    first = n & 1U;
    for (i = first; i + 1U < n; i += 2U) free(big[i]);
    printf("holes %s\n", malloc(1026U) == 0 ? "null" : "WRONG");
    p = malloc(1024U);
    printf("reuse %s\n", p == big[first] ? "first" : "WRONG");
    free(p);
    for (i = first ^ 1U; i < n; i += 2U) free(big[i]);
    printf("huge %s %s %s\n", malloc(65535U) ? "WRONG" : "null",
           malloc(65534U) ? "WRONG" : "null", calloc(256U, 256U) ? "WRONG" : "null");

    /* A failed first-fit walk proves every hole is smaller than the request.
       A later request for the largest size that could still exist must find
       the hole rather than extend the heap. */
    a = malloc(30U);
    g = malloc(16U);
    free(a);
    b = malloc(32U);                    /* the 30-byte hole is too small */
    c = malloc(30U);
    printf("bound %s\n", (c == a && b && b != a) ? "exact" : "WRONG");
    free(b);
    free(c);
    free(g);

    /* Zero-sized requests yield distinct minimal blocks on every entry. */
    a = calloc(0U, 8U);
    b = calloc(300U, 0U);
    c = malloc(0U);
    g = realloc(0, 0U);
    printf("zero %s\n", (a && b && c && g && a != b && b != c && c != g) ? "blocks" : "WRONG");
    free(a);
    free(b);
    free(c);
    free(g);

    /* realloc grows the heap-top block in place up to the limit and no
       further; a request just past it (no address wrap) fails and leaves the
       block and the break untouched. */
    t = (unsigned char *)malloc(16U);
    memset(t, 0x5a, 16U);
    meminfo(&mi);
    room = mi.heap_growth & 0xfffeU;
    brk0 = mi.heap_break;
    u = (unsigned char *)realloc(t, 16U + room + 2U);
    meminfo(&mi);
    past = u == 0 && mi.heap_break == brk0 && t[0] == 0x5a && t[15] == 0x5a;
    u = (unsigned char *)realloc(t, 16U + room);
    meminfo(&mi);
    exact = u == t && mi.heap_growth <= 1U && u[0] == 0x5a && u[15] == 0x5a &&
            malloc(1U) == 0;
    printf("grow %s %s\n", past ? "refused" : "WRONG", exact ? "in-place" : "WRONG");
    free(u ? u : t);

    p = malloc(1U);
    printf("end %s\n", (unsigned int)p == base ? "base" : "WRONG");
    puts("tmallrnd: done");
    return 0;
}
