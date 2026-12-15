/* not host-valid: -> on the result of an implicitly declared function with a local anonymous struct
 * in an earlier nested block; reaches the unique-field fallback of ast_member_lvalue_type */
struct N { int zq1; long zq2; };

int f(int k)
{
    int t = 0;
    {
        struct { int zq1; int zq9; } s;
        s.zq1 = k;
        s.zq9 = 2;
        t += s.zq1 + s.zq9;
    }
    return t + gp()->zq1 + gp()->zq9;
}

int main(void)
{
    return f(1);
}
