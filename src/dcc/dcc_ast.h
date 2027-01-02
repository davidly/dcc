/**
 * @file dcc_ast.h
 * @brief Defines dcc's function-local AST and its shared frontend API.
 *
 * @par Role
 * Declares arena storage, node kinds and payloads, constructors, parsers,
 * semantic classifiers, statement analysis, and metadata entry points. The
 * parser builds one statement or expression tree at a time; production
 * function semantics are captured into MIR, while post-parse AST traversal
 * preserves declarations, scopes/VLAs, inline temporaries, strings, labels,
 * diagnostics, and debug events.
 *
 * @par Design
 * Nodes are arena-allocated and use fixed generic child slots plus optional
 * child lists. They carry resolved symbols, dcc type codes, operators, folded
 * literals, the array geometry of a pointer-to-array or array-designating
 * expression (row_*, set as the node is built), and source locations needed by
 * MIR lowering and metadata replay.
 * Static float initializer expressions also use temporary trees for folding;
 * top-level declarations, types, structs, and preprocessing remain outside
 * this representation.
 *
 * @par Module map
 * - dcc_ast.c: arena ownership, node construction, and small tree queries.
 * - dcc_ast_build.c: token-to-AST expression and statement parsing.
 * - dcc_ast_stmt_meta.c: statement gating, MIR capture, sizing, exit analysis.
 * - dcc_ast_metadata.c: non-emitting declaration/scope/debug metadata replay.
 * - dcc_ast_bind_audit.c: build-time declaration binding, persistent declaration
 *   ids, publication of each install by id, and the replay audit
 *   (DCC_BIND_AUDIT=1 only).
 * - dcc_ast_classify.c: type, lvalue, pointer, member, and index classifiers.
 * - dcc_ast_support.c: support gates, constant folds, structural proofs.
 * - dcc_ast_capture.c: initializer capture, inline metadata, expression
 *   helpers.
 * - dcc_ast_stmt_classify.c: statement/condition gates and branch-shape helpers.
 * - dcc_ast_sizeof.c: proven int demotion of sizeof-derived unsigned terms.
 * - dcc_ast_internal.h: private contract shared by the split modules.
 *
 * @par Boundary
 * The dcc_ast_* helpers do not provide a production body-codegen fallback.
 * dcc_mir.h exposes function capture; dcc_mir_select.c owns generated
 * candidate selection.
 */
#ifndef DCC_AST_H
#define DCC_AST_H

#include <stddef.h>

/* struct Sym is defined in dcc.h; the AST only needs to point at resolved
 * symbols, so a forward declaration keeps this header independent of include
 * order. */
struct Sym;

/* ------------------------------------------------------------------------- *
 * Node kinds.
 * ------------------------------------------------------------------------- */
enum AstKind {
    AST_NONE = 0,

    /* ---- expressions ---- */
    AST_INT_LIT,        /* integer / char constant: ival, type            */
    AST_FLOAT_LIT,      /* floating constant: uval = IEEE bits, type       */
    AST_STR_LIT,        /* string literal: str_index into the string table */
    AST_IDENT,          /* object / function reference: sym, type          */
    AST_CALL,           /* a = callee expr; list = argument expressions    */
    AST_INDEX,          /* a[b]: a = base, b = index                       */
    AST_MEMBER,         /* a.field / a->field: a = base, op = '.' or ARROW */
    AST_UNARY,          /* prefix op on a: - ! ~ * & + and prefix ++/--    */
    AST_POSTFIX,        /* postfix a++ / a--: op = TOK_INC / TOK_DEC       */
    AST_BINARY,         /* a op b: + - * / % & | ^ << >> < > etc.          */
    AST_LOGAND,         /* a && b (short-circuit; separate for control)    */
    AST_LOGOR,          /* a || b (short-circuit)                          */
    AST_ASSIGN,         /* a op= b (op '=' for plain assignment)           */
    AST_COND,           /* a ? b : c                                       */
    AST_CAST,           /* (type)a: type = target type, a = operand        */
    AST_COMPOUND_LITERAL, /* (type){...}: sym = hidden auto object          */
    AST_COMMA,          /* a , b                                           */
    AST_SIZEOF_EXPR,    /* sizeof a                                        */
    AST_SIZEOF_TYPE,    /* sizeof(type): type = result type, ival = size    */

