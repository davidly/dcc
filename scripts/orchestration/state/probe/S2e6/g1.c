struct P { int x; int y; };
int h1(struct P s) { { struct P s; s.x = 1; s.y = 2; return s.x + s.y; } }
int h2(int a)
{
    struct P s;
    s.x = a; s.y = 1;
    { struct P s; s.x = 2; s.y = 3; a += s.x + s.y; }
    return a + s.y;
}
int h3(int a) { static struct P st; { struct P st; st.x = a; st.y = a; a += st.x; } return a + st.y; }
int h4(int a) { { volatile struct P st; st.x = a; { volatile struct P st; st.y = a; a += st.x; } } return a; }
