struct P{int x;};int main(int c){{struct P a,b,o; a.x=1;o.x=2; b = c ? a : o; return b.x;}}