    /* ---- statements ---- */
    AST_EXPR_STMT,      /* a = expression (may be NULL for empty ';')      */
    AST_COMPOUND,       /* { ... }: list = ordered child statements/decls  */
    AST_DECL,           /* local declaration: aux = lexer span replayed       */
                        /* through declaration codegen (offset parity)        */
    AST_IF,             /* a = cond, b = then, c = else (or NULL)          */
    AST_WHILE,          /* a = cond, b = body                              */
    AST_DOWHILE,        /* b = body, a = cond                              */
    AST_FOR,            /* a = init, b = cond, c = post, d = body          */
    AST_SWITCH,         /* a = control expr, b = body                      */
    AST_CASE,           /* ival = case constant; b = following statement   */
    AST_DEFAULT,        /* b = following statement                         */
    AST_RETURN,         /* a = value expr (or NULL)                        */
    AST_BREAK,
    AST_CONTINUE,
    AST_GOTO,           /* sym/str_index identifies the target label       */
    AST_LABEL,          /* user label: b = following statement             */
    AST_EMPTY,          /* lone ';'                                        */
    AST_DIVMOD_CALL,    /* compiler-synthesized only (never built by the    */
                        /* parser - see ast_divmod_fuse_compound): a = div-  */
                        /* idend, b = divisor (both bare int idents), sym =  */
                        /* quotient temp, sval = remainder temp's name, ival */
                        /* = 1 for signed (__sdivmod) / 0 for unsigned       */
                        /* (__udivmod). Evaluates both operands, makes one   */
                        /* fused call, stores quotient and remainder into    */
                        /* their own temps for the statements that used to   */
                        /* separately compute a%b and a/b to read instead.   */
    AST_VA_START,       /* va_start(a, b): a = cursor lvalue, b = last param */
    AST_VA_ARG,         /* va_arg(a, T): a = cursor lvalue, type = T        */
    AST_VA_END,         /* va_end(a): a = cursor lvalue                     */
    AST_VA_COPY         /* va_copy(a, b): a = dest cursor, b = source cursor */
};

/* Equals MAX_ARRAY_DIMS (dcc.h); dcc_ast.c checks it. */
#define AST_ROW_DIMS_MAX 12

/* AstNode.function_star */
enum { AST_FUNCTION_DESIGNATOR = 1, AST_FUNCTION_ADDRESS = 2 };

/* Last AstKind, for per-kind tables. */
#define AST_LAST_KIND AST_VA_COPY

/* ------------------------------------------------------------------------- *
 * Node.
 * ------------------------------------------------------------------------- */
struct AstNode {
    int kind;               /* enum AstKind                                */
    int type;               /* dcc type code of an expression's result     */
    unsigned int pointee_volatile_mask;
    int op;                 /* operator token kind (unary/binary/assign)   */
    long ival;              /* integer/char literal, case value, label id  */
    unsigned long uval;     /* float bits or other unsigned payload        */
    union {
        int str_index;      /* string-literal / label-name table index     */
        int runtime_param;  /* runtime_row: index in locals of its `p[][n]` */
    };
    int bound_global;       /* synthesized inline IDENT keeps callee binding */
    long decl_pos;          /* IDENT: position of the pending declaration it names, 0 if none */
    int decl_id;            /* IDENT: id of the bound declaration it names, 0 if none; */
                            /* AST_BINARY: of the bound pointer it steps, if any */
    int hides_enum;         /* IDENT: names a nested declaration, not the enum constant of its spelling */
    struct Sym *sym;        /* resolved symbol for IDENT/DECL/CALL/GOTO     */
    char *sval;             /* identifier / string / member-name text       */

    struct AstNode *a;      /* generic child 0 (see per-kind comments)      */
    struct AstNode *b;      /* generic child 1                              */
    struct AstNode *c;      /* generic child 2                              */
    struct AstNode *d;      /* generic child 3                              */

    struct AstNode **list;  /* ordered children (compound body, call args)  */
    int list_len;
    int list_cap;

