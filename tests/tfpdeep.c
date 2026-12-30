/* BUG-393: a pointer to a pointer to a function pointer steps, is read and is
 * called through like any other, whatever the function returns. */
#include <stdint.h>
#include <stdio.h>

typedef void (*action)(int);
typedef int32_t (*number)(int);
struct holder { char tag; action **a; number **n[2]; };

int last;

static void add(int x) { last = x + 10; }
static void sub(int x) { last = x - 10; }
static int32_t big(int x) { return 70000L + x; }
static int32_t small(int x) { return x; }

action actions[4] = { add, sub, add, sub }, *some[2] = { actions, actions + 1 }, **top[1] = { some };
number numbers[3] = { big, small, big }, *few[2] = { numbers, numbers + 1 };

static int place(action *p) { return (int)(p - actions); }

static void steps(action **w, action ***v)
{
    action *p = *w + 1;

    printf("%d %d %d", place(p), place(**v), place(v[0][1] + 1));
    p = (*w)++;
    printf(" %d %d", place(p), place(*w));
    *w += 2;
    printf(" %d", place(*w));
    *w -= 3;
    printf(" %d %d\n", place(some[0]), (int)(sizeof **w == sizeof(action)));
}

static void calls(action **w, action ***v, struct holder *h)
{
    (**w)(1);
    printf("%d", last);
    (*w[1])(1);
    printf(" %d", last);
    (*(*w + 1))(2);
    printf(" %d", last);
    (***v)(3);
    printf(" %d", last);
    h->a[0][1](4);
    printf(" %d\n", last);
    printf("%ld %ld\n", (long)(**h->n[1])(5), (long)(*(*few + 1))(6));
}

static void *bump(void **heap, int n)
{
    return *heap += n;
}

int main(void)
{
    static char room[300];
    struct holder h = { 0, some, { 0, few } };
    void *heap = room;
    char *at = room, **to = &at;

    steps(some, top);
    calls(some, top, &h);
    printf("%d", (int)((char *)bump(&heap, 255) - room));
    printf(" %d", (int)((char *)bump(&heap, 2) - room));
    if (*to += 3)
        printf(" %d\n", (int)(at - room));
    return 0;
}
