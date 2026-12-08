struct S {
    char m[2][3];
    int x;
};

char g1[2] = "abc";
char g2[2] = {"abc"};
static char g3[2] = "ab" "cd";
char ok1[3] = "abc";
char ok2[] = "abc";
char ok3[4] = {"abc"};

int main(void)
{
    char a[2] = "abc";
    char b[2] = {"abc"};
    static char c[2] = "abc";
    static char d[2] = {"abc",};
    char *p = (char[2]){"abc"};
    struct S s = { {"ab", "cdef"}, 1 };
    char ok4[3] = "abc";
    char ok5[] = {"abc"};

    return a[0] + b[0] + c[0] + d[0] + p[0] + s.x + ok4[0] + ok5[0];
}
