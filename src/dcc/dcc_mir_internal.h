/**
 * @file dcc_mir_internal.h
 * @brief Defines the private data model and cross-module contracts of MIR.
 *
 * @par Role
 * Central source of truth for MIR opcodes, instructions, objects, functions,
 * liveness/allocation records, target constraints, shared state, and helpers
 * used by more than one MIR translation unit. Frontend code must use
 * dcc_mir.h instead.
 *
 * @par Module map
 * - dcc_mir.c: lowering, metadata repair, CFG/dataflow, allocation, verifier.
 * - dcc_mir_verify.c: independent CFG dominance and PHI-edge verification.
 * - dcc_mir_select.c: candidate orchestration, cost policy, output commit.
 * - dcc_mir_emit_common.c: shared scalar/home emission and DAG candidates,
 *   plus a handful of exact-schedule proof helpers shared by more than one
 *   dcc_mir_machine_*.c family.
 * - dcc_mir_homed_cfg.c: fixed-home CFG candidate.
 * - dcc_mir_spilled_cfg.c: general spill-slot CFG candidate.
 * - dcc_mir_target.c: diagnostic Z80 constraint model.
 * - dcc_mir_schedule.c: diagnostic sparse schedule model.
 * - dcc_mir_stream.c/.h: transactional in-memory candidate streams.
 * - dcc_mir_machine_emit.c: exact-schedule coordinator; calls each family
 *   dispatcher below in original selector-policy order.
 * - dcc_mir_kview.c: digest-gated recorded MIR the exact kernels retry on.
 * - dcc_mir_machine_internal.h: private exact-schedule family interface.
 * - dcc_mir_machine_attention.c: attention and softmax kernels.
 * - dcc_mir_machine_aggregate_checks.c: aggregate/data-layout kernels.
 * - dcc_mir_machine_byte_scans.c: byte/row scanning and fill kernels.
 * - dcc_mir_machine_call_runners.c: call-heavy orchestration kernels.
 * - dcc_mir_machine_constant_folding.c: constant-folding and result-switch
 *   kernels, plus the final fallback kernel.
 * - dcc_mir_machine_containers.c: array/stack/append/row-store kernels plus
 *   early float and constant comparison checks.
 * - dcc_mir_machine_endgame.c: late and no-stack schedule bands.
 * - dcc_mir_machine_float_reports.c: floating-point kernels and reports.
 * - dcc_mir_machine_float_recursion.c: float polynomial and recursive
 *   frame/product/tree-sum kernels.
 * - dcc_mir_machine_interpreter_runners.c: interpreter and lexer kernels.
 * - dcc_mir_machine_numeric.c: numeric and algorithmic kernels.
 * - dcc_mir_machine_runtime_runners.c: runtime, file, and system kernels.
 * - dcc_mir_machine_scanners.c: scanner, parser, and text kernels.
 * - dcc_mir_machine_structural_checks.c: bitfield/literal/struct/type/sort
 *   validation kernels.
 * - dcc_mir_machine_validation_runners.c: validation-harness kernels.
 * - dcc_mir_machine_wide_records.c: wide-value and aggregate-member
 *   arithmetic, record append, and byte mismatch/arithmetic report kernels.
 */
#ifndef DCC_MIR_INTERNAL_H
#define DCC_MIR_INTERNAL_H

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "dcc.h"
#include "dcc_ast.h"
#include "dcc_mir.h"
#include "dcc_mir_stream.h"

/* The largest frame (locals, aggregate temps and spill slots) a MIR code
 * generator accepts. */
#define MIR_MAX_FRAME_BYTES 30000
/* The frame size a code generator rejected for this function, or 0. */
extern int mir_oversized_frame_bytes;

#define MIR_AGGREGATE_FORWARD_OFFSET (-32768L)
#define MIR_AGGREGATE_VALUE_DEST_OFFSET (-32767L)
#define MIR_AGGREGATE_GLOBAL_DEST_OFFSET (-32766L)

/* Internal binary operation, formed only after unsigned rotate proofs. */
#define MIR_OP_ROTL32 65536
#define MIR_OP_BYTE_FOLD16 65537
#define MIR_OP_XOR_SHL32 65538
#define MIR_OP_XOR_SHR32 65539

enum MirOpcode {
    MIR_NOP,
    MIR_PARAM,
    MIR_CONST,
    MIR_FLOAT_CONST,
    MIR_STRING_ADDRESS,
    MIR_ADDRESS,
    MIR_COMPOUND_ADDRESS,
    MIR_INDEX_ADDRESS,
    MIR_MEMBER_ADDRESS,
    MIR_VLA_SIZE,
    MIR_LOAD,
    MIR_LOAD_INDIRECT,
    MIR_INDEX_LOAD,
    MIR_STORE,
    MIR_STORE_INDIRECT,
    MIR_COPY_AGGREGATE,
    MIR_VLA_SAVE,
    MIR_VLA_ALLOC,
    MIR_VLA_RESTORE,
    MIR_UNARY,
    MIR_BINARY,
    MIR_ARG,
    MIR_CALL,
    MIR_CALL_AGGREGATE,
    MIR_VA_START,
    MIR_VA_END,
    MIR_VA_ARG,
    MIR_LABEL,
    MIR_JUMP,
    MIR_BRANCH_FALSE,
    MIR_DECL_PLACEHOLDER,
    MIR_OBJECT_MERGE,
    MIR_PHI,
    MIR_RETURN,
    MIR_OPAQUE
};

enum MirCallFlag {
    MIR_CALL_FLAG_FORMAT_HEX = 32,
    MIR_CALL_FLAG_FORMAT_OCTAL = 64,
    MIR_CALL_FLAG_FORMAT_RUNTIME =
        MIR_CALL_FLAG_FORMAT_HEX | MIR_CALL_FLAG_FORMAT_OCTAL,
    MIR_CALL_FLAG_INLINE_SUBSTITUTABLE = 2048,
    MIR_CALL_FLAG_VARIADIC = 4096,
    MIR_CALL_FLAG_REVERSE_CONDITIONAL_ARGS = 32768
};

