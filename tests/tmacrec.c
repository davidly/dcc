/* A macro is not expanded again inside its own replacement (C99 6.10.3.4p2).
 * dcc rescanned a function-like macro's result with the macro still live,
 * so a body naming its own macro expanded until syntax-crash-fuzz timed out
 * (seeds 3020733 and 3036414), and argument pre-expansion stacked up to
 * eight extra layers: f(f(3)) gave 391, not 311. */
#include <stdio.h>

int f(int x) { return x * 10; }
int CASE = 100, OBJ = 7;

#define f(x) (f(x)+1)
#define CASE(a) a + CASE
#define OBJ OBJ + 1
#define MAX(a,b) ((a)>(b)?(a):(b))
#define ID(x) x
#define TWICE(x) ID(ID(x))

int main(void)
{
    printf("%d %d %d %d\n", f(2), f(f(3)), CASE(5), OBJ);
    printf("%d %d %d\n", MAX(MAX(1, 5), 3), ID(ID(7)), TWICE(4));
    return 0;
}
