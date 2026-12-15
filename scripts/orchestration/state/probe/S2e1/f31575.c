#include <stdio.h>
enum EE { E_A, E_B, E_C };
static int lp(int a) { int s = 0; for (int i = 0; i < a; i++) { int j = i + 1; s += j; } return s & 255; }
static unsigned body(int k)
{
    unsigned r = 0;
    static int j = 2;
    if ((j & 3) < 2) {
        static int x = 5;
        do {
            for (enum EE j = 0; j < 2; j++) {
                if (0) {
                }
            }
            if (0) {
                {
                }
            }
        } while (0);
        for (long int k = 0; k != 8; k += 1) {
        }
        for (unsigned int n = 0; n < 3; n += 1) {
            for (short k = 1; k < 5; k += 1) {
                do {
                } while (0);
                switch ((int)lp((int)((int)(x & 7) * 3u & 3))) {
                }
            }
        }
        do {
            for (enum EE x = 1; x < 2; x = x + 1) {
                for (r = 0; r < 2u; r++) {
                } while (0);
            }
        } while (0);
    }
    for (register int n = 0; n <= 19; ++n) {
        if (j) {
            do {
                {
                }
            } while (0);
            switch ((int)(k & 15)) {
                case 1: {
                    for (short i = 0, j = 4; i < 1; i++) {
                    }
                }
            }
        }
        for (int i = 0; i < 2; i += 1) {
            switch ((int)(i & 15)) {
                case 0:
                    for (char k = 0, j = 5; k != 4; ++k) {
                        r += ((unsigned)sizeof(i) + (unsigned)(k & 15));
                    }
                case 1: {
                    switch (((int)(k & 15) + (int)(k & 15))) {
                            for (unsigned long x = 0; x <= 0; ++x) {
                        }
                    }
                }
            }
        }
    }
    return r;
}
int main(void)
{
    printf("%u\n", (unsigned)(body(3) & 65535u));
}