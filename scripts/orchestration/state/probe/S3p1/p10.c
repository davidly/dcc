int sz(void)
{
    int d = sizeof(d);
    int x = (x = 5, x + 1);
    char a[3];
    {
        char a[sizeof(a)];
        d += (int)sizeof(a);
        {
            int d = sizeof(d) + d;
            x += d;
        }
    }
    int y = x, z = y + 1;
    return d + x + z + (int)sizeof(a);
}
int main(void) { return sz(); }
