/**
 * @file dcc_state.c
 * @brief Defines compiler-wide mutable state declared by dcc.h.
 *
 * @par Role
 * Instantiates shared option, type, symbol, lexer, preprocessing, function,
 * scope, diagnostic, initializer, debug, and emission state. Related live
 * fields are grouped in lifecycle records such as LexState, FrameState,
 * FunctionPassState, DeclState, and EmitSink.
 *
 * @par Boundary
 * This file provides storage, not behavior. State used by only one module
 * remains static in that owner rather than becoming part of the shared
 * contract.
 */

#include "dcc.h"

/* ---- assembler symbol-name table + command-line options ---------------- */
struct AsmName asm_names[MAX_ASM_NAMES];
int nasm_names;
int opt_floatio;
int opt_longio;      /* -flongio/-fno-longio: 32-bit (long) printf format specifiers */
int opt_hexio;       /* -fhexio/-fno-hexio: %x/%X printf format specifiers */
int opt_octio;       /* -foctio/-fno-octio: %o printf format specifiers */
int opt_module;      /* -c/-module: emit linkable helper module, not final app TU */
int opt_stack_size;  /* bytes reserved above heap for C stack */
int opt_stack_check; /* -fstack-check: emit a stack-overflow guard at function entry */
int opt_no_narrow;   /* -fno-narrow: disable every byte-narrowing pass */
int opt_debug;       /* -g: emit source-level debug annotations */
int opt_debug_lines; /* -gline: optimized code with line/function annotations only */
int g_main_has_args; /* final app needs hidden runtime argv/command-tail BSS */

/* ---- typedef table ----------------------------------------------------- */
struct TypeDef typedefs[MAX_TYPEDEFS];
int ntypedefs;

/* ---- struct/union + field tables --------------------------------------- */
struct StructDef struct_defs[MAX_STRUCTS];
int nstruct_defs;
struct FieldDef field_defs[MAX_FIELDS];
int nfield_defs;

/* ---- in-progress field metadata (filled while parsing one declarator) -- */
int current_field_array_elem_size;
int current_field_array_dim_count;
int current_field_array_dims[4];

/* ---- source buffer + lexer position + lookahead token ------------------ */
char *src;
long src_len;
long g_src_generation;
LexState g_lex;
EmitSink g_emit_sink;
const char *input_name;
const char *output_name;
char current_file_name[256];
char predefined_date_text[16];
char predefined_time_text[16];

/* ---- symbol tables ----------------------------------------------------- */
struct Sym globals[MAX_SYMS];
int nglobals;
struct Sym locals[MAX_LOCALS];
FrameState g_frame;

/* ---- preprocessor macro table ------------------------------------------ */
struct Def defs[MAX_DEFINES];
int ndefs;

/* ---- #if/#ifdef conditional-inclusion stack ---------------------------- */
int if_parent_active[MAX_IFSTACK];
int if_this_active[MAX_IFSTACK];
int if_seen_else[MAX_IFSTACK];
int if_branch_taken[MAX_IFSTACK];
int if_sp;
int pp_active = 1;

/* ---- string-literal pool ----------------------------------------------- */
char *strings[MAX_STRINGS];
int string_wide[MAX_STRINGS];
int string_len[MAX_STRINGS]; /* true byte length, may exceed strlen(strings[i])
                              * if the literal has an embedded \0 escape */
int nstrings;

/* ---- deferred EXTRN emission list --------------------------------------- */
struct Sym *used_extrns[MAX_USED_EXTRNS];
int nused_extrns;

/* ---- per-function code-generation state -------------------------------- */
int label_id;
/* Closing-brace source location of the current function body when the body
 * always exits (every path returns), so no in-block closing-brace marker was
 * emitted. finish_function_mir records it at the shared return point so an
 * early `return` that jumps to the epilogue maps to the closing brace rather
 * than inheriting the previous statement's source line. 0 = none. */
int g_func_close_line;
char g_func_close_file[256];
int current_return_type;
int parse_function_return_type;
int current_local_bytes;
int max_function_local_bytes;
int current_function_has_call;
int g_inline_body_buffering;
int g_buffering_epoch;
int current_function_has_vla;

/* ---- loop/switch nesting depth ----------------------------------------- */
int nflow;

/* ---- C99 for-init declaration scoping ---------------------------------- */
/* Per-function counter of for-loops, advanced in source/pre-order in BOTH the
 * frame-sizing scan and the real codegen so the two agree on which loop is
 * which.  The frame-sizing scan records the source-name -> unique-local-name
 * mappings for each C99 for-init declaration; codegen replays them while
 * compiling the corresponding loop. */
FunctionPassState g_func_pass;