enum MirMemoryFlag {
    MIR_MEMORY_FLAG_VOLATILE = 1,
    /* MIR_INDEX_ADDRESS on a call result or a dereferenced pointer to an
     * array: the stride is the row size taken from the base's row geometry,
     * not the element size. */
    MIR_MEMORY_FLAG_ROW_STRIDE = 4096,
    MIR_MEMORY_FLAG_DEREFERENCED_POINTER_ARRAY = 8192,
    MIR_MEMORY_FLAG_DEFERRED_WIDE_CONST = 16384,
    MIR_MEMORY_FLAG_SUBSCRIPT_VALUE = 32768
};

struct MirInsn {
    int opcode;
    int dst;
    int src1;
    int src2;
    int type;
    long immediate;
    int label;
    int phi_pred1;
    int phi_pred2;
    int successors[2];
    int successor_count;
    int object;
    int memory_size;
    int memory_flags;
    unsigned int pointee_volatile_mask;
    int has_pointer_qualifiers;
    int bit_width;
    int bit_shift;
    unsigned int bit_mask;
    int secondary_offset;
    int inline_temp_id;
    /* Preserve word-style codegen for an int narrowed by the loop proof. */
    int narrowed_for_counter_update;
    /* Low/high bytes retain direct left/right 32-bit div/mod cast types. */
    int divmod_cast_types;
    /* Reciprocal instruction index + 1 for a proven word div/mod pair. */
    int word_divmod_partner;
    /* MIR_BINARY '/': the exact stride division of a pointer difference. */
    int pointer_difference_stride;
    int pointer_offset_scale;
    /* MIR_BINARY '-': an operand is a nested-block local, so repair decides
     * whether this is a pointer difference. */
    int deferred_pointer_difference;
    /* MIR_BINARY, MIR_PHI, MIR_UNARY: types unknown at build (a nested-block
     * local), so they are re-derived after repair. */
    int deferred_operand_types;
    /* Inc/dec whose stored type must follow deferred lvalue repair. */
    int deferred_incdec_type;
    /* Return/store whose load operand was unresolved during lowering. */
    int deferred_conversion_type;
    char name[64];
    char base_name[64];
};

struct MirObject {
    char name[64];
    char bound_name[64];    /* block local it last stood for */
    int storage;
    int type;
    int offset;
    int entry_value;
    int is_register;
};

struct MirSwitchContext {
    long values[MAX_SWITCH_CASES];
    const struct AstNode *nodes[MAX_SWITCH_CASES];
    int labels[MAX_SWITCH_CASES];
    int count;
    int default_label;
    int end_label;
};

struct MirDebugEvent {
    int point;
    char *text;
};

/* Point-independent -gline facts about one declaration. */
struct MirDebugDecl {
    int object;     /* mir_find_object() of the declared name */
    char *prefix;   /* ";@dcc-loc "<function>" "<name>" ", or NULL */
};

struct MirCallSignature {
    int present;
    int has_proto;
    int parameter_count;
    int variadic;
    int return_type;
    int parameter_types[MAX_PROTO_PARAMS];
    /* The float or long printf entry the format itself needs, else NULL;
     * -ffloatio and -flongio also force it on calls that can do without. */
    const char *print_variant;
};

#define MIR_OBJECT_UNDEFINED (-1)
#define MIR_OBJECT_AMBIGUOUS (-2)
#define MIR_OBJECT_UNREACHED (-3)

/* Instruction-by-value liveness matrices (mir.live_in/live_out and the
 * matrices mir_verify_and_dump builds): one row per instruction, one bit per
 * value, rows MIR_LIVE_ROW_WORDS(mir.next_value) words wide. Bits rather
 * than bytes so the dense-analysis bound (dcc_mir_select.c) admits 8x larger
 * functions for the same memory. */
typedef unsigned long long MirLiveWord;
#define MIR_LIVE_ROW_WORDS(values) (((size_t)(values) + 63) / 64)
#define MIR_LIVE_INDEX(i, v) \
    ((size_t)(i) * MIR_LIVE_ROW_WORDS(mir.next_value) + (size_t)(v) / 64)
#define MIR_LIVE_MASK(v) (1ULL << ((size_t)(v) % 64))
#define MIR_LIVE_TEST(m, i, v) (((m)[MIR_LIVE_INDEX(i, v)] & MIR_LIVE_MASK(v)) != 0)
#define MIR_LIVE_ROW(m, i) (&(m)[MIR_LIVE_INDEX(i, 0)])
#define MIR_LIVE_ROW_TEST(row, v) \
    (((row)[(size_t)(v) / 64] & MIR_LIVE_MASK(v)) != 0)
#define MIR_LIVE_SET(m, i, v) ((m)[MIR_LIVE_INDEX(i, v)] |= MIR_LIVE_MASK(v))
#define MIR_LIVE_CLEAR(m, i, v) ((m)[MIR_LIVE_INDEX(i, v)] &= ~MIR_LIVE_MASK(v))
#define MIR_LIVE_MATRIX_WORDS(instructions, values) \
    ((size_t)(instructions) * MIR_LIVE_ROW_WORDS(values))

