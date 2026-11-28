/* A function cannot be assigned or incremented (syntax-crash-fuzz seed
 * 3069018 stopped with "MIR emission is required"). */
void g(void)
{
    ++*g;
}
