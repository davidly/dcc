/* Struct values from a comma, assignment, conditional, dereference or index,
 * used as by-value and variadic arguments, returned values, discarded
 * statements and local array initializer elements (a call result), for
 * structs of 1, 2, 3, 4, 6 and 8 bytes. Every consumer takes the value
 * through the one struct-value predicate; a discarded value is evaluated for
 * its side effects only. */
#include <stdint.h>
#include <stdio.h>
#include <stdarg.h>

static int calls;

#define STRUCT_FORMS(N) \
struct T##N { int8_t b[N]; }; \
static struct T##N mk##N(int k) \
{ \
    struct T##N s; \
    int i; \
    ++calls; \
    for (i = 0; i < N; ++i) \
        s.b[i] = (int8_t)(k + i); \
    return s; \
} \
static int32_t sum##N(struct T##N s) \
{ \
    int32_t t = 0; \
    int i; \
    for (i = 0; i < N; ++i) \
        t = t * 7 + s.b[i]; \
    return t; \
} \
static int32_t sumk##N(int32_t k, struct T##N s, int32_t m) \
{ \
    return sum##N(s) * k + m; \
} \
static struct T##N ret_comma##N(int32_t c, struct T##N a, struct T##N b) \
{ \
    return (c++, b); \
} \
static struct T##N ret_assign##N(struct T##N a, struct T##N b) \
{ \
    struct T##N x; \
    return x = a; \
} \
static struct T##N ret_nested##N(int32_t c, struct T##N a, struct T##N b) \
{ \
    struct T##N x; \
    return (c++, x = c ? a : b); \
} \
static void var##N(int32_t n, ...) \
{ \
    va_list ap; \
    struct T##N s; \
    va_start(ap, n); \
    while (n-- > 0) { \
        s = va_arg(ap, struct T##N); \
        printf(" %ld", (long)sum##N(s)); \
    } \
    va_end(ap); \
    printf("\n"); \
} \
static void run##N(int32_t c) \
{ \
    struct T##N a = mk##N(1), b = mk##N(20), x, y, *p = &b, arr[2]; \
    struct T##N e[3] = { a, mk##N(5), *p }; \
    int32_t before; \
    int32_t r; \
    int32_t d = 0; \
    arr[0] = a; \
    arr[1] = b; \
    printf("size %d\n", N); \
    r = sum##N(arr[c] = a); \
    printf("arg assign index %ld\n", (long)r); \
    r = sum##N((x = b)); \
    printf("arg assign %ld %ld\n", (long)r, (long)sum##N(x)); \
    r = sum##N((c++, b)); \
    printf("arg comma %ld c %ld\n", (long)r, (long)c); \
    r = sumk##N(3, (c--, a), 11); \
    printf("arg mixed %ld\n", (long)r); \
    r = sum##N(c ? a : b); \
    printf("arg cond %ld\n", (long)r); \
    x = ret_comma##N(c, a, b); \
    printf("ret comma %ld\n", (long)sum##N(x)); \
    x = ret_assign##N(a, b); \
    printf("ret assign %ld\n", (long)sum##N(x)); \
    x = ret_nested##N(c, a, b); \
    printf("ret nested %ld\n", (long)sum##N(x)); \
    before = calls; \
    c ? a : b; \
    (void)(c ? a : b); \
    c ? mk##N(3) : mk##N(4); \
    (void)(c ? mk##N(5) : a); \
    (c++, a); \
    (void)(c--, b); \
    printf("discard cond calls %ld c %ld\n", (long)(calls - before), (long)c); \
    before = calls; \
    *p; \
    arr[c]; \
    (void)*p; \
    (void)arr[c]; \
    (x = a); \
    (void)(x = b); \
    printf("discard lvalue calls %ld x %ld\n", (long)(calls - before), \
           (long)sum##N(x)); \
    printf("var call"); \
    var##N(2, mk##N(2), mk##N(3)); \
    printf("var cond"); \
    var##N(2, c ? a : b, !c ? a : b); \
    printf("var assign"); \
    var##N(2, (x = a), (y = b)); \
    printf("var comma"); \
    var##N(2, (c++, a), (d++, b)); \
    c -= (int32_t)d; \
    printf("var lvalue"); \
    var##N(2, *p, arr[c]); \
    printf("elems %ld %ld %ld\n", (long)sum##N(e[0]), (long)sum##N(e[1]), \
           (long)sum##N(e[2])); \
}

STRUCT_FORMS(1)
STRUCT_FORMS(2)
STRUCT_FORMS(3)
STRUCT_FORMS(4)
STRUCT_FORMS(6)
STRUCT_FORMS(8)

int main(void)
{
    run1(0);
    run2(1);
    run3(0);
    run4(1);
    run6(0);
    run8(1);
    printf("calls %d\n", calls);
    return 0;
}
