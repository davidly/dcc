/* A9: overflow on a skipped (unbound) span, consulted at a loop header. */
void f(void)
{
    typedef int t1, t2, t3, t4, t5, t6, t7, t8, t9, t10, t11, t12, t13;
    int i;
    for (i = 0; i < 3; ++i) {
        i = i + 1;
    }
}
