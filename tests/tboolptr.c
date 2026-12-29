/* A pointer returned as _Bool (BUG-365). */
#include <stdio.h>
#include <stdbool.h>

struct node { struct node *next; int tab[3]; };

static int g;
static struct node a, b;
static int inc(int v) { return v + 1; }

static bool plain(const char *p) { return p; }
static bool address(void) { return &g; }
static bool member(const struct node *n) { return n->next; }
static bool row(struct node *n) { return n->tab; }
static bool step(char *p, int i) { return p + i; }
static bool pick(int c, int *p) { return c ? p : (int *)0; }
static bool call(int (*f)(int)) { return f; }
static bool deep(char **pp) { return *pp; }

int main(void)
{
    char text[4] = "ab";
    char *none = 0;
    char *some = text;

    a.next = &b;
    printf("%d %d %d\n", plain(0), plain(text), address());
    printf("%d %d %d\n", member(&a), member(&b), row(&a));
    printf("%d %d %d\n", step(text, 1), pick(1, &g), pick(0, &g));
    printf("%d %d\n", call(inc), call(0));
    printf("%d %d\n", deep(&none), deep(&some));
    printf("%d\n", plain((const char *)0x100) + plain((const char *)0x8000));
    return 0;
}
