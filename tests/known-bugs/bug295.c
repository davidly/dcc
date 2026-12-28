/* BUG-295: local arrays whose length only the initializer gives. */
#include <stdint.h>
#include <stdio.h>
#include <wchar.h>

struct N { char s[8]; int16_t v; };
typedef int8_t STR[4];
static int16_t one(void) { return 1; }

int main(void)
{
    struct N a[] = { "red", 1, "green", 2, "blue", 3 };
    static STR b[] = { "abc", "de" };
    int16_t (*c[])(void) = { one, one };
    wchar_t d[][3] = { L"ab", L"cd" };
    printf("%d %d %d %d\n", (int)(sizeof a / sizeof a[0]), (int)(sizeof b / sizeof b[0]),
           (int)(sizeof c / sizeof c[0]), (int)(sizeof d / sizeof d[0]));
    printf("%s %d %s %d\n", a[2].s, a[2].v, (char *)b[1], c[1]());
    return 0;
}
