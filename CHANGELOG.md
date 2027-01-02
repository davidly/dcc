# Changelog

## Faster loops, printf and register use (2026-12-29)

- Programs are smaller and run 1.7 % faster on average over the test suite, and up
  to 19%. The rewrites are those the comopt optimizer still found in dcc's
  output.
- printf reaches the common conversions (`%d`, `%s`, `%c`, `%u`, `%x`, `%lu`)
  without first testing for every flag and digit. `strlen` inside printf,
  `puts`, `%s` output, int and long to float conversion and other runtime loops
  test at the bottom.
- dccpeep moves a loop's test below its body (`-Ot`), and a last general pass
  removes repeated loads, dead results, copies, exchanges and push/pop pairs
  (`pass_rotate_loops`, `pass_register_values`).
- `%.5zu` and other size_t conversions with a precision print the number. The
  `z` after a precision was printed as a letter.
- dcc marks every function declared `__fastcall` for dccpeep, which took a call
  to one as reading no registers.
- dccpeep gives the same output on every host. On Windows the new passes read
  4294934528 (-32768) as 0x7fffffff, and a loop that starts where another ends
  could be entered without its first test.
- dccpeep joins adjacent loads at the end: two byte constants load a register
  pair, a `long` or a word at a fixed address is loaded by its words, a `long`
  at HL is read without the stack, and a test of the low byte reads one byte
  (`pass_combine_loads`).
- dccpeep steps a pointer back with `dec hl` instead of loading it again after
  `ld a,(hl) / inc hl / or (hl)`, and keeps the values of locals across reads
  of the stack.
- The arguments of a call with five words or more are dropped in one step
  (`pass_drop_arguments`). Together these make 532 of the 961 test programs
  faster or smaller, the best by 7%.

## Names found by declaration (2026-12-29)

- A local or a parameter named `stdin`, `stdout` or `stderr` is that object. It
  was read as the constant of the stream (BUG-289).
- An enumerator hides an object of the same name when it is declared at the top
  of a function, and in the initializers of a nested block (BUG-201, BUG-290).
- A name of 32 characters or more works in a nested block, and two long names
  that differ only at the end are two variables (BUG-207, BUG-288).
- dccpeep no longer drops the load of a local that is read again after a compare
  with a small constant (BUG-291).
- A block of a `static` function may declare an external function (BUG-294).
- In a multi-dimensional array of structs every brace group is a row, as in C:
  `struct P w[][2] = { { 1, 2 }, { 3, 4 } };` has two rows. dcc read a group of
  scalars as one struct, unless a file-scope or `static` array had its length
  written (BUG-164, BUG-301). A table written for the old reading needs a pair
  of braces around each row.
- A string fills the innermost row of a `char` array of three or more dimensions,
  also without braces around the row (BUG-303).
- A local array of structs written without inner braces around its strings, a
  `static` array of an array typedef and a local array of function pointers may
  take their length from the initializer (BUG-295).
- `sizeof` in a declaration or a type name keeps the declared width of the object it measures (BUG-296).
- `sizeof` in a constant expression of a nested block measures the innermost
  object of the name (BUG-304).
- A struct member whose bound measures a local has its full size (BUG-305).
- `sizeof` in a constant expression takes the same operands, and gives the same
  sizes, as elsewhere: rows, casts, `sizeof(((struct S *)0)->m)` (BUG-297, BUG-300).
- An `enum`, a `typedef` or a `_Static_assert` of a nested block that mentions an
  object does not hide it (BUG-309).
- `sizeof L"abc"`, `sizeof *n` of an array of pointers and `sizeof *v` of a
  two-dimensional variable-length array are right (BUG-310, BUG-313).
- `sizeof` of an array typedef in a bound no longer adds its dimensions to the
  array (BUG-311).
- A static initializer may end in a comma after a member array without its own
  braces (BUG-312).
- A bound such as `sizeof (*e).m` is a constant (BUG-314).
- A nested block may declare an `int` array or a `register int` before an inner
  block that defines a tag or declares a function (BUG-319, BUG-320).
- A pointer set once to `&*a` of an array reads its element (BUG-321).
- A variable-length array of a function with more than 128 bytes of locals keeps
  its address (BUG-326).
- `(&m[0])[1]` of a local array steps by a row (BUG-338).
- An enumerator may measure the object that it hides, also in the bound of an array
  (BUG-339).
- The bound of a block array may measure the array of the same name that it hides
  (BUG-334).
- `sizeof` of a name that its block declares only later is an error (DCC-E0201).
- A pointer to a local or parameter reads it also where its name hides a global array
  (BUG-341).
- A member of a struct may measure the object that the declarator after it hides
  (BUG-342).
- An enumerator of a `static inline` function may use the name that it hides (BUG-343).
- An enumerator hides a type name of an outer scope (BUG-327, BUG-344).
- An enumerator that hides an object of a block may be used in its own declaration
  (BUG-345).
- A loop condition may test a local that hides a file-scope enumerator (BUG-346).
- A nested variable no longer shares storage with the enclosing one of the same name
  when a neighbouring block declares that name too (BUG-347).
- With `-gline`, each block variable has its own debug locations (BUG-349).
- An update of a variable right after an `if` in a function with a variable-length
  array reads the value of the branch taken (BUG-350).
- A word multiplied by a constant with shifts is no longer stored and read back first.
- The types of `switch`, shifts, `++` and `--` are settled when they are lowered, and
  the pass that corrected them later is gone. A variable-length array with a `long`
  bound computes its size in 16 bits.
- `sizeof ++c` is the size of `c`, not its size after promotion (BUG-308).
- The difference of two pointers is right when one is read through a pointer to an
  array or is stepped from a subscripted row (BUG-336, BUG-348).
- A subscript of a row behind a comma, `(0, *r)[1]`, takes an element of the row
  (BUG-340).
- A pointer compared with `0L` is compared as a word.
- A pointer steps by a 32-bit offset: `p += k` with an `int32_t k` was rejected (BUG-358).
- A `switch` on a 32-bit value stops comparing once the result is known.
- A byte compared for equality with a constant leaves no unused constant in a register.
- A comma expression with a `float` result can be an operand and be assigned (BUG-359).
- An inlined call converts its result to the type of the function (BUG-360).
- A file-scope array of function pointers can take its length from the initializer (BUG-361).
- A bit-field on the left of a compound assignment with a `float` is converted to `float` (BUG-363).
- A function no longer stops the compiler with "restored MIR failed verification" when a rewrite of it is declined (BUG-364).
- A pointer can be returned from a function of type `_Bool` (BUG-365).
- An `int` array keeps values above 255 that come from an enumeration constant
  declared after it in the block, when an outer constant has the same name (BUG-373).
- An `int` that takes the value of an initialized variable or of a constant, as in
  `int e = 700; register int r; r = e;`, is no longer kept in a byte (BUG-374).
- A constant stored to a byte of a local array is read back right in a function with a loop (BUG-378).
- A `register int` or an `int` array is kept in bytes only if every write to it is
  proved to fit, also in a `do`, a `switch`, after a label and in an expression (BUG-375).
- A `register int` can take the value of a block `extern` that is defined later in the
  file (BUG-379).
- An `int` array that `a[i]++`, or `a[i] += k` inside an expression, can take over 255 is
  no longer kept in bytes (BUG-376).
- A program with more than 255 structs is refused; the 256th had size 0 (BUG-381).
- `char *a, b;` at file scope declares one pointer, and a declarator after a function
  pointer no longer takes the array type of its parameters (BUG-368, BUG-369).
