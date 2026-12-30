/* BUG-386: `*&n` of an array is n, so a pointer that gets it points to the
 * first element and not to the whole array. */
#include <stdint.h>
#include <stdio.h>

typedef struct { int16_t x, y; } St;

int16_t n[4] = { 5, 6, 7, 8 };
int32_t w[3] = { 70000, 2, 3 };
St s[2] = { { 1, 2 }, { 3, 4 } };
int16_t one = 1;

static inline int16_t first(int16_t *p) { return *p; }
static inline int32_t wide(int32_t *p) { return *p + p[1]; }
static inline int16_t member(St *p) { return (*p).y; }

int main(void)
{
    int8_t b[3] = { 9, 10, 11 };
    static int16_t t[2] = { 21, 22 };
    int16_t *p = *&n;
    int8_t *q = *(&b);
    int16_t *r = *&t;
    int32_t *v = *(one ? &w : &w);
    int16_t (*whole)[4] = &n;

    printf("%d %d %d\n", *p, p[1], *(p + 2));
    printf("%d %d %d\n", *q, *r, r[1]);
    printf("%d %ld %d\n", first(*&n), (long)wide(*&w), member(*&s));
    printf("%d %ld %d %d\n", first(*&*&n), (long)*v, (*whole)[3], first((0, *&n)));
    return 0;
}
