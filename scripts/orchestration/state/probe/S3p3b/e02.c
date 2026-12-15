/* warning inside a nested block: control reaches end of non-void function, plus a nested loop */
int f(int a)
{
    int s = 0;
    while (a > 0) {
        if (a == 3) {
            s += 2;
        }
        a--;
    }
    if (s > 4) {
        return s;
    }
}

int main(void)
{
    return f(5);
}