struct MirFunction {
    struct MirInsn *insns;
    int count;
    int capacity;
    int next_value;
    int next_label;
    int next_call_id;
    struct MirCallSignature *call_signatures;
    int call_signature_capacity;
    int next_inline_temp_id;
    int active;
    int sink_purpose;
    int has_indirect_incdec;
    int has_pointer_difference;
    int has_narrowed_for_counter;
    int has_compound_literal;
    int break_labels[MAX_FLOW];
    int continue_labels[MAX_FLOW];
    int flow_depth;
    int has_vla;
    int implicit_zero_return;
    int has_runtime_stride_param;
    int is_variadic_function;
    char user_label_names[256][64];
    int user_label_ids[256];
    int user_label_count;
    struct MirSwitchContext switches[MAX_FLOW];
    int switch_depth;
    /* Per-function growable tables (mir_reserve_*); freed by mir_end_function. */
    int *declaration_placeholders;
    int *declaration_scope_ends;
    int *declaration_scope_labels;
    const struct AstNode **declaration_nodes;
    /* The bind's records of each declaration (their head, not the node,
     * which a statement's arena reset can reuse); NULL for a span never
     * bound or given up on. */
    const struct AstBoundDecl **declaration_bound;
    unsigned char *declaration_consumed;
    int declaration_count;
    int declaration_capacity;
    /* sizeof operands over not-yet-replayed nested-block locals: the node
     * is valid only until the owning statement's metadata walk, which
     * resolves the value; MIR_VLA_SIZE.bit_shift holds index + 1. */
    const struct AstNode **deferred_sizeof_nodes;
    int *deferred_sizeof_values;
    int deferred_sizeof_count;
    int deferred_sizeof_capacity;
    int declaration_cursor;
    int declaration_capture_start;
    int declaration_placeholder;
    int declaration_active_index;
    int declaration_active;
    int compound_capture_starts[MAX_FLOW];
    int compound_depth;
    int *scope_points;
    int scope_count;
    int scope_point_capacity;
    int scope_cursor;
    int scope_replay_points[MAX_FLOW];
    int scope_replay_depth;
    int *flow_points;
    int flow_count;
    int flow_point_capacity;
    int flow_cursor;
    int flow_replay_point;
    int flow_replay_active;
    char label_replay_name[64];
    int label_replay_active;
    int report_mode;
    int return_type;
    int local_bytes;
    int dead_local_suffix_bytes;
    int aggregate_temp_bytes;
    int opaque_count;
    int *allocation_colors;
    int *allocation_spills;
    int allocation_capacity;
    int allocation_spill_count;
    int allocation_fixed_moves;
    int allocation_operand_moves;
    int allocation_phi_moves;
    unsigned char *lazy_parameter_values;
    int lazy_parameter_capacity;
    /* Retained past mir_verify_and_dump()'s own scope (Item 20d,
     * mir-migration-plan-to-100pct.md) so a selector's acceptance probe
     * (e.g. mir_try_emit_homed_scalar_cfg's wide-value re-coloring check)
     * can re-run mir_allocate_registers with different parameters using
     * the exact same liveness data verification already computed, without
     * duplicating the dataflow fixed-point loop. Freed once per function in
     * mir_end_function(), after every selector has had a chance to run. */
    MirLiveWord *live_in;
    MirLiveWord *live_out;
    struct MirRegion *regions;
    int region_count;
    int region_capacity;
    int *instruction_regions;
    int instruction_region_capacity;
    struct MirRegionalSegment *regional_segments;
    int regional_segment_count;
    int regional_segment_capacity;
    int *regional_segment_heads;
    int regional_segment_head_capacity;
    int regional_spill_slot_count;
    unsigned char *regional_rematerializable;
    int regional_rematerializable_capacity;
    int *backend_slots;
    int backend_slot_capacity;
    int backend_slot_count;
    int *planned_stack_consumers;
    int planned_stack_consumer_capacity;
    int *planned_stack_values;
    int planned_stack_value_capacity;
    unsigned char *planned_stack_emitted;
    int planned_stack_emitted_capacity;
    struct MirDebugEvent *debug_events;
    int debug_event_count;
    int debug_event_capacity;
    int *debug_event_heads;
    int *debug_event_next;
    int debug_event_index_count;
    int *debug_object_in;
    int *debug_object_out;
    int debug_object_state_count;
    int debug_param_shift;      /* bytes the emitted prologue pushes between the parameters and IX */
    struct MirDebugDecl *debug_decls;
    int debug_decl_count;
    unsigned char debug_object_fully_promoted[256];
    struct MirObject objects[256];
    int object_count;
    /* The object lowering chose for each nested-block local's name. */
    char (*block_binding_names)[64];
    int *block_binding_objects;
    int block_binding_count;
    int block_binding_capacity;
    int has_declared_register_object;
    char (*declared_names)[64];
    /* by declaration: exact source spelling when the name's stem was cut,
     * else NULL; debug text only, so it is not part of the kernel digest */
    const char **debug_decl_names;
    int *declared_types;
    int *declared_type_unstable;
    int *declared_storage;
    int *declared_offsets;
    int *declared_sizes;
    int *declared_dim_counts;
    int (*declared_dims)[MAX_ARRAY_DIMS];
    char (*declared_link_names)[64];
    int *declared_elem_sizes;
    int *declared_vla_size_offsets;
    int *declared_is_vla;
    int *declared_is_array;
    int *declared_is_volatile;
    int *declared_pointee_is_volatile;
    unsigned int *declared_pointee_volatile_masks;
    int *declared_dynamic_strides;
    char (*declared_runtime_stride_names)[64];
    int *declared_is_const;
    unsigned long *declared_const_values;
    int *declared_is_funcptr;
    int *declared_funcptr_return_types;
    int *declared_has_proto;
    int *declared_proto_nargs;
    int *declared_proto_variadic;
    int (*declared_proto_types)[MAX_PROTO_PARAMS];
    int declared_count;
    int declared_capacity;
    char (*alias_source_names)[64];
    char (*alias_internal_names)[64];
    int *alias_declaration_indices;
    int *alias_starts;          /* instructions its declaration captured before it */
    int *alias_census;          /* DCC_BIND_STATS only: kind and flags of the alias */
    int alias_count;
    int alias_capacity;
    char debug_assembly_name[64];
    struct Sym *initializer_target;
    int initializer_capture_start;
    struct Sym *init_expression_target;
    int init_expression_offset;
    int init_expression_type;
    struct Sym *vla_target;
    int vla_capture_start;
    char name[64];
};

struct MirResolvedNamedAddress {
    const struct MirInsn *root;
    int storage;
    long offset;
    int has_index;
    int member_depth;
    char base_name[64];
    char leaf_member_name[64];
};

struct MirRegion {
    int first;
    int last;
    int boundary_after;
};

