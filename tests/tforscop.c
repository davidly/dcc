#include <stdio.h>

static float value(float x, float y)
{
    return x + y;
}

static float sibling(void)
{
    float result;
    int step = 0;
    {
        float value = 1.0f;
        result = value;
    }
    {
        float extra = 2.0f;
        float sum = value(3.0f, extra);
        result += sum;
    }
    do {
        for (int i = 0; i < 2; ++i)
            result += i;
    } while (++step < 2);
    return result;
}

int main(void)
{
    printf("%d\n", (int)sibling());
    return 0;
}
