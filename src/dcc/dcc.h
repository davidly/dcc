/**
 * @file dcc.h
 * @brief Defines the shared compiler contract and CP/M/Z80 target model.
 *
 * @par Role
 * Provides common system includes, translation limits, token/type/storage
 * constants, core records, shared-state declarations, and cross-module APIs.
 * Function declarations are grouped by their owning module; the corresponding
 * storage definitions live in dcc_state.c.
 *
 * @par Module map
 * - dcc.c: command-line driver, source loading, includes, and stage ordering.
 * - dcc_preproc.c / dcc_pp_expr.c: macro-aware lexing and directive
 *   expressions.
 * - dcc_types.c / dcc_constexpr.c / dcc_fold.c: types and constant semantics.
 * - dcc_symbols.c / dcc_asmname.c: symbols, scopes, linkage, and target names.
 * - dcc_func.c / dcc_stmt.c / dcc_decl.c: declarations, body traversal, and
 *   local initialization.
 * - dcc_global_init.c / dcc_data.c: file-scope initializer records and data
 *   layout.
 * - dcc_array_narrow.c / dcc_licm.c: conservative frontend proofs and plans.
 * - dcc_expr.c: declarator parsing, type lookahead, and label metadata.
 * - dcc_ast*.c: function-local trees, MIR capture support, and metadata only.
 * - dcc_mir*.c: production function capture, selection, scheduling, and
 *   emission.
 *
 * @par Boundary
 * Focused AST, MIR, and preprocessor contracts live in their dedicated
 * headers. Post-parse AST work is not a body-codegen fallback: production
 * function bodies come only from selected MIR candidates.
 */
#ifndef DCC_H
#define DCC_H

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <time.h>

/* ------------------------------------------------------------------------- *
 * Capacity / translation-limit macros.
 * ------------------------------------------------------------------------- */

/*
 * Maximum stored length (including the terminating NUL) of a single token's
 * spelling: identifiers, numeric tokens, and an individual string-literal
 * token before concatenation.  C89 (ISO 9899:1990) section 2.2.4.1
 * "Translation limits" requires a conforming implementation to accept at
 * least 509 characters in a (logical, post-concatenation) string literal, so
 * this must exceed 509; the previous value of 128 was below that minimum and
 * silently truncated long literals.  Adjacent string literals are joined in a
 * separately grown buffer (read_adjacent_string_literals_ex), so the limit on
 * the concatenated result is not bounded by this constant.
 */
#define MAX_TOK_TEXT   512
#define MAX_SYMS       4096
#define MAX_LOCALS     1024
#define MAX_STRINGS    2048
#define MAX_DEFINES    512
#define MAX_MACRO_TEXT 8192

/* Function-like macro invocation argument capture.  Each argument's text is
 * stored raw, including the newlines and indentation of a multi-line call, so
 * the per-argument length must be generous: a small cap silently drops the
 * trailing argument(s) of an indented multi-line macro invocation (a
 * multi-line variadic __VA_ARGS__ tail is especially easy to overflow). */
#define MAX_MACRO_ARGS    8
#define MAX_MACRO_ARG_LEN 4096

/* General lexical block-scope nesting depth (C block scope, beyond for-init) */
#define MAX_SCOPE_DEPTH 64
#define MAX_FLOW       128
#define MAX_PROTO_PARAMS 16
#define MAX_SWITCH_CASES 512
#define MAX_ASM_NAMES 2048
#define MAX_TYPEDEFS   512
#define MAX_STRUCTS    256   /* a type holds the struct number in eight bits, so the last is only a spare */
#define MAX_FIELDS     2048
#define MAX_IFSTACK    64
#define MAX_USED_EXTRNS 512
#define MAX_USER_LABELS 256
#define MAX_ENUM_CONSTS 512
#define MAX_INCLUDE_DIRS 32

/*
 * Maximum number of array dimensions for a single object (array rank), and the
 * maximum subscript depth when indexing.  C99/C11 5.2.4.1 "Translation limits"
 * requires a conforming implementation to support at least 12 pointer, array,
 * and function declarators in any combination modifying one type, so array rank
 * is capped at 12.  Indexing a pointer-to-array adds one subscript level beyond
 * the pointed-to array's rank, so index/dereference-chain buffers are sized one
 * larger.
 */
#define MAX_ARRAY_DIMS 12
#define MAX_INDEX_DEPTH (MAX_ARRAY_DIMS + 1)


/* ------------------------------------------------------------------------- *
 * Type-kind bit encoding. A "type" is an int: low bits select the base kind,
 * high bits are flags (pointer levels, unsignedness, struct). STRUCT_SHIFT
 * carries the struct id.
 * ------------------------------------------------------------------------- */
#define TYPE_CHAR      1
#define TYPE_INT       2
#define TYPE_VOID      3
#define TYPE_LONG      4
#define TYPE_FLOAT     5   /* syntax/storage only: 32-bit opaque float */
#define TYPE_BOOL      6
#define TYPE_PTR       16
#define TYPE_PTR2      64
#define TYPE_UNSIGNED  32
#define TYPE_STRUCT    128
#define STRUCT_SHIFT   8

/* ------------------------------------------------------------------------- *
 * Storage classes.
 * ------------------------------------------------------------------------- */
#define SC_GLOBAL      1
#define SC_LOCAL       2
#define SC_PARAM       3
#define SC_FUNC        4
#define SC_EXTERN      5

extern FILE *bank_api_file;
struct Sym;
void bank_api_record(struct Sym *s, int definition);
void bank_api_records(void);

#define MIR_EXACT_KERNEL_MARKER ";@dcc.mir exact-kernel"
#define MIR_PHI_SLOT_MARKER ";@dcc.mir phi-slot"

/* ------------------------------------------------------------------------- *
 * Lexer token kinds. Single-character tokens use their ASCII code; multi-byte
 * tokens and keywords use the numbered values below (>= 256).
 * ------------------------------------------------------------------------- */
#define TOK_EOF        0
#define TOK_ID         256
#define TOK_NUM        257
#define TOK_STR        258
#define TOK_CHARLIT    259
#define TOK_INT        260
#define TOK_CHAR       261
#define TOK_VOID       262
#define TOK_UNSIGNED   263
#define TOK_SIGNED     264
#define TOK_EXTERN     265
#define TOK_STATIC     266
#define TOK_CONST      267
#define TOK_IF         268
#define TOK_ELSE       269
#define TOK_WHILE      270
#define TOK_FOR        271
#define TOK_RETURN     272
#define TOK_BREAK      273
#define TOK_CONTINUE   274
#define TOK_SIZEOF     275
#define TOK_EQ         276
#define TOK_NE         277
#define TOK_LE         278
#define TOK_GE         279
#define TOK_ANDAND     280
#define TOK_OROR       281
#define TOK_SHL        282
#define TOK_SHR        283
#define TOK_INC        284
#define TOK_DEC        285
#define TOK_ADDEQ      286
#define TOK_SUBEQ      287
#define TOK_MULEQ      288
#define TOK_DIVEQ      289
#define TOK_MODEQ      290
#define TOK_ANDEQ      291
#define TOK_OREQ       292
#define TOK_XOREQ      293
#define TOK_SHLEQ      294
#define TOK_SHREQ      295
#define TOK_TYPEDEF    296
#define TOK_REGISTER   303
#define TOK_AUTO       313
#define TOK_DO         304
#define TOK_INLINE     305
#define TOK_GOTO       306
#define TOK_ENUM       307
#define TOK_UNION      308
#define TOK_ELLIPSIS   309
#define TOK_VOLATILE  310
#define TOK_STRUCT     297
#define TOK_ARROW      298
#define TOK_LONG       299
#define TOK_FLOAT      311
#define TOK_FLOATLIT   312
#define TOK_SHORT      315
#define TOK_WSTR       314
#define TOK_BOOL       316
#define TOK_STATIC_ASSERT 317
#define TOK_NORETURN   318
#define TOK_FASTCALL   319
#define TOK_SWITCH     300
#define TOK_CASE       301
#define TOK_DEFAULT    302

/* ------------------------------------------------------------------------- *
 * Core record types.
 * ------------------------------------------------------------------------- */

struct Token {
    int kind;
    long val;
    char text[MAX_TOK_TEXT];
    char file[256];
    /* True byte length of text for TOK_STR/TOK_WSTR, since a string literal
     * may contain an embedded NUL from a \0 escape and text[] alone (a plain
     * C string) can't carry that past a strlen() call. Unused/undefined for
     * other token kinds. */
    int text_len;
};

/*
 * Snapshot of the lexer cursor for speculative look-ahead / rewind.
 *
 * The parser repeatedly saves the current lexer position, tries a speculative
 * parse (calling next_token() a few times), then rewinds if the speculation
 * does not pan out. LexState + lex_save()/lex_restore() capture the five core
 * lexer-position fields (posi, tok_start_pos, line_no, tok_line, tok) as one
 * unit so every rewind site is spelled the same way and can never forget a
 * field. Callers that must also look ahead across an integer literal's suffix
 * flags (g_tok_long_suffix / g_tok_unsigned_suffix) save and restore those two
 * globals explicitly around the lex_save()/lex_restore() pair, because most
 * rewind sites do not consume the restored token's suffix and must not perturb
 * those flags.
 */
typedef struct LexState {
    long posi;
    long tok_start_pos;
    int  line_no;
    int  tok_line;
    struct Token tok;
} LexState;

