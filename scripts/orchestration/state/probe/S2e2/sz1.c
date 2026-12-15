int g;
int main(int argc, char **argv)
{
    int r = 0;
    for (unsigned i9 = 3; (*&i9) < 8; ++i9) {
        r += (unsigned short)(0 - sizeof(i9));
    }
    return r + g;
}
