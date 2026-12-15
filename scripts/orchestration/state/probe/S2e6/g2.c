struct P { int x; int y; };
int h1(float fp, struct P sp)
{
    int r = 0;
    { float fp = 4.0f; fp += 1; r += (int)fp; }
    { struct P sp; sp.x = 1; r += sp.x; }
    return r;
}