/*
 * Current function's frame-layout state, grouped so the three fields always
 * travel together: the number of locals declared so far (nlocals, also the
 * block-scope watermark that leave_scope truncates), the total local storage
 * in bytes (local_size, monotonic), and the parameter-area offset
 * (param_offset). Both the frame-sizing scan and the codegen pass must derive
 * identical frame offsets from these, so they are snapshotted/restored as a
 * unit around the speculative body scans.
 */
typedef struct FrameState {
    int nlocals;
    int local_size;
    int param_offset;
} FrameState;

/* Scalar counters and cursors restarted for each function scan/codegen pass. */
typedef struct FunctionPassState {
    int for_seq;
    int forren_n;
    int for_decl_seq;
    int for_decl_rename_index;
    int for_decl_recording;
    int scope_depth;
    int block_seq;
    int static_local_func_index;
    int static_local_seq;
    int compound_literal_seq;
    int licm_seq;
} FunctionPassState;

/* Storage-class and qualifier flags for the declaration currently parsed. */
typedef struct DeclState {
    int is_extern;
    int is_static;
    int is_inline;
    int is_noreturn;
    int is_fastcall;
    int is_const;
    int bank_typedef_const;
    int is_volatile;
    int pointee_is_volatile;
    unsigned int pointee_volatile_mask;
    int is_register;
} DeclState;

/* The base-type typedef facts a declaration's later declarators read; the
 * parameter types of a block-scope prototype overwrite them. */
typedef struct TypedefParseState {
    int array_len;
    int array_dim_count;
    int array_dims[MAX_ARRAY_DIMS];
    int base_type;
    int is_func;
    int has_proto;
    int funcptr_return_type;
    struct Sym *funcptr_result_prototype;
    int proto_nargs;
    int proto_variadic;
    int proto_types[MAX_PROTO_PARAMS];
} TypedefParseState;
void typedef_parse_save(TypedefParseState *t);
void typedef_parse_restore(const TypedefParseState *t);

/* Destination role for final output or a deferred, already-generated body. */
enum EmitSinkPurpose {
    EMIT_SINK_FINAL,
    EMIT_SINK_DEFERRED
};

typedef struct EmitSink {
    FILE *stream;
    int purpose;
} EmitSink;

struct AstNode;

/* Prefix of the local that keeps the length of the rows of a parameter. */
#define ROW_LENGTH_COPY "#row"

struct Sym {
    long s3p1_pos;              /* source position of the declarator name, 0 if none (S3p1) */
    char name[64];
    char link_name[64];
    int type;
    int storage;
    int offset;
    int size;
    int has_init;
    int init_over_byte;         /* local: has an initializer not known to fit an unsigned byte */
    long init_value;
    int init_count;
    int init_used;   /* bytes covered by init_sizes[0..init_count); every entry-list writer keeps this in sync */
    int init_cap;
    char (*init_labels)[64];
    int *init_sizes;
    int is_array;
    int is_vla;     /* C99 variable-length array: slot holds a runtime pointer */
    int is_view;    /* bind-overlay view: carries the type, has no frame slot */
    int vla_size_offset; /* frame slot holding the runtime byte size for sizeof */
    int array_len;
    int elem_size; /* stride per first-dimension element */
    int dim_count; /* C array dimensions, e.g. a[2][3] -> 2 */
    int dims[MAX_ARRAY_DIMS];   /* dims[0] may be 0 until inferred for a[][N] */
    int ctype;          /* entry in the type table if an array is behind a pointer, else 0 */
    char runtime_stride_name[64]; /* parameter, or its copy, that is the runtime inner bound */
    int row_bound_count; /* parameter `p[][n]`: bounds evaluated at entry before its own */
    int needs_extrn; /* 1 = symbol has external linkage and may need EXTRN if referenced */
    int mir_extrn_attempt_stamp; /* last mir_extrn_begin_attempt() generation
                                  * this symbol already had its EXTRN written
                                  * for; see mir_extrn_should_emit() (dcc_mir_select.c).
                                  * Zero-initialized with the rest of struct Sym,
                                  * and generation numbers start at 1, so a
                                  * fresh symbol never spuriously matches. */
    int is_defined;  /* 1 = this translation unit emits storage/PUBLIC for the symbol */
    int is_static;   /* file-scope static: internal linkage, mangle and do not PUBLIC */
    int is_volatile; /* object declared with the volatile qualifier: access-
                      * contracting fast paths must decline for it */
    int pointee_is_volatile; /* immediate pointed-to type is volatile */
    int has_volatile_access; /* a global that is, or may be, accessed through a
                              * pointer to volatile; see emit_data() */
    unsigned int pointee_volatile_mask;
    int is_register; /* object declared with the register qualifier: an MIR
                      * allocation hint copied onto MirObject and consulted by
                      * mir_allocate_registers to bias profitable
                      * register-backed values ahead of otherwise equivalent
                      * candidates - see mir_value_backs_declared_register_object. */
    int bank_pointee_const; /* source qualifier retained for generated API definitions */
    int bank_function_parameter;
    int is_narrowed_for_counter; /* source int represented as an unsigned byte
                                  * after a counting-loop range proof */
    unsigned outer_use_epoch; /* file-scope symbol: the function (note_outer_use_begin_function
                               * count) whose body has used it by name */
    long outer_use_pos;       /* with outer_use_epoch: source offset of the earliest such use */
    const char *debug_name; /* local whose internal name's stem was cut by a rename:
                             * its exact source spelling, else NULL */
    long decl_pos;   /* source offset just past the local's declarator, 0 if unknown;
                      * lets the narrowing proof see writes before its scan window */
    int is_inline;   /* function declared with inline specifier */
    int is_noreturn; /* function declared with _Noreturn: licm_scan_modified
                      * (dcc_licm.c) tolerates a call to it in an otherwise-
                      * disqualifying eligibility scan, since nothing after
                      * the call in that control-flow path is ever reached -
                      * whatever it clobbers can't matter. */
    int is_fastcall; /* function declared with __fastcall: up to 3 eligible
                      * (char/short/int/pointer, non-variadic) parameters are
                      * passed directly in HL, then DE, then BC instead of on
                      * the stack - see gen_fastcall_user_call in
                      * dcc_ast_capture.c and validate_fastcall_prototype in
                      * dcc_func.c. Phase 1: the function must be declared
                      * extern and defined out of line as hand-written #asm
                      * reading its arguments directly out of those
                      * registers - dcc does not yet generate a __fastcall-
                      * aware prologue for a plain C function body. */
    int auto_inline_boolean; /* zero-argument global comparison leaf */
    char inline_boolean_global[64];
    int predicate_mask_count; /* proved unsigned single-parameter predicate mask */
    unsigned char predicate_masks[8], predicate_less[8];
    unsigned short predicate_bounds[8];
    int auto_inline_byte; /* bounded pure byte-return tree, MIR-only substitution */
    int auto_inline_byte_predicate; /* one read-only byte access and pure byte arguments */
    struct AstNode *inline_return_expr; /* simple static inline body, if captured */
    struct AstNode *inline_stmt_expr;   /* simple void inline expression body */
    struct AstNode *inline_stmt_body;   /* simple void inline statement body */
    int inline_param_use_count[MAX_PROTO_PARAMS];
    char inline_param_names[MAX_PROTO_PARAMS][64];
    /* pointee_volatile_mask of each parameter, kept by the substitution */
    unsigned int inline_param_volatile_masks[MAX_PROTO_PARAMS];
    /* One leading local declaration in a static inline body, captured
     * separately from inline_return_expr/inline_stmt_expr/inline_stmt_body
     * (which never include it - those are built from the statements AFTER
     * it). See dcc_func.c's try_scan_inline_local_decl for the eligibility
     * scan and dcc_ast_capture.c's emit_inline_local_temp for how it's
     * materialized once per call site. */
    int has_inline_local;
    char inline_local_name[64];
    struct AstNode *inline_local_init;
    int inline_local_type;
    struct S3p4Rec *s3p4_rec;           /* records of the kept inline body's parameters and
                                         * local, set only under DCC_S3P4_VERIFY (S3p4) */
    int s3p4_nrec;
    struct AstNode *narrow_return_expr; /* captured return expr of a zero-arg,
                                         * single-return function - independent
                                         * of is_inline, used only to bound
                                         * calls like rndrm() for array-narrowing
                                         * analysis (see dcc_array_narrow.c) */
    FILE *deferred_body_file; /* buffered out-of-line body for dead static-function
                               * elimination - both a static inline's fallback body
                               * and a plain (non-inline) static function's only body */
    int deferred_body_needed;
    int stack_check_enabled;
    int has_proto;
    int proto_nargs;
    int proto_variadic;
    int proto_types[MAX_PROTO_PARAMS];
    int is_funcptr;           /* object has function-pointer declarator type */
    int funcptr_return_type;
        struct Sym *funcptr_result_prototype;
    int is_const_value;        /* local const scalar folded as immediate */
    unsigned long const_value; /* raw integer bits or IEEE float bits */
    int has_addr_cache;    /* this local array's address is materialized once
                            * at function entry into addr_cache_offset instead
                            * of being recomputed at every use (see dcc_func.c's
                            * per-function address-cache scan) */
    int addr_cache_offset; /* frame offset of the 2-byte pointer slot holding
                            * this array's address, valid when has_addr_cache */
};

struct Def {
    char name[64];
    char value[MAX_MACRO_TEXT];
    int is_func;
    int nargs;
    char params[8][32];
    int is_variadic;  /* C99 `...`: params[nargs-1] is "__VA_ARGS__" */
};