- A typedef of a pointer to an array, as in `typedef int (*P)[3];`, works for objects,
  members and parameters (BUG-198, BUG-318, BUG-370).
- A pointer to an array steps by rows and can be subscripted wherever it is: in a static
  local, a member or an array, behind another pointer, as a cast or a function's result, in
  an address constant and in an inlined function (BUG-277, BUG-280, BUG-284, BUG-299,
  BUG-328, BUG-337, BUG-355, BUG-356, BUG-367, BUG-371).
- `f(*p++)` of a global pointer `p` no longer passes what `p` reads after the step (BUG-383).
- `int *p = *&n;` of an array points to its first element (BUG-386), and dccpeep no longer overwrites a
  string address in BC with a global that is tested three times (BUG-387).
- A `__fastcall` function of your own named `_real`, like the runtime's entry `__real`, gets its argument.
- A parameter `A z[2]` with an array typedef `A` is a pointer to that array (BUG-382).
- A row of structs can be passed to a function without a prototype (BUG-384), and an inlined
  function reads the right element of a row of `char *` or struct pointers (BUG-385).
- An inlined function with an `int *` parameter reads the right element when the argument is a
  `void *`. `tt[0] + n - 1` of an array `long *tt[2][3]` steps over pointers.
- A pointer may have any number of levels: `**v`, `v[i][j]`, `*v + 1`, `++*v` and `sizeof **v` of a `char ***v`
  are right, also through a `void *` argument of an inlined function (BUG-323). So are `*(*v)++` and `*--*v`.
- Any pointer value is a condition: `if (p + 1)`, `(void *)p && k`, `while (p++)`, `if (p += n)`, `(x, p) ? a : b` (BUG-392).
- `*w + 1`, `**v`, `(**w)(3)` and `(*w[1])(3)` work for pointers to pointers to function pointers (BUG-393).
- `(*table)(x)` of an array of function pointers, `(*p)(x)` and `(*p++)(x)` of a pointer to one call the right function (BUG-317).
- An assignment to a pointer element, member or `*x` can be compared and used as a condition: `if ((*x = q) == 0)` (BUG-394).
- An initialized array keeps all its elements when an unused struct, union or array comes before it. dccpeep dropped
  stores to it (BUG-396), and stores to a struct parameter that a pointer reads (BUG-399).
- `*t = &y;` of an array of struct pointers stores the pointer (BUG-316), and `(t[1] = &y)->b` compiles (BUG-324).
- The value of `*x += n` can be used when `*x` is a pointer: `return *heap += n;`.
- `*q` of a `void **q` is a pointer in a comparison, a condition and `sizeof` (BUG-322).
- `(p - f()) + 2` steps by elements after the call (BUG-391).
- `int *p = (int *)&n;` of an array `n` points to its first element, and `*&` works for a compound literal and
  a variable-length array.
- `strcpy(d, c ? s : t)` copies the right string in a function of 50 to 96 blocks (BUG-389).
- A cast of an array row works everywhere: `printf("%s", (char *)names[1])`, `((int *)m[i])[2]`,
  `(char *)m[1] - (char *)m` (BUG-307).
- `*s.z[i]` of a member `char **z[2]` reads the pointer, not one character of it (BUG-388).
- `*v` of a variable-length array of pointers reads the first element, and `*v += 1` changes it (BUG-397).
- `(make)().b` compiles: a struct result has its storage when the name of the function is in parentheses (BUG-398).
- `f(x).m` in a `static inline` function reads the struct that `f` returned (BUG-401).
- Reads through a `volatile T p[]` parameter, an inlined pointer parameter or `*(p = &g)` are kept when the pointer points to volatile (BUG-407).
- dccpeep keeps the read of a volatile word whose value is not used (BUG-420).
- dccpeep keeps a Boolean constant that only the jump target of its test reads; an inlined function could return a wrong value (BUG-426).
- dccpeep keeps the argument of a `__fastcall` function that is called behind a test (BUG-429).
- An arrow that misses in `wumpus.c` no longer counts as a hit: the exact kernel jumped into another function (BUG-428).
- With `-gline`, locals that are initialised by one copy loop keep their debug records, so dcc-debug-host
  loads the program (BUG-400).
- Rows of a variable-length array `v[n][3]` step by the size of a row: `&v[2] - v`, `*(v[1] + 2)` and `**m` are right, also behind `?:` and the comma operator. The address of any function pointer can be called through `*` of a `?:`: `(*(c ? &f : q))(5)` (BUG-332).
- `++*(c ? &a : &b);` changes the object that the condition chooses (BUG-402).
- `*(int *)(p = v + 2)` reads the element that `p` points to, whatever pointer type `p` has (BUG-403).
- A negative difference of byte pointers behind `?:` stays negative as a `long` (BUG-404).
- A variable-length array of an array type from a typedef (`Row v[n]`) has its full size and its rows (BUG-408).
- `Fn (*p)` of a function pointer type is the same as `Fn *p`, also as a member, parameter or result (BUG-409).
- A pointer to an array of unknown length, `int (*p)[]`, reads the right elements: `**p`, `(*p)[i]` (BUG-431).
- `(*&p)[1][2]` and `(&p)[0][1][2]` of an array parameter `int p[][3]` compile (BUG-432).
- A local or parameter `R (*p)[3]` or `R (*p)[]`, with `R` a typedef'd pointer to an array, has the right rows (BUG-440).
- A cast, `sizeof` or `offsetof` in an array bound keeps the rest of the declaration: `T v[(int)3]` (BUG-442).
- `typedef B *Q`, with `B` an array of pointers to pointers, is a pointer and can be initialized and assigned, and
  arrays of and pointers to such pointers have the right rows (BUG-443).
- A local of a typedef'd array without a length, `typedef int V[]; V v = { 1, 2, 3 };`, takes it from the initializer (BUG-449).
- A later `T a[];` or `extern T a[];` keeps the length of the array (BUG-451).
- `sizeof t[1][0]` of an array of pointers `long *t[2]` is the size of the element (BUG-351).
- `sizeof(char (*[3])[7])` and other type names with one group give the size of the whole array (BUG-390).
- Struct members may have up to 12 dimensions, like other arrays; more than four were not handled (BUG-439).
- `sizeof *((I[2]){ g, g + 1 })[1]`, with `I` a typedef'd pointer to an array, is the size of the row (BUG-445).
- `*f` of a function pointer is the function, as a value too: `h = *f;`, `(c ? *f : *g)(1)` (BUG-329, BUG-333).
- `(int (**)(int))v` keeps both levels, and `(*(&f + k))(9)` and `(*(*1[g])[1][0])(4)` call the right function (BUG-331, BUG-395, BUG-435).
- `Fn *table[]`, with `Fn` a typedef of a function type, can be declared (BUG-366).
- A `static inline` function can call through a local copy of a function pointer (BUG-450).
- The name of a function that returns a struct is passed as a pointer where no prototype says so (BUG-452).
- `int (*(*p)(int))[3]` declares a pointer to a function that returns a pointer to an array (BUG-453).
- An array declared again as `extern T *a[];` keeps the length that its initializer gave (BUG-455).
- `(**t)(x)` of an array `t` of function pointers compiles.
- `(*r)[1](3)` of a pointer to an array of function pointers has the prototype of the typedef (BUG-330).
- An inlined function converts its arguments to the types of its parameters and its result to its own type in every `return` (BUG-414, BUG-298, BUG-372).
- A function may change `n` and still use the rows of its parameter `p[][n]`: they keep the length they had at entry (BUG-416).
- The bounds in an inner prototype (`int h(int n, int z[n += 5]);`) are no longer evaluated, and a change after a subscript in a bound (`int o[x[0]++]`) is made (BUG-421). A bound may use a compound literal or a struct result.
- The result of an inlined function with `if`/`return` pairs is converted to `_Bool` or `char` (BUG-417), an unsigned `sizeof` sum after a comma is widened as unsigned (BUG-418), and a local of an inlined function is read with its own type (BUG-419).
- `*p[1]`, `p + 1`, `p++`, `&p[1]` and `sizeof p[0]` of a parameter `p[][n]` take a whole row (BUG-415).
- A `static inline` function that takes the address of its parameter no longer changes the variable of the caller (BUG-413).
- An `inline` function with a parameter `p[][n]` reads the right row (BUG-410).
- A long expression that reads through a pointer to rows compiles faster.
- A block object is found by its declaration in every stage of the compiler, no
  longer by its spelling.