enum MirRegionalSegmentFlag {
    MIR_REGIONAL_LIVE_IN = 1,
    MIR_REGIONAL_LIVE_OUT = 2,
    MIR_REGIONAL_DEFINES = 4
};

enum MirRegionalRematerialization {
    MIR_REGIONAL_REMAT_NONE,
    MIR_REGIONAL_REMAT_PARAMETER,
    MIR_REGIONAL_REMAT_ADDRESS
};

struct MirRegionalSegment {
    int value;
    int region;
    int first_use;
    int last_use;
    int use_count;
    int available_colors;
    int allocatable_colors;
    int color;
    int spill_slot;
    int flags;
    int next_for_value;
};

enum MirPhysicalColor {
    MIR_COLOR_HL,
    MIR_COLOR_DE,
    MIR_COLOR_BC,
    MIR_COLOR_IY,
    /* Reserved for a future value-width (4-byte) allocator extension
     * (mir-migration-plan-to-100pct.md Item 20): a wide value would occupy
     * two adjacent single-register-pair slots simultaneously. Never
     * assigned by mir_allocate_registers today - MIR_COLOR_COUNT below,
     * and every array indexed directly by an allocation_colors value (the
     * MirAllocationSummary.colors[] field and the DCC_MIR_REPORT "homes"
     * printer), is sized to tolerate these codes so that a later patch can
     * introduce them without an audit of every consumer. */
    MIR_COLOR_HL_DE,
    MIR_COLOR_BC_IY,
    MIR_COLOR_COUNT
};

enum MirZ80RegisterUnit {
    MIR_Z80_A = 1u << 0,
    MIR_Z80_B = 1u << 1,
    MIR_Z80_C = 1u << 2,
    MIR_Z80_D = 1u << 3,
    MIR_Z80_E = 1u << 4,
    MIR_Z80_H = 1u << 5,
    MIR_Z80_L = 1u << 6,
    MIR_Z80_IYH = 1u << 7,
    MIR_Z80_IYL = 1u << 8,
    MIR_Z80_FLAGS = 1u << 9,
    MIR_Z80_BC = MIR_Z80_B | MIR_Z80_C,
    MIR_Z80_DE = MIR_Z80_D | MIR_Z80_E,
    MIR_Z80_HL = MIR_Z80_H | MIR_Z80_L,
    MIR_Z80_IY = MIR_Z80_IYH | MIR_Z80_IYL,
    MIR_Z80_CALLER_CLOBBERS =
        MIR_Z80_A | MIR_Z80_BC | MIR_Z80_DE | MIR_Z80_HL |
        MIR_Z80_FLAGS
};

enum MirTargetTemplateKind {
    MIR_TARGET_PSEUDO,
    MIR_TARGET_MATERIALIZE,
    MIR_TARGET_ADDRESS,
    MIR_TARGET_LOAD,
    MIR_TARGET_STORE,
    MIR_TARGET_UNARY,
    MIR_TARGET_BINARY,
    MIR_TARGET_ARGUMENT,
    MIR_TARGET_CALL,
    MIR_TARGET_BRANCH,
    MIR_TARGET_RETURN,
    MIR_TARGET_VLA,
    MIR_TARGET_AGGREGATE,
    MIR_TARGET_VARIADIC,
    MIR_TARGET_UNSUPPORTED
};

enum MirTargetConstraintFlag {
    MIR_TARGET_FLAG_WIDE = 1u << 0,
    MIR_TARGET_FLAG_BYTE = 1u << 1,
    MIR_TARGET_FLAG_MEMORY = 1u << 2,
    MIR_TARGET_FLAG_CALL = 1u << 3,
    MIR_TARGET_FLAG_EDGE = 1u << 4,
    MIR_TARGET_FLAG_REMATERIALIZABLE = 1u << 5
};

struct MirTargetConstraint {
    int template_kind;
    unsigned required_input1;
    unsigned required_input2;
    unsigned required_output;
    unsigned clobbers;
    unsigned allowed_colors;
    unsigned flags;
    int minimum_tstates;
    int minimum_bytes;
};

enum MirScheduleSegmentFlag {
    MIR_SCHEDULE_LIVE_IN = 1u << 0,
    MIR_SCHEDULE_LIVE_OUT = 1u << 1,
    MIR_SCHEDULE_DEFINES = 1u << 2,
    MIR_SCHEDULE_CROSSES_CALL = 1u << 3,
    MIR_SCHEDULE_PHI_EDGE = 1u << 4,
    MIR_SCHEDULE_REMATERIALIZABLE = 1u << 5,
    MIR_SCHEDULE_WIDE = 1u << 6
};

struct MirLiveSegment {
    int value;
    int block;
    int first_point;
    int last_point;
    int use_count;
    int color;
    int spill_slot;
    unsigned allowed_colors;
    unsigned flags;
};

struct MirScheduleSummary {
    int blocks;
    int segments;
    int cfg_edges;
    int phi_edge_uses;
    int call_splits;
    int fixed_constraints;
    int maximum_pressure;
    int colored_segments;
    int rematerialized_segments;
    int spilled_segments;
    int iy_segments;
    int boundary_moves;
    int split_moves;
    int unsupported;
};

extern struct MirFunction mir;
extern int mir_virtual_iy_base;
extern int mir_virtual_iy_frame_bytes;
extern int mir_emit_instruction_index;
extern int mir_forwarded_hl_value;
extern int mir_forwarded_hl_instruction;
extern int mir_forwarded_wide_value;
extern int mir_forwarded_wide_instruction;
extern int mir_forwarded_stack_value;
extern int mir_forwarded_stack_instruction;
extern int mir_cached_call_value;
extern int mir_cached_call_instruction;
extern int mir_cached_wide_call_value;
extern int mir_cached_wide_call_instruction;

/* Cross-file helper prototypes (defined in exactly one dcc_mir_*.c file,
 * used from at least one other). */
int mir_affine_value(int value, const struct MirInsn **parameter,
                            long *constant, int depth);
