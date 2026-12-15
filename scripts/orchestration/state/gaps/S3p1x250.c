/* S3p1x250 (accepted invalid C, pre-existing, found by S3p1 Phase 0 probe p13).
   A redeclaration of an object in the SAME block scope is accepted silently by dcc
   (gcc: error: redefinition of 'a'). Lookup keeps the first declaration for live
   find_local while a position/range lookup prefers the later one, so the two scope
   models disagree on this input. Not reachable from valid C; capture only. */
int f(void)
{
    int a = 1;
    int a = 2;
    return a;
}
int main(void) { return f(); }