## printf conversions in matched functions (2026-12-29)

- `%x`, `%X` and `%o` print a number in every function. In a function that dcc
  recognized as a whole they could come out as a literal `x` or `o` (BUG-285).
- The same for `%ld`, `%lu`, `%lx` and `%f`, which could print `ld` or `f`
  (BUG-287). tests/tmalloch.c is 512 bytes larger in a default build, because
  one of its messages needs the long conversions; with `-flongio` it is not.

## Declarations read once, and byte compares (2026-12-29)

- A byte compared with a constant from 0 to 255 is compared as a byte. Since
  2026-12-28 `u8 < sizeof(arr) - 1` in a nested block was a 16-bit signed
  compare: right, but slower and larger.
- `int *s = va_arg(ap, int *);` in a loop body runs where it is declared, not at
  the start of the function.
- The initializer of an array that hides a volatile variable no longer
  overwrites that variable (BUG-278).
- A nested block may declare a function that hides a local object (BUG-272), and
  a `static` with an initializer may follow a block that declares a `static`
  struct or array (BUG-195, BUG-206).
- A for-init variable declared together with an enum hides an enumerator of the
  same name (BUG-208), and `*(v + i)` uses the inner element type when a
  variable-length array hides another (BUG-279).
- Tags and enumerators defined in a member, an array bound or a parameter of a
  block's declaration work, as does a pointer to a tag that the block defines
  later. A struct inside the array bound of a member no longer overwrites that
  member.
- `(k ? 0 : p)[1][2]` and `(*p++)[1].c` work for pointers to rows, and
  a conditional with another `void *` arm steps by one byte.
- When two forms of a function cost the same, the choice now looks at what is
  left after dccpeep has deleted its overwritten stores.

## Nested declarations and array rows typed when parsed (2026-12-28)

- A function pointer declared in a nested block without a typedef calls with its
  own result type. A `float` result was taken for an `int`, and a struct result
  was rejected (BUG-275).
- A row pointer (`int16_t (*q)[3]`) works in a nested block (BUG-177), and the
  rows of multi-dimensional arrays work with `*`, `+`, `-`, `++`, `&` and the
  comma operator (BUG-170, BUG-176, BUG-199, BUG-273).
- A local array read through a pointer of a nested block keeps its element size
  (BUG-197).
- A `static inline` function may call its function-pointer parameter (BUG-276).
  With a function's name as the argument the call is direct.
- A nested array or row pointer that hides an outer one of another element type
  uses its own type. The rows of `(k ? p : q)`, `(p += 2)` and `*p++` have the
  right size, also as the target of a store.
- A pointer plus a known 32-bit offset (`int32_t o = 2; *(p + o)`) reads the
  right address.
- Every declaration of a nested block has its type before the statements that
  use it are read, and element and member accesses are typed when they are
  lowered, not by a later repair.

## Stores and addresses typed when lowered (2026-12-28)

- A block local or a label may have the name of a struct member (BUG-194), an
  unnamed struct declared in a nested block may have a member named like a
  typedef, and so may a function-pointer parameter.
- `T a[] = {w}, w = 5;` in a nested block reads the outer `w` in the first
  initializer.
- `*(i++, p)`, `(k ? p->v : la)[i]` with a nested-block array, and assigning a
  returned struct to a nested-block struct work.
- Stores, addresses, arrays and structs take their type from their declaration
  when the intermediate code is made, not from a later repair.
- More generated code reads and writes `(ix+d)` directly: struct members,
  bit-fields and the high byte of a word. Stored words stay in HL when the next
  operation uses them.
- dcc marks functions that return a word, so dccpeep knows DE is free there.
- `p = (i = 0, b)` with an array `b` is accepted.
- A local function pointer hides a function of the same name. An inline
  function was still expanded in its place.
- dccpeep removed frame stores that a pointer could still read, when the
  address was taken later in a loop, and repeated stores to `volatile` locals.
  Keeping them costs `tfconv` 96 cycles and 128 bytes, `tvolopt` 38 cycles and
  `tpowwide` 0.6% of its cycles; the old numbers came from the missing stores.
- dccpeep turned `ld de,2` and `add hl,de` into `inc hl` although D was read
  later, which gave a wrong address or sum.

## Hidden names typed from their own declarations (2026-12-28)

- A `for` variable that hides an outer name is now always read by its own
  declaration. That adds `const`, `volatile`, `float`, struct, pointer and array
  variables, `int32_t` over a hidden `int8_t`, and `sizeof` to the cases fixed
  in the previous entry.
- An object or parameter can hide a typedef name. `(T) + 1` was compiled as a
  cast, and `T *= 2;` was rejected.
- BUG-196, BUG-205 and BUG-209 are fixed. BUG-210 and BUG-213 already were; all
  five are now regular tests.
- dccpeep could drop a value of A that a later load still copied, which gave a
  wrong `long` sum.
- Signed 32-bit comparisons with a constant branch directly on the flags; a
  comparison with zero tests only the sign bit.
- Byte loop counters kept in memory are stepped and compared in place, and
  adding or subtracting 1 or 2 uses `inc` or `dec` more often.

## Debugger parameter locations (2026-12-28)

- With `-gline`, the debugger showed the wrong value for many parameters: their
  location counted a saved IY that the function never pushed.

## Nested-block pointers and for-init variables (2026-12-28)

- Pointers, arrays and members declared in a nested block now take their type
  from the declaration where dcc used to guess. This fixes wrong results for
  `(q - la) + 1` and `(k + 0)[b.v]`, and `(*pp)->l` is no longer rejected.
- A plain integer declared in a `for` header that hides a struct, array,
  pointer, `float`, wider integer or integer of another sign is read as itself,
  not as the hidden object. Still wrong: `const` and `volatile` variables,
  `int32_t` arithmetic over a hidden `int8_t`, and `sizeof` of a variable that
  hides a narrower signed integer.
- A statement the frame scan rejects but the final pass compiles keeps storage
  for its locals; spills could overwrite them.
- `*(t[1] + k)` and `(*(t + 1))[k]` on a two-dimensional array work at function
  scope.
- Compound literals nested 128 or more deep stop with an error that says so.
- Four repairs that the binding census showed unused are gone.

One cell was re-recorded: `tviewfb` with dccpeep, 12,868 to 12,887 cycles. The
old count relied on a spill sharing the slot of a local, so dccpeep dropped the
local's store.