    void *aux;              /* AST_DECL: opaque lexer-span snapshot          */

    int operand_type;       /* AST_BINARY: effective common/left computation */
                            /* type; distinct from int comparison result      */
    int deferred_types;     /* AST_BINARY, AST_COND: an operand's type was unknown at  */
                            /* build (a nested-block local not yet entered), */
                            /* so type and operand_type assumed int; MIR     */
                            /* lowering recomputes them from the operands    */
    char *file;             /* arena-owned source filename                  */
    int line;               /* source line, for diagnostics                */
    long pos;               /* source offset of its first token, for carets */
    char *end_file;         /* AST_COMPOUND closing-brace source filename  */
    int end_line;           /* AST_COMPOUND closing-brace source line      */
    int height;             /* expression: longest operand chain below it  */

    /* Expression: its entry in the type table if the expression designates an
     * array, or if its type is more than a type code holds (an array behind a
     * pointer, a third pointer level); else 0. ast_row_*() read the rows of an
     * array or of a pointer to one from it. */
    int ctype;
    unsigned char function_star;
                                /* AST_FUNCTION_*: `*f` or `&*f`, which f   */
                                /* stands for; no object                    */
    unsigned char runtime_row;
                                /* a row of a parameter `T p[][n]`, or a   */
                                /* pointer to one; its value is a `T *`    */

    /* IDENT: the S3p1 record the identifier names, set by the generation pass
     * only: 1 + the row index; AST_REC_NONE no row (not a block-scope name);
     * AST_REC_CLONE a synthetic identifier of an inline clone; 0 not recorded
     * (any other pass, a narrowing parse, an incomplete function). Fills
     * the padding after runtime_row. */
    short rec;
};

#define AST_RUNTIME_POINTER 1
#define AST_RUNTIME_ROW     2

#define AST_REC_NONE  (-1)
#define AST_REC_CLONE (-2)

#define AST_INT_UVAL_CHARLIT       1UL
#define AST_INT_UVAL_PLAIN_DECIMAL 2UL

/* ------------------------------------------------------------------------- *
 * Arena.  Nodes are bump-allocated from a list of large blocks; the whole
 * arena is reset (not individually freed) when a function has been emitted.
 * ------------------------------------------------------------------------- */
struct AstArena {
    char **blocks;          /* allocated block pointers                    */
    int nblocks;            /* number of live blocks                       */
    int cap_blocks;         /* capacity of the blocks array                */
    size_t block_size;      /* bytes per block                             */
    size_t used;            /* bytes used in the current (last) block      */
};

struct AstCompoundLitSpan {
    long posi;
    long tok_start_pos;
    int line_no;
    int tok_line;
    struct Token tok;
};

/* ---- arena lifecycle ---- */
void ast_arena_init(struct AstArena *ar);
void *ast_arena_alloc(struct AstArena *ar, size_t n);
void ast_arena_reset(struct AstArena *ar);   /* keep first block, drop rest */
void ast_arena_free(struct AstArena *ar);    /* drop every block */

/* ---- node construction (all allocate from `ar`) ---- */
void ast_note_height(struct AstNode *n);
struct AstNode *ast_new(struct AstArena *ar, int kind);

/* ---- array geometry (see AstNode.ctype), set as each node is built ---- */
void ast_row_bind_ident(struct AstNode *n, const struct Sym *s);
void ast_row_bind_call(struct AstNode *call);
void ast_row_bind_field(struct AstNode *n, const struct FieldDef *field);
void ast_row_bind_deref(struct AstNode *n);     /* *a and a[i]: from n->a   */
void ast_row_bind_address(struct AstNode *n);   /* &a: from n->a            */
void ast_row_bind_cast(struct AstNode *cast, int ctype);
void ast_row_bind_arith(struct AstNode *n);     /* a + b, a - b             */
void ast_row_bind_value(struct AstNode *n, const struct AstNode *from); /* from, decayed */
int ast_row_stride(const struct AstNode *n);    /* bytes per +1 on n's value */
int ast_expr_is_array_decay(const struct AstNode *n);
int ast_deep_pointer_type(const struct AstNode *n);
int ast_has_table_type(const struct AstNode *n);
int ast_table_type(const struct AstNode *n);
int ast_declared_type(const struct AstNode *n);
int ast_row_is_object(const struct AstNode *n); /* n designates an array     */
int ast_points_to_function(const struct AstNode *n); /* a function or a pointer to one */
int ast_row_is_pointer(const struct AstNode *n); /* its value points to one  */
int ast_row_ndims(const struct AstNode *n);     /* bounds of that array; 0: n/a */
int ast_row_dims(const struct AstNode *n, int *dims);
int ast_row_type(const struct AstNode *n);      /* type code of its elements */