int mir_block_label_before(int instruction);
int mir_call_is_bdos_family_fastcall(int call_index,
                                           const char **rtl_name,
                                           int *fn_value, int *dearg_value);
int mir_call_is_de_hl_fastcall(int call_index, const char **rtl_name,
                                     int *arg0_value, int *arg1_value);
int mir_call_is_memchr_fastcall(int call_index, int *s_value,
                                      int *c_value, int *n_value);
int mir_call_is_memcmp_fastcall(int call_index, int *s1_value,
                                int *s2_value, int *n_value);
int mir_call_is_strncmp_fastcall(int call_index, int *s1_value,
                                 int *s2_value, int *n_value);
int mir_call_is_memcpy_fastcall(int call_index, int *dst_value,
                                      int *src_value, int *n_value);
int mir_call_is_memset_fastcall(int call_index, int *dest_value,
                                       int *fill_value, int *count_value);
int mir_call_is_strchr_fastcall(int call_index, int *s_value,
                                      int *c_value);
int mir_call_is_strlen_fastcall(int call_index, int *s_value);
int mir_call_is_heap_fastcall(int call_index, const char **rtl_name,
                              int *argument_value);
int mir_call_is_strrchr_fastcall(int call_index, int *s_value,
                                       int *c_value);
int mir_call_is_user_fastcall(int call_index, struct Sym *callee,
                                    int *values);
int mir_call_uses_value(const struct MirInsn *call, int value);
int mir_compare_definition_for_branch(int instruction);
int mir_direct_branch_for_unary_not(int instruction);
int mir_unary_not_definition_for_branch(int instruction);
void mir_compute_dead_local_suffix(void);
int mir_current_frame_bytes(void);
int mir_effective_local_bytes(void);
void mir_report_dead_local_suffix(void);
int mir_declared_is_vla_object(const char *name);
const char *mir_declared_link_name(const char *name);
int mir_declared_location(const char *name, int *type, int *storage,
                                 int *offset);
int mir_declared_type_is_unstable(const char *name);
int mir_direct_branch_for_comparison(int instruction);
int mir_edge_phi_names_predecessor(int predecessor, int successor);
void mir_begin_strict_phi_fallthrough(void);
void mir_end_strict_phi_fallthrough(void);
int mir_instruction_has_phi_fallthrough(int instruction,
                                        int require_next_label);
int mir_strict_phi_fallthrough_was_used(void);
int mir_emit_constant_to_home(MirStream *out, int value, long immediate);
int mir_emit_hl_to_home(MirStream *out, int value);
int mir_home_spill_offset(int value, int *offset);
int mir_home_spill_bytes(void);
void mir_extrn_begin_attempt(void);
int mir_extrn_should_emit(struct Sym *sym);
int mir_extrn_should_emit_name(const char *name);
void mir_emit_runtime_call(MirStream *out, const char *name);
void mir_complete_kernel_prints(MirStream *out);
const char *mir_call_print_variant(const struct MirInsn *call);
int mir_try_selector(MirStream *out, int (*selector)(MirStream *));
int mir_try_emit_affine_return(MirStream *out);
int mir_try_emit_repeated_invariant_add_loop(MirStream *out);
int mir_try_emit_z80(MirStream *out);
int mir_select_report_enabled(void);
void mir_clear_debug_events(void);
void mir_reserve_declaration(int index);
void mir_reserve_declared(int index);
void mir_reserve_alias(int index);
void mir_reserve_block_binding(int index);
void mir_reserve_scope_point(int index);
void mir_reserve_flow_point(int index);
void mir_free_function_tables(void);
void mir_invalidate_debug_event_index(void);
void mir_emit_debug_events(MirStream *out, int point);
void mir_emit_first_debug_location(MirStream *out);
void mir_prepare_debug_object_states(void);
void mir_release_debug_object_states(void);
void mir_emit_debug_locations(MirStream *out, int point, int allow_registers);
void mir_emit_home_epilogue(MirStream *out, int uses_iy);
void mir_emit_home_prologue(MirStream *out, int uses_iy);
int mir_emit_home_push(MirStream *out, int value);
int mir_emit_home_to_hl(MirStream *out, int value);
int mir_emit_homed_binary_instruction(MirStream *out,
                                             const struct MirInsn *insn,
                                             int allow_comparison);
int mir_type_uses_unsigned_comparison(int type);
int mir_emit_homed_constant_binary_instruction(MirStream *out,
                                                       const struct MirInsn *insn,
                                                       int operation, long value);
int mir_homed_immediate_compare_component(int value);
void mir_homed_parameter_partition_scope(int active);
int mir_emit_homed_parameter_byte_partition(MirStream *out,int value);
int mir_value_has_unsigned_byte_range(int value,int depth);
int mir_compare_is_signed_byte_equality(const struct MirInsn *compare);
int mir_value_is_byte_induction(int value);
int mir_has_only_word_parameters(int minimum);
int mir_emit_homed_compare_false(MirStream *out,
                                        const struct MirInsn *compare,
                                        int false_label);
int mir_emit_homed_phi_copies(MirStream *out, int predecessor,
                                     int successor);
int mir_emit_homed_unary_instruction(MirStream *out,
                                            const struct MirInsn *insn);
int mir_emit_ix_offset_address_to_home(MirStream *out, int value,
                                               int offset);
void mir_emit_iy_prologue(MirStream *out);
int mir_emit_label_address_to_home(MirStream *out, int value,
                                           const char *assembly_name);
int mir_emit_load_param(MirStream *out, const struct MirInsn *param);
int mir_emit_load_param_de(MirStream *out, const struct MirInsn *param);
int mir_emit_load_param_wide(MirStream *out, const struct MirInsn *param);
int mir_emit_pointer_offset_address_to_home(MirStream *out, int dst,
                                                    int base, long offset);
void mir_emit_prologue(MirStream *out);
int mir_emit_wide_operation(MirStream *out, const struct MirInsn *insn);
int mir_wide_operation_is_signed_const_relational(
    const struct MirInsn *insn);
