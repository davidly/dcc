#include <stdio.h>
#include <stdint.h>

char g1[5] = {"abcd"};
char g2[] = {"abcd"};
unsigned char g3[6] = {"xy"};
signed char g4[] = {"hello" " w"};
static char g5[4] = {"abcd"};

int main(void)
{
    char s[5] = {"abcd"};
    char u[] = {"abcd"};
    unsigned char us[6] = {"xy"};
    signed char ss[] = {"hi"};
    char f[4] = {"abcd"};
    static char t[5] = {"wxyz"};
    static char tu[] = {"wxyz"};
    char *p = (char[5]){"wxyz"};
    char *q = (char[]){"abcd"};
    unsigned char *r = (unsigned char[6]){"ab"};
    char *z = (char[4]){"abcd"};
    int i;

    printf("%s %s %s %s\n", s, u, (char *)us, (char *)ss);
    printf("%d %d %d %d\n", (int)sizeof(s), (int)sizeof(u), (int)sizeof(us), (int)sizeof(ss));
    for (i = 0; i < 4; i++) printf("%d ", f[i]);
    printf("\n%s %s %s %s %s\n", t, tu, p, q, (char *)r);
    for (i = 0; i < 6; i++) printf("%d ", r[i]);
    for (i = 0; i < 4; i++) printf("%d ", z[i]);
    printf("\n%d %d %d\n", (int)sizeof(t), (int)sizeof(tu), (int)sizeof((char[]){"abcd"}));
    printf("%d %d\n", (int)sizeof((char[5]){"wxyz"}), (int)sizeof((unsigned char[]){"ab", }));
    printf("%s %s %s %s\n", g1, g2, (char *)g3, (char *)g4);
    printf("%d %d %d %d\n", (int)sizeof(g1), (int)sizeof(g2), (int)sizeof(g3), (int)sizeof(g4));
    for (i = 0; i < 6; i++) printf("%d ", g3[i]);
    for (i = 0; i < 4; i++) printf("%d ", g5[i]);
    printf("\n");
    return 0;
}
