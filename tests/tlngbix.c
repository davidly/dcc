/* A long used where only its low word is needed (an array index) is read
 * from its named home as two bytes: dcc loaded only L, so `b[o] = 1` with a
 * long parameter o stored through a wild address. Syntax-crash seed 3161264:
 * `b[++o]` on a long local not otherwise read stopped with "missing direct
 * MIR named-home offset". */
#include <stdio.h>

char b[10];
int w[10];

void put_param(long o) { b[o] = 1; }
void put_local(void) { long o; o = 4; b[o + 1] = 2; }
char get_param(long o) { return b[o]; }

/* Compiled but never called: o is never initialized. */
void increment_index(void) { long o; b[++o] = 3; }

int main(void)
{
    int i;

    put_param(3L);
    put_local();
    w[(long)2] = 7;
    for (i = 0; i < 10; i++)
        printf("%d", b[i]);
    printf(" %d %d\n", get_param(5L), w[2]);
    return 0;
}