struct AsmName {
    char cname[64];
    char aname[66]; /* '_' + up to 63-char name + '\0' = 65 bytes */
};

struct TypeDef {
    int ctype;              /* its entry in the type table */
    long pos;               /* source position of its declaration */
    int gen;                /* and the source generation of that position */
    int maybe_hidden;       /* an object of the same name was declared since */
    char name[64];
    int type;
    int bank_is_const;
    int is_volatile;
    int pointee_is_volatile;
    unsigned int pointee_volatile_mask;
    int array_len; /* >0 when typedef is an array type, e.g. typedef int T[4] */
    int array_base_type; /* the type that dims belong to; below `type` when they are behind a pointer */
    int dim_count;
    int dims[MAX_ARRAY_DIMS];
    int is_func;   /* typedef names a function type, e.g. typedef int F(int); */
    int has_proto;
    int proto_nargs;
    int proto_variadic;
    int proto_types[MAX_PROTO_PARAMS];
    int funcptr_return_type;
    struct Sym *funcptr_result_prototype;
};

struct FieldDef {
    char name[64];
    int type;
    int ctype;                  /* as Sym.ctype */
    struct Sym *funcptr_prototype;
    int is_const;
    int is_volatile;
    unsigned int pointee_volatile_mask;
    int offset;
    int size;
    int is_array;
    int array_len;
    int elem_type;
    int elem_size;
    int dim_count;
    int dims[MAX_ARRAY_DIMS];
    int parent_struct_id; /* which struct/union owns this field */
    int is_anonymous;   /* unnamed C11 struct/union member; owns layout/init slot */
    int is_promoted;    /* synthetic lookup alias through an anonymous member */
    int bit_width;      /* >0 for C89 int bitfield */
    int bit_shift;      /* bit offset within containing 16-bit storage unit */
    unsigned int bit_mask;
};

struct StructDef {
    char name[64];
    int first_field;
    int field_count;
    int size;
    int is_union; /* 1 = union: all fields at offset 0, size = max(field_sizes) */
    int is_complete; /* 1 once its member list has been parsed */
    int scope_depth;
    int for_depth; /* block depth of a for-init tag, whose scope_depth is its loop's */
    int definition_had_errors;
    int local_anon; /* anonymous struct/union defined inside a function body; merge_local_anon_struct() folds equal re-parses of one definition into one entry */
    long definition_pos;
    long mention_pos;           /* the token after the tag where the entry was made */
    long definition_generation;
    long mention_generation;
};

/* Constant-folding value: a raw 32-bit payload plus the dcc type it carries. */
struct ConstVal {
    unsigned long u;
    int type;
};

/* One operand of a fast byte-comparison/branch peephole. */
struct ByteOperand {
    int kind;          /* 1 = IX direct byte, 2 = constant, 3 = global byte array[index],
                         * 4 = *p, p an IX-direct pointer-to-unsigned-char local/param,
                         * 5 = p[i], p an IX-direct pointer-to-byte and i const/IX-direct int
                         *     or unsigned byte (e.g. a narrowed loop counter),
                         * 6 = low byte of IX-direct scalar plus optional IX-direct scalar/const */
    struct Sym *sym;
    struct Sym *idx_sym;
    long val;
};

/* ------------------------------------------------------------------------- *
 * Shared global state. Defined once in dcc_state.c; declared extern here so
 * every module can reach the source buffer, lookahead token, symbol tables
 * and per-function codegen flags without passing them around.
 * ------------------------------------------------------------------------- */

/* assembler symbol-name table + command-line options */
extern struct AsmName asm_names[MAX_ASM_NAMES];
extern int nasm_names;
/* printf-family float/long/hex/octal support: tristate, not boolean.
 * 0 = auto (default: per-call-site detection, conservative-assume-all for a
 * non-literal format string), 1 = -f<x>io forces every call site to support
 * it, -1 = -fno-<x>io forces every call site to NOT support it (even a
 * literal format string that actually uses it, or the conservative
 * non-literal fallback) - an explicit assertion by the caller that no call
 * site anywhere in this translation unit needs it, for trimming the
 * conservative fallback's cost when a non-literal format string is known to
 * be safe. */
extern int opt_floatio;
extern int opt_longio;      /* -flongio/-fno-longio: 32-bit (long) printf format specifiers */
extern int opt_hexio;       /* -fhexio/-fno-hexio: %x/%X printf format specifiers */
extern int opt_octio;       /* -foctio/-fno-octio: %o printf format specifiers */
extern int opt_module;      /* -c/-module: emit linkable helper module, not final app TU */
extern int opt_stack_size;  /* bytes reserved above heap for C stack */
extern int opt_stack_check; /* -fstack-check: emit a stack-overflow guard at function entry */
extern int opt_no_narrow;   /* -fno-narrow: disable every int-array/scalar/for-counter
                              * byte-narrowing pass (dcc_array_narrow.c), so a build can be
                              * diffed against a normal one to isolate a narrowing-introduced
                              * output difference from any other cause - see
                              * scripts/runall.py -NarrowDiff. */
extern int opt_debug;       /* -g: emit source-level debug annotations */
extern int opt_debug_lines; /* -gline: optimized code with line/function annotations only */
#define DEBUG_METADATA_ENABLED (opt_debug || opt_debug_lines)
extern int g_main_has_args; /* final app reserves hidden argc/argv startup BSS */

/* typedef table */
extern struct TypeDef typedefs[MAX_TYPEDEFS];
extern int ntypedefs;
int enter_typedef_scope(void);
void leave_typedef_scope(int previous_base);

/* struct/union + field tables */
extern struct StructDef struct_defs[MAX_STRUCTS];
extern int nstruct_defs;
extern struct FieldDef field_defs[MAX_FIELDS];
extern int nfield_defs;

/* Capture / restore the live lexer cursor `g_lex` as one unit (a plain struct
 * copy). Defined in dcc_preproc.c alongside next_token(). */
LexState lex_save(void);
void lex_restore(const LexState *s);
/* in-progress field metadata (filled while parsing one declarator) */
extern int current_field_array_elem_size;

/* source buffer + lexer position + lookahead token */
extern char *src;
extern long src_len;
/* Bumped every time `src`/`src_len` is reassigned to point at different
 * text (initial preprocessing, replace_source_range's in-place macro
 * expansion, dcc_global_scan.c's pre-pass save/restore) - lets
 * source_location_at's precomputed line table (dcc_diag_emit.c) detect that
 * it must rebuild rather than answer from stale text. */
extern long g_src_generation;
void enter_tag_scope(void);
void leave_tag_scope(void);
void enter_for_init_tags(void);
void exit_for_init_tags(int for_seq);
void leave_for_tags(int for_seq);
/* The live lexer cursor: current read position, current token's start
 * position, current line, the token's line, and the one-token lookahead.
 * Grouped into a single struct so the fields always travel together and a
 * speculative parse can snapshot/rewind them with one struct copy
 * (lex_save()/lex_restore()). */
extern LexState g_lex;
extern EmitSink g_emit_sink;
extern const char *input_name;
extern const char *output_name;
extern char current_file_name[256];
extern char predefined_date_text[16];
extern char predefined_time_text[16];

/* symbol tables */
extern struct Sym globals[MAX_SYMS];
extern int nglobals;
extern struct Sym locals[MAX_LOCALS];
extern FrameState g_frame;

/* preprocessor macro table */
extern struct Def defs[MAX_DEFINES];
extern int ndefs;

/* #if/#ifdef conditional-inclusion stack */
extern int if_parent_active[MAX_IFSTACK];
extern int if_this_active[MAX_IFSTACK];
extern int if_seen_else[MAX_IFSTACK];
extern int if_branch_taken[MAX_IFSTACK];
extern int if_sp;
extern int pp_active;

/* string-literal pool */
extern char *strings[MAX_STRINGS];
extern int string_wide[MAX_STRINGS];
extern int string_len[MAX_STRINGS];
extern int nstrings;

/* deferred EXTRN emission list */
extern struct Sym *used_extrns[MAX_USED_EXTRNS];
extern int nused_extrns;

/* per-function code-generation state */
extern int label_id;
/* Closing-brace source location of the current function body, captured when
 * the body always exits so finish_function_mir can map the shared return
 * label to the closing brace. 0 = none. */
extern int g_func_close_line;
extern char g_func_close_file[256];
extern int current_return_type;
extern int parse_function_return_type;
extern int current_local_bytes;
extern int max_function_local_bytes;
extern int current_function_has_vla;
extern int g_inline_body_buffering;
extern int g_buffering_epoch;

/* loop/switch nesting depth */
extern int nflow;

/* C99 for-init declaration scoping (see dcc_state.c for details) */
extern FunctionPassState g_func_pass;
extern int g_for_decl_saw_nonobject;
extern const char *g_for_init_reject;
void make_for_rename_name(char *dst, int dstsz, const char *from, int for_seq, int rename_index);
void add_for_scope_rename(int for_seq, const char *from);
void for_scope_rename_reset(int for_seq);
int for_scope_rename_count(int for_seq);
const char *for_active_rename_target(int index);
const char *enter_for_decl_rename(const char *name);
const char *enter_block_decl_rename(const char *name);
void note_outer_use_begin_function(long body_start);
void note_outer_use(struct Sym *symbol, long pos);
const char *enter_static_local_rename(const char *name,
                                      const char *backing_name);
