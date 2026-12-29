/* The rows of `k ? 0 : p`, and members of the structs of any row expression. */
#include <stdint.h>
#include <stdio.h>
struct T { int8_t b; int16_t c; };
struct T m[3][2];
static void members(void)
{
    struct T (*p)[2] = m, t;
    (*p++)[1].c = 500;
    (*p)[0].b = 6;
    (*++p)[1].c = 7;
    t = (*p--)[1];
    printf("%d %d %d %d\n", m[0][1].c, m[1][0].b, t.c, (int)(p - m));
    (*(p += 1))[0] = t;
#ifdef DCC_HOST_VALIDATE_PRELUDE_H
    int value = (*p--)[0].c;
    printf("%d %d %d\n", m[2][0].c, value, (&(*p++)[1])->c);
#else
    printf("%d %d %d\n", m[2][0].c, (*p--)[0].c, (&(*p++)[1])->c);
#endif

}
int16_t a[4][3] = { { 1, 2, 3 }, { 4, 5, 6 }, { 7, 8, 9 }, { 10, 11, 12 } };
int main(void)
{
    int k = 1;
    int16_t (*p)[3] = a;
    int16_t (*q)[3];
    q = k ? 0 : p; printf("%d\n", q == 0);
    k = 0;
    printf("%d\n", (k ? 0 : p)[1][2]);
    printf("%d\n", *(*((k ? (void *)0 : p) + 2) + 1));
    printf("%d\n", (k ? p : 0) == 0);
    members();
    return 0;
}
