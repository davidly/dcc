/* BUG-306: a wide string that initializes an array of wchar_t. */
#include <stdint.h>
#include <stdio.h>
#include <wchar.h>

int main(void)
{
    wchar_t w[] = L"abc", r[2][3] = { L"de", L"f" };
    static wchar_t s[2][3] = { L"gh", L"i" };
    printf("%d %c %c %c %c %c\n", (int)(sizeof w / sizeof w[0]), (int)w[2], (int)r[0][1], (int)r[1][0],
           (int)s[0][1], (int)s[1][0]);
    return 0;
}
