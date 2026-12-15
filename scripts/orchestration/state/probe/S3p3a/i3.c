#include <stdio.h>

int f(int k)
{
    int acc = 0;
#include "i3.h"
    k++;
#include "i3.h"
    return acc;
}

int main(void)
{
    printf("%d\n", f(9));
    return 0;
}