/* The per-for rename tables and the active rename stack live in
 * dcc_symbols.c and grow on demand. */
int g_for_decl_saw_nonobject;
const char *g_for_init_reject;

/* General lexical block scope stack: the nlocals watermark saved at each open
 * { } block.  leave_scope truncates nlocals back so block-local names leave
 * scope.  Codegen rebuilds the table the same way the scan did, so the two
 * passes assign identical offsets; storage (local_size) is monotonic, so the
 * frame equals the sum over all scopes. */
int g_scope_watermark[MAX_SCOPE_DEPTH];
int errors;
int scan_mode;
DeclState g_decl;
int expr_result_dead;
int g_tok_long_suffix; /* set by lexer when L/l suffix seen on integer literal */
int g_tok_unsigned_suffix; /* set for U/u suffix or non-decimal unsigned-int literal */
int g_parse_type_was_enum;

/* Pending #asm block output: buffered until a safe flush point (function
 * epilogue or end of translation unit) to avoid duplication from the
 * scan_function_body() pre-passes that save/restore posi. */
char pending_asm_buf[8192];
int  pending_asm_len;
int  asm_suppress_depth;
int g_dead_replay_depth;
int  g_diag_error_count;
char g_current_compiling_func[64];
/* Where that function's body starts, for whole-function diagnostics. */
char g_current_compiling_func_file[256];
int  g_current_compiling_func_line;

/* Bind-stat counters (scaffold; removed by S8). */
struct BindStat g_bind_stats[BIND_STATS_MAX];
int g_bind_stats_count;
int g_bind_stats_enabled = -1;

/* User-defined goto labels (function-scoped) */
char ulabel_names[MAX_USER_LABELS][64];
int  ulabel_ids[MAX_USER_LABELS];
int  ulabel_defined[MAX_USER_LABELS];
int  ulabel_referenced[MAX_USER_LABELS];
int  ulabel_vla_snap_depth[MAX_USER_LABELS];
int  ulabel_vla_snap_off[MAX_USER_LABELS][MAX_SCOPE_DEPTH];
int  ulabel_shallow_fwd_ref[MAX_USER_LABELS];
int  nulabels;

/* Enum constants; those from enum_scope_base on belong to the innermost
 * open block, and a block's constants are dropped when it closes. */
char enum_const_names[MAX_ENUM_CONSTS][64];
int  enum_const_values[MAX_ENUM_CONSTS];
int  nenum_consts;
int  enum_scope_base;
/* Enum constants below this index are file-scope ones; set while a function
 * body is compiled (0 outside it, where the locals table is stale), so a local
 * of the same spelling hides them. */
int  enum_file_count;
/* Communicates array length from array-typedef through parse_base_type to declarators */
int g_typedef_array_len;
int g_typedef_array_dim_count;
int g_typedef_array_dims[MAX_ARRAY_DIMS];
int g_typedef_base_type;
int g_typedef_is_func;
int g_typedef_has_proto;
int g_typedef_funcptr_return_type;
struct Sym *g_typedef_funcptr_result_prototype;
int g_typedef_proto_nargs;
int g_typedef_proto_variadic;
int g_typedef_proto_types[MAX_PROTO_PARAMS];

/* Counter for naming anonymous structs/unions uniquely */
int g_anon_struct_counter;

/* Most recently parsed function prototype/parameter-list metadata. */
int g_proto_has;
int g_proto_nargs;
int g_proto_variadic;
int g_proto_types[MAX_PROTO_PARAMS];
int g_funcptr_decl_array_len;
int g_funcptr_decl_is_array;
int g_funcptr_is_funcret_decl;
int g_funcptr_has_proto;
int g_funcptr_return_type;
struct Sym *g_funcptr_result_prototype;
int g_funcptr_proto_nargs;
int g_funcptr_proto_variadic;
int g_funcptr_proto_types[MAX_PROTO_PARAMS];
int g_ptr_array_dim_count;
int g_ptr_array_dims[MAX_ARRAY_DIMS];
int g_ptr_array_elem_size;
char g_ptr_array_runtime_stride_name[64];
int g_last_array_dim_count;
int g_last_array_dims[MAX_ARRAY_DIMS];

int g_vla_pending;
long g_vla_dim_posi;
long g_vla_dim_tok_start;
int g_vla_dim_line;
int g_vla_dim_tok_line;
struct Token g_vla_dim_tok;
int g_vla_scope_off[MAX_SCOPE_DEPTH];
int flow_scope_depth[MAX_FLOW];
struct VlaFwdGoto g_vla_fwd_gotos[MAX_VLA_FWD_GOTOS];
int g_vla_fwd_ngoto;