/* Re-emit a captured local-declaration span through declaration codegen so the
 * local symbol table / frame offsets are rebuilt exactly as the frame-sizing
 * scan built them.  Defined in dcc_ast_build.c. */
void ast_replay_decl_span(const struct AstNode *n);
void ast_scan_decl_span(const struct AstNode *n);
void ast_replay_compound_literal(const struct AstNode *n);
void ast_process_expr_metadata(const struct AstNode *n);
void ast_validate_expr_symbols(const struct AstNode *n);
void ast_validate_expr_members(const struct AstNode *n);
void ast_validate_stmt_symbols(const struct AstNode *n);
int ast_process_inline_call_metadata(
    const struct AstNode *call, int result_dead);
void ast_process_stmt_metadata(const struct AstNode *n);

/* Non-emitting counterpart used by dcc_func.c's inliner eligibility scan:
 * seeks the lexer to an AST_DECL span's start (saving the caller's own
 * position for ast_decl_span_restore) without running declaration codegen,
 * so the caller can speculatively re-parse just the declarator + an
 * initializer expression (e.g. via ast_build_expr) on its own. struct
 * DeclSpan itself stays private to dcc_ast_build.c. Defined there. */
struct DeclSpanSave {
    long posi;
    long tok_start_pos;
    int line_no;
    int tok_line;
    struct Token tok;
};
int ast_decl_span_seek(const struct AstNode *n, struct DeclSpanSave *save);
void ast_decl_span_restore(const struct DeclSpanSave *save);
int ast_decl_span_may_write(const struct AstNode *n, const char *name, int is_array);
int ast_decl_span_names(const struct AstNode *n, const char *name);
int ast_compound_literal_names(const struct AstNode *n, const char *name);
struct AstNode *ast_int_lit(struct AstArena *ar, long value, int type);
struct AstNode *ast_float_lit(struct AstArena *ar, unsigned long bits, int type);
struct AstNode *ast_unary(struct AstArena *ar, int op, struct AstNode *operand,
                          int type);
struct AstNode *ast_binary(struct AstArena *ar, int kind, int op,
                           struct AstNode *lhs, struct AstNode *rhs, int type);
struct AstNode *ast_assign(struct AstArena *ar, int op, struct AstNode *lhs,
                           struct AstNode *rhs, int type);
struct AstNode *ast_cond(struct AstArena *ar, struct AstNode *cnd,
                         struct AstNode *then_e, struct AstNode *else_e,
                         int type);
struct AstNode *ast_cast(struct AstArena *ar, int type, struct AstNode *operand);
struct AstNode *ast_call(struct AstArena *ar, struct AstNode *callee, int type);

/* Append a child to a node's ordered list (compound body / call args). */
void ast_list_push(struct AstArena *ar, struct AstNode *parent,
                   struct AstNode *child);

/* Detects the "cyclic byte fill" for-loop idiom (see dcc_ast_support.c
 * for the full shape). Callable from both ast_build_for_stmt (build time,
 * to reserve the rolling-counter's frame slot) and metadata planning. */
int ast_for_mod_fill_supported(const struct AstNode *n, struct Sym **out_arr,
                                      long *out_init, long *out_base,
                                      long *out_mod, const char **out_ivar_name);

/* General-purpose expression predicates (dcc_ast_support.c): does the
 * subtree reference a given identifier anywhere, and does it contain any
 * observable side effect anywhere. Used together to prove a candidate
 * lvalue address is loop-invariant (see ast_for_hoist_lvalue_addr_supported). */
