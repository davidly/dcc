/* A6: pointer-assignment guess with a known pointer LHS and a pending
 * nested-block local on the right (bare and pointer-arithmetic forms). */
void f(char *dest)
{
    {
        int n;
        n = 2;
        dest = dest + n;
        dest = n;
    }
    dest[0] = 0;
}
