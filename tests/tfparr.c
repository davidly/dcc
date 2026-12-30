/* BUG-317: a call through `*`, `*&` or an element of what yields a function pointer
 * reads the pointer and has the prototype of the function. */
#include <stdint.h>
#include <stdio.h>

typedef void (*action)(int32_t);
typedef int32_t (*number)(int32_t);
typedef float (*real)(int16_t, float);
struct table { char tag; number n[2], *p, **w; };

int32_t seen;

static void plain(int32_t x) { seen = x + 1; }
static void twice(int32_t x) { seen = x * 2; }
static int32_t up(int32_t x) { return x + 1; }
static int32_t triple(int32_t x) { return x * 3; }
static float half(int16_t x, float y) { return x + y / 2; }
static float times(int16_t x, float y) { return x * y; }

action actions[2] = { plain, twice }, *some[2] = { actions, actions + 1 };
number numbers[2] = { up, triple }, *few[2] = { numbers, numbers + 1 };
real reals[2] = { half, times }, *pair[1] = { reals };
int32_t (*spelled[2])(int32_t) = { triple, up };

static void show(void)
{
    printf(" %ld", (long)seen);
}

static void arrays(number list[2], int k)
{
    number local[2];

    local[0] = triple;
    local[1] = up;
    printf("%ld %ld", (long)(*numbers)(70000L), (long)(*(numbers + 1))(70000L));
    printf(" %ld %ld", (long)(*list)(5), (long)(*(list + k))(5));
    printf(" %ld %ld", (long)(*local)(70000L), (long)(*(local + k))(70000L));
    printf(" %ld %ld\n", (long)(*spelled)(6), (long)(*(k ? numbers + 1 : numbers))(6));
}

static void pointers(number *p, number **w, struct table *t)
{
    number f;

    printf("%ld %ld", (long)(*p)(70000L), (long)(*(p + 1))(70000L));
    printf(" %ld", (long)(*p++)(8));
    printf(" %ld", (long)(*p)(8));
    printf(" %ld %ld", (long)(*w)[1](70000L), (long)(*(*w + 1))(70000L));
    printf(" %ld", (long)(f = *w[1])(70000L));
    printf(" %ld %ld %ld\n", (long)(*t->n)(1), (long)(*t->p)(2), (long)(*t->w)[1](3));
    printf("%d %d\n", (int)(*reals)(3, 4), (int)(*pair)[1](3, 4));
}

static void nothing(action *p, action **w, int k)
{
    (*actions)(5);
    show();
    (*(k ? actions + 1 : actions))(5);
    show();
    (*p++)(6);
    show();
    (*w)[1](7);
    show();
    (*(*w + k))(8);
    show();
    printf("\n");
}

static void addressed(number f, number *p, int k)
{
    number g = triple;

    printf("%ld %ld", (long)(*&f)(70000L), (long)(*&g)(70000L));
    printf(" %ld %ld", (long)(*&*p)(70000L), (long)(*&p[1])(70000L));
    printf(" %ld %ld\n", (long)(*&numbers[k])(70000L), (long)(**&f)(70000L));
}

int main(void)
{
    struct table t = { 0, { triple, up }, numbers, few };

    arrays(numbers, 1);
    pointers(numbers, few, &t);
    nothing(actions, some, 1);
    addressed(up, numbers, 1);
    return 0;
}