/* Comparison-token classification is shared by AST, function capture and MIR. */
int is_cmp_op(int op);
int ast_expr_references_ident(const struct AstNode *n, const char *name);
int ast_expr_has_side_effects(const struct AstNode *n);
int ast_ident_is_function(const struct AstNode *n);
int ast_inline_calls_param(struct Sym *fn, int p);

/* True if `n` provably yields exactly 0 or 1 on its own: a bool-typed
 * subexpression, a 0/1 integer literal, `!`, a comparison operator, `&&`/
 * `||`, or a cast to bool - the same proof dcc_ast_capture.c trusts
 * elsewhere for an RHS being stored into a bool. Used by dcc_func.c to gate
 * inlining a bool-returning function's return expression, since splicing it
 * directly at a call site bypasses AST_RETURN's own 0/1 canonicalization. */
int ast_expr_yields_bool01(const struct AstNode *n);

/* Byte-memory word-packing idiom (mem_get_word/mem_set_word-shaped code -
 * see dcc_ast_support.c for the full rationale): `arr[E] | (arr[E+1]
 * << 8)` for a read, `arr[E] = lo; arr[E+1] = hi;` for a write, where E is
 * a non-trivial shared index expression currently recomputed twice. */

/* Recursive, side-effect-free static type inference for an expression node -
 * originally written for sizeof, general-purpose enough to reuse anywhere a
 * node's result type is needed before/without running its codegen (e.g.
 * deciding whether a multiply subexpression is float-valued for fusion). */
int ast_expr_type_for_sizeof(const struct AstNode *n);
int ast_promoted_operand_type(const struct AstNode *n);

/* ---- names of the declarations a narrowing look-ahead walks past ---- */
int ast_lookahead_decls_begin(void);
void ast_lookahead_decls_end(int mark);
int ast_lookahead_decl(struct AstArena *ar, int bind_mark);
int ast_lookahead_siblings(struct AstArena *ar, const char *name, int type, int arrlen,
                           int total_elems, int bind_mark);
struct Sym *ast_ident_symbol(const struct AstNode *n);
struct FieldDef *ast_member_field_for_sizeof(const struct AstNode *n);
/* The enum_const_values index an identifier names, -1 when it names none or a
 * nested declaration hides the constant. */
int ast_ident_enum_index(const struct AstNode *n);
int ast_call_result_type(const struct AstNode *n);
struct Sym *ast_indirect_call_proto_sym(const struct AstNode *n);

/* The constant byte size of a `sizeof expr` operand, and (separately) whether
 * that operand is a whole variable-length array. Both read the declaration an
 * identifier is bound to, so they answer before the declaration is replayed. */
int ast_sizeof_expr_value(const struct AstNode *n);
const struct AstNode *ast_undeclared_ident(const struct AstNode *n);
void ast_report_undeclared(const struct AstNode *ident);
int ast_bound_pointer_type(const struct AstNode *n);
struct Sym *ast_called_symbol(const struct AstNode *callee);
struct FieldDef *ast_unique_field_by_name(const char *name);
int ast_index_deep_pointer_type(const struct AstNode *n, int *out_type);
int ast_index_composite_elem_type(const struct AstNode *n, int *out_elem);
int ast_pointer_expr_type(const struct AstNode *n, int *out_type,
                          int *out_no_deref);
int ast_index_array_row_ptr_type(const struct AstNode *n, int *out_type);
struct Sym *ast_sizeof_whole_vla_sym(const struct AstNode *n);

/* Declaration-span name facts recorded while scanning an AST_DECL (see
 * dcc_ast_build.c).  touches: the span writes or takes the address of name;
 * declares: the span (possibly) declares name, shadowing an outer one.  Both
 * answer 1 for a NULL/foreign node or on recording overflow.  int_counter
 * returns NAME for a span of exactly `[register] int NAME = <literal>;`. */
int ast_decl_span_touches_name(const struct AstNode *n, const char *name);
int ast_decl_span_declares_name(const struct AstNode *n, const char *name);
const char *ast_decl_span_int_counter(const struct AstNode *n, long *init);

