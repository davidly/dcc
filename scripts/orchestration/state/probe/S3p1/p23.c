int in2(int v)
{
    int r = v;
    {
#include "ph24.h"
        r += k2;
    }
    {
#include "ph24.h"
        r -= k2;
    }
    return r;
}
int in3(int v)
{
    {
#include "ph24.h"
        v += k2;
    }
    return v;
}
int main(void) { return in2(1) + in3(2); }
