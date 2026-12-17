/* Static locals take the same file-scope initializer path as file-scope
 * objects, so the excess element of a sized static local must be reported
 * with DCC-E0904 instead of being stored past the object.
 * Expected: one DCC-E0904 near the surplus '3'. */
void f(void)
{
    static int a[2] = { 11, 22, 33 };
}