/* sizeof signedness demotion (dcc_ast_sizeof.c).  Run on each full
 * expression just before MIR lowering; target_type is the type the root
 * value converts to (0 when discarded or used as a condition). */
void ast_sizeof_demote_expr(const struct AstNode *root, int target_type);
void ast_sizeof_reset_function(void);
void ast_sizeof_reset_stmt(void);
void ast_sizeof_note_decl(const struct AstNode *decl);
int ast_sizeof_loop_push(const struct AstNode *for_node);
void ast_sizeof_loop_set_header(int in_header);
void ast_sizeof_loop_pop(void);

/* Detects a for-loop whose whole body is one assignment to an array-element
 * lvalue whose address is provably the same on every iteration (see
 * dcc_ast_support.c for the full shape and rationale). */
int ast_for_hoist_lvalue_addr_supported(const struct AstNode *n,
                                               const char **out_ivar_name,
                                               const struct AstNode **out_lhs,
                                               int *out_val_type);

/* Extracts a for-loop's induction-variable name and its body's assignment
 * rhs, for the caller to scan for row-invariant 2D array reads worth
 * hoisting (see dcc_ast_stmt_meta.c).
 * Unlike ast_for_hoist_lvalue_addr_supported, this says nothing about the
 * lhs - it fires whether or not the lhs address is itself hoistable. */
int ast_for_rhs_hoist_scan_supported(const struct AstNode *n,
                                            const char **out_ivar_name,
                                            const struct AstNode **out_rhs);

/* Detects a for-loop whose body's first statement reads a global's member
 * value that is provably invariant across the whole file (via the
 * dcc_global_scan.c whole-file write scan), even though the rest of the
 * loop body is full of calls ordinary side-effect analysis can't see
 * through (see dcc_ast_support.c for the full shape and rationale -
 * tests/cint.c's run() dispatch loop is the motivating case). */
int ast_for_hoist_global_member_value_supported(const struct AstNode *n,
                                                  const struct AstNode **out_member,
                                                  int *out_val_type);

/* General loop-invariant code motion for a for-loop's body (dcc_licm.c):
 * hoists every pure scalar-arithmetic subexpression that doesn't depend on
 * anything the loop's condition/increment/body modifies, computing it once
 * before the loop into a fresh compiler-temp local instead of recomputing it
 * every iteration. Unlike the three hoists above, this is not limited to a
 * single-statement body. Returns a rewritten copy of for_node->d to use in
 * its place, or NULL if nothing qualifies (use for_node->d unchanged). */
struct AstNode *ast_licm_plan_invariants(const struct AstNode *for_node);
void ast_plan_for_metadata(const struct AstNode *for_node);

/* Set of names assigned, incremented/decremented, or address-taken anywhere
 * in a scanned subtree; ->overflowed means "assume everything is modified"
 * (a call, a nested loop/switch/goto, or any other construct this doesn't
 * specifically recognize was seen - see licm_scan_modified in dcc_licm.c).
 * LICM declines every candidate when the scan overflows. */
#define LICM_MAX_MODIFIED_NAMES 32
struct LicmModifiedNames {
    const char *names[LICM_MAX_MODIFIED_NAMES];
    int count;
    int overflowed;
};
void licm_scan_modified(const struct AstNode *n, struct LicmModifiedNames *mod);

/* Detects two ADJACENT statements in a compound block whose list one
 * contains `X % Y` and the other `X / Y` (either order, bare-identifier
 * operands only in v1), and rewrites them to share one DCCRTL.MAC
 * __udivmod/__sdivmod call instead of each independently calling __modu/
 * __divu (or __mods/__divs) - see dcc_ast_support.c for the full shape/
 * rationale/safety argument (tests/e.c's `a[n] = x % n; x = ...+ x/n;` is
 * the motivating case, found via dccprof profiling). Unlike the for-loop-
 * specific hoists above, this applies to any compound metadata walk.
 * Returns a rewritten copy of the compound to use in its place, or NULL if
 * nothing qualifies (use the original compound unchanged). */
struct AstNode *ast_divmod_fuse_compound(const struct AstNode *n);

/* Copy a NUL-terminated string into the arena. */
char *ast_arena_strdup(struct AstArena *ar, const char *s);
char *ast_arena_memdup(struct AstArena *ar, const char *s, int len);