void push_for_rename(const char *from, const char *to);
void pop_for_rename(void);

/* General lexical block scope stack (see dcc_state.c).  enter_scope/leave_scope
 * bracket every { } block in both the frame-sizing scan and codegen.  Codegen
 * rebuilds the locals table exactly as the scan did, so both passes truncate
 * nlocals on block exit and a local declared in an inner block stops resolving
 * once the block ends. */
extern int g_scope_watermark[MAX_SCOPE_DEPTH];
void enter_scope(void);
void leave_scope(void);
int vla_scope_ensure_save_slot(void);
int vla_active_scope_depth(void);
void capture_vla_save_sp(int off);
void capture_vla_restore_sp(int off);
void capture_vla_restore_for_flow(int floor_depth);
int  vla_record_fwd_goto(int label_index, int line);
void vla_resolve_fwd_gotos(int label_index);
void vla_snapshot_user_label(int label_index);
int  vla_jump_enters_label_scope(int label_index);
void capture_vla_restore_to_label_scope(int label_index);
struct Sym *find_local_decl(const char *name);

extern int errors;
extern int warnings;
/* Non-zero while code emission is suppressed: 1 for gate probes, 2 for the
 * frame-sizing pass (ast_scan_for_stmt). */
extern int scan_mode;
extern DeclState g_decl;
extern int expr_result_dead;
extern int g_tok_long_suffix; /* set by lexer when L/l suffix seen on integer literal */
extern int g_tok_unsigned_suffix; /* set for U/u suffix or non-decimal unsigned-int literal */
extern int g_parse_type_was_enum; /* most recent parse_base_type consumed enum */

/* Pending #asm block output buffered to avoid duplicate emission from posi save/restore */
extern char pending_asm_buf[8192];
extern int  pending_asm_len;
extern int  asm_suppress_depth;
extern int g_dead_replay_depth; /* suppressed levels that only replay dead statements */
extern int  g_diag_error_count;
void flush_pending_asm(void);
void pp_reset_asm_dedupe(void);

/* ---- whole-file global-write pre-scan (dcc_global_scan.c) -------------- */
extern char g_current_compiling_func[64];
extern char g_current_compiling_func_file[256];
extern int  g_current_compiling_func_line;
void scan_global_write_info(void);
void reset_preproc_scan_state(void);
int global_text_write_count(const char *name);
int global_text_addr_taken_count(const char *name);
int global_text_written_in_function(const char *name, const char *func);
int global_text_field_addr_taken_count(const char *base, const char *field);
int global_text_field_all_writes_byte_constants(
    const char *base, const char *field);

/* user-defined goto labels (function-scoped) */
extern char ulabel_names[MAX_USER_LABELS][64];
extern int  ulabel_ids[MAX_USER_LABELS];
extern int  ulabel_defined[MAX_USER_LABELS];
extern int  ulabel_referenced[MAX_USER_LABELS];
extern int  ulabel_vla_snap_depth[MAX_USER_LABELS];
extern int  ulabel_vla_snap_off[MAX_USER_LABELS][MAX_SCOPE_DEPTH];
/* A forward goto issued from OUTSIDE every VLA scope: if the label turns out to
 * be inside a VLA scope, that jump enters the scope of a VLA and is rejected. */
extern int  ulabel_shallow_fwd_ref[MAX_USER_LABELS];
extern int  nulabels;

/* enum constants (file-scoped) */
extern char enum_const_names[MAX_ENUM_CONSTS][64];
extern int  enum_const_values[MAX_ENUM_CONSTS];
extern int  nenum_consts;
extern int  enum_scope_base;
extern int  enum_file_count;

/* communicates array length from array-typedef through parse_base_type */
extern int g_typedef_array_len;
extern int g_typedef_array_dim_count;
extern int g_typedef_array_dims[MAX_ARRAY_DIMS];
extern int g_typedef_base_type;
extern int g_typedef_is_func;
extern int g_typedef_has_proto;
extern int g_typedef_funcptr_return_type;
extern struct Sym *g_typedef_funcptr_result_prototype;
extern int g_typedef_proto_nargs;
extern int g_typedef_proto_variadic;
extern int g_typedef_proto_types[MAX_PROTO_PARAMS];

/* counter for naming anonymous structs/unions uniquely */
extern int g_anon_struct_counter;

/* most recently parsed function prototype/parameter-list metadata */
extern int g_proto_has;
extern int g_proto_nargs;
extern int g_proto_variadic;
extern int g_proto_types[MAX_PROTO_PARAMS];
extern int g_funcptr_decl_array_len;
extern int g_funcptr_decl_is_array;
extern int g_funcptr_is_funcret_decl;
extern int g_funcptr_has_proto;
extern int g_funcptr_return_type;
extern struct Sym *g_funcptr_result_prototype;
extern int g_funcptr_proto_nargs;
extern int g_funcptr_proto_variadic;
extern int g_funcptr_proto_types[MAX_PROTO_PARAMS];
extern int g_ptr_array_dim_count;
extern int g_type_name_row;
extern int g_ptr_array_dims[MAX_ARRAY_DIMS];
extern int g_ptr_array_elem_size;
extern char g_ptr_array_runtime_stride_name[64];
extern int g_last_array_dim_count;
extern int g_last_array_dims[MAX_ARRAY_DIMS];

/* C99 VLA: parse_array_declarator_dims() captures the first-dimension size
 * expression here when it is not a constant, so the local-declaration codegen
 * can re-emit it at the declaration site to allocate the block at run time. */
extern int g_vla_pending;
extern long g_vla_dim_posi;
extern long g_vla_dim_tok_start;
extern int g_vla_dim_line;
extern int g_vla_dim_tok_line;
extern struct Token g_vla_dim_tok;

/* C99 VLA block-scope reclamation: for each open block scope depth, the frame
 * offset of a hidden slot holding the SP to restore to when the scope exits
 * (0 = the scope has no VLA).  flow_scope_depth records the scope depth at each
 * loop/switch entry so break/continue can reclaim the VLAs allocated inside. */
extern int g_vla_scope_off[MAX_SCOPE_DEPTH];
extern int flow_scope_depth[MAX_FLOW];

/* Forward-goto VLA metadata. Snapshots identify the scopes active at each
 * goto; resolving a target validates scope entry and records MIR reclamation.
 * Metadata IDs retain the established label numbering across parser passes. */
#define MAX_VLA_FWD_GOTOS MAX_LOCALS
struct VlaFwdGoto {
    int label_index;                 /* target label (index into ulabel_*)   */
    int fixup_id;                    /* stable metadata ID, not an emitted stub */
    int snap_depth;                  /* g_func_pass.scope_depth at the goto             */
    int snap_off[MAX_SCOPE_DEPTH];   /* g_vla_scope_off snapshot at the goto  */
    int line;                        /* goto source line, for diagnostics     */
    int mir_point;                   /* MIR restore point owned by this goto, or -1 */
};
extern struct VlaFwdGoto g_vla_fwd_gotos[MAX_VLA_FWD_GOTOS];
extern int g_vla_fwd_ngoto;

/* ------------------------------------------------------------------------- *
 * Cross-module function prototypes, grouped by owning module. (Generated to
 * match each definition exactly; the compiler verifies the match.)
 * ------------------------------------------------------------------------- */

/* ---- asmname ---- */
int asm_name_must_mangle(const char *cname);
int asm_name_is_internal_public(const char *cname);
const char *asm_name_for_runtime(const char *cname);
const char *asm_name_for(const char *cname);
void asm_name_check_public_collision(const char *cname);
const char *sym_asm_name(struct Sym *s);

/* ---- printf-family per-call-site entry-point selection ---- */
int asm_printf_family_fmt_arg_index(const char *cname);
void asm_scan_format_specifiers(const char *s, int *needs_float, int *needs_long,
                                 int *needs_hex, int *needs_octal);
#define ASM_PF_VARIANT_COUNT 24 /* 8 functions, each long, float or both */
const char *asm_pf_call_join(const char *name, const char *needed);
int asm_pf_call_supports(const char *name, const char *needed);
const char *asm_name_for_pf_call(const char *cname, int needs_float, int needs_long);

/* ---- diag_emit ---- */
void fatal(const char *msg);
void init_predefined_macro_texts(void);
void dcc_copy_str(char *dst, size_t dstsz, const char *src);

/* ---- bind-stat counters (scaffold; removed by S8) ----------------------
 * With DCC_BIND_STATS set, every guess or repair the AST-binding series
 * deletes counts itself under a "<id>.<what>" key, and each function prints
 * `; BIND-STATS fn=NAME key=count ...` to stderr. Off by default. */
#define BIND_STATS_MAX 512
struct BindStat {
    const char *key;
    unsigned long count;
};
extern struct BindStat g_bind_stats[BIND_STATS_MAX];
extern int g_bind_stats_count;
extern int g_bind_stats_enabled;
int bind_stats_enabled(void);
void bind_stat(const char *key);
/* Counts a key composed at run time, `a.b[.c]`; the key is interned. */
void bind_stat_join(const char *a, const char *b, const char *c);
void bind_stats_flush(const char *function);
void source_location_at(long ofs, char *filebuf, int filebufsz, int *linep);
const char *dcc_diag_code_for_message(const char *msg);
void dcc_error_at(const char *file, int line, long ofs, const char *msg, const char *near_text);
void error_here(const char *msg);
void warn_at(const char *file, int line, const char *msg);
void *xmalloc(size_t n);
char *dcc_read_stream_text(FILE *stream, long *size_out, const char *error_msg);
int new_label(void);
void emit(const char *s);
int is_ident_start(int c);
int is_ident_char(int c);
int peekc(void);
int getc_src(void);

