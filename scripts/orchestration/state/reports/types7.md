# Landing 7: function types in the type table

- `ct_keep_rows()` keeps the type of every declaration that involves a function. `*f` of a function or a function
  pointer is the function itself (`AstNode.function_star`), as value, operand and callee.
- Both call lowerings share `mir_call_argument_type()`.
- An inline function with a local that holds a function (pointer) is expanded only if the body does not reach the
  function through it (`inline_local_reaches`).
- Fixed: BUG-329, 331, 333, 366, 395, 435, 450, 452, 453, 455. BUG-441, BUG-454 and BUG-456 recorded.
- Tests: tfnargs, tfnderef, tfntypd, tfnrev and the diagnostic ast-function-deref.
- Reviews: `types7-review1.md` (4 blocking faults), `types7-review2.md` (3: a variable second dimension,
  `(*&**y)(n)`, slower inline calls), `types7-review3.md` (3 rare inline bodies
  slower; two fixed, `sizeof((&*f)(1))` accepted because it is now `(*f)(1)`, which was never expanded; then fault Q1, `gl = *l;` in an inline
  body, made by that cure and fixed; the fifth review is NON-BLOCKING ONLY). `(**y)(n)` of an array of function pointers now compiles too.
- Lesson: every fault was a declaration or body shape that the suite does not contain. Run `mf.py` and the inline table
  of review 2 after each change to declarators or inline expansion.
