#include <stdio.h>

static int bump(int *count)
{
    return ++*count;
}

int main(void)
{
    int count = 0;
    switch (count) {
    default:
        15 ? bump(&count) : 0;
        1;
    }
    0.0f ? 0 : bump(&count);
    'a' ? bump(&count) : 0;
    "literal"[0] ? bump(&count) : 0;
    printf("%d\n", count);
    return 0;
}
