/* D1 alone: the assignment's base ident is bound, so it is no longer "unresolved". */
long a[4] = { 7, 0, 0, 5 };

void through_pointer(long *x)
{
    { short b = 1; if ((b = ((unsigned long)933859954UL)) < x[3]) *x = 1; }
}

int main(void)
{
    through_pointer(a);
    return (int)a[0];
}