## Frame-slot value reuse and exact flag effects (2026-12-26)

- dccpeep tracks the values in registers and `(ix+d)` slots across each
  function (`peep_pass_frame.c`). dcc's new `;@dcc.frame-objects` line tells it
  which slots a pointer can reach.
- dccpeep models shifts, rotates and bit operations, the one flag each
  conditional jump reads, and the flags `inc`, `dec` and 16-bit `add` leave
  alone.
- Two signed bytes are compared for equality with one `cp`, and a constant on
  the left of a multiply by 2 to 128 is strength-reduced like one on the right.

Two cells were re-recorded: the smaller code turns a `jp` into a `jr`, which
costs two more cycles when taken.

| App | Column | Old | New | Change |
| --- | --- | ---: | ---: | ---: |
| `tconstdz` | `peep_cycles` | 27,653 | 27,655 | +0.01% |
| `tfzeroc` | `peep_cycles` | 51,033 | 51,035 | +0.00% |

## AST identifier binding and kernel records (2026-12-13)

Block-local identifier nodes now bind their live `Sym` while the AST is built.
Digest-gated kernel views retain the exact-kernel code for the functions whose
typed MIR no longer has the older lowering shape. Twenty-six checked performance
cells in sixteen `t*` feature tests were re-recorded for that accepted typing
cost; every cycle change is below 6%, and the largest size step is 768 bytes.
Improvements from the same F1+F2 series remain elsewhere: 157 cells and about
13.6 million cycles.

| App | Column | Old | New | Change |
| --- | --- | ---: | ---: | ---: |
| `tcommbk` | `peep_cycles` | 128,176 | 134,057 | +4.59% |
| `tcommbk` | `nopeep_cycles` | 132,142 | 137,802 | +4.28% |
| `tcommbk` | `peep_size` | 7,296 | 7,936 | +8.77% |
| `tcommbk` | `nopeep_size` | 7,680 | 8,448 | +10.00% |
| `tblkcnv` | `peep_cycles` | 14,326 | 14,432 | +0.74% |
| `tblkcnv` | `nopeep_cycles` | 14,725 | 14,851 | +0.86% |
| `tblkptr` | `peep_cycles` | 67,431 | 67,446 | +0.02% |
| `tblkpv` | `nopeep_cycles` | 14,602 | 14,707 | +0.72% |
| `tblkword` | `peep_cycles` | 375,608 | 375,633 | +0.01% |
| `tc99scpe` | `peep_cycles` | 28,666 | 28,873 | +0.72% |
| `tc99scpe` | `nopeep_cycles` | 29,320 | 29,510 | +0.65% |
| `tc99scpe` | `nopeep_size` | 4,480 | 4,608 | +2.86% |
| `tenumshd` | `peep_cycles` | 241,450 | 242,106 | +0.27% |
| `tenumshd` | `nopeep_cycles` | 247,106 | 247,887 | +0.32% |
| `terrno` | `nopeep_cycles` | 509,892 | 509,930 | +0.01% |
| `tfixptr` | `peep_cycles` | 42,751 | 43,661 | +2.13% |
| `tfixptr` | `nopeep_cycles` | 53,659 | 54,519 | +1.60% |
| `tforhome` | `nopeep_cycles` | 303,102 | 305,953 | +0.94% |
| `tfuzzcl6` | `peep_cycles` | 126,854 | 126,903 | +0.04% |
| `tfuzzcl6` | `nopeep_cycles` | 129,953 | 130,126 | +0.13% |
| `tfuzzscp` | `peep_cycles` | 157,057 | 157,101 | +0.03% |
| `tfzscp2` | `peep_cycles` | 143,341 | 143,357 | +0.01% |
| `tpostcmp` | `peep_cycles` | 38,839 | 38,935 | +0.25% |
| `tpostcmp` | `nopeep_cycles` | 39,381 | 39,429 | +0.12% |
| `tregdecl` | `nopeep_cycles` | 93,316 | 93,335 | +0.02% |
| `tswblk` | `peep_cycles` | 19,254 | 19,930 | +3.51% |
Block-local narrow `++`/`--`/`+=` and typed pointer index scaling now lower
through the typed dialect, as their function-scope counterparts do; the old
deferred block path was cheaper. In `tcommbk`, parent `blk_inc` is 3,225 bytes,
flip `blk_inc` is 7,271 bytes, and function-scope `fn_inc` is 6,355 bytes on both.

A use of a file-scope name that precedes a later function-body declaration of
the same name (`q = x; int *x = &q;`) now stays the file-scope object, as C
scoping requires; it used to read the later local's uninitialized frame slot.
The local takes the block-style internal name `x#b0#<n>` only when a use of the
name for a file-scope object lies before its declarator in the same function (a
use in the same declaration list, `int b = y, y = 1;`, counts; a use after the
declarator or in its own initializer does not), so a function without such a use
compiles as before. The MIR object lookup matches a function-body
block name exactly, so a same-named local of a nested block stays a separate
object. A function-body rename too long for the 63-character name buffer loses
stem characters instead of its suffix, so such renames no longer collapse into
each other or into the outer name. A nested-block shadow of a 62 or 63
character name now takes the same form (before, such a name lost its `#b`
marker and became the outer spelling, which was wrong); nested names of 61 or
fewer characters keep their old spelling, so two nested same-name shadows of
exactly 61 characters still collide as before. A local whose internal name lost
stem characters keeps its exact source spelling in the debug names
(`;@dcc-var`, `;@dcc-loc`); debug output of every other local is unchanged. New
test `tuseb4dl`, and a debugger integration case for a renamed 61-character
local.
Exactly two checked cells were re-recorded, because `tviewhb` function `f2` is
the fixed pattern: the old code read the global through the never-written
pointer slot, the new code loads it.

| App | Column | Old | New | Change |
| --- | --- | ---: | ---: | ---: |
| `tviewhb` | `peep_cycles` | 242,726 | 243,227 | +0.21% |
| `tviewhb` | `nopeep_cycles` | 245,717 | 245,987 | +0.11% |

## Heap allocator fast paths (2026-12-01)

`malloc`, `free`, `realloc`, and `calloc` are faster and the allocator is 138
bytes smaller (913 to 775), with block placement unchanged. Cycle counts are
per call inside the runtime, measured with `ntvcm -p`:

| Path | Before | Now |
| --- | ---: | ---: |
| `malloc`, heap extension | 448 | 298 |
| `free`, top block | 432 | 281 |
| `realloc`, growth benchmark average | 765 | 625 |
| `calloc(4, 8)` including size arithmetic | 1,470 | 1,117 |

`__mlh` and `__frcoal` keep their working values in registers and write
headers and footers inline; the first-fit walk costs about 95 cycles per used
block instead of about 134. `realloc` no longer builds an IX frame and grows
a heap-top block in registers. `calloc` skips the overflow check when both
operands are below 256; the test lives in `_calloc` because `fread` and
`fwrite` share `__ckmul`.

A new upper bound on the largest free block lets requests that no hole can
satisfy extend the heap without walking it. A benchmark making 500 larger
allocations above 200 small holes drops from 39,745,644 to 1,019,876 cycles;
one making 200 allocations above a single small hole and 800 live blocks
drops from 21,807,204 to 606,145. Mixed-size churn that does find a hole still walks the heap.