/* ------------------------------------------------------------------------- *
 * AST builder + debug dump.
 *
 * AST construction is unconditional. DCC_AST_DUMP=1 dumps built trees to
 * stderr for debugging.
 * ------------------------------------------------------------------------- */
extern int g_ast_dump_enabled;
extern struct AstArena g_ast_arena; /* shared function-local build arena      */
extern struct AstArena g_ast_init_arena; /* isolated decl-initializer arena   */
extern struct AstArena g_ast_inline_arena; /* persistent inline function arena */

void ast_build_init(void);
struct AstNode *ast_build_expr(struct AstArena *ar);  /* full expression       */
struct AstNode *ast_build_assign_expr(struct AstArena *ar); /* no-comma expr    */
struct AstNode *ast_build_stmt(struct AstArena *ar);  /* one statement, or NULL */
/* ast_build_stmt for a statement the generate pass builds and replays at once:
 * it also binds the declarations the statement nests (dcc_ast_bind_audit.c). */
struct AstNode *ast_build_stmt_bound(struct AstArena *ar);
/* Per-function reset of the bound records, and the bind scope the AST builders
 * open around a block or a for statement. */
void ast_bind_function_begin(void);
int ast_bind_building(const struct AstArena *ar);
int ast_bind_scope_mark(void);
void ast_bind_scope_release(int mark);
/* Bind driver bracket and one bound declarator (dcc_ast_bind_audit.c). */
void ast_bind_begin(int scope_mark);
void ast_bind_end(void);
/* The scalar parser state a declarator parse can write, copied out and put
 * back (the copy is freed by the restore). */
struct ParserState;
struct ParserState *ast_parser_state_save(void);
void ast_parser_state_restore(struct ParserState *st);
struct AstBoundDecl *ast_bind_record_new(int declarator, const struct LocalDeclResult *r,
                                         enum DeclResolveStatus status, int is_static,
                                         int for_init);
const char *ast_kind_name(int kind);
void ast_dump(const struct AstNode *n, int depth);

/* ------------------------------------------------------------------------- *
 * AST support/classification queries.
 *
 * Production function bodies come only from selected, verified MIR. These
 * queries classify supported source shapes and gate diagnostics; they do not
 * emit code. Set DCC_AST_REPORT to log per-statement classification
 * diagnostics to stderr.
 * ------------------------------------------------------------------------- */
int ast_expr_supported(const struct AstNode *n);
int ast_const_float_fold(const struct AstNode *n, float *out);
int ast_stmt_supported(const struct AstNode *n);
int ast_stmt_has_reentry_label(const struct AstNode *n);
int ast_stmt_has_decl(const struct AstNode *n);
void ast_check_dead_stmt(const struct AstNode *n);
int ast_stmt_exits(const struct AstNode *n);
int ast_last_statement_exits(void);

/* Reset the per-statement support-probe caches (ast_expr_supported and
 * friends memoize by AST node pointer within a single statement's checks;
 * arena nodes are reused across statements, so the cache must be dropped
 * before probing a freshly-built one - see dcc_ast_support.c). */
void ast_support_cache_begin(void);

/* Parse initializer/discarded expressions into g_ast_init_arena, capture MIR
 * when active, and process metadata. Malformed/unsupported input is diagnosed. */
void ast_capture_initializer_expr(void);
void ast_capture_discarded_expr(void);
void ast_capture_copy(struct Sym *to, struct Sym *from);
void ast_capture_struct_initializer(struct Sym *s);
int ast_capture_struct_value_element(struct Sym *s, int offset, int type);
int ast_skip_struct_value_element(int type);

/* Build the next statement for MIR capture and non-emitting metadata.
 * A declined statement is diagnosed by process_statement(). */
int ast_process_statement(void);
void ast_record_debug_location(const char *file, int line);

/* For scan_function_body's frame-sizing scan (dcc_func.c): build and replay
 * the statement at the current token position through the AST builder and
 * non-emitting sizing walker. Returns 1 on success; 0 if the builder declined.
 */
int ast_scan_for_stmt(void);

#endif /* DCC_AST_H */
