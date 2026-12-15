int g;
int main(void)
{
    goto in;
    {
        int b;
in:
        b = 3;
        g = b;
    }
    return g;
}