`tm` runs 19% faster and `tmallseq` 11% faster; 23 checked baselines improve
and none regress. `tmallrnd` hashes the address of every block returned by
9,000 random `malloc`, `calloc`, `realloc`, and `free` calls and checks the
out-of-memory boundary, and its expected output was recorded from the
previous allocator. The same workload was run on the Z80 ROM-less SBC
emulator in a bank-1 library and its bank-0 host at once, interleaved across
bank switches and across a library reload, with identical results.

## Mixed-width arithmetic and loop code generation (2026-11-26)

All seven slower cases from the latest zsdcc comparison now run faster with
DCC. Cycle counts below use unchanged test sources, peephole optimization,
and no stack checks; the zsdcc builds use the same inputs and output checks.

| App | DCC before | DCC now | zsdcc |
| --- | ---: | ---: | ---: |
| tbytrng | 174,096 | 119,850 | 137,453 |
| timhome | 398,952,908 | 172,522,420 | 174,550,467 |
| tfixptr | 45,505 | 39,985 | 43,424 |
| tdivmask | 802,325 | 417,426 | 439,094 |
| tpredmsk | 1,249,294 | 1,198,932 | 1,235,435 |
| trshadow | 581,251 | 446,245 | 525,727 |
| twhcomma | 221,107 | 175,055 | 178,521 |

Bounded small loops and selected two-trip outer loops expose constant row
indices while preserving counter values and break/continue paths. Pure
Boolean equality controls in integer validation leaves branch directly;
read-only word arguments can use otherwise unused BC across branch paths.
Calls, aliases, existing register claims, volatile arguments, alternate
entries, and unknown instructions prevent this argument caching. Tiny
helpers retain their frameless parameter loads.

Byte-load equality can consume a promoted byte-plus-constant expression
without word spills, with an explicit carry check when the sum exceeds 255.
Unsigned-word additions to long values use a register handoff and carry into
the high word. Floating-point additions can forward adjacent indirect RHS
loads; fused multiply-add keeps its separate operand protocol. The unsigned
divider skips leading zero dividend bits and uses at most eight quotient
steps for divisors of 256 or more. Integer-to-float conversion skips an
empty high byte, and fastcall float subtraction flips the packed sign before
the common unpack rather than communicating through a memory flag.

Comparison narrowing interprets constants in the comparison's signed type,
including a LONG_MIN case found by differential fuzzing. Homed shifts use
the operation's computation type after integer promotion.

`tgenedge` adds overflow, signed-extreme, division, long-carry, and nested-loop
controls. New peephole fixtures check idempotence and cache rejection gates.
Validation includes both regression modes with and without stack checks,
the 196 extended tests, typed-expression and runtime fuzzing, strict Clang
compilation, and an isolated MSVC build. The seven benchmark cycle counts
match between Linux and Windows. Performance baselines cover the measured
changes; additional helper code and unrolled rows increase some binaries,
including 256 bytes for stack-checked `trshadow` with peephole optimization
and 512 bytes without it.

## Wide scalar loops, constants, and comparisons (2026-11-26)

Integer long operations with immediate operands avoid unnecessary constant
frame slots and operand stack copies. This includes arithmetic, bit masks,
zero comparisons, and multiplication by 3, 5, or 9. Variable long shifts use
a zero-safe DJNZ loop. Captured long equality operands can compare directly
against frame bytes or a just-produced register value; volatile snapshots
retain their original reads, and comparisons preserve PHI edge copies.

A proven backedge permits in-place long increments/decrements even when the
loop-exit edge returns the updated value. Up to four constant iterations can
expand for small private long-scalar bodies or a single volatile long update.
Calls, declarations, escaped objects, pointer/array accesses, uncertain control
flow, and debug metadata restrict this expansion; each volatile update remains.

Without stack checks, peephole-optimized `tphibyte` drops from 99,287 to
82,967 cycles, below zsdcc's 89,416. `tlongphi` drops from 197,654 to 116,369,
below zsdcc's 117,366. The `taggordr` control costs 113 more cycles with
peephole optimization (0.6%), and 67 fewer without it; its binary sizes are
unchanged. Target and new boundary-test performance baselines are updated.

## Boolean leaves and one-iteration loops (2026-11-26)

Tiny boolean comparison leaves can inline in callers that declare a local,
enum, or typedef with the global's name. Synthesized global references retain
the callee's binding and stay outside object forwarding, preserving volatile
reads and memory changes across calls. Function-pointer bodies remain available.

Proven one-iteration signed-int loops omit their tests and backedge while
retaining the body, increment, final counter value, and break/continue paths.
Counter writes, address escapes, volatile counters, uncertain declarations,
VLA frames, and possible entry through labels or switch cases decline the proof.
Constant-left multiplication of comparison results is canonicalized before
allocation so existing shift/add lowering can apply. Unused leaf frames can
also disappear around explicitly recognized register-only rotates and exchange.

With stack checks disabled, `tboolin` takes 870,733 Z80 cycles with peephole
optimization, down from 1,536,277 (43.3% fewer cycles) and below zsdcc's 904,103.
Stack-checked peephole/nopeephole baselines are 1,034,143 / 1,188,936 cycles.

## Constant division and predicate/byte lowering (2026-11-26)

Unsigned word division and remainder by powers of two are normalized to
shifts and masks before allocation and helper-clobber planning. This avoids
the stale-quotient interaction that previously prevented division-to-shift
lowering. Promoted unsigned-byte right shifts by 8..15 fold to zero while
retaining argument evaluation and observable memory reads.

Bounded pure byte-return leaves support signed returns, up to three scalar
parameters, constant shifts, and equality expressions. Exact argument types,
side-effect checks, and a bounded lexical preflight keep substitution from
changing conversions, evaluation counts, callbacks, or frame metadata.
Byte-valued word folds use a canonical form; matching captured values and
private snapshots can eliminate redundant byte checks.

Scored MIR alternatives forward fixed global byte stores only across proven
alias-free, dominated regions. Predicate facts retain memory snapshots and
calls; equality guards also support XOR and word affine identities. Pure
unsigned predicate-mask leaves keep their accumulator in L and their input
in DE. Their exact, disjoint bit summaries can prove later scalar checks in
callers redundant. Definitions must precede callers for summary reuse;
overlapping masks, overwrites, aliases and side effects are excluded.

After homed selection, comparison-only unsigned parameters can use a byte
partition when all their predicates are constant on 255..65535. Private
argument copies are saturated once; written, escaped, volatile, forwarded,
wide-return and debugging cases keep their original representation. Byte
range proofs preserve established constant/narrowed-counter paths.

Single-use fixed byte updates use A directly, including expanded assignments.
Unused allocations in strictly stack-independent leaves can then disappear,
allowing the existing IX-frame cleanup to remove the empty frame. Calls,
stack accesses, live allocation addresses and unknown effects block removal.

Unchanged survey sources, no stack checks, peephole optimization, Z80 cycles:

| App | Previous DCC | Current DCC | zsdcc |
| --- | ---: | ---: | ---: |
| tautobyt | 129,770,539 | 13,640,742 | 14,708,228 |
| tbytecmp | 322,299,799 | 163,079,319 | 165,115,271 |
| tbytegen | 346,954,975 | 73,407,867 | 83,520,025 |

Windows/MSVC and Linux/GCC agree on the final counts. A same-source comparison
with the preceding toolchain improves 53 existing apps with peep and 37 without
it. Three peep workloads are slightly slower: pihex +137 cycles (under
0.00003%), tpostfld +14 (0.12%), and tszswap +136,985 (0.15%). Without peep only
pihex is slower, by 142 cycles. The pihex and tpostfld ceilings record these
small tradeoffs; tszswap remains within its existing ceiling.

