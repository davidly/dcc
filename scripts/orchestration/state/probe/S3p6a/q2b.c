#include <stdio.h>

int gd = 7;
int gf(void) { return 40; }

/* b1: expression statement (not initialiser) uses global before later local of same name */
int b1(void) { int r; r = gd; { int gd = 100; r += gd; } return r; }
int b2(void) { int r = 0; r = gd; int gd = 100; return r + gd; }
/* b3: nested block, init-use before later same-block local */
int b3(void) { { int r = gd; int gd = 100; return r + gd; } }
/* b4: function-level, later local is not initialised: r must be the global */
int b4(void) { int r = gd; int gd; gd = 5; return r + gd; }
/* b5: call in the use, later local has the same spelling as the callee */
int b5(void) { int r = gf(); int gf = 2; return r + gf; }
/* b6: use inside a for after a later declaration at function level */
int b6(void) { int s = 0; for (int k = 0; k < 2; k++) s += gd; int gd = 100; return s + gd; }

int main(void)
{
    printf("%d %d %d %d %d %d\n", b1(), b2(), b3(), b4(), b5(), b6());
    return 0;
}
