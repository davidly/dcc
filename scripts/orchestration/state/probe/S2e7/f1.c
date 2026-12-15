static unsigned fst(int k)
{
    static int i = 1;
    unsigned r = 0;

    (void)k;
    for (unsigned short i = 0; i <= 2; i++)
        for (register int x = 0; x < 4; x++) {
            r++;
        }
    return r + i;
}
int main(void) { return (int)fst(3); }
