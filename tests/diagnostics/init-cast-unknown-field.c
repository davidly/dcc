/* A struct or union has only the members it declares (syntax-crash-fuzz
 * seed 3162635: `(int)s.a` stopped with "MIR emission is required"). */
struct S {
    char x;
    int m3;
};

struct S s;

void f(void)
{
    int l = (int)s.a;
}