/* ---- preproc / lexer ---- */
void macro_expand_argument_text(const char *in, char *out, int outsz, int depth);
void pp_recompute_active(void);
void parse_preprocessor_line(void);
void skip_ws_and_comments(void);
int keyword_kind(const char *s);
int read_escape(void);
long parse_number_string(const char *s);
unsigned long parse_float_literal_bits(const char *text);
int parse_escape_string_char(const char **ps);
int parse_charlit_string_value(const char *s, long *out);
void replace_source_range(long start, long end, const char *text);
void trim_arg(char *s);
int read_macro_call_args(char args[MAX_MACRO_ARGS][MAX_MACRO_ARG_LEN], int *nargs, int variadic_named_count);
void append_macro_string_literal(const char *arg, char *out, int *oip, int outsz);
int macro_param_index(int di, const char *ident);
int read_macro_call_args_text(const char **pp, char args[MAX_MACRO_ARGS][MAX_MACRO_ARG_LEN], int *nargs,
                                     int variadic_named_count);
void macro_expand_argument_text(const char *in, char *out, int outsz, int depth);
void paste_tokens_in_text(char *s);
int replacement_param_raw_context(const char *start, const char *param_start, const char *param_end);
void expand_function_macro(int di, char args[MAX_MACRO_ARGS][MAX_MACRO_ARG_LEN], char *out, int outsz);
int macro_value_is_float_literal(const char *s);
int macro_number_should_expand_textually(const char *s);
int define_number_value(const char *name, long *out, int depth);
void next_token(void);
int accept(int k);
void expect(int k);

/* ---- types ---- */
int find_enum_const(const char *name);
int is_type_qualifier_token(int k);
int is_restrict_qualifier_token(void);
void skip_parameter_array_qualifiers(void);
void skip_type_qualifiers(void);
int skip_type_qualifiers_volatile(void);
int type_struct_id(int type);
int make_struct_type(int id);
int type_size(int type);
int type_scalar_atom_count(int type);
int type_brace_atoms_at(int type, int offset, int string_unit);
int type_is_long(int type);
int type_is_float(int type);
int type_is_bool(int type);
int type_is_unsigned(int type);
int type_is_arith(int type);
int promote_int_type(int type);
int common_arith_type(int a, int b);
int object_array_size(int type, int count);
int row_bytes(int type, const int *dims, int dim_count);
int typedef_row(const TypedefParseState *t, int type);
void append_typedef_row(const TypedefParseState *t);
int target_size_multiply(int left, int right, int *result);
int type_ptr_depth(int type);
int type_add_ptr(int type);

/* The table of derived types (dcc_ctype.c). */
enum CTypeKind { CT_NONE, CT_BASE, CT_POINTER, CT_ARRAY, CT_FUNCTION };
extern int g_base_ctype;    /* the type that parse_base_type() read last */
int ct_pointer(int target);
int ct_array(int element, int count);
int ct_function(int result, const int *params, int nparams, int variadic, int has_proto);
int ct_from_code(int code);
int ct_base(int code);
int ct_kind(int t);
int ct_target(int t);
int ct_count(int t);
int ct_size(int t);
int ct_grouped_name_size(int base);
int ct_code(int t);
int ct_declarator(int base);
int ct_declarator_if_needed(int base);
int ct_type_name(void);
int ct_has_row(int t);
int ct_deep_levels(int t);
int ct_is_kept(int t);
int ct_hide_typedef_array(int base, int t);
void ct_settle_row(int t);
int ct_value(int t);
int ct_element(int t);
int ct_points_to_function(int t);
int ct_is_plain_function_pointer(int t);
int ct_result(int t);
int ct_dimensions(int t, int *dims, int max);
int ct_parameter(int t);
int ct_audit_enabled(void);
void ct_audit(const char *what, const char *name, int t, int code, const int *dims, int dim_count);
int type_decay_ptr(int type);
int type_index_elem_size(int type);
int sym_array_inner_count_from(struct Sym *s, int from_dim);
int sym_array_index_elem_size(struct Sym *s, int index_count);
int sym_pointer_array_index_elem_size(struct Sym *s, int cur_type, int index_count);
void infer_omitted_first_dim_from_init(struct Sym *s, int init_elems);
int find_struct_def(const char *name);
int add_struct_def(const char *name, int declares_tag, int anonymous);
struct FieldDef *find_field_def(int struct_id, const char *field_name);
void parse_struct_definition(int struct_id);
int find_typedef(const char *name);
void add_typedef_name_ex(const char *name, int type, int array_len, int is_func,
                         int is_volatile, int pointee_is_volatile);
void add_typedef_name(const char *name, int type, int array_len);
int parse_base_type(void);
int is_unsupported_target_type_name(const char *name);
int parse_type(void);
void advance_pointer_qualifiers(void);
void skip_type_name_param_list(void);
int parse_type_name_decl(int *typep, int *sizep);
int parse_type_name_dimensions(int *typep, int *sizep, int *dims);
int parse_sizeof_type_name(int *typep, int *sizep, int *dims);

/* ---- constexpr ---- */
int parse_typed_const_int_expr(void);
int parse_typed_array_bound_expr(void);
int parse_typed_designator_index_expr(void);
long parse_typed_const_expr_long(void);
int parse_typed_enum_const_expr(void);
long parse_typed_const_long_expr(void);
void parse_static_assert_decl(void);
int starts_type(void);
int find_type_name(const char *name);
void note_typedef_hider(const char *name);
long ast_block_decl_pos(const char *name);

/* ---- symbols ---- */
struct Sym *find_local(const char *name);
struct Sym *find_global(const char *name);
/* The compiler-only name "#G<index>" of a file-scope symbol: find_global and
 * find_sym resolve it to that symbol whatever local the current scope
 * declares under the spelling; 0 when `symbol` is not in globals[]. */
int global_bound_name(const struct Sym *symbol, char *out, size_t size);
struct Sym *find_sym(const char *name);
int is_global_char_array_sym(struct Sym *s);
int declared_array_length(const struct Sym *s);
struct Sym *add_global(const char *name, int type, int storage);
void drop_globals_from(int first);
void drop_strings_from(int first);
struct SymTablesSave;
struct SymTablesSave *sym_tables_save(void);
void sym_tables_restore(struct SymTablesSave *s);
struct ScopeTables;
struct ScopeTables *scope_tables_save(void);
void scope_tables_restore(struct ScopeTables *t);
struct IdentCountsSave;
struct IdentCountsSave *ident_counts_save(void);
void ident_counts_restore(struct IdentCountsSave *s);
struct Sym *add_local_known(const char *name, int type, int storage, int offset, int bytes);
struct Sym *add_block_extern_alias(const char *name, const char *link_name,
                                   int type, int bytes);
struct Sym *add_local_alloc(const char *name, int type, int bytes);
struct Sym *add_compound_literal_local(int type, int size, const int *dims,
                                       int dim_count);
struct Sym *add_param_alloc(const char *name, int type);
int add_string_ex(const char *s, int len, int is_wide);
char *read_adjacent_string_literals_ex(int *is_widep, int *lenp);
char *read_char_array_string_initializer(int allow_brace, int *is_widep, int *lenp);
void record_extern_reference(struct Sym *s);
void emit_deferred_extrns(void);
int sym_can_ix_direct(struct Sym *s);
int is_global_word_sym(struct Sym *s);
int base_struct_id_from_type(int type);
int type_is_incomplete_struct(int type);
void check_local_object_complete(const char *name, int type);
int parse_offsetof_value(void);

/* ---- fold ---- */
unsigned long cf_mask_for_type(int type);
unsigned long cf_sign_bit_for_type(int type);
long cf_signed_value(struct ConstVal v);
int cf_promote_type(int type);
int cf_common_arith_type(int a, int b);
void cf_cast_to_type(struct ConstVal *v, int type);
void cf_convert_to_type(struct ConstVal *v, int type);
unsigned long cf_parse_integer_literal_bits(const char *text);
int cf_parse_primary(struct ConstVal *out);
int cf_parse_unary(struct ConstVal *out);
int cf_parse_mul(struct ConstVal *out);
int cf_parse_add(struct ConstVal *out);
int cf_parse_shift(struct ConstVal *out);
int cf_parse_rel(struct ConstVal *out);
int cf_parse_eq(struct ConstVal *out);
int cf_parse_band(struct ConstVal *out);
int cf_parse_bxor(struct ConstVal *out);
int cf_parse_bor(struct ConstVal *out);
int cf_parse_land(struct ConstVal *out);
int cf_parse_lor(struct ConstVal *out);
int cf_parse_cond(struct ConstVal *out);
int try_parse_const_expr_value(struct ConstVal *out);
int try_parse_speculative_const_expr_value(struct ConstVal *out);
int try_parse_integer_const_expr_value(struct ConstVal *out);

/* ---- expr ---- */
int sizeof_parse_type_operand(int *typep);
int parse_constant_sizeof(void);
int ast_parse_constant_sizeof(void);
int type_is_struct_object(int type);
int same_struct_type(int a, int b);
int parse_funcptr_declarator(int *ptype, char *name, int namesz);
void parse_funcptr_prototype_suffix(void);
extern int g_prototype_params_only;
int parse_abstract_funcptr_declarator(int *ptype);
int char_array_string_initializer_extent(int elem_type, int allow_brace);
int char_array_string_initializer_size(int base_type);
void parse_array_declarator_dims(int base_type, int *total_len, int *first_stride_bytes, int allow_empty_first);
int parse_parenthesized_array_declarator(int base_type, char *name, int namesz,
                                         int *total_len, int *first_stride_bytes);
int array_dim_has_runtime_identifier(void);
void skip_array_dim_to_close(void);
int initializer_array_extent(int elem_type, const int *dims, int dim_count);
void compound_literal_open_dimension(int elem_type, int *size, int *dims,
                                     int dim_count);
int find_or_alloc_user_label_index(const char *name);
int define_user_label(const char *name);
int find_or_alloc_user_label_index(const char *name);
void check_undefined_user_labels(void);
int parse_enum_const_value(void);
int expected_arg_type(struct Sym *fn, int arg_index, int *ptype);
int paren_starts_cast(void);

/* ---- decl ---- */
int parse_float_init_literal(unsigned long *bits);
int type_is_const_scalar_candidate(int type);
int try_parse_local_const_initializer(int type, unsigned long *valuep);
int decide_const_fold_local(const char *src_name, int type, int has_array,
                            unsigned long *valuep);
int try_parse_auto_const_init_value(int type, long *valuep);
void capture_local_array_init_constant(struct Sym *s, int elem_type, int index, long v);
void capture_local_init_constant(struct Sym *s, int off, int type, long v);
void capture_local_init_expr(struct Sym *s, int off, int type);
void capture_local_array_init_expr(struct Sym *s, int elem_type, int index);
void capture_local_init_zero_bytes(struct Sym *s, int off, int count);
void capture_local_string_initializer(struct Sym *s, int baseoff, int count, const char *str, int n);
void parse_auto_struct_scalar_initializer(struct Sym *s, int off, int type);
void parse_auto_struct_array_initializer(struct Sym *s, int baseoff, int elem_type, int count, int elem_size);
long parse_struct_init_const_value(void);
unsigned int bitfield_init_part(struct FieldDef *fd, long v);
unsigned int bitfield_field_mask(struct FieldDef *fd);
int next_parent_field_index(int sid, int start);
unsigned int pack_struct_bitfield_unit(int sid, int i, struct FieldDef *fd,
                                       int allow_promoted_owner, int had_brace,
                                       int *unit_offs, unsigned int *unit_vals,
                                       int *nunits, int cap,
                                       int *out_unit_off, int *out_k,
                                       int *out_stop);
void parse_auto_struct_initializer(struct Sym *s, int baseoff, int type);
void parse_auto_struct_initializer_list(struct Sym *s);
void parse_auto_struct_array_initializer_list(struct Sym *s);
int sym_array_elems_from_level(struct Sym *s, int level);

/* The array an initializer list fills, as the initializer walkers see it:
 * the innermost element and every bound, whether the array is a declared
 * object (struct Sym) or a struct member (struct FieldDef).  DIMS points into
 * that object and is only valid while the object is. */
struct InitArray {
    int elem_type;
    int leaf_size;          /* bytes of one innermost element */
    int dim_count;
    const int *dims;        /* dims[0] is 0 while a file-scope extent is open */
    int array_len;
};
void init_array_from_sym(struct InitArray *a, struct Sym *s);
void init_array_from_field(struct InitArray *a, struct FieldDef *fd);
int init_array_elems_from_level(const struct InitArray *a, int level);
int init_array_designators(const struct InitArray *a, int *level);
int init_array_brace_level(const struct InitArray *a, int level, int pos);
int init_array_string_level(const struct InitArray *a, int level, int pos);
int sym_array_total_elems(struct Sym *s);
void parse_auto_array_scalar_initializer(struct Sym *s, int elem_type, int *np);
void parse_auto_array_initializer_level(struct Sym *s, int elem_type, int *np, int level);
void parse_auto_array_initializer_list(struct Sym *s, int elem_type);
int parse_auto_char_array_string_initializer(struct Sym *s, int elem_type);
void parse_local_decl_after_type(int base);

/* ---- local declarator front end (dcc_declarator.c) ---- */

/* Which declaration pass a caller stands for. SCAN is the
 * frame-sizing body (top-level scan and nested ast_scan_decl_span): it sizes the
 * frame and never notes MIR or debug information. CAPTURE is the code-generation
 * body, also used by the ast_stmt_supported probe under scan_mode (whose MIR is
 * neutralised afterwards). Function-scope statics are mode-independent and have
 * their own entry points. */
enum DeclMode {
    DECL_MODE_SCAN,
    DECL_MODE_CAPTURE,
    DECL_MODE_BIND      /* AST build: resolves like CAPTURE, installs nothing */
};

enum DeclResolveStatus {
    DECL_RESOLVE_OBJECT,    /* an object declarator was resolved */
    DECL_RESOLVE_FUNCTION,  /* a block function declaration; already declared */
    DECL_RESOLVE_STOP,      /* leave the declarator list, then expect(';') */
    DECL_RESOLVE_ABORT      /* return without expecting ';' */
};

/* The base type of a declaration and the qualifier globals every declarator of
 * the list starts from (a declarator may change g_decl). */
struct DeclBase {
    int type;
    int ctype;              /* its entry in the type table */
    int is_volatile;
    int pointee_is_volatile;
    unsigned int pointee_volatile_mask;
};

struct FuncptrProtoSnapshot {
    int direct_return_type;
    struct Sym *direct_result_prototype;
    int direct_has_proto;
    int direct_nargs;
    int direct_variadic;
    int direct_types[MAX_PROTO_PARAMS];
    int typedef_has_proto;
    int typedef_return_type;
    struct Sym *typedef_result_prototype;
    int typedef_nargs;
    int typedef_variadic;
    int typedef_types[MAX_PROTO_PARAMS];
};

/* Where the lexer stood at a variable-length array's bound expression. */
struct VlaBoundSnapshot {
    long posi;
    long tok_start_pos;
    int line_no;
    int tok_line;
    struct Token tok;
};

/* The operations that read or write function-replay state during resolve:
 * local lookup, the rename stack and ordinals, the const-fold decision, the
 * narrowing look-aheads and the block function declaration. A caller outside
 * the replay can supply its own table; DECL_ENV_LIVE is the replay environment.
 * Resolve still depends directly on: the lexer, the parser globals listed on
 * LocalDeclResult (array geometry, function-pointer prototype, VLA bound),
 * g_decl, g_func_pass.for_decl_seq and g_for_decl_saw_nonobject (for-init
 * detection), scan_mode (redefinition diagnostics), error_here and
 * check_local_object_complete (diagnostics), local_name_used_ahead (prune
 * decision) and, for statics, decl_parse_static_declarator, which takes no
 * environment. */
struct DeclEnv {
    /* Innermost-scope lookup of an internal name (find_local_decl). */
    struct Sym *(*find_local)(const char *name);
    /* Internal name for an object declarator: the for-init rename inside a
     * for-init, else the block rename. The live version consumes ordinals,
     * pushes the rename stack and may fatal. */
    const char *(*rename_local)(const char *name);
    /* Internal name of a function-scope static (live: pushes the rename stack). */
    const char *(*rename_static)(const char *name, const char *backing_name);
    /* Next unused name of a static's backing global (live: consumes static_local_seq). */
    void (*static_backing_name)(char *buf, size_t size);
    /* Decide whether a const scalar folds to a constant (decide_const_fold_local).
     * Installs nothing; the install creates the folded local. */
    int (*const_fold)(const char *src_name, int type, int has_array, unsigned long *valuep);
    /* Narrowing look-aheads (speculative AST builds over the rest of the block). */
    int (*narrow_int_array)(const char *name, int type, int arrlen, int total_elems);
    int (*narrow_register_scalar)(const char *name, int type, int is_register,
                                  int arrlen, int total_elems);
    int (*narrow_for_counter)(const char *name, int type, int arrlen, int total_elems);
    /* Whether the rest of the block names it (local_name_used_ahead). */
    int (*used_ahead)(const char *name);
    /* A block-scope function declarator (declare_block_function). */
    void (*declare_function)(const char *name, int type, int is_funcret);
};

extern const struct DeclEnv DECL_ENV_LIVE;
extern const struct DeclEnv DECL_ENV_BIND;
/* DECL_ENV_BIND, or its form without narrowing look-aheads inside one. */
const struct DeclEnv *ast_bind_env(void);

/* One resolved declarator. Parsing and resolving are NOT read-only: they
 * consume tokens and write the parser globals, in this order:
 * parse_block_funcptr_declarator (g_decl, g_funcptr_*), the rename
 * (env->rename_local / env->rename_static), parse_array_declarator_dims
 * (g_last_array_*, g_vla_*, current_field_array_elem_size),
 * env->declare_function, the env->narrow_* look-aheads, env->find_local and
 * env->const_fold (which consumes the initializer on success). Everything
 * else that mutates replay state is an environment call; the install
 * (decl_install_local / decl_install_static) is the only writer of the frame
 * and locals table. */
struct LocalDeclResult {
    char source_name[64];
    char name[64];              /* internal name, after the rename decision */
    int type;
    int ctype;                  /* as Sym.ctype */
    int direct_funcptr;
    int funcret;                /* a function returning a pointer to function, not an object */
    int arrlen;
    int total_elems;
    int bytes;                  /* frame bytes (static: storage bytes); 0 when existing != NULL in EMIT */
    int narrowed_as_counter;
    int narrow_kind;            /* which look-ahead narrowed the type: 1 array, 2 register scalar, 3 counter; 0 none */
    char backing_name[64];      /* static only: global backing the local alias */
    struct Sym *existing;       /* same-scope duplicate or (static) alias; NULL = allocate */
    int is_const_folded;        /* the declarator folds to const_value; the install adds the zero-storage local */
    unsigned long const_value;  /* the folded value, as Sym.const_value */
    int pruned;                 /* no initializer, fresh slot and never referenced again: the caller may pop it */

    /* Parser globals the install reads, copied at the end of resolve (where the
     * installers read them live). */
    int elem_stride;            /* current_field_array_elem_size; 0 = use the element size */
    int dim_count;              /* g_last_array_dim_count */
    int dims[MAX_ARRAY_DIMS];   /* g_last_array_dims */
    int ptr_dim_count;          /* g_ptr_array_*: pointer-to-array row geometry */
    int ptr_elem_size;
    int ptr_dims[MAX_ARRAY_DIMS];
    int vla_pending;            /* g_vla_pending */
    long s3p1_pos;              /* source position of the declarator name (S3p1) */
    long end_pos;               /* source position after the declarator */
    int init_over_byte;         /* as Sym.init_over_byte */
    struct VlaBoundSnapshot vla_bound;  /* g_vla_dim_* */
    struct FuncptrProtoSnapshot funcptr;    /* g_funcptr_* and g_typedef_*proto */
    int is_extern;              /* g_decl.is_extern/is_register/volatile*; decide_const_fold_local reads g_decl.is_const live */
    int is_register;
    int is_volatile;
    int pointee_is_volatile;
    unsigned int pointee_volatile_mask;

    /* Set by the install. */
    struct Sym *global;         /* static only: the backing global */
    int freshly_allocated;
};

void decl_base_capture(struct DeclBase *base, int type);
void decl_snapshot_globals(struct LocalDeclResult *r);
enum DeclResolveStatus decl_resolve_declarator(const struct DeclEnv *env,
                                               const struct DeclBase *base,
                                               enum DeclMode mode,
                                               struct LocalDeclResult *r);
enum DeclResolveStatus decl_resolve_static_declarator(const struct DeclEnv *env,
                                                      const struct DeclBase *base,
                                                      struct LocalDeclResult *r);
struct Sym *decl_install_local(struct LocalDeclResult *r, enum DeclMode mode);
void decl_prune_unreferenced_local(const struct LocalDeclResult *r);
void decl_install_static(struct LocalDeclResult *r);
void decl_finish_static(const struct LocalDeclResult *r);
void scan_vla_bound_temporaries(const struct VlaBoundSnapshot *bound);
void copy_funcptr_prototype_snapshot_to_sym(struct Sym *s, int direct_declarator,
                                            const struct FuncptrProtoSnapshot *snap);
void funcptr_prototype_snapshot_capture(struct FuncptrProtoSnapshot *snap);
typedef struct DeclaratorParseState {
    int ptr_array_dim_count;
    int ptr_array_dims[MAX_ARRAY_DIMS];
    int ptr_array_elem_size;
    char ptr_array_runtime_stride_name[64];
    struct FuncptrProtoSnapshot funcptr_proto;
    TypedefParseState typedef_state;
    int current_field_array_elem_size;
    int last_array_dim_count;
    int last_array_dims[MAX_ARRAY_DIMS];
    int funcptr_decl_array_len;
    int funcptr_decl_is_array;
    int funcptr_is_funcret_decl;
} DeclaratorParseState;
void declarator_parse_save(DeclaratorParseState *s);
void declarator_parse_restore(const DeclaratorParseState *s);
void decl_fill_sym_view(struct Sym *s, const struct LocalDeclResult *r);

/* ---- declaration identity binding at AST build (dcc_ast_bind_audit.c) ----
 * The AST build resolves every nested block and for-init object declarator
 * once (DECL_MODE_BIND through DECL_ENV_BIND) and records the identity and
 * semantic type in a function-lifetime AstBoundDecl with a persistent
 * declaration id (decl_id, > 0, monotonic within the function, never reused,
 * resolvable through ast_bind_decl()). The real replay publishes the internal
 * name, frame offset and installed type under that id exactly once
 * (ast_bind_publish); only with DCC_BIND_AUDIT=1 does it also compare its own
 * result with the record (the audit alone keeps the tag names a type's struct
 * ids referred to). Nothing consumes the published values yet. */
struct BindTagSnap;
struct AstBoundDecl {
    struct AstBoundDecl *next;  /* next declarator of the same span */
    struct AstBoundDecl *all;   /* function-lifetime list, newest first */
    int decl_id;                /* persistent declaration id; the bind placeholder is "#bind<id>" */
    int declarator;             /* index within the span (every list iteration) */
    const struct BindTagSnap *tags; /* audit only: the struct tags the type ids refer to, as the bind saw them */
    int is_object;              /* an object declarator, not a block function declarator */
    int is_static;
    int for_init;               /* declared by a for-init, never a slice declaration */
    int visible;                /* an object declarator a lookup at bind time finds */
    int barrier;                /* stands for a span the bind gave up on; no id */
    const struct AstNode *barrier_decl; /* the barrier's AST_DECL, NULL if unknown */
    struct LocalDeclResult r;   /* semantic result; name and backing_name cleared */
    struct Sym view;            /* what a lookup at bind time sees */
    int published;              /* the real install filled the fields below */
    char internal_name[64];     /* name the install gave the symbol */
    int offset;                 /* its frame offset */
    int installed_type;         /* its declared type */
};

extern int g_bind_overlay_on;

/* ---- S3p1: the declarations of a function body, recorded by source position.
 * Scan 1 (the frame-sizing scan) records every declarator, enumerator, block
 * typedef and tag, and the extent of every block and for statement; the
 * parameters are recorded as the header is parsed. The generation pass stamps
 * each identifier with its row (AstNode.rec) and four readers take the local
 * from it (s3p1_reader_local), falling back to the name for the classes the
 * record does not answer for. With DCC_S3P1_VERIFY set (a test build) the
 * generation pass is checked against the table, every identifier build against
 * a range lookup and every reader answer against the name. */
enum { S3P1_OUT = 0, S3P1_SCAN1 = 1, S3P1_GEN = 2 };
extern int g_s3p1_pass;         /* which pass of the function body is parsing */
extern int g_s3p1_narrow;       /* inside a speculative narrowing parse */
extern long g_s3p1_name_pos;    /* start of the last declarator name read */
extern int g_s3p1_verify;       /* DCC_S3P1_VERIFY is set: check the passes against the record */
void s3p1_header_begin(void);
void s3p1_body_begin(const char *name);
void s3p1_func_end(void);
void s3p1_decl(int mode, int is_static, int status_function, int declared_type,
               const struct LocalDeclResult *r, long end, int has_init);
void s3p1_enum(const char *name, long pos);
void s3p1_typedef(const char *name, int type, long pos);
void s3p1_tag(const char *name, long pos);
void s3p1_assert(long pos);
void s3p1_param(const char *name, int type, int kr, long pos);
void s3p1_kr_type(const char *name, int type);
void s3p1_span(long open, long end);
void s3p1_incomplete(const char *why);
void s3p1_replayed(void);
void s3p1_body_span(long open, long end);
void s3p1_use(const char *name, long pos, const struct Sym *sym, const struct Sym *hidden,
              int bind_arena, int is_enum, int decl_id);
/* S3p6a: the record an identifier built by the generation pass names, as an
 * AstNode::rec (0 when the pass, narrowing or an incomplete function gives
 * none), and the readers that take the record's answer where they asked the live
 * scope by name: the local symbol of an identifier. A reader answers by name
 * (counted, with its reason) for an identifier without a usable record. */
short s3p1_ident_rec(const char *name, long pos);
enum { S3P6A_CAP, S3P6A_SZCNT, S3P6A_SZFOR, S3P6A_MIR, S3P6A_SITES };
struct AstNode;
struct Sym *s3p1_reader_local(const struct AstNode *n, int site);
struct AstArena;
void s3p1_ident_use(struct AstNode *n, const struct AstArena *ar);
struct Sym *s3p1_ident_sym(const struct AstNode *n, struct Sym *old);
extern int g_s3p1_replay;       /* inside the record-only walk of a rejected statement */
/* What the callee identity map knows of a declaration of an inline callee (S3p4). */
enum { S3P4_PARAM = 1, S3P4_LOCAL, S3P4_OTHER };
struct S3p4Rec {
    long pos;       /* source position of the declarator name */
    long decl_end;
    long scope_end;
    int kind;       /* S3P4_* */
    int index;      /* parameter index, else -1 */
    char name[64];
};
/* Copies the ordinary-namespace declarations (typedefs excepted) of the function
 * scan 1 just parsed into out (at most max, any number counted); no effect on
 * the output. */
int s3p1_ordinary_decls(struct S3p4Rec *out, int max);
extern int g_s3p4;              /* DCC_S3P4_VERIFY is set: shadow the inline clones against the records */
void s3p4_begin(void);
void s3p4_note_param(int index, long pos);
void s3p4_note_local(long pos);
void s3p4_capture(struct Sym *fn);
/* path 0 AST clone, 1 MIR clone. old_kind 0 left to the name path, 1 parameter
 * old_index, 2 the leading local. depth is the inline nesting of the clone. */
