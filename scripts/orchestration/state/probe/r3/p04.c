#include <stdio.h>
#include <stdarg.h>
#include <stdint.h>
#include <limits.h>
#if INT_MAX > 32767
typedef double vaf;
#else
typedef float vaf;
#endif

struct S1 { int8_t a; };
struct S5 { int16_t a; int16_t b; int8_t c; };
struct H { int16_t k; va_list ap; };
static va_list g_ap;

#define BODY(LASTV) \
    struct H h; va_list *q; va_list loc; int32_t a, b; \
    va_start(g_ap, LASTV); a = va_arg(g_ap, int32_t); b = va_arg(g_ap, int32_t); \
    va_end(g_ap); \
    va_start(h.ap, LASTV); a = a * 10 + va_arg(h.ap, int32_t); b = b * 10 + va_arg(h.ap, int32_t); va_end(h.ap); \
    q = &loc; va_start(*q, LASTV); a = a * 10 + va_arg(*q, int32_t); b = b * 10 + va_arg(*q, int32_t); va_end(*q); \
    return a * 1000 + b;

static int32_t c1(int8_t c, ...) { BODY(c) }
static int32_t c2(int16_t c, ...) { BODY(c) }
static int32_t c3(int32_t c, ...) { BODY(c) }
static int32_t c4(vaf c, ...) { BODY(c) }
static int32_t c5(const char *c, ...) { BODY(c) }
static int32_t c6(struct S5 c, ...) { BODY(c) }
static int32_t c7(struct S1 c, ...) { BODY(c) }
static int32_t c8(uint8_t c, int32_t d, ...) { BODY(d) }

int main(void)
{
    struct S5 s5 = {1, 2, 3};
    struct S1 s1 = {4};
    printf("%ld\n", (long)c1(1, 3L, 4L));
    printf("%ld\n", (long)c2(1, 3L, 4L));
    printf("%ld\n", (long)c3(1L, 3L, 4L));
    printf("%ld\n", (long)c4((vaf)1.5, 3L, 4L));
    printf("%ld\n", (long)c5("x", 3L, 4L));
    printf("%ld\n", (long)c6(s5, 3L, 4L));
    printf("%ld\n", (long)c7(s1, 3L, 4L));
    printf("%ld\n", (long)c8(1, 9L, 3L, 4L));
    return 0;
}
