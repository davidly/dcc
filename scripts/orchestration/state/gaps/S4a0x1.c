/* S4a0x1: PARENT BUG (also on afa0943a), captured not fixed. A valid program is rejected:
 * "subscripted value is not an array or pointer" at b[2] -- the for-init `int *b` should hide the
 * function-level `struct S b`, but after the preceding do/while + switch blocks dcc still sees the struct.
 * clang -fsyntax-only accepts it. Found by probe/S4a0/hunt4.py (about 5% of generated programs hit a family of these). */
struct S { int x; int y; };
int g[8] = { 1, 2, 3, 4, 5, 6, 7, 8 };
int acc;
int fn0(int n, int *pp)
{
    struct S b = { 1, 2 };
    { int t2 = 0;
      do { t2++;
        {
            {
            }
        }
      } while (t2 < 2); }
    { int t5 = 0;
      do { t5++;
        {
            { int t6 = 0;
              while (t6 < 2) { t6++;
                {
                    switch (n & 1) {
                        {
                        }
                    }
                    { int t11 = 0;
                      do { t11++;
                        {
                        }
                      } while (t11 < 1); }
                }
              } }
        }
      } while (t5 < 2); }
    {
        {
        }
    }
    for (int *b = &g[2]; b < &g[4]; b++)
    {
        {
        }
        {
            b[2] = acc;
        }
    }
}
int fn1(int n, int *pp)
{
}
int main(void)
{
}
