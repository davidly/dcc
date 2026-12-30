/* A pointer to an element that takes the address of a whole array, and `*&`
 * of a compound literal and of a variable-length array. */
#include <stdint.h>
#include <stdio.h>

int16_t n[4] = { 5, 6, 7, 8 };

static inline int16_t second(int16_t (*p)[4]) { return (*p)[1]; }

static int16_t cast(void) { int16_t *p = (int16_t *)&n; return *p * 10 + p[1]; }
static int16_t row(void) { int16_t *p = *(int16_t (*)[4])&n; return *p * 10 + p[1]; }
static int16_t assigned(void)
{
    int16_t (*p)[4], *q = *(p = &n);

    return *q * 10 + (*p)[2];
}
static int16_t literal(void)
{
    int16_t *p = *&(int16_t[4]){ 1, 2, 3, 4 };

    return p[0] * 10 + p[3];
}
static int16_t variable(int16_t k)
{
    int16_t v[k];
    int16_t *p = *&v;

    v[0] = 9;
    v[1] = 8;
    return *p * 10 + p[1];
}
static int16_t local(void)
{
    char text[4] = "xyz";
    char *p = (char *)&text;

    return *p == 'x' && p[2] == 'z';
}

int main(void)
{
    printf("%d %d\n", cast(), row());
    printf("%d %d\n", assigned(), literal());
    printf("%d %d\n", variable(3), second(&n));
    printf("%d\n", local());
    printf("%d %d %d %s\n", *&(int16_t){ 5 }, *&(char){ 6 }, *&(int32_t){ 70000L } == 70000L, *&(char *){ "abc" });
    return 0;
}