void mir_emit_scalar_compare(MirStream *out, int operation, int is_unsigned);
int mir_emit_scalar_immediate_compare(MirStream *out, int op, int type, long value);
void mir_emit_scalar_compare_biased_right(MirStream *out, int operation);
void mir_emit_signed_byte_extend(MirStream *out);
void mir_emit_scalar_truth_test(MirStream *out, int value);
int mir_bool_branch_load_supported(int instruction);
void mir_emit_bool_branch_load(MirStream *out, int instruction);
void mir_emit_truth_branch_load(MirStream *out, int instruction, int preserve_hl);
int mir_binary_is_byte_unit_update(const struct MirInsn *insn);
void mir_emit_byte_arithmetic_result(MirStream *out,
                                     const struct MirInsn *insn,
                                     int high_byte_preserved);
void mir_emit_hl_and_const(MirStream *out, unsigned int mask);
void mir_emit_hl_or_const(MirStream *out, unsigned int mask);
unsigned int mir_bitfield_insert_constant(const struct MirInsn *insn,
                                          long value);
void mir_emit_bitfield_extract(MirStream *out, const struct MirInsn *insn);
void mir_emit_scalar_shift(MirStream *out, const struct MirInsn *insn);
int mir_emit_scalar_bit_window(MirStream *out, const struct MirInsn *insn,
                               long count);
void mir_emit_scalar_shift_by_constant(MirStream *out, int operation,
                                       int is_unsigned, long count);
int mir_emit_stack_word_param_to_home(MirStream *out, int value, int offset);
int mir_emit_stack_byte_param_to_home(MirStream *out, int value, int offset,
                                      int type);
int mir_ulong_log2_pow2(unsigned long v);
int mir_mul_const_fast_path_eligible(unsigned long multiplier, int dst);
void mir_emit_mul_hl_const(MirStream *out, unsigned long multiplier);
void mir_emit_wide_shift_by_constant(MirStream *out, int is_left,
                                     int is_unsigned, long count);
void mir_emit_word_and_constant(MirStream *out, char hi_reg, char lo_reg,
                                 unsigned int word_mask);
int mir_emit_wide_constant_to_home(MirStream *out, int value, long immediate);
int mir_emit_wide_home_to_hl_de(MirStream *out, int value);
int mir_emit_hl_de_to_wide_home(MirStream *out, int value);
int mir_emit_wide_home_to_stack(MirStream *out, int value);
int mir_emit_cast(MirStream *out, int source_type, int target_type);
int mir_value_is_normalized_byte(int value, int type, int depth);
int mir_emit_word_param_to_home(MirStream *out, int value, int offset);
int mir_emit_byte_param_to_home(MirStream *out, int value, int offset, int type);
int mir_find_label(int label);
int mir_label_is_jump_target(int label);
int mir_insn_is_reachable(int i);
int mir_target_is_noop_fallthrough(int instruction, int target);
int mir_first_nonlabel_successor(int successor);
int mir_first_phi_or_block_end(int successor);
int mir_next_phi_in_block(int block_start, int from);
int mir_phi_physical_start(int phi_instruction);
int mir_fold_constant_binary(int op, long left, long right,
                                    int operand_type, long *result);
int mir_fold_constant_compare(int op, long left, long right,
                                     int operand_type, long *result);
int mir_float_identity_unary(const struct MirInsn *insn);
int mir_homed_string_call_argument(int value);
int mir_has_phi_instruction(void);
int mir_has_cfg_backedge(void);
int mir_general_comparison_count(void);
int mir_home_color_live_across(int instruction, int color);
int mir_de_home_live_in(int instruction);
int mir_homed_call_uses_guardable_stack_path(int instruction);
int mir_home_uses_iy(void);
int mir_constant_absolute_access_supported(const struct MirInsn *insn);
int mir_constant_absolute_address_has_index(int value);
int mir_value_is_constant_absolute_address(int value);
int mir_value_only_used_by_constant_absolute_address(int value);
int mir_value_only_used_by_absolute_access(
    int value, int (*access_supported)(const struct MirInsn *),
    int rematerializes_constant_addresses);
struct MirShapeTypes {
    int ids[MAX_STRUCTS + 1];
    int count;
};

int mir_shape_type(int type, struct MirShapeTypes *types);
int mir_resolve_named_address(
    int value, struct MirResolvedNamedAddress *out);
int mir_resolve_isolated_global_field_address(
    int value, struct MirResolvedNamedAddress *out);
int mir_prepare_constant_absolute_operand(
    MirStream *out, int value, char *operand, size_t operand_size);
int mir_object_is_fully_promoted(int object);
int mir_object_address_taken(int object);
int mir_store_is_dead(int instruction);
int mir_value_only_used_by_dead_stores(int value);
const char *mir_opcode_name(int opcode);
int mir_phi_source_for_edge(const struct MirInsn *phi,
                                   int predecessor_label, int edge_label,
                                   int successor, int phi_instruction);
int mir_phi_slot_for_edge(const struct MirInsn *phi,
                          int predecessor_label, int edge_label,
                          int successor, int phi_instruction);
int mir_begin_lazy_parameter_allocation(void);
void mir_end_lazy_parameter_allocation(void);
int mir_begin_rematerialized_home_allocation(void);
void mir_end_rematerialized_home_allocation(void);
int mir_rematerialized_home_allocation_is_active(void);
int mir_has_lazy_parameters(void);
int mir_is_lazy_parameter(int value);
int mir_lazy_parameter_count(void);
int mir_lazy_byte_parameter_count(void);
int mir_lazy_parameter_offset(int value, int *offset, int *type);
int mir_probe_wide_colors_for_homed(
    const unsigned char *rematerializable, int bounded_hybrid);
