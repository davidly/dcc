/* unterminated function body at EOF */
int g;

int f(int a)
{
    int i;
    for (i = 0; i < a; i++) {
        g += i;
    }
    return g;

int main(void)
{
    return f(2);
}
