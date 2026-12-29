NON-BLOCKING ONLY

# Second review of landing 1 of the type table: the fix df246def for F1 and F7

F1 and F7 are fixed. I found no program with 255 or fewer structs that the parent compiles correctly and the head refuses,
no wrong code, and no difference with DCC_CTYPE_AUDIT=1.

## Findings

**R1 (parent has it too).** An anonymous struct inside a local anonymous struct still cannot use all 255 numbers. Each pass needs one spare
entry per level, and there is one spare.

    253 times struct Ti { char c; };
    int main(void){ struct { int a; struct { char c[3]; int k; } in; } o; o.in.k=3; o.a=1; return sizeof o+o.in.k+o.a; }

255 structs: parent and head both stop with "too many structs". With 252 in front (254 structs) both are right.
Siblings and a third level behave the same: the limits of parent and head are equal. Not a regression; the refusal is clear.

**R2 (announced BUG-381).** A 256th struct that did no harm in the parent is refused, for example 255 structs and then
`int f(struct {int z; char q;} *p);` or `struct {int a; char b;} f(void);` that nothing calls. Both have 256 structs. It is F2 of the first review.

**R3 (cosmetic).** At the limit, a program with an error in a local struct body can stop with "too many structs" before its other errors are
printed. Only programs with 256 structs or that are refused anyway.

## Can number 256 get out?

By reading: only `add_struct_def` hands it out, and only to a block-scope anonymous struct. With a body it is merged or refused right after
the body, before `make_struct_type`. A struct without a tag cannot name itself, and a further struct inside its body finds the table full.
The one way past the check is `struct` with neither tag nor body (`struct *a;`), which has already reported an error, so the compile fails.
The arrays indexed by the number (`struct_defs`, `bank_record_used`, `ids`) have room for it.

## What was measured

- 52 snippets behind 249 to 256 other structs, with and without -g, on parent, head and head with the audit: one or several local anonymous
  structs, nested, siblings, unions, for loops, inline functions, casts, sizeof, bounds, compound literals, typedefs, static locals, bit fields,
  enums and named structs inside, dead code, goto, parameters, prototypes, file scope; and 5 with errors in the body. Without -g the output
  is compared with that of 100 other structs, so a wrong number shows. Every program that the parent gets right with 255 or fewer is
  byte-identical in the head. Where the parent was wrong with 256 (`sizeof`, a bound, `?:` with two sizeof), the head refuses.
- 70 random mixes of three snippets around the limit (3 of them do not compile in the parent either): the same limit in parent and head,
  except three mixes. Counted by hand, those have 256 structs, which is R2.
- The F7 programs and a larger one with tags and enums in parameter lists and bounds, with and without -g: parent, head and audit are the same
  in output, diagnostics and exit code.
- 150 new mutated programs with -g (15 compile): no difference in head or audit.
- All of tests/*.c and tests/diagnostics/*.c with -g: no difference in head or audit, except too-many-structs.

## Not checked

No program was run in an emulator, so tstru255 and bug382 were not run and their baselines not confirmed. No sanitizer build. prepush and
check-compile-scaling.py were not run, and compile time was not measured again: ordinary compiles gain only two comparisons per struct.
F3 to F6 and F8 are deferred; I only checked that they are written down in types-design.md. They are all there, with BUG-382; the equal
hashes of array(t, c) and array(t + 1, c - 31), a remark under F8, are not.
