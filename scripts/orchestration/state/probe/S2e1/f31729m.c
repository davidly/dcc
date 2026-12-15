#include <stdio.h>
enum { x = 8 };
static unsigned body(int k)
{
    unsigned r = 0;
    for (long j = 0;; j += 1) {
        if (!(j <= 3)) break;
        for (signed char x = 0; x < 1; x++) {
            switch (0) {
                case 1: {
                }
            }
            for (long int j = 2; j > 0; j--) {
                for (r = 0; r < 2u; r++) {
                } while (0);
            }
            for (register int i = 1; i > 0; i -= 1) {
                if ((k & 3) < 2) {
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