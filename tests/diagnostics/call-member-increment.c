struct S { int a; };
struct S make(void);

int f(void)
{
    make().a++;
    return 0;
}
