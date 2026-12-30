char ***v;

int main(void)
{
    char **t = *v + 1;
    if (!**v)
        return 1;
    ++**v;
    return **t;
}
