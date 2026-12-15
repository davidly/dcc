int dead(int v)
{
    int r = 1;
    if (v)
        return r;
    goto out;
    {
        int unreach = 5;
        r = unreach;
    }
    {
        int r = 7;
        r++;
    }
out:
    {
        int tail = 2;
        r += tail;
    }
    return r;
    {
        int after = 9;
        r = after;
    }
}
int main(void) { return dead(0); }