int mir_homed_rematerializable_wide_candidate_count(void);
int mir_homed_value_is_rematerializable(int value);
int mir_homed_direct_binary_only_constant(int value);
void mir_begin_homed_direct_forms(void);
void mir_end_homed_direct_forms(void);
void mir_begin_hybrid_homed_selection(void);
void mir_end_hybrid_homed_selection(void);
int mir_begin_regional_home_plan(void);
void mir_end_regional_home_plan(void);
int mir_regional_home_plan_is_active(void);
int mir_regional_rematerialization_kind(int value);
int mir_regional_parameter_location(int value, int *offset, int *type);
int mir_regional_object_home_offset(int value, int *offset);
int mir_regional_store_uses_object_home(const struct MirInsn *store);
const struct MirRegionalSegment *mir_regional_segment_for(
    int value, int instruction);
void mir_regional_begin_emission(void);
int mir_regional_before_instruction(MirStream *out, int instruction);
void mir_regional_after_instruction(int instruction);
int mir_homed_param_is_loaded(const struct MirInsn *insn);
void mir_resolve_deferred_metadata(void);
int mir_hoist_readonly_parameter_expression(void);
int mir_hoist_loop_address(void);
int mir_label_byte_loop_preheader(void);
int mir_optimize_integer_expressions(void);
int mir_reuse_wide_equality_predicates(void);
int mir_narrow_demanded_loads(void);
int mir_fold_normalized_byte_conversions(void);
int mir_has_implicit_conversion_fold(void);
int mir_fold_implicit_conversions(void);
int mir_fold_wide_add_extensions(void);
int mir_optimize_byte_checks(void);
int mir_fold_byte_range_checks(void);
int mir_optimize_boolean_multiplication(void);
int mir_value_low_bit_demand(int value);
int mir_word_values_have_same_bits(int left, int right);
int mir_private_load_can_rematerialize_at(int value, int instruction);
int mir_canonicalize_divmod_operands(void);
int mir_materialize_folded_argument_conversions(void);
int mir_spilled_argument_source_type_valid(int source_type,
                                           int argument_type);
int mir_divmod_early_store(int instruction);
int mir_memcpy_end_pointer_target(int call_index);
int mir_byte_cast_needs_no_extension(const struct MirInsn *insn);
int mir_value_needs_only_byte(int value);
int mir_combine_little_endian_byte_stores(void);
void mir_record_call_signature(int call_id, const struct Sym *prototype);
int mir_prune_constant_unreachable(void);
int mir_extended_integer_constant_conversion_folds(void);
const struct MirInsn *mir_find_compound_address(const char *name);
int mir_scalar_memory_location(const struct MirInsn *insn, int *type,
                                      int *storage, int *offset);
int mir_inline_temp_slot(const char *name);
const struct AstNode *mir_inline_unwrap_cast(
    const struct AstNode *node);
struct Sym *mir_inline_ident_symbol(
    const struct AstNode *node);
int mir_inline_is_parameter(
    const struct AstNode *node,
    const struct Sym *callee, int parameter);
int mir_inline_is_parameter_low_bytes(
    const struct AstNode *node,
    const struct Sym *callee, int parameter, int width);
int mir_inline_value_byte_lane(
    const struct AstNode *node,
    const struct Sym *callee, int lane);
int mir_iy_home_live_across_caller_clobber(void);
const char *mir_sink_name(int purpose);
void mir_thread_jumps(void);
void mir_canonicalize_signed_wide_relational_constants(void);
int mir_value_number_global_field_loads(void);
int mir_global_field_value_numbering_count(void);
int mir_repeated_named_pointer_load_count(void);
int mir_eliminate_common_block_expressions(void);
int mir_common_block_expression_elimination_count(void);
int mir_eliminate_common_region_expressions(void);
int mir_eliminate_repeated_index_addresses(void);
void mir_simplify_boolean_phi_branches(void);
int mir_boolean_phi_branch_candidate_count(void);
int mir_boolean_phi_branch_simplification_count(void);
void mir_reset_boolean_phi_branch_simplification_count(void);
void mir_forward_immediate_phi_returns(void);
int mir_phi_return_forwarding_count_value(void);
void mir_reset_phi_return_forwarding_count(void);
int mir_try_emit_homed_scalar_cfg(MirStream *out);
int mir_try_emit_compacted_regional_homed_cfg(MirStream *out);
int mir_try_emit_scheduled_machine_cfg(MirStream *out);

/* dcc_mir_kview.c: recorded kernel views. A kernel site that rejected the MIR
 * as lowered calls mir_kview_apply(); when the function has a record the
 * kernel then sees the recorded MIR in mir.insns, and mir_kview_restore()
 * puts the lowered MIR back byte for byte. */
enum MirKViewSite {
    MIR_KVIEW_MACHINE,  /* mir_try_emit_scheduled_machine_cfg */
    MIR_KVIEW_SPILLED   /* the spilled selector's semantic kernels */
};

struct MirKViewSaved {
    struct MirInsn *insns;
    int count;
    int next_value;
    int capacity;
    int view_capacity;
    int next_label;
    int oversized;              /* the view outgrows tables sized for the lowered MIR */
    unsigned long long digest[2];
};

