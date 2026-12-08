struct S {
    char m[2][3];
};

char g[4] = {L"abc"};
char h[4] = L"abc";
struct S gs = { {{L"ab"}, {"cd"}} };

int main(void)
{
    char a[4] = {L"abc"};
    char b[4] = L"abc";
    static char c[4] = {L"abc"};
    char *p = (char[4]){L"abc"};

    return a[0] + b[0] + c[0] + p[0];
}
