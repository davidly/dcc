/* Struct results assigned to block locals, through function pointers,
 * members, conditionals and commas. */
#include <stdio.h>
struct S { int a, b; char c[3]; };
static struct S item = { 1, 2, "x" };
static struct S mk(int a, int b) { struct S s; s.a = a; s.b = b; s.c[0] = 'q'; s.c[1] = 0; s.c[2] = 0; return s; }
struct T { struct S (*f)(int, int); struct S in; };
int main(void)
{
    struct S (*fp)(int, int) = mk;
    {
        struct S item, other;
        struct T t;
        t.f = mk;
        item = fp(3, 4);
        other = (*fp)(5, 6);
        printf("%d %d %s %d %d\n", item.a, item.b, item.c, other.a, other.b);
        other = t.f(7, 8);
        t.in = mk(9, 10);
        item = other;
        printf("%d %d %d %d\n", item.a, other.b, t.in.a, t.in.b);
        item = t.in = mk(11, 12);
        printf("%d %d\n", item.a, item.b);
        (item = mk(13, 14));
        printf("%d %d\n", item.a, (other = item).b);
        item = item.a > 3 ? mk(1, 5) : other;
        printf("%d %d\n", item.a, item.b);
        item = (fp(2, 3), mk(8, 9));
#ifdef DCC_HOST_VALIDATE_PRELUDE_H
        other = item;
        printf("%d %d %d\n", other.a, other.b, (item = mk(21, 22)).b);
#else
        printf("%d %d %d\n", item.a, item.b, (item = mk(21, 22)).b);
#endif
    }
    printf("%d %d %s\n", item.a, item.b, item.c);
    return 0;
}