void mir_kview_dump(int site);
int mir_kview_apply(struct MirKViewSaved *saved, int site);
void mir_kview_restore(const struct MirKViewSaved *saved);
int mir_homed_cfg_depends_on_unary_not_branch(void);
int mir_homed_cfg_was_frameless(void);
int mir_cfg_block_count(void);
unsigned mir_use_cache_generation_id(void);
int mir_homed_cfg_depends_on_word_store(void);
int mir_homed_cfg_depends_on_dynamic_index(void);
int mir_homed_cfg_depends_on_constant_absolute(void);
long mir_stream_size(MirStream *stream);
int mir_stream_instruction_count(MirStream *stream);
int mir_try_emit_homed_scalar_dag(MirStream *out);
int mir_try_emit_scalar_dag(MirStream *out);
int mir_try_emit_byte_return_dag(MirStream *out);
int mir_spilled_cfg_depends_on_constant_absolute(void);
int mir_spilled_cfg_depends_on_dynamic_index_base_forwarding(void);
int mir_spilled_cfg_depends_on_direct_byte_param(void);
int mir_spilled_cfg_depends_on_constant_index_absolute(void);
int mir_spilled_cfg_depends_on_wide_constant_rematerialization(void);
int mir_spilled_cfg_depends_on_indirect_incdec(void);
int mir_spilled_cfg_depends_on_pointer_difference_shift(void);
int mir_spilled_cfg_depends_on_wide_call_constant_comparison(void);
int mir_spilled_cfg_depends_on_local_constant_byte_store(void);
int mir_spilled_cfg_depends_only_on_unsigned_wide_constant_relational(void);
int mir_spilled_cfg_has_wide_mulmod_fusion(void);
int mir_spilled_cfg_has_divmod_pair(void);
int mir_spilled_cfg_divmod_has_dead_result(void);
int mir_spilled_cfg_depends_on_unary_not_branch_fusion(void);
int mir_spilled_cfg_depends_on_planned_stack_handoff(void);
int mir_spilled_cfg_depends_on_planned_index_base_handoff(void);
int mir_spilled_cfg_depends_on_stable_pointer_local_home(void);
int mir_spilled_cfg_depends_on_stable_pointer_local_slot(void);
void mir_begin_stable_pointer_local_homes(void);
void mir_end_stable_pointer_local_homes(void);
int mir_spilled_cfg_depends_on_rhs_stack_forwarding(void);
int mir_spilled_cfg_depends_on_binary_load_pair_forwarding(void);
int mir_spilled_cfg_depends_on_dense_byte_switch(void);
int mir_spilled_cfg_dense_byte_switch_case_count(void);
int mir_spilled_cfg_dense_byte_switch_width(void);
int mir_spilled_cfg_dense_byte_switch_uses_direct_condition(void);
int mir_spilled_cfg_dense_byte_switch_uses_postincrement_index(void);
int mir_spilled_cfg_inline_postincrement_uses(void);
int mir_spilled_cfg_inline_indexed_stack_store_uses(void);
int mir_spilled_cfg_inline_simple_indexed_store_uses(void);
int mir_spilled_cfg_small_selfstore_add_uses(void);
int mir_spilled_cfg_uses_exact_semantic_kernel(void);
void mir_begin_general_rhs_stack_forwarding(void);
void mir_end_general_rhs_stack_forwarding(void);
int mir_spilled_cfg_depends_on_indirect_store_value_forwarding(void);
int mir_spilled_cfg_indirect_store_value_forwarding_uses(void);
void mir_begin_indirect_store_value_forwarding(void);
void mir_end_indirect_store_value_forwarding(void);
int mir_spilled_cfg_depends_on_branch_condition_forwarding(void);
int mir_spilled_cfg_branch_condition_forwarding_uses(void);
void mir_begin_branch_condition_forwarding(void);
void mir_end_branch_condition_forwarding(void);
void mir_begin_address_rematerialization(void);
void mir_end_address_rematerialization(void);
void mir_begin_block_cse_address_rematerialization(void);
void mir_end_block_cse_address_rematerialization(void);
int mir_address_rematerialization_candidate_count(void);
void mir_begin_phi_slot_cleanup(void);
void mir_begin_boolean_phi_branch_folding(void);
void mir_end_phi_slot_cleanup(void);
void mir_end_boolean_phi_branch_folding(void);
int mir_spilled_cfg_depends_on_indirect_store_address_forwarding(void);
int mir_spilled_cfg_indirect_store_address_forwarding_uses(void);
void mir_begin_indirect_store_address_forwarding(void);
void mir_end_indirect_store_address_forwarding(void);
void mir_begin_wide_binary_lhs_forwarding(void);
void mir_end_wide_binary_lhs_forwarding(void);
void mir_begin_wide_binary_rhs_forwarding(void);
void mir_end_wide_binary_rhs_forwarding(void);
int mir_wide_binary_rhs_forwarding_use_count(void);
void mir_begin_wide_store_forwarding(void);
void mir_end_wide_store_forwarding(void);
void mir_begin_stable_pointer_argument_rematerialization(void);
void mir_end_stable_pointer_argument_rematerialization(void);
void mir_begin_global_argument_rematerialization(void);
void mir_end_global_argument_rematerialization(void);
void mir_begin_wide_first_argument_stack_cache(void);
void mir_end_wide_first_argument_stack_cache(void);
void mir_begin_narrow_argument_direct_push(void);
void mir_end_narrow_argument_direct_push(void);
void mir_begin_constant_argument_prepacking(void);
void mir_end_constant_argument_prepacking(void);
void mir_begin_promoted_local_slot_reuse(void);
void mir_end_promoted_local_slot_reuse(void);
int mir_spilled_cfg_depends_on_promoted_local_slot_reuse(void);
int mir_spilled_cfg_depends_on_wide_store_forwarding(void);
int mir_try_emit_spilled_scalar_cfg(MirStream *out);
int mir_spilled_cfg_depends_on_dead_store_forwarding(void);
int mir_spilled_cfg_emitted_frame_bytes(void);
int mir_next_use(int value, int after);
int mir_last_use(int value);
int mir_value_has_use(int value);
int mir_value_has_use_after(int value, int instruction);
int mir_value_live_out_of_instruction(int value, int instruction);
int mir_value_use_count(int value);
int mir_call_has_odd_argument_bytes(const struct MirInsn *call);
int mir_verify_and_dump(void);
int mir_verify_dominance(void);
int mir_target_constraint_for_insn(
    const struct MirInsn *insn, struct MirTargetConstraint *out);
void mir_target_report_shadow_plan(void);
int mir_build_shadow_schedule(struct MirScheduleSummary *summary);
void mir_schedule_report_shadow_plan(void);
const struct MirInsn *mir_definition(int value);
void mir_invalidate_use_cache(void);
struct MirInsn *mir_mutable_definition(int value);
int mir_load_is_single_call_argument(int value, int size);
void mir_emit_virtual_load(MirStream *out, int value);
int mir_value_is_wide(int value);
int mir_value_is_selfstore_incdec(int value);

int mir_instruction_dominates_by_reachability(int first, int second);

#endif /* DCC_MIR_INTERNAL_H */
