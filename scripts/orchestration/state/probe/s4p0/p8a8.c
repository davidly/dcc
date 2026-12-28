/* A8: token-pattern recognizers reached from the for-loop/sizeof analysis:
 * a for-init int counter with a literal initializer and sizeof of the
 * for-init scalar. */
void f(void)
{
    int total;
    total = 0;
    for (int n = 0; n < 4; n++)
        total += sizeof n + n;
    total += sizeof n;
}
