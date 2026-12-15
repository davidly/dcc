/* D1 alone: the type of a slice local is now known at build (the guess was int). */
unsigned char s;

unsigned long f(unsigned char a)
{
    {
        unsigned char k = a;
        unsigned long h;
        k = 3;
        h = 0;
        h = h * 31 + (unsigned long)s;
        h = h * 31 + (unsigned long)k;
        return h;
    }
}

int main(void)
{
    return (int)f(2);
}
