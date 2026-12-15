#include <stdio.h>
#include <stdarg.h>
#include <stdint.h>

struct H { int16_t k; va_list ap; };
static va_list g;

#define BODY(C, START) \
    int32_t r = 0; signed char sc; unsigned char uc; char c; int16_t s; uint16_t us; \
    START; \
    sc = va_arg(C, signed char); uc = va_arg(C, unsigned char); c = va_arg(C, char); \
    s = va_arg(C, int16_t); us = va_arg(C, uint16_t); \
    r += sc * 1 + uc * 3L + c * 5L + s * 7L + us * 11L; \
    r += (int32_t)(va_arg(C, signed char) < 0) * 100000L; \
    r += (int32_t)(va_arg(C, unsigned char) > 200) * 1000000L; \
    r += ((int32_t)va_arg(C, uint16_t) / 3) * 3L; \
    r += (va_arg(C, signed char) >> 2) * 2; \
    r += (uint8_t)(va_arg(C, uint8_t) + 100); \
    return r;

static int32_t c1(int32_t n, ...) { va_list ap; BODY(ap, va_start(ap, n)) }
static int32_t c2(int32_t n, ...) { BODY(g, va_start(g, n)) }
static int32_t c3(int32_t n, ...) { va_list ap; va_list *q = &ap; BODY(*q, va_start(*q, n)) }
static int32_t c4(int32_t n, ...) { struct H h; BODY(h.ap, va_start(h.ap, n)) }
static int32_t c5(int32_t n, ...) { va_list a[2]; int i = 1; BODY(a[i], va_start(a[i], n)) }

#define ARGS 0L, (signed char)-5, (unsigned char)250, (char)-100, (int16_t)-20000, (uint16_t)50000, \
  (signed char)-9, (unsigned char)222, (uint16_t)65000, (signed char)-60, (unsigned char)180

int main(void)
{
    printf("%ld\n", (long)c1(ARGS));
    printf("%ld\n", (long)c2(ARGS));
    printf("%ld\n", (long)c3(ARGS));
    printf("%ld\n", (long)c4(ARGS));
    printf("%ld\n", (long)c5(ARGS));
    return 0;
}
