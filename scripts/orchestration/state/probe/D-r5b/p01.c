/* object-like macro supplying a declarator and uses, nested blocks */
#define V x
int g;
int f(int n)
{
    int s = 0;
    {
        int V = n;
        V = V + 1;
        s += V;
        {
            int V = 5;
            s += V;
        }
        s += V;
    }
    return s + g;
}
int main(void)
{
    return f(3);
}
