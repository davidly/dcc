/* Functions declared inside a function body (plain and `extern`, in nested
 * blocks and at function level, before the definition, redeclared in an inner
 * block, mixed with object declarators): the call is typed by the prototype,
 * so 32-bit, float, pointer, narrow and struct results and narrow parameters
 * convert like a file-scope declaration. */
#include <stdint.h>
#include <stdio.h>

struct V { int16_t x, y; };

static int32_t gv = 77;
static int hits;

static void nested(void);
static void redeclared(void);
static void bodies(int32_t n);
static void function_level(void);
static void declarator_list(void);

int main(void)
{
    {
        int32_t mul32(int32_t, int8_t);
        int8_t c = 3;
        printf("mul32 %ld\n", (long)mul32(100000, c));
    }
    {
        extern uint32_t big(void);
        printf("big %lu\n", (unsigned long)big());
    }
    {
        float half(float);
        printf("half %d\n", (int)(half(9.0f) * 10.0f));
    }
    {
        extern int32_t *where(void);
        int32_t *p = where();
        *where() = 99;
        printf("where %ld %ld\n", (long)*p, (long)gv);
    }
    {
        extern struct V mk(int16_t);
        struct V v = mk(4);
        printf("mk %d %d %d\n", mk(3).y, v.x, v.y);
    }
    {
        uint8_t low(int32_t);
        printf("low %u\n", (unsigned)low(0x12345L));
    }
    nested();
    redeclared();
    bodies(2);
    function_level();
    declarator_list();
    return 0;
}

static void nested(void)
{
    {
        void bump(void);
        {
            int32_t mul32(int32_t a, int8_t b);
            int8_t c = -3;
            bump();
            bump();
            printf("nested %ld %d\n", (long)mul32(70000, c), hits);
        }
    }
}

static void redeclared(void)
{
    int32_t mul32(int32_t, int8_t);

    {
        int32_t mul32(int32_t x, int8_t y);
        printf("inner %ld\n", (long)mul32(70000, 2));
    }
    printf("outer %ld\n", (long)mul32(40000, 2));
}

static void bodies(int32_t n)
{
    if (n > 1) {
        uint32_t big(void);
        printf("if %lu\n", (unsigned long)big());
    }
    while (n > 0) {
        extern float half(float);
        printf("while %d\n", (int)(half(7.0f) * 2.0f));
        n--;
    }
    for (n = 0; n < 2; n++) {
        char *name(void);
        printf("for %s\n", name());
    }
}

static void function_level(void)
{
    int32_t mul32(int32_t, int8_t);
    extern struct V mk(int16_t);
    float half(float);
    int8_t c = 5;
    int32_t r = mul32(100000, c);

    printf("level %ld %d %d\n", (long)r, mk(c).y, (int)half(5.0f));
}

static void declarator_list(void)
{
    int32_t third(int32_t *), tmp = 5, *q = &tmp;
    int32_t table[3];

    table[0] = 10;
    table[1] = 20;
    table[2] = 30;
    printf("list %ld %ld %ld\n", (long)third(table), (long)tmp, (long)*q);
}

int32_t mul32(int32_t a, int8_t b)
{
    return a * b;
}

uint32_t big(void)
{
    return 4000000001u;
}

float half(float f)
{
    return f / 2.0f;
}

int32_t *where(void)
{
    return &gv;
}

struct V mk(int16_t k)
{
    struct V r;

    r.x = k;
    r.y = (int16_t)(k * 2);
    return r;
}

uint8_t low(int32_t v)
{
    return (uint8_t)v;
}

void bump(void)
{
    hits++;
}

char *name(void)
{
    return "dcc";
}

int32_t third(int32_t *p)
{
    return p[2];
}
