/* PARENT BUG (also in 65b68aca, not caused by S3p1b): valid C is rejected, or (with matching types) miscompiled.
 * A block static declared AFTER a nested block that holds another static: the classify block probe declares the outer
 * block's own static first (backing name __sl<fn>_0), restores static_local_seq, and the later walk gives the nested
 * block's static the same backing name, so add_global hands out the other static's entry (here a short[3]) and the
 * pointer initializer is parsed into it: "array initializer list expected near '&'".
 * clang prints 11.  Both trees: error DCC-E0906. */
extern int printf(const char *, ...);
int gv_target = 5;
int f(int n)
{
    int acc = 0;
    {
        for (long e1 = 0; e1 < 2; e1++) {
            static int *v2 = &gv_target;
            acc += v2[0];
        }
        static short w7[3] = {1, 2, 3};
        acc += w7[0];
    }
    return acc;
}
int main(void) { printf("%d\n", f(2)); return 0; }
