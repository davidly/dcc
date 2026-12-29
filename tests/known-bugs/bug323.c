/* BUG-323: a type holds two pointer levels, so a third one is lost. */
#include <stdint.h>
#include <stdio.h>

int16_t i = 5, *p = &i, **pp[2] = { &p, &p };

struct P { int16_t b; } y = { 20 };
struct P *find(void) { return &y; }
struct P *(*f[2])(void) = { find, find };
typedef struct P *(*F)(void);
F *g = &f[1];

static int first(struct P *(*a[2])(void)) { return (*a)()->b; }

int main(void)
{
    int16_t ***q = pp;

    printf("%d\n", first(f));
    printf("%d\n", (*g)()->b);
    printf("%d %d\n", ***q, ***(pp + 1));
    return 0;
}
