#include <stdio.h>
#include <stdint.h>
/* S3p4x264: BUG-211 residue (also wrong on the parent 59a533a0 and on 7da981dd/356a66e0 differently):
 * the inline clone binds `v` to the file-scope object, but lowering of `sizeof(v[0])` (dcc_mir.c, AST_SIZEOF_EXPR /
 * AST_INDEX branch) copies the plain symbol name (`mir_copy_name(insn->name, root->name)`), which later resolves
 * against the caller's same-named local array. `sizeof(v)` (AST_IDENT branch, uses the `#G<n>` name) is fixed.
 * Also hits the `sizeof(tab) / sizeof(tab[0])` idiom.  Expected (clang): 7 13   dcc 356a66e0: 3 13 */
int16_t v[2][3] = { {1, 2, 3}, {4, 5, 6} };
static inline int row_bytes(int x) { return (int)sizeof(v[0]) + x; }
static inline int whole_bytes(int x) { return (int)sizeof(v) + x; }
int f(int n)
{
    int16_t v[3] = { 5, 2, 3 };
    (void)v;
    return row_bytes(n);
}
int g(int n)
{
    int16_t v[3] = { 5, 2, 3 };
    (void)v;
    return whole_bytes(n);
}
int main(void)
{
    printf("%d %d\n", f(1), g(1));
    return 0;
}
