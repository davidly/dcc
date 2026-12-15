/* PARENT BUG (also in 65b68aca, not caused by S3p1b): silent miscompile, same static backing-name numbering collision as
 * S3p1bcrx330.  Reference (clang): 95.  dcc built from 65b68aca and from bind/s3p1b: see the report; the block static
 * v2 inside the statement the S3p1 gate rejects (for-init shadows the same-block enumerator) loses its initializer or
 * shares storage with a neighbouring static. */
extern int printf(const char *, ...);
int f0(int n)
{
    int acc = 0;
    static char p4[] = "2o";
    { int i = 1; static int w3 = 4; acc += (int)(w3) + i; }
    do { enum { e1 = 1 }; for (int e1 = 0; e1 < 2; e1++) { int i = e1; static long v2[3] = {8L, 9L, 6L}; acc += (int)(v2[2]) + (int)i; } } while (0);
    { int i = 1; static int w1 = 26; acc += (int)(w1) + i; }
    acc += (int)(p4[0]);
    return acc;
}
int main(void)
{
    printf("%d\n", f0(2));
    return 0;
}
