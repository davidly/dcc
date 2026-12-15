/* locals named like a stream, a file-scope enumerator, sizeof operands */
enum { ALPHA = 7, BETA };
int g;
int main(int argc, char **argv)
{
    int r = 0;
    {
        int stdin = argc;
        int BETA = 3;
        r += stdin + BETA;
        r += sizeof(stdin) + sizeof BETA;
        stdin++;
        r -= BETA--;
    }
    {
        long ALPHA = argc;
        r += (int)ALPHA;
        ALPHA += 2;
        r += (int)ALPHA;
    }
    {
        int g = 5;
        { int g = 6; r += g; }
        r += g;
    }
    {
        int g = 1;
        { char g = 2; g++; r += g; }
        r += g;
    }
    return r + g;
}
