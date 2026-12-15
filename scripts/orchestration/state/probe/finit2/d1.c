struct S {
    char m[2][3];
};

char g1[2] = "abc";
char g2[2] = {"abc"};
char g3[2] = {"abc",};
static char g4[2] = "abc";
char g5[2] = "ab" "cd";
char ok1[3] = "abc";
char ok2[4] = "abc";
char ok3[] = "abc";
char ok4[3] = {"abc"};

int main(void)
{
    char a[2] = "abc";
    char b[2] = {"abc"};
    static char c[2] = "abc";
    static char d[2] = {"abc"};
    char e[2] = "a" "bc";
    char *p = (char[2]){"abc"};
    char ok5[3] = "abc";
    char ok6[] = "abc";
    return a[0] + b[0] + c[0] + d[0] + e[0] + p[0] + ok5[0] + ok6[0];
}
