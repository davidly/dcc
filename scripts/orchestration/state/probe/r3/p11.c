#include <stdio.h>
#include <stdarg.h>
#include <stdint.h>

struct S8 { int32_t a; int32_t b; };
struct H { int16_t k; va_list ap; };
static va_list g;

static inline int32_t nx(va_list *q) { return va_arg(*q, int32_t); }
static inline int16_t nx16(va_list *q) { return va_arg(*q, int16_t); }
static inline struct S8 nxs(va_list *q) { return va_arg(*q, struct S8); }
static inline int32_t nxh(struct H *h) { return va_arg(h->ap, int32_t); }
static inline int32_t nxg(void) { return va_arg(g, int32_t); }
static inline int32_t nxi(va_list *aps, int i) { return va_arg(aps[i], int32_t); }
static inline void skip(va_list *q) { (void)va_arg(*q, int32_t); }
static inline void skipg(void) { (void)va_arg(g, int32_t); }

static int32_t i1(int32_t n, ...)
{
    va_list ap;
    struct H h;
    va_list arr[2];
    int32_t r = 0;
    int i = 0;
    va_start(ap, n);
    r += nx(&ap) * 1;
    r += nx(&ap) * 10;
    skip(&ap);
    r += nx(&ap) * 100;
    r += nxs(&ap).b * 1000;
    r += (int32_t)nx16(&ap) * 10000;
    va_end(ap);
    va_start(h.ap, n);
    r += nxh(&h) + nxh(&h);
    va_start(arr[1], n);
    r += nxi(arr, i + 1) * 3 + nxi(arr, 1);
    va_start(g, n);
    r += nxg() + nxg();
    skipg();
    r += nxg() * 7;
    return r;
}

int main(void)
{
    struct S8 s = {8, 9};
    printf("%ld\n", (long)i1(0L, 1L, 2L, 3L, 4L, s, (int16_t)5));
    return 0;
}
