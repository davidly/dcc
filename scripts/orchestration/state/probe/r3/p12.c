#include <stdio.h>
#include <stdarg.h>
#include <stdint.h>

struct S8 { int32_t a; int32_t b; };
struct H { int16_t k; va_list ap; };
static va_list g;
static va_list *np(void) { static int c; ++c; return &g; }

#define BODY(C, ST) \
    int32_t r = 0; int32_t *p; struct S8 *sp; char **cp; \
    ST; \
    r += va_arg(C, int32_t *)[1]; \
    r += *(va_arg(C, int32_t *) + 2) * 10; \
    r += va_arg(C, struct S8 *)->b * 100; \
    r += (va_arg(C, struct S8 *) + 1)->a * 1000; \
    p = va_arg(C, int32_t *); \
    r += (int32_t)(va_arg(C, int32_t *) - p) * 10000; \
    r += va_arg(C, char **)[1][1] * 100000L; \
    *va_arg(C, int16_t *) = 77; \
    (*va_arg(C, int32_t *))++; \
    (*va_arg(C, int32_t *)) += 5; \
    r += (int32_t)sizeof(va_arg(C, int32_t)) + (int32_t)sizeof(va_arg(C, struct S8)); \
    return r;

static int32_t b1(int32_t n, ...) { va_list ap; BODY(ap, va_start(ap, n)) }
static int32_t b2(int32_t n, ...) { BODY(g, va_start(g, n)) }
static int32_t b3(int32_t n, ...) { va_list ap; va_list *q = &ap; BODY(*np(), va_start(g, n)) }
static int32_t b4(int32_t n, ...) { struct H h; BODY(h.ap, va_start(h.ap, n)) }
static int32_t b5(int32_t n, ...) { va_list a[2]; int i = 1; BODY(a[i], va_start(a[i], n)) }

int main(void)
{
    int32_t arr1[3] = {1, 2, 3};
    int32_t arr2[3] = {4, 5, 6};
    int32_t arr3[4] = {7, 8, 9, 10};
    struct S8 ss[3] = {{1, 2}, {3, 4}, {5, 6}};
    struct S8 ss2[3] = {{1, 2}, {3, 4}, {5, 6}};
    char *strs[2] = {"ab", "cd"};
    int16_t h = 0;
    int32_t u = 0, v = 0;
    printf("%ld\n", (long)b1(0L, arr1, arr2, ss, ss2, arr3, arr3 + 3, strs, &h, &u, &v));
    printf("%d %ld %ld\n", (int)h, (long)u, (long)v);
    h = 0; u = 0; v = 0;
    printf("%ld\n", (long)b2(0L, arr1, arr2, ss, ss2, arr3, arr3 + 3, strs, &h, &u, &v));
    printf("%d %ld %ld\n", (int)h, (long)u, (long)v);
    h = 0; u = 0; v = 0;
    printf("%ld\n", (long)b3(0L, arr1, arr2, ss, ss2, arr3, arr3 + 3, strs, &h, &u, &v));
    printf("%d %ld %ld\n", (int)h, (long)u, (long)v);
    h = 0; u = 0; v = 0;
    printf("%ld\n", (long)b4(0L, arr1, arr2, ss, ss2, arr3, arr3 + 3, strs, &h, &u, &v));
    printf("%d %ld %ld\n", (int)h, (long)u, (long)v);
    h = 0; u = 0; v = 0;
    printf("%ld\n", (long)b5(0L, arr1, arr2, ss, ss2, arr3, arr3 + 3, strs, &h, &u, &v));
    printf("%d %ld %ld\n", (int)h, (long)u, (long)v);
    return 0;
}
