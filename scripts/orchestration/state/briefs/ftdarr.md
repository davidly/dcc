# Brief: ftdarr (BUG-151: a local variable of a multi-dimensional ARRAY TYPEDEF type indexed in for loops)

Read `~/dcc-plan/briefs/F-common.md` first (and through it `~/dcc-plan/worker-template.md`), then this brief. Differences from F-common: the base is
`main` `bc9dfb18` (not aa047ccb); siblings still running are `s2c1` (AST-binding decision gate), `fcall` (BUG-106, `dcc_ast_*` row geometry of
array MEMBERS) and `finit1` (multi-dim initializers, `dcc_decl.c`, `dcc_global_init.c`); fdecl/fgline/finit2 are already merged.

- Batch: **ftdarr**. Type: fix batch. Worktree `/home/dave/dcc-wt/ftdarr`, branch `bind/ftdarr`.
- Focus apps: the closest existing typedef/array/for tests (`ls tests | grep -i -E "typedef|tdef|arr|2d|grid|for"`; pass only comma-separated
  names that exist). Fuzz windows: `BLK1 FRONT`. Reserved test name: `ttdgrid`. Bug numbers if you must park something: BUG-175..179. The bug
  is BUG-151: it has no `compiler-bugs.md` entry yet, so add only the "Found ..." table row (use "BUG-151" in the text), and create no
  `tests/known-bugs` reproducer (you fix it in the same commit).

## The bug (host-valid reproducer `~/dcc-plan/gaps/fdeclx1.c`, also fails with `-fno-narrow`, so it is not the narrowing look-ahead)

```c
typedef int16_t grid[2][3];
int main(void) { grid q; int16_t i, j; long s = 0;
    for (i = 0; i < 2; i++) for (j = 0; j < 3; j++) q[i][j] = (int16_t)(i * 3 + j);
    for (i = 0; i < 2; i++) for (j = 0; j < 3; j++) s += q[i][j];
    printf("%ld\n", s); return 0; }
```
fails with `DCC-E1002 unsupported for statement near 'for'` (the AST support gate refuses the `for` whose body indexes a local declared through a
multi-dimensional array typedef). The same program with `int16_t q[2][3];` compiles. Find which gate refuses (start from
`ast_stmt_supported` / the for-statement support and index classification in `dcc_ast_support.c`, `dcc_ast_classify.c`, `dcc_ast.c` row geometry
`ast_row_bind_ident`, and how a typedef-declared array local records its `dim_count`/`dims` in the `Sym` versus a directly declared one;
`decl_compose_typedef_array` in `dcc_declarator.c`) and make the typedef'd local carry the same geometry as the directly declared one, at the
point it is declared. Bind it once at the declaration; add no name-based recovery and no fallback path.

## Acceptance
- The reproducer builds and runs, host-identical, peep/nopeep/`-g`: local and file-scope `grid`, 1-D typedef arrays (`typedef int v[4]`), 2-D and
  3-D typedefs, typedef of a typedef, `grid` elements of `char`/`int16_t`/`long`/`float`/struct, `grid` as a struct member, `grid` indexed with
  constants and variables, in `for`, `while`, `if` and expression statements, `sizeof(q)`, `sizeof(q[0])`, `q[i]` row decaying into a call argument
  (`strlen`, a user function taking `int *`), `row a, b;` comma lists (BUG-150 interplay), a typedef'd array declared in a nested block, static
  locals, initializers (`grid g = {{1,2,3},{4,5,6}};`), `grid *p` pointer-to-typedef-array (only if it compiles on the parent in the plain form).
  If any variant fails for a different reason on the parent too, list it in the report as a gap instead of widening scope.
- Output of programs that already compiled must not change (RG identical apart from the new test); no existing perf row changes.
- Out of scope: plan-kept gaps (rows of a call result, `(char *)c[1]`, by-symbol row recovery).
