/* BUG-295: local arrays whose length only the initializer gives. */
#include <stdint.h>
#include <stdio.h>
#include <wchar.h>

struct N { char s[8]; int16_t v; };
struct W { wchar_t w[3]; int16_t v; };
typedef int8_t STR[4];
static int16_t one(void) { return 1; }

#define LEN(x) (int)(sizeof x / sizeof x[0])

int main(void)
{
    struct N a[] = { "red", 1, "green", 2, "blue", 3 };
    static STR b[] = { "abc", "de" };
    int16_t (*c[])(void) = { one, one };
    static struct N s[] = { "red", 1, "green", 2, "blue", 3 };
    char e[][2][4] = { "ab", "cd" };
    static char f[][2][4] = { { "ab" }, "cd", 'e', 'f', 'g', 0, "hi" };
    char g[][2][4] = { [1] = "ab", "cd", "ef" };

    printf("%d %d %d %d %d %d %d\n", LEN(a), LEN(b), LEN(c), LEN(s), LEN(e), LEN(f), LEN(g));
    printf("%s %d %c %d %s %d\n", a[2].s, a[2].v, b[1][1], c[1](), s[2].s, s[2].v);
    printf("%s %s %s %s %s\n", e[0][1], f[1][1], f[2][0], g[1][1], g[2][0]);
    {
        /* only the lengths: dcc does not store wide strings in an array */
        wchar_t w[][3] = { L"ab", L"cd" };
        static wchar_t x[][2][3] = { L"ab", L"cd", L"ef" };
        struct W y[] = { L"ab", 1, L"c", 2 };

        printf("%d %d %d\n", LEN(w), LEN(x), LEN(y));
    }
    return 0;
}
