/* T1 row 1: an enumerator and an implicitly declared function are idents with no Sym and no bound record. */
enum E { EA, EB };

int f(int n)
{
    int i;
    i = n + EB;
    return i + g(EA);
}
