# Appendix: compiler architecture

This appendix describes the DCC C Compiler toolchain: the compiler `dcc`, the peephole
optimizer `dccpeep`, the runtime size reducer `dccrtlstrip`, and the assembler
and linker - either the host-native
[`m80c`](03-utilities.md#native-assembler-m80c)/[`l80c`](03-utilities.md#native-linker-l80c),
or the Microsoft `M80`/`L80` originals running under `ntvcm`.

!!! note "Host-resident tools"
  `dcc`, `dccpeep`, `dccrtlstrip`,
  [`m80c`](03-utilities.md#native-assembler-m80c), and
  [`l80c`](03-utilities.md#native-linker-l80c) run on Windows, macOS, and
  Linux. They never run on a Z80. They emit Z80 assembly text and CP/M
  `.COM` files that run under CP/M-80, for example via the `ntvcm` emulator.
  [`m80c`](03-utilities.md#native-assembler-m80c)/
  [`l80c`](03-utilities.md#native-linker-l80c) are clean-room,
  LINK-80-object-format-compatible
  reimplementations of `M80`/`L80` with unbounded host memory instead of
  CP/M's own 64K tables - large `nopeep` builds can exhaust real `L80`'s own
  in-emulator linking workspace well before the target program itself would
  not fit; [`l80c`](03-utilities.md#native-linker-l80c) has no such ceiling.
  They are the default; pass
  `dcc-use-emulated-m80=true`/`dcc-use-emulated-l80=true` to `dccmake` to use
  the real `M80.COM`/`L80.COM` under `ntvcm` instead, e.g. to cross-check
  output.

  The compiler implementation is portable C11 host code built by modern Clang,
  GCC, or MSVC. That implementation language is independent of `dcc`'s C89
  base language and selected C99/C11 additions for the 16-bit Z80 target.

## The toolchain at a glance

A single `.c` file becomes a CP/M `.COM` executable through a short pipeline.
Each stage has one job and hands a text or object file to the next:

```mermaid
flowchart TB
  SRC["C source"] --> DCC["dcc<br/>AST → MIR → Z80 assembly"]
  DCC --> PEEP["dccpeep<br/>optional assembly optimization"]
  PEEP --> APPSTRIP["dccrtlstrip<br/>remove unreachable app blocks"]
  APPSTRIP --> APPASM["m80c<br/>assemble application"]
  APPASM --> APPREL["app.REL"]

  RTL["DCCRTL.MAC<br/>full runtime"] --> STRIP["dccrtlstrip<br/>keep referenced routines"]
  APPSTRIP -. runtime references .-> STRIP
  STRIP --> RTLASM["m80c<br/>assemble reduced runtime"]
  RTLASM --> RTLREL["RTLMIN.REL"]

  APPREL --> LINK["l80c<br/>link application + runtime"]
  RTLREL --> LINK
  LINK --> COM["CP/M .COM executable"]
```

| Stage | Tool | Input | Output | Role |
| --- | --- | --- | --- | --- |
| Compile | `dcc` | `.c` | `.MAC` | Parse typed AST, lower and verify MIR, then select Z80/M80 assembly |
| Optimize | `dccpeep` | `.MAC` | `.MAC` | Local peephole rewriting of the asm |
| Reduce application | `dccrtlstrip` | All app `.MAC` files | Rewritten app `.MAC` files | Remove functions, initialized objects, and module BSS objects unreachable from the final program entry |
| Reduce runtime | `dccrtlstrip` | `DCCRTL.MAC` + app `.MAC` | `RTLMIN.MAC` | Keep only the runtime routines the app references |
| Assemble | [`m80c`](03-utilities.md#native-assembler-m80c) | `.MAC` | `.REL` | Object code (relocatable); `dccmake` uses native `m80c` by default |
| Link | [`l80c`](03-utilities.md#native-linker-l80c) | `.REL` files | `.COM` or `.LIB` | Resolve symbols into a CP/M executable or fixed-address bank-1 library; `dccmake` uses native `l80c` by default |

The `dccpeep` stage is optional (`dccmake dcc-peep=false` skips it).
`dccrtlstrip` first
computes whole-program reachability across all final application assembly
modules, then uses the reduced application to select runtime blocks.

## Compiler shape: front end, AST, and MIR

DCC C Compiler is an **AST/MIR compiler**. The recursive-descent front end
builds typed AST nodes for function statements and expressions. Those transient
nodes lower into one persistent MIR function before the AST arena is reused.
Production function assembly is emitted from generated MIR candidates.

Top-level declarations, global initializers, strings, and data/BSS placement
remain table-driven because they are not function-body instructions.

```mermaid
flowchart TB
  SRC["C source"] --> FRONT["Front end<br/>preprocess, parse, build typed AST"]
  FRONT --> MIR["Persistent MIR<br/>lower statements and record metadata"]
  MIR --> ANALYZE["Prepare MIR<br/>repair metadata, check structure,<br/>build CFG, promote objects, transform values"]
  ANALYZE --> VERIFY["Verify dominance<br/>independent reachable CFG + PHI-edge checks"]
  VERIFY --> ALLOCATE["Plan baseline allocation<br/>solve liveness, assign homes and spills"]
  ALLOCATE --> SELECT["Select generated Z80 candidate<br/>try exact structural schedules first"]

  SELECT -- exact match --> ASM["Selected .MAC function body"]
  SELECT -- exact declines --> GENERAL["Build generated alternatives<br/>rollout, homed, regional, spilled"]
  GENERAL --> COST["Choose alternative<br/>candidate-specific allocation + mir-v1"]
  COST --> ASM

  ALLOCATE -. optional reports .-> SHADOW["Diagnostic shadow models<br/>target constraints + sparse schedule"]
```

| Classic phase | DCC C Compiler implementation |
| --- | --- |
| Preprocessing / lexical analysis | Integrated macro engine and `next_token` lexer in `dcc_preproc.c`; `dcc_pp_expr.c` evaluates conditional directives |
| Parsing | Recursive descent builds typed AST nodes against live symbol/type tables |
| Intermediate representation | Persistent per-function MIR with virtual values, typed memory, calls, labels, branches, PHIs, VLA operations, and aggregate copies |
| MIR analysis | Deferred metadata repair, structural checks, CFG construction, object promotion, independent dominance verification, liveness, baseline register homes, and spill-slot planning |
| Instruction selection | Priority exact machine schedules, followed by general rollout, homed, hybrid/regional, and spilled CFG candidates |
| Profitability | After exact scheduling declines, `mir-v1` compares generated alternatives using machine instructions/bytes, helper/frame/spill costs, moves, branches, and loop weighting |
| Machine-dependent cleanup | Standalone `dccpeep` fixpoint optimization over the selected assembly |

### Transient AST, persistent MIR

AST nodes retain C result type and effective operand type, so integer
promotions, pointer scaling, long/float operations, bit-fields, and lvalue
widths are decided before lowering. The MIR keeps those decisions after the AST
arena is reset.

MIR uses virtual values rather than source-register claims. Its instruction
set represents constants, parameters, loads/stores, address/member/index
formation, unary/binary operations, call-site-tagged arguments and calls,
aggregate copies, labels, branches, jumps, edge-specific PHIs, returns, and VLA
stack save/allocate/restore operations.

Late integer normalization is evaluated after the existing boolean alternatives
as a separate generated candidate against the best incumbent, so
repairing constants or narrowing a shift cannot silently disable a profitable
exact schedule. Constant trees use target-width arithmetic (16-bit `int`,
32-bit `long`), including signed division, remainder, comparisons, and shifts.
A bounded consumer-demand proof can replace a wide right shift followed by a
word conversion with an unsigned word shift when every observable use needs
only bits available in the low word. For word right shifts by 4--7, an
eight-bit-only result uses left shifts followed by high-byte extraction instead
of repeated word shifts. Byte stores propagate eight-bit demand through integer
casts and direct named-byte reloads, avoiding unobserved sign/zero extension.
Boolean conversions, unknown
uses, calls, and PHIs conservatively require the complete value; volatile loads
retain their width. Full debug retains the original location-preserving forms;
line debug remains release-identical.
Constant word shifts by 8--15 operate only on the surviving byte, with sign
extension for signed right shifts. Left shifts use accumulator doublings;
unsigned right shifts by 12--15 use rotates and a mask, and signed right shift
by 15 extracts the sign directly. Shared emitters and parameter-only schedules
use the same reductions. The peephole optimizer folds XOR with a saved,
byte-shifted copy into a direct byte update. It preserves DE unless CFG liveness
proves that temporary dead; accumulator and final flags remain equivalent.
The normalized candidate must not increase estimated machine bytes, emitted
instructions, weighted cycles, or helper costs. Boolean-PHI alternatives retain
their separate admission policy.

Another costed alternative combines adjacent nonvolatile byte stores of a
16-bit integer's low and high bytes into a native little-endian word store.
It preserves byte order and permits unaligned addresses. Both source slices
must use the same value, and no load, call, memory mutation, or control-flow
boundary may intervene. Shared expression uses remain live. Volatile
destinations and bit-fields retain their original byte accesses.

A further alternative removes explicit width conversions that only feed an
indirect-store value, a shift count, a non-shift binary operand of the
conversion's own width (not a 16-bit division or remainder) or a 2-byte return
value. The emitters already extend such an operand by its own type, and a
conversion left between a constant and its consumer breaks the spilled
selector's adjacency-based forwarding, which then spills the operand to a frame
slot. A byte promoted this way must be a normalized byte, because typed byte
arithmetic can leave debris in the high byte. Unlike the alternatives above,
this one is admitted by exact path dominance rather than by the cost model:
both streams are refined and jump-threaded, cut into segments at the MIR block
labels, and the candidate is accepted only when the T-states of its own
instructions on every path to every successor are no more than the
incumbent's, its calls match one to one, and it is no larger. The guarantee is
exact for the instructions' own T-states and bytes in the stream without
`dccpeep`. A call to a runtime helper is charged its fixed cost and matched by
text, so helper time that depends on operand data (`__lmul` and the other
multiply and divide helpers) is not modelled: swapping the operands of a
commutative multiply can cost or save cycles depending on the data (measured
over about 600 generated programs: -0.21% in total without `dccpeep`, 1 of 601
slower). With `dccpeep` the effect is covered only by measurement and by
declining a candidate with more instructions (8 of about 603 programs slightly
slower, worst +0.4%; no checked-in perf row regresses). Scheduled-machine and
exact-kernel streams are never compared.

The last alternative folds a 16-bit to 32-bit widening into the 32-bit add it
feeds when the widening is the add's right operand and the only instruction
between it and the single-use computed left operand (a binary operation or a
call), as in `(unsigned long)q * 1000UL + (unsigned long)r`. The widening would
keep the left operand out of DE:HL, so the selector parks it in a frame slot
and adds through a reload and a carry handoff; folded, the add widens the
narrow operand by its own type (zero- or sign-extension, as the conversion did)
and keeps DE:HL live. The fold is not always a win (a signed widening folded
into `v * 10 + c - '0'` lost a byte-narrowed specialisation), so the folded
function is adopted only when the normalized-candidate dominance test and the
generated-stream comparison both accept it.

Word quotient/remainder pairing also admits equal constants and stable reloads
of nonvolatile, non-escaping frame objects. Reciprocal proof metadata preserves
the original operand lifetimes rather than coalescing SSA values. The first
operation computes both results; a future result can be stored early only when
its sole destination is a private word object with no intervening observers or
mutations. Other future results retain a spill slot. Signed division still uses
signed helpers; negative dividends are not assumed impossible from source
intent alone.

The fastcall `memcpy` helper returns the original destination in HL and the
advanced destination in DE. When its C return is unused, a following byte-pointer
addition can reuse DE if destination and count are proven equivalent and all
intervening expressions are disposable. Observable returns, scaled pointers,
volatile counts, and possibly aliased reloads retain ordinary lowering. This
avoids reloading and adding the projection output pointer without changing the
public `memcpy` contract.

Final peephole byte-store cleanup handles stack and exchange transfers with
signed, zero, or absent extension. CFG liveness protects live D, accumulator,
and flags; zero/absent extension does not require dead flags. The instruction
effect model recognizes `xor a` as defining, not reading, the old accumulator.
Indexed byte loads retain their direct-to-DE transfer when extension is absent,
preserving the original high byte when D is live.

Address-chain retirement distinguishes spilled rematerialization from homed
address computation: a homed base remains live unless all downstream accesses
can bypass it. Constant absolute byte stores can use the accumulator directly
without clobbering live register-pair homes. In CFGs this requires a disposable
nonzero member-address chain; index-only stores retain their existing path so
peephole can fuse them with preceding bulk operations.

### One production body walk

`dcc_func.c` performs one production metadata/MIR walk for each function.
Declarations are represented by stable placeholders because parser replay may
discover initializers, renamed C99 loop variables, strings, inline temporaries,
or VLA scope events after surrounding statements have already lowered.
`dcc_ast_metadata.c` and `dcc_ast_stmt_meta.c` fill and position those events
without generating a second assembly body.

This separation is load-bearing:

- declarations, scopes, VLA exits, labels, diagnostics, and debug events have
  explicit non-emitting owners;
- statement evaluation occurs once;
- initializer side effects cannot be duplicated by metadata replay;
- every production function body reaches instruction selection as verified MIR.

A block-scope or `for` declaration is resolved once while its statement's AST
is built, before the replay installs it. The result is a bind-overlay view
(`decl_fill_sym_view`, `dcc_declarator.c`): a `Sym` that carries the declared
type, array shape and qualifiers, with `is_view` set, no frame slot (offset 0)
and no entry in `locals[]`. A generation-pass identifier with a usable local
declaration record binds `n->sym` to that live view (or real local), so its AST
build consumes the declaration's identity rather than re-guessing its name.
Struct-typed objects, enums, redeclarations and the name-keyed barrier classes
keep the old path for this milestone.

A view answers type questions for an identifier the replay has not reached; it
is never an object. `mir_object_eligible` rejects it, so it gets no MIR object,
and `mir_get_object` does not count its register flag. An aggregate call assigned
to a view-bound identifier takes the destination from the replayed symbol of
that name instead (`find_sym`), because the view's offset is not the slot's.
`mir_inline_ident_symbol` and `mir_match_inline_postincrement_store` decline a
view, since it never names a symbol an inline body or a post-increment store can
use. `mir_ident_resolve` serves two contracts. `mir_ident_symbol` answers
"which object" (frame slot, store destination, replay state) and declines a
view, so an unreplayed block-local answers NULL and its name keys the object.
`mir_ident_metadata_symbol` answers "what type and shape" and also returns the
view, which keeps `*(p + 3)` on a block pointer that hides a global array at the
pointer's element size. A one-byte view behind a hidden outer symbol is the
exception: that use keeps the deferred type the declaration's replay repairs. A
third mode, used by `++`/`--`, takes a one-byte view only inside a for-loop step
(`mir_for_step_depth`), so a byte update elsewhere stays deferred and its
narrowing is fixed up at the replay.
Block-local narrow updates and typed pointer index scaling now lower through
this typed binding, the same dialect function-scope code uses; the old deferred
block path could be smaller. The accepted `tcommbk`/`tfzscp2` residual rows are
listed in `CHANGELOG.md` alongside the other flip rows.

A function-body local keeps its source spelling as its MIR name, which an
earlier use of the same name for a file-scope object would share (a C local's
scope starts after its declarator). `note_outer_use` records, per function, the
earliest source position at which the generation pass bound an identifier to
each file-scope symbol. The position matters: the lookahead of an earlier
declaration builds later statements before the later local exists, and those
bindings are not uses that precede it. When a body-level declarator reuses a
name whose earliest use lies before the declarator, `enter_block_decl_rename`
gives it the internal name `name#b0#<n>` (block 0 is the function body), so the
earlier uses stay keyed to the file-scope symbol and the later ones to the
local. A function without such a use keeps every name unchanged. The MIR object
lookup does not apply its stem fallback to a `#b0#` name, because a body-level
local has no declaration span to keep it apart from a same-named local of a
nested block. A function-body rename (`name#b0#<n>`) loses stem characters,
never the suffix, when the name is too long for the 63-character buffer; a
nested rename (`name#b<id>#<n>`) does the same for names of 62 or 63
characters, whose plain spelling would lose `#b` and equal the outer name.
Shorter nested names keep the plain spelling (the inliner's global-binding
checks, `tinlcap5` and `tinlcap6`, are written against it). Debug names are the
internal name cut at the first `#`; a symbol whose rename cut stem characters
carries its exact source spelling in `Sym::debug_name` (and
`mir.debug_decl_names` for the `;@dcc-loc` lines), so the debugger sees the
full name. Nested same-name shadows of exactly 61 characters still share one
internal name, as before.

### Verification, promotion, and allocation

Structural verification checks operand/object bounds, labels, definitions,
PHI references, call identities, and known argument ABI types. After object
promotion and semantic transformations, `dcc_mir_verify.c` independently
reconstructs the instruction CFG and computes an immediate-dominator tree in
reverse postorder, using storage linear in the MIR size.

Every ordinary value use on a reachable path must be dominated by its
definition: execution cannot reach the use without first passing the
definition. PHIs define their results at the logical block entry, even when
they appear later in the instruction array; each input must dominate its
corresponding incoming edge. Argument records and their values must dominate
the matching call. Unreachable paths impose no dominance requirement, but
their IDs and references still undergo structural checks. This non-mutating
check runs before allocation and candidate emission and cannot be disabled
through an environment setting.

Object promotion reuses agreeing reaching definitions or constructs a valid
two-predecessor PHI. It distinguishes an **undefined entry value** from an
**unreached dataflow state**: a definition discovered only on a loop backedge
cannot supply the function-entry path. Undefined values and unresolved joins
remain memory operations. This does not make reading an uninitialized C local
defined behavior; it prevents that read from being represented by an invalid
SSA value. Exact schedules account for the corrected NOP positions where
unnecessary loop merges no longer produce PHIs.

After verification, backwards liveness treats PHI operands as incoming-edge
uses and keeps call arguments live through the matching call-site ID.

Allocation assigns lifetime homes in HL, DE, BC, or callee-saved IY, with
deterministic spill slots when pressure or ABI constraints require them.
Call-crossing ordinary values may use only IY. Fixed Z80 operand/result
registers are boundary constraints, so the emitter inserts moves rather than
precoloring a value for its whole lifetime.

The MIR analysis pipeline computes a baseline allocation and retains its liveness matrices
for selection. Candidate construction may then derive and measure a different
allocation plan: lazy-parameter and regional candidates, for example, save the
baseline homes and spills, recompute them for that candidate, and restore the
baseline before the next attempt.

### Generated-only candidate selection

Every candidate writes to its own temporary stream. A declining selector cannot
leave partial text in the next candidate. Production first tries:

- exact `scheduled-machine-cfg` kernels with complete structural proofs;
- the compact `general-rollout` scalar DAG for eligible straight-line functions;
- `homed-scalar-cfg`, including hybrid and regional-home variants;
- the general `spilled-scalar-cfg` emitter.

An accepted exact schedule has priority. When exact scheduling declines, the
selector establishes a complete generated incumbent from the rollout or general
CFG candidates, then `mir-v1` may compare that incumbent with homed,
lazy-parameter, hybrid, regional, and spilled variants. The policy compares
only generated MIR candidates.
AST construction, MIR verification, and generated-only body emission are
unconditional. `DCC_MIR_REQUIRE_COMPLETE=1` and `DCC_MIR_REQUIRE_EMIT=1` request
strict completeness and emission-failure diagnostics for proof campaigns;
they do not enable an otherwise optional backend. `DCC_AST_DUMP=1` and
`DCC_MIR_REPORT=1` dump the active intermediate representations to stderr.

Proofs are deliberately conservative. Unknown, recursive, cyclic, volatile,
aliased, or unsupported shapes decline an optimization, not MIR emission.

### Refactor validation

For behavior-preserving front-end or metadata refactors, compare raw compiler
output and diagnostics before and after, then run the CP/M suite. For MIR
selection changes, compare stack and no-stack census snapshots, run every app
whose generated hash or metrics changed in peep and nopeep modes, and finish
with strict full+extended stack and no-stack runs.

## Compiler Features

The DCC C Compiler is intentionally small, but the compiler front end still provides a
user-facing feature set around diagnostics, C89/C99 compatibility extensions,
target-model checks, and size-oriented dead-code elimination in the generated
program.

### Error messages by category

Compiler diagnostics are emitted through `dcc_diag_emit.c`. Each diagnostic is
assigned a stable `DCC-E####` code, reported with the source file and line, and
prints the original source line with a caret when the compiler has an exact
token position. The compile-fail diagnostic tests under `tests/diagnostics/`
lock these messages and carets against exact baselines.

| Category | Code range | Examples |
| --- | --- | --- |
| Lexical errors | `DCC-E0101`-`DCC-E0103` | unterminated comments, character constants and string literals |
| Name lookup | `DCC-E0201` | undeclared identifiers |
| Preprocessor and include handling | `DCC-E0301`-`DCC-E0345` | malformed or too deeply nested `#include`, unknown directives, unmatched `#elif`/`#else`/`#endif`, malformed `#if` expressions, malformed `#define` names and parameter lists, `#` and `##` misuse, malformed `#line`, over-long macro bodies, bad macro arity or an unterminated macro call |
| Constant expressions | `DCC-E0401`-`DCC-E0403` | non-constant expressions, division by zero, missing expression operands |
| Struct/union/enum/type semantics | `DCC-E0501`-`DCC-E0542` | field designators, `offsetof`, bit-fields, duplicate enum constants, missing type names, conflicting type specifiers, multiple storage classes, incomplete struct types, a function or non-automatic storage class in a for-loop initial declaration |
| Array and pointer constraints | `DCC-E0601`-`DCC-E0605` | unsupported variable inner dimensions, invalid bounds/object sizes, scalar subscripting |
| Statement control flow | `DCC-E0701`-`DCC-E0706` | `break`/`continue` outside valid contexts, stray `case`/`default`, duplicate or undefined labels |
| Functions and declarations | `DCC-E0801`-`DCC-E0809` | parameter declaration errors, redefinitions, too few or too many function-call arguments, a bare `return;` in a non-void function, calling an object that is not a function, assigning to or incrementing a function |
| Initializers and assignment compatibility | `DCC-E0901`-`DCC-E0922` | invalid initializers, integer-to-pointer assignment, taking the address of a register-qualified object or of an rvalue |
| Unsupported or malformed constructs | `DCC-E1001`-`DCC-E1006` | unsupported AST forms, malformed syntax, oversized string literals, unsupported `sizeof` expressions, statements or expressions nested too deeply |
| General syntax and top-level parsing | `DCC-E1101`-`DCC-E1108` | expected tokens such as `;`, `)`, `]`, `=`, `:`, or an external declaration |
| CP/M/Z80 target-model limits | `DCC-E1201`-`DCC-E1203` | unsupported `double`, `long long`, and 64-bit integer typedef names |

The categories are deliberately broad: the numeric code says where the problem
was detected, while the message text names the exact source-level issue.

### Dead code detection and elimination

The DCC C Compiler does not run a whole-program control-flow analysis pass, and it does not
warn about arbitrary unreachable user statements. Instead, dead-code handling is
pragmatic and size-focused at the points where the toolchain has reliable local
knowledge:

- **Dead MIR values and stores.** Lowering records side effects separately from
  virtual results. Liveness, object promotion, and selector-local proofs can
  omit unused values, dead stores, and rematerializable temporaries.
- **Dead stores and labels in assembly.** `dccpeep` runs to a fixpoint over the
  emitted `.MAC` text. Among its cleanups are jump/label threading, jump-to-next
  removal, redundant load/store removal, and conservative dead IX-frame store
  elimination when a stack slot is overwritten before it can be read.
- **Dead static inline bodies.** Simple `static inline` functions can be
  buffered and emitted only when a real out-of-line body is needed, avoiding
  unused helper text in the generated assembly.
- **Dead runtime blocks.** `dccrtlstrip` performs conservative mark-and-sweep
  dead-block elimination over `DCCRTL.MAC`: it roots symbols referenced by the
  app, follows runtime-to-runtime references to a fixpoint, and writes
  `RTLMIN.MAC` containing only reachable runtime blocks.
- **Dead application blocks.** Before runtime selection, `dccrtlstrip` follows
  reachability across the final application's marked assembly modules and
  removes unreferenced functions and eligible objects. This is link-time
  reachability, not a whole-program C statement analysis.

This split keeps the compiler simple while still attacking the biggest sources
of wasted code: unused expression values, local assembly redundancies, unused
inline bodies, and unreferenced runtime support.

## Inside DCC C Compiler: module architecture

The compiler is one binary built from focused modules. Foundational target
types, shared data structures, and broadly used APIs live in `dcc.h`; narrower
contracts live in subsystem `*_internal.h` headers. Shared compiler state is
defined once in `dcc_state.c`; machine-family modules do not add shared data.

```mermaid
graph TB
    subgraph FE["Front end"]
      DRIVER["dcc.c<br/>driver + CLI"]
      PP["dcc_preproc.c / dcc_pp_expr.c<br/>preprocessor + lexer"]
      PARSER["dcc_func.c / dcc_stmt.c<br/>declarations + statements"]
      SEM["dcc_types.c / dcc_symbols.c<br/>types + symbols"]
    end

    subgraph AST["Transient typed AST"]
      BUILD["dcc_ast_build.c"]
      NODES["dcc_ast.c / dcc_ast.h"]
      META["dcc_ast_metadata.c<br/>dcc_ast_stmt_meta.c"]
    end

    subgraph MIR["Persistent function MIR"]
      CORE["dcc_mir.c<br/>lowering + repair + promotion"]
      VERIFY["dcc_mir_verify.c<br/>independent dominance verification"]
      ALLOCATE["dcc_mir.c<br/>liveness + baseline allocation"]
      SHADOW["dcc_mir_target.c / dcc_mir_schedule.c<br/>diagnostic shadow models"]
    end

    subgraph BACK["Generated back ends"]
      SELECT["dcc_mir_select.c<br/>priority, rollout + mir-v1"]
      COMMON["dcc_mir_emit_common.c<br/>scalar DAG + shared emission"]
      HOMED["dcc_mir_homed_cfg.c<br/>homed / hybrid / regional"]
      SPILLED["dcc_mir_spilled_cfg.c<br/>general spilled CFG"]
      MACHINE["dcc_mir_machine_*.c<br/>exact structural schedules"]
    end

    subgraph OUT["Top level and data"]
      INIT["dcc_global_init.c<br/>file-scope initializers"]
      DATA["dcc_data.c<br/>strings, globals, BSS"]
      ASM["selected function streams<br/>+ top-level assembly"]
    end

    DRIVER --> PP --> PARSER --> BUILD --> CORE
    SEM --> BUILD
    NODES -.storage and typed nodes.-> BUILD
    META -.declarations / scopes / VLA events.-> CORE
    CORE --> VERIFY --> ALLOCATE --> SELECT
    ALLOCATE -. diagnostic reports .-> SHADOW
    SELECT --> COMMON
    SELECT --> HOMED
    SELECT --> SPILLED
    SELECT --> MACHINE
    HOMED -. shared operations .-> COMMON
    SPILLED -. shared operations .-> COMMON
    COMMON --> ASM
    HOMED --> ASM
    SPILLED --> ASM
    MACHINE --> ASM
    INIT --> DATA --> ASM
```

| Group | Modules | Responsibility |
| --- | --- | --- |
| Shared | `dcc.h`, `dcc_state.c`, subsystem `*_internal.h` files | Target model, shared contracts, and lifecycle-owned compiler state |
| Front end | `dcc.c`, `dcc_preproc.c`, `dcc_pp_expr.c`, `dcc_func.c`, `dcc_stmt.c`, `dcc_diag_emit.c`, `dcc_global_scan.c` | Driver, preprocessing/lexing, declarations/statements, conservative global-use prepass, frame scan, and diagnostics |
| Types / symbols | `dcc_types.c`, `dcc_symbols.c`, `dcc_constexpr.c`, `dcc_fold.c`, `dcc_asmname.c` | Type system, symbol tables, constant evaluation/folding, and M80-safe assembly-name mapping |
| Declaration records | `dcc_s3p1.c` | Per-function table of every local declaration by source position, filled while the sizing scan parses the body; `DCC_S3P1_VERIFY=1` checks the generation pass and identifier resolution against it (no effect on output) |
| Typed AST / metadata | `dcc_ast.c`, `dcc_ast_build.c`, `dcc_ast_*.c`, `dcc_ast_metadata.c`, `dcc_ast_stmt_meta.c`, `dcc_licm.c` | Transient typed trees, semantic classifiers, and non-emitting LICM/CSE planning and declaration/scope replay |
| Frontend helpers | `dcc_expr.c`, `dcc_decl.c`, `dcc_declarator.c`, `dcc_array_narrow.c` | Declarator/type lookahead, initializer MIR capture, and conservative source proofs; no direct body instruction emission |
| MIR core | `dcc_mir.c`, `dcc_mir_stream.c` | Persistent IR, metadata repair, CFG/verifier, liveness, baseline allocation, and isolated candidate streams |
| MIR dominance verification | `dcc_mir_verify.c` | Independent reachable CFG, immediate dominators, ordinary-value and PHI-edge checks, and call-argument dominance; no IR rewriting or allocation |
| MIR emission / selection | `dcc_mir_select.c`, `dcc_mir_emit_common.c`, `dcc_mir_homed_cfg.c`, `dcc_mir_spilled_cfg.c` | Exact-schedule priority, scalar DAG rollout, transactional generated candidates, candidate-specific homes/spills, shared emission, and `mir-v1` selection |
| Diagnostic shadow models | `dcc_mir_target.c`, `dcc_mir_schedule.c` | Optional Z80 constraint and sparse-schedule reports; these modules do not select production candidates or emit Z80 |
| Machine schedules | `dcc_mir_machine_emit.c` (coordinator), `dcc_mir_machine_*.c` (families) | Exact structural matchers and specialized Z80 streams |
| Top level / output | `dcc_func.c`, `dcc_global_init.c`, `dcc_data.c` | Function/frame parsing, one production metadata/MIR body walk, global initializer recording, deferred static-body placement, and data-section emission |

### Exact machine-schedule families

`dcc_mir_machine_emit.c` owns common machine helpers and the order-sensitive
dispatch. Cohesive schedules live in separately compiled families:

| Family module | Responsibility |
| --- | --- |
| `dcc_mir_machine_attention.c` | Matrix, attention, and fixed-point kernels |
| `dcc_mir_machine_byte_scans.c` | Byte/row scans, fills, copies, hashes, records, and file-line kernels |
| `dcc_mir_machine_constant_folding.c` | Constant/result flows, result switches, and indexed-member schedules |
| `dcc_mir_machine_containers.c` | Array, container, stack, comparison, and reduction schedules |
| `dcc_mir_machine_float_recursion.c` | Floating-point, recursive, tree, and byte-status kernels |
| `dcc_mir_machine_numeric.c` | Integer, long, fixed-point, and math kernels |
| `dcc_mir_machine_float_reports.c` | Float reports and checks |
| `dcc_mir_machine_scanners.c` | Scan, parse, and traversal loops |
| `dcc_mir_machine_aggregate_checks.c` | Aggregate, array, and struct checks |
| `dcc_mir_machine_structural_checks.c` | Literal, bitset, sieve, string, structure, and bitfield validations |
| `dcc_mir_machine_runtime_runners.c` | Runtime, file, and system orchestration |
| `dcc_mir_machine_interpreter_runners.c` | Interpreter and parser runners |
| `dcc_mir_machine_call_runners.c` | Call/control orchestration |
| `dcc_mir_machine_validation_runners.c` | Scope, wide-value, and validation runners |
| `dcc_mir_machine_wide_records.c` | Wide arithmetic, aggregate updates, and record-oriented schedules |
| `dcc_mir_machine_endgame.c` | Large final exact schedule families |

Machine families follow a zero-shared-state rule:

- plans, candidates, and mutable matching state are automatic and attempt-local;
- each family exports one dispatcher and no data;
- module-local constant tables use internal linkage;
- `dcc_mir_machine_internal.h` contains function contracts, not shared plan
  storage.

Run `scripts/audit-c-module-exports.py` after changing a module boundary. The
audit must report only the allowed dispatcher and no exported data.

### Kernel views

The exact kernels match one precise MIR dialect, so a change to how a function
is lowered silently drops it onto generic code. `dcc_mir_kview.c` keeps such a
function on its kernel with a *record*: the MIR the kernel was written for,
stored as a recipe over the MIR as lowered today (per recorded instruction the
lowered instruction it is copied from or a nop, value and index renumbering
runs, and field overrides). A record applies only when the site, the function
name, the instruction count, the value count and a 128-bit digest of the
lowered state equal the recorded ones. The digest covers exactly: the function
name and counts; the scalar function state (next label, inline temp ids, opaque
count, frame byte counts, the `has_*` flags, sink purpose, declared and alias
counts); the per-declaration tables `declared_*` and the alias tables
`alias_*`; the call signatures; the objects; every field of every instruction;
and the options the kernels read directly (`-fstack-check`, `-g`, `-gline`).
Struct types count by first use and by layout size, so unrelated declarations
do not matter. The analysis and allocation state of the lowering, and the
options that only shape the lowering, are not hashed. Unit tests fail when a
`MirInsn` member or a `declared_*`/`alias_*` member is in none of the tables.

A spilled view may not need more instructions or values than the lowered MIR:
that site's preamble sizes its tables from T. A machine-site view may be one or
more instructions or values larger; the applier allocates the transient MIR by
the normal doubling path and restores the original capacity with the original
MIR. Labels still have to fit T, and every view value must be below its own
`next_value`; violations print `kview: skipped ... exceeds lowered MIR`. The
generator enforces the same site-specific limits.
The view is a second chance. `mir_try_emit_scheduled_machine_cfg` and the
spilled selector's semantic-kernel chain try the lowered MIR first; only if no
kernel accepted does the site look the function up, run the kernels again on
the recorded MIR, and restore the lowered MIR byte for byte. The generated data
is `src/dcc/dcc_mir_kview_data.inc`.

Regenerate it when a record stops firing (a lowering change disables the view
without any error, so `DCC_MIR_KVIEW_REPORT=1` prints `kview: fired`, `tried`,
`skipped` and `restored` lines per attempt):

1. On a compiler where the kernel fires, compile the app in the configuration
   that matters (plain, the perf `-fstack-check -ffloatio -flongio`, `-c`) with
   `DCC_MIR_KVIEW_DUMP=D.dump`, one compile per dump file.
2. Compile the same app with the current compiler and `DCC_MIR_KVIEW_DUMP=T.dump`.
3. `python3 scripts/kview-gen.py --inc src/dcc/dcc_mir_kview_data.inc --parent D.dump --typed T.dump FUNCTION[:SITE][@CALL[:TCALL]]`
   (repeat `--parent`/`--typed` groups for other configurations; `--check`
   verifies the checked-in data without writing), then rebuild.

`DCC_MIR_KVIEW_TABLE=<file>` loads the generator's text table (`--table`) in
place of the compiled-in data, which is how `scripts/tests/test_mir_kview.py`
makes a kernel rejected by `DCC_MIR_MACHINE_MUTATE` fire again without
rebuilding the compiler.

## Inside dccpeep: a fixpoint peephole optimizer

`dccpeep` is DCC C Compiler's **machine-dependent optimizer**. It reads the emitted `.MAC`
as an array of text lines and applies dozens of small *peephole* rewrites —
each one matches a short local instruction pattern and replaces it with a
cheaper equivalent (for example folding a redundant store/reload, threading a
jump-to-jump, turning an `ld`/`cp` against zero into `or a`, or replacing an
absolute `jp` in range with a relative `jr`).

The optimizer is split by responsibility. `peep_lines.c` owns storage,
mutation, physical-line I/O, and opaque barriers for `; dcc user asm` regions;
passes never rewrite or delete those user-authored lines. `peep_parse.c`
contains stateless assembly parsers, `peep_effects.c` caches structured line,
opcode, register, and flag metadata, and `peep_analyze.c` contains shared
conservative register analysis. `peep_control_flow.c` owns versioned
label/function indexes and bounded reachability queries. The main `dccpeep.c`
file owns the descriptor-driven, order-sensitive fixed-point catalogue and
remaining general passes. `PeepContext` groups program ownership, options,
statistics, mutation versions, and cached indexes; compatibility globals
preserve established pass signatures. `PeepEditTransaction` provides opt-in
atomic commit/rollback for coupled rewrites.
The high-volume local dispatcher, board/game idioms, loop registerization, and
compiler-tagged temporary handling live in `peep_pass_once.c`,
`peep_pass_minmax.c`, `peep_pass_loops.c`, and
`peep_pass_inline_temp.c`. Label and branch rewrites live in
`peep_pass_control_flow.c`. Function-wide reuse of `(ix+d)` slot values lives
in `peep_pass_frame.c`, and general register-value, copy and dead-result
cleanup in `peep_pass_values.c`. Post-convergence shared-helper rewrites and
terminal cleanup live in `peep_pass_stubs.c` and `peep_pass_final.c`
respectively, behind `dccpeep_internal.h`.

dccpeep runs its rewrite catalogue to a **fixpoint** so one rewrite can expose
the pattern another rewrite needs:

```mermaid
flowchart TB
    READ["read .MAC into line array"] --> SWEEP["run all peephole passes once"]
    SWEEP --> CHK{"any pass<br/>changed a line?"}
    CHK -->|yes, and under 30 passes| SWEEP
    CHK -->|no change, or 30 passes| POST["post-convergence passes"]
    POST --> FRAME["IX-frame elimination<br/>+ optional shared stubs (-Os)"]
    FRAME --> FINAL["final tidy:<br/>dead-load removal, jp -> jr"]
    FINAL --> WRITE["write optimized .MAC"]
```

Key design points:

- **Driven to convergence.** The main loop re-runs every pass until a full
  sweep makes no change (capped at 30 iterations), because passes feed each
  other — e.g. a store/reload elimination can create a dead label that a later
  pass then removes.
- **Order-sensitive post-passes.** A few transforms must run *after*
  convergence: the signed-compare constant-bias fold, IX-frame elimination,
  and the shared-stub passes all depend on the instruction stream having
  settled, because earlier structural passes recognise loops by their
  canonical (un-folded) shape.
- **Frame slots are tracked across a whole function.** Just before frame
  elimination, `pass_frame_values` numbers the bytes held by registers and
  `(ix+d)` slots across forward control flow. It copies a register instead of
  reloading a slot, tests one byte where the other is its sign or zero
  extension, and removes stores no path reads. It needs dcc's
  `;@dcc.frame-cacheable` line, and `;@dcc.frame-objects off:size ...`, which
  lists the slots a pointer can reach. Without that list, or when the code forms
  a frame address outside it, every slot counts as reachable. The dead-store
  pass reads the same list, `;@dcc.frame-private` (listed objects no pointer
  is kept to) and `;@dcc.volatile-local` (slots whose every store counts).
  Functions with
  volatile slots, `setjmp`, inline assembly, local subroutines or a
  hand-scheduled body are left alone.
- **Loops test at the bottom.** In time mode `pass_rotate_loops` moves a loop's
  test below its body, so an iteration runs one jump, not two. The jump to the
  first test is left out when the constants set just before the loop prove that
  it passes. A loop with a second way out keeps its shape, because it often
  stops in its first iteration. It runs just before `jp` becomes `jr`, after
  every pass that recognizes a loop by its shape.
- **The last cleanup is general.** `pass_register_values` runs late and matches
  no particular sequence. It numbers the values in registers, slots and global
  words, and uses liveness to drop repeated loads, results nobody reads, copies,
  `ex de,hl` and push/pop pairs. Calls are taken to read their arguments from
  the stack only, except those to a function the compiler listed as
  `;@dcc.fastcall NAME`. Globals listed as `;@dcc.volatile-global NAME`, which
  are those that are volatile, have a volatile member, or may be accessed
  through a pointer to volatile, keep every load and store.
  A pair that is loaded again one or two steps past its word is stepped back.
- **Joined forms come after it.** `pass_combine_loads` turns byte loads into
  word loads, which would hide single bytes from the value numbering, so the
  two alternate until nothing changes. `pass_drop_arguments` is the very last
  rewrite: it replaces long runs of `pop bc` by arithmetic on SP, which no
  other pass has to follow.
- **Two optimization goals.** `-Ot` (default, "time") inlines helper sequences
  for speed; `-Os` ("size") factors recurring sequences into shared `call`
  stubs to shrink the binary. Each helper family counts complete matches first
  and fires only at its whole-program linked-stub break-even. The mode is
  chosen on the command line and changes which post-convergence passes fire.
- **Text safety is explicit.** Physical input lines are read without a fixed
  length limit. Marked user-assembly regions become opaque label barriers while
  optimization runs, then are restored byte-for-byte; address relaxation also
  refuses to estimate across them.
- **Direct observability.** `scripts/run-dccpeep-tests.py` checks focused
  default, `-Os`, and undocumented-opcode fixtures plus idempotence. Optional
  `-fstats` output reports convergence iterations, per-pass calls and changes,
  and inserted/deleted line totals to stderr without changing normal output.

!!! tip "Why a separate program instead of an in-compiler pass"
    Keeping the peephole optimizer as a standalone text-to-text filter keeps
    the compiler simple and allows inspection, diffing, and skipping
    optimization (`nopeep`). The assembly is the contract between the two tools.

## The runtime: a block-structured library sized for stripping

The runtime `DCCRTL.MAC` is a single assembly source, but its
*architecture* is what makes the toolchain's "pay only for what you use"
property possible. Rather than one monolithic blob, the runtime is written as
hundreds of parsed blocks around `public` entry points and shared preludes. A
program never links the whole library — `dccrtlstrip` keeps only the blocks the
application actually references (the mark-and-sweep details are in the companion
appendix [*Runtime optimization*](01-dccrtlstrip.md)). The architectural
consequence is that routine dependencies can be inspected and their linked
cost measured for a particular application.

```mermaid
flowchart TB
    subgraph RT["DCCRTL.MAC (block-structured runtime)"]
      BASE["always-present baseline<br/>(start, argv/console, heap, exit)"]
        IO["stdio blocks<br/>printf, file I/O core"]
        MEM["memory blocks<br/>malloc/free/realloc"]
        LONG["32-bit long blocks"]
        FLT["float core + math.h"]
        STR["string / ctype blocks"]
    end
    BASE --> APP(["linked .COM<br/>baseline + referenced blocks only"])
    IO -. if referenced .-> APP
    MEM -. if referenced .-> APP
    LONG -. if referenced .-> APP
    FLT -. if referenced .-> APP
    STR -. if referenced .-> APP
```

### Two numbers describe every routine

Because the runtime is block-structured, each public routine has two costs that
the build-time size hook (`docs/docs/hooks/runtime_sizes.py`) measures directly:

- **self** — the source lines in the routine's own block.
- **marginal** — self *plus* every additional block it transitively links
  beyond the always-present baseline. This estimates source volume, not
  assembled bytes or execution cycles.

The gap between the two is the whole story of the runtime's size architecture: a
small `self` with a large `marginal` means the routine sits on top of a big
shared substrate (the file-I/O core, or the float arithmetic core).

### The always-present baseline

The forced `start` root retains entry, heap/BSS setup, heap-state words, exit,
and their dependencies. Command-tail construction and console output have
separate public blocks; the application main shim can retain additional
support. Use the generated table for the current baseline rather than a fixed
block count. `putchar` and `puts` are small wrappers, not zero-cost operations.

### What the feature groups cost

The runtime's size is dominated by a few shared cores. Routines that sit on a
core are cheap individually but expensive to introduce, because the first one
links the whole core:

| Feature group | Shared core it tends to link |
| --- | --- |
| Console output (`putchar`, `puts`, integer `printf`) | baseline console writer or self-contained formatter |
| File-stream + low-level I/O (`fopen`, `fread`, `fputs`, `fprintf`) | FCB/DMA file core |
| `scanf` / `sscanf` / `fscanf` | shared scan core |
| Memory (`malloc`/`free`/`realloc`/`calloc`) | heap helpers and size arithmetic |
| 32-bit `long` arithmetic | long multiply/divide/modulo helpers |
| `float` operators | float normalise/round core |
| `math.h` (`sinf`, `expf`, `powf`, …) | float core plus conversions and chained math helpers |
| `string.h` / `ctype.h` | usually self-contained routines |

The exact per-routine `self`/`marginal` numbers — and the transitive
dependencies behind each one — are tabulated on the auto-generated
[*Runtime function sizes*](02-runtime-sizes.md) page, with the optimisation
takeaways in [*Runtime optimization*](01-dccrtlstrip.md). The takeaways for
sizing a program are:

- **Console-only output and string/ctype routines are cheap** — they link
  little or nothing beyond the baseline.
- **The first file, `scanf`, or `float` operation is the expensive one**; it
  links a shared core. Additional routines in the same family are then nearly
  free.
- **`math.h` is the single biggest lever** — the `exp`/`log`/`pow` and
  hyperbolic group are expensive because each chains other math routines on top
  of the float core.

Those numbers are recomputed from `DCCRTL.MAC` on every docs build, so editing
the runtime and rebuilding the docs is all that is needed to refresh them.

## Architecture summary

- DCC C Compiler is an **AST/MIR** C89-base compiler with selected C99/C11
  additions. Typed AST nodes lower into persistent verified function MIR.
- MIR owns CFG, PHIs, virtual values, object promotion, liveness, register
  homes, spills, target constraints, and generated candidate selection.
- Production function assembly comes only from MIR.
- Structurally proven exact machine schedules have priority. When they decline,
  general rollout and homed/spilled CFG candidates are selected from generated
  streams, with `mir-v1` arbitrating eligible alternatives.
- Machine-dependent optimization is split out into **`dccpeep`**, a
  fixpoint peephole optimizer over the assembly text, with separate time (`-Ot`)
  and size (`-Os`) strategies.
- The runtime `DCCRTL.MAC` is **block-structured** into hundreds of public
  blocks, so every routine has a measurable
  `self`/`marginal` size cost and `dccrtlstrip` can link only the blocks a
  program references. The exact current totals are generated on the
  [runtime size page](02-runtime-sizes.md).
- The back half of the pipeline uses native
  **[`m80c`](03-utilities.md#native-assembler-m80c)**/
  **[`l80c`](03-utilities.md#native-linker-l80c)** (or
  Microsoft **`M80`**/**`L80`** under `ntvcm`) for assembly and linking - a
  shared LINK-80-compatible `.REL` object format that DCC C Compiler consumes
  as a fixed target rather than needing to invent its own.
