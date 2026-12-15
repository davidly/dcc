/* #warning inside a function body, nested block and loop */
int f(int a)
{
    int i, b = a;
    for (i = 0; i < 2; i++) {
#warning body warning directive
        b += i;
    }
    return b;
}

int main(void)
{
    return f(2);
}