Added tdivmask, tpredmsk, tguard8 and dead-leaf allocation controls. Full suites
with and without stack checks, the extended suite, 29 Windows regression
apps, 60 focused host tests and 200 differential fuzz programs pass.

## Byte-data loops and invariant parameter arithmetic (2026-11-26)

Small call-free kernels hoist pure unsigned long arithmetic on an unwritten,
unaliased parameter and a literal out of a loop with one entry. Unsigned-byte
do-while comparisons expose their scalar PHIs, and redundant integer
promotions of two unsigned bytes no longer require separate word homes.

Separately initialized bounded loops can share a byte counter when its
original type is unsigned and it explicitly supplies byte data. The proof
rejects intervening counter uses, writes, aliases, jumps, nested declarations,
and bounds that could exceed a byte. Discarded updates of a named byte
counter use its memory home directly. Single-use byte-load equality checks
combine constant addition, subtraction, or bitwise arithmetic without
computing unused high bytes or spilling the comparison operands.

With no stack checks and peephole optimization, unchanged `tprewrap` takes
48,356 Z80 cycles (previously 88,629; zsdcc 52,372), and `trealloc` takes
40,776 (previously 55,113; zsdcc 47,427). Both beat the measured zsdcc builds.
The complete 673-app comparison improves 15 apps in both optimization modes,
with 658 unchanged and none slower. Windows/MSVC and Linux/GCC agree on
target cycle counts. Added `tbytkern` and `tforseq` regression controls for
wraparound, ordering, alternate loop entries, parameter writes and aliases,
volatile reads, shared expressions, counter escapes, and wide bounds.

## Boolean comparisons and bounded byte loops (2026-11-26)

Tiny zero-argument integer comparison leaves can be substituted in MIR while
preserving their global binding and volatile reads. Whole-function declaration
tracking declines substitution across local, enum, or typedef shadowing;
callable bodies remain available for function pointers. A bounded lexical
preflight avoids changing frame metadata while inspecting unrelated bodies.

After candidate selection, homed immediate comparisons use A/flags without
spilling live register pairs, and carry results can become 0/1 directly in
the assigned home. Existing compact zero/sign and nonzero-equality paths, and
wide-return candidates, retain their established lowering. Integer comparison
negation uses the opposite predicate instead of materializing and retesting a
boolean.

Call-free do-while byte updates receive explicit backedge labels for scalar
PHIs. Byte unit updates then stay in their register homes, with redundant high
byte clearing removed when the entry and backedge prove it stays zero.
Constant byte updates used by tests fold with the required byte wraparound.
A synchronized zero-based word counter cannot exceed 256 before a natural
unsigned-byte cycle terminates; matched PHI/backedge proofs remove impossible
early-return guards. Nonzero initial values, different steps, nested cycles,
resets, calls, and volatile counters retain their guards.

Long induction-variable decrements use borrow chains in their PHI slots.
Proven 0/1 additions to long accumulators use conditional carry chains;
ordinary +1 updates retain the existing direct path. Constant-left long
comparisons exposed by type repair are canonicalized again before emission.

At 4 MHz without stack checks, peep timings improve as follows:

| Test | Previous DCC seconds | DCC seconds | zsdcc seconds |
|---|---:|---:|---:|
| tbytepre | 0.03808650 | 0.01930550 | 0.02290050 |
| tcmpbyte | 31.23386950 | 20.69122550 | 21.51568675 |
| tforlong | 0.01023075 | 0.00686825 | 0.00743725 |

The MSVC/Windows and GCC/Linux builds produce identical peep cycle counts and
output for all three. `timhome` exhaustively checks immediate comparison
boundaries; `tboolin` covers lexical bindings, volatility, callbacks, and side
effects; `tlongphi` covers carry/borrow boundaries, live old values, and signed
controls; `tbytrng` covers synchronized-loop bounds and required exclusions.
Performance ceilings are updated from measured results without loosening
unrelated baselines. The host logical-widening test now accepts either valid
zero extension or generic signed extension for a proven 0/1 signed-byte value.

## Byte results, long updates, and rotates (2026-11-26)

The MIR backend emits only the demanded byte of pure parameter/constant
bitwise return expressions, including signed-byte return extension. Wide
integer counters can update globals directly through carry/borrow chains in
loops; aliases, volatile accesses, live update results, and intervening calls
or stores retain their ordinary paths. Complementary logical shifts of the
same unsigned long become constant rotates, using byte permutations and short
bit rotations. Forwarded long addition/subtraction chains read stable frame
operands directly instead of repeatedly pushing the accumulator.

At 4 MHz without stack checks, peep timings improve from 62.6493 to 26.8391
seconds for `tternarg`, 0.07071 to 0.02986 for `tloopcar`, 0.11346 to 0.07617
for `twalkend`, 0.05746 to 0.03881 for `twalksc`, and 0.09067 to 0.08739
for `tlongexp`. Compiler and runtime interfaces are unchanged.

Tiny pure static byte helpers can also be substituted automatically in MIR
when argument types match exactly and their evaluation can be reused safely.
Word-comparison and byte-return caller contexts retain compact call paths.
Embedded low/high-byte XORs then collapse to a byte fold. Long branch-only
loads are tested directly, and loop comparisons forward operands across
non-emitting constants. Proven 0/1 PHI values widen with a zero extension.
`tloopcar` now uses 119,447 cycles versus zsdcc's 119,947; `tternarg` uses
107,356,234 versus zsdcc's 108,754,398.
`tautobyt` adds exhaustive inline-byte checks and argument-conversion,
side-effect, callback, volatile and snapshot controls. `tlongtr` covers direct
long truth tests and zero/one widening, with signed controls.

Unsigned comparisons against multiples of 256 test the high byte for
register/computed operands. An unsigned byte load compared with an embedded
byte fold branches directly without widening and spilling both operands.
Nonescaping local pointers initialized once in the entry prefix can
rematerialize fixed global addresses in loops; reassignment, volatility,
address escape, conditional initialization and shadowing retain ordinary
paths. Profitability guards preserve existing compact named-load and
non-loop candidates. These changes reduce `tternarg` from 41.5345 to 26.8391
seconds. `tbytecmp` exhaustively checks comparison boundaries and byte folds;
`tfixptr` checks pointer rematerialization and its safety exclusions.

`tbytegen` checks all 65,536 word inputs, signed extension, nested operands,
and observable effects. `twidegen` checks every constant rotate count against
literal oracles, carry/borrow boundaries, live update results, alias/call
barriers, and volatile controls. Both have output and performance baselines.
The typed-expression fuzz runner now pairs each worker outcome with its seed
before reporting it, fixing a reporting exception after successful workers.

## Full-range square root (2026-11-16)

`sqrtf` now reduces positive finite arguments to `[1, 4)` before Newton
iteration and restores the scale afterward. This fixes both large arguments
(`sqrtf(1e4f) = 100`, `sqrtf(1e8f) = 10000`) and tiny arguments, including
subnormals, and restores `asinf`/`acosf` accuracy near ±1. Raw-bit
classification and a byte iteration counter offset the range-reduction cost.
The unchanged `tsqrtsp` test uses 44% fewer cycles with the same COM size.
`tsqrtrg` adds 1,323 checks across every normal exponent, subnormal powers
and significands, special values, and inverse-trig endpoints, with a new
performance baseline. All existing performance baselines remain unchanged.
The full and extended suites, diagnostics, and peephole fixtures passed in
both optimization modes with and without stack checking; the standard run
reported zero cycle-count or COM-size regressions.

