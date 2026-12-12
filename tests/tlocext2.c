/* Block-scope extern declarations: an extern names the global even beside a
 * same-named local, in the same block or an enclosing one, and the global's
 * own width, stride and extent apply to every use. */
#include <stdint.h>
#include <stdio.h>

int32_t gv = 5;
int16_t ga[3] = { 1, 2, 3 };
uint8_t gb = 250;
uint16_t gtab[4] = { 100, 200, 65000, 3 };
uint16_t *gp = gtab;
int8_t gs[2] = { -5, 7 };
static uint8_t bytes[2] = { 1, 2 };

static int e6(void)
{
    int r = 0;
    int i;

    for (i = 0; i < 2; i++) {
        extern int32_t gv;
        short t = (uint16_t)bytes[i] - 3;

        if (((int32_t)1) <= (1, t))
            r |= 1 << i;
        if (gv == 5)
            r |= 4 << i;
    }
    return r;
}

static int e7(void)
{
    int r = 0;
    int i;

    for (i = 0; i < 2; i++) {
        short gv = (uint16_t)bytes[i] - 3;
        {
            extern int32_t gv;
            short t = (uint16_t)bytes[i] - 3;

            if (((int32_t)1) <= (1, t))
                r |= 1 << i;
            if (gv == 5)
                r |= 4 << i;
        }
        if (((int32_t)1) <= (1, gv))
            r |= 16 << i;
    }
    return r;
}

static long e1(int n)
{
    extern int32_t gv;
    long r = gv + n;
    {
        int16_t gv = 9;
        r += gv;
        {
            extern int32_t gv;
            r += gv + (long)sizeof(gv);
        }
    }
    return r;
}

static long e2(int n)
{
    extern int16_t ga[3];
    long r = ga[n % 3] + (long)sizeof(ga);
    {
        int32_t ga = 100;
        r += ga;
        {
            extern int16_t ga[3];
            r += ga[1];
        }
    }
    return r;
}

static long e3(int n)
{
    extern uint8_t gb;
    long r = gb + n;
    {
        int32_t gb = -70000L;
        r += gb;
        {
            extern uint8_t gb;
            r += gb * 2L;
            if (gb > 200)
                r += 10000L;
        }
        r += gb / 7;
    }
    return r;
}

static long e4(int n)
{
    extern uint16_t *gp;
    long r = gp[n] + (long)sizeof(*gp);
    {
        int8_t gp = -3;
        r += gp * 1000L;
        {
            extern uint16_t *gp;
            r += *(gp + 2) + gp[3];
        }
        r += gp;
    }
    return r;
}

static long e5(int n)
{
    long r = 0;
    {
        extern int8_t gs[2];
        uint16_t t = (uint16_t)(gs[0] + 300);

        r += gs[0] * 100L + gs[1] + t;
        {
            int32_t gs = 70000L;
            uint8_t u = (uint8_t)n;

            r += gs + u;
            {
                extern int8_t gs[2];
                r += gs[0] - gs[1];
            }
        }
    }
    return r;
}

int main(void)
{
    printf("%ld %ld %ld\n", e1(1), e2(4), e3(2));
    printf("%ld %ld\n", e4(1), e5(250));
    printf("%d %d\n", e6(), e7());
    return 0;
}
