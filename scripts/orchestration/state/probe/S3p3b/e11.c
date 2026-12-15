/* errors in several functions, a for-init error and an invalid lexeme */
int a1(int a)
{
    for (int i = 0; i < a; i++)
        a += bogus1;
    return a;
}

int a2(int a)
{
    switch (a) {
    case 1:
        return unk2(a);
    default:
        break;
    }
    return a @ 2;
}

int main(void)
{
    return a1(1) + a2(2);
}
