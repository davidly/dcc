int g;
int main(int argc, char **argv)
{
    int r = 0;
    {
        int x = argc;
        int y = (int)sizeof(x);
        r += x + y;
    }
    return r + g;
}