void s3p4_ident(int path, const struct Sym *fn, const struct AstNode *src, int old_kind,
                int old_index, int in_local_init, int depth);
struct Sym *ast_bind_overlay_find(const char *name);
/* The record of a declaration id of the current function, NULL for 0 or an id
 * not allocated. */
const struct AstBoundDecl *ast_bind_decl(int decl_id);
/* The declarators the bind recorded for an AST_DECL span: the head of the list
 * (AstBoundDecl::next) when the span was bound, else NULL. */
const struct AstBoundDecl *ast_decl_bound_records(const struct AstNode *n);
/* 1 when the span was given up on (state 2) and may declare `name`: its
 * declared names overflowed, or `name` (clipped as the scanner clips) is among
 * them. Never answers 0 for a name the span declares. */
int ast_decl_unbound_may_declare(const struct AstNode *n, const char *name);
/* The innermost object declarator of a bound span's list spelled `name`
 * (a block function declarator never hides). Returns 0 when the span declares
 * none, else its declaration id if it is visible and carries identity
 * (bind_id_eligible()), or -1 if it has none (pruned /
 * extern / register). *kind
 * (AST_BIND_CENSUS_*, 0 for an integer scalar) and *for_init describe it, for
 * the counters only. */
int ast_bound_hider(const struct AstBoundDecl *head, const char *name, int *kind,
                    int *for_init);
/* The declaration id an identifier spelled `name` denotes while a statement is
 * built, when that declaration is in the identity-keyed slice (a nested-block
 * or for-init integer scalar, data pointer, array, VLA, folded-constant,
 * volatile-scalar, float, struct/union or volatile struct/union local, or a
 * nested-block static, see bind_id_eligible); 0 otherwise. */
int ast_bind_lookup_ident(const char *name);
/* The object that an open block's own function declaration of `name` hides: one
 * of an outer block, or `outer`, which the caller found. NULL without either. */
const struct Sym *ast_bind_hidden_object(const char *name, const struct Sym *outer);
/* Whether the innermost declaration of `name` visible while a statement is
 * built is an open block's or a for-init's own declaration (of any kind),
 * which hides every enumeration constant of that spelling declared further
 * out. With a mark (ast_bind_scope_mark()), only the declarations bound at
 * or after it count: those newer than a point of the build. */
int ast_bind_declares_ident(const char *name, int mark);
/* Notes the scope of a new enumeration constant, for the lookups of a build. */
void ast_note_enum_const(int index);
/* The family of a declaration, for the counters of the identity pass. */
#define AST_BIND_CENSUS_POINTER 8
#define AST_BIND_CENSUS_ARRAY 16
#define AST_BIND_CENSUS_VLA 32
#define AST_BIND_CENSUS_VOLATILE 64
#define AST_BIND_CENSUS_FLOAT 128
#define AST_BIND_CENSUS_CONST 256
#define AST_BIND_CENSUS_STRUCT 512
#define AST_BIND_CENSUS_VSTRUCT 1024
#define AST_BIND_CENSUS_STATIC 2048
#define AST_BIND_CENSUS_STATIC_AGG 4096
#define AST_BIND_CENSUS_STATIC_VOL 8192
/* Marks that a span of the current block could not be bound (see the audit).
 * decl is its AST_DECL, or NULL if any name may be declared there. */
void ast_bind_barrier(const struct AstNode *decl);
/* Drops the records of a span that defines tags and could not be bound after
 * all, from ast_bind_scope_mark() `pre` on, and leaves a barrier. */
void ast_bind_span_abandon(int pre, const struct AstNode *decl);
/* A digest of the tag, field and enum tables, for the check that a skipped
 * tag body changed none of them (DCC_BIND_AUDIT=1). */
unsigned long ast_bind_tables_digest(void);
/* Set while the bind parses the base type of a tag-defining span: struct and
 * enum bodies are skipped, as the tags pass registered them already. The
 * hooks return the registered struct id (0 on doubt) and 1/0 for an enum. */
extern int g_bind_tag_skip;
struct AstArena;
void ast_bind_probe_enter(const struct AstArena *ar);
void ast_bind_probe_leave(void);
void ast_bind_session_open(const struct AstArena *ar);
void ast_bind_session_close(void);
void ast_bind_session_drop(void);
extern int g_base_type_calls;
int ast_bind_skip_struct_body(const char *name, int is_union);
int ast_bind_skip_enum_body(void);
int current_tag_scope_depth(void);
/* True under DCC_BIND_AUDIT=1, which also runs the shadow checks. */
int ast_bind_audit_enabled(void);
/* Function end bookkeeping for the DCC_BIND_STATS counters. */
void ast_bind_function_end(void);

/* Where the real replay of one AST_DECL span stands in its bound records. */
struct AstBindCursor {
    const struct AstBoundDecl *next;
    int state;                  /* 0 span never bound, 1 bound, 2 bind gave up */
    int line;
    int index;
    int active;
};
void ast_bind_replay_enter(struct AstBindCursor *save, const struct AstBoundDecl *head,
                           int state, int line);
void ast_bind_replay_leave(const struct AstBindCursor *save);
/* One declarator the live replay resolved (status as decl_resolve_declarator;
 * s is the installed symbol, NULL for a block function declarator): publishes
 * the install under the record's id and, with DCC_BIND_AUDIT=1, audits it. */
void ast_bind_publish(const struct LocalDeclResult *live, const struct Sym *s,
                      enum DeclResolveStatus status, int is_static);

/* ---- stmt ---- */
void process_compound(void);
void process_statement(void);

/* ---- func ---- */
int current_void_is_empty_param_list(void);
void skip_prototype_array_suffixes(int *ptype);
int adjust_parameter_declarator(int *type, int *direct_funcptr);
int adjust_typedef_parameter(const TypedefParseState *base, int *type, int *direct_funcptr);
void declare_block_function(const char *name, int type, int is_funcret);
int parse_block_funcptr_declarator(int *ptype, char *name, int namesz, int *is_funcret);
void clear_parsed_prototype(void);
void copy_parsed_prototype_to_sym(struct Sym *s);
void validate_fastcall_prototype(struct Sym *s);
void copy_funcptr_prototype_to_sym(struct Sym *s, int direct_declarator);
struct Sym *capture_funcptr_prototype(int type, int direct_declarator);
void remember_proto_param_type(int type);
int old_style_param_list_starts(void);
void parse_old_style_param_id_list(void);
void parse_old_style_param_declarations(void);
void parse_param_list(void);
void begin_function_mir(const char *name, int local_bytes);
void emit_debug_variable(struct Sym *s);
void emit_debug_variable_end(struct Sym *s);
void debug_symbol_name(const struct Sym *s, char *name, size_t name_size);
void sym_note_debug_name(struct Sym *s, const char *source_name);
void emit_debug_types_once(void);
void emit_debug_global(struct Sym *s);
void maybe_reserve_addr_cache_for_array(struct Sym *s, const char *name);
void finish_function_mir(int implicit_zero_return);
void emit_needed_deferred_bodies(void);
int is_inline_substitutable(struct Sym *s);
void skip_initializer_or_decl_tail(void);
int local_name_address_taken_ahead(const char *name);
void note_local_name_declared(const char *name);
int local_name_declared_in_function(const char *name);
int local_name_declared_exact(const char *name);
int local_name_address_taken_in_function(const char *name);
int local_name_address_taken_or_unknown(const char *name);
int local_name_used_ahead(const char *name);
/* Source span of the speculative scope handed to the narrowing proofs: the
 * offset just past the declarator being proved and the offset of the block's
 * closing brace. */
struct NarrowWindow {
    long start;
    long end;
};
int narrow_array_is_byte_safe(const struct AstNode *scope, const char *arr_name,
                              const struct NarrowWindow *win);
int narrow_dep_is_unsigned_byte(const struct Sym *s, int is_array);
int narrow_scalar_is_byte_safe(const struct AstNode *scope, const char *name,
                               const struct NarrowWindow *win);
int narrow_for_counter_is_byte_safe(const struct AstNode *scope, const char *name, int allow_sequence);
int try_narrow_local_int_array(const char *name, int type, int arrlen, int total_elems);
int try_narrow_register_scalar(const char *name, int type, int is_register,
                               int arrlen, int total_elems);
int try_narrow_for_counter(const char *name, int type, int arrlen, int total_elems);
void scan_local_decl_after_type(int base);
void scan_static_local_decl_after_type(int base);
void scan_function_body(void);
void parse_typedef_decl(void);
int parse_global_init_atom(long *val, char *label, int labelsz);
void append_global_init(struct Sym *s, const char *label, long v, int bytes, int is_label);
void parse_global_init_array(struct Sym *s, int elem_type, int count, int elem_size);
void parse_global_init_struct(struct Sym *s, int type);
void parse_global_scalar_array_init_scalar(struct Sym *s, int *np);
void parse_global_scalar_array_zero_to(struct Sym *s, int *np, int limit);
void parse_global_scalar_array_init_level(struct Sym *s, int *np, int level);
void parse_global_init_list(struct Sym *s);
void parse_function_or_global(int base_type);

void add_predefined_extern(const char *name, int type, int storage);
void parse_translation_unit(void);

/* ---- data ---- */
int init_label_is_number(const char *p);
void emit_init_numeric(long v, int bytes);
int init_label_is_string_literal_label(const char *p);
void emit_init_label_or_number(const char *p, int bytes);
void emit_data(void);

#endif /* DCC_H */
