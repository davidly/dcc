#include <stdio.h>

int main(void)
{
    int sum = 0;
    int i;

    i = 99;
    for (int i = 0; i < 3; i++)
        sum += i;
    printf("%d %d\n", i, sum);
    for (int i = 0; i < 5; i++)
        sum += i;
    printf("%d %d\n", i, sum);
    return 0;
}
