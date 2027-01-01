/* A static inline function that takes the address of its parameter has a copy of
 * the argument: it does not change the caller's variable (BUG-413). */
#include <stdio.h>

static void inc(int *q) { *q += 2; }
static void step(int **pp) { ++*pp; }

static inline int call(int n) { inc(&n); return n; }
static inline int local(int n) { int *z = &n; *z += 2; return n; }
static inline int deref(int n) { return (*&n += 2); }
static inline int moved(int *p) { step(&p); return *p; }
static inline int twice(int *p) { int **q = &p; return **q; }
static inline int second(int *p) { return (&p)[0][1]; }
static inline int reads(int n) { int *z = &n; return *z * *z + 1; }
static inline int reset(int n) { int *z = &n; *z = 1; return n; }
static inline char small(char c) { char *z = &c; return (char)(*z + 1); }

int main(void)
{
    int x = 5, l[3], *p = l;

    l[0] = 1;
    l[1] = 2;
    l[2] = 3;
    printf("%d %d\n", call(x), x);
    printf("%d %d\n", local(x), x);
    printf("%d %d\n", deref(x), x);
    printf("%d %d\n", call(5), local(x + 1));
    printf("%d %d\n", moved(p), *p);
    printf("%d %d %d\n", twice(l + 1), twice(p), second(l + 1));
    printf("%d %d %d %d\n", reads(x + 1), reads(x), reads(3), x);
    printf("%d %d %c\n", reset(x), x, small('a'));
    return 0;
}