## 16-bit div/mod fusion across switch cases (2026-11-16)

Div/mod fusion now requires both operations to be in the same basic block.
Previously, 16-bit operations with shared operands could fuse across exclusive
switch cases, leaving a case to read a temporary initialized only by another
case. For example, `100 % 7` could return a stale value instead of `2`.
Valid fusion within one block is preserved. `tdmcfg` covers signed and unsigned
switch cases in both operator orders, changing operands, conditionals, and
early returns; code-generation tests check that same-block pairs still fuse.
Validation: all 40 integer optimization tests passed. Strict full and extended
suites passed with and without stack checking (588 apps passed, 24 skipped
per run), along with diagnostics and peephole fixtures. Checked performance
baselines passed, and `tdmcfg` has a measured baseline. Apple Clang 21 matched
its expected output at `-O0`, `-O2`, and with UBSan.

## Heap allocation performance (2026-11-16)

`malloc` now starts at a conservative first-free hint, skipping the known
allocated prefix while retaining first-fit order. Free, coalescing,
heap trimming, and in-place realloc keep the hint valid. Programs without heap
allocation pay no startup cost. An isolated 1,000 × `malloc(16)` benchmark
dropped from 86,856,931 to 908,931 Z80 cycles (96× faster); 500 allocations
take 475,931 cycles. A follow-up removed eager hint maintenance on allocation
and heap-top growth, uses zero to represent a heap with no holes, and tightens
the fragmented-heap traversal. All workloads whose cycle counts regressed in
the initial hint commit now beat the allocator before that commit in both
optimization modes with the current compiler. Some linked programs still use
an extra 128-byte COM record for the hint code. Fragmented heaps still require
a first-fit search.
`tmallseq` covers sequential allocation, early-hole reuse, retained small
holes, coalescing, realloc absorption, shrink tails, and heap-top growth.

## Clang-oracle differential campaign (2026-11-13 → 2026-11-16)

A differential fuzzing campaign against Apple clang, started after the
miscompiles fixed by #219 and #220 showed that the unit-test corpus was not
catching serious wrong-code bugs. Every reproducer is defined C whose host
output does not depend on `int` width, proven with the local clang and clean
under ASan/UBSan; every fix was gated on the strict full+extended regression
suites with no performance-baseline regressions.

