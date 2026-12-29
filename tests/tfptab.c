/* A file-scope table of function pointers whose initializer gives its length (BUG-361). */
#include <stdio.h>
#include <stdint.h>

static int16_t inc(int16_t a) { return a + 1; }
static int16_t twice(int16_t a) { return a * 2; }
static int32_t big(int16_t a) { return a * 100000L; }
static void say(const char *s) { printf("say %s\n", s); }

static int16_t (*ops[])(int16_t) = { inc, twice, inc };
int32_t (*const wide[])(int16_t) = { big };
static void (*said[])(const char *) = { say, 0 };
int16_t (*picked[])(int16_t) = { [2] = twice, [0] = inc };
extern int16_t (*later[])(int16_t);

static int16_t use_later(int16_t a) { return later[1](a); }
int16_t (*later[])(int16_t) = { twice, inc };

int main(void)
{
    uint8_t i;

    for (i = 0; i < sizeof ops / sizeof ops[0]; ++i)
        printf("%d ", ops[i](i + 10));
    printf("%d %ld\n", (int)(sizeof wide / sizeof wide[0]), (long)wide[0](-3));
    for (i = 0; said[i]; ++i)
        said[i]("hello");
    printf("%d %d %d\n", picked[0](7), picked[1] == 0, (*picked[2])(7));
    printf("%d\n", use_later(5));
    return 0;
}
