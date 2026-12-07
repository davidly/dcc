/* Reused function-scoped labels must not hide a later MIR emission error.
 * Initializing a local aggregate from a conditional of struct-returning calls
 * is valid C but is still declined by the generated emitters, including full
 * debug.
 * DCC-EXPECT-ERROR: MIR emission is required
 */
#include <stdint.h>
#include <stdio.h>

struct S { int32_t a; float b; int16_t c[3]; };
static struct S make(int32_t n) { struct S s = { n, 1.0f, { 1, 2, 3 } }; return s; }
static uint16_t first(void) { L1:; return 1; }
static uint16_t second(void) { { L1:; } return 2; }

static int16_t third(int32_t n)
{
    struct S value = (n ? make(1) : make(2));
    return value.a;
}

int main(void)
{
    printf("labels %u %u\n", (unsigned)first(), (unsigned)second());
    printf("third %d\n", (int)third((int32_t)1));
    return 0;
}
