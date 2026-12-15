/* function body and declarations come from an included header, macro from header */
#include "ph06.h"
#define K k
int f(int n)
{
    int s = hf(n);
    {
        int K = s;
        s += K;
    }
    return s;
}
int main(void)
{
    return f(3);
}
