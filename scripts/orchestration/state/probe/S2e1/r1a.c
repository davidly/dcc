#include <stdio.h>
static unsigned body(int k)
{
    unsigned r = 0;
    for (long j = 0; j <= 3; j += 1) {
        for (int x = 0; x < 1; x++) {
            for (long int j = 2; j > 0; j--) {
                for (r = 0; r < 2u; r++) {
                }
            }
        }
    }
    return r;
}
int main(void)
{
    printf("%u\n", (unsigned)(body(3) & 65535u));
    return 0;
}
