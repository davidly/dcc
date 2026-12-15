#include <stdio.h>
#include <stdint.h>

int g = 3;
int h = 5;
int n = 7;
int i = 2;
int garr[8] = { 1, 2, 3, 4, 5, 6, 7, 8 };
unsigned char buf[100];
struct P { int x; int y; };
#define NB 5
#define ADD1(x) ((x) + 1)
#define LOOPN(v, n) for (v = 0; v < (n); v++)
#define DECL(t, v, e) t v = (e)
#define CAT(a, b) a##b
#define CALL1(a, b) H1(a, b)
#define USEV(e) acc = (acc + (e)) & 63
#define SZ(v) ((int)(sizeof(buf) - (v)))
#define SZB(c) (sizeof(buf) / (25 * (c)))

static int H4(int g);
static int H2(int x, int j);
static inline int H1(int n, int j);

static int F0(int n)
{
    int acc = 2;
    switch (acc & 3) {
    case 0:
        ;
        int j = ((i < g)) & 63;
        int n = (h) & 63;
        break;
    default:
        break;
    }
    switch (n & 3) {
    case 0:
    {
        h = (h) & 63;
        n = (n + (int)((sizeof(buf) - acc) >> 2)) & 63;
        switch (n & 3) {
        case 0:
            ;
            int j = (((((0 & ((struct P){ i, n }).y) | i) & 7) * (i & 7))) & 63;
            for (h = 0; h < 6; ++h) {
                switch (h & 3) {
                case 0:
                    ;
                    int j = (((acc < (int)(sizeof(buf) & 31)) - g)) & 63;
                    switch (acc & 3) {
                    case 0:
                        ;
                        int n = (h) & 63;
                        acc = (((((((int)((sizeof(buf) - acc) / 3) & 7) * (8 & 7)) < 8) & 7) * (g & 7))) & 63;
                        acc = ((((i < sizeof(buf)) + acc) ^ i)) & 63;
                        break;
                    case 1:
                    {
                        acc = ((int)(sizeof(buf) & 31)) & 63;
                        i = ((H1(g, acc) ^ h)) & 63;
                    }
                        break;
                    default:
                        break;
                    }
                    n = (n + (j < sizeof(buf))) & 63;
                    {
                        struct S1 { int a; int b; };
                        struct S1 s1 = { 6, 0 };
                        acc = ((((((struct P){ acc, ((struct P){ garr[(0) & 7], (int)(sizeof(buf) & 31) }).x }).x & 7) * (h & 7)) + H1(n, i))) & 63;
                        i = (((acc & 7) * (g & 7))) & 63;
                        acc = (g) & 63;
                        acc = (acc + s1 .a) & 63;
                    }
                    break;
                case 1:
                {
                    acc = (acc + h) & 63;
                    switch (h & 3) {
                    case 0:
                        ;
                        int j = (4) & 63;
                        acc = ((j - g)) & 63;
                        n = (7) & 63;
                        break;
                    default:
                        break;
                    }
                }
                    break;
                case 2:
                {
                    switch (n & 3) {
                    case 0:
                    {
                        i = (7) & 63;
                        acc = (((i ^ h) == n)) & 63;
                    }
                        break;
                    default:
                        break;
                    }
                    switch (n & 3) {
                    case 0:
                    {
                        acc = ((h < acc)) & 63;
                    }
                        break;
                    default:
                        break;
                    }
                    acc = (acc | (g - g)) & 63;
                }
                    break;
                default:
                    break;
                }
                n = (n + (int)(sizeof(buf) / (h + 1))) & 63;
                g = (H4(h)) & 63;
            }
            break;
        case 1:
        {
            int h[8] = { n, (F0 | g), ((int)((sizeof(buf) - g) / 3) | 8) };
            for (n = 0; n < 7; n++) {
                acc = (H1(n, n)) & 63;
                for (i = 0; i < (int)(sizeof(buf) >> 4); ++i) {
                    acc = (H2(i, i)) & 63;
                    acc = (acc + (int)((sizeof(buf) - i) / 3)) & 63;
                    acc = (acc + (i < sizeof(buf))) & 63;
                }
                for (g = 0; g < sizeof(buf) / 10; g++) {
                    acc = (acc + (int)(sizeof(buf) - g)) & 63;
                    if (g < sizeof(buf)) acc ^= g;
                    i = (H4(g)) & 63;
                    switch (i & 3) {
                    case 0:
                        ;
                        int h = ((0 < acc)) & 63;
                        acc = (garr[((((int)(sizeof(garr) / sizeof(garr[0])) | n) - ((sizeof(buf) / 4) > n))) & 7]) & 63;
                        i = ((2 + H2(h, acc))) & 63;
                        i = ((h + 1)) & 63;
                        break;
                    case 1:
                    {
                        i = (garr[(H4(n)) & 7]) & 63;
                    }
                        break;
                    default:
                        break;
                    }
                }
                switch (g & 3) {
                case 0:
                    ;
                    int g = (n) & 63;
                    g = (H4(i)) & 63;
                    break;
                case 1:
                {
                    i = (i + (int)(sizeof(buf) - i)) & 63;
                    unsigned char x = ((n + i)) & 63;
                    for (i = 0; i < 7; ++i) {
                        x = (H4(i)) & 63;
                        x = (H2(i, i)) & 63;
                        acc = (((x & i) & x)) & 63;
                    }
                }
                    break;
                default:
                    break;
                }
            }
            {
                int garr2[4] = { 1, 2, 3, 4 };
                g = (H4(g)) & 63;
                acc = (acc + garr2[2]) & 63;
            }
        }
            break;
        default:
            break;
        }
    }
        break;
    default:
        break;
    }
    int h = ((garr[((int)(sizeof(buf) & 31)) & 7] + (int)(sizeof(buf) & 31))) & 63;
    switch (acc & 3) {
    case 0:
    {
        g = (g + (int)(sizeof(buf) - n)) & 63;
    }
        break;
    default:
        break;
    }
    return acc & 63;
}

