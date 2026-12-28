/* BUG-275: a function pointer declared in a nested block without a typedef
 * gives its calls their type when they are built, as do the other nested
 * declarations that were typed late: volatile arrays, block externs and
 * pointers to volatile. */
#include <stdio.h>
#include <stdint.h>

struct P { int16_t a, b, c; };
int16_t counter = 40;
int32_t table[3] = { 100000L, 200000L, 300000L };

float e(int16_t x) { return x / 2.0f; }
int32_t ml(int16_t x) { return 100000L + x; }
int16_t mi(int16_t x) { return x + 7; }
uint8_t mu(uint8_t x) { return x + 1; }
struct P mp(int16_t x) { struct P r = { 0, 2, 3 }; r.a = x; return r; }
char *ms(int16_t x) { static char t[] = "word"; return t + x; }
int16_t apply(int16_t (*f)(int16_t), int16_t v) { return f(v); }

static void pointers(int16_t k)
{
    if (k > 0) {
        float (*q)(int16_t) = e;
        int32_t (*l)(int16_t) = ml;
        uint8_t (*u)(uint8_t) = mu;
        char *(*s)(int16_t) = ms;
        int16_t (*v[2])(int16_t) = { mi, mi };
        struct P (*p)(int16_t) = mp;
        struct P x;

        x = p(k);
        printf("%d %d %d\n", x.a, x.b, p(8).a);
        printf("%d %ld %ld\n", (int)(q(k) * 4), (long)(l(k) / 3), (long)(l(k) + u(k)));
        printf("%d %d %s %c\n", (int)sizeof(*s(1)), u(255) + 1, s(1), *s(2));
        printf("%d %d %d\n", v[1](k) * 2, apply(v[0], 5), (*v[k > 9])(1));
    }
    {
        int16_t (*e)(int16_t) = mi;

        printf("%d %d\n", e(k) + 2, e(k) > 9);
        {
            int32_t (*e)(int16_t) = ml;
            printf("%ld\n", (long)(e(k) * 2));
        }
        printf("%d\n", e(k) * 3);
    }
}

static void objects(int16_t n)
{
    int32_t w = 5;

    for (int16_t i = 0; i < n; i++) {
        extern int16_t counter;
        extern int32_t table[];
        volatile int32_t va[3];
        volatile uint8_t vb[4];
        volatile int16_t *vp = &counter;

        va[i] = table[i] + counter;
        vb[i] = (uint8_t)(va[i] >> 4);
        *vp += i;
        printf("%ld %d %d %ld\n", (long)(va[i] * 2), vb[i] + 1, *vp, (long)table[i] / 7);
        {
            uint8_t w = (uint8_t)(250 + i);
            w += 7;
            printf("%d ", w);
        }
        {
            int16_t w = 1000;
            w *= 2;
            printf("%d ", w + i);
        }
        w += i;
        printf("%ld\n", (long)w);
    }
}

int main(void)
{
    pointers(3);
    objects(3);
    printf("%d %d\n", counter, (int)e(8));
    return 0;
}
