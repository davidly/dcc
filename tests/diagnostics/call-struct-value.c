/* A struct value is not callable (syntax-crash-fuzz seed 3065224). */
struct S { int a; } v;
void f(void)
{
    v();
}
