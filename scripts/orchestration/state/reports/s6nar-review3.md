NON-BLOCKING ONLY - 2dc20f64 (with a5ef14e9; parent for comparison: main 5ab2f434)

No valid program was found that is right on main and wrong, rejected or crashing on the branch. All programs of the
two earlier reviews are right. The audit below found no rule of the reworked proof that breaks its invariant. It found two
faults in the other proof of the file (narrow_for_counter_is_byte_safe), which these commits do not change;
main has them too.

## The audit

"Private" is a member that is not `shared`. A member is private only if it is an automatic object, not volatile, not a
parameter, not a _Bool, and not named outside the window. Its address cannot be taken inside the window either (E1), so
only statements of the window change it. "Shared" is every other member.

Two invariants carry the proof:

- **I1, at every moment:** every member is not negative, and is at most 255 if it is marked needed. It holds by induction over the
  writes: each write keeps it if all members hold it before. For that every write must be met (W1), also for shared members;
  time and order do not matter, so recursion and longjmp do no harm.
- **I2, at one place:** a member has a lower bound K (a fact), or lies in the range of its loop. It holds only where the
  walk stands, so it needs a private member, or a type that gives the bound by itself.

### What decides who is a member

| Place | Relies on | Shared members | Private members |
|---|---|---|---|
| narrow_is_one_object | names stand for objects | all uses in the tree have one symbol, else refused; holds for both. Uses in the text of declarations: see E2 | the same |
| symbol is NULL (not resolved) | - | counted as private. Reached only by an enumerator that a later block redefines (value checked, D1) and by unused names. An object without a symbol has type void, so any write but 0 is refused | - |
| narrow_is_shared, before and after the window | text between declaration and window, and the rest of the block if the window is nested; a macro there counts as a mention | - | also right for loop headers, do conditions, goto and switch around the window |
| decl_pos 0 or behind the window start | declared inside the window | - | then E1 and E2 see every use |
| D1 dependency: enumerator | value 0 to 255 | constant | constant |
| D2 dependency: parameter, static or global declared outside | I1 without seeing all writes | only an unsigned byte or a _Bool: the type gives I1 | - |
| D3 dependency: local declared outside | I1 at the start of the window | unsigned byte or _Bool by type; others are refused, as they are named outside | initializer 0 to 255 or none, and no use outside |
| D4 static declared inside the window | all writes are in the window, start value 0 or a checked initializer | I1 by induction, over calls too | - |
| D5 block extern | other code writes it | refused as a source, unless an unsigned byte or _Bool | - |
| 16 members, 16 dependencies, 48 writes | nothing is lost silently | a dependency that is dropped is no member, so its bound is refused; the other limits refuse | the same |

### What accepts a write

| Place | Relies on | Shared members | Private members |
|---|---|---|---|
| W1 nseen == narrow_count_writes | every assignment, ++ and -- of a member in the tree was accepted by a rule | needed for I1 | needed for I1 and I2. No rule adds to nseen without a write of the count |
| E1 narrow_name_escapes | no pointer to the member from inside the window; arrays: no use but a[i] | the same | the same |
| E2 ast_decl_span_may_write, ast_compound_literal_names | text that is not in the tree writes nothing, takes no address, gives no start value over a byte | the same | the same |
| plain `X = V`, chains | I1: V within the limit of the type, and 255 if needed | value only, no order: holds | holds |
| value of a chain `X = Y = V` is V | Y can hold V: 255 fits Y, or V is a small constant | the value of an assignment is the stored value, not a new read: holds | holds |
| `_Bool = V` not checked | the type gives 0 or 1 | holds | - (a _Bool is always shared) |
| `X--`, `Y = X--`, `Y = --X` | I2: a fact X > K, K >= 0 | never has a fact, so refused | holds; X only gets smaller |
| `for (..; X < K; X++)` | I2: X < K still holds at the step | counts[] is needed: an unsigned byte or _Bool stays in range by type; others are refused | no write and no entry from outside in the body; K <= 255 and within the type |
| `while (--X)`, `while (X--)` | I2: X > 0 on entry; X is not 0 at the step | counts[] as above | the statement just before sets X > 0; no write, no entry into the loop; for `X--` nothing outside the loop names X |
| X++, compound assignments, `a[i]++`, a write in a condition, call, index, return or initializer | - | refused (FAIL or not in nseen) | the same |

### What concludes a bound

