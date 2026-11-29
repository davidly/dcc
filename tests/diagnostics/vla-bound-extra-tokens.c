/* An array bound is one expression (syntax-crash-fuzz seed 3201477:
 * `int a[3 g(), 9];` stopped with "MIR emission is required"). */
int g(void);

int f(void)
{
    int a[3 g(), 9];
    return sizeof a;
}
