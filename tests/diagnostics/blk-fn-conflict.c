/* A function declared in a block binds like a file-scope declaration, so a
 * later block declaration with a different return type or parameter list
 * conflicts with it. */
long f(int);

void g(void)
{
    {
        int f(int);
        f(1);
    }
    {
        long f(char *);
        f(0);
    }
}
