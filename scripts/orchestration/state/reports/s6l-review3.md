BLOCKING - ef926359 (parent for comparison: main 17b23f56)

Both blocking programs of review 2 and its 8 chained-assignment crossings are repaired, and so is
every form of its list. Two other valid programs are right on main and wrong on the branch, with
and without the peephole optimizer. Both come from 8f7042d3, which lowers the fact about a name at a
decrement where main forgets it; review 2 missed them.

## BLOCKING 1: a _Bool keeps the constant that was assigned, not the value it holds

    int g(void)
    {
        register int r;
        _Bool b;

        b = 5;
        b--;
        r = b - 3;
        return r;
    }

Right is -3 (clang, main); the branch returns 253. The same with `int a[3]` and `a[1] = b - 3`.
narrow_seq_update_facts notes "b is 5", but b holds 1. Without the decrement (`b = 5; r = b - 3;`)
main is wrong too. ef926359 lets every write to a _Bool pass, so the limit of the type no longer
refuses the 5.
Suggested fix: keep no facts about a _Bool, for example by treating it as `shared`.

## BLOCKING 2: `while (r--)` leaves -1, and a declaration reads it

    int f(int n)
    {
        register int r;
        int m;

        m = 9;
        m--;
        r = m;
        while (r--)
            n++;
        {
            int q = r;
            n += q;
        }
        return n;
    }

f(1) is 8 (clang, main); the branch returns 264. The rule that nothing else may read the counter
counts names with narrow_count_name, which does not see the text of a declaration. All of these
readers fail: `int q = r;`, `int16_t q[1] = { r };`, `for (int q = r; ...)`, `int q = r + G;`.
With `r = 9;` in place of `m = 9; m--; r = m;` main is wrong too, so this form is the more common one.
Suggested fix: refuse `while (X--)` if a declaration of the scope outside the loop names X. A
compound literal that names it is refused already.

## BUG-378 and other emitter patterns

- The four use counts in mir_match_local_constant_byte_store repair all programs found. They
  come from the use cache when it is active.
- 1200 random programs of a new generator (gen5.py, seeds 501 to 504: small functions with a label,
  a loop or a switch, constants and chains stored to byte and int arrays, several reads) were ALL run
  against clang, also those with equal code: all right on the branch, 286 of them wrong on main.
- Read, not proved: of the patterns in the main emit loop that jump over instructions,
  mir_match_indirect_incdec checks all uses, mir_direct_indirect_store_constant and
  mir_direct_named_byte_store_constant count uses. mir_runtime_stride_store_match has no check, but it
  needs a store of two bytes and a function with a runtime stride, so an object that is newly kept in
  bytes cannot reach it. It may deserve the same check; no wrong program was found for it.
  The other matchers (142 in the file) were not read one by one.

## Not blocking

- No existing test is larger where main is right: of 945 only tcstbyte, tnarenum, tnarinit and
  tnarname are larger (4, 6, 12 and 2 instructions), and tnarflow does not compile on main. The 680
  forms: 48 differ, all wrong on main and right here.
- Compile time, 100, 200 and 400 names (the host was busy, so only the ratio counts):
  register ints 0.215 1.094 7.146 s against 0.169 0.838 5.277 s; plain ints 0.153 0.661 3.736 against
  0.133 0.635 3.526. Twelve names around 30 nested ifs or 28 loops: at most 2 times main. No worse class.
- DCC_BIND_AUDIT=1: no message. No crash.

## What was run

- 600 programs of gen3.py (931, 932), 300 of gen2.py (933), 300 of gen.py (934): generated code
  compared, and every program with other code run against clang. None is right on main and wrong here;
  35 to 73 per run are repaired. Wrong on both: 4 of gen3 and 6 of gen.py and gen2.py. Two of gen3 are the
  _Bool of BLOCKING 1, two depend on the 32-bit int of the host (right on both once the uint16_t locals are
  int32_t). Five of the other six print the value of an enumerator, which fits BUG-377; the sixth was not looked at.
- 216 crossings of chained assignments, 264 programs of the earlier reviews (wrong: only
  `a[1]++`, `a[1]--` and `--a[1]`, BUG-376), 79 new ones by hand.

Not tested: the test suite, prepush, `-g`, separate modules, other hosts, a sanitizer build.
