#include <stdio.h>
#include <stdint.h>

struct S { char n[5]; int16_t v; };
struct S g = { {"abcd"}, 7 };
struct S ga[2] = { {{"ab"}, 1}, {{"cd"}, 2} };

int main(void)
{
    struct S l = { {"wxyz"}, 9 };
    struct S la[2] = { {{"ab"}, 1}, {{"cd"}, 2} };
    char m[2][4] = {"ab", "cd"};
    char m2[][4] = {"ab"};
    char m3[2][4] = {{"ab"}, {"cd"}};
    printf("%s %d %s %d\n", g.n, g.v, l.n, l.v);
    printf("%s %s %s %s\n", ga[0].n, ga[1].n, la[0].n, la[1].n);
    printf("%s %s %s %d %s %s\n", m[0], m[1], m2[0], (int)sizeof(m2), m3[0], m3[1]);
    return 0;
}
