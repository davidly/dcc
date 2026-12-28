/* BUG-277: a pointer to a row stored in a static local, a struct member or an
 * array element steps by elements instead of rows. */
#include <stdint.h>
#include <stdio.h>

int16_t a[5][3];
int16_t (*table[2])[3] = { a, a + 1 };

struct R {
    int16_t (*rp)[3];
};

#define ROW(p) printf("%d\n", (int)((char *)(p) - (char *)a) / 6)

int main(void)
{
    static int16_t (*sp)[3];
    struct R r;

    sp = a;
    sp++;
    ROW(sp);
    r.rp = a;
    r.rp += 2;
    ROW(r.rp);
    ROW(table[1]);
    table[0]++;
    ROW(table[0]);
    return 0;
}
