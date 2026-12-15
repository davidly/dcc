/* error after the first statement, in a nested loop, with later valid code */
int g;

int f(int a)
{
    int i;
    g = a;
    for (i = 0; i < a; i++) {
        g += i;
        g = g + ;
    }
    return g;
}

int main(void)
{
    return f(2);
}