**Totals:** 69 bugs logged (BUG-001 … BUG-069), 67 fixed on `main` across
47 pull requests, 2 fixed upstream before they were reported. 53 came from
the first fuzzing pass (#274); 16 more surfaced as fixes removed the
generator's steering around known defects. ~60 reproducers were promoted to
permanent tests in `tests/` with host-proven baselines and checked
performance rows. Two proof-suite gate failures (#277, #280) were also fixed.
See [compiler-bugs.md](compiler-bugs.md) for current compiler follow-ups.

### Infrastructure

- **#274** `scripts/clang-oracle-fuzz.py`: integer and float program
  generators, host-clang oracle, reduction and `--off known` steering;
  `scripts/run-known-bugs.py`; `tests/known-bugs/` reproducers.
- **#275** `clang-oracle-testing` skill and the campaign's fix plan.
- **#221**, **#222** forced-regional MIR regression coverage; stale campaign
  assembly hashes repaired.
- Generators later gained `sizeof` emission, nested-block declarations,
  float update values and compound-assignment-through-pointer shapes as
  steers were removed (S2, T2, T3).

### Wrong code — nested-block (block-scope) local typing

Locals declared in nested blocks lost their declared type because block
declaration spans were replayed into the symbol table after the enclosing
statement had been lowered.

- **BUG-007** (#227) indirect call with a nested-block argument needing
  conversion failed `incorrect argument ABI type` or crashed — A1 #281.
- **BUG-025** (#245) `return x;` of a nested-block object was not converted
  to the return type — A1 #281.
- **BUG-031** (#251) nested-block 32-bit local stored to a 16-bit target
  wrote a garbage high byte — A1 #281.
- **BUG-008** (#228) negative constant assigned to a 32-bit nested-block
  local rejected — A2a #283, `tblkneg`.
- **BUG-004** (#225) 16-bit local initialised from `&&`/`||` then stored to a
  32-bit lvalue left garbage in the high word — A2b-1 #314, A2b-3 #329
  (byte logical PHI keeps its source type), `tlogblk`, `tlogbyte`.
- **BUG-015** (#235) nested-block pointer to a 32-bit object and nested-block
  `unsigned char` lost their declared type — A4 #328 (partial), A3 #331,
  `tptrblk`, `tblkbind`, `tblkcast`.
- **BUG-016** (#236) a local took the signedness of its initialiser instead
  of its declared type — E1 #306, `tinittyp`.
- **BUG-058** (#315) nested-block word initialised across signedness widened
  with the initialiser type into a 32-bit array — A3 #331, `tblkword`.
- **BUG-063** (#332) store through a nested-block pointer truncated a 32-bit
  value to 16 bits — T2 #335, `tblkstor`.
- **BUG-066** `sizeof` of a nested-block scalar local reported 2 — S2 #340,
  `tszblock`.
- **BUG-067** (#338) `sizeof` of an element, member or dereference of a
  nested-block local reported 2 — T3 #342, `tszderiv`.
- **BUG-068** (#339) `*q op= x` / `q[i] op= x` through a nested-block pointer
  to a 32-bit object added only the low word — T3 #342, `tptrcasg`.

### Wrong code — `++`/`--` and update expressions

- **BUG-003** (#224) `++`/`--` on a 32-bit array element computed in 16 bits
  and sign-extended — D1 #297, `tinc32a`.
- **BUG-044** (#264) `++`/`--` on a float was a no-op on a scalar and a
  16-bit integer increment on an element — D1 #297, `tflinc`.
- **BUG-021** (#241) `x++`/`x--` yielded the new value — D2a #300, `tpost16`.
- **BUG-023** (#243) `if (x++ > K) x = v;` left `x` as 1 when not taken —
  D2a #300, `tpostbr`.
- **BUG-010** (#230) cast or narrowing return of a 32-bit post-increment
  rejected — D2b #301, `tpost32`.
- **BUG-024** (#244) `if (x++)` in a loop tested the incremented value —
  D2c #305, `tpost8`.
- **BUG-041** (#261) value of a float `++`/`--` rejected — D2e-1 #321
  (update provenance, `tupdprov`), D2e-2 #337, `tfincval`.
- **BUG-056** (#299) float member-array update values negated as integers
  (latent) — D2e-2 #337, `tfnegupd`.
- **BUG-059** (#316) deferred float update arithmetic lacked the implicit
  integer-to-float conversion (latent) — D2e-2 #337, `tfupdcnv`,
  `tflbconv`.
- **BUG-014** (#234) 32-bit local with two definitions, incremented, then
  stored to a global: `missing direct MIR named-home offset` — B2a #292,
  `twincg`.
- **BUG-057** (#304) fused 32-bit increment used as an addition operand read
  a stale backend slot — M #311, `twincadd`.
- **BUG-009** (#229) `do … while (d < n)` nested in another loop never
  exited with 32-bit `d` — M #311, `tndwide`.

### Wrong code — PHI homes, liveness and stack slots

- **BUG-017** (#237) `x &= x` on an `unsigned short` parameter returned
  through a widening cast gave 0 — B3 #289, `tandself`.
- **BUG-026** (#246) `int d = a - b; return d * d;` read an unallocated
  slot — B3 #289, `tselfop`.
- **BUG-030** (#250) `for`-init declaration shared a slot with the enclosing
  block's locals — B1 #286, `tforhome`.
- **BUG-036** (#256) 32-bit local assigned in a loop and passed directly to
  a call kept its old value — B4 #293, `tlpcall`.
- **BUG-027** (#247), **BUG-038** (#258) local assigned in an `if … else`
  then updated lost the assignment when a loop / early return followed —
  C1 #313 (materialise word PHI edges for store-only fused adjustments).
- **BUG-029** (#249) 8-bit local and another variable assigned in opposite
  arms, then `(int)c + x` lost `x` — C2a #320, `tphiarm`.
- **BUG-037** (#257) `l = i;` copied a 32-bit loop counter after its
  increment — C2b #319, `twphicpy`.
- **BUG-052** (#272) folded `?:` on a 32-bit parameter accumulated into the
  parameter when it was assigned after the loop — C2c #317, `tphislot`.
- **BUG-019** (#239) unreachable nested-scope declaration after
  `return`/`break`/`goto` rejected — B2b #303, `tdeadblk`.
- **BUG-064** (#333) bounded recursion through a function pointer grew the
  stack without bound (promoted-local slot hole vs fused self-store) —
  T1 #334, `tslothol`.
- **BUG-020** (#240) after a `switch`, `v >= (param % k)` with a 32-bit
  parameter rejected — H #308, `tcmprhs`.
- **BUG-045** (#265) comparison against a negative float constant combined
  with another operand rejected — H #308, `tflncmp`.

### Wrong code — signedness, shifts and bit-fields

- **BUG-002** (#223) `unsigned char <<= unsigned char` not truncated to 8
  bits on return — E2-shift #309, `tbcshl`.
- **BUG-028** (#248) `>>=` on a `signed char` with an `unsigned int` count
  shifted logically — E2-shift #309, `tbcsar`.
- **BUG-013** (#233) unsigned bit-field not promoted to `int` as an operand
  — E2-bitfield #310, `tbfexpr`.
- **BUG-006** (#226) `/=`, `%=`, `>>=` on an unsigned bit-field with the top
  bit set stored the wrong value — E2c #324, `tbfcomp`.

### Valid C rejected — compound assignment and constant folding

- **BUG-011** (#231) compound assignment to a `char` array element inside a
  struct; **BUG-018** (#238) 32-bit value compound-assigned to a bit-field or
  16-bit array member element; **BUG-043** (#263) compound assignment to an
  integer lvalue with a float right operand — F #296.
- **BUG-012** (#232) unary `-`/`~` applied to `!` of a constant — G1 #295,
  `tconstun`.
- **BUG-033** (#253) constant divided by constant zero in unreachable code —
  G2 #302, `tconstdz`.
- **BUG-040** (#260) static float initialiser had to be a bare constant —
  G2 #302, `tflcini`.
- **BUG-042** (#262) float constant needing folding or a truth test rejected
  — G2 #302, `tflcnot`.

### Wrong code — floating point

- **BUG-046** (#266) `return` did not convert between `float` and a 32-bit
  integer — I1 #285, `tfltret`.
- **BUG-048** (#268) `(uint32_t)x` to float converted the signed value;
  **BUG-050** (#270) `(int32_t)(uint32_t)x` converted the unsigned value —
  I2 #287, `tflucast`, `tflscast`.
- **BUG-047** (#267) `f + (x * y)` dropped the product in several operand
  shapes — J #290, `tflmadd`.
- **BUG-049** (#269) `!f` was 0 for negative zero — J2 #291, `tflnot`.
- **BUG-055** (#294) variable-index store into a local float array in an
  `else` arm lost between nested loops — N #312, `tflidx`.
- **BUG-039** (#259) runtime `__fdiv` off by 1 ulp in about a fifth of cases
  — R1 #325 (normalise before rounding; helper 11 bytes smaller).
- **BUG-060** (#322) `%f` rounded exact IEEE bits to the wrong last decimal
  digit — F1 #330, `tfpround`.

### Wrong code — `sizeof`

- **BUG-061** (#323) `sizeof` ≥ 32768 sign-extended or divided as signed —
  S1 #326, `tsizhigh`.
- **BUG-062** (#327) small constant and runtime `sizeof` kept signed typing —
  S2 #340: `size_t` result in every form, with an AST proven-signedness
  demotion pass plus emitter and dccpeep recovery (param-only IX-frame
  elimination, `push hl / pop de` copies, exact `ex de,hl` liveness) so all
  baselines are non-regressing and 255 improve; `tsizesgn`.
- **BUG-069** (#341) `sizeof` of a multi-dimensional array struct member, or
  a partially indexed one, reported the innermost row — T4 #343, `tszmdim`.

### Runtime

- **BUG-065** a variadic function homed in IY corrupted its caller's IY
  (`va_list` frame shift) — S2 #340, `tvaiyhom`.
- **BUG-039**, **BUG-060** above are `DCCRTL.MAC` fixes.

### dccpeep

- **BUG-032** (#252) `small_const_incr_carry_skip` dropped `x + K` when the
  sum was then copied; **BUG-034** (#254) `cp8_to_bit3` turned `8 == v` into
  a bit-3 test; **BUG-035** (#255) `preserve_ix_word_signed_range` compared
  a 16-bit local with itself; **BUG-053** (#273) `pass_elim_dead_ix_stores`
  forgot an escape at an LS label — K #278.
- **BUG-054** (#288) byte local loaded from a global and used twice by a
  binary operator lost a live register — K2 #298, `tpephl`.

### Preprocessor and diagnostics

- **BUG-051** (#271) macro parameter named like a numeric suffix (`f`, `u`,
  `L`) substituted inside a constant — L #279, `tppsuf`.
- **BUG-022** (#242) a reused label name in a nested block hid
  `MIR emission is required` for later functions (exit 0, program hung) —
  M #311, `tlbreuse`.

### Fixed upstream before being reported

- **BUG-001** compound assignment of a 32-bit value to an 8/16-bit member,
  element or pointer target rejected; **BUG-005** nested-block divisor into a
  32-bit member zeroed the high word — upstream `34e35b3a`.

### Proof suite and CI

- **#277** compound-check-runner exact schedule rejected `main` in `cmpw4.c`
  after the bool-branch rewrite (cmp15ok/cmp4ok/cmp45ok controls failed);
  fingerprint and wave-45 audit baseline refreshed — T5 #344.
- **#280** `test_mir_compiler_mutations` intermittent exit 139 on macOS:
  the process supervisor spawned a `pwsh` runtime per supervised process;
  it now prefers `setsid`, then a direct `perl -MPOSIX` launcher — T5 #344.
- **#336** `ma.sh` runs `dccrtlstrip --strip-apps` like `dccmake` (fixes the
  m-posix CI job).
- Stale exact-schedule hashes found along the way were corrected rather than
  accepted: 39 campaign `BASELINE_SHA256` values (S2), five VLA schedules and
  the packed-record controls (T3).

### Withdrawn experiments (documented, not shipped)

- **A2c** #318 early lexical typing — changed 259 existing functions per
  mode and checked performance.
- **D2d** #307 float update provenance at binary consumers — dependent
  arithmetic still wrong; superseded by D2e-1/D2e-2.
- **A2**, **B**, **B2**, **D**, **E**, **G** — first root fix cleared only
  part of each cluster; split into the sub-clusters above.
