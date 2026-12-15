/* #error inside a function body */
int f(int a)
{
    int b = a;
#error body error directive
    return b;
}

int main(void)
{
    return f(2);
}
