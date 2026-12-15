struct SS { char a; int b; };
enum EE { E_A, E_B };
enum { y = 8 };
extern int ext1;
static int ff(int a) { return a + 1; }
static inline int gg(int a) { int t = a + 2; { int x = t; t += x; } return t; }
static int rec(int a) { if (a > 0) { int x = a - 1; return rec(x) + 1; } return 0; }
int main(void)
{
    int r = 0;
    r += 1;
    {
        while (y && 2) {
            do {
                r += ff((y + 1));
                for (int j = 0; j < 2; j++) {
                    r += ff(y);
                    unsigned short z = (y ? y : y);
                    static int w = 2;
                    w |= (z ? w : w);
                    r += *(&w);
                }
                unsigned char y = ff(y);
                static int w = 0;
                r += y;
            } while (0);
            {
                r += ff((y + y));
                {
                    r += y;
                    r += (y ? 2 : y);
                    unsigned char q = (y + y);
                    q += (q ? 7 : q);
                }
                switch (5) {
                    static int z = 2;
                    case 0:
                        ;
                        --z;
                    case 1: {
                        z ^= y;
                        continue;
                        static int x = 3;
                        break;
                    }
                    default:
                        r += z ? rec(z) : 1;
                }
                return r;
            }
            switch (y) {
                case 0:
                    ;
                    register char x = (y && y);
                    x = ff(x);
                case 1: {
                    switch (y) {
                        register char z = y;
                        case 0:
                            ;
                            r += x;
                        case 1: {
                            r += 4;
                            r += gg(z);
                            break;
                        }
                        default:
                            r += (z && x);
                    }
                    do {
                        break;
                        r++;
                        long w = x;
                        --w;
                        char x;
                    } while (r < 0);
                    switch (y) {
                        register char y = x;
                        case 0:
                            ;
                            char w = (y ? x : x);
                            x ^= 3;
                        case 1: {
                            r += ff(w);
                            w++;
                            x -= (y + w);
                            break;
                        }
                        default:
                            --w;
                    }
                    do {
                        x += 2;
                        x -= (y ? x : 1);
                        r += (x && (x + 1));
                    } while (r < 0);
                    unsigned char q = 7;
                    break;
                }
                default:
                    r += ff((x + x));
            }
            break;
        }
    }
    do {
        for (int i = 0; i < 2; i++) {
            for (r = 0; r < 2; r++) {
                do {
                    signed char q = 0;
                    r += (q = 3, q + 1);
                    ++q;
                    r += (q = 3, q + 1);
                    r += (q + 3);
                } while (0);
                r += gg(y);
                while (y && 3) {
                    r += (int)sizeof(y);
                    int z;
                    unsigned w = 1;
                    break;
                }
                do {
                    r += y;
                    r += ff((y || y));
                } while (0);
            }
        }
        const int y = 3;
        for (r = 0; r < 2; r++) {
            unsigned long x = (y + y);
            for (int i = 0; i < 2; i++) {
                for (r = 0; r < 2; r++) {
                    --x;
                }
                r += x ? rec(x) : 1;
            }
            while (x < 1) {
                while (y && x) {
                    r += y;
                    r += *(&x);
                    x ^= x;
                    break;
                }
                volatile int w = 5;
                r += w;
                r += ff(4);
                if (w) {
                    w--;
                    register char x = (w && y);
                }
                break;
            }
            goto L1;
            int w = (y + y);
        }
        L1: ;
        switch (y) {
            unsigned long w = (y + y);
            case 0:
                ;
                break;
            case 1: {
                {
                    r += (w = 3, w + 1);
                    for (int i = 0; i < 2; i++) {
                        w++;
                        r += (w = 3, w + 1);
                        const int w = 1;
                        r += ff(2);
                    }
                    if (y < 1) {
                        r += ff(y);
                        r++;
                        unsigned w = 9;
                        long y = (w && y);
                    } else {
                        w += y;
                        w -= (w + w);
                        int q[3]; q[0] = 1;
                    }
                    switch (7) {
                        case 0:
                            ;
                            w++;
                        case 1: {
                            w ^= (y ? w : y);
                            r++;
                            r += w;
                            w += y;
                            ++w;
                            break;
                        }
                        default:
                            w <<= 1;
                    }
                }
                break;
            }
            default:
                w++;
        }
    } while (0);
    do {
        unsigned long x = (int)sizeof(y);
        if (x < 2) {
            unsigned char w = (y && x);
            for (int i = 0; i < 2; i++) {
                r += (y + x);
                for (int i = 0; i < 2; i++) {
                    r += ff((y || y));
                    int q = x;
                    r += (w = 3, w + 1);
                    w++;
                    x += y;
                }
                unsigned long x;
            }
            static char x;
        } else {
            for (r = 0; r < 2; r++) {
                if (y < 5) {
                    r++;
                    r++;
                    r++;
                }
                r++;
                r++;
                r++;
            }
            r++;
            r++;
            r++;
            r++;
        }
        r++;
        r++;
    } while (r < 0);
    r++;
    return r;
}