| Place | Relies on | Shared members | Private members |
|---|---|---|---|
| literal | value | - | - |
| member, element of a member | I1 | holds | holds |
| `+`, `*` | I1; clipped, so no overflow in the compiler | holds | holds |
| `/`, `%` | neither side negative | I1 holds at every read, also if the two reads differ | holds |
| `X - K` | I2: a fact X >= K | no fact, so refused | holds; the fact is a copy taken at the statement |
| call without arguments | the callee proved alone, its type can hold the value; the symbol is the function | no member of the caller is used | the same |
| limit of an unneeded member | narrow_type_max, or 255 for a needed one | holds | holds |
| narrow_mark_needed | a member not marked may be over 255; its bound of 255 is then wrong, but only its sign counts | words: an overflow is undefined; unsigned, long: marked. 12,000 random functions agree | the same |

### Facts and guards

| Place | Relies on | Shared members | Private members |
|---|---|---|---|
| `X = literal` | I2 after the statement; over 32767 no fact | not recorded | holds; a constant that does not fit the type refuses the proof |
| a decrement lowers a fact by 1 | a fact was there | none there | holds |
| guard `X > K`, `K < X` of while and for | the condition was just true | not recorded | holds; dropped if the body writes X, and in a third clause also after a jump into the body |
| end of if, do, switch, loops, comma | names written in the statement lose their facts | - | holds |
| label, case, default | all facts dropped, also after a statement that contains one | - | holds; a goto into a loop, an else, a nested switch tried |
| setjmp | a jump back | static and volatile are shared | an automatic object changed since setjmp has no defined value; an unchanged one still has its fact |
| table of 8 facts | a full table only loses facts | - | holds |

### The second proof: narrow_for_counter_is_byte_safe (not changed)

It takes a plain int that is used only as a loop counter. A volatile int is not offered to it, and the counter is
automatic, so recursion and longjmp do no harm. Two of its conditions are too weak, on main too:

1. A jump into the loop from behind it. The single loop is not checked for labels:

       int c, t;
       int f(void)
       {
           int i;
           c = 0; t = 0;
           for (i = 0; i < 254; i++) { x: t++; if (t > 1200) return -1; }
           if (c++ < 3) goto x;
           return t;
       }

   clang 257, main and branch 511: i goes on from 254 to 256.
2. A compound literal that writes the counter or takes its address. narrow_name_modified_in does not see its text:

       for (i = 0; i < 20; i++) { s = (struct S){ i = i + 256, 2 }; t++; if (t > 700) return -1; }

   One turn on clang, 20 on main and branch. The same with `(struct S){ &i }; *s.a += 256;`.

Suggested fix: refuse if narrow_counter_has_jump(for_node->d), and use narrow_name_escapes or ast_compound_literal_names for the loop,
as the first proof does. Please record them (or fix them) as a new bug.

## Suggestion, not needed for correctness

A member whose symbol is NULL is taken as private. Nothing reaches this wrongly today, but `symbol == NULL` could count as shared and
not `counts`, so that a later change to the binding cannot open a hole.

## Compile time and tests

- The flag costs nothing that can be measured. Main / branch in seconds at 100, 200, 400: blocks with a decrement 0.151/0.105, 0.131/0.221,
  0.566/0.829; without 0.042/0.048, 0.153/0.172, 0.280/0.350; n functions 0.058/0.112, 0.120/0.188, 0.236/0.388.
- Existing tests: only tcaslv and tqsort have other code than main, both approved, with the sizes of 444fea0c. The others that
  differ are the new tests tlateext, tnaralia, tnarelem, tnarflow, tnarname.

## What was run

- h1 to h10 and k1 to k3 of the earlier reviews (about 480 functions): none right on main and wrong here. `unsigned while`
  of h10 differs from clang because of the 16-bit int; the branch is right. The five report programs are right.
- New by hand: k4 to k11, about 140 functions, one or more per row of the tables. Wrong on both: the two faults above, one that
  dcc rejects (an enum defined in a cast), and `a[f(-7)] = s`, where the order of evaluation is open.
- gen10.py 1001 (gen8 with static, volatile, unsigned and signed byte loop counters, recursion that sets them) and
  gen10b.py 1002 (the same without pointers, close to gen7), 200 programs each: 304 right on both, 71 repaired, 25 with no result on the host.
  30 of them also with dccpeep: none worse.
- gen8 801 again, 300 programs: as before, 190 right on both, 79 repaired, 30 without a result on the host, 1 invalid.
- gen9.py 901 and 902: 12,000 functions with two or three assignments of mixed types (8 types, + * / %, constants at the limits),
  compared with the same compiler and -fno-narrow: 135 repaired; one differs on both, and it overflows an int16_t.
- With an instrumented copy: the proof really succeeds in these programs (1250 times over the 200 programs of 1001).

Not tested: the test suite, prepush, other hosts, a sanitizer build, separate modules.

Programs and scripts: /home/dave/dcc-wt/scratch-rv-s6nar/s.
