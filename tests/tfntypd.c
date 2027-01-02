/* Objects, members, parameters, results and lists of `Fn *`, with Fn a typedef
 * of a function type (BUG-366). */
#include <stdint.h>
#include <stdio.h>

typedef int16_t Fn(int16_t);
typedef int16_t None(void);
typedef int32_t Mixed(int16_t, int32_t, char);
typedef char *Name(int16_t);
typedef Fn *Pick(int16_t);

static int16_t inc(int16_t x) { return x + 1; }
static int16_t twice(int16_t x) { return x * 2; }
static int16_t seven(void) { return 7; }
static int32_t mixed(int16_t a, int32_t b, char c) { return a + b + c; }
static char *name(int16_t x) { return x ? "yes" : "no"; }
static Fn *pick(int16_t x) { return x ? inc : twice; }

struct S { Fn *a; Fn *t[3]; Fn **pp; union { Fn *u; int16_t w; } un; };
struct N { Fn *f; struct N *next; };

Fn *table[] = { inc, twice };
Fn *grid[2][2] = { { inc, twice }, { twice, inc } };
Fn *ga = inc, *gb = twice;
Fn **gp = &gb;
Fn *volatile gv = twice;
static Fn *const gc = inc;
struct S gs = { inc, { twice, inc, twice }, &ga, { inc } };
struct N n2 = { twice, 0 }, n1 = { inc, &n2 };

static int16_t one(Fn *f, int16_t x) { return (*f)(x) + f(x); }
static int16_t adjusted(Fn f, int16_t x) { return (*f)(x) + f(x); }
static int16_t pointer(Fn **f, int16_t x) { return (**f)(x) * 10 + f[1](x); }
static int16_t list(Fn *f[], int16_t n, int16_t x)
{
    int16_t i, sum = 0;

    for (i = 0; i < n; ++i)
        sum += (*f[i])(x) + (**(f + i))(x);
    return sum;
}
static int16_t old_style(f, g) Fn *f; Fn g; { return (*f)(3) + (*g)(4); }
static inline Fn *same(Fn *f) { return f; }
static Fn **address(void) { return &ga; }

int main(void)
{
    struct S *p = &gs, copy;
    struct N *n;
    Fn *l[2], **q = table;
    static Fn *st[2] = { twice, inc };
    None *none = seven;
    Mixed *mix = mixed;
    Name *nm = name;
    Pick *pk = pick;

    l[0] = inc;
    l[1] = table[1];
    copy = gs;
    printf("%d %d %d %d\n", table[0](3), table[1](3), (**q)(4), q[1](4));
    printf("%d %d %d\n", grid[1][0](5), (*grid[0][1])(6), (**grid[1])(7));
    printf("%d %d %d\n", one(ga, 3), adjusted(gb, 4), pointer(l, 5));
    printf("%d %d %d\n", list(table, 2, 5), list(grid[1], 2, 6), old_style(inc, twice));
    printf("%d %d %d %d\n", p->a(1), (*p->t[1])(2), (**p->pp)(3), copy.un.u(4));
    printf("%d %d %d\n", gv(4), gc(4), (**gp)(4));
    printf("%d %d %d\n", st[0](8), (*same(st[1]))(8), (**address())(9));
    printf("%d %ld %s\n", none(), (long)(*mix)(1, 50000L, 2), nm(0));
    printf("%d %d\n", pk(1)(5), (*(*pk)(0))(5));
    for (n = &n1; n != NULL; n = n->next)
        printf("%d\n", (*n->f)(10));
    {
        typedef Fn *T;
        T u[2] = { twice, inc };
        Fn *k = u[1];

        printf("%d %d %d\n", u[0](11), k(11), (int)(sizeof u / sizeof k));
    }
    return 0;
}