static int F1(int g, int k)
{
    int acc = 0;
    for (k = 0; k < NB; ++k) {
        char n = (i) & 63;
        i = (i + (int)((sizeof(buf) - k) >> 2)) & 63;
        g = (H1(k, k)) & 63;
    }
    k = (k + (int)(sizeof(buf) / (g + 1))) & 63;
    i = (H2(i, H2(h, n))) & 63;
    for (h = 0; h < 6; h++) {
        switch (k & 3) {
        case 0:
        {
            k = (k + (int)((sizeof(buf) - n) / 3)) & 63;
            switch (n & 3) {
            case 0:
                ;
                int g = (((n & 7) * (acc & 7))) & 63;
                i = (i + (k < sizeof(buf))) & 63;
                g = (g + (int)(sizeof(buf) / (h + 1))) & 63;
                break;
            default:
                break;
            }
            if ((n == g)) {
                for (i = 0; i < sizeof(buf) / 10; ++i) {
                    acc = (H2(i, i)) & 63;
                    g = (H1(i, i)) & 63;
                }
            }
        }
            break;
        case 1:
        {
            int i = ((int)((sizeof(buf) - k) / 3)) & 63;
            g = (H4((((sizeof(buf) / 4) > n) + g))) & 63;
        }
            break;
        default:
            break;
        }
        i = (i + (int)((sizeof(buf) - h) % 7)) & 63;
    }
    for (acc = 0; acc < NB; ++acc) {
        for (i = 0; i < NB; i += 1) {
            k = (k + (int)((sizeof(buf) - i) / 3)) & 63;
            volatile int h = (i) & 63;
            n = (n + (int)((sizeof(buf) - i) % 7)) & 63;
            k = (H4(h)) & 63;
        }
    }
    i = (i | i) & 63;
    for (n = 0; n < NB; n++) {
        if (n < sizeof(buf)) acc ^= n;
        h = (h + (n < sizeof(buf))) & 63;
    }
    i = (H2((h + garr[(i) & 7]), g)) & 63;
    i = (H2(i, i)) & 63;
    int t = (g) & 63;
    return acc & 63;
}

static int H4(int g)
{
    return (g + g) & 63;
}

static int H2(int x, int j)
{
    return (x ^ j ^ 5) & 63;
}

static inline int H1(int n, int j)
{
    return (n + j) & 63;
}

int main(void)
{
    int r = 0;
    r = (r * 3 + F0(3)) & 255;
    printf("F0=%d\n", r);
    r = (r * 3 + F1(4, 4)) & 255;
    printf("F1=%d\n", r);
    printf("%d %d %d %d\n", g, h, n, i);
    return 0;
}
