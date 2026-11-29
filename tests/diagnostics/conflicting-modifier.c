/* void takes no sign or size modifier (syntax-crash-fuzz seed 3200406:
 * `*p = 5` through an `unsigned void short *` stopped with "MIR emission is
 * required"). */
void f(void)
{
    unsigned short x;
    unsigned void short *p = &x;
    *p = 5;
}
