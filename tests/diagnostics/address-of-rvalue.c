/* `&` needs an lvalue (syntax-crash-fuzz seed 3161034: under a cast, `& &k`
 * stopped with "MIR emission is required"). */
void f(void)
{
    int k;
    int x = (char)& &k;
}
