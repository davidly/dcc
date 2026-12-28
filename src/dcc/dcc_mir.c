/**
 * @file dcc_mir.c
 * @brief Builds, analyzes, allocates, and verifies a function's MIR.
 *
 * @par Role
 * Owns the current MirFunction and lowers frontend capture events into typed
 * virtual-register instructions. It also repairs metadata, builds the CFG and
 * def-use information, runs liveness and home allocation, canonicalizes MIR,
 * and verifies or reports the completed function.
 *
 * @par Key entry points
 * mir_begin_function(), the mir_capture_*() API, mir_verify_and_dump(), and
 * mir_finish_translation_unit().
 *
 * @par Boundary
 * dcc_mir_verify.c owns independent CFG dominance verification.
 * dcc_mir_select.c owns candidate ordering and final output commit; emitter
 * modules consume the verified state declared in dcc_mir_internal.h.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "dcc.h"
#include "dcc_ast_internal.h"
#include "dcc_mir.h"
#include "dcc_mir_internal.h"


struct MirFunction mir;

static char mir_first_incomplete_function[64];
static int mir_first_incomplete_count;
static int mir_first_incomplete_kinds[AST_LAST_KIND + 1];

static void mir_record_incomplete_function(
    int opaque_count, const int *opaque_kinds)
{
    if (getenv("DCC_MIR_REQUIRE_COMPLETE") == NULL ||
        opaque_count == 0 || mir_first_incomplete_function[0] != 0)
        return;

    strncpy(mir_first_incomplete_function, mir.name,
            sizeof(mir_first_incomplete_function) - 1);
    mir_first_incomplete_function[
        sizeof(mir_first_incomplete_function) - 1] = 0;
    mir_first_incomplete_count = opaque_count;
    memcpy(mir_first_incomplete_kinds, opaque_kinds,
           sizeof(mir_first_incomplete_kinds));
}

void mir_finish_translation_unit(void)
{
    int kind;
    int first = 1;

    if (getenv("DCC_MIR_REQUIRE_COMPLETE") == NULL ||
        mir_first_incomplete_function[0] == 0 || errors != 0)
        return;

    fprintf(stderr, "MIR completeness failed for function %s opaque=%d kinds=",
            mir_first_incomplete_function, mir_first_incomplete_count);
    for (kind = AST_NONE; kind <= AST_LAST_KIND; ++kind)
        if (mir_first_incomplete_kinds[kind] != 0) {
            fprintf(stderr, "%s%s:%d", first ? "" : ",",
                    ast_kind_name(kind), mir_first_incomplete_kinds[kind]);
            first = 0;
        }
    fputc('\n', stderr);
    fatal("incomplete MIR coverage");
}

int mir_virtual_iy_base;
int mir_virtual_iy_frame_bytes;
int mir_emit_instruction_index = -1;

/* Forward declarations: mir_emit and the declaration/compound-literal splice
 * helpers must invalidate the def-use cache defined further down this file
 * (see mir_ensure_use_cache) whenever they change mir.insns, and several
 * self-interleaved read/mutate passes (mir_value_number_global_field_loads
 * and friends, also further down but defined earlier in the file than the
 * cache) must suspend the cache's scope for their own duration - see their
 * mir_use_cache_saved_scope comments. mir_use_cache_scope_active itself is
 * defined (not just declared) down there, alongside the rest of the cache
 * state it belongs with. */
void mir_invalidate_use_cache(void);
static int mir_use_cache_scope_active;
static int mir_phi_index_dirty;
static int mir_definition_prefix;

/* mir_cfg_block_count (dcc_mir_select.c) is a pure function of mir.insns -
 * every mutation site that could change its answer (mir_emit's append,
 * every in-place opcode/count rewrite already audited for the def-use
 * cache above, plus the count/content restores in dcc_mir_select.c's
 * candidate rollback paths, which are always followed by a
 * mir_verify_and_dump call that itself invalidates first) already calls
 * mir_invalidate_use_cache. Piggybacking on that same signal via a
 * monotonic generation counter means mir_cfg_block_count's own cache
 * inherits this cache's already-verified invalidation coverage instead of
 * re-deriving (and re-risking getting wrong) its own. */
static unsigned mir_use_cache_generation;
int mir_forwarded_hl_value = -1;
int mir_forwarded_hl_instruction = -1;
int mir_forwarded_wide_value = -1;
int mir_forwarded_wide_instruction = -1;
int mir_forwarded_stack_value = -1;
int mir_forwarded_stack_instruction = -1;
int mir_cached_call_value = -1;
int mir_cached_call_instruction = -1;
int mir_cached_wide_call_value = -1;
int mir_cached_wide_call_instruction = -1;

static int *mir_lazy_saved_colors;
static int *mir_lazy_saved_spills;
static int mir_lazy_saved_spill_count;
static int mir_lazy_saved_fixed_moves;
static int mir_lazy_saved_operand_moves;
static int mir_lazy_saved_phi_moves;
static int *mir_rematerialized_saved_colors;
static int *mir_rematerialized_saved_spills;
static int mir_rematerialized_saved_spill_count;
static int mir_rematerialized_saved_fixed_moves;
static int mir_rematerialized_saved_operand_moves;
static int mir_rematerialized_saved_phi_moves;
static int mir_rematerialized_home_allocation_active;
static int *mir_regional_saved_colors;
static int *mir_regional_saved_spills;
static int *mir_regional_base_colors;
static int *mir_regional_base_spills;
static int mir_regional_saved_spill_count;
static int mir_regional_saved_fixed_moves;
static int mir_regional_saved_operand_moves;
static int mir_regional_saved_phi_moves;
static int mir_regional_home_plan_active;
static int *mir_regional_object_homes;
static unsigned char *mir_regional_register_valid;
static int mir_regional_register_valid_capacity;
static int mir_regional_emission_region = -1;
static int mir_regional_boundary_pending;
static int mir_lazy_allocation_active;
static int mir_extended_integer_constant_conversion_fold_count;
static unsigned long mir_inline_live_temp_mask;
static int mir_inline_temp_ids[MAX_PROTO_PARAMS];
static const char *mir_inline_local_src_name;
static const char *mir_inline_local_temp_name;
static int mir_inline_expand_depth;
/* Cloning the local's initializer: S3p4 counts it apart. */
static int g_mir_s3p4_in_init;

struct MirInlineCallScope {
    unsigned long live_temp_mask;
    int temp_ids[MAX_PROTO_PARAMS];
};

/* Direct AST consumer, used only for automatic-inline profitability. */
static const struct AstNode *mir_lowering_expr_current;
static const struct AstNode *mir_lowering_expr_parent;

static int mir_inline_substitutable(const struct Sym *symbol)
{
    return symbol != NULL && symbol->is_static && symbol->is_inline &&
           (symbol->inline_return_expr != NULL ||
            symbol->inline_stmt_expr != NULL ||
            symbol->inline_stmt_body != NULL);
}

const char *mir_opcode_name(int opcode)
{
    switch (opcode) {
    case MIR_NOP: return "nop";
    case MIR_PARAM: return "param";
    case MIR_CONST: return "const";
    case MIR_FLOAT_CONST: return "fconst";
    case MIR_STRING_ADDRESS: return "straddr";
    case MIR_ADDRESS: return "address";
    case MIR_COMPOUND_ADDRESS: return "clitaddr";
    case MIR_INDEX_ADDRESS: return "indexaddr";
    case MIR_MEMBER_ADDRESS: return "memberaddr";
    case MIR_VLA_SIZE: return "vlasize";
    case MIR_LOAD: return "load";
    case MIR_LOAD_INDIRECT: return "loadind";
    case MIR_INDEX_LOAD: return "index";
    case MIR_STORE: return "store";
    case MIR_STORE_INDIRECT: return "storeind";
    case MIR_COPY_AGGREGATE: return "copyagg";
    case MIR_VLA_SAVE: return "vlasave";
    case MIR_VLA_ALLOC: return "vlaalloc";
    case MIR_VLA_RESTORE: return "vlarestore";
    case MIR_UNARY: return "unary";
    case MIR_BINARY: return "binary";
    case MIR_ARG: return "arg";
    case MIR_CALL: return "call";
    case MIR_CALL_AGGREGATE: return "callagg";
    case MIR_VA_START: return "vastart";
    case MIR_VA_END: return "vaend";
    case MIR_VA_ARG: return "vaarg";
    case MIR_LABEL: return "label";
    case MIR_JUMP: return "jump";
    case MIR_BRANCH_FALSE: return "brfalse";
    case MIR_DECL_PLACEHOLDER: return "decl";
    case MIR_OBJECT_MERGE: return "objmerge";
    case MIR_PHI: return "phi";
    case MIR_RETURN: return "return";
    default: return "opaque";
    }
}

const char *mir_sink_name(int purpose)
{
    switch (purpose) {
    case EMIT_SINK_FINAL: return "final";
    case EMIT_SINK_DEFERRED: return "deferred";
    default: return "unknown";
    }
}

static struct MirInsn *mir_emit(int opcode)
{
    struct MirInsn *insn;

    if (!mir.active)
        return NULL;
    if (mir.count == mir.capacity) {
        int new_capacity = mir.capacity ? mir.capacity * 2 : 128;
        struct MirInsn *new_insns = (struct MirInsn *)realloc(
            mir.insns, (size_t)new_capacity * sizeof(*new_insns));
        if (new_insns == NULL)
            fatal("out of memory building MIR");
        mir.insns = new_insns;
        mir.capacity = new_capacity;
    }
    insn = &mir.insns[mir.count++];
    /* An append preserves the instruction indices of the old prefix. */
    {
        int prefix = mir_definition_prefix;
        mir_invalidate_use_cache();
        mir_definition_prefix = prefix;
    }
    memset(insn, 0, sizeof(*insn));
    insn->opcode = opcode;
    insn->dst = -1;
    insn->src1 = -1;
    insn->src2 = -1;
    insn->label = -1;
    insn->phi_pred1 = -1;
    insn->phi_pred2 = -1;
    insn->object = -1;
    return insn;
}

static int mir_new_value(void)
{
    return mir.next_value++;
}

/* Grow a zero-filled per-function table so that index `needed` is valid. */
static void *mir_grow_table(void *table, int *capacity, int needed,
                            size_t element_size, const char *what)
{
    int old_capacity = *capacity;
    int new_capacity = old_capacity > 0 ? old_capacity : 64;
    void *grown;

    if (needed < old_capacity)
        return table;
    while (new_capacity <= needed) {
        if (new_capacity > 0x3fffffff) {
            char message[96];

            snprintf(message, sizeof(message),
                     "limit: too many %s in one function", what);
            fatal(message);
        }
        new_capacity *= 2;
    }
    grown = realloc(table, (size_t)new_capacity * element_size);
    if (grown == NULL)
        fatal("out of memory growing the MIR per-function tables");
    memset((char *)grown + (size_t)old_capacity * element_size, 0,
           (size_t)(new_capacity - old_capacity) * element_size);
    *capacity = new_capacity;
    return grown;
}

/* The capacity mir_grow_table reaches for `needed` starting from `capacity`. */
static int column_capacity_after(int capacity, int needed)
{
    int grown = capacity > 0 ? capacity : 64;

    while (grown <= needed)
        grown *= 2;
    return grown;
}

void mir_reserve_declaration(int index)
{
    int capacity = mir.declaration_capacity;
    int c1 = capacity, c2 = capacity, c3 = capacity, c4 = capacity, c5 = capacity;

    if (index < capacity)
        return;
    mir.declaration_placeholders = (int *)mir_grow_table(
        mir.declaration_placeholders, &capacity, index, sizeof(int),
        "block declarations");
    mir.declaration_scope_ends = (int *)mir_grow_table(
        mir.declaration_scope_ends, &c1, index, sizeof(int),
        "block declarations");
    mir.declaration_scope_labels = (int *)mir_grow_table(
        mir.declaration_scope_labels, &c2, index, sizeof(int),
        "block declarations");
    mir.declaration_nodes = (const struct AstNode **)mir_grow_table(
        (void *)mir.declaration_nodes, &c3, index,
        sizeof(*mir.declaration_nodes), "block declarations");
    mir.declaration_bound = (const struct AstBoundDecl **)mir_grow_table(
        (void *)mir.declaration_bound, &c5, index,
        sizeof(*mir.declaration_bound), "block declarations");
    mir.declaration_consumed = (unsigned char *)mir_grow_table(
        mir.declaration_consumed, &c4, index, 1, "block declarations");
    mir.declaration_capacity = capacity;
}

#define MIR_GROW_COLUMN(column) \
    do { \
        int column_capacity = capacity; \
        (column) = mir_grow_table((void *)(column), &column_capacity, index, \
                                  sizeof(*(column)), "local declarations"); \
    } while (0)

void mir_reserve_declared(int index)
{
    int capacity = mir.declared_capacity;

    if (index < capacity)
        return;
    MIR_GROW_COLUMN(mir.declared_names);
    MIR_GROW_COLUMN(mir.debug_decl_names);
    MIR_GROW_COLUMN(mir.declared_types);
    MIR_GROW_COLUMN(mir.declared_type_unstable);
    MIR_GROW_COLUMN(mir.declared_storage);
    MIR_GROW_COLUMN(mir.declared_offsets);
    MIR_GROW_COLUMN(mir.declared_sizes);
    MIR_GROW_COLUMN(mir.declared_dim_counts);
    MIR_GROW_COLUMN(mir.declared_dims);
    MIR_GROW_COLUMN(mir.declared_link_names);
    MIR_GROW_COLUMN(mir.declared_elem_sizes);
    MIR_GROW_COLUMN(mir.declared_vla_size_offsets);
    MIR_GROW_COLUMN(mir.declared_is_vla);
    MIR_GROW_COLUMN(mir.declared_is_array);
    MIR_GROW_COLUMN(mir.declared_is_volatile);
    MIR_GROW_COLUMN(mir.declared_pointee_is_volatile);
    MIR_GROW_COLUMN(mir.declared_pointee_volatile_masks);
    MIR_GROW_COLUMN(mir.declared_dynamic_strides);
    MIR_GROW_COLUMN(mir.declared_runtime_stride_names);
    MIR_GROW_COLUMN(mir.declared_is_const);
    MIR_GROW_COLUMN(mir.declared_const_values);
    MIR_GROW_COLUMN(mir.declared_is_funcptr);
    MIR_GROW_COLUMN(mir.declared_funcptr_return_types);
    MIR_GROW_COLUMN(mir.declared_has_proto);
    MIR_GROW_COLUMN(mir.declared_proto_nargs);
    MIR_GROW_COLUMN(mir.declared_proto_variadic);
    MIR_GROW_COLUMN(mir.declared_proto_types);
    mir.declared_capacity = column_capacity_after(capacity, index);
}

void mir_reserve_alias(int index)
{
    int capacity = mir.alias_capacity;

    if (index < capacity)
        return;
    MIR_GROW_COLUMN(mir.alias_source_names);
    MIR_GROW_COLUMN(mir.alias_internal_names);
    MIR_GROW_COLUMN(mir.alias_declaration_indices);
    MIR_GROW_COLUMN(mir.alias_starts);
    MIR_GROW_COLUMN(mir.alias_census);
    mir.alias_capacity = column_capacity_after(capacity, index);
}

void mir_reserve_block_binding(int index)
{
    int capacity = mir.block_binding_capacity;

    if (index < capacity)
        return;
    MIR_GROW_COLUMN(mir.block_binding_names);
    MIR_GROW_COLUMN(mir.block_binding_objects);
    mir.block_binding_capacity = column_capacity_after(capacity, index);
}

void mir_reserve_scope_point(int index)
{
    mir.scope_points = (int *)mir_grow_table(
        mir.scope_points, &mir.scope_point_capacity, index, sizeof(int),
        "block scopes");
}

void mir_reserve_flow_point(int index)
{
    mir.flow_points = (int *)mir_grow_table(
        mir.flow_points, &mir.flow_point_capacity, index, sizeof(int),
        "break, continue and goto statements");
}

void mir_free_function_tables(void)
{
    free(mir.declaration_placeholders);
    free(mir.declaration_scope_ends);
    free(mir.declaration_scope_labels);
    free((void *)mir.declaration_nodes);
    free((void *)mir.declaration_bound);
    free(mir.declaration_consumed);
    mir.declaration_placeholders = NULL;
    mir.declaration_scope_ends = NULL;
    mir.declaration_scope_labels = NULL;
    mir.declaration_nodes = NULL;
    mir.declaration_bound = NULL;
    mir.declaration_consumed = NULL;
    mir.declaration_capacity = 0;
    free((void *)mir.deferred_sizeof_nodes);
    free(mir.deferred_sizeof_values);
    mir.deferred_sizeof_nodes = NULL;
    mir.deferred_sizeof_values = NULL;
    mir.deferred_sizeof_capacity = 0;
    free(mir.declared_names);
    free((void *)mir.debug_decl_names);
    free(mir.declared_types);
    free(mir.declared_type_unstable);
    free(mir.declared_storage);
    free(mir.declared_offsets);
    free(mir.declared_sizes);
    free(mir.declared_dim_counts);
    free(mir.declared_dims);
    free(mir.declared_link_names);
    free(mir.declared_elem_sizes);
    free(mir.declared_vla_size_offsets);
    free(mir.declared_is_vla);
    free(mir.declared_is_array);
    free(mir.declared_is_volatile);
    free(mir.declared_pointee_is_volatile);
    free(mir.declared_pointee_volatile_masks);
    free(mir.declared_dynamic_strides);
    free(mir.declared_runtime_stride_names);
    free(mir.declared_is_const);
    free(mir.declared_const_values);
    free(mir.declared_is_funcptr);
    free(mir.declared_funcptr_return_types);
    free(mir.declared_has_proto);
    free(mir.declared_proto_nargs);
    free(mir.declared_proto_variadic);
    free(mir.declared_proto_types);
    mir.declared_names = NULL;
    mir.debug_decl_names = NULL;
    mir.declared_types = NULL;
    mir.declared_type_unstable = NULL;
    mir.declared_storage = NULL;
    mir.declared_offsets = NULL;
    mir.declared_sizes = NULL;
    mir.declared_dim_counts = NULL;
    mir.declared_dims = NULL;
    mir.declared_link_names = NULL;
    mir.declared_elem_sizes = NULL;
    mir.declared_vla_size_offsets = NULL;
    mir.declared_is_vla = NULL;
    mir.declared_is_array = NULL;
    mir.declared_is_volatile = NULL;
    mir.declared_pointee_is_volatile = NULL;
    mir.declared_pointee_volatile_masks = NULL;
    mir.declared_dynamic_strides = NULL;
    mir.declared_runtime_stride_names = NULL;
    mir.declared_is_const = NULL;
    mir.declared_const_values = NULL;
    mir.declared_is_funcptr = NULL;
    mir.declared_funcptr_return_types = NULL;
    mir.declared_has_proto = NULL;
    mir.declared_proto_nargs = NULL;
    mir.declared_proto_variadic = NULL;
    mir.declared_proto_types = NULL;
    mir.declared_capacity = 0;
    free(mir.alias_source_names);
    free(mir.alias_internal_names);
    free(mir.alias_declaration_indices);
    free(mir.alias_starts);
    free(mir.alias_census);
    mir.alias_source_names = NULL;
    mir.alias_internal_names = NULL;
    mir.alias_declaration_indices = NULL;
    mir.alias_starts = NULL;
    mir.alias_census = NULL;
    mir.alias_capacity = 0;
    free(mir.block_binding_names);
    free(mir.block_binding_objects);
    mir.block_binding_names = NULL;
    mir.block_binding_objects = NULL;
    mir.block_binding_capacity = 0;
    free(mir.scope_points);
    mir.scope_points = NULL;
    mir.scope_point_capacity = 0;
    free(mir.flow_points);
    mir.flow_points = NULL;
    mir.flow_point_capacity = 0;
}

void mir_record_call_signature(int call_id, const struct Sym *prototype)
{
    struct MirCallSignature *signature;

    if (call_id < 0)
        return;
    if (call_id >= mir.call_signature_capacity) {
        int old_capacity = mir.call_signature_capacity;
        int new_capacity = old_capacity > 0 ? old_capacity : 16;
        struct MirCallSignature *grown;

        while (new_capacity <= call_id)
            new_capacity *= 2;
        grown = (struct MirCallSignature *)realloc(
            mir.call_signatures, (size_t)new_capacity * sizeof(*grown));
        if (grown == NULL)
            fatal("out of memory recording MIR call signatures");
        mir.call_signatures = grown;
        memset(mir.call_signatures + old_capacity, 0,
               (size_t)(new_capacity - old_capacity) *
                   sizeof(*mir.call_signatures));
        mir.call_signature_capacity = new_capacity;
    }
    signature = &mir.call_signatures[call_id];
    memset(signature, 0, sizeof(*signature));
    if (prototype == NULL)
        return;
    signature->present = 1;
    signature->has_proto = prototype->has_proto;
    signature->parameter_count = prototype->proto_nargs;
    signature->variadic = prototype->proto_variadic;
    signature->return_type = prototype->storage == SC_FUNC
        ? prototype->type
        : (prototype->funcptr_return_type != 0
           ? prototype->funcptr_return_type
           : type_decay_ptr(prototype->type));
    memcpy(signature->parameter_types, prototype->proto_types,
           sizeof(signature->parameter_types));
}

static int mir_new_label(void)
{
    return mir.next_label++;
}

static void mir_copy_name(char *dst, const char *name)
{
    size_t length;

    if (name == NULL)
        name = "?";
    length = strlen(name);
    if (length >= 64)
        length = 63;
    memcpy(dst, name, length);
    dst[length] = 0;
}

void mir_invalidate_debug_event_index(void)
{
    free(mir.debug_event_heads);
    free(mir.debug_event_next);
    mir.debug_event_heads = NULL;
    mir.debug_event_next = NULL;
    mir.debug_event_index_count = 0;
}

void mir_clear_debug_events(void)
{
    int event;

    for (event = 0; event < mir.debug_event_count; ++event)
        free(mir.debug_events[event].text);
    mir_invalidate_debug_event_index();
    free(mir.debug_events);
    mir.debug_events = NULL;
    mir.debug_event_count = 0;
    mir.debug_event_capacity = 0;
}

static int mir_capture_debug_text(const char *text)
{
    struct MirDebugEvent *event;
    size_t length;

    if (!mir.active || !DEBUG_METADATA_ENABLED || text == NULL)
        return 0;
    if (mir.debug_event_count == mir.debug_event_capacity) {
        int capacity = mir.debug_event_capacity == 0
            ? 32 : mir.debug_event_capacity * 2;
        struct MirDebugEvent *events =
            (struct MirDebugEvent *)realloc(
                mir.debug_events,
                (size_t)capacity * sizeof(*mir.debug_events));
        if (events == NULL)
            fatal("out of memory capturing MIR debug metadata");
        mir.debug_events = events;
        mir.debug_event_capacity = capacity;
    }
    mir_invalidate_debug_event_index();
    event = &mir.debug_events[mir.debug_event_count++];
    event->point = mir.count;
    length = strlen(text) + 1;
    event->text = (char *)malloc(length);
    if (event->text == NULL)
        fatal("out of memory capturing MIR debug text");
    memcpy(event->text, text, length);
    return 1;
}

static void mir_object_transfer(const struct MirInsn *insn,
                                const int *input, int *output);
static int mir_find_object(const char *name);

int mir_capture_debug_location(const char *file, int line)
{
    char text[512];
    const char *source =
        file != NULL ? file : input_name != NULL ? input_name : "<input>";
    size_t used = 0;

    if (!mir.active || !DEBUG_METADATA_ENABLED || line <= 0)
        return 0;
    used += (size_t)snprintf(text + used, sizeof(text) - used,
                             ";@dcc-line \"");
    while (*source != 0 && used + 3 < sizeof(text)) {
        if (*source == '\\' || *source == '"')
            text[used++] = '\\';
        text[used++] = *source++;
    }
    snprintf(text + used, sizeof(text) - used, "\" %d\n", line);
    return mir_capture_debug_text(text);
}

int mir_capture_debug_variable(
    const char *function, const struct Sym *symbol, int end)
{
    char text[1024];
    char variable_name[64];
    size_t used;
    int dimension;

    if (!mir.active || !DEBUG_METADATA_ENABLED || function == NULL || symbol == NULL)
        return 0;
    debug_symbol_name(symbol, variable_name, sizeof(variable_name));
    if (end) {
        snprintf(text, sizeof(text),
                 ";@dcc-var-end \"%s\" \"%s\" %d\n",
                 function, variable_name, symbol->offset);
        return mir_capture_debug_text(text);
    }
    used = (size_t)snprintf(
        text, sizeof(text),
        ";@dcc-var \"%s\" \"%s\" %d %d %d %d %d %d %d %d \"",
        function, variable_name, symbol->type, symbol->storage,
        symbol->offset, symbol->size, symbol->is_array, symbol->is_vla,
        symbol->elem_size, symbol->is_funcptr);
    for (dimension = 0;
         dimension < symbol->dim_count && used + 24 < sizeof(text);
         ++dimension)
        used += (size_t)snprintf(
            text + used, sizeof(text) - used, "%s%d",
            dimension != 0 ? "," : "", symbol->dims[dimension]);
    snprintf(text + used, sizeof(text) - used, "\"\n");
    return mir_capture_debug_text(text);
}

int mir_capture_debug_function_end(
    const char *assembly_name, const char *source_name)
{
    char text[256];

    if (!mir.active || !DEBUG_METADATA_ENABLED ||
        assembly_name == NULL || source_name == NULL)
        return 0;
    snprintf(text, sizeof(text),
             ";@dcc-func-end \"%s\" \"%s\"\n",
             assembly_name, source_name);
    return mir_capture_debug_text(text);
}

void mir_emit_debug_events(MirStream *out, int point)
{
    int event;

    if (!DEBUG_METADATA_ENABLED)
        return;
    if (mir.debug_event_heads == NULL ||
        mir.debug_event_index_count != mir.count) {
        mir_invalidate_debug_event_index();
        mir.debug_event_heads = (int *)malloc(
            ((size_t)mir.count + 1) * sizeof(*mir.debug_event_heads));
        mir.debug_event_next = (int *)malloc(
            (size_t)mir.debug_event_count * sizeof(*mir.debug_event_next));
        if (mir.debug_event_heads == NULL ||
            (mir.debug_event_count != 0 && mir.debug_event_next == NULL))
            fatal("out of memory indexing MIR debug events");
        for (event = 0; event <= mir.count; ++event)
            mir.debug_event_heads[event] = -1;
        /* Prepend backwards to preserve capture order at each point. */
        for (event = mir.debug_event_count - 1; event >= 0; --event) {
            int target = mir.debug_events[event].point;
            if (target >= 0 && target <= mir.count) {
                mir.debug_event_next[event] = mir.debug_event_heads[target];
                mir.debug_event_heads[target] = event;
            }
        }
        mir.debug_event_index_count = mir.count;
    }
    if (point >= 0 && point <= mir.count)
        for (event = mir.debug_event_heads[point]; event >= 0;
             event = mir.debug_event_next[event])
            mir_stream_puts(mir.debug_events[event].text, out);
    if (opt_debug_lines)
        mir_emit_debug_locations(out, point, 1);
}

void mir_emit_first_debug_location(MirStream *out)
{
    int event;

    if (!DEBUG_METADATA_ENABLED)
        return;
    for (event = 0; event < mir.debug_event_count; ++event)
        if (!strncmp(mir.debug_events[event].text, ";@dcc-line ", 11)) {
            mir_stream_puts(mir.debug_events[event].text, out);
            mir_emit_debug_locations(out, mir.debug_events[event].point, 0);
            return;
        }
}

static void mir_release_debug_decls(void)
{
    int declaration;

    for (declaration = 0; declaration < mir.debug_decl_count; ++declaration)
        free(mir.debug_decls[declaration].prefix);
    free(mir.debug_decls);
    mir.debug_decls = NULL;
    mir.debug_decl_count = 0;
}

void mir_release_debug_object_states(void)
{
    mir_release_debug_decls();
    free(mir.debug_object_in);
    free(mir.debug_object_out);
    mir.debug_object_in = NULL;
    mir.debug_object_out = NULL;
    mir.debug_object_state_count = 0;
}

void mir_prepare_debug_object_states(void)
{
    size_t state_count;
    int *next_state;
    int *predecessor_offsets;
    int *predecessors;
    int *next_predecessor;
    int changed;
    int instruction;
    int object;

    mir_release_debug_object_states();
    if (!opt_debug_lines || mir.count <= 0 || mir.object_count <= 0)
        return;
    /* Index incoming CFG edges once. Scanning every instruction for each
     * target made each debug-state fixed-point pass quadratic in MIR size. */
    predecessor_offsets = (int *)calloc(
        (size_t)mir.count + 1, sizeof(*predecessor_offsets));
    next_predecessor = (int *)malloc(
        (size_t)mir.count * sizeof(*next_predecessor));
    if (predecessor_offsets == NULL || next_predecessor == NULL)
        fatal("out of memory indexing debug object predecessors");
    for (instruction = 0; instruction < mir.count; ++instruction) {
        int successor;
        for (successor = 0;
             successor < mir.insns[instruction].successor_count; ++successor)
            ++predecessor_offsets[
                mir.insns[instruction].successors[successor] + 1];
    }
    for (instruction = 1; instruction <= mir.count; ++instruction)
        predecessor_offsets[instruction] += predecessor_offsets[instruction - 1];
    predecessors = (int *)malloc(
        (size_t)predecessor_offsets[mir.count] * sizeof(*predecessors));
    if (predecessor_offsets[mir.count] != 0 && predecessors == NULL)
        fatal("out of memory indexing debug object predecessors");
    memcpy(next_predecessor, predecessor_offsets,
           (size_t)mir.count * sizeof(*next_predecessor));
    for (instruction = 0; instruction < mir.count; ++instruction) {
        int successor;
        for (successor = 0;
             successor < mir.insns[instruction].successor_count; ++successor) {
            int target = mir.insns[instruction].successors[successor];
            predecessors[next_predecessor[target]++] = instruction;
        }
    }
    free(next_predecessor);
    memset(mir.debug_object_fully_promoted, 1,
           sizeof(mir.debug_object_fully_promoted));
    for (instruction = 0; instruction < mir.count; ++instruction)
        if (mir.insns[instruction].opcode == MIR_LOAD &&
            mir.insns[instruction].object >= 0 &&
            mir.insns[instruction].object < mir.object_count)
            mir.debug_object_fully_promoted[mir.insns[instruction].object] = 0;
    state_count = (size_t)mir.count * mir.object_count;
    mir.debug_object_in = (int *)malloc(state_count * sizeof(int));
    mir.debug_object_out = (int *)malloc(state_count * sizeof(int));
    next_state = (int *)malloc((size_t)mir.object_count * sizeof(int));
    if (!mir.debug_object_in || !mir.debug_object_out || !next_state)
        fatal("out of memory preparing debug object locations");
    for (instruction = 0; instruction < (int)state_count; ++instruction) {
        mir.debug_object_in[instruction] = MIR_OBJECT_UNREACHED;
        mir.debug_object_out[instruction] = MIR_OBJECT_UNREACHED;
    }
    do {
        changed = 0;
        for (instruction = 0; instruction < mir.count; ++instruction) {
            int *input = &mir.debug_object_in[
                (size_t)instruction * mir.object_count];
            int *output = &mir.debug_object_out[
                (size_t)instruction * mir.object_count];
            int predecessor_count = 0;
            int predecessor_index;

            if (instruction == 0) {
                for (object = 0; object < mir.object_count; ++object)
                    next_state[object] = MIR_OBJECT_UNDEFINED;
            } else {
                for (object = 0; object < mir.object_count; ++object)
                    next_state[object] = MIR_OBJECT_UNREACHED;
                for (predecessor_index = predecessor_offsets[instruction];
                     predecessor_index < predecessor_offsets[instruction + 1];
                     ++predecessor_index) {
                    int predecessor = predecessors[predecessor_index];
                    int *predecessor_out = &mir.debug_object_out[
                        (size_t)predecessor * mir.object_count];
                    if (predecessor_count == 0) {
                        memcpy(next_state, predecessor_out,
                               (size_t)mir.object_count * sizeof(int));
                    } else {
                        for (object = 0; object < mir.object_count; ++object)
                            if (next_state[object] == MIR_OBJECT_UNREACHED)
                                next_state[object] = predecessor_out[object];
                            else if (predecessor_out[object] ==
                                     MIR_OBJECT_UNREACHED)
                                continue;
                            else if (next_state[object] !=
                                     predecessor_out[object])
                                next_state[object] = MIR_OBJECT_AMBIGUOUS;
                    }
                    ++predecessor_count;
                }
                if (predecessor_count == 0)
                    for (object = 0; object < mir.object_count; ++object)
                        next_state[object] = MIR_OBJECT_UNDEFINED;
            }
            if (memcmp(input, next_state,
                       (size_t)mir.object_count * sizeof(int)) != 0) {
                memcpy(input, next_state,
                       (size_t)mir.object_count * sizeof(int));
                changed = 1;
            }
            mir_object_transfer(&mir.insns[instruction], input, next_state);
            if (memcmp(output, next_state,
                       (size_t)mir.object_count * sizeof(int)) != 0) {
                memcpy(output, next_state,
                       (size_t)mir.object_count * sizeof(int));
                changed = 1;
            }
        }
    } while (changed);
    free(next_state);
    free(predecessors);
    free(predecessor_offsets);
    mir.debug_object_state_count = (int)state_count;
}

static int mir_debug_value_is_live(int value, int point)
{
    if (value < 0 || value >= mir.next_value || mir.live_in == NULL ||
        mir.live_out == NULL || mir.count <= 0)
        return 0;
    if (point >= mir.count)
        return MIR_LIVE_TEST(mir.live_out, mir.count - 1, value);
    if (point < 0)
        return 0;
    return MIR_LIVE_TEST(mir.live_in, point, value);
}

static void mir_debug_declared_name(int declaration, char *name,
                                    size_t name_size)
{
    const char *internal = mir.declared_names[declaration];
    const char *suffix = strchr(internal, '#');
    size_t length = suffix ? (size_t)(suffix - internal) : strlen(internal);

    if (mir.debug_decl_names[declaration] != NULL) {
        internal = mir.debug_decl_names[declaration];
        length = strlen(internal);
    }
    if (name_size == 0)
        return;
    if (length >= name_size)
        length = name_size - 1;
    memcpy(name, internal, length);
    name[length] = 0;
}

/* Every debug event re-emits a location for every declaration, so what does
 * not depend on the program point (the object lookup and the formatted
 * name) is resolved once per function instead of once per event. The frame
 * offset is not cached: candidates adjust it. */
static const struct MirDebugDecl *mir_debug_decl(int declaration)
{
    if (mir.debug_decls == NULL || mir.debug_decl_count != mir.declared_count) {
        int index;

        mir_release_debug_decls();
        mir.debug_decls = (struct MirDebugDecl *)calloc(
            (size_t)mir.declared_count + 1, sizeof(*mir.debug_decls));
        if (mir.debug_decls == NULL)
            fatal("out of memory resolving debug object locations");
        mir.debug_decl_count = mir.declared_count;
        for (index = 0; index < mir.declared_count; ++index) {
            struct MirDebugDecl *entry = &mir.debug_decls[index];
            char name[64];
            char prefix[192];

            entry->object = mir_find_object(mir.declared_names[index]);
            mir_debug_declared_name(index, name, sizeof(name));
            if (!name[0] || name[0] == '#')
                continue;
            snprintf(prefix, sizeof(prefix), ";@dcc-loc \"%s\" \"%s\" ",
                     mir.debug_assembly_name, name);
            entry->prefix = (char *)malloc(strlen(prefix) + 1);
            if (entry->prefix == NULL)
                fatal("out of memory resolving debug object locations");
            strcpy(entry->prefix, prefix);
        }
    }
    return &mir.debug_decls[declaration];
}

static void mir_debug_emit_location(MirStream *out, int declaration,
                                    const char *kind, long detail)
{
    const char *prefix = mir_debug_decl(declaration)->prefix;

    if (prefix == NULL)
        return;
    mir_stream_puts(prefix, out);
    mir_stream_printf(out, "%d ", mir.declared_offsets[declaration]);
    mir_stream_puts(kind, out);
    if (detail == 0)
        mir_stream_puts(" 0\n", out);
    else
        mir_stream_printf(out, " %ld\n", detail);
}

void mir_emit_debug_locations(MirStream *out, int point, int allow_registers)
{
    int declaration;

    if (!opt_debug_lines || out == NULL)
        return;
    for (declaration = 0; declaration < mir.declared_count; ++declaration) {
        const struct MirInsn *definition;
        const struct MirRegionalSegment *segment = NULL;
        int object;
        int value;
        int color;
        int offset;
        int stable_frame;
        int state_index;

        if (mir.declared_storage[declaration] != SC_LOCAL &&
            mir.declared_storage[declaration] != SC_PARAM)
            continue;
        if (mir.declared_is_const[declaration]) {
            mir_debug_emit_location(out, declaration, "const",
                                    (long)mir.declared_const_values[declaration]);
            continue;
        }
        if (!allow_registers) {
            mir_debug_emit_location(out, declaration, "out", 0);
            continue;
        }
        object = mir_debug_decl(declaration)->object;
        stable_frame = object < 0 ||
            mir.declared_storage[declaration] == SC_PARAM ||
            mir.declared_is_array[declaration] ||
            mir.declared_is_vla[declaration] ||
            mir.declared_is_volatile[declaration] ||
            (object >= 0 && !mir.debug_object_fully_promoted[object]);
        if (stable_frame) {
            offset = mir.declared_offsets[declaration];
            if (mir.declared_storage[declaration] == SC_PARAM)
                offset += mir.debug_param_shift;
            if (mir.declared_storage[declaration] == SC_PARAM || offset >= 0 ||
                -offset <= mir_effective_local_bytes())
                mir_debug_emit_location(out, declaration, "frame", offset);
            else
                mir_debug_emit_location(out, declaration, "out", 0);
            continue;
        }
        if (object < 0 || mir.debug_object_in == NULL ||
            mir.debug_object_state_count == 0) {
            mir_debug_emit_location(out, declaration, "out", 0);
            continue;
        }
        if (point >= mir.count)
            state_index = (mir.count - 1) * mir.object_count + object;
        else if (point >= 0)
            state_index = point * mir.object_count + object;
        else
            state_index = -1;
        value = state_index >= 0 && state_index < mir.debug_object_state_count ?
            (point >= mir.count ? mir.debug_object_out[state_index] :
                                  mir.debug_object_in[state_index]) :
            MIR_OBJECT_UNDEFINED;
        definition = value >= 0 ? mir_definition(value) : NULL;
        if (definition != NULL &&
            (definition->opcode == MIR_CONST ||
             definition->opcode == MIR_FLOAT_CONST)) {
            mir_debug_emit_location(out, declaration, "const",
                                    definition->immediate);
            continue;
        }
        if (!allow_registers || value < 0 ||
            !mir_debug_value_is_live(value, point)) {
            mir_debug_emit_location(out, declaration, "out", 0);
            continue;
        }
        if (point >= 0 && point < mir.count)
            segment = mir_regional_segment_for(value, point);
        color = segment != NULL ? segment->color :
                mir.allocation_colors != NULL ? mir.allocation_colors[value] : -1;
        switch (color) {
        case MIR_COLOR_HL: mir_debug_emit_location(out, declaration, "hl", 0); continue;
        case MIR_COLOR_DE: mir_debug_emit_location(out, declaration, "de", 0); continue;
        case MIR_COLOR_BC: mir_debug_emit_location(out, declaration, "bc", 0); continue;
        case MIR_COLOR_IY: mir_debug_emit_location(out, declaration, "iy", 0); continue;
        case MIR_COLOR_HL_DE: mir_debug_emit_location(out, declaration, "hl_de", 0); continue;
        case MIR_COLOR_BC_IY: mir_debug_emit_location(out, declaration, "bc_iy", 0); continue;
        default: break;
        }
        if (mir_home_spill_offset(value, &offset))
            mir_debug_emit_location(out, declaration, "frame", offset);
        else
            mir_debug_emit_location(out, declaration, "out", 0);
    }
}

static int mir_user_label(const char *name)
{
    int i;

    if (name == NULL)
        return -1;
    for (i = 0; i < mir.user_label_count; ++i)
        if (strcmp(mir.user_label_names[i], name) == 0)
            return mir.user_label_ids[i];
    if (mir.user_label_count >= 256)
        return -1;
    i = mir.user_label_count++;
    mir_copy_name(mir.user_label_names[i], name);
    mir.user_label_ids[i] = mir_new_label();
    return mir.user_label_ids[i];
}

static int mir_object_eligible(const struct Sym *sym)
{
    const char *separator;
    if (sym == NULL || opt_debug)
        return 0;
    /* A bind-overlay view carries the type but no frame slot (offset 0). */
    if (sym->is_view)
        return 0;
    if (sym->storage != SC_LOCAL && sym->storage != SC_PARAM)
        return 0;
    if (strncmp(sym->name, "#clit", 5) == 0)
        return 0;
    if (strncmp(sym->name, "#itmp", 5) == 0)
        return 0;
    if (sym->is_volatile || sym->is_array || sym->is_vla ||
        sym->is_const_value)
        return 0;
    if (type_is_struct_object(sym->type))
        return 0;
    if (type_ptr_depth(sym->type) > 0 && sym->storage != SC_PARAM)
        return 0;
    /* Item T35 (mir-text-size-plan.md): this used to reject anything
     * over 2 bytes, dating to the original mem2reg/object-promotion
     * commit (0771448) which scoped itself to "1/2-byte locals and
     * parameters" as a first milestone. mir_param_value_is_direct and
     * mir_emit_virtual_load_wide (dcc_mir_spilled_cfg.c) both already
     * contain fully-written support for a 4-byte ("wide": float/long)
     * object - they explicitly test `type_size(...) == 4` alongside
     * `== 2` - but could never actually reach that code, because no
     * wide local or parameter was ever admitted to mir.objects[] in
     * the first place. Pointers (type_size 2, but excluded above via
     * type_ptr_depth) and structs (excluded above via
     * type_is_struct_object) are unaffected by widening this to 4;
     * only TYPE_LONG/TYPE_FLOAT scalars newly qualify. */
    if (type_size(sym->type) < 1 || type_size(sym->type) > 4)
        return 0;
    /* MIR can prove scalar local/parameter address escapes precisely from its
     * own lowered MIR_ADDRESS instructions later, which avoids the legacy
     * lexer scan's broad false positives on the RHS of bitwise '&'
     * expressions (`tbits.ti16_bits`: `a & b` had marked `b` address-taken
     * and blocked object promotion entirely). Keep the lexical gate only for
     * pointer parameters, whose safety proof still depends on the separate
     * pointer-reference classifier below. */
    if (type_ptr_depth(sym->type) > 0) {
        if (local_name_address_taken_in_function(sym->name))
            return 0;
        separator = strchr(sym->name, '#');
        if (separator != NULL) {
            char source_name[64];
            size_t length = (size_t)(separator - sym->name);
            if (length >= sizeof(source_name))
                length = sizeof(source_name) - 1;
            memcpy(source_name, sym->name, length);
            source_name[length] = 0;
            if (local_name_address_taken_in_function(source_name))
                return 0;
        }
    }
    return 1;
}

#define MIR_POINTER_USE_DEREFERENCE 0x01U
#define MIR_POINTER_USE_INDEX 0x02U
#define MIR_POINTER_USE_MEMBER 0x04U
#define MIR_POINTER_USE_COMPARE 0x08U
#define MIR_POINTER_USE_RETURN 0x10U

static int mir_pointer_value_uses_are_eligible(int value,
                                                unsigned char *visiting,
                                                int *use_count,
                                                unsigned int *use_kinds,
                                                const char **reason)
{
    int instruction;

    if (value < 0 || value >= mir.next_value || visiting[value]) {
        *reason = "alias-cycle";
        return 0;
    }
    visiting[value] = 1;
    for (instruction = 0; instruction < mir.count; ++instruction) {
        const struct MirInsn *insn = &mir.insns[instruction];
        int uses_src1 = insn->src1 == value;
        int uses_src2 = insn->src2 == value;

        if (mir_call_uses_value(insn, value)) {
            *reason = "call-argument";
            visiting[value] = 0;
            return 0;
        }
        if (!uses_src1 && !uses_src2)
            continue;
        ++*use_count;
        if (insn->opcode == MIR_ARG && uses_src1) {
            *reason = "call-argument";
            visiting[value] = 0;
            return 0;
        }
        if (insn->opcode == MIR_UNARY && uses_src1 &&
            insn->immediate == 0 && insn->dst >= 0 &&
            type_ptr_depth(insn->type) > 0) {
            if (!mir_pointer_value_uses_are_eligible(
                    insn->dst, visiting, use_count, use_kinds, reason)) {
                visiting[value] = 0;
                return 0;
            }
            continue;
        }
        if ((insn->opcode == MIR_LOAD_INDIRECT ||
             insn->opcode == MIR_INDEX_LOAD) && uses_src1) {
            *use_kinds |= MIR_POINTER_USE_DEREFERENCE;
            continue;
        }
        if (insn->opcode == MIR_INDEX_ADDRESS && uses_src1) {
            *use_kinds |= MIR_POINTER_USE_INDEX;
            continue;
        }
        if (insn->opcode == MIR_MEMBER_ADDRESS && uses_src1) {
            *use_kinds |= MIR_POINTER_USE_MEMBER;
            continue;
        }
        if (insn->opcode == MIR_STORE_INDIRECT && uses_src1) {
            *use_kinds |= MIR_POINTER_USE_DEREFERENCE;
            continue;
        }
        if (insn->opcode == MIR_BINARY &&
            (insn->immediate == TOK_EQ || insn->immediate == TOK_NE ||
             insn->immediate == '<' || insn->immediate == '>' ||
             insn->immediate == TOK_LE || insn->immediate == TOK_GE)) {
            *use_kinds |= MIR_POINTER_USE_COMPARE;
            continue;
        }
        if (insn->opcode == MIR_BRANCH_FALSE && uses_src1) {
            *use_kinds |= MIR_POINTER_USE_COMPARE;
            continue;
        }
        if (insn->opcode == MIR_RETURN && uses_src1) {
            *use_kinds |= MIR_POINTER_USE_RETURN;
            continue;
        }
        if (insn->opcode == MIR_UNARY && uses_src1 &&
            insn->immediate == '!') {
            *use_kinds |= MIR_POINTER_USE_COMPARE;
            continue;
        }
        *reason = mir_opcode_name(insn->opcode);
        visiting[value] = 0;
        return 0;
    }
    visiting[value] = 0;
    return 1;
}

static int mir_pointer_parameter_address_taken(const char *name)
{
    int instruction;

    for (instruction = 0; instruction < mir.count; ++instruction) {
        const struct MirInsn *insn = &mir.insns[instruction];

        if (insn->opcode == MIR_ADDRESS && strcmp(insn->name, name) == 0)
            return 1;
    }
    return 0;
}

static int mir_pointer_parameter_references_eligible(
    const char *name, int *use_count, unsigned int *use_kinds,
    const char **reason)
{
    unsigned char *visiting;
    int instruction;
    int found_definition = 0;

    *use_count = 0;
    *use_kinds = 0;
    *reason = "no-use";
    if (mir_pointer_parameter_address_taken(name)) {
        *reason = "address-of";
        return 0;
    }
    for (instruction = 0; instruction < mir.count; ++instruction) {
        const struct MirInsn *insn = &mir.insns[instruction];
        if (insn->opcode == MIR_STORE && strcmp(insn->name, name) == 0) {
            *reason = "written";
            return 0;
        }
    }
    visiting = (unsigned char *)calloc((size_t)mir.next_value, 1);
    if (mir.next_value > 0 && visiting == NULL)
        fatal("out of memory classifying MIR pointer parameter uses");
    for (instruction = 0; instruction < mir.count; ++instruction) {
        const struct MirInsn *insn = &mir.insns[instruction];
        if ((insn->opcode != MIR_PARAM && insn->opcode != MIR_LOAD) ||
            insn->dst < 0 || strcmp(insn->name, name) != 0)
            continue;
        found_definition = 1;
        if (!mir_pointer_value_uses_are_eligible(
                insn->dst, visiting, use_count, use_kinds, reason)) {
            free(visiting);
            return 0;
        }
    }
    free(visiting);
    if (!found_definition || *use_count == 0)
        return 0;
    *reason = "eligible";
    return 1;
}

static void mir_report_pointer_parameter_eligibility(void)
{
    int instruction;

    if (getenv("DCC_MIR_POINTER_PARAM_REPORT") == NULL)
        return;
    for (instruction = 0; instruction < mir.count; ++instruction) {
        const struct MirInsn *insn = &mir.insns[instruction];
        const char *reason;
        int uses;
        unsigned int use_kinds;
        int eligible;

        if (insn->opcode != MIR_PARAM || insn->dst < 0 ||
            type_ptr_depth(insn->type) == 0)
            continue;
        eligible = mir_pointer_parameter_references_eligible(
            insn->name, &uses, &use_kinds, &reason);
        fprintf(stderr,
                "; MIR pointer-param function=%s name=%s eligible=%d "
                "uses=%d kinds=%u reason=%s\n",
                mir.name, insn->name, eligible, uses, use_kinds, reason);
    }
}

static void mir_filter_pointer_parameter_objects(void)
{
    int eligible_parameter_count = 0;
    int object;

    for (object = 0; object < mir.count; ++object) {
        const struct MirInsn *insn = &mir.insns[object];
        const char *reason;
        int uses;
        unsigned int use_kinds;

        if (insn->opcode == MIR_PARAM && insn->dst >= 0 &&
            type_ptr_depth(insn->type) > 0 &&
            mir_pointer_parameter_references_eligible(
                insn->name, &uses, &use_kinds, &reason))
            ++eligible_parameter_count;
    }

    for (object = mir.object_count - 1; object >= 0; --object) {
        struct MirObject *candidate = &mir.objects[object];
        const char *reason;
        int instruction;
        int uses;
        unsigned int use_kinds;
        int eligible;

        if (candidate->storage != SC_PARAM ||
            type_ptr_depth(candidate->type) == 0)
            continue;
        eligible = mir_pointer_parameter_references_eligible(
            candidate->name, &uses, &use_kinds, &reason);
        if (eligible &&
            (uses > 1 || eligible_parameter_count > 1 ||
             (use_kinds &
              (MIR_POINTER_USE_INDEX | MIR_POINTER_USE_MEMBER)) != 0))
            continue;
        for (instruction = 0; instruction < mir.count; ++instruction) {
            if (mir.insns[instruction].object == object) {
                /* Deferred loop-header merges have already been resolved.
                 * Preserve the named load when this object is filtered. */
                if (mir.insns[instruction].opcode == MIR_OBJECT_MERGE)
                    mir.insns[instruction].opcode = MIR_LOAD;
                mir.insns[instruction].object = -1;
            } else if (mir.insns[instruction].object > object) {
                --mir.insns[instruction].object;
            }
        }
        if (object + 1 < mir.object_count)
            memmove(&mir.objects[object], &mir.objects[object + 1],
                    (size_t)(mir.object_count - object - 1) *
                        sizeof(mir.objects[0]));
        --mir.object_count;
    }
}

static int mir_scalar_object_has_address_escape(int object)
{
    int instruction;

    if (object < 0 || object >= mir.object_count)
        return 0;
    for (instruction = 0; instruction < mir.count; ++instruction)
        if (mir.insns[instruction].opcode == MIR_ADDRESS &&
            mir.insns[instruction].object == object)
            return 1;
    return 0;
}

/* Scalar MIR objects can use a stricter address-taken proof than the legacy
 * lexer pre-scan: after lowering, only a real MIR_ADDRESS of the object's own
 * storage can make it aliasable. This keeps true `&name` escapes rejected
 * while admitting ordinary bitwise uses such as `a & b`, whose token stream
 * the shared pre-scan intentionally over-approximates. */
static void mir_filter_address_taken_scalar_objects(void)
{
    int object;

    for (object = mir.object_count - 1; object >= 0; --object) {
        struct MirObject *candidate = &mir.objects[object];
        int instruction;

        if ((candidate->storage != SC_LOCAL && candidate->storage != SC_PARAM) ||
            type_ptr_depth(candidate->type) != 0 ||
            type_is_struct_object(candidate->type) ||
            type_size(candidate->type) < 1 ||
            type_size(candidate->type) > 4 ||
            !mir_scalar_object_has_address_escape(object))
            continue;
        for (instruction = 0; instruction < mir.count; ++instruction) {
            if (mir.insns[instruction].object == object) {
                if (mir.insns[instruction].opcode == MIR_OBJECT_MERGE)
                    mir.insns[instruction].opcode = MIR_LOAD;
                mir.insns[instruction].object = -1;
            } else if (mir.insns[instruction].object > object) {
                --mir.insns[instruction].object;
            }
        }
        if (object + 1 < mir.object_count)
            memmove(&mir.objects[object], &mir.objects[object + 1],
                    (size_t)(mir.object_count - object - 1) *
                        sizeof(mir.objects[0]));
        --mir.object_count;
    }
}

/* A block-local object stays with the variable it was found for while that
 * variable is in scope: block-scoped names are matched across objects (a
 * support probe numbers blocks apart from lowering), and an inner `t` must
 * not take the object of an enclosing `t` of the same type. */
static int mir_object_bound_elsewhere(int object, const char *name)
{
    const char *bound = mir.objects[object].bound_name;

    return bound[0] != 0 && strcmp(bound, name) != 0 &&
           find_local(bound) != NULL;
}

static void mir_bind_block_object(int object, const char *name)
{
    int binding;

    if (scan_mode || strstr(name, "#b") == NULL)
        return;
    mir_copy_name(mir.objects[object].bound_name, name);
    for (binding = 0; binding < mir.block_binding_count; ++binding)
        if (strcmp(mir.block_binding_names[binding], name) == 0) {
            mir.block_binding_objects[binding] = object;
            return;
        }
    mir_reserve_block_binding(mir.block_binding_count);
    mir_copy_name(mir.block_binding_names[mir.block_binding_count], name);
    mir.block_binding_objects[mir.block_binding_count++] = object;
}

/* A function-body local renamed by enter_block_decl_rename is name#b0#<n>; the
 * body is lexical block 0. The stem match below exists for nested blocks whose
 * probe numbering drifts, and a body-level local has no declaration span to
 * keep it apart from a same-named nested local, so it matches only exactly. */
static int mir_is_body_block_name(const char *name)
{
    const char *suffix = strstr(name, "#b");

    return suffix != NULL && suffix[2] == '0' && suffix[3] == '#';
}

static int mir_find_object(const char *name)
{
    const char *suffix;
    int declared_type = 0;
    int declared_storage = 0;
    size_t source_length;
    int declaration;
    int object;

    suffix = strstr(name, "#b");
    if (suffix == NULL) {
        for (object = 0; object < mir.object_count; ++object)
            if (strcmp(mir.objects[object].name, name) == 0)
                return object;
        return -1;
    }
    for (declaration = mir.declared_count - 1; declaration >= 0;
         --declaration)
        if (strcmp(mir.declared_names[declaration], name) == 0) {
            declared_type = mir.declared_types[declaration];
            declared_storage = mir.declared_storage[declaration];
            break;
        }
    /* Arrays and variable-length arrays are never objects. Without this, the
     * stem match below hands one the object of a later same-named scalar. */
    if (declaration >= 0 &&
        (mir.declared_is_vla[declaration] || mir.declared_is_array[declaration]))
        return -1;
    /* The object lowering bound to this variable, even once its scope has
     * closed and a later block's variable has taken the object over. */
    for (object = 0; object < mir.block_binding_count; ++object)
        if (strcmp(mir.block_binding_names[object], name) == 0)
            return mir.block_binding_objects[object];
    /* The support gate numbers blocks apart from lowering, so a probe of
     * another block may have left an object under this very name: in a
     * switch, case 1's `c#b3#0` can be the default case's `int c`.  Take
     * a same-named object only if it has the declared type. */
    for (object = 0; object < mir.object_count; ++object)
        if (strcmp(mir.objects[object].name, name) == 0 &&
            !mir_object_bound_elsewhere(object, name) &&
            (declaration < 0 ||
             (mir.objects[object].type == declared_type &&
              mir.objects[object].storage == declared_storage)))
            return object;
    if (declaration < 0 || mir_is_body_block_name(name))
        return -1;
    source_length = (size_t)(suffix - name);
    for (object = 0; object < mir.object_count; ++object) {
        const char *candidate_suffix = strstr(mir.objects[object].name, "#b");
        if (candidate_suffix != NULL &&
            !mir_is_body_block_name(mir.objects[object].name) &&
            (size_t)(candidate_suffix - mir.objects[object].name) == source_length &&
            strncmp(mir.objects[object].name, name, source_length) == 0 &&
            mir.objects[object].type == declared_type &&
            mir.objects[object].storage == declared_storage &&
            find_local(mir.objects[object].name) == NULL &&
            !mir_object_bound_elsewhere(object, name)) {
            return object;
        }
    }
    return -1;
}

/* A probe object can be reused by disjoint declarations, but not by
 * declarations with overlapping lexical lifetimes. */
static int mir_find_replayed_object(const char *name)
{
    int object = mir_find_object(name);
    int declaration = -1;
    int binding;
    int i;

    if (object < 0 || mir.objects[object].bound_name[0] == 0 ||
        strcmp(mir.objects[object].bound_name, name) == 0)
        return object;
    for (binding = 0; binding < mir.block_binding_count; ++binding)
        if (strcmp(mir.block_binding_names[binding], name) == 0)
            return object;
    for (i = 0; i < mir.alias_count; ++i)
        if (strcmp(mir.alias_internal_names[i], name) == 0) {
            declaration = mir.alias_declaration_indices[i];
            break;
        }
    if (declaration < 0 || mir.declaration_scope_ends[declaration] < 0)
        return object;
    for (i = 0; i < mir.alias_count; ++i) {
        int other = mir.alias_declaration_indices[i];

        if (other < 0 || mir.declaration_scope_ends[other] < 0 ||
            mir.declaration_placeholders[other] >= mir.declaration_scope_ends[declaration] ||
            mir.declaration_placeholders[declaration] >= mir.declaration_scope_ends[other])
            continue;
        for (binding = 0; binding < mir.block_binding_count; ++binding)
            if (mir.block_binding_objects[binding] == object &&
                strcmp(mir.block_binding_names[binding], mir.alias_internal_names[i]) == 0)
                return -1;
    }
    return object;
}

static int mir_get_object(const struct Sym *sym, const char *name)
{
    struct MirObject *object;
    int index;

    if (sym != NULL && sym->is_register && !sym->is_view)
        mir.has_declared_register_object = 1;
    if (!mir_object_eligible(sym))
        return -1;
    index = mir_find_object(name);
    if (index < 0 && sym != NULL) {
        const char *suffix = strstr(name, "#b");
        int candidate;

        if (suffix != NULL && !mir_is_body_block_name(name)) {
            size_t source_length = (size_t)(suffix - name);
            for (candidate = 0;
                 candidate < mir.object_count;
                 ++candidate) {
                const char *candidate_suffix = strstr(mir.objects[candidate].name, "#b");
                if (candidate_suffix != NULL &&
                    !mir_is_body_block_name(mir.objects[candidate].name) &&
                    (size_t)(candidate_suffix - mir.objects[candidate].name) == source_length &&
                    strncmp(mir.objects[candidate].name, name, source_length) == 0 &&
                    mir.objects[candidate].type == sym->type &&
                    mir.objects[candidate].storage == sym->storage &&
                    find_local(mir.objects[candidate].name) == NULL &&
                    !mir_object_bound_elsewhere(candidate, name)) {
                    index = candidate;
                    break;
                }
            }
        }
    }
    if (index >= 0) {
        /* #itmpN inline-call-argument slots (dcc_ast_capture.c's
         * prepare_inline_arg_temps) are a fixed pool of names reused, with a
         * fresh type/offset stamped per call, across every unrelated
         * static-inline call site in the function. A real C identifier's
         * mir.objects[] entry is created once and correctly kept fixed for
         * its whole lifetime, but for these compiler-synthetic slots that
         * would leave every later call site sharing the *first* caller's
         * type - found via tests/a1.c's get_word_pagewrap(): a later
         * unrelated call reusing the same slot with a narrower (uint8_t)
         * parameter left mir_scalar_memory_location() reporting the earlier
         * uint16_t argument's own load/store as 1 byte wide, silently
         * dropping its high byte. */
        if (sym != NULL && mir_declared_type_is_unstable(name)) {
            mir.objects[index].type = sym->type;
            mir.objects[index].storage = sym->storage;
            mir.objects[index].offset = sym->offset;
        }
        mir_bind_block_object(index, name);
        return index;
    }
    if (mir.object_count >= (int)(sizeof(mir.objects) / sizeof(mir.objects[0])))
        return -1;
    index = mir.object_count++;
    object = &mir.objects[index];
    memset(object, 0, sizeof(*object));
    mir_copy_name(object->name, name);
    object->storage = sym->storage;
    object->type = sym->type;
    object->offset = sym->offset;
    object->entry_value = -1;
    object->is_register = sym->is_register;
    mir_bind_block_object(index, name);
    return index;
}

static void mir_emit_label(int label)
{
    struct MirInsn *insn = mir_emit(MIR_LABEL);
    if (insn != NULL)
        insn->label = label;
}

static void mir_emit_jump(int label)
{
    struct MirInsn *insn = mir_emit(MIR_JUMP);
    if (insn != NULL)
        insn->label = label;
}

/* The family of a hiding declaration for the OM counters. */
static const char *om_kind_name(int kind, int for_init)
{
    if (for_init)
        return "for_init";
    switch (kind) {
    case AST_BIND_CENSUS_POINTER: return "pointer";
    case AST_BIND_CENSUS_ARRAY: return "array";
    case AST_BIND_CENSUS_VLA: return "vla";
    case AST_BIND_CENSUS_VOLATILE: return "volatile";
    case AST_BIND_CENSUS_CONST: return "const";
    case AST_BIND_CENSUS_FLOAT: return "float";
    case AST_BIND_CENSUS_STRUCT: return "struct";
    case AST_BIND_CENSUS_VSTRUCT: return "vstruct";
    case AST_BIND_CENSUS_STATIC:
    case AST_BIND_CENSUS_STATIC_AGG:
    case AST_BIND_CENSUS_STATIC_VOL: return "static";
    default: return "slice";
    }
}

/* The innermost open declaration that hides the object spelled `name` at a
 * loop header: the newest declaration whose block (or for statement) has not
 * ended and whose bound records declare an object of that spelling. Returns
 * its declaration id, 0 when none hides it or when an open span the bind gave
 * up on declares the spelling (OM.id_unbound; the merge keeps the name), -1
 * when the hider carries no identity. A declaration is read only while its
 * scope is open (closed scopes are skipped first), so declaration_nodes[d] is
 * a node of the function being lowered and cannot be stale. */
static int om_hider_id(const char *name, int *kind, int *for_init)
{
    int d;

    for (d = mir.declaration_count - 1; d >= 0; --d) {
        const struct AstBoundDecl *head;
        int id;

        if (mir.declaration_scope_ends[d] >= 0 ||
            mir.declaration_scope_labels[d] >= 0)
            continue;
        head = mir.declaration_bound[d];
        if (head == NULL) {
            if (ast_decl_unbound_may_declare(mir.declaration_nodes[d], name)) {
                bind_stat("OM.id_unbound");
                return 0;
            }
            continue;
        }
        id = ast_bound_hider(head, name, kind, for_init);
        if (id != 0)
            return id;
    }
    return 0;
}

static void mir_emit_object_merges(void)
{
    int object;

    for (object = 0; object < mir.object_count; ++object) {
        struct MirInsn *merge = mir_emit(MIR_OBJECT_MERGE);
        merge->dst = mir_new_value();
        merge->type = mir.objects[object].type;
        merge->object = object;
        mir_copy_name(merge->name, mir.objects[object].name);
        {
            int kind = 0, for_init = 0;
            int hider = om_hider_id(mir.objects[object].name, &kind, &for_init);

            if (bind_stats_enabled()) {
                bind_stat("OM.merge");
                if (hider < 0) {
                    bind_stat("OM.hider_ineligible");
                    bind_stat_join("OM.hider_ineligible", om_kind_name(kind, for_init), NULL);
                }
            }
            /* A block alias `name#b<id>#<n>` is cut to 63 characters; with a
             * name longer than 61 it loses `#b` and M1 treats it as a for-init
             * alias with a cut range, which the identity does not model. */
            if (hider > 0 && !for_init && strlen(mir.objects[object].name) > 61) {
                bind_stat("OM.long_name_skipped");
                hider = 0;
            }
            if (hider > 0)
                snprintf(merge->name, sizeof(merge->name), "#d%d", hider);
        }
    }
}

static int mir_lower_expr(const struct AstNode *node);
static void mir_lower_stmt(const struct AstNode *node);
static int mir_lvalue_type(const struct AstNode *node);
static int mir_lower_conversion(int value, int target_type);
static int mir_expr_ast_is_complete(const struct AstNode *node);
static int mir_lower_aggregate_call_address(const struct AstNode *call,
                                            const struct Sym *temporary);
static int mir_lower_struct_value_address(const struct AstNode *node);
static const struct AstNode *mir_call_callee_base(const struct AstNode *callee);
static void mir_emit_ident_store(const struct AstNode *ident, int value);
static int mir_try_lower_inline_call_expr(const struct AstNode *call,
                                          struct Sym *fn_sym,
                                          int *out_value);
static int mir_try_lower_inline_call_stmt(const struct AstNode *call);


/* The type the declaration of an identifier gives its object; 0 when the
 * identifier is not bound yet. */
static int mir_ident_declared_type(const struct AstNode *ident, const struct Sym *symbol)
{
    const struct AstBoundDecl *bound = ast_bind_decl(ident->decl_id);

    if (bound != NULL)
        return bound->view.type;
    return symbol != NULL ? symbol->type : 0;
}

static const char *mir_ident_name(const struct AstNode *node)
{
    const char *name;

    if (node == NULL || node->sval == NULL)
        return node != NULL && node->sym != NULL ? node->sym->name : "?";
    if (node->sym != NULL && strchr(node->sym->name, '#') != NULL)
        return node->sym->name;
    name = resolve_local_rename(node->sval);
    /* A pending inner declaration must be rebound by its source spelling,
     * not the internal name of the outer static or for-init it hides. */
    if (node->hidden_sym != NULL && name != node->sval &&
        find_sym(name) == node->hidden_sym) {
        bind_stat("A1.mir_ident_name_hidden");
        return node->sval;
    }
    return name;
}

/* The name an instruction carries for the identifier: the identity
 * placeholder `#d<id>` of a nested-block local the bind pass resolved, which
 * the identity pass of mir_resolve_deferred_metadata replaces by the
 * published internal name, else the spelling `name` the caller derived with
 * mir_ident_name. */
static void mir_copy_ident_name(char *dst, const struct AstNode *node,
                                const char *name)
{
    char placeholder[24];

    if (node != NULL && node->decl_id != 0) {
        snprintf(placeholder, sizeof(placeholder), "#d%d", node->decl_id);
        mir_copy_name(dst, placeholder);
    } else
        mir_copy_name(dst, name);
}

/* DCC_BIND_STATS only: the values of the VLA_SIZE insns whose name was copied
 * from a symbol (the whole-VLA and indexed-root branches of sizeof) rather
 * than from an identifier, so M1 hits on them can be told from stamped ones
 * without a field on the instruction. */
static int *mir_symname_sizes;
static int mir_symname_size_count;
static int mir_symname_size_capacity;

static void mir_symname_sizes_reset(void)
{
    mir_symname_size_count = 0;
}

static void mir_symname_size_note(int value, const char *key)
{
    if (!bind_stats_enabled())
        return;
    bind_stat(key);
    if (mir_symname_size_count == mir_symname_size_capacity) {
        int capacity = mir_symname_size_capacity > 0
            ? mir_symname_size_capacity * 2 : 64;
        int *grown = (int *)realloc((void *)mir_symname_sizes,
                                    (size_t)capacity * sizeof(*grown));

        if (grown == NULL)
            fatal("out of memory counting symbol-named sizeof insns");
        mir_symname_sizes = grown;
        mir_symname_size_capacity = capacity;
    }
    mir_symname_sizes[mir_symname_size_count++] = value;
}

static int mir_symname_size_noted(int value)
{
    int i;

    for (i = 0; i < mir_symname_size_count; ++i)
        if (mir_symname_sizes[i] == value)
            return 1;
    return 0;
}

/* An identifier's symbol, through accessors with different contracts.
 *
 * A bind-overlay view (is_view) carries a block-local's type and shape but
 * has no frame slot, offset or replay state, and is bound before the
 * block's declaration span is replayed.
 * MIR_IDENT_OBJECT answers "which object" (frame slot, store, replay
 * state, register-address and va checks): it declines views, so a
 * block-local that is not live yet answers NULL and the name keys the
 * object, as before the identifier flip.
 * MIR_IDENT_METADATA answers "what type and shape" (index and array roots,
 * call arguments, deref and address-of fix-ups, the load's own type): it also
 * returns the view, so a use of an unreplayed block-local is typed from its
 * own declaration. A one-byte view behind a hidden outer symbol is the
 * exception: that use keeps the deferred type the declaration's replay
 * repairs, which a view typed ahead of the replay mis-sizes.
 * MIR_IDENT_INCDEC is the type ++/-- applies: the same, except a one-byte
 * view is used only for a for-loop step, so a byte ++/-- elsewhere stays
 * deferred and its narrowing is fixed up at the replay. */
enum { MIR_IDENT_OBJECT, MIR_IDENT_METADATA, MIR_IDENT_INCDEC };

/* Nonzero while the step expression of a for statement is lowered. */
static int mir_for_step_depth;

static int mir_view_usable(const struct Sym *view, int mode, int hidden)
{
    if (!view->is_view)
        return 1;
    if (mode == MIR_IDENT_OBJECT)
        return 0;
    if (type_size(view->type) != 1)
        return 1;
    return !hidden && (mode == MIR_IDENT_METADATA || mir_for_step_depth > 0);
}

static struct Sym *mir_ident_resolve(const struct AstNode *node, int mode)
{
    const char *name;
    struct Sym *symbol;

    if (node == NULL)
        return NULL;
    if (node->bound_global)
        return node->sym;
    if (mode != MIR_IDENT_OBJECT && node->decl_id != 0)
        return ast_ident_symbol(node);
    name = mir_ident_name(node);
    symbol = find_sym(name);
    if (node->hidden_sym != NULL && symbol == node->hidden_sym) {
        /* The pending declaration hides the outer symbol find_sym still
         * answers: only the symbol the build bound to the identifier itself
         * stands for the local. */
        if (node->sym != NULL && mir_view_usable(node->sym, mode, 1) &&
            strcmp(node->sym->name, name) == 0)
            return node->sym;
        bind_stat("A1.mir_ident_symbol_hidden");
        return NULL;
    }
    if (symbol != NULL)
        return symbol;
    if (node->sym != NULL && mir_view_usable(node->sym, mode, 0) &&
        strcmp(node->sym->name, name) == 0)
        return node->sym;
    return NULL;
}

static struct Sym *mir_ident_symbol(const struct AstNode *node)
{
    return mir_ident_resolve(node, MIR_IDENT_OBJECT);
}

static struct Sym *mir_ident_metadata_symbol(const struct AstNode *node)
{
    return mir_ident_resolve(node, MIR_IDENT_METADATA);
}

/* True when the operand names a local whose nested-block declaration span
 * has not been replayed yet (no symbol at parse time and none in scope now),
 * so its type cannot be derived until the statement's metadata walk. */
static int mir_sizeof_operand_unreplayed(const struct AstNode *node)
{
    int i;
    if (node == NULL)
        return 0;
    if (node->kind == AST_IDENT)
        return node->sval != NULL && mir_ident_metadata_symbol(node) == NULL &&
               ast_ident_enum_index(node) < 0;
    if (node->kind == AST_SIZEOF_TYPE || node->kind == AST_CAST)
        return 0;
    if (node->kind == AST_CALL ||
        (node->kind >= AST_VA_START && node->kind <= AST_VA_COPY))
        return 0;
    if (mir_sizeof_operand_unreplayed(node->a) ||
        mir_sizeof_operand_unreplayed(node->b) ||
        mir_sizeof_operand_unreplayed(node->c) ||
        mir_sizeof_operand_unreplayed(node->d))
        return 1;
    for (i = 0; i < node->list_len; ++i)
        if (mir_sizeof_operand_unreplayed(node->list[i]))
            return 1;
    return 0;
}

static void mir_register_deferred_sizeof(struct MirInsn *insn,
                                         const struct AstNode *node)
{
    int i = mir.deferred_sizeof_count;
    if (i >= mir.deferred_sizeof_capacity) {
        int nodes_capacity = mir.deferred_sizeof_capacity;
        int values_capacity = mir.deferred_sizeof_capacity;

        mir.deferred_sizeof_nodes = (const struct AstNode **)mir_grow_table(
            (void *)mir.deferred_sizeof_nodes, &nodes_capacity, i,
            sizeof(*mir.deferred_sizeof_nodes), "pending sizeof");
        mir.deferred_sizeof_values = (int *)mir_grow_table(
            mir.deferred_sizeof_values, &values_capacity, i, sizeof(int),
            "pending sizeof");
        mir.deferred_sizeof_capacity = nodes_capacity;
    }
    mir.deferred_sizeof_nodes[i] = node;
    mir.deferred_sizeof_values[i] = 0;
    mir.deferred_sizeof_count = i + 1;
    insn->bit_shift = i + 1;
    bind_stat("M3.register");
}

void mir_resolve_deferred_sizeof(const struct AstNode *node)
{
    int i;
    if (!mir.active || node == NULL || node->kind != AST_SIZEOF_EXPR)
        return;
    for (i = 0; i < mir.deferred_sizeof_count; ++i)
        if (mir.deferred_sizeof_nodes[i] == node) {
            mir.deferred_sizeof_nodes[i] = NULL;
            mir.deferred_sizeof_values[i] =
                ast_sizeof_expr_value_replayed(node->a);
            bind_stat("M3.resolve");
            return;
        }
}

static int mir_deferred_sizeof_value(const struct MirInsn *insn)
{
    int i = insn->bit_shift - 1;
    if (i < 0 || i >= mir.deferred_sizeof_count)
        return 0;
    return mir.deferred_sizeof_values[i];
}

static int mir_inline_arg_reusable(const struct AstNode *node)
{
    if (node == NULL)
        return 0;
    return node->kind == AST_INT_LIT || node->kind == AST_STR_LIT ||
           node->kind == AST_SIZEOF_EXPR || node->kind == AST_SIZEOF_TYPE ||
           node->kind == AST_IDENT;
}

static int mir_inline_param_index_for_call(const struct Sym *fn,
                                           const char *name)
{
    int i;

    if (fn == NULL || name == NULL)
        return -1;
    for (i = 0; i < fn->proto_nargs && i < MAX_PROTO_PARAMS; ++i)
        if (!strcmp(fn->inline_param_names[i], name))
            return i;
    return -1;
}

static void mir_inline_temp_name_for_call(char *dst, int dstsz, int index)
{
    sprintf(dst, "#itmp%d", index);
    (void)dstsz;
}

int mir_inline_temp_slot(const char *name)
{
    const char *digit;
    int slot;

    if (name == NULL || strncmp(name, "#itmp", 5) != 0)
        return -1;
    digit = name + 5;
    if (*digit < '0' || *digit > '9')
        return -1;
    slot = 0;
    do {
        slot = slot * 10 + (*digit - '0');
        ++digit;
    } while (*digit >= '0' && *digit <= '9');
    return *digit == 0 && slot < MAX_PROTO_PARAMS ? slot : -1;
}

static int mir_current_inline_temp_id(const char *name)
{
    int slot = mir_inline_temp_slot(name);
    return slot >= 0 ? mir_inline_temp_ids[slot] : 0;
}

static const struct AstNode *mir_inline_substitution_body(const struct Sym *fn)
{
    if (fn == NULL)
        return NULL;
    if (fn->inline_return_expr != NULL)
        return fn->inline_return_expr;
    if (fn->inline_stmt_expr != NULL)
        return fn->inline_stmt_expr;
    return fn->inline_stmt_body;
}

static int mir_inline_arg_is_body_independent(const struct AstNode *node)
{
    struct Sym *symbol;
    int i;

    if (node == NULL)
        return 1;
    switch (node->kind) {
    case AST_INT_LIT:
    case AST_FLOAT_LIT:
    case AST_STR_LIT:
    case AST_SIZEOF_EXPR:
    case AST_SIZEOF_TYPE:
        return 1;
    case AST_IDENT:
        if (ast_ident_enum_index(node) >= 0)
            return 1;
        symbol = s3p1_reader_local(node, S3P6A_MIR);
        if (symbol == NULL)
            return ast_ident_is_function(node);
        return !symbol->is_static && !symbol->is_volatile &&
               (symbol->storage == SC_LOCAL || symbol->storage == SC_PARAM) &&
               local_name_address_taken_in_function(node->sval) == 0;
    case AST_UNARY:
        if (node->op == '*' || node->op == TOK_INC || node->op == TOK_DEC)
            return 0;
        break;
    case AST_BINARY:
    case AST_LOGAND:
    case AST_LOGOR:
    case AST_COMMA:
    case AST_COND:
    case AST_CAST:
        break;
    default:
        return 0;
    }
    if (!mir_inline_arg_is_body_independent(node->a) ||
        !mir_inline_arg_is_body_independent(node->b) ||
        !mir_inline_arg_is_body_independent(node->c) ||
        !mir_inline_arg_is_body_independent(node->d))
        return 0;
    for (i = 0; i < node->list_len; ++i)
        if (!mir_inline_arg_is_body_independent(node->list[i]))
            return 0;
    return 1;
}

static int mir_inline_arg_needs_temp(const struct AstNode *node, int use_count)
{
    if (!mir_inline_arg_is_body_independent(node))
        return 1;
    return use_count > 1 && !mir_inline_arg_reusable(node);
}

static int mir_inline_tree_contains_call(const struct AstNode *node)
{
    int i;

    if (node == NULL)
        return 0;
    if (node->kind == AST_CALL ||
        (node->kind >= AST_VA_START && node->kind <= AST_VA_COPY))
        return 1;
    if (mir_inline_tree_contains_call(node->a) ||
        mir_inline_tree_contains_call(node->b) ||
        mir_inline_tree_contains_call(node->c) ||
        mir_inline_tree_contains_call(node->d))
        return 1;
    for (i = 0; i < node->list_len; ++i)
        if (mir_inline_tree_contains_call(node->list[i]))
            return 1;
    return 0;
}

static struct AstNode *mir_clone_inline_expr(struct AstArena *arena,
                                             const struct Sym *fn,
                                             const struct AstNode *src,
                                             const struct AstNode *call,
                                             const char **temp_names)
{
    struct AstNode *dst;
    int i;

    if (src == NULL)
        return NULL;
    if (src->kind == AST_IDENT) {
        int is_local = mir_inline_local_src_name != NULL &&
                       !strcmp(src->sval, mir_inline_local_src_name);

        i = is_local ? -1 : mir_inline_param_index_for_call(fn, src->sval);
        s3p4_ident(1, fn, src, is_local ? 2 : i >= 0 && i < call->list_len ? 1 : 0, i,
                   g_mir_s3p4_in_init, mir_inline_expand_depth);
        if (is_local) {
            dst = ast_new(arena, AST_IDENT);
            dst->rec = AST_REC_CLONE;
            dst->type = src->type;
            dst->sval = ast_arena_strdup(arena, mir_inline_local_temp_name);
            dst->line = src->line;
            return dst;
        }
        if (i >= 0 && i < call->list_len && temp_names != NULL &&
            temp_names[i] != NULL) {
            dst = ast_new(arena, AST_IDENT);
            dst->rec = AST_REC_CLONE;
            dst->type = src->type;
            dst->sval = ast_arena_strdup(arena, temp_names[i]);
            dst->line = src->line;
            return dst;
        }
        if (i >= 0 && i < call->list_len)
            return (struct AstNode *)call->list[i];
    }

    dst = ast_new(arena, src->kind);
    if (src->kind == AST_IDENT)
        dst->rec = AST_REC_CLONE;
    dst->type = src->type;
    dst->pointee_volatile_mask = src->pointee_volatile_mask;
    dst->op = src->op;
    dst->ival = src->ival;
    dst->uval = src->uval;
    dst->str_index = src->str_index;
    dst->sym = src->sym;
    dst->bound_global = src->bound_global;
    if (fn->auto_inline_boolean && src->kind == AST_IDENT &&
        src->sval != NULL && !strcmp(src->sval, fn->inline_boolean_global) &&
        (find_local(src->sval) != NULL || local_name_declared_in_function(src->sval))) {
        /* The cloned expression belongs to the callee, even inside a caller
         * block that declares a local, enum constant, or typedef of this name. */
        dst->sym = find_global(fn->inline_boolean_global);
        dst->bound_global = 1;
    }
    if (src->sval == NULL)
        dst->sval = NULL;
    else if (src->kind == AST_STR_LIT)
        dst->sval = ast_arena_memdup(arena, src->sval, (int)src->uval);
    else
        dst->sval = ast_arena_strdup(arena, src->sval);
    /* A callee global, function or sizeof operand keeps the file-scope
     * symbol the callee was parsed with; a same-named caller local,
     * parameter or function pointer must not capture it, including a block
     * local the caller's replay has not declared yet. */
    if (!dst->bound_global && src->kind == AST_IDENT && src->sval != NULL &&
        src->sym != NULL && src->sym == find_global(src->sval) &&
        (mir_ident_symbol(dst) != src->sym ||
         local_name_declared_exact(src->sval)))
        dst->bound_global = 1;
    if (dst->bound_global) {
        char qualified[24];

        if (dst->sym != NULL &&
            global_bound_name(dst->sym, qualified, sizeof(qualified)))
            dst->sval = ast_arena_strdup(arena, qualified);
    }
    dst->operand_type = src->operand_type;
    dst->line = src->line;
    dst->file = src->file;
    dst->end_file = src->end_file;
    dst->end_line = src->end_line;

    dst->a = mir_clone_inline_expr(arena, fn, src->a, call, temp_names);
    dst->b = mir_clone_inline_expr(arena, fn, src->b, call, temp_names);
    dst->c = mir_clone_inline_expr(arena, fn, src->c, call, temp_names);
    dst->d = mir_clone_inline_expr(arena, fn, src->d, call, temp_names);
    for (i = 0; i < src->list_len; ++i)
        ast_list_push(arena, dst,
                      mir_clone_inline_expr(arena, fn, src->list[i], call,
                                            temp_names));
    return dst;
}

static void mir_emit_symbol_store(struct Sym *symbol, int value)
{
    struct AstNode ident;

    if (symbol == NULL)
        return;
    memset(&ident, 0, sizeof(ident));
    ident.kind = AST_IDENT;
    ident.type = symbol->type;
    ident.sym = symbol;
    ident.sval = symbol->name;
    mir_emit_ident_store(&ident, value);
}

static int mir_plan_inline_arg_temps(const struct AstNode *call,
                                     struct Sym *fn_sym,
                                     const char **temp_names,
                                     struct Sym **temp_symbols,
                                     int *temp_types,
                                     char temp_name_buf[MAX_PROTO_PARAMS][64],
                                     unsigned long *temp_mask)
{
    unsigned long unavailable;
    unsigned long current_mask;
    int i;

    if (call == NULL || fn_sym == NULL || temp_mask == NULL)
        return 0;
    unavailable = mir_inline_live_temp_mask;
    current_mask = 0;
    for (i = 0; i < call->list_len; ++i) {
        struct Sym *tmp;
        int want_type;
        int slot;

        temp_names[i] = NULL;
        temp_symbols[i] = NULL;
        temp_types[i] = 0;
        if (!mir_inline_arg_needs_temp(call->list[i],
                                       fn_sym->inline_param_use_count[i]))
            continue;
        if (ast_inline_calls_param(fn_sym, i))
            return 0;
        want_type = fn_sym->proto_types[i] ? fn_sym->proto_types[i] : TYPE_INT;
        if ((type_size(want_type) != 2 &&
             !(fn_sym->auto_inline_byte_predicate && type_size(want_type) == 1)) ||
            type_is_float(want_type) || type_is_long(want_type))
            return 0;
        slot = i;
        if ((unavailable & (1UL << slot)) != 0) {
            for (slot = 0; slot < MAX_PROTO_PARAMS; ++slot)
                if ((unavailable & (1UL << slot)) == 0)
                    break;
            if (slot >= MAX_PROTO_PARAMS)
                return 0;
        }
        unavailable |= 1UL << slot;
        current_mask |= 1UL << slot;
        mir_inline_temp_name_for_call(temp_name_buf[i], 64, slot);
        tmp = find_local(temp_name_buf[i]);
        if (tmp == NULL)
            return 0;
        temp_names[i] = temp_name_buf[i];
        temp_symbols[i] = tmp;
        temp_types[i] = want_type;
    }
    *temp_mask = current_mask;
    return 1;
}

static int mir_plan_inline_local_temp(struct Sym *fn_sym, unsigned long used_mask,
                                      struct Sym **temp_symbol,
                                      char temp_name_buf[64],
                                      unsigned long *temp_bit)
{
    int slot;
    struct Sym *tmp;

    if (temp_symbol == NULL || fn_sym == NULL || !fn_sym->has_inline_local)
        return 0;
    slot = fn_sym->proto_nargs;
    if ((used_mask & (1UL << slot)) != 0) {
        for (slot = 0; slot < MAX_PROTO_PARAMS; ++slot)
            if ((used_mask & (1UL << slot)) == 0)
                break;
        if (slot >= MAX_PROTO_PARAMS)
            return 0;
    }
    mir_inline_temp_name_for_call(temp_name_buf, 64, slot);
    tmp = find_local(temp_name_buf);
    if (tmp == NULL || type_size(fn_sym->inline_local_type) != 2)
        return 0;
    *temp_symbol = tmp;
    if (temp_bit != NULL)
        *temp_bit = 1UL << slot;
    return 1;
}

static void mir_emit_planned_inline_arg_temps(const struct AstNode *call,
                                              const struct Sym *fn_sym,
                                              struct Sym **temp_symbols,
                                              int *temp_types)
{
    int i;

    for (i = call->list_len - 1; i >= 0; --i) {
        int value;

        if (temp_symbols[i] == NULL)
            continue;
        temp_symbols[i]->type = temp_types[i];
        if (fn_sym->auto_inline_byte_predicate)
            mir_note_declared_symbol(temp_symbols[i]);
        value = mir_lower_expr(call->list[i]);
        value = mir_lower_conversion(value, temp_types[i]);
        mir_emit_symbol_store(temp_symbols[i], value);
    }
    (void)fn_sym;
}

static int mir_emit_inline_local_temp(struct Sym *fn_sym,
                                      const struct AstNode *call,
                                      const char **temp_names,
                                      struct Sym *tmp)
{
    struct AstNode *init_substituted;
    const char *saved_src_name;
    const char *saved_temp_name;
    int value;

    if (fn_sym == NULL || tmp == NULL || !fn_sym->has_inline_local)
        return 0;
    saved_src_name = mir_inline_local_src_name;
    saved_temp_name = mir_inline_local_temp_name;
    mir_inline_local_src_name = NULL;
    mir_inline_local_temp_name = NULL;
    g_mir_s3p4_in_init = 1;
    init_substituted = mir_clone_inline_expr(&g_ast_arena, fn_sym,
                                             fn_sym->inline_local_init,
                                             call, temp_names);
    g_mir_s3p4_in_init = 0;
    mir_inline_local_src_name = saved_src_name;
    mir_inline_local_temp_name = saved_temp_name;
    tmp->type = fn_sym->inline_local_type;
    ast_sizeof_demote_expr(init_substituted, tmp->type);
    value = mir_lower_expr(init_substituted);
    value = mir_lower_conversion(value, tmp->type);
    mir_emit_symbol_store(tmp, value);
    return 1;
}

static int mir_try_lower_inline_call_common(const struct AstNode *call,
                                            struct Sym *fn_sym,
                                            struct AstNode **out_expr,
                                            struct AstNode **out_stmt,
                                            struct MirInlineCallScope *scope_out)
{
    const struct AstNode *src_expr;
    const char *temp_names[MAX_PROTO_PARAMS];
    struct Sym *temp_symbols[MAX_PROTO_PARAMS];
    int temp_types[MAX_PROTO_PARAMS];
    char temp_name_buf[MAX_PROTO_PARAMS][64];
    char local_temp_name[64];
    struct Sym *local_temp_symbol;
    unsigned long local_temp_bit;
    unsigned long current_mask;
    unsigned long active_mask;
    const char *saved_local_src_name;
    const char *saved_local_temp_name;
    int slot;

    if (scope_out == NULL)
        return 0;
    if (out_expr != NULL)
        *out_expr = NULL;
    if (out_stmt != NULL)
        *out_stmt = NULL;
    if (opt_debug || fn_sym == NULL ||
        (!fn_sym->is_static && !fn_sym->auto_inline_boolean) ||
        (!fn_sym->is_inline && !fn_sym->auto_inline_byte &&
         !fn_sym->auto_inline_byte_predicate && !fn_sym->auto_inline_boolean) ||
        mir_inline_substitution_body(fn_sym) == NULL)
        return 0;
    if (fn_sym->auto_inline_boolean &&
        (call->list_len != 0 ||
         (strlen(fn_sym->inline_boolean_global) > 55 &&
          (find_local(fn_sym->inline_boolean_global) != NULL ||
           local_name_declared_in_function(fn_sym->inline_boolean_global)))))
        return 0;
    if (fn_sym->auto_inline_byte_predicate && !fn_sym->is_inline) {
        int argument;
        if (call->list_len != fn_sym->proto_nargs)
            return 0;
        for (argument = 0; argument < call->list_len; ++argument) {
            int argument_type = ast_expr_type_for_sizeof(call->list[argument]);
            int no_deref;
            if (type_ptr_depth(fn_sym->proto_types[argument]) != 0) {
                const struct AstNode *arg = call->list[argument];
                ast_pointer_expr_type(arg, &argument_type, &no_deref);
                /* An unreplayed nested declaration has no AST symbol yet.
                 * Its mandatory argument temp performs the same pointer
                 * conversion as an ordinary prototyped call. */
                if (arg->kind == AST_IDENT && mir_sizeof_operand_unreplayed(arg) &&
                    mir_inline_arg_needs_temp(arg, fn_sym->inline_param_use_count[argument]))
                    argument_type = fn_sym->proto_types[argument];
            } else if (fn_sym->proto_types[argument] == (TYPE_CHAR | TYPE_UNSIGNED) &&
                       call->list[argument]->kind == AST_INT_LIT &&
                       call->list[argument]->ival >= 0 && call->list[argument]->ival <= 255) {
                /* Promotion of an exactly representable byte literal has
                 * the same value before and after parameter conversion. */
                argument_type = fn_sym->proto_types[argument];
            }
            if (argument_type != fn_sym->proto_types[argument] ||
                ast_expr_has_side_effects(call->list[argument]))
                return 0;
        }
    }
    if (fn_sym->auto_inline_byte && !fn_sym->is_inline) {
        /* Byte-return callers already have compact leaf/call candidates. */
        if (type_size(mir.return_type) == 1)
            return 0;
        const struct AstNode *parent = mir_lowering_expr_parent;
        if (parent != NULL && parent->kind == AST_BINARY &&
            (parent->op == TOK_EQ || parent->op == TOK_NE || parent->op == '<' ||
             parent->op == '>' || parent->op == TOK_LE || parent->op == TOK_GE)) {
            const struct AstNode *other = parent->a == call ? parent->b : parent->a;
            /* Word comparisons can retain a compact call-result path while
             * inlining increases spill pressure. Byte consumers are the
             * profitable population this automatic (not explicit) hint admits. */
            if (other != NULL && type_size(ast_expr_type_for_sizeof(other)) > 1 &&
                ((parent->op!=TOK_EQ && parent->op!=TOK_NE) || other->kind!=AST_IDENT))
                return 0;
        }

        /* No implicit parameter conversion or duplicated volatile/side-effect
         * evaluation: unlike explicit inline, this optimization creates no
         * argument-temporary declarations during the parser's sizing pass. */
        int argument;
        if(call->list_len!=fn_sym->proto_nargs) return 0;
        for(argument=0;argument<call->list_len;++argument)
            if((call->list[argument]->kind!=AST_IDENT && call->list[argument]->kind!=AST_INT_LIT) ||
               ast_expr_type_for_sizeof(call->list[argument])!=fn_sym->proto_types[argument] ||
               !mir_inline_arg_is_body_independent(call->list[argument])) return 0;
    }
    if (mir_inline_expand_depth >= 8)
        return 0;
    if (call->list_len != fn_sym->proto_nargs || call->list_len > MAX_PROTO_PARAMS)
        return 0;
    if (!mir_plan_inline_arg_temps(call, fn_sym, temp_names, temp_symbols,
                                   temp_types, temp_name_buf, &current_mask))
        return 0;
    local_temp_symbol = NULL;
    local_temp_name[0] = 0;
    local_temp_bit = 0;
    if (fn_sym->has_inline_local &&
        !mir_plan_inline_local_temp(fn_sym,
                                    mir_inline_live_temp_mask | current_mask,
                                    &local_temp_symbol, local_temp_name,
                                    &local_temp_bit))
        return 0;

    scope_out->live_temp_mask = mir_inline_live_temp_mask;
    memcpy(scope_out->temp_ids, mir_inline_temp_ids,
           sizeof(scope_out->temp_ids));
    active_mask = current_mask | local_temp_bit;
    mir_inline_live_temp_mask |= active_mask;
    for (slot = 0; slot < MAX_PROTO_PARAMS; ++slot)
        if ((active_mask & (1UL << slot)) != 0)
            mir_inline_temp_ids[slot] = mir.next_inline_temp_id++;
    mir_emit_planned_inline_arg_temps(call, fn_sym, temp_symbols, temp_types);
    if (local_temp_symbol != NULL && !mir_emit_inline_local_temp(fn_sym, call,
                                                                 temp_names,
                                                                 local_temp_symbol)) {
        mir_inline_live_temp_mask = scope_out->live_temp_mask;
        memcpy(mir_inline_temp_ids, scope_out->temp_ids,
               sizeof(scope_out->temp_ids));
        return 0;
    }

    saved_local_src_name = mir_inline_local_src_name;
    saved_local_temp_name = mir_inline_local_temp_name;
    if (local_temp_symbol != NULL) {
        mir_inline_local_src_name = fn_sym->inline_local_name;
        mir_inline_local_temp_name = local_temp_name;
    } else {
        mir_inline_local_src_name = NULL;
        mir_inline_local_temp_name = NULL;
    }
    mir_inline_expand_depth++;
    src_expr = mir_inline_substitution_body(fn_sym);
    if (fn_sym->inline_stmt_body != NULL)
        *out_stmt = mir_clone_inline_expr(&g_ast_arena, fn_sym, src_expr, call,
                                          temp_names);
    else
        *out_expr = mir_clone_inline_expr(&g_ast_arena, fn_sym, src_expr, call,
                                          temp_names);
    mir_inline_local_src_name = saved_local_src_name;
    mir_inline_local_temp_name = saved_local_temp_name;
    return 1;
}

static void mir_end_inline_call_scope(const struct MirInlineCallScope *scope)
{
    mir_inline_expand_depth--;
    mir_inline_live_temp_mask = scope->live_temp_mask;
    memcpy(mir_inline_temp_ids, scope->temp_ids, sizeof(scope->temp_ids));
}

static int mir_try_lower_inline_call_expr(const struct AstNode *call,
                                          struct Sym *fn_sym,
                                          int *out_value)
{
    struct AstNode *expr;
    struct AstNode *stmt;
    struct MirInlineCallScope scope;

    if (out_value == NULL)
        return 0;
    if (!mir_expr_ast_is_complete(call))
        return 0;
    if (fn_sym != NULL &&
        (fn_sym->inline_stmt_expr != NULL || fn_sym->inline_stmt_body != NULL))
        return 0;
    expr = NULL;
    stmt = NULL;
    if (!mir_try_lower_inline_call_common(
            call, fn_sym, &expr, &stmt, &scope))
        return 0;
    if (expr == NULL || stmt != NULL) {
        mir_end_inline_call_scope(&scope);
        return 0;
    }
    /* The clone is fresh per call site: refine it for this site's context. */
    ast_sizeof_demote_expr(expr, fn_sym != NULL ? fn_sym->type : TYPE_INT);
    *out_value = mir_lower_expr(expr);
    if (fn_sym != NULL && type_ptr_depth(fn_sym->type) > 0 &&
        (fn_sym->pointee_volatile_mask != 0 || fn_sym->pointee_is_volatile)) {
        int result = mir_new_value();
        struct MirInsn *conversion = mir_emit(MIR_UNARY);
        conversion->dst = result;
        conversion->src1 = *out_value;
        conversion->type = fn_sym->type;
        conversion->has_pointer_qualifiers = 1;
        conversion->pointee_volatile_mask = fn_sym->pointee_volatile_mask |
            (unsigned int)(fn_sym->pointee_is_volatile != 0);
        *out_value = result;
    }
    mir_end_inline_call_scope(&scope);
    return 1;
}

static int mir_try_lower_inline_call_stmt(const struct AstNode *call)
{
    struct Sym *fn_sym;
    struct AstNode *expr;
    struct AstNode *stmt;
    struct MirInlineCallScope scope;

    if (call == NULL || call->kind != AST_CALL ||
        !mir_expr_ast_is_complete(call) ||
        call->a->kind != AST_IDENT)
        return 0;
    fn_sym = ast_called_symbol(call->a);
    if (fn_sym == NULL ||
        (fn_sym->inline_stmt_expr == NULL && fn_sym->inline_stmt_body == NULL))
        return 0;
    /* Keep call-free void store helpers behind the existing fallback gate for
     * now: tinlnpar.main proved that lowering those directly into MIR can be
     * text-smaller yet still regress the checked peep path. Call-containing
     * void helpers such as attnc11's add_clamped remain worth replaying here
     * because they clear the correctness-critical nested-call class. */
    if (!mir_inline_tree_contains_call(mir_inline_substitution_body(fn_sym)))
        return 0;
    expr = NULL;
    stmt = NULL;
    if (!mir_try_lower_inline_call_common(
            call, fn_sym, &expr, &stmt, &scope))
        return 0;
    if (stmt != NULL)
        mir_lower_stmt(stmt);
    else if (expr != NULL) {
        ast_sizeof_demote_expr(expr, 0);
        (void)mir_lower_expr(expr);
    } else {
        mir_end_inline_call_scope(&scope);
        return 0;
    }
    mir_end_inline_call_scope(&scope);
    return 1;
}

static int mir_emit_pointer_word_load(int address, int result_type)
{
    struct MirInsn *insn;
    int value;

    if (address < 0)
        return -1;
    value = mir_new_value();
    insn = mir_emit(MIR_LOAD_INDIRECT);
    insn->dst = value;
    insn->src1 = address;
    insn->type = result_type;
    insn->memory_size = 2;
    insn->memory_flags |= 256;
    return value;
}

/* && and || lower to untyped 0/1 values. Before an untyped boolean phi or a
 * folded boolean constant is widened to long or float, type it as the int it
 * is; otherwise the high word is whatever HL:DE held. Narrow consumers keep
 * the untyped form the optimizers and exact schedules expect. */
static void mir_type_untyped_widened_value(int value, int target_type)
{
    struct MirInsn *definition;

    if (value < 0 || target_type == 0 ||
        (type_size(target_type) <= 2 && !type_is_float(target_type)))
        return;
    definition = mir_mutable_definition(value);
    if (definition != NULL && definition->type == 0 &&
        (definition->opcode == MIR_PHI ||
         (type_is_float(target_type) && definition->opcode == MIR_CONST)))
        definition->type = TYPE_INT;
}

static int mir_promoted_operand_type(const struct MirInsn *source)
{
    int type = source != NULL ? source->type : 0;

    /* Keep the load's declared signedness for extraction. Only its arithmetic
     * consumer sees the bit-field's range-based integer promotion; casts have
     * their own unary value and deliberately do not inherit the field width. */
    if (source != NULL && source->opcode == MIR_LOAD_INDIRECT &&
        source->bit_width > 0 && type != 0 && type_ptr_depth(type) == 0 &&
        (!(type & TYPE_UNSIGNED) || source->bit_width <= 15))
        return TYPE_INT;
    return promote_int_type(type);
}

static int mir_lower_conversion(int value, int target_type)
{
    struct MirInsn *definition;
    struct MirInsn *conversion;
    int result;

    if (value < 0 || target_type == 0)
        return value;
    mir_type_untyped_widened_value(value, target_type);
    definition = mir_mutable_definition(value);
    if (definition == NULL || definition->type == 0 ||
        definition->type == target_type)
        return value;
    result = mir_new_value();
    conversion = mir_emit(MIR_UNARY);
    conversion->dst = result;
    conversion->src1 = value;
    conversion->type = target_type;
    conversion->immediate = 0;
    return result;
}

static int mir_deferred_conversion_type(int value, int target_type)
{
    const struct MirInsn *source;

    if (value < 0 || target_type == 0)
        return 0;
    source = mir_definition(value);
    if (source == NULL || source->type != 0 ||
        type_is_struct_object(target_type))
        return 0;
    /* An untyped prefix update is typed from the lvalue during repair. */
    return source->opcode == MIR_LOAD || source->opcode == MIR_LOAD_INDIRECT ||
           (source->opcode == MIR_BINARY && source->deferred_incdec_type) ||
           (source->opcode == MIR_UNARY &&
            (source->memory_flags & (512 | 2048)) != 0)
        ? target_type : 0;
}

/* A block local passed to a _Bool parameter is untyped until repair; the
 * conversion to bool must still normalize it, as a byte read would not. */
static int mir_deferred_bool_argument_type(int value, int target_type)
{
    return type_is_bool(target_type)
        ? mir_deferred_conversion_type(value, target_type) : 0;
}

static int mir_lower_ident_assignment_conversion(
    int value, const struct AstNode *ident)
{
    struct MirInsn *conversion;
    int result;

    if (value < 0 || ident == NULL || ident->kind != AST_IDENT)
        return value;
    mir_type_untyped_widened_value(value, mir_lvalue_type(ident));
    result = mir_new_value();
    conversion = mir_emit(MIR_UNARY);
    conversion->dst = result;
    conversion->src1 = value;
    conversion->type = mir_lvalue_type(ident);
    conversion->immediate = 0;
    conversion->memory_flags |= 512;
    mir_copy_ident_name(conversion->name, ident, mir_ident_name(ident));
    return result;
}

static void mir_set_field_memory(struct MirInsn *insn,
                                 const struct FieldDef *field);

static int mir_reload_bitfield(int address, const struct FieldDef *field,
                               int type)
{
    struct MirInsn *insn;
    int value;

    if (field == NULL || field->bit_width <= 0)
        return -1;
    value = mir_new_value();
    insn = mir_emit(MIR_LOAD_INDIRECT);
    insn->dst = value;
    insn->src1 = address;
    insn->type = type;
    mir_set_field_memory(insn, field);
    return value;
}

static int mir_lower_aggregate_call_address_impl(const struct AstNode *call,
                                                 const struct Sym *temporary)
{
    struct MirInsn *insn;
    int argument;
    int call_id;
    int value;
    int i;
    int callee_value = -1;
    int indirect = 0;
    int result_type;
    struct Sym *function_symbol;
    const struct Sym *prototype;
    const struct Sym *callee_identifier;

    if (call == NULL || call->kind != AST_CALL || call->a == NULL)
        return -1;
    callee_identifier = call->a->kind == AST_IDENT
        ? mir_ident_metadata_symbol(call->a) : NULL;
    function_symbol = call->a->kind == AST_IDENT
        ? (call->a->sym != NULL && call->a->sym->storage == SC_FUNC
            ? call->a->sym : ast_called_symbol(call->a))
        : NULL;
    /* A call through a function pointer passes the same hidden result pointer
     * as a direct call; the callee value is evaluated before the arguments. */
    prototype = function_symbol;
    if ((function_symbol == NULL || function_symbol->storage != SC_FUNC) &&
        (call->a->kind != AST_IDENT ||
         (callee_identifier != NULL && callee_identifier->is_funcptr))) {
        const struct AstNode *callee = mir_call_callee_base(call->a);

        function_symbol = NULL;
        prototype = ast_indirect_call_proto_sym(call);
        callee_value = mir_lower_expr(callee);
        if (callee_value < 0)
            return -1;
        indirect = 1;
    }
    result_type = function_symbol != NULL ? function_symbol->type
                  : indirect ? ast_call_result_type(call) : call->type;
    if (function_symbol != NULL && !mir_inline_substitutable(function_symbol))
        function_symbol->deferred_body_needed = 1;
    call_id = mir.next_call_id++;
    if (indirect)
        mir_record_call_signature(call_id, prototype);
    for (i = 0; i < call->list_len; ++i) {
        int argument_type = ast_expr_type_for_sizeof(call->list[i]);
        const struct Sym *argument_symbol =
            call->list[i]->kind == AST_IDENT
                ? mir_ident_metadata_symbol(call->list[i])
                : NULL;
        struct Sym nested_temporary;
        if (prototype != NULL && prototype->has_proto &&
            i < prototype->proto_nargs && i < MAX_PROTO_PARAMS) {
            argument_type = prototype->proto_types[i];
        } else if (argument_symbol != NULL && argument_symbol->is_array) {
            argument_type = type_add_ptr(argument_symbol->type);
        } else if (argument_symbol != NULL &&
                   type_is_struct_object(argument_symbol->type)) {
            /* A bare aggregate expression lowers to its address value.  In
             * an unprototyped/K&R call that pointer-valued MIR definition
             * must not replace the expression's aggregate argument type. */
            argument_type = argument_symbol->type;
        }
        if (type_is_struct_object(argument_type) &&
            call->list[i]->kind == AST_CALL) {
            const struct Sym *temporary = call->list[i]->sym;
            if (temporary == NULL) {
                int size = type_size(argument_type);
                memset(&nested_temporary, 0, sizeof(nested_temporary));
                if ((size & 1) != 0)
                    ++size;
                mir.aggregate_temp_bytes += size;
                nested_temporary.type = argument_type;
                nested_temporary.offset = -mir.local_bytes -
                                          mir.aggregate_temp_bytes;
                strcpy(nested_temporary.name, "#miragg");
                temporary = &nested_temporary;
            }
            argument = mir_lower_aggregate_call_address(call->list[i],
                                                        temporary);
        } else
            argument = mir_lower_expr(call->list[i]);
        if (!type_is_struct_object(argument_type))
            argument = mir_lower_conversion(argument, argument_type);
        insn = mir_emit(MIR_ARG);
        insn->src1 = argument;
        insn->type = argument_type;
        insn->immediate = i;
        insn->secondary_offset = call_id;
        insn->deferred_conversion_type =
            mir_deferred_bool_argument_type(argument, argument_type);
    }
    value = mir_new_value();
    insn = mir_emit(MIR_CALL_AGGREGATE);
    insn->dst = value;
    insn->type = type_add_ptr(result_type);
    insn->immediate = temporary != NULL
        ? ((temporary->storage == SC_GLOBAL || temporary->storage == SC_EXTERN)
            ? MIR_AGGREGATE_GLOBAL_DEST_OFFSET : temporary->offset)
        : MIR_AGGREGATE_FORWARD_OFFSET;
    insn->memory_size = type_size(result_type);
    insn->src1 = callee_value;
    insn->secondary_offset = call_id;
    if (temporary != NULL)
        mir_copy_name(insn->base_name, temporary->name);
    if (!indirect && call->a->kind == AST_IDENT)
        mir_copy_ident_name(insn->name, call->a, call->a->sval);
    else
        mir_copy_name(insn->name, "<indirect>");
    return value;
}

static void mir_collect_switch_labels(const struct AstNode *node,
                                      struct MirSwitchContext *context)
{
    int i;

    if (node == NULL || node->kind == AST_SWITCH)
        return;
    switch (node->kind) {
    case AST_CASE:
        if (context->count < MAX_SWITCH_CASES) {
            context->values[context->count] = node->ival;
            context->nodes[context->count] = node;
            context->labels[context->count] = mir_new_label();
            ++context->count;
        }
        mir_collect_switch_labels(node->b, context);
        return;
    case AST_DEFAULT:
        if (context->default_label < 0)
            context->default_label = mir_new_label();
        mir_collect_switch_labels(node->b, context);
        return;
    case AST_COMPOUND:
        for (i = 0; i < node->list_len; ++i)
            mir_collect_switch_labels(node->list[i], context);
        return;
    case AST_IF:
        mir_collect_switch_labels(node->b, context);
        mir_collect_switch_labels(node->c, context);
        return;
    case AST_WHILE:
    case AST_DOWHILE:
    case AST_LABEL:
        mir_collect_switch_labels(node->b, context);
        return;
    case AST_FOR:
        mir_collect_switch_labels(node->d, context);
        return;
    default:
        return;
    }
}

static int mir_switch_case_label(const struct MirSwitchContext *context,
                                 const struct AstNode *node)
{
    int i;
    for (i = 0; i < context->count; ++i)
        if (context->nodes[i] == node)
            return context->labels[i];
    return -1;
}

static struct FieldDef *mir_member_field(const struct AstNode *node)
{
    int base_type;
    int struct_id;

    if (node == NULL || node->kind != AST_MEMBER || node->a == NULL ||
        node->sval == NULL)
        return NULL;
    base_type = ast_expr_type_for_sizeof(node->a);
    if (node->op == TOK_ARROW)
        base_type = type_decay_ptr(base_type);
    struct_id = base_struct_id_from_type(base_type);
    {
        struct FieldDef *field = find_field_def(struct_id, node->sval);
        return field != NULL ? field : ast_unique_field_by_name(node->sval);
    }
}

static void mir_set_field_memory(struct MirInsn *insn,
                                 const struct FieldDef *field)
{
    insn->memory_size = field->size > 0 ? field->size : type_size(field->type);
    insn->memory_flags = field->is_volatile ? 1 : 0;
        insn->pointee_volatile_mask = insn->opcode == MIR_MEMBER_ADDRESS
                ? (field->pointee_volatile_mask << 1) |
                    (unsigned int)(field->is_volatile != 0)
                : field->pointee_volatile_mask;
    if (field->is_array)
        insn->memory_flags |= 2;
    if (type_is_struct_object(field->type))
        insn->memory_flags |= 4;
    insn->bit_width = field->bit_width;
    insn->bit_shift = field->bit_shift;
    insn->bit_mask = field->bit_mask;
}

/* True when a pending declaration in the current block hides the symbol the
 * parser resolved for the subscripted identifier and has not been replayed
 * yet, so name-based classifiers would see the hidden outer object. */
static int mir_index_base_hidden(const struct AstNode *node)
{
    const struct AstNode *root = node;

    while (root != NULL && root->kind == AST_INDEX)
        root = root->a;
    return root != NULL && root->kind == AST_IDENT &&
           root->hidden_sym != NULL && mir_ident_metadata_symbol(root) == NULL;
}

/* True when lowering cannot tell whether the subscript is an element or a row:
 * its root names a declaration that is only known by its replay. */
static int mir_index_rows_unknown(const struct AstNode *node)
{
    while (node != NULL && node->kind == AST_INDEX)
        node = node->a;
    return node != NULL && node->kind == AST_IDENT &&
           mir_ident_metadata_symbol(node) == NULL;
}

/* True when the subscript address indexes a pointer loaded by name, whose
 * element type is only known once the pending declaration is replayed. */
static int mir_index_pending_base_load(int address)
{
    const struct MirInsn *index = mir_mutable_definition(address);
    const struct MirInsn *base = index != NULL &&
        index->opcode == MIR_INDEX_ADDRESS
        ? mir_mutable_definition(index->src1) : NULL;

    return base != NULL && base->opcode == MIR_LOAD;
}

static struct Sym *mir_index_root(const struct AstNode *node, int *depth)
{
    const struct AstNode *root = node;
    struct Sym *symbol;
    int count = 0;

    while (root != NULL && root->kind == AST_INDEX) {
        ++count;
        root = root->a;
    }
    if (depth != NULL)
        *depth = count;
    if (root == NULL || root->kind != AST_IDENT)
        return NULL;
    symbol = mir_ident_metadata_symbol(root);
    return symbol;
}

static struct Sym *mir_pointer_array_root(const struct AstNode *node,
                                          int *dereference_depth);

static int mir_pointer_array_dim_count(const struct Sym *symbol)
{
    return symbol != NULL && symbol->pointee_dim_count > 0
        ? symbol->pointee_dim_count : (symbol != NULL ? symbol->dim_count : 0);
}

static int mir_pointer_array_stride(struct Sym *symbol, int depth)
{
    int elem;
    int i;
    int stride;

    if (symbol != NULL && symbol->pointee_dim_count > 0) {
        elem = type_size(type_decay_ptr(symbol->type));
        if (elem <= 0) elem = 1;
        stride = elem;
        for (i = depth; i < symbol->pointee_dim_count; ++i)
            if (symbol->pointee_dims[i] > 0)
                stride *= symbol->pointee_dims[i];
        return stride;
    }
    return sym_pointer_array_index_elem_size(symbol, symbol->type, depth);
}

static int mir_index_stride(const struct AstNode *node)
{
    struct Sym *root;
    const struct AstNode *base = node;
    struct FieldDef *field = NULL;
    int depth;
    int dereference_depth = 0;
    int stride;
    int dimension;

    if (node != NULL && ast_row_stride(node->a) > 0)
        return ast_row_stride(node->a);
    root = mir_index_root(node, &depth);
    while (base != NULL && base->kind == AST_INDEX)
        base = base->a;
    if (base != NULL && base->kind == AST_MEMBER)
        field = mir_member_field(base);
    if (field != NULL && field->is_array) {
        stride = field->elem_size > 0 ? field->elem_size
                                      : type_size(field->elem_type);
        if (stride <= 0)
            stride = 1;
        for (dimension = depth; dimension < field->dim_count; ++dimension)
            if (field->dims[dimension] > 0)
                stride *= field->dims[dimension];
    } else if (field != NULL && type_ptr_depth(field->type) > 0) {
        stride = type_index_elem_size(field->type);
    } else if (root != NULL && root->is_array)
        stride = sym_array_index_elem_size(root, depth - 1);
    else if (root != NULL)
        stride = sym_pointer_array_index_elem_size(root, root->type, depth - 1);
    else {
        struct Sym *pointer_array = mir_pointer_array_root(
            node != NULL ? node->a : NULL, &dereference_depth);
        if (pointer_array != NULL) {
            if (dereference_depth >= mir_pointer_array_dim_count(pointer_array))
                stride = type_size(type_decay_ptr(pointer_array->type));
            else
                stride = mir_pointer_array_stride(pointer_array,
                                                  dereference_depth);
        } else
            stride = type_index_elem_size(ast_expr_type_for_sizeof(node->a));
    }
    return stride > 0 ? stride : 1;
}

static struct Sym *mir_pointer_array_root(const struct AstNode *node,
                                          int *dereference_depth)
{
    struct Sym *symbol;
    if (node == NULL)
        return NULL;
    if (node->kind == AST_IDENT) {
        /* Parse-time local symbol slots are reused by later function passes;
         * resolve through MIR's current-function-aware lookup instead of
         * trusting a potentially stale AST pointer. */
        symbol = mir_ident_metadata_symbol(node);
        if (symbol != NULL &&
            ((symbol->is_array && symbol->dim_count > 1) ||
             (!symbol->is_array && type_ptr_depth(symbol->type) > 0 &&
              symbol->dim_count > 0) || symbol->pointee_dim_count > 0))
            return symbol;
        return NULL;
    }
    if (node->kind == AST_UNARY && node->op == '*') {
        symbol = mir_pointer_array_root(node->a, dereference_depth);
        if (symbol != NULL)
            ++*dereference_depth;
        return symbol;
    }
    if (node->kind == AST_INDEX) {
        /* `p[i]` is the subscript spelling of `*(p + i)`: it consumes one
         * pointer-to-array dimension just like the explicit dereference form.
         * Retaining that depth lets a remaining row decay through subsequent
         * pointer arithmetic instead of being loaded as a scalar. */
        symbol = mir_pointer_array_root(node->a, dereference_depth);
        if (symbol != NULL && !(node->a->kind == AST_IDENT &&
                                symbol->is_array &&
                                symbol->pointee_dim_count > 0))
            ++*dereference_depth;
        return symbol;
    }
    if (node->kind == AST_BINARY &&
        (node->op == '+' || node->op == '-')) {
        symbol = mir_pointer_array_root(node->a, dereference_depth);
        if (symbol == NULL)
            symbol = mir_pointer_array_root(node->b, dereference_depth);
        return symbol;
    }
    return NULL;
}

static int mir_pointer_arithmetic_stride(const struct AstNode *node)
{
    int dereference_depth = 0;
    struct Sym *pointer_array;

    if (node != NULL && ast_row_stride(node) > 0)
        return ast_row_stride(node);
    pointer_array = mir_pointer_array_root(node, &dereference_depth);
    if (pointer_array != NULL) {
        int stride;
        if (pointer_array->is_array && dereference_depth == 0)
            stride = pointer_array->elem_size;
        else
            stride = dereference_depth >= mir_pointer_array_dim_count(pointer_array)
                ? type_size(type_decay_ptr(pointer_array->type))
                : mir_pointer_array_stride(pointer_array,
                                           dereference_depth);
        if (stride <= 0)
            stride = type_size(type_decay_ptr(pointer_array->type));
        if (stride > 0)
            return stride;
    }
    if (node != NULL && node->kind == AST_MEMBER) {
        struct FieldDef *field = mir_member_field(node);
        if (field != NULL && field->is_array && field->elem_size > 0)
            return field->elem_size;
    }
    if (node != NULL && node->kind == AST_IDENT) {
        struct Sym *symbol = node->sym != NULL ? node->sym : find_sym(node->sval);
        if (symbol != NULL && symbol->is_array && symbol->elem_size > 0)
            return symbol->elem_size;
    }
    return type_index_elem_size(ast_expr_type_for_sizeof(node));
}

static int mir_index_result_is_array(const struct AstNode *node)
{
    struct Sym *root;
    struct Sym *pointer_array;
    const struct AstNode *base = node;
    struct FieldDef *field = NULL;
    int depth;
    int dereference_depth = 0;

    if (ast_row_is_object(node))
        return 1;
    root = mir_index_root(node, &depth);
    while (base != NULL && base->kind == AST_INDEX)
        base = base->a;
    if (base != NULL && base->kind == AST_MEMBER) {
        field = mir_member_field(base);
    }
    pointer_array = root == NULL
        ? mir_pointer_array_root(node != NULL ? node->a : NULL,
                                 &dereference_depth)
        : NULL;
    return (root != NULL &&
                        (root->is_array ? root->dim_count > depth
                                                        : type_ptr_depth(root->type) > 0 &&
                                                            root->dim_count >= depth)) ||
           (pointer_array != NULL &&
            mir_pointer_array_dim_count(pointer_array) > dereference_depth) ||
           (field != NULL && field->dim_count > depth);
}

static void mir_set_node_memory(struct MirInsn *insn,
                                const struct AstNode *node)
{
    int size = node != NULL ? type_size(node->type) : 0;
    insn->memory_size = size > 0 ? size : 1;
    if (node != NULL && type_is_struct_object(node->type))
        insn->memory_flags |= 4;
}

static int mir_expr_list_metadata_is_valid(const struct AstNode *node)
{
    if (node->kind != AST_CALL)
        return node->list_len == 0 && node->list_cap == 0 &&
               node->list == NULL;
    if (node->list_len < 0 || node->list_cap < 0 ||
        node->list_len > node->list_cap)
        return 0;
    return (node->list_cap == 0) == (node->list == NULL);
}

static int mir_lower_lvalue_address(const struct AstNode *node)
{
    struct MirInsn *insn;
    struct FieldDef *field;
    struct Sym *symbol;
    int base;
    int value;
    int declared;

    if (node == NULL)
        return -1;
    if (node->kind == AST_IDENT) {
        const char *name = mir_ident_name(node);
        symbol = mir_ident_symbol(node);
        if (symbol != NULL && symbol->is_register) {
            dcc_error_at(node->file, node->line, -1,
                         "cannot take address of register object", name);
            return -1;
        }
        value = mir_new_value();
        insn = mir_emit(MIR_ADDRESS);
        insn->dst = value;
        declared = mir_ident_declared_type(node, symbol);
        insn->type = type_add_ptr(declared != 0 ? declared : node->type);
        mir_copy_ident_name(insn->name, node, name);
        insn->object = mir_get_object(symbol, name);
    if (symbol != NULL && symbol->is_volatile)
        insn->memory_flags |= 1;
    return value;
    }
    if (node->kind == AST_VA_ARG && type_is_struct_object(node->type))
        return mir_lower_expr(node);
    if (node->kind == AST_COMPOUND_LITERAL && node->sym != NULL) {
        value = mir_new_value();
        insn = mir_emit(MIR_COMPOUND_ADDRESS);
        insn->dst = value;
        insn->type = type_add_ptr(node->type);
        insn->immediate = node->sym->offset;
        insn->memory_size = node->sym->size;
        mir_copy_name(insn->name, node->sym->name);
        return value;
    }
    if (node->kind == AST_UNARY && node->op == '*' && node->a != NULL &&
        node->a->kind == AST_UNARY && node->a->op == '*')
        /* The loaded value is node->a's own value (e.g. vp for **vpp), so its
         * type must describe what IT points to (node->a->type, one pointer
         * level) - not one level higher. type_add_ptr() here mislabeled the
         * address as a pointer-to-pointer, which later fooled the generic
         * MIR_LOAD_INDIRECT type/size repair pass (further down this file)
         * into re-decaying it and widening a correctly-sized narrow load
         * (e.g. char) back up to a 2-byte pointer load. */
        return mir_emit_pointer_word_load(
            mir_lower_lvalue_address(node->a), node->a->type);
    if (node->kind == AST_UNARY && node->op == '*') {
        value = mir_lower_expr(node->a);
        /* `*&x` names x: its address takes x's type, which the identifier
         * node does not carry. */
        if (node->a != NULL && node->a->kind == AST_UNARY &&
            node->a->op == '&' && node->a->a != NULL &&
            node->a->a->kind == AST_IDENT) {
            struct Sym *object = mir_ident_metadata_symbol(node->a->a);
            struct MirInsn *address = mir_mutable_definition(value);

            if (object != NULL && !object->is_array &&
                !type_is_struct_object(object->type) && address != NULL &&
                address->opcode == MIR_ADDRESS)
                address->type = type_add_ptr(object->type);
        }
        return value;
    }
    if (node->kind == AST_INDEX) {
        int index;
        int element_type = node->type;
        int element_type_resolved;
        int dereferenced_pointer_array = 0;
        if (node->a != NULL && node->b != NULL &&
            (node->a->kind == AST_INT_LIT ||
             (node->a->kind == AST_IDENT && node->a->sval != NULL &&
              mir_ident_metadata_symbol(node->a) == NULL &&
              ast_ident_enum_index(node->a) >= 0))) {
            const struct MirInsn *base_definition;
            const struct AstNode *consumer = mir_lowering_expr_parent;
            base = mir_lower_expr(node->b);
            index = mir_lower_expr(node->a);
            if (base < 0 || index < 0)
                return -1;
            value = mir_new_value();
            insn = mir_emit(MIR_INDEX_ADDRESS);
            insn->dst = value;
            insn->src1 = base;
            insn->src2 = index;
            base_definition = mir_definition(base);
            if (base_definition != NULL &&
                base_definition->opcode == MIR_STRING_ADDRESS) {
                int target_type = consumer != NULL &&
                    consumer->kind == AST_ASSIGN && consumer->op == '=' &&
                    consumer->b == node
                    ? ast_expr_type_for_sizeof(consumer->a) : 0;
                /* The low byte of an in-bounds word read already suffices
                 * for a byte store. Other consumers need the char type. */
                if (type_size(target_type) != 1 || type_is_bool(target_type) ||
                    node->a->ival < 0 || (unsigned long)node->a->ival >= node->b->uval)
                    element_type = type_decay_ptr(base_definition->type);
            } else if (base_definition != NULL &&
                       base_definition->opcode == MIR_LOAD &&
                       base_definition->type == 0 &&
                       node->b->kind == AST_IDENT &&
                       mir_ident_metadata_symbol(node->b) == NULL)
                /* As below: a nested-block pointer is retyped by repair. */
                insn->deferred_operand_types = 1;
            else if (base_definition != NULL && node->row_ndims == 0 &&
                     type_ptr_depth(base_definition->type) > 0)
                element_type = type_decay_ptr(base_definition->type);
            insn->type = type_add_ptr(element_type);
            insn->immediate = base_definition != NULL &&
                              type_ptr_depth(base_definition->type) > 0
                ? type_index_elem_size(base_definition->type)
                : type_size(element_type);
            if (insn->immediate <= 0)
                insn->immediate = 1;
            mir_set_node_memory(insn, node);
            insn->memory_size = type_size(element_type);
            return value;
        }
        struct Sym *array_symbol = node->a != NULL &&
                       node->a->kind == AST_IDENT
            ? (node->a->sym != NULL ? node->a->sym
                        : mir_ident_metadata_symbol(node->a))
            : NULL;
        if (node->a != NULL && node->a->kind == AST_UNARY &&
            node->a->op == '*') {
            int pointer_type;
            int no_deref;
            int dereference_depth = 0;
            struct Sym *pointer_array = mir_pointer_array_root(
                node->a, &dereference_depth);
            dereferenced_pointer_array = pointer_array != NULL;
            if (ast_row_is_object(node->a) ||
                (ast_pointer_expr_type(node->a, &pointer_type, &no_deref) &&
                 no_deref) ||
                (pointer_array != NULL &&
                 mir_pointer_array_dim_count(pointer_array) >= dereference_depth))
                base = mir_lower_expr(node->a);
            else
                base = mir_emit_pointer_word_load(
                    mir_lower_lvalue_address(node->a),
                    node->a->type);
        } else
            base = mir_lower_expr(node->a);
        index = mir_lower_expr(node->b);
        if (base < 0 || index < 0)
            return -1;
        value = mir_new_value();
        insn = mir_emit(MIR_INDEX_ADDRESS);
        insn->dst = value;
        insn->src1 = base;
        insn->src2 = index;
        element_type_resolved = 0;
        if (array_symbol != NULL && array_symbol->is_array) {
            element_type = array_symbol->type;
            element_type_resolved = 1;
        } else if (mir_index_base_hidden(node))
            element_type_resolved = 0;
        else
            element_type_resolved = ast_index_composite_elem_type(
                node, &element_type);
        if (!element_type_resolved) {
            const struct MirInsn *base_definition = mir_mutable_definition(base);
            if (base_definition != NULL &&
                type_ptr_depth(base_definition->type) > 0)
                element_type = type_decay_ptr(base_definition->type);
            /* A pointer declared in a nested block has no type yet, so
             * this element type is assumed until repair retypes it from
             * the replayed pointer (BUG-068). */
            else if (base_definition != NULL &&
                     base_definition->opcode == MIR_LOAD &&
                     base_definition->type == 0 &&
                     node->a != NULL && node->a->kind == AST_IDENT &&
                     mir_ident_metadata_symbol(node->a) == NULL)
                insn->deferred_operand_types = 1;
        }
        insn->type = type_add_ptr(element_type);
        insn->immediate = mir_index_stride(node);
        if (node->a != NULL && node->a->kind != AST_IDENT &&
            node->a->kind != AST_MEMBER && node->a->kind != AST_INDEX &&
            ast_row_stride(node->a) > type_size(node->a->row_type))
            insn->memory_flags |= MIR_MEMORY_FLAG_ROW_STRIDE;
        if (array_symbol != NULL &&
            array_symbol->runtime_stride_name[0] != 0) {
            mir_copy_name(insn->base_name,
                          array_symbol->runtime_stride_name);
            insn->secondary_offset = type_size(
                type_decay_ptr(array_symbol->type));
        }
        mir_set_node_memory(insn, node);
        if (dereferenced_pointer_array)
            insn->memory_flags |=
                MIR_MEMORY_FLAG_DEREFERENCED_POINTER_ARRAY;
        insn->memory_size = type_size(element_type);
        /* A subscript of a named array selects a whole row of it. */
        if (ast_row_is_object(node->a) && node->a->kind == AST_IDENT &&
            node->a->row_ndims > 1)
            insn->memory_size = ast_row_stride(node->a);
        return value;
    }
    if (node->kind != AST_MEMBER)
        return -1;
    if (node->op == '.' && node->a != NULL && node->a->kind == AST_CALL &&
        node->sym != NULL)
        base = mir_lower_aggregate_call_address(node->a, node->sym);
    else if (node->op == '.' && node->a != NULL &&
             (node->a->kind == AST_COND || node->a->kind == AST_COMMA ||
              node->a->kind == AST_ASSIGN || node->a->kind == AST_CALL))
        base = mir_lower_struct_value_address(node->a);
    else if (node->op == TOK_ARROW && node->a != NULL &&
             node->a->kind == AST_UNARY && node->a->op == '*') {
        int pointer_address = mir_lower_lvalue_address(node->a);
        base = mir_emit_pointer_word_load(pointer_address,
                                          type_add_ptr(node->a->type));
    }
    else
        base = node->op == TOK_ARROW ? mir_lower_expr(node->a)
                                     : mir_lower_lvalue_address(node->a);
    if (base < 0)
        return -1;
    field = mir_member_field(node);
    value = mir_new_value();
    insn = mir_emit(MIR_MEMBER_ADDRESS);
    insn->dst = value;
    insn->src1 = base;
    insn->type = type_add_ptr(field != NULL ? field->type : node->type);
    insn->immediate = field != NULL ? field->offset : 0;
    mir_copy_name(insn->name, node->sval);
    if (node->a != NULL && node->a->kind == AST_IDENT)
        mir_copy_ident_name(insn->base_name, node->a, node->a->sval);
    if (node->op == TOK_ARROW)
        insn->memory_flags |= 16;
    if (field != NULL)
        mir_set_field_memory(insn, field);
    else
        insn->memory_flags |= 8;
    return value;
}

static void mir_emit_ident_store(const struct AstNode *ident, int value)
{
    struct MirInsn *store;
    struct Sym *symbol;
    const char *name;
    int declared;

    if (ident == NULL || ident->kind != AST_IDENT)
        return;
    symbol = mir_ident_symbol(ident);
    name = mir_ident_name(ident);
    store = mir_emit(MIR_STORE);
    store->src1 = value;
    store->type = ident->type;
    mir_copy_ident_name(store->name, ident, name);
    store->inline_temp_id = mir_current_inline_temp_id(store->name);
    store->object = mir_get_object(symbol, name);
    /* A compound literal's store may be narrower than its object. */
    declared = mir_ident_declared_type(ident, symbol);
    if (declared != 0 && !type_is_struct_object(declared) &&
        strncmp(store->name, "#clit", 5) != 0)
        store->type = declared;
}

static int mir_lvalue_type_of(const struct AstNode *node, int mode);

static int mir_lvalue_type(const struct AstNode *node)
{
    return mir_lvalue_type_of(node, MIR_IDENT_METADATA);
}

static int mir_lvalue_type_of(const struct AstNode *node, int mode)
{
    int type;
    if (node == NULL)
        return 0;
    if (node->kind == AST_IDENT) {
        const struct Sym *symbol = mir_ident_resolve(node, mode);
        return symbol != NULL ? symbol->type : node->type;
    }
    if (node->kind == AST_MEMBER) {
        struct FieldDef *field = mir_member_field(node);
        return field != NULL ? field->type : node->type;
    }
    if (node->kind == AST_INDEX) {
        struct Sym *array_symbol = node->a != NULL &&
                                   node->a->kind == AST_IDENT
            ? (node->a->sym != NULL ? node->a->sym
                                    : mir_ident_metadata_symbol(node->a))
            : NULL;
        type = node->type;
        if ((array_symbol == NULL || !array_symbol->is_array) &&
            mir_index_base_hidden(node))
            return type;
        if (!ast_index_composite_elem_type(node, &type) &&
            array_symbol != NULL && array_symbol->is_array)
            type = array_symbol->type;
        return type;
    }
    if (node->kind == AST_UNARY && node->op == '*') {
        if (node->a != NULL && node->a->kind == AST_IDENT) {
            const struct Sym *base = mir_ident_metadata_symbol(node->a);
            if (base != NULL)
                return type_decay_ptr(base->type);
        }
        return type_decay_ptr(ast_expr_type_for_sizeof(node->a));
    }
    return node->type != 0 ? node->type : ast_expr_type_for_sizeof(node);
}

/* A shift count may be any integer type, but the word shift emitters read
 * only its low byte from a word. A count of 32 or more is undefined, so a
 * long count narrows to int without changing any defined result. Long
 * shifts already take a long count; leave their shape alone. */
static int mir_lower_shift_count(int count, int shifted_type)
{
    const struct MirInsn *definition = mir_definition(count);

    if (type_size(shifted_type) > 2)
        return count;
    if (definition != NULL && type_size(definition->type) == 4 &&
        !type_is_float(definition->type) &&
        type_ptr_depth(definition->type) == 0)
        return mir_lower_conversion(count, TYPE_INT);
    return count;
}

/* An arm of a ?: whose type was unknown at build: always convert, marking
 * the conversion so repair retypes it with the phi. */
static int mir_lower_deferred_arm(int value, int conditional_type)
{
    struct MirInsn *conversion;
    int result;

    if (value < 0)
        return value;
    result = mir_new_value();
    conversion = mir_emit(MIR_UNARY);
    conversion->dst = result;
    conversion->src1 = value;
    conversion->type = conditional_type;
    conversion->immediate = 0;
    conversion->deferred_operand_types = 1;
    return result;
}

/* Whether a compound assignment's rhs derives from a nested-block local, whose
 * type its lowering can only assume. */
static int mir_compound_rhs_deferred(const struct AstNode *rhs)
{
    if (rhs == NULL)
        return 0;
    if (rhs->deferred_types)
        return 1;
    /* Reads, assignments and updates inherit the type of the underlying
     * object, including through an enclosing unary operator. */
    while (rhs->kind == AST_INDEX || rhs->kind == AST_ASSIGN ||
           rhs->kind == AST_POSTFIX ||
           (rhs->kind == AST_UNARY &&
            (rhs->op == '*' || rhs->op == '-' || rhs->op == '~' ||
             rhs->op == '+' || rhs->op == TOK_INC || rhs->op == TOK_DEC))) {
        rhs = rhs->a;
    }
    /* Under the unary, an operation on one (`g %= ~(1 % k)`) carries its
     * own mark. */
    if (rhs->deferred_types)
        return 1;
    /* A closed block's local no longer resolves; unless the build typed it,
     * its load is typed later. */
    return rhs->kind == AST_IDENT && rhs->type == 0 &&
           mir_ident_metadata_symbol(rhs) == NULL;
}

/* Whether a difference operand's pointer-ness waits on a nested-block local:
 * the local itself, the address of an element of it, or of one of its members. */
static int mir_difference_operand_deferred(const struct AstNode *operand)
{
    if (operand != NULL && operand->kind == AST_UNARY && operand->op == '&')
        operand = operand->a;
    /* A member of such a local is typed from its struct, which a shadowed
     * tag leaves to the outer definition until the block is replayed. */
    while (operand != NULL && operand->kind == AST_MEMBER)
        operand = operand->a;
    return mir_compound_rhs_deferred(operand);
}

/* Whether a compound assignment through `*p` or `p[i]` dereferences a
 * pointer declared in a nested block whose span is not replayed yet, so the
 * pointee type its lowering assumes is only repaired later. */
static int mir_pointer_chain_deferred(const struct AstNode *node, int depth)
{
    if (node == NULL || depth > 8)
        return 0;
    switch (node->kind) {
    case AST_IDENT:
        return node->type == 0 && mir_ident_metadata_symbol(node) == NULL;
    case AST_UNARY:
        if (node->op == '*' || node->op == '&' || node->op == TOK_INC ||
            node->op == TOK_DEC)
            return mir_pointer_chain_deferred(node->a, depth + 1);
        return 0;
    case AST_POSTFIX:
    case AST_INDEX:
    case AST_MEMBER:
    case AST_CAST:
        return mir_pointer_chain_deferred(node->a, depth + 1);
    case AST_ASSIGN:
        return (node->op == TOK_ADDEQ || node->op == TOK_SUBEQ) &&
               mir_pointer_chain_deferred(node->a, depth + 1);
    case AST_BINARY:
        return (node->op == '+' || node->op == '-') &&
               (mir_pointer_chain_deferred(node->a, depth + 1) ||
                mir_pointer_chain_deferred(node->b, depth + 1));
    default:
        return 0;
    }
}

static int mir_compound_pointer_lhs_deferred(const struct AstNode *lvalue)
{
    const struct AstNode *base;

    if (lvalue == NULL)
        return 0;
    if (lvalue->kind == AST_UNARY && lvalue->op == '*')
        base = lvalue->a;
    else if (lvalue->kind == AST_INDEX)
        base = lvalue->a;
    else
        return 0;
    return mir_pointer_chain_deferred(base, 0);
}

/* The expression whose value its statement discards (an expression
 * statement or a for init/step), so `++c;` and `c <<= n;` keep their
 * established shapes. */
static const struct AstNode *mir_discarded_expr;

/* The bytes one step of the pointer lvalue node of the given type crosses. */
static int mir_lvalue_step(const struct AstNode *node, int type)
{
    return ast_row_stride(node) > 0 ? ast_row_stride(node)
                                    : type_index_elem_size(type);
}

static int mir_lower_compound_value(const struct AstNode *target,
                                    int left, int right, int operation,
                                    int target_type, int result_used,
                                    int deferred_rhs)
{
    struct MirInsn *insn;
    const struct MirInsn *right_definition;
    const struct MirInsn *left_definition = mir_mutable_definition(left);
    int computation_type = target_type;
    int right_type;
    int deferred_lhs = left_definition != NULL &&
        left_definition->type == 0 && left_definition->opcode != MIR_PHI;
    int deferred_operands = deferred_rhs;
    int low_bits;
    int value;

    /* Extraction and arithmetic have different types: an unsigned field
     * narrower than int zero-extends, then promotes to signed int. Only
     * division, remainder and right shift depend on the extended high bits;
     * the other compound operations preserve the stored low bits. */
    if (left_definition != NULL && left_definition->bit_width > 0 &&
        (operation == '/' || operation == '%' || operation == TOK_SHR))
        computation_type = mir_promoted_operand_type(left_definition);

    if (type_ptr_depth(target_type) > 0 &&
        (operation == '+' || operation == '-')) {
        int stride = mir_lvalue_step(target, target_type);
        if (stride > 1) {
            int scale = mir_new_value();
            int scaled = mir_new_value();
            insn = mir_emit(MIR_CONST);
            insn->dst = scale;
            insn->type = TYPE_INT;
            insn->immediate = stride;
            insn = mir_emit(MIR_BINARY);
            insn->dst = scaled;
            insn->src1 = right;
            insn->src2 = scale;
            insn->type = TYPE_INT;
            insn->secondary_offset = TYPE_INT;
            insn->immediate = '*';
            right = scaled;
        }
    } else if (operation == TOK_SHL || operation == TOK_SHR) {
        /* Signed word counts already establish the promoted computation
         * during repair. Byte counts do not widen it, and unsigned word
         * counts would give it the wrong signedness: materialize promotion
         * and narrowing for those discarded shifts as for used results. */
        right_definition = mir_mutable_definition(right);
        if (type_size(target_type) == 1 &&
            type_ptr_depth(target_type) == 0 &&
            (type_is_bool(target_type) || result_used ||
             (right_definition != NULL &&
              type_ptr_depth(right_definition->type) == 0 &&
              (type_size(right_definition->type) == 1 ||
               (type_size(right_definition->type) == 2 &&
                (right_definition->type & TYPE_UNSIGNED) != 0))))) {
            computation_type = promote_int_type(target_type);
            left = mir_lower_conversion(left, computation_type);
        }
        right = mir_lower_shift_count(right, computation_type);
    } else {
        int converted;

        right_definition = mir_mutable_definition(right);
        /* Assignment/update expressions can acquire their float type only
         * after block declarations or member addresses are replayed. Their
         * AST wrapper need not carry the deferred mark. Keep the binary's
         * conversion obligation when the lowered value is still untyped.
         * An && or || value is an untyped 0/1 phi but always an int; marking
         * it would let repair retype a wide member target's operation to
         * int before the member load is typed. */
        if (right_definition != NULL && right_definition->type == 0 &&
            right_definition->opcode != MIR_PHI)
            deferred_rhs = 1;
        right_type = right_definition != NULL
            ? right_definition->type : target_type;
        /* A field on the right has the same range-based promotion as a
         * field on the left. Preserve the existing modulo-low-bits shapes
         * for operations whose stored result is signedness-independent. */
        if (right_definition != NULL && right_definition->bit_width > 0 &&
            (operation == '/' || operation == '%'))
            right_type = mir_promoted_operand_type(right_definition);
        computation_type = common_arith_type(computation_type, right_type);
        /* A member of at most a word keeps the low bits only, and these
         * operations take them from the low bits of the operands: compute a
         * word, whose byte operand the operation widens itself. A constant
         * operand is already narrowed byte by byte. */
        low_bits = target->kind == AST_MEMBER && target_type != 0 &&
                   type_size(target_type) <= 2 && !type_is_bool(target_type) &&
                   !type_is_float(computation_type) &&
                   (operation == '+' || operation == '-' || operation == '&' ||
                    operation == '|' || operation == '^');
        if (low_bits && type_size(computation_type) == 4 &&
            right_definition != NULL && right_definition->opcode != MIR_CONST)
            computation_type = TYPE_INT | TYPE_UNSIGNED;
        deferred_operands = deferred_rhs ||
            (deferred_lhs && type_is_float(computation_type));
        /* With a nested-block rhs these conversions target an assumed type;
         * mark them so repair retypes them with the operation. */
        converted = low_bits && type_size(target_type) == 1 &&
                    type_size(computation_type) == 2
                        ? left : mir_lower_conversion(left, computation_type);
        if (deferred_operands && converted != left)
            mir_mutable_definition(converted)->deferred_operand_types = 1;
        left = converted;
        converted = mir_lower_conversion(right, computation_type);
        if (deferred_operands && converted != right)
            mir_mutable_definition(converted)->deferred_operand_types = 1;
        right = converted;
    }
    value = mir_new_value();
    insn = mir_emit(MIR_BINARY);
    insn->dst = value;
    insn->src1 = left;
    insn->src2 = right;
    insn->type = computation_type;
    insn->secondary_offset = computation_type;
    insn->immediate = operation;
    /* A nested-block local's type is unknown until repair (0 here). */
    insn->deferred_operand_types = target_type == 0 || deferred_operands;
    /* Repair may widen the operation past the target (`(long)(a[i] -= kl)`),
     * so a used value keeps an explicit narrowing even when the assumed
     * types match. */
    if (deferred_rhs && result_used && target_type != 0 &&
        insn->type == target_type) {
        int result = mir_new_value();
        insn = mir_emit(MIR_UNARY);
        insn->dst = result;
        insn->src1 = value;
        insn->type = target_type;
        insn->immediate = 0;
        return result;
    }
    return mir_lower_conversion(value, target_type);
}

/* An access whose lvalue is still untyped has the type its address points to. */
static void mir_type_access_from_address(struct MirInsn *access)
{
    const struct MirInsn *address = mir_definition(access->src1);
    int type = address != NULL && type_ptr_depth(address->type) > 0
                   ? type_decay_ptr(address->type) : 0;

    if (access->type != 0 && access->type != type)
        return;
    if (access->bit_width == 0 && type_size(type) > 0 && !type_is_struct_object(type)) {
        access->type = type;
        access->memory_size = type_size(type);
    }
}

static int mir_lower_incdec(const struct AstNode *operand, int operation,
                            int postfix, int result_used)
{
    struct MirInsn *insn;
    struct FieldDef *field = NULL;
    int address = -1;
    int old_value;
    int one;
    int new_value;
    int operand_type;
    int lvalue_type;
    int narrow_result;
    long step = 1;

    if (operand == NULL)
        return -1;
    if (operand->kind != AST_IDENT)
        mir.has_indirect_incdec = 1;
    operand_type = operand->type;
    /* Normalize byte and wide arithmetic to the stored type even when its
     * result is discarded; untyped array operands otherwise update a word.
     * Keep the established word and pointer matcher shapes. */
    lvalue_type = mir_lvalue_type_of(operand, MIR_IDENT_INCDEC);
    if (type_size(lvalue_type) == 1 || type_size(lvalue_type) > 2 ||
        (result_used && operand_type == 0 && !postfix))
        operand_type = lvalue_type;
    if (operand->kind == AST_IDENT) {
        const struct Sym *symbol = mir_ident_resolve(operand, MIR_IDENT_INCDEC);
        if (symbol != NULL)
            operand_type = symbol->type;
    } else if (mir_compound_pointer_lhs_deferred(operand)) {
        operand_type = 0;
    } else if (operand->kind == AST_MEMBER) {
        field = mir_member_field(operand);
        if (field != NULL)
            operand_type = field->type;
    }
    if (type_ptr_depth(operand_type) > 0)
        step = mir_lvalue_step(operand, operand_type);
    if (operand->kind == AST_IDENT) {
        old_value = mir_lower_expr(operand);
    } else {
        address = mir_lower_lvalue_address(operand);
        if (address < 0)
            return -1;
        old_value = mir_new_value();
        insn = mir_emit(MIR_LOAD_INDIRECT);
        insn->dst = old_value;
        insn->src1 = address;
        insn->type = operand_type;
        if (field != NULL)
            mir_set_field_memory(insn, field);
        else if (operand->kind == AST_MEMBER)
            insn->memory_flags |= 8;
        else
            mir_set_node_memory(insn, operand);
        mir_type_access_from_address(insn);
    }
    one = mir_new_value();
    insn = mir_emit(type_is_float(operand_type) ? MIR_FLOAT_CONST : MIR_CONST);
    insn->dst = one;
    insn->type = operand_type;
    insn->immediate = type_is_float(operand_type) ? 0x3f800000L : step;
    /* A prefix ++/-- yields the stored value. For a nested-block local, whose
     * type is unknown until repair, the operation is typed by repair and its
     * value converted back to the local's type, so it wraps as the stored
     * value does. Known types keep the form existing matchers expect. */
    narrow_result = result_used && !postfix && operand_type == 0;
    new_value = mir_new_value();
    insn = mir_emit(MIR_BINARY);
    insn->dst = new_value;
    insn->src1 = old_value;
    insn->src2 = one;
    insn->type = operand_type;
    insn->secondary_offset = operand_type;
    insn->immediate = operation == TOK_INC ? '+' : '-';
    insn->deferred_operand_types = narrow_result;
    insn->deferred_incdec_type = operand_type == 0;
    if (operand->kind == AST_IDENT) {
        const struct Sym *symbol = mir_ident_symbol(operand);
        insn->narrowed_for_counter_update =
            symbol != NULL && symbol->is_narrowed_for_counter;
    }
    if (narrow_result && operand->kind == AST_IDENT)
        new_value = mir_lower_ident_assignment_conversion(new_value, operand);
    if (type_is_bool(operand_type)) {
        insn->type = TYPE_INT;
        insn->secondary_offset = TYPE_INT;
        new_value = mir_lower_conversion(new_value, operand_type);
    }
    if (operand->kind == AST_IDENT) {
        mir_emit_ident_store(operand, new_value);
    } else {
        insn = mir_emit(MIR_STORE_INDIRECT);
        insn->src1 = address;
        insn->src2 = new_value;
        insn->type = operand_type;
        if (field != NULL)
            mir_set_field_memory(insn, field);
        else if (operand->kind == AST_MEMBER)
            insn->memory_flags |= 8;
        else
            mir_set_node_memory(insn, operand);
        mir_type_access_from_address(insn);
    }
    if (!postfix && field != NULL && field->bit_width > 0)
        new_value = mir_reload_bitfield(address, field, operand_type);
    return postfix ? old_value : new_value;
}

static int mir_compound_binary_operator(int assignment_operator)
{
    switch (assignment_operator) {
    case TOK_ADDEQ: return '+';
    case TOK_SUBEQ: return '-';
    case TOK_MULEQ: return '*';
    case TOK_DIVEQ: return '/';
    case TOK_MODEQ: return '%';
    case TOK_ANDEQ: return '&';
    case TOK_OREQ: return '|';
    case TOK_XOREQ: return '^';
    case TOK_SHLEQ: return TOK_SHL;
    case TOK_SHREQ: return TOK_SHR;
    default: return 0;
    }
}

static const struct AstNode *mir_call_callee_base(
    const struct AstNode *callee)
{
    while (callee != NULL && callee->kind == AST_UNARY &&
           callee->op == '*')
        callee = callee->a;
    return callee;
}

static int mir_call_ast_is_complete(const struct AstNode *node)
{
    int argument;

    if (node == NULL || node->kind != AST_CALL || node->a == NULL ||
        !mir_expr_list_metadata_is_valid(node))
        return 0;
    if (node->a->kind == AST_IDENT && node->a->sval == NULL)
        return 0;
    for (argument = 0; argument < node->list_len; ++argument)
        if (node->list[argument] == NULL)
            return 0;
    return 1;
}

static int mir_unary_operator_is_supported(int operation)
{
    return operation == '&' || operation == '*' || operation == '+' ||
           operation == '-' || operation == '!' || operation == '~' ||
           operation == TOK_INC || operation == TOK_DEC;
}

static int mir_binary_operator_is_supported(int operation)
{
    return operation == '+' || operation == '-' || operation == '*' ||
           operation == '/' || operation == '%' || operation == '&' ||
           operation == '|' || operation == '^' || operation == '<' ||
           operation == '>' || operation == TOK_EQ || operation == TOK_NE ||
           operation == TOK_LE || operation == TOK_GE ||
           operation == TOK_SHL || operation == TOK_SHR;
}

static int mir_assignment_operator_is_supported(int operation)
{
    return operation == '=' ||
           mir_compound_binary_operator(operation) != 0;
}

#define MIR_AST_PREFLIGHT_INLINE_FRAMES 32
#define MIR_AST_PREFLIGHT_INLINE_ENTRIES 64
#define MIR_AST_PREFLIGHT_ACTIVE 1
#define MIR_AST_PREFLIGHT_COMPLETE 2

struct MirAstPreflightFrame {
    const struct AstNode *node;
    size_t next_child;
    int checked;
};

struct MirAstPreflightEntry {
    const struct AstNode *node;
    unsigned char state;
};

struct MirAstPreflight {
    struct MirAstPreflightFrame *frames;
    size_t frame_count;
    size_t frame_capacity;
    struct MirAstPreflightEntry *entries;
    size_t entry_count;
    size_t entry_capacity;
    struct MirAstPreflightFrame
        inline_frames[MIR_AST_PREFLIGHT_INLINE_FRAMES];
    struct MirAstPreflightEntry
        inline_entries[MIR_AST_PREFLIGHT_INLINE_ENTRIES];
};

static struct MirAstPreflight *mir_active_ast_preflight;

static void mir_ast_preflight_init(struct MirAstPreflight *preflight)
{
    preflight->frames = preflight->inline_frames;
    preflight->frame_count = 0;
    preflight->frame_capacity = MIR_AST_PREFLIGHT_INLINE_FRAMES;
    preflight->entries = preflight->inline_entries;
    preflight->entry_count = 0;
    preflight->entry_capacity = MIR_AST_PREFLIGHT_INLINE_ENTRIES;
    memset(preflight->inline_entries, 0, sizeof(preflight->inline_entries));
}

static void mir_ast_preflight_dispose(struct MirAstPreflight *preflight)
{
    if (preflight->frames != preflight->inline_frames)
        free(preflight->frames);
    if (preflight->entries != preflight->inline_entries)
        free(preflight->entries);
}

static void mir_ast_preflight_grow_frames(
    struct MirAstPreflight *preflight)
{
    struct MirAstPreflightFrame *grown;
    size_t new_capacity;

    if (preflight->frame_capacity > (size_t)-1 / 2)
        fatal("out of memory");
    new_capacity = preflight->frame_capacity * 2;
    if (new_capacity > (size_t)-1 / sizeof(*grown))
        fatal("out of memory");
    grown = (struct MirAstPreflightFrame *)xmalloc(
        new_capacity * sizeof(*grown));
    memcpy(grown, preflight->frames,
           preflight->frame_count * sizeof(*grown));
    if (preflight->frames != preflight->inline_frames)
        free(preflight->frames);
    preflight->frames = grown;
    preflight->frame_capacity = new_capacity;
}

static size_t mir_ast_preflight_hash(const struct AstNode *node)
{
    size_t hash = (size_t)node;

    hash ^= hash >> 7;
    hash ^= hash >> 17;
    return hash;
}

static struct MirAstPreflightEntry *mir_ast_preflight_find_entry(
    const struct MirAstPreflight *preflight, const struct AstNode *node)
{
    size_t index = mir_ast_preflight_hash(node) &
                   (preflight->entry_capacity - 1);

    while (preflight->entries[index].node != NULL) {
        if (preflight->entries[index].node == node)
            return &preflight->entries[index];
        index = (index + 1) & (preflight->entry_capacity - 1);
    }
    return NULL;
}

static void mir_ast_preflight_grow_entries(
    struct MirAstPreflight *preflight)
{
    struct MirAstPreflightEntry *grown;
    struct MirAstPreflightEntry *old_entries = preflight->entries;
    size_t old_capacity = preflight->entry_capacity;
    size_t index;
    size_t new_capacity;

    if (old_capacity > (size_t)-1 / 2)
        fatal("out of memory");
    new_capacity = old_capacity * 2;
    if (new_capacity > (size_t)-1 / sizeof(*grown))
        fatal("out of memory");
    grown = (struct MirAstPreflightEntry *)xmalloc(
        new_capacity * sizeof(*grown));
    memset(grown, 0, new_capacity * sizeof(*grown));
    preflight->entries = grown;
    preflight->entry_capacity = new_capacity;
    preflight->entry_count = 0;
    for (index = 0; index < old_capacity; ++index)
        if (old_entries[index].node != NULL) {
            size_t slot = mir_ast_preflight_hash(old_entries[index].node) &
                          (new_capacity - 1);
            while (grown[slot].node != NULL)
                slot = (slot + 1) & (new_capacity - 1);
            grown[slot] = old_entries[index];
            ++preflight->entry_count;
        }
    if (old_entries != preflight->inline_entries)
        free(old_entries);
}

static struct MirAstPreflightEntry *mir_ast_preflight_insert_entry(
    struct MirAstPreflight *preflight, const struct AstNode *node)
{
    size_t index;

    if (preflight->entry_count >=
        preflight->entry_capacity - preflight->entry_capacity / 4)
        mir_ast_preflight_grow_entries(preflight);
    index = mir_ast_preflight_hash(node) &
            (preflight->entry_capacity - 1);
    while (preflight->entries[index].node != NULL)
        index = (index + 1) & (preflight->entry_capacity - 1);
    preflight->entries[index].node = node;
    preflight->entries[index].state = MIR_AST_PREFLIGHT_ACTIVE;
    ++preflight->entry_count;
    return &preflight->entries[index];
}

static int mir_ast_preflight_push(struct MirAstPreflight *preflight,
                                  const struct AstNode *node)
{
    struct MirAstPreflightEntry *entry;
    struct MirAstPreflightFrame *frame;

    if (node == NULL)
        return -1;
    entry = mir_ast_preflight_find_entry(preflight, node);
    if (entry != NULL)
        return entry->state == MIR_AST_PREFLIGHT_COMPLETE ? 0 : -1;
    (void)mir_ast_preflight_insert_entry(preflight, node);
    if (preflight->frame_count == preflight->frame_capacity)
        mir_ast_preflight_grow_frames(preflight);
    frame = &preflight->frames[preflight->frame_count++];
    frame->node = node;
    frame->next_child = 0;
    frame->checked = 0;
    return 1;
}

static void mir_ast_preflight_complete_top(
    struct MirAstPreflight *preflight)
{
    const struct AstNode *node =
        preflight->frames[preflight->frame_count - 1].node;
    struct MirAstPreflightEntry *entry =
        mir_ast_preflight_find_entry(preflight, node);

    if (entry == NULL)
        fatal("internal MIR AST preflight state");
    entry->state = MIR_AST_PREFLIGHT_COMPLETE;
    --preflight->frame_count;
}

static int mir_ast_preflight_contains(
    const struct MirAstPreflight *preflight, const struct AstNode *node)
{
    const struct MirAstPreflightEntry *entry;

    if (preflight == NULL || node == NULL)
        return 0;
    entry = mir_ast_preflight_find_entry(preflight, node);
    return entry != NULL && entry->state == MIR_AST_PREFLIGHT_COMPLETE;
}

static int mir_expr_ast_node_is_complete(const struct AstNode *node)
{
    if (!mir_expr_list_metadata_is_valid(node))
        return 0;
    switch (node->kind) {
    case AST_INT_LIT:
    case AST_FLOAT_LIT:
    case AST_SIZEOF_TYPE:
        return 1;
    case AST_STR_LIT:
        return node->str_index >= 0 || node->sval != NULL;
    case AST_IDENT:
        return node->sval != NULL || node->sym != NULL;
    case AST_CALL:
        return mir_call_ast_is_complete(node);
    case AST_MEMBER:
        return (node->op == '.' || node->op == TOK_ARROW) &&
               node->sval != NULL;
    case AST_UNARY:
        return mir_unary_operator_is_supported(node->op);
    case AST_POSTFIX:
        return node->op == TOK_INC || node->op == TOK_DEC;
    case AST_BINARY:
        return mir_binary_operator_is_supported(node->op);
    case AST_ASSIGN:
        return mir_assignment_operator_is_supported(node->op);
    case AST_CAST:
        return node->type != 0;
    case AST_COMPOUND_LITERAL:
        return node->sym != NULL;
    default:
        return 1;
    }
}

static int mir_expr_ast_child(const struct AstNode *node, size_t index,
                              const struct AstNode **child)
{
    switch (node->kind) {
    case AST_CALL:
        if (index == 0) {
            *child = node->a;
            return 1;
        }
        --index;
        if (index < (size_t)node->list_len) {
            *child = node->list[index];
            return 1;
        }
        return 0;
    case AST_INDEX:
    case AST_LOGAND:
    case AST_LOGOR:
    case AST_BINARY:
    case AST_ASSIGN:
    case AST_COMMA:
    case AST_VA_START:
    case AST_VA_COPY:
        if (index < 2) {
            *child = index == 0 ? node->a : node->b;
            return 1;
        }
        return 0;
    case AST_COND:
        if (index < 3) {
            *child = index == 0 ? node->a :
                     index == 1 ? node->b : node->c;
            return 1;
        }
        return 0;
    case AST_MEMBER:
    case AST_UNARY:
    case AST_POSTFIX:
    case AST_CAST:
    case AST_SIZEOF_EXPR:
    case AST_VA_ARG:
    case AST_VA_END:
        if (index == 0) {
            *child = node->a;
            return 1;
        }
        return 0;
    default:
        return 0;
    }
}

static int mir_expr_ast_preflight(
    const struct AstNode *node, struct MirAstPreflight *preflight)
{
    const struct AstNode *child;
    int complete = 1;
    int pushed;

    mir_ast_preflight_init(preflight);
    if (mir_ast_preflight_push(preflight, node) <= 0)
        complete = 0;
    while (complete && preflight->frame_count > 0) {
        struct MirAstPreflightFrame *frame =
            &preflight->frames[preflight->frame_count - 1];

        if (!frame->checked) {
            if (!mir_expr_ast_node_is_complete(frame->node)) {
                complete = 0;
                break;
            }
            if (frame->node->kind == AST_UNARY &&
                frame->node->op == '&' && frame->node->a != NULL &&
                frame->node->a->kind == AST_IDENT) {
                struct Sym *symbol = mir_ident_symbol(frame->node->a);

                if (symbol != NULL && symbol->is_register) {
                    dcc_error_at(frame->node->file, frame->node->line, -1,
                                 "cannot take address of register object",
                                 mir_ident_name(frame->node->a));
                    complete = 0;
                    break;
                }
            }
            frame->checked = 1;
        }
        if (mir_expr_ast_child(frame->node, frame->next_child, &child)) {
            ++frame->next_child;
            pushed = mir_ast_preflight_push(preflight, child);
            if (pushed < 0)
                complete = 0;
        } else
            mir_ast_preflight_complete_top(preflight);
    }
    return complete;
}

static int mir_expr_ast_is_complete(const struct AstNode *node)
{
    struct MirAstPreflight preflight;
    int complete;

    if (mir_ast_preflight_contains(mir_active_ast_preflight, node))
        return 1;
    complete = mir_expr_ast_preflight(node, &preflight);
    mir_ast_preflight_dispose(&preflight);
    return complete;
}

static int mir_emit_opaque_expr(const struct AstNode *node)
{
    struct MirInsn *insn;
    int value = mir_new_value();

    insn = mir_emit(MIR_OPAQUE);
    insn->dst = value;
    insn->type = node->type;
    insn->immediate = node->kind;
    return value;
}

static int mir_lower_expr_impl(const struct AstNode *node);

static int mir_lower_aggregate_call_address(const struct AstNode *call,
                                            const struct Sym *temporary)
{
    struct MirAstPreflight preflight;
    struct MirAstPreflight *saved_preflight;
    int value;

    if (call == NULL || call->kind != AST_CALL)
        return -1;
    if (mir_ast_preflight_contains(mir_active_ast_preflight, call))
        return mir_lower_aggregate_call_address_impl(call, temporary);
    if (!mir_expr_ast_preflight(call, &preflight)) {
        mir_ast_preflight_dispose(&preflight);
        return mir_emit_opaque_expr(call);
    }
    saved_preflight = mir_active_ast_preflight;
    mir_active_ast_preflight = &preflight;
    value = mir_lower_aggregate_call_address_impl(call, temporary);
    mir_active_ast_preflight = saved_preflight;
    mir_ast_preflight_dispose(&preflight);
    return value;
}

/* Conversion target of the full expression about to be lowered: set by the
 * statement-level caller (return, initializer) and consumed once by the
 * outermost mir_lower_expr() so the sizeof demotion pass sees the real
 * consumer of the root value. */
static int mir_expr_root_target;
static int mir_expr_depth;

static int mir_lower_expr_with_consumer(const struct AstNode *node)
{
    const struct AstNode *saved_current = mir_lowering_expr_current;
    const struct AstNode *saved_parent = mir_lowering_expr_parent;
    int value;
    mir_lowering_expr_parent = saved_current;
    mir_lowering_expr_current = node;
    value = mir_lower_expr_impl(node);
    mir_lowering_expr_current = saved_current;
    mir_lowering_expr_parent = saved_parent;
    return value;
}

static int mir_lower_expr(const struct AstNode *node)
{
    struct MirAstPreflight preflight;
    struct MirAstPreflight *saved_preflight;
    int value;

    if (node == NULL)
        return -1;
    if (mir_expr_depth == 0) {
        int target = mir_expr_root_target;
        int owns_preflight =
            !mir_ast_preflight_contains(mir_active_ast_preflight, node);

        mir_expr_root_target = 0;
        /* sizeof refinement recursively walks children and resolves call
         * prototypes. Validate structure first, including lists and cycles,
         * then reuse this preflight while lowering the refined node types. */
        if (owns_preflight) {
            if (!mir_expr_ast_preflight(node, &preflight)) {
                mir_ast_preflight_dispose(&preflight);
                return mir_emit_opaque_expr(node);
            }
            saved_preflight = mir_active_ast_preflight;
            mir_active_ast_preflight = &preflight;
        }
        ast_sizeof_demote_expr(node, target);
        mir_expr_depth++;
        value = mir_lower_expr(node);
        mir_expr_depth--;
        if (owns_preflight) {
            mir_active_ast_preflight = saved_preflight;
            mir_ast_preflight_dispose(&preflight);
        }
        return value;
    }
    if (mir_ast_preflight_contains(mir_active_ast_preflight, node))
        return mir_lower_expr_with_consumer(node);
    if (!mir_expr_ast_preflight(node, &preflight)) {
        mir_ast_preflight_dispose(&preflight);
        return mir_emit_opaque_expr(node);
    }
    saved_preflight = mir_active_ast_preflight;
    mir_active_ast_preflight = &preflight;
    value = mir_lower_expr_with_consumer(node);
    mir_active_ast_preflight = saved_preflight;
    mir_ast_preflight_dispose(&preflight);
    return value;
}

static int mir_simple_unary_node(const struct AstNode *node)
{
    if (node == NULL)
        return 0;
    if (node->kind == AST_CAST)
        return 1;
    return node->kind == AST_UNARY && node->op != '*' && node->op != '&' &&
           node->op != TOK_INC && node->op != TOK_DEC;
}

static int mir_lower_simple_unary_chain(const struct AstNode *node)
{
    const struct AstNode *inline_nodes[32];
    const struct AstNode **nodes = inline_nodes;
    const struct AstNode *current = node;
    size_t capacity = 32;
    size_t count = 0;
    size_t index;
    int value;

    while (mir_simple_unary_node(current)) {
        if (count == capacity) {
            const struct AstNode **grown;
            size_t new_capacity;

            if (capacity > (size_t)-1 / 2)
                fatal("out of memory");
            new_capacity = capacity * 2;
            if (new_capacity > (size_t)-1 / sizeof(*grown))
                fatal("out of memory");
            grown = (const struct AstNode **)xmalloc(
                new_capacity * sizeof(*grown));
            memcpy(grown, nodes, count * sizeof(*grown));
            if (nodes != inline_nodes)
                free(nodes);
            nodes = grown;
            capacity = new_capacity;
        }
        nodes[count++] = current;
        current = current->a;
    }
    value = mir_lower_expr(current);
    for (index = count; index > 0; --index) {
        const struct AstNode *unary = nodes[index - 1];
        struct MirInsn *insn;
        int result = mir_new_value();

        if (unary->kind == AST_CAST)
            mir_type_untyped_widened_value(value, unary->type);
        insn = mir_emit(MIR_UNARY);
        insn->dst = result;
        insn->src1 = value;
        insn->type = unary->type;
        insn->immediate = unary->op;
        if (unary->kind == AST_CAST && type_ptr_depth(unary->type) > 0) {
            insn->has_pointer_qualifiers = 1;
            insn->pointee_volatile_mask = unary->pointee_volatile_mask;
        }
        value = result;
    }
    if (nodes != inline_nodes)
        free(nodes);
    return value;
}

static int mir_fold_new_scalar_constant(const struct AstNode *node, long *out)
{
    long old_value;
    const struct AstNode *operand;

    if (!ast_node_is_const(node) || ast_const_condition_fold(node, &old_value) ||
        !ast_const_scalar_fold(node, out))
        return 0;
    if (node->kind == AST_LOGAND || node->kind == AST_LOGOR)
        return 1;
    if (node->kind != AST_UNARY || node->a == NULL)
        return 0;
    operand = node->a;
    if (node->op == '!' && type_is_float(ast_expr_type_for_sizeof(operand)))
        return 1;
    if (operand->kind == AST_UNARY || operand->kind == AST_LOGAND ||
        operand->kind == AST_LOGOR)
        return 1;
    /* Direct ! of a float comparison was already accepted; keep its output. */
    return node->op != '!' && operand->kind == AST_BINARY &&
           is_cmp_op(operand->op) &&
           (type_is_float(ast_expr_type_for_sizeof(operand->a)) ||
            type_is_float(ast_expr_type_for_sizeof(operand->b)));
}

/* The callee still writes an aggregate result through a hidden pointer, so a
 * discarded call, optionally cast to void, needs scratch storage to write to. */
static int mir_lower_discarded_aggregate_call(const struct AstNode *node)
{
    struct Sym scratch;
    int type;
    int size;

    if (node != NULL && node->kind == AST_CAST && node->type == TYPE_VOID &&
        node->a != NULL && node->a->kind == AST_CALL)
        node = node->a;
    if (node == NULL || node->kind != AST_CALL)
        return 0;
    type = ast_expr_type_for_sizeof(node);
    if (!type_is_struct_object(type))
        return 0;
    size = type_size(type);
    memset(&scratch, 0, sizeof(scratch));
    if ((size & 1) != 0)
        ++size;
    mir.aggregate_temp_bytes += size;
    scratch.type = type;
    scratch.offset = -mir.local_bytes - mir.aggregate_temp_bytes;
    strcpy(scratch.name, "#miragg");
    (void)mir_lower_aggregate_call_address(node, &scratch);
    return 1;
}

/* Address of a struct value. A call result lands in a frame temporary
 * reserved here; a conditional yields whichever arm's address ran. */
static int mir_lower_struct_value_address(const struct AstNode *node)
{
    struct MirInsn *insn;
    struct Sym temporary;
    int then_exit;
    int else_exit;
    int false_label;
    int end_label;
    int condition;
    int true_value;
    int false_value;
    int value;
    int type;
    int size;

    if (node == NULL)
        return -1;
    if (node->kind == AST_COND) {
        const struct MirInsn *definition;
        int phi_type;

        false_label = mir_new_label();
        end_label = mir_new_label();
        condition = mir_lower_expr(node->a);
        insn = mir_emit(MIR_BRANCH_FALSE);
        insn->src1 = condition;
        insn->label = false_label;
        true_value = mir_lower_struct_value_address(node->b);
        mir_emit_label(then_exit = mir_new_label());
        mir_emit_jump(end_label);
        mir_emit_label(false_label);
        false_value = mir_lower_struct_value_address(node->c);
        mir_emit_label(else_exit = mir_new_label());
        mir_emit_label(end_label);
        if (true_value < 0 || false_value < 0)
            return -1;
        definition = mir_definition(true_value);
        phi_type = definition != NULL ? definition->type
                                      : type_add_ptr(node->type);
        value = mir_new_value();
        insn = mir_emit(MIR_PHI);
        insn->dst = value;
        insn->src1 = true_value;
        insn->src2 = false_value;
        insn->phi_pred1 = then_exit;
        insn->phi_pred2 = else_exit;
        insn->type = phi_type;
        return value;
    }
    if (node->kind == AST_COMMA) {
        if (!mir_lower_discarded_aggregate_call(node->a))
            (void)mir_lower_expr(node->a);
        return mir_lower_struct_value_address(node->b);
    }
    if (node->kind != AST_CALL)
        return mir_lower_expr(node);
    type = ast_expr_type_for_sizeof(node);
    if (!type_is_struct_object(type))
        return mir_lower_expr(node);
    size = type_size(type);
    memset(&temporary, 0, sizeof(temporary));
    if ((size & 1) != 0)
        ++size;
    mir.aggregate_temp_bytes += size;
    temporary.type = type;
    temporary.offset = -mir.local_bytes - mir.aggregate_temp_bytes;
    strcpy(temporary.name, "#miragg");
    return mir_lower_aggregate_call_address(node, &temporary);
}

/* A va_list cursor that is a frame local or parameter keeps the dedicated
 * MIR_VA_* instructions, which address it directly in the frame. Every other
 * cursor (`*q`, `s.ap`, `aps[i]`, a global) is read and written as an
 * ordinary pointer word. */
static struct Sym *mir_va_plain_cursor(const struct AstNode *cursor)
{
    struct Sym *symbol;

    if (cursor == NULL || cursor->kind != AST_IDENT)
        return NULL;
    symbol = mir_ident_symbol(cursor);
    if (symbol == NULL || symbol->is_array ||
        (symbol->storage != SC_LOCAL && symbol->storage != SC_PARAM))
        return NULL;
    return symbol;
}

static int mir_va_cursor_type(const struct AstNode *cursor)
{
    int type = mir_lvalue_type(cursor);

    return type_ptr_depth(type) == 1 ? type : (TYPE_CHAR | TYPE_PTR);
}

/* Address of a cursor that is not a plain frame local, evaluated once; -1 for
 * a plain one. A global is read through its address: a MIR_LOAD of it could
 * be rematerialised after the cursor store. */
static int mir_va_cursor_address(const struct AstNode *cursor)
{
    if (mir_va_plain_cursor(cursor) != NULL)
        return -1;
    return mir_lower_lvalue_address(cursor);
}

static int mir_va_cursor_load(const struct AstNode *cursor, int address,
                              int type)
{
    if (mir_va_plain_cursor(cursor) != NULL)
        return mir_lower_expr(cursor);
    return mir_emit_pointer_word_load(address, type);
}

static void mir_va_cursor_store(const struct AstNode *cursor, int address,
                                int type, int value)
{
    struct MirInsn *insn;

    if (mir_va_plain_cursor(cursor) != NULL) {
        mir_emit_ident_store(cursor, value);
        return;
    }
    insn = mir_emit(MIR_STORE_INDIRECT);
    insn->src1 = address;
    insn->src2 = value;
    insn->type = type;
    insn->memory_size = 2;
}

static int mir_va_advance(int cursor_value, int type, long step)
{
    struct MirInsn *insn;
    int amount = mir_new_value();
    int next = mir_new_value();

    insn = mir_emit(MIR_CONST);
    insn->dst = amount;
    insn->type = type;
    insn->immediate = step;
    insn = mir_emit(MIR_BINARY);
    insn->dst = next;
    insn->src1 = cursor_value;
    insn->src2 = amount;
    insn->type = type;
    insn->secondary_offset = type;
    insn->immediate = '+';
    return next;
}

/* Lowers va_start, va_arg, va_end and va_copy. An aggregate va_arg yields
 * the address of its argument slot, read in place as every aggregate value is
 * consumed; the caller pushes a struct byte-exact, padded to a word only when
 * it is a single byte. Returns -1 when the operands cannot be lowered. */
static int mir_lower_va_builtin(const struct AstNode *node)
{
    struct MirInsn *insn;
    struct Sym *plain = mir_va_plain_cursor(node->a);
    int cursor_type;
    int address;
    int current;
    int slot;
    int value;
    int size;

    if (node->kind == AST_VA_COPY) {
        int source_address;
        int dest_address;

        cursor_type = mir_va_cursor_type(node->a);
        source_address = mir_va_cursor_address(node->b);
        if (mir_va_plain_cursor(node->b) == NULL && source_address < 0)
            return -1;
        value = mir_va_cursor_load(node->b, source_address, cursor_type);
        dest_address = mir_va_cursor_address(node->a);
        if (mir_va_plain_cursor(node->a) == NULL && dest_address < 0)
            return -1;
        mir_va_cursor_store(node->a, dest_address, cursor_type, value);
        return value;
    }
    if (node->kind == AST_VA_START) {
        struct Sym *last = node->b != NULL && node->b->kind == AST_IDENT
            ? mir_ident_symbol(node->b) : NULL;

        if (last == NULL)
            return -1;
        size = type_size(last->type);
        if (size < 2)
            size = 2;
        if (plain != NULL) {
            value = mir_new_value();
            insn = mir_emit(MIR_VA_START);
            insn->dst = value;
            insn->type = TYPE_INT;
            insn->immediate = plain->offset;
            insn->secondary_offset = last->offset + size;
            mir_copy_name(insn->name, plain->name);
            return value;
        }
        cursor_type = mir_va_cursor_type(node->a);
        address = mir_va_cursor_address(node->a);
        if (address < 0)
            return -1;
        current = mir_lower_lvalue_address(node->b);
        if (current < 0)
            return -1;
        value = mir_va_advance(current, cursor_type, size);
        mir_va_cursor_store(node->a, address, cursor_type, value);
        return value;
    }
    if (node->kind == AST_VA_END) {
        if (plain != NULL) {
            value = mir_new_value();
            insn = mir_emit(MIR_VA_END);
            insn->dst = value;
            insn->type = TYPE_INT;
            insn->immediate = plain->offset;
            mir_copy_name(insn->name, plain->name);
            return value;
        }
        return mir_va_cursor_address(node->a);
    }

    size = type_size(node->type);
    if (size < 2)
        size = 2;
    if (plain != NULL && !type_is_struct_object(node->type)) {
        value = mir_new_value();
        insn = mir_emit(MIR_VA_ARG);
        insn->dst = value;
        insn->type = node->type;
        insn->immediate = plain->offset;
        insn->secondary_offset = size;
        insn->object = mir_get_object(plain, plain->name);
        mir_copy_name(insn->name, plain->name);
        return value;
    }
    cursor_type = mir_va_cursor_type(node->a);
    address = mir_va_cursor_address(node->a);
    if (mir_va_plain_cursor(node->a) == NULL && address < 0)
        return -1;
    current = mir_va_cursor_load(node->a, address, cursor_type);
    mir_va_cursor_store(node->a, address, cursor_type,
                        mir_va_advance(current, cursor_type, size));
    if (type_is_struct_object(node->type))
        return current;
    if (type_ptr_depth(node->type) > 0 && type_size(node->type) == 2)
        return mir_emit_pointer_word_load(current, node->type);
    /* The cursor is a char *; the load must read the whole object, so view
     * the slot as a pointer to the fetched type. The conversion can grow the
     * instruction array, so it is lowered before the load is emitted. */
    slot = mir_lower_conversion(current, type_add_ptr(node->type));
    value = mir_new_value();
    insn = mir_emit(MIR_LOAD_INDIRECT);
    insn->dst = value;
    insn->src1 = slot;
    insn->type = node->type;
    mir_set_node_memory(insn, node);
    return value;
}

static int mir_lower_expr_impl(const struct AstNode *node)
{
    struct MirInsn *insn;
    int left;
    int right;
    int value;
    int false_label;
    int end_label;
    int true_value;
    int false_value;
    int true_label;
    int rhs_label;
    int rhs_end_label;
    int then_exit_label;
    int else_exit_label;
    int i;

    /* The new float logical/unary admission proofs have integer results.
     * Materialize them like literal neighbors, keeping old fold/compare paths. */
    {
        long constant;
        if (mir_fold_new_scalar_constant(node, &constant)) {
            value = mir_new_value();
            insn = mir_emit(MIR_CONST);
            insn->dst = value;
            insn->type = node->type;
            insn->immediate = constant;
            return value;
        }
    }

    switch (node->kind) {
    case AST_INT_LIT:
        value = mir_new_value();
        insn = mir_emit(MIR_CONST);
        insn->dst = value;
        insn->type = node->type;
        insn->immediate = node->ival;
        return value;
    case AST_FLOAT_LIT:
        value = mir_new_value();
        insn = mir_emit(MIR_FLOAT_CONST);
        insn->dst = value;
        insn->type = node->type;
        insn->immediate = (long)node->uval;
        return value;
    case AST_STR_LIT:
        value = mir_new_value();
        insn = mir_emit(MIR_STRING_ADDRESS);
        insn->dst = value;
        insn->type = node->type;
        insn->immediate = node->str_index >= 0
            ? node->str_index
            : add_string_ex(node->sval, (int)node->uval, (int)node->ival);
        return value;
    case AST_SIZEOF_TYPE:
        value = mir_new_value();
        insn = mir_emit(MIR_CONST);
        insn->dst = value;
        insn->type = node->type;
        insn->immediate = node->ival;
        return value;
    case AST_SIZEOF_EXPR:
        {
            struct Sym *vla = ast_sizeof_whole_vla_sym(node->a);
            int unreplayed = mir_sizeof_operand_unreplayed(node->a);
            value = mir_new_value();
            if (vla != NULL && vla->vla_size_offset != 0) {
                insn = mir_emit(MIR_VLA_SIZE);
                insn->immediate = vla->vla_size_offset;
                if (node->a->kind == AST_IDENT)
                    mir_copy_ident_name(insn->name, node->a, vla->name);
                else
                    mir_copy_name(insn->name, vla->name);
                mir_symname_size_note(value, "S2e4.vlasize_symname");
            } else if (node->a != NULL && node->a->kind == AST_IDENT) {
                insn = mir_emit(MIR_VLA_SIZE);
                insn->memory_flags |= 8;
                /* A nested-block local's declaration span has not been
                 * replayed yet, so its symbol is unknown here; flag 16 lets
                 * the deferred fix-up take the declared object size. */
                if (mir_ident_metadata_symbol(node->a) == NULL)
                    insn->memory_flags |= 16;
                insn->secondary_offset = ast_sizeof_expr_value(node->a);
                mir_copy_ident_name(insn->name, node->a, node->a->sval);
            } else if (node->a != NULL && node->a->kind == AST_INDEX) {
                int depth = 0;
                struct Sym *root = mir_index_root(node->a, &depth);
                const struct AstNode *base = node->a;
                while (base != NULL && base->kind == AST_INDEX)
                    base = base->a;
                insn = mir_emit(MIR_VLA_SIZE);
                insn->memory_flags |= 8;
                insn->secondary_offset = ast_sizeof_expr_value(node->a);
                insn->bit_width = depth;
                if (base != NULL && base->kind == AST_IDENT)
                    mir_copy_ident_name(insn->name, base,
                                        root != NULL ? root->name : mir_ident_name(base));
                else if (root != NULL)
                    mir_copy_name(insn->name, root->name);
                if (root != NULL)
                    mir_symname_size_note(value, "S2e4.vlasize_root_symname");
            } else if (unreplayed) {
                /* The operand derives from an unreplayed nested-block local
                 * (member, dereference, ...): its type is unknown until the
                 * metadata walk, so defer like the other shapes. */
                insn = mir_emit(MIR_VLA_SIZE);
                insn->memory_flags |= 8;
                insn->secondary_offset = ast_sizeof_expr_value(node->a);
            } else {
                insn = mir_emit(MIR_CONST);
                insn->immediate = ast_sizeof_expr_value(node->a);
            }
            if (unreplayed && insn->opcode == MIR_VLA_SIZE &&
                (insn->memory_flags & 8) != 0)
                mir_register_deferred_sizeof(insn, node);
            insn->dst = value;
            insn->type = node->type;
            return value;
        }
    case AST_IDENT:
        {
            const char *name = mir_ident_name(node);
            struct Sym *symbol = mir_ident_symbol(node);
            const struct Sym *metadata = mir_ident_metadata_symbol(node);
            int enum_index;
        if (!strcmp(name, "stdin") || !strcmp(name, "stdout") ||
            !strcmp(name, "stderr")) {
            value = mir_new_value();
            insn = mir_emit(MIR_CONST);
            insn->dst = value;
            insn->type = TYPE_INT;
            insn->immediate = !strcmp(name, "stdin") ? 0
                : !strcmp(name, "stdout") ? 1 : 2;
            return value;
        }
        enum_index = node->sval != NULL ? ast_ident_enum_index(node) : -1;
        if (symbol == NULL && enum_index >= 0) {
            value = mir_new_value();
            insn = mir_emit(MIR_CONST);
            insn->dst = value;
            insn->type = TYPE_INT;
            insn->immediate = enum_const_values[enum_index];
            return value;
        }
        /* A block local that is not replayed yet is described by its bound
         * declaration, with mir_view_usable()'s exception for a byte. */
        if (metadata == NULL) {
            const struct AstBoundDecl *bound = ast_bind_decl(node->decl_id);

            if (bound != NULL && (bound->view.is_array || node->hidden_sym == NULL ||
                                  type_size(bound->view.type) != 1))
                metadata = &bound->view;
        }
        value = mir_new_value();
        insn = mir_emit(metadata != NULL &&
                ((metadata->is_array && !metadata->is_vla) ||
             type_is_struct_object(metadata->type) ||
             metadata->storage == SC_FUNC)
                ? MIR_ADDRESS : MIR_LOAD);
        insn->dst = value;
        insn->type = insn->opcode == MIR_ADDRESS
            ? type_add_ptr(metadata != NULL ? metadata->type : node->type)
            : metadata != NULL && metadata->is_vla
            ? type_add_ptr(metadata->type)
            : metadata != NULL ? metadata->type : node->type;
        mir_copy_ident_name(insn->name, node, name);
        insn->inline_temp_id = mir_current_inline_temp_id(insn->name);
        insn->object = node->bound_global ? -1 : mir_get_object(symbol, name);
        /* Qualified and ordinary names may refer to the same global. Keep
         * these loads outside object forwarding, including nonvolatile ones. */
        if (node->bound_global) insn->memory_flags |= 1;
        return value;
        }
    case AST_INDEX:
        {
        int element_type = node->type;
        int row_pointer_type;
        int deferred_element;
        struct Sym *array_symbol = node->a != NULL &&
                       node->a->kind == AST_IDENT
            ? (node->a->sym != NULL ? node->a->sym
                        : mir_ident_metadata_symbol(node->a))
            : NULL;
        left = mir_lower_lvalue_address(node);
        if (left < 0)
            break;
        if (ast_index_array_row_ptr_type(node, &row_pointer_type)) {
            struct MirInsn *address_definition = mir_mutable_definition(left);
            if (address_definition != NULL)
                address_definition->type = row_pointer_type;
            return left;
        }
        if (array_symbol != NULL && array_symbol->is_array)
            element_type = array_symbol->type;
        else if (mir_index_base_hidden(node) ||
                 !ast_index_composite_elem_type(node, &element_type)) {
            const struct MirInsn *address_definition =
                mir_mutable_definition(left);
            if (address_definition != NULL &&
                type_ptr_depth(address_definition->type) > 0)
                element_type = type_decay_ptr(address_definition->type);
        }
        deferred_element = mir_index_base_hidden(node) &&
                           mir_index_pending_base_load(left);
        if (!deferred_element &&
            (mir_index_result_is_array(node) ||
             type_is_struct_object(element_type)))
            return left;
        value = mir_new_value();
        insn = mir_emit(MIR_LOAD_INDIRECT);
        insn->deferred_operand_types = deferred_element;
        insn->dst = value;
        insn->src1 = left;
        insn->type = element_type;
        mir_set_node_memory(insn, node);
        insn->memory_size = type_size(element_type);
        if (mir_index_rows_unknown(node))
            insn->memory_flags |= MIR_MEMORY_FLAG_SUBSCRIPT_VALUE;
        return value;
        }
    case AST_MEMBER:
        {
            struct FieldDef *field = mir_member_field(node);
            left = mir_lower_lvalue_address(node);
            if (left < 0)
                break;
            if (field != NULL &&
                (field->is_array || type_is_struct_object(field->type)))
                return left;
            value = mir_new_value();
            insn = mir_emit(MIR_LOAD_INDIRECT);
            insn->dst = value;
            insn->src1 = left;
            insn->type = field != NULL ? field->type : node->type;
            mir_copy_name(insn->name, node->sval);
            if (field != NULL)
                mir_set_field_memory(insn, field);
            else
                insn->memory_flags |= 8;
            return value;
        }
    case AST_COMPOUND_LITERAL:
        left = mir_lower_lvalue_address(node);
        if (left < 0)
            break;
        if (node->sym->is_array)
            return left;
        if (type_ptr_depth(node->type) == 0 &&
            type_is_struct_object(node->type))
            return left;
        value = mir_new_value();
        insn = mir_emit(MIR_LOAD_INDIRECT);
        insn->dst = value;
        insn->src1 = left;
        insn->type = node->type;
        mir_set_node_memory(insn, node);
        return value;
    case AST_CAST:
    case AST_UNARY:
        /* Newly admitted nested float constants must retain the literal
         * candidate's frameless output, not leave redundant unary MIR nodes.
         * Keep the existing single-literal, identifier and cast paths intact. */
        if (node->kind == AST_UNARY && (node->op == '+' || node->op == '-') &&
            type_is_float(node->type) && node->a != NULL &&
            (node->a->kind == AST_UNARY || node->a->kind == AST_BINARY) &&
            ast_node_is_const(node->a)) {
            union { float f; unsigned char b[4]; } folded;
            if (ast_const_float_fold(node, &folded.f)) {
                value = mir_new_value();
                insn = mir_emit(MIR_FLOAT_CONST);
                insn->dst = value;
                insn->type = node->type;
                insn->immediate = (long)(((unsigned long)folded.b[0]) |
                    ((unsigned long)folded.b[1] << 8) |
                    ((unsigned long)folded.b[2] << 16) |
                    ((unsigned long)folded.b[3] << 24));
                return value;
            }
        }
        if (node->op == TOK_INC || node->op == TOK_DEC) {
            value = mir_lower_incdec(node->a, node->op, 0,
                                     node != mir_discarded_expr);
            if (value >= 0)
                return value;
            /* The unary chain below would lower this same node again. */
            break;
        }
        if (node->kind == AST_UNARY && node->op == '&') {
            value = mir_lower_lvalue_address(node->a);
            if (value >= 0) {
                struct MirInsn *address = mir_mutable_definition(value);
                if (address != NULL)
                    address->memory_flags |= 1024;
                return value;
            }
            break;
        }
        if (node->kind == AST_UNARY && node->op == '*') {
            int pointer_type;
            int no_deref;
            int dereferenced_type = node->type;
            int dereference_depth = 0;
            struct Sym *pointer_array = mir_pointer_array_root(
                node->a, &dereference_depth);
            if (ast_row_is_object(node) && node->a != NULL &&
                node->a->row_ndims != 0 && !node->a->row_object) {
                value = mir_lower_expr(node->a);
                insn = mir_mutable_definition(value);
                if (insn != NULL)
                    insn->type = type_add_ptr(node->row_type);
                return value;
            }
            if (pointer_array != NULL &&
                mir_pointer_array_dim_count(pointer_array) > dereference_depth) {
                value = mir_lower_expr(node->a);
                insn = mir_mutable_definition(value);
                if (insn != NULL)
                    insn->type = type_add_ptr(type_decay_ptr(
                        pointer_array->type));
                return value;
            }
            if (ast_pointer_expr_type(node, &pointer_type, &no_deref)) {
                if (no_deref)
                    return mir_lower_expr(node->a);
                dereferenced_type = pointer_type;
            }
            left = mir_lower_lvalue_address(node);
            if (left < 0)
                break;
            if (type_ptr_depth(dereferenced_type) == 0 &&
                type_is_struct_object(dereferenced_type))
                return left;
            value = mir_new_value();
            insn = mir_emit(MIR_LOAD_INDIRECT);
            insn->dst = value;
            insn->src1 = left;
            insn->type = dereferenced_type;
            mir_set_node_memory(insn, node);
            insn->memory_size = type_size(dereferenced_type);
            return value;
        }
        return mir_lower_simple_unary_chain(node);
    case AST_POSTFIX:
        if (node->op == TOK_INC || node->op == TOK_DEC) {
            value = mir_lower_incdec(node->a, node->op, 1,
                                     node != mir_discarded_expr);
            if (value >= 0)
                return value;
        }
        break;
    case AST_BINARY:
        {
        int left_pointer_type = 0;
        int right_pointer_type = 0;
        int left_no_deref = 0;
        int right_no_deref = 0;
        int left_is_pointer = ast_pointer_expr_type(
            node->a, &left_pointer_type, &left_no_deref);
        int right_is_pointer = ast_pointer_expr_type(
            node->b, &right_pointer_type, &right_no_deref);
        left = mir_lower_expr(node->a);
        /* A byte element of a nested declaration widens as it is loaded; the
         * exact kernels expect a function-level one to widen after the right
         * operand. */
        if (node->operand_type != 0 && !left_is_pointer && !right_is_pointer &&
            node->a->kind == AST_INDEX && node->a->a->decl_id != 0 &&
            type_size(ast_expr_type_for_sizeof(node->a)) == 1)
            left = mir_lower_conversion(left, node->operand_type);
        right = mir_lower_expr(node->b);
        if (!left_is_pointer) {
            const struct MirInsn *definition = mir_mutable_definition(left);
            if (definition != NULL && type_ptr_depth(definition->type) > 0) {
                left_is_pointer = 1;
                left_pointer_type = definition->type;
            }
        }
        if (!right_is_pointer) {
            const struct MirInsn *definition = mir_mutable_definition(right);
            if (definition != NULL && type_ptr_depth(definition->type) > 0) {
                right_is_pointer = 1;
                right_pointer_type = definition->type;
            }
        }
        if (node->op == '-') {
            int left_bound = ast_bound_pointer_type(node->a);
            int right_bound = ast_bound_pointer_type(node->b);

            /* A difference is an integer, scaled by neither operand. */
            if ((left_is_pointer || left_bound != 0) &&
                (right_is_pointer || right_bound != 0)) {
                if (!left_is_pointer)
                    left_pointer_type = left_bound;
                left_is_pointer = right_is_pointer = 1;
            }
        }
        if ((node->op == '+' || node->op == '-') && node->a != NULL &&
            left_is_pointer && !right_is_pointer) {
            int stride = mir_pointer_arithmetic_stride(node->a);
            const struct MirInsn *pointer_definition =
                mir_mutable_definition(left);
            const struct MirInsn *offset_definition = mir_definition(right);
            if (stride <= 1 && pointer_definition != NULL &&
                type_ptr_depth(pointer_definition->type) > 0) {
                int typed_stride = type_index_elem_size(
                    pointer_definition->type);
                if (typed_stride > stride)
                    stride = typed_stride;
            }
            /* Address arithmetic uses the low word of a long offset.
             * Narrow before scaling so type repair keeps the product a word. */
            if (stride > 1 && offset_definition != NULL &&
                type_is_long(offset_definition->type))
                right = mir_lower_conversion(right, TYPE_INT);
            if (stride > 1) {
                int scale = mir_new_value();
                int scaled = mir_new_value();
                insn = mir_emit(MIR_CONST);
                insn->dst = scale;
                insn->type = TYPE_INT;
                insn->immediate = stride;
                insn = mir_emit(MIR_BINARY);
                insn->dst = scaled;
                insn->src1 = right;
                insn->src2 = scale;
                insn->type = TYPE_INT;
                insn->secondary_offset = TYPE_INT;
                insn->immediate = '*';
                insn->pointer_offset_scale = 1;
                right = scaled;
            }
        } else if (node->op == '+' && node->b != NULL &&
                   right_is_pointer && !left_is_pointer) {
            int stride = mir_pointer_arithmetic_stride(node->b);
            const struct MirInsn *pointer_definition =
                mir_mutable_definition(right);
            const struct MirInsn *offset_definition = mir_definition(left);
            if (stride <= 1 && pointer_definition != NULL &&
                type_ptr_depth(pointer_definition->type) > 0) {
                int typed_stride = type_index_elem_size(
                    pointer_definition->type);
                if (typed_stride > stride)
                    stride = typed_stride;
            }
            if (offset_definition != NULL &&
                type_is_long(offset_definition->type)) {
                if (stride > 1)
                    left = mir_lower_conversion(left, TYPE_INT);
                else {
                    int offset = left;

                    left = right;
                    right = offset;
                    left_is_pointer = 1;
                    right_is_pointer = 0;
                    left_pointer_type = right_pointer_type;
                }
            }
            if (stride > 1) {
                int scale = mir_new_value();
                int scaled = mir_new_value();
                insn = mir_emit(MIR_CONST);
                insn->dst = scale;
                insn->type = TYPE_INT;
                insn->immediate = stride;
                insn = mir_emit(MIR_BINARY);
                insn->dst = scaled;
                insn->src1 = left;
                insn->src2 = scale;
                insn->type = TYPE_INT;
                insn->secondary_offset = TYPE_INT;
                insn->immediate = '*';
                insn->pointer_offset_scale = 1;
                left = right;
                right = scaled;
            }
        }
        if (node->operand_type != 0 &&
            !left_is_pointer && !right_is_pointer) {
            int converted = mir_lower_conversion(left, node->operand_type);
            /* A deferred-type binary's conversions target an assumed type;
             * mark them so repair retypes them with the operation. */
            if (node->deferred_types && converted != left)
                mir_mutable_definition(converted)->deferred_operand_types = 1;
            left = converted;
            if (node->op != TOK_SHL && node->op != TOK_SHR) {
                converted = mir_lower_conversion(right, node->operand_type);
                if (node->deferred_types && converted != right)
                    mir_mutable_definition(converted)->deferred_operand_types = 1;
                right = converted;
            } else
                right = mir_lower_shift_count(right, node->operand_type);
        }
        if (!left_is_pointer && !right_is_pointer) {
            struct MirInsn *left_definition = mir_mutable_definition(left);
            struct MirInsn *right_definition = mir_mutable_definition(right);
            long folded;
            int is_compare_op = node->op == TOK_EQ || node->op == TOK_NE ||
                                 node->op == '<' || node->op == '>' ||
                                 node->op == TOK_LE || node->op == TOK_GE;
            int fold_type = node->operand_type != 0
                                ? node->operand_type
                                : node->type != 0
                                      ? node->type
                                      : ast_expr_type_for_sizeof(node);
            if (left_definition != NULL && right_definition != NULL &&
                left_definition->opcode == MIR_CONST &&
                right_definition->opcode == MIR_CONST &&
                (is_compare_op
                     ? mir_fold_constant_compare(
                           node->op, left_definition->immediate,
                           right_definition->immediate, fold_type, &folded)
                     : mir_fold_constant_binary(
                           node->op, left_definition->immediate,
                           right_definition->immediate, fold_type,
                           &folded))) {
                /* A literal constant value id can be shared by more than
                 * one consumer (e.g. the frontend's constant-value
                 * caching), so only retire an operand's MIR_CONST to
                 * MIR_NOP when nothing else in the function still
                 * references it - otherwise leave it in place, still
                 * unused by this fold but available to its other
                 * consumer(s). Retiring genuinely dead ones avoids
                 * leaving unreferenced MIR_CONST instructions in the
                 * stream, which downstream backend-slot assignment does
                 * not expect and can mishandle. */
                if (mir_value_use_count(left) == 0) {
                    left_definition->opcode = MIR_NOP;
                    left_definition->dst = -1;
                }
                if (mir_value_use_count(right) == 0) {
                    right_definition->opcode = MIR_NOP;
                    right_definition->dst = -1;
                }
                value = mir_new_value();
                insn = mir_emit(MIR_CONST);
                insn->dst = value;
                insn->type = node->type != 0 ? node->type
                                              : ast_expr_type_for_sizeof(node);
                insn->immediate = folded;
                return value;
            }
        }
        value = mir_new_value();
        insn = mir_emit(MIR_BINARY);
        insn->dst = value;
        insn->src1 = left;
        insn->src2 = right;
        insn->type = left_is_pointer != right_is_pointer &&
                     (node->op == '+' || node->op == '-')
            ? (left_is_pointer ? left_pointer_type : right_pointer_type)
            : node->type != 0 ? node->type : ast_expr_type_for_sizeof(node);
        if (left_is_pointer != right_is_pointer &&
            (node->op == '+' || node->op == '-'))
            insn->secondary_offset = TYPE_INT;
        else if ((node->op == '<' || node->op == '>' ||
                  node->op == TOK_LE || node->op == TOK_GE ||
                  node->op == TOK_EQ || node->op == TOK_NE) &&
                 (left_is_pointer || right_is_pointer))
            insn->secondary_offset = left_is_pointer
                ? left_pointer_type : right_pointer_type;
        else
            insn->secondary_offset = node->operand_type != 0
                ? node->operand_type : insn->type;
        insn->immediate = node->op;
        insn->deferred_operand_types = node->deferred_types &&
                                       !left_is_pointer && !right_is_pointer;
        insn->deferred_pointer_difference =
            node->op == '-' &&
            (mir_difference_operand_deferred(node->a) ||
             mir_difference_operand_deferred(node->b));
        if (node->op == '-' && left_is_pointer && right_is_pointer) {
            int stride = mir_pointer_arithmetic_stride(node->a);
            if (stride <= 1)
                stride = type_index_elem_size(left_pointer_type);
            mir.has_pointer_difference = 1;
            if (stride > 1) {
                int divisor = mir_new_value();
                int difference = mir_new_value();
                insn->type = TYPE_INT;
                insn->secondary_offset = TYPE_INT;
                insn = mir_emit(MIR_CONST);
                insn->dst = divisor;
                insn->type = TYPE_INT;
                insn->immediate = stride;
                insn = mir_emit(MIR_BINARY);
                insn->dst = difference;
                insn->src1 = value;
                insn->src2 = divisor;
                insn->type = TYPE_INT;
                insn->secondary_offset = TYPE_INT;
                insn->immediate = '/';
                insn->pointer_difference_stride = 1;
                value = difference;
            }
        }
        return value;
        }
    case AST_LOGAND:
        /* Preserve C short-circuit semantics explicitly. The result is a
         * fresh boolean value merged from constants on the true and false
         * paths; the RHS is unreachable when the LHS is false. */
        false_label = mir_new_label();
        end_label = mir_new_label();
        true_label = mir_new_label();
        left = mir_lower_expr(node->a);
        insn = mir_emit(MIR_BRANCH_FALSE);
        insn->src1 = left;
        insn->label = false_label;
        right = mir_lower_expr(node->b);
        insn = mir_emit(MIR_BRANCH_FALSE);
        insn->src1 = right;
        insn->label = false_label;
        mir_emit_label(true_label);
        true_value = mir_new_value();
        insn = mir_emit(MIR_CONST);
        insn->dst = true_value;
        insn->type = node->type;
        insn->immediate = 1;
        mir_emit_jump(end_label);
        mir_emit_label(false_label);
        false_value = mir_new_value();
        insn = mir_emit(MIR_CONST);
        insn->dst = false_value;
        insn->type = node->type;
        insn->immediate = 0;
        mir_emit_label(end_label);
        value = mir_new_value();
        insn = mir_emit(MIR_PHI);
        insn->dst = value;
        insn->src1 = true_value;
        insn->src2 = false_value;
        insn->phi_pred1 = true_label;
        insn->phi_pred2 = false_label;
        insn->type = node->type;
        return value;
    case AST_LOGOR:
        /* Normalize the RHS in its own two-way region, then merge that value
         * with the short-circuit true path. Keeping the two merges separate
         * gives every two-input phi exact incoming-edge labels. */
        rhs_label = mir_new_label();
        true_label = mir_new_label();
        false_label = mir_new_label();
        rhs_end_label = mir_new_label();
        end_label = mir_new_label();
        left = mir_lower_expr(node->a);
        insn = mir_emit(MIR_BRANCH_FALSE);
        insn->src1 = left;
        insn->label = rhs_label;
        mir_emit_label(true_label);
        true_value = mir_new_value();
        insn = mir_emit(MIR_CONST);
        insn->dst = true_value;
        insn->type = node->type;
        insn->immediate = 1;
        mir_emit_jump(end_label);
        mir_emit_label(rhs_label);
        right = mir_lower_expr(node->b);
        insn = mir_emit(MIR_BRANCH_FALSE);
        insn->src1 = right;
        insn->label = false_label;
        mir_emit_label(then_exit_label = mir_new_label());
        left = mir_new_value();
        insn = mir_emit(MIR_CONST);
        insn->dst = left;
        insn->type = node->type;
        insn->immediate = 1;
        mir_emit_jump(rhs_end_label);
        mir_emit_label(false_label);
        false_value = mir_new_value();
        insn = mir_emit(MIR_CONST);
        insn->dst = false_value;
        insn->type = node->type;
        insn->immediate = 0;
        mir_emit_label(rhs_end_label);
        right = mir_new_value();
        insn = mir_emit(MIR_PHI);
        insn->dst = right;
        insn->src1 = left;
        insn->src2 = false_value;
        insn->phi_pred1 = then_exit_label;
        insn->phi_pred2 = false_label;
        insn->type = node->type;
        mir_emit_label(else_exit_label = mir_new_label());
        mir_emit_jump(end_label);
        mir_emit_label(end_label);
        value = mir_new_value();
        insn = mir_emit(MIR_PHI);
        insn->dst = value;
        insn->src1 = true_value;
        insn->src2 = right;
        insn->phi_pred1 = true_label;
        insn->phi_pred2 = else_exit_label;
        insn->type = node->type;
        return value;
    case AST_COND:
        {
        int conditional_type = node->type;
        int true_pointer_type;
        int false_pointer_type;
        int no_deref;
        int deferred;
        if (type_is_struct_object(conditional_type)) {
            if (node->deferred_types)
                break;
            return mir_lower_struct_value_address(node);
        }
        if (ast_pointer_expr_type(node->b, &true_pointer_type, &no_deref) &&
            ast_pointer_expr_type(node->c, &false_pointer_type, &no_deref) &&
            type_ptr_depth(true_pointer_type) > 0 &&
            type_ptr_depth(false_pointer_type) > 0)
            conditional_type = true_pointer_type;
        deferred = node->deferred_types &&
                   type_ptr_depth(conditional_type) == 0 &&
                   !type_is_float(conditional_type) &&
                   (conditional_type & 15) != TYPE_VOID;
        false_label = mir_new_label();
        end_label = mir_new_label();
        left = mir_lower_expr(node->a);
        insn = mir_emit(MIR_BRANCH_FALSE);
        insn->src1 = left;
        insn->label = false_label;
        true_value = mir_lower_expr(node->b);
        true_value = deferred
            ? mir_lower_deferred_arm(true_value, conditional_type)
            : mir_lower_conversion(true_value, conditional_type);
        mir_emit_label(then_exit_label = mir_new_label());
        mir_emit_jump(end_label);
        mir_emit_label(false_label);
        false_value = mir_lower_expr(node->c);
        false_value = deferred
            ? mir_lower_deferred_arm(false_value, conditional_type)
            : mir_lower_conversion(false_value, conditional_type);
        mir_emit_label(else_exit_label = mir_new_label());
        mir_emit_label(end_label);
        if ((conditional_type & 15) == TYPE_VOID &&
            type_ptr_depth(conditional_type) == 0)
            return -1;
        value = mir_new_value();
        insn = mir_emit(MIR_PHI);
        insn->dst = value;
        insn->src1 = true_value;
        insn->src2 = false_value;
        insn->phi_pred1 = then_exit_label;
        insn->phi_pred2 = else_exit_label;
        insn->type = conditional_type;
        insn->deferred_operand_types = deferred;
        return value;
        }
    case AST_ASSIGN:
        {
        int assignment_type;
        if (node->a == NULL)
            break;
        assignment_type = mir_lvalue_type(node->a);
        if (type_is_struct_object(assignment_type)) {
            if (node->b != NULL && node->b->kind == AST_CALL &&
                node->a->kind == AST_IDENT) {
                struct Sym *destination_symbol =
                    node->a->sym != NULL && !node->a->sym->is_view
                    ? node->a->sym : find_sym(node->a->sval);
                /* The object of a block local that is not replayed yet is
                 * found by its name when the store is resolved. */
                if (destination_symbol == NULL ||
                    destination_symbol == node->a->hidden_sym) {
                    value = mir_lower_expr(node->b);
                    mir_emit_ident_store(node->a, value);
                    return value;
                }
                value = mir_lower_aggregate_call_address(node->b,
                                                          destination_symbol);
                if (value >= 0)
                    return value;
            }
            int destination = mir_lower_lvalue_address(node->a);
            int source = mir_lower_expr(node->b);
            if (destination < 0 || source < 0)
                break;
            insn = mir_emit(MIR_COPY_AGGREGATE);
            insn->src1 = destination;
            insn->src2 = source;
            insn->type = assignment_type;
            insn->memory_size = type_size(assignment_type);
            return destination;
        }
        if (node->a->kind == AST_MEMBER) {
            struct FieldDef *field = mir_member_field(node->a);
            int address;
            int target_type = mir_lvalue_type(node->a);
            address = mir_lower_lvalue_address(node->a);
            if (address < 0)
                break;
            if (node->op == '=') {
                const struct MirInsn *source;
                value = mir_lower_expr(node->b);
                source = mir_definition(value);
                /* A block-local base resolved during replay may already
                 * have the byte width that the deferred store will use. */
                if (node != mir_discarded_expr ||
                    node->a->a->kind != AST_IDENT || node->a->a->sym != NULL ||
                    type_size(target_type) != 1 ||
                    type_is_bool(target_type) || source == NULL ||
                    source->opcode != MIR_CONST || type_size(source->type) != 2)
                    value = mir_lower_conversion(value, target_type);
            } else {
                int binary_operator = mir_compound_binary_operator(node->op);
                if (binary_operator == 0)
                    break;
                left = mir_new_value();
                insn = mir_emit(MIR_LOAD_INDIRECT);
                insn->dst = left;
                insn->src1 = address;
                insn->type = node->a->type;
                /* High-bit-sensitive operations on a bit-field need its
                 * declared extraction signedness. */
                if (field != NULL &&
                    (field->bit_width == 0 ||
                     binary_operator == '/' || binary_operator == '%' ||
                     binary_operator == TOK_SHR))
                    insn->type = field->type;
                if (field != NULL)
                    mir_set_field_memory(insn, field);
                else
                    insn->memory_flags |= 8;
                right = mir_lower_expr(node->b);
                value = mir_lower_compound_value(
                    node->a, left, right, binary_operator, target_type,
                    node != mir_discarded_expr,
                    mir_compound_rhs_deferred(node->b));
            }
            /* A used value stored through a member that is not yet resolved
             * owes the member's narrowing; repair retypes this conversion
             * with the store once the field is known. */
            if (field == NULL && target_type == 0 &&
                node != mir_discarded_expr && value >= 0) {
                int narrowed = mir_new_value();
                insn = mir_emit(MIR_UNARY);
                insn->dst = narrowed;
                insn->src1 = value;
                insn->type = node->a->type;
                insn->immediate = 0;
                insn->memory_flags |= 2048;
                value = narrowed;
            }
            insn = mir_emit(MIR_STORE_INDIRECT);
            insn->src1 = address;
            insn->src2 = value;
            insn->type = field != NULL && field->bit_width == 0
                             ? field->type : node->a->type;
            insn->deferred_conversion_type =
                mir_deferred_conversion_type(value, target_type);
            mir_copy_name(insn->name, node->a->sval);
            if (field != NULL)
                mir_set_field_memory(insn, field);
            else
                insn->memory_flags |= 8;
            if (field != NULL && field->bit_width > 0)
                value = mir_reload_bitfield(address, field, target_type);
            return value;
        }
        if (node->a->kind == AST_INDEX ||
            (node->a->kind == AST_UNARY && node->a->op == '*')) {
            int address = mir_lower_lvalue_address(node->a);
            int target_type = mir_lvalue_type(node->a);
            const struct MirInsn *address_definition;
            int pointer_deferred;
            if (address < 0)
                break;
            address_definition = mir_mutable_definition(address);
            if (address_definition != NULL &&
                type_ptr_depth(address_definition->type) > 0)
                target_type = type_decay_ptr(address_definition->type);
            if (node->op == '=') {
                int converted;
                value = mir_lower_expr(node->b);
                converted = mir_lower_conversion(value, target_type);
                /* Flag 2048 marks a conversion to a target type that may
                 * still be an assumption (block-scoped pointer not yet
                 * typed); repair retargets it with the store. */
                if (converted != value)
                    mir_mutable_definition(converted)->memory_flags |= 2048;
                /* A used value owes the pointee's narrowing even when the
                 * assumed target needed none (`return *&b = 0x107;`). */
                else if (node != mir_discarded_expr &&
                         mir_compound_pointer_lhs_deferred(node->a) &&
                         mir_definition(value) != NULL) {
                    converted = mir_new_value();
                    insn = mir_emit(MIR_UNARY);
                    insn->dst = converted;
                    insn->src1 = value;
                    insn->type = target_type;
                    insn->immediate = 0;
                    insn->memory_flags |= 2048;
                }
                value = converted;
            } else {
                int binary_operator = mir_compound_binary_operator(node->op);
                if (binary_operator == 0)
                    break;
                left = mir_new_value();
                insn = mir_emit(MIR_LOAD_INDIRECT);
                insn->dst = left;
                insn->src1 = address;
                insn->type = target_type;
                mir_set_node_memory(insn, node->a);
                insn->memory_size = type_size(target_type);
                right = mir_lower_expr(node->b);
                /* A pointer declared in a nested block has no symbol yet,
                 * so this target type is assumed as well; the narrowing
                 * back to it must follow the repaired pointee like a plain
                 * store's conversion (BUG-068). */
                pointer_deferred =
                    mir_compound_pointer_lhs_deferred(node->a);
                value = mir_lower_compound_value(
                    node->a, left, right, binary_operator, target_type,
                    node != mir_discarded_expr,
                    mir_compound_rhs_deferred(node->b) || pointer_deferred);
                /* With no pointee type assumed at all, lowering left no
                 * narrowing; a used value still owes one (`v = (p[1] -= 1)`
                 * on a uint8_t *p is 255, not -1). */
                if (pointer_deferred && target_type == 0 &&
                    node != mir_discarded_expr) {
                    int result = mir_new_value();
                    insn = mir_emit(MIR_UNARY);
                    insn->dst = result;
                    insn->src1 = value;
                    insn->type = 0;
                    insn->immediate = 0;
                    value = result;
                }
                if (pointer_deferred) {
                    struct MirInsn *narrowing =
                        mir_mutable_definition(value);
                    if (narrowing != NULL &&
                        narrowing->opcode == MIR_UNARY &&
                        narrowing->immediate == 0 &&
                        narrowing->type == target_type)
                        narrowing->memory_flags |= 2048;
                }
            }
            insn = mir_emit(MIR_STORE_INDIRECT);
            insn->src1 = address;
            insn->src2 = value;
            insn->type = target_type;
            insn->deferred_conversion_type =
                mir_deferred_conversion_type(value, target_type);
            mir_set_node_memory(insn, node->a);
            insn->memory_size = type_size(target_type);
            return value;
        }
        if (node->a->kind != AST_IDENT)
            break;
        if (node->op == '=') {
            value = mir_lower_expr(node->b);
            value = mir_lower_ident_assignment_conversion(value, node->a);
        } else {
            int binary_operator = mir_compound_binary_operator(node->op);
            if (binary_operator == 0)
                break;
            left = mir_lower_expr(node->a);
            right = mir_lower_expr(node->b);
            {
                int target_type = mir_lvalue_type(node->a);
            value = mir_lower_compound_value(
                node->a, left, right, binary_operator, target_type,
                node != mir_discarded_expr,
                mir_compound_rhs_deferred(node->b));
            }
            value = mir_lower_ident_assignment_conversion(value, node->a);
        }
        mir_emit_ident_store(node->a, value);
        return value;
        }
    case AST_CALL:
        {
        int *argument_types = NULL;
        int *argument_values = NULL;
        int call_id;
        int callee_value = -1;
        int callee_last = 0;
        int reverse_conditional_arguments = 0;
        const char *syntactic_name;
        const char *call_name;
        struct Sym *callee_identifier;
        int function_pointer_call;
        struct Sym *function_symbol;
        struct Sym *call_prototype;

        if (!mir_call_ast_is_complete(node))
            break;
        /* A struct result needs the hidden result pointer; a call through a
         * function pointer cannot use the direct-call rewrite that gives it. */
        if (type_is_struct_object(ast_call_result_type(node)) &&
            (node->a->kind != AST_IDENT ||
             (mir_ident_metadata_symbol(node->a) != NULL &&
              mir_ident_metadata_symbol(node->a)->storage != SC_FUNC)))
            return mir_lower_struct_value_address(node);
        call_id = mir.next_call_id++;
        syntactic_name = node->a->kind == AST_IDENT
            ? node->a->sval : "<indirect>";
        call_name = syntactic_name;
        callee_identifier = node->a->kind == AST_IDENT
            ? mir_ident_metadata_symbol(node->a) : NULL;
        function_pointer_call = callee_identifier != NULL &&
                                callee_identifier->is_funcptr;
        function_symbol = node->a->kind == AST_IDENT
            ? (callee_identifier != NULL &&
               callee_identifier->storage == SC_FUNC
                ? callee_identifier : ast_called_symbol(node->a))
            : NULL;
        call_prototype = function_symbol;
        if ((function_symbol == NULL || function_symbol->storage != SC_FUNC) &&
            (node->a->kind != AST_IDENT || function_pointer_call)) {
            call_name = "<indirect>";
            function_symbol = NULL;
        } else if (function_symbol != NULL &&
                   function_symbol->storage != SC_FUNC)
            function_symbol = NULL;
        if (strcmp(call_name, "<indirect>") != 0 &&
            mir_try_lower_inline_call_expr(node, function_symbol, &value))
            return value;
        if (function_symbol != NULL &&
            !mir_inline_substitutable(function_symbol))
            function_symbol->deferred_body_needed = 1;
        if (strcmp(call_name, "<indirect>") == 0) {
            const struct AstNode *callee =
                mir_call_callee_base(node->a);
            call_prototype = ast_indirect_call_proto_sym(node);
            /* A named pointer the arguments cannot change is loaded next to
             * the call, so it holds no register while they are evaluated. */
            callee_last = callee->kind == AST_IDENT && callee == node->a &&
                          node->a->decl_id != 0 &&
                          !callee_identifier->is_volatile;
            for (i = 0; callee_last && i < node->list_len; ++i)
                callee_last = !ast_expr_has_side_effects(node->list[i]);
            if (!callee_last)
                callee_value = mir_lower_expr(callee);
        }
        mir_record_call_signature(call_id, call_prototype);
        if (function_symbol != NULL && node->list_len >= 3) {
            int conditional_argument_count = 0;

            reverse_conditional_arguments = 1;
            for (i = node->list_len - 1; i >= 0; --i) {
                int argument_type =
                    ast_expr_type_for_sizeof(node->list[i]);
                if (node->list[i]->kind != AST_COND ||
                    type_is_struct_object(argument_type) ||
                    type_size(argument_type) <= 0 ||
                    type_size(argument_type) > 2)
                    break;
                ++conditional_argument_count;
            }
            if (conditional_argument_count < 3)
                reverse_conditional_arguments = 0;
        }
        if (reverse_conditional_arguments) {
            argument_types = (int *)malloc(
                (size_t)node->list_len * sizeof(*argument_types));
            argument_values = (int *)malloc(
                (size_t)node->list_len * sizeof(*argument_values));
            if (argument_types == NULL || argument_values == NULL)
                fatal("out of memory lowering reverse MIR arguments");
        }
        for (i = 0; i < node->list_len; ++i) {
            int argument_index = reverse_conditional_arguments
                ? node->list_len - 1 - i : i;
            int argument_type =
                ast_expr_type_for_sizeof(node->list[argument_index]);
            const struct Sym *argument_symbol =
                node->list[argument_index]->kind == AST_IDENT
                    ? mir_ident_metadata_symbol(node->list[argument_index])
                    : NULL;
            struct Sym nested_temporary;
            if (call_prototype != NULL && call_prototype->has_proto &&
                argument_index < call_prototype->proto_nargs &&
                argument_index < MAX_PROTO_PARAMS) {
                argument_type =
                    call_prototype->proto_types[argument_index];
            } else if (argument_symbol != NULL && argument_symbol->is_array) {
                argument_type = type_add_ptr(argument_symbol->type);
            } else if (argument_symbol != NULL &&
                       type_is_struct_object(argument_symbol->type)) {
                argument_type = argument_symbol->type;
            }
            if (type_is_struct_object(argument_type) &&
                node->list[argument_index]->kind == AST_CALL) {
                const struct Sym *temporary =
                    node->list[argument_index]->sym;
                if (temporary == NULL) {
                    int size = type_size(argument_type);
                    memset(&nested_temporary, 0, sizeof(nested_temporary));
                    if ((size & 1) != 0)
                        ++size;
                    mir.aggregate_temp_bytes += size;
                    nested_temporary.type = argument_type;
                    nested_temporary.offset = -mir.local_bytes -
                                              mir.aggregate_temp_bytes;
                    strcpy(nested_temporary.name, "#miragg");
                    temporary = &nested_temporary;
                }
                left = mir_lower_aggregate_call_address(
                    node->list[argument_index], temporary);
            } else
                left = mir_lower_expr(node->list[argument_index]);
            if (!type_is_struct_object(argument_type) &&
                (call_prototype == NULL || !call_prototype->has_proto ||
                 argument_index >= call_prototype->proto_nargs)) {
                const struct MirInsn *argument_definition =
                    mir_definition(left);
                if (argument_definition != NULL &&
                    argument_definition->type != 0)
                    argument_type = argument_definition->type;
            }
            if (!type_is_struct_object(argument_type))
                left = mir_lower_conversion(left, argument_type);
            if (reverse_conditional_arguments) {
                argument_types[argument_index] = argument_type;
                argument_values[argument_index] = left;
            } else {
                insn = mir_emit(MIR_ARG);
                insn->src1 = left;
                insn->type = argument_type;
                insn->immediate = argument_index;
                insn->secondary_offset = call_id;
                insn->deferred_conversion_type =
                    mir_deferred_bool_argument_type(left, argument_type);
            }
        }
        if (reverse_conditional_arguments) {
            for (i = 0; i < node->list_len; ++i) {
                insn = mir_emit(MIR_ARG);
                insn->src1 = argument_values[i];
                insn->type = argument_types[i];
                insn->deferred_conversion_type =
                    mir_deferred_bool_argument_type(argument_values[i],
                                                    argument_types[i]);
                insn->immediate = i;
                insn->secondary_offset = call_id;
            }
            free(argument_values);
            free(argument_types);
        }
        if (callee_last)
            callee_value = mir_lower_expr(node->a);
        value = mir_new_value();
        insn = mir_emit(MIR_CALL);
        insn->dst = value;
        insn->src1 = callee_value;
        insn->type = ast_call_result_type(node);
        mir_copy_name(insn->name, call_name);
        insn->secondary_offset = call_id;
        if ((function_symbol != NULL && function_symbol->proto_variadic) ||
            (call_prototype != NULL && call_prototype->proto_variadic))
            insn->memory_flags |= MIR_CALL_FLAG_VARIADIC;
        if (reverse_conditional_arguments)
            insn->memory_flags |=
                MIR_CALL_FLAG_REVERSE_CONDITIONAL_ARGS;
        if (function_symbol != NULL) {
            if (mir_inline_substitutable(function_symbol))
                insn->memory_flags |= MIR_CALL_FLAG_INLINE_SUBSTITUTABLE;
            int format_index = asm_printf_family_fmt_arg_index(call_name);
            if (format_index >= 0 && format_index < node->list_len) {
                int needs_float = 0;
                int needs_long = 0;
                int needs_hex = 0;
                int needs_octal = 0;
                const struct AstNode *format = node->list[format_index];
                if (format->kind == AST_STR_LIT)
                    asm_scan_format_specifiers(format->sval, &needs_float,
                                               &needs_long, &needs_hex,
                                               &needs_octal);
                else
                    needs_float = needs_long = needs_hex = needs_octal = 1;
                if (opt_floatio > 0) needs_float = 1;
                else if (opt_floatio < 0) needs_float = 0;
                if (opt_longio > 0) needs_long = 1;
                else if (opt_longio < 0) needs_long = 0;
                if (opt_hexio > 0) needs_hex = 1;
                else if (opt_hexio < 0) needs_hex = 0;
                if (opt_octio > 0) needs_octal = 1;
                else if (opt_octio < 0) needs_octal = 0;
                mir_copy_name(insn->base_name,
                              asm_name_for_pf_call(call_name, needs_float,
                                                   needs_long));
                if (needs_hex)
                    insn->memory_flags |= MIR_CALL_FLAG_FORMAT_HEX;
                if (needs_octal)
                    insn->memory_flags |= MIR_CALL_FLAG_FORMAT_OCTAL;
            }
        }
        return value;
        }
    case AST_COMMA:
        if (type_is_struct_object(ast_expr_type_for_sizeof(node)))
            return mir_lower_struct_value_address(node);
        if (!mir_lower_discarded_aggregate_call(node->a))
            (void)mir_lower_expr(node->a);
        return mir_lower_expr(node->b);
    case AST_VA_START:
    case AST_VA_ARG:
    case AST_VA_END:
    case AST_VA_COPY:
        value = mir_lower_va_builtin(node);
        if (value >= 0)
            return value;
        break;
    default:
        break;
    }

    /* Unsupported expressions remain explicit barriers in the prototype.
     * They still define a value so surrounding supported operations preserve
     * their use/def structure. */
    return mir_emit_opaque_expr(node);
}

static void mir_lower_discarded_expr(const struct AstNode *node)
{
    const struct AstNode *saved = mir_discarded_expr;

    mir_discarded_expr = node;
    if (!mir_lower_discarded_aggregate_call(node))
        (void)mir_lower_expr(node);
    mir_discarded_expr = saved;
}

static int mir_lower_statement_condition(const struct AstNode *node)
{
    union { float f; unsigned char b[4]; } value;
    struct MirInsn *insn;
    int result;

    /* Constant floats were not accepted as statement controls. Cast-containing
     * controls and ternary conditions were: preserve those existing paths. */
    if (node == NULL || !type_is_float(node->type) || !ast_node_is_const(node) ||
        !ast_const_float_fold(node, &value.f))
        return mir_lower_expr(node);
    result = mir_new_value();
    insn = mir_emit(MIR_CONST);
    insn->dst = result;
    insn->type = TYPE_INT;
    insn->immediate = value.f != 0.0f;
    return result;
}

/* Lower pure Boolean controls into edges, keeping RHS evaluation on its
 * selected path. No object is written in this region, so there are no new
 * object-state merges or source declaration replays. */
/* Branch expansion pays off in integer validation leaves with several
 * independent incoming values. Keep ordinary controls on the established
 * lowering path to avoid trading their register allocation for code growth. */
int mir_has_only_word_parameters(int minimum)
{
    int i, count=0;
    for(i=0;i<mir.count;++i) {
        const struct MirInsn *p=&mir.insns[i];
        if(p->opcode!=MIR_PARAM) continue;
        if(type_size(p->type)!=2 || type_is_float(p->type) || type_ptr_depth(p->type)) return 0;
        ++count;
    }
    return count>=minimum;
}

static int mir_truth_has_boolean_equality(const struct AstNode *node)
{
    if(node==NULL) return 0;
    if(node->kind==AST_BINARY && (node->op==TOK_EQ || node->op==TOK_NE) &&
       (ast_expr_yields_bool01(node->a) || ast_expr_yields_bool01(node->b))) return 1;
    return (node->kind==AST_LOGOR || node->kind==AST_LOGAND ||
            (node->kind==AST_UNARY && node->op=='!')) &&
           (mir_truth_has_boolean_equality(node->a) || mir_truth_has_boolean_equality(node->b));
}

static int mir_pure_truth_budget(const struct AstNode *node, int *budget)
{
    int i;
    if(node==NULL) return 1;
    if(--*budget<0) return 0;
    if(!mir_pure_truth_budget(node->a,budget) || !mir_pure_truth_budget(node->b,budget) ||
       !mir_pure_truth_budget(node->c,budget) || !mir_pure_truth_budget(node->d,budget)) return 0;
    if(node->kind==AST_BINARY && (node->op==TOK_EQ || node->op==TOK_NE) &&
       ast_expr_yields_bool01(node->a) && ast_expr_yields_bool01(node->b) &&
       !mir_pure_truth_budget(node->b,budget)) return 0;
    for(i=0;i<node->list_len;++i) if(!mir_pure_truth_budget(node->list[i],budget)) return 0;
    return 1;
}

static void mir_lower_pure_truth_branch(const struct AstNode *node, int label, int truth)
{
    struct MirInsn *insn;
    int skip, done, value;
    if (node->kind==AST_UNARY && node->op=='!') {
        mir_lower_pure_truth_branch(node->a,label,!truth); return;
    }
    if (node->kind==AST_LOGAND || node->kind==AST_LOGOR) {
        if ((node->kind==AST_LOGAND && !truth) || (node->kind==AST_LOGOR && truth)) {
            mir_lower_pure_truth_branch(node->a,label,truth);
            mir_lower_pure_truth_branch(node->b,label,truth);
        } else {
            skip=mir_new_label();
            mir_lower_pure_truth_branch(node->a,skip,!truth);
            mir_lower_pure_truth_branch(node->b,label,truth);
            mir_emit_label(skip);
        }
        return;
    }
    if (node->kind==AST_BINARY && (node->op==TOK_EQ || node->op==TOK_NE) &&
        ast_expr_yields_bool01(node->a) && ast_expr_yields_bool01(node->b)) {
        skip=mir_new_label(); done=mir_new_label();
        mir_lower_pure_truth_branch(node->a,skip,0);
        mir_lower_pure_truth_branch(node->b,label,node->op==TOK_EQ?truth:!truth);
        mir_emit_jump(done); mir_emit_label(skip);
        mir_lower_pure_truth_branch(node->b,label,node->op==TOK_EQ?!truth:truth);
        mir_emit_label(done); return;
    }
    value=mir_lower_expr(node);
    if (truth) {
        int inverse=mir_new_value(); insn=mir_emit(MIR_UNARY);
        insn->dst=inverse; insn->src1=value; insn->immediate='!'; insn->type=TYPE_INT; value=inverse;
    }
    insn=mir_emit(MIR_BRANCH_FALSE); insn->src1=value; insn->label=label;
}

/* A private constant-trip counter can eliminate loop tests and backedges.
 * Keep each body and increment intact so reads, break/continue, return,
 * and the final counter value retain C semantics. */
static int mir_one_trip_body_safe(const struct AstNode *node, const char *name)
{
    int i;
    if (node == NULL) return 1;
    if (node->kind == AST_NONE || node->kind == AST_LABEL ||
        node->kind == AST_GOTO || node->kind == AST_CASE ||
        node->kind == AST_DEFAULT || node->kind == AST_DIVMOD_CALL) return 0;
    if (node->kind == AST_DECL)
        return !ast_decl_span_touches_name(node, name) &&
               !ast_decl_span_declares_name(node, name);
    if ((node->kind == AST_ASSIGN || node->kind == AST_POSTFIX ||
         (node->kind == AST_UNARY &&
          (node->op == TOK_INC || node->op == TOK_DEC || node->op == '&'))) &&
        node->a != NULL && node->a->kind == AST_IDENT &&
        (node->a->sval == NULL || !strcmp(node->a->sval, name))) return 0;
    if (!mir_one_trip_body_safe(node->a, name) ||
        !mir_one_trip_body_safe(node->b, name) ||
        !mir_one_trip_body_safe(node->c, name) ||
        !mir_one_trip_body_safe(node->d, name)) return 0;
    for (i = 0; i < node->list_len; ++i)
        if (!mir_one_trip_body_safe(node->list[i], name)) return 0;
    return 1;
}

/* Bound both code growth and metadata complexity for tiny constant loops.
 * Declaration replay and nested loop/call schedules are left untouched. */
static int mir_small_loop_body(const struct AstNode *node, const char *counter, int *budget)
{
    int i;
    if (node == NULL) return 1;
    if (--*budget < 0 || node->kind == AST_DECL || node->kind == AST_CALL ||
        (node->kind >= AST_VA_START && node->kind <= AST_VA_COPY) ||
        node->kind == AST_FOR || node->kind == AST_WHILE || node->kind == AST_DOWHILE ||
        node->kind == AST_SWITCH || node->kind == AST_INDEX || node->kind == AST_MEMBER ||
        type_is_float(node->type)) return 0;
    if (node->kind == AST_IDENT && (node->sval == NULL || strcmp(node->sval,counter))) {
        struct Sym *s = node->sval ? find_sym(node->sval) : NULL;
        if (s == NULL || s->storage != SC_LOCAL || !type_is_long(s->type) || s->is_volatile ||
            s->is_array || local_name_address_taken_in_function(s->name)) return 0;
    }
    if (!mir_small_loop_body(node->a,counter,budget) || !mir_small_loop_body(node->b,counter,budget) ||
        !mir_small_loop_body(node->c,counter,budget) || !mir_small_loop_body(node->d,counter,budget)) return 0;
    for (i=0;i<node->list_len;++i)
        if (!mir_small_loop_body(node->list[i],counter,budget)) return 0;
    return 1;
}

static int mir_volatile_unit_loop_body(const struct AstNode *node)
{
    struct Sym *s;
    if (node != NULL && node->kind == AST_COMPOUND && node->list_len == 1)
        node = node->list[0];
    if (node != NULL && node->kind == AST_EXPR_STMT) node = node->a;
    if (node == NULL || (node->kind != AST_UNARY && node->kind != AST_POSTFIX) ||
        (node->op != TOK_INC && node->op != TOK_DEC) || node->a == NULL ||
        node->a->kind != AST_IDENT) return 0;
    s = mir_ident_symbol(node->a);
    return s != NULL && ((s->is_volatile && type_is_long(s->type)) ||
        (s->storage == SC_LOCAL && !s->is_volatile && !s->is_array &&
         type_ptr_depth(s->type) == 0 && !type_is_float(s->type) &&
         type_size(s->type) <= 2 &&
         !local_name_address_taken_in_function(s->name)));
}

/* A two-trip outer loop is a useful bounded case: exposing its constant
 * row index removes multiplication from every iteration of the inner loop.
 * Keep replay small, declaration-free, and free of calls. */
static int mir_small_nested_loop_body(const struct AstNode *node, int *budget)
{
    int i;
    if (node == NULL) return 1;
    if (--*budget < 0 || node->kind == AST_DECL || node->kind == AST_CALL ||
        (node->kind >= AST_VA_START && node->kind <= AST_VA_COPY) ||
        node->kind == AST_WHILE || node->kind == AST_DOWHILE ||
        node->kind == AST_SWITCH || type_is_float(node->type)) return 0;
    if (!mir_small_nested_loop_body(node->a,budget) ||
        !mir_small_nested_loop_body(node->b,budget) ||
        !mir_small_nested_loop_body(node->c,budget) ||
        !mir_small_nested_loop_body(node->d,budget)) return 0;
    for (i=0;i<node->list_len;++i)
        if (!mir_small_nested_loop_body(node->list[i],budget)) return 0;
    return 1;
}

static int mir_for_constant_trips(const struct AstNode *node)
{
    const struct AstNode *init = node->a, *cond = node->b, *step = node->c;
    const char *name;
    struct Sym *counter;
    long first, trips;
    int budget = 24;
    int nested_budget = 96;
    if (opt_debug || mir.has_vla || init == NULL || cond == NULL || step == NULL ||
        init->kind != AST_ASSIGN || init->op != '=' || init->a == NULL ||
        init->a->kind != AST_IDENT || init->b == NULL || init->b->kind != AST_INT_LIT || init->b->type != TYPE_INT ||
        cond->kind != AST_BINARY || cond->op != '<' || cond->a == NULL ||
        cond->a->kind != AST_IDENT || cond->b == NULL || cond->b->kind != AST_INT_LIT || cond->b->type != TYPE_INT ||
        (step->kind != AST_POSTFIX && step->kind != AST_UNARY) || step->op != TOK_INC ||
        step->a == NULL || step->a->kind != AST_IDENT) return 0;
    name = init->a->sval;
    if (name == NULL || cond->a->sval == NULL || step->a->sval == NULL) return 0;
    counter = mir_ident_symbol(init->a);
    first = init->b->ival;
    if (counter == NULL || counter->storage != SC_LOCAL ||
        (counter->type != TYPE_INT &&
         !(counter->is_narrowed_for_counter && counter->type == (TYPE_CHAR|TYPE_UNSIGNED))) ||
        counter->is_volatile || strchr(counter->name, '#') != NULL ||
        first < -32768 || first >= 32767 ||
        strcmp(cond->a->sval, name) ||
        strcmp(step->a->sval, name) || local_name_address_taken_in_function(name)) return 0;
    trips = cond->b->ival - first;
    if (trips < 1 || trips > 4 ||
        (trips > 1 && (first != 0 || opt_debug_lines ||
         ((!type_is_long(mir.return_type) || !mir_small_loop_body(node->d,name,&budget)) &&
          !mir_volatile_unit_loop_body(node->d) &&
          !(trips == 2 && node->d != NULL && node->d->kind == AST_FOR &&
            node->d->b != NULL && node->d->b->kind == AST_BINARY &&
            node->d->b->op == '<' && node->d->b->b != NULL &&
            node->d->b->b->kind == AST_INT_LIT && node->d->b->b->ival >= 16 &&
            mir_small_nested_loop_body(node->d, &nested_budget))))) ||
        !mir_one_trip_body_safe(node->d, name)) return 0;
    return (int)trips;
}

static void mir_lower_stmt(const struct AstNode *node)
{
    struct MirInsn *insn;
    int condition;
    int else_label;
    int end_label;
    int then_label;
    int top_label;
    int continue_label;
    int next_label;
    int case_value;
    int compare_value;
    int counter_proof;
    int constant_trips;
    int init_declaration;
    int truth_budget;
    struct MirSwitchContext *switch_context;
    int i;

    if (node == NULL)
        return;
    mir_capture_debug_location(node->file, node->line);
    switch (node->kind) {
    case AST_EMPTY:
        return;
    case AST_EXPR_STMT:
        if (node->a != NULL && node->a->kind == AST_CALL &&
            mir_try_lower_inline_call_stmt(node->a))
            return;
        mir_lower_discarded_expr(node->a);
        return;
    case AST_DECL:
        ast_sizeof_note_decl(node);
        insn = mir_emit(MIR_DECL_PLACEHOLDER);
        mir_reserve_declaration(mir.declaration_count);
        mir.declaration_placeholders[mir.declaration_count] =
            (int)(insn - mir.insns);
        mir.declaration_scope_ends[mir.declaration_count] = -1;
        mir.declaration_scope_labels[mir.declaration_count] = -1;
        mir.declaration_nodes[mir.declaration_count] = node;
        mir.declaration_bound[mir.declaration_count] =
            ast_decl_bound_records(node);
        mir.declaration_consumed[mir.declaration_count] = 0;
        ++mir.declaration_count;
        return;
    case AST_COMPOUND:
        {
        int first_declaration = mir.declaration_count;
        int scope_slot = mir.scope_count++;
        for (i = 0; i < node->list_len; ++i)
            mir_lower_stmt(node->list[i]);
        insn = mir_emit(MIR_VLA_RESTORE);
        insn->immediate = 0;
        insn->label = mir_new_label();
        mir_reserve_scope_point(scope_slot);
        mir.scope_points[scope_slot] = insn->label;
        for (i = first_declaration; i < mir.declaration_count; ++i)
            if (mir.declaration_scope_ends[i] < 0)
                mir.declaration_scope_ends[i] = mir.count;
        return;
        }
    case AST_RETURN:
        if (type_is_struct_object(mir.return_type) && node->a != NULL &&
            node->a->kind == AST_CALL)
            condition = mir_lower_aggregate_call_address(node->a, NULL);
        else {
            mir_expr_root_target = mir.return_type;
            condition = mir_lower_expr(node->a);
            if (!type_is_struct_object(mir.return_type))
                condition = mir_lower_conversion(condition, mir.return_type);
        }
        insn = mir_emit(MIR_RETURN);
        insn->src1 = condition;
        insn->deferred_conversion_type =
            mir_deferred_conversion_type(condition, mir.return_type);
        return;
    case AST_IF:
        truth_budget=96;
        else_label = mir_new_label();
        end_label = mir_new_label();
        if (!opt_debug && !opt_debug_lines && mir.next_call_id==0 && mir_has_only_word_parameters(3) && node->a!=NULL &&
            ((node->a->kind==AST_BINARY && (node->a->op==TOK_EQ || node->a->op==TOK_NE) &&
              ast_expr_yields_bool01(node->a->a) && ast_expr_yields_bool01(node->a->b)) ||
             ((node->a->kind==AST_LOGOR || node->a->kind==AST_LOGAND) &&
              mir_truth_has_boolean_equality(node->a))) &&
            !ast_expr_has_side_effects(node->a->a) && !ast_expr_has_side_effects(node->a->b) &&
            mir_pure_truth_budget(node->a,&truth_budget))
            mir_lower_pure_truth_branch(node->a,else_label,0);
        else {
            condition = mir_lower_statement_condition(node->a);
            insn = mir_emit(MIR_BRANCH_FALSE);
            insn->src1 = condition;
            insn->label = else_label;
        }
        /* Only an if/else has a genuine two-predecessor join at end_label
         * below; a bare if with no else has nothing to merge there (the
         * then-arm either returns or falls straight into else_label, which
         * is already labeled) - Item 39 tried extending this label to the
         * bare-if/fallthrough case too and deferred it, see the Execution
         * Log. Scoped to the if/else case only, this label gives
         * mir_try_make_object_phi() a physical predecessor identity for the
         * join: without it, an object stored identically from both arms of
         * an if/else can never be recognized as a safe reuse, because
         * mir_block_label_before() requires a real label on every
         * predecessor block. */
        if (node->c != NULL) {
            then_label = mir_new_label();
            mir_emit_label(then_label);
        }
        mir_lower_stmt(node->b);
        if (node->c != NULL)
            mir_emit_jump(end_label);
        mir_emit_label(else_label);
        if (node->c != NULL) {
            mir_lower_stmt(node->c);
            mir_emit_label(end_label);
        }
        return;
    case AST_SWITCH:
        if (mir.switch_depth >= MAX_FLOW || mir.flow_depth >= MAX_FLOW)
            break;
        condition = mir_lower_expr(node->a);
        switch_context = &mir.switches[mir.switch_depth++];
        memset(switch_context, 0, sizeof(*switch_context));
        switch_context->default_label = -1;
        switch_context->end_label = mir_new_label();
        mir_collect_switch_labels(node->b, switch_context);
        for (i = 0; i < switch_context->count; ++i) {
            next_label = mir_new_label();
            case_value = mir_new_value();
            insn = mir_emit(MIR_CONST);
            insn->dst = case_value;
            insn->type = node->a != NULL ? node->a->type : TYPE_INT;
            insn->immediate = switch_context->values[i];
            compare_value = mir_new_value();
            insn = mir_emit(MIR_BINARY);
            insn->dst = compare_value;
            insn->src1 = condition;
            insn->src2 = case_value;
            insn->type = TYPE_INT;
            insn->immediate = TOK_EQ;
            insn = mir_emit(MIR_BRANCH_FALSE);
            insn->src1 = compare_value;
            insn->label = next_label;
            mir_emit_jump(switch_context->labels[i]);
            mir_emit_label(next_label);
        }
        mir_emit_jump(switch_context->default_label >= 0
                      ? switch_context->default_label
                      : switch_context->end_label);
        mir.break_labels[mir.flow_depth] = switch_context->end_label;
        mir.continue_labels[mir.flow_depth] = mir.flow_depth > 0
            ? mir.continue_labels[mir.flow_depth - 1] : -1;
        ++mir.flow_depth;
        mir_lower_stmt(node->b);
        --mir.flow_depth;
        mir_emit_label(switch_context->end_label);
        --mir.switch_depth;
        return;
    case AST_CASE:
        if (mir.switch_depth > 0) {
            switch_context = &mir.switches[mir.switch_depth - 1];
            next_label = mir_switch_case_label(switch_context, node);
            if (next_label >= 0) {
                mir_emit_label(next_label);
                mir_lower_stmt(node->b);
                return;
            }
        }
        break;
    case AST_DEFAULT:
        if (mir.switch_depth > 0) {
            switch_context = &mir.switches[mir.switch_depth - 1];
            if (switch_context->default_label >= 0) {
                mir_emit_label(switch_context->default_label);
                mir_lower_stmt(node->b);
                return;
            }
        }
        break;
    case AST_WHILE:
    case AST_DOWHILE:
        top_label = mir_new_label();
        end_label = mir_new_label();
        continue_label = mir_new_label();
        mir.break_labels[mir.flow_depth] = end_label;
        mir.continue_labels[mir.flow_depth] = continue_label;
        ++mir.flow_depth;
        mir_emit_label(top_label);
        mir_emit_object_merges();
        if (node->kind == AST_WHILE) {
            condition = mir_lower_statement_condition(node->a);
            insn = mir_emit(MIR_BRANCH_FALSE);
            insn->src1 = condition;
            insn->label = end_label;
        }
        mir_lower_stmt(node->b);
        mir_emit_label(continue_label);
        if (node->kind == AST_DOWHILE) {
            condition = mir_lower_statement_condition(node->a);
            insn = mir_emit(MIR_BRANCH_FALSE);
            insn->src1 = condition;
            insn->label = end_label;
            /* Keep a physical predecessor identity for scalar PHIs in
             * call-free byte loops. Other populations retain their proven
             * allocation schedules. */
            {
                int j, has_byte=0, has_call=0;
                for (j=0;j<mir.object_count;++j)
                    if (type_size(mir.objects[j].type)==1) has_byte=1;
                for (j=0;j<mir.count;++j)
                    if (mir.insns[j].opcode==MIR_CALL ||
                        mir.insns[j].opcode==MIR_CALL_AGGREGATE) has_call=1;
                if (has_byte && !has_call && node->a != NULL) {
                    const struct AstNode *condition = node->a;
                    int byte_compare = condition->kind == AST_BINARY &&
                        is_cmp_op(condition->op) && condition->a != NULL &&
                        condition->b != NULL &&
                        ast_expr_type_for_sizeof(condition->a) == (TYPE_CHAR | TYPE_UNSIGNED) &&
                        ast_expr_type_for_sizeof(condition->b) == (TYPE_CHAR | TYPE_UNSIGNED);
                    if (((condition->kind == AST_UNARY || condition->kind == AST_POSTFIX) &&
                         (condition->op == TOK_INC || condition->op == TOK_DEC)) || byte_compare)
                        mir_emit_label(mir_new_label());
                }
            }
        }
        mir_emit_jump(top_label);
        mir_emit_label(end_label);
        --mir.flow_depth;
        if (node->a != NULL && node->a->kind == AST_DECL)
            for (i = 0; i < mir.declaration_count; ++i)
                if (mir.declaration_nodes[i] == node->a &&
                    mir.declaration_scope_ends[i] < 0) {
                    mir.declaration_scope_ends[i] = mir.count;
                    break;
                }
        return;
    case AST_FOR:
        init_declaration = -1;
        constant_trips = mir_for_constant_trips(node);
        top_label = mir_new_label();
        end_label = mir_new_label();
        continue_label = mir_new_label();
        if (node->a != NULL) {
            if (node->a->kind == AST_DECL) {
                int first_declaration = mir.declaration_count;
                mir_lower_stmt(node->a);
                if (mir.declaration_count > first_declaration)
                    init_declaration = first_declaration;
            } else
                mir_lower_discarded_expr(node->a);
        }
        mir.break_labels[mir.flow_depth] = end_label;
        mir.continue_labels[mir.flow_depth] = continue_label;
        ++mir.flow_depth;
        counter_proof = ast_sizeof_loop_push(node);
        if (!constant_trips) {
            mir_emit_label(top_label);
            mir_emit_object_merges();
        }
        if (!constant_trips && node->b != NULL) {
            condition = mir_lower_statement_condition(node->b);
            insn = mir_emit(MIR_BRANCH_FALSE);
            insn->src1 = condition;
            insn->label = end_label;
        }
        if (counter_proof)
            ast_sizeof_loop_set_header(0);
        {
            int iteration, trips = constant_trips ? constant_trips : 1;
            for (iteration = 0; iteration < trips; ++iteration) {
                if (iteration > 0) {
                    continue_label = mir_new_label();
                    mir.continue_labels[mir.flow_depth - 1] = continue_label;
                    if (counter_proof) ast_sizeof_loop_set_header(0);
                }
                mir_lower_stmt(node->d);
                if (counter_proof) ast_sizeof_loop_set_header(1);
                mir_emit_label(continue_label);
                if (node->c != NULL) {
                    ++mir_for_step_depth;
                    mir_lower_discarded_expr(node->c);
                    --mir_for_step_depth;
                }
            }
        }
        if (counter_proof)
            ast_sizeof_loop_pop();
        if (!constant_trips) mir_emit_jump(top_label);
        mir_emit_label(end_label);
        --mir.flow_depth;
        /* Declaration node addresses can be reused after a statement's
         * AST arena is reset. Bind the scope to the entry just captured. */
        if (init_declaration >= 0)
            mir.declaration_scope_labels[init_declaration] = end_label;
        return;
    case AST_BREAK:
        if (mir.flow_depth > 0) {
            int flow_slot = mir.flow_count++;
            insn = mir_emit(MIR_VLA_RESTORE);
            insn->label = mir_new_label();
            mir_reserve_flow_point(flow_slot);
            mir.flow_points[flow_slot] = insn->label;
            mir_emit_jump(mir.break_labels[mir.flow_depth - 1]);
        } else
            (void)mir_emit(MIR_OPAQUE);
        return;
    case AST_CONTINUE:
        if (mir.flow_depth > 0 &&
            mir.continue_labels[mir.flow_depth - 1] >= 0) {
            int flow_slot = mir.flow_count++;
            insn = mir_emit(MIR_VLA_RESTORE);
            insn->label = mir_new_label();
            mir_reserve_flow_point(flow_slot);
            mir.flow_points[flow_slot] = insn->label;
            mir_emit_jump(mir.continue_labels[mir.flow_depth - 1]);
        } else
            (void)mir_emit(MIR_OPAQUE);
        return;
    case AST_GOTO:
        {
            int label = mir_user_label(node->sval);
            if (label >= 0) {
                int flow_slot = mir.flow_count++;
                insn = mir_emit(MIR_VLA_RESTORE);
                insn->label = mir_new_label();
                mir_copy_name(insn->name, node->sval);
                mir_reserve_flow_point(flow_slot);
                mir.flow_points[flow_slot] = insn->label;
                mir_emit_jump(label);
                return;
            }
        }
        break;
    case AST_LABEL:
        {
            int label = mir_user_label(node->sval);
            if (label >= 0) {
                mir_emit_label(label);
                mir_lower_stmt(node->b);
                return;
            }
        }
        break;
    default:
        break;
    }
    insn = mir_emit(MIR_OPAQUE);
    insn->immediate = node->kind;
}

/* Declaration ids published for the function being compiled. The table is
 * filled only by the bind publish at a real install (mir_publish_decl) and is
 * the single source the identity pass reads. */
struct MirDeclId {
    char source[64];
    char internal[64];
    int published;
    int aliased;    /* mir_note_declared_alias recorded this declaration */
    int await_alias; /* a static: published before its alias is noted, which links it */
    int is_static;   /* a function-scope static: resolves only once linked */
    int for_init;   /* declared by a for-init (census) */
    int kind;       /* AST_BIND_CENSUS_{POINTER,ARRAY,VLA,VOLATILE,CONST,FLOAT,STRUCT,VSTRUCT}, 0 for an integer scalar */
};

/* Declaration names are appended during lowering. Store indices so
 * growing the declaration arrays cannot invalidate the table. */
static unsigned mir_query_name_hash(const char *name);
static int *mir_name_slots;
static size_t mir_name_capacity;
static int mir_names_indexed;

static int mir_declared_index(const char *name)
{
    size_t slot;

    if (!mir.declared_count)
        return -1;
    if (mir_name_capacity < (size_t)mir.declared_count * 2) {
        size_t capacity = 32;
        while (capacity < (size_t)mir.declared_count * 2)
            capacity *= 2;
        free(mir_name_slots);
        mir_name_slots = calloc(capacity, sizeof(*mir_name_slots));
        if (!mir_name_slots)
            fatal("out of memory indexing MIR declarations");
        mir_name_capacity = capacity;
        mir_names_indexed = 0;
    }
    while (mir_names_indexed < mir.declared_count) {
        int i = mir_names_indexed++;
        slot = mir_query_name_hash(mir.declared_names[i]) & (mir_name_capacity - 1);
        while (mir_name_slots[slot])
            slot = (slot + 1) & (mir_name_capacity - 1);
        mir_name_slots[slot] = i + 1;
    }
    slot = mir_query_name_hash(name) & (mir_name_capacity - 1);
    while (mir_name_slots[slot]) {
        int i = mir_name_slots[slot] - 1;
        if (strcmp(mir.declared_names[i], name) == 0)
            return i;
        slot = (slot + 1) & (mir_name_capacity - 1);
    }
    return -1;
}

static struct MirDeclId *mir_decl_ids;
static int mir_decl_id_capacity;
static int mir_decl_id_alias_mark;
static int mir_decl_id_last_static; /* id of the last published static, 0 after its alias is noted */

/* The identity counter of a stamped family: one per published declaration
 * (insn == 0) or per resolved instruction; scalars of the slice have none. */
static const char *mir_id_kind_key(int kind, int insn)
{
    switch (kind) {
    case AST_BIND_CENSUS_POINTER:
        return insn ? "S2e3.id_insns_ptr" : "S2e3.id_ptr_decls";
    case AST_BIND_CENSUS_ARRAY:
        return insn ? "S2e4.id_insns_array" : "S2e4.id_decls_array";
    case AST_BIND_CENSUS_VLA:
        return insn ? "S2e4.id_insns_vla" : "S2e4.id_decls_vla";
    case AST_BIND_CENSUS_VOLATILE:
        return insn ? "S2e5.id_insns_volatile" : "S2e5.id_decls_volatile";
    case AST_BIND_CENSUS_CONST:
        return insn ? "S2e5.id_insns_const" : "S2e5.id_decls_const";
    case AST_BIND_CENSUS_FLOAT:
        return insn ? "S2e5.id_insns_float" : "S2e5.id_decls_float";
    case AST_BIND_CENSUS_STRUCT:
        return insn ? "S2e6.id_insns_struct" : "S2e6.id_decls_struct";
    case AST_BIND_CENSUS_VSTRUCT:
        return insn ? "S2e6.id_insns_vstruct" : "S2e6.id_decls_vstruct";
    case AST_BIND_CENSUS_STATIC:
        return insn ? "S2e7.id_insns_static" : "S2e7.id_decls_static";
    case AST_BIND_CENSUS_STATIC_AGG:
        return insn ? "S2e7.id_insns_static_agg" : "S2e7.id_decls_static_agg";
    case AST_BIND_CENSUS_STATIC_VOL:
        return insn ? "S2e7.id_insns_static_vol" : "S2e7.id_decls_static_vol";
    default:
        return NULL;
    }
}

static void mir_reset_decl_ids(void)
{
    if (mir_decl_ids != NULL)
        memset(mir_decl_ids, 0,
               (size_t)mir_decl_id_capacity * sizeof(*mir_decl_ids));
    mir_decl_id_alias_mark = 0;
    mir_decl_id_last_static = 0;
}

void mir_begin_function(const char *name, const char *assembly_name,
                        int sink_purpose, int has_vla,
                        int local_bytes, int implicit_zero_return)
{
    struct Sym *function_symbol;

    mir_clear_debug_events();
    mir.count = 0;
    mir_definition_prefix = 0;
    mir_invalidate_use_cache();
    mir.next_value = 0;
    mir.next_label = 0;
    mir.next_call_id = 0;
    if (mir.call_signature_capacity > 0)
        memset(mir.call_signatures, 0,
               (size_t)mir.call_signature_capacity *
                   sizeof(*mir.call_signatures));
    mir.next_inline_temp_id = 1;
    mir.has_indirect_incdec = 0;
    mir.has_pointer_difference = 0;
    mir.has_narrowed_for_counter = 0;
    mir.has_compound_literal = 0;
    mir_inline_live_temp_mask = 0;
    memset(mir_inline_temp_ids, 0, sizeof(mir_inline_temp_ids));
    mir_inline_expand_depth = 0;
    mir.flow_depth = 0;
    mir.has_vla = has_vla;
    mir.implicit_zero_return = implicit_zero_return;
    function_symbol = find_global(name);
    mir.is_variadic_function = function_symbol != NULL &&
                               function_symbol->proto_variadic;
    mir.has_runtime_stride_param = 0;
    mir.user_label_count = 0;
    mir.switch_depth = 0;
    mir.declaration_count = 0;
    mir.declaration_cursor = 0;
    mir.declaration_active = 0;
    mir.compound_depth = 0;
    mir.scope_count = 0;
    mir.scope_cursor = 0;
    mir.scope_replay_depth = 0;
    mir.flow_count = 0;
    mir.flow_cursor = 0;
    mir.flow_replay_active = 0;
    mir.label_replay_active = 0;
    mir.object_count = 0;
    mir.block_binding_count = 0;
    mir.has_declared_register_object = 0;
    mir.region_count = 0;
    mir.regional_segment_count = 0;
    mir.regional_spill_slot_count = 0;
    mir.declared_count = 0;
    if (mir_names_indexed) {
        memset(mir_name_slots, 0, mir_name_capacity * sizeof(*mir_name_slots));
        mir_names_indexed = 0;
    }
    mir.deferred_sizeof_count = 0;
    mir.alias_count = 0;
    mir_reset_decl_ids();
    mir_symname_sizes_reset();
    mir.initializer_target = NULL;
    mir.init_expression_target = NULL;
    mir.vla_target = NULL;
    mir.sink_purpose = sink_purpose;
    ast_sizeof_reset_function();
    mir_expr_root_target = 0;
    mir_expr_depth = 0;
    mir_lowering_expr_current = NULL;
    mir_lowering_expr_parent = NULL;
    mir.report_mode = getenv("DCC_MIR_REPORT") != NULL ||
                      getenv("DCC_MIR_FUNCTION") != NULL ||
                      getenv("DCC_MIR_EMIT_FUNCTION") != NULL ||
                      getenv("DCC_MIR_GENERAL_FUNCTION") != NULL;
    mir.return_type = current_return_type != 0 ? current_return_type
        : function_symbol != NULL ? function_symbol->type : TYPE_INT;
    mir.local_bytes = local_bytes;
    mir.dead_local_suffix_bytes = 0;
    mir.aggregate_temp_bytes = 0;
    mir.opaque_count = 0;
    mir_extended_integer_constant_conversion_fold_count = 0;
    mir_copy_name(mir.name, name);
    mir_copy_name(mir.debug_assembly_name, assembly_name);
    mir.active = 1;
    mir_emit_label(mir_new_label());
    {
        int local;
        int parameter_offset = type_is_struct_object(mir.return_type) ? 6 : 4;
        for (local = 0; local < g_frame.nlocals; ++local) {
            int object_index;
            int value;
            struct MirInsn *insn;

            if (locals[local].storage == SC_LOCAL &&
                strncmp(locals[local].name, "#itmp", 5) == 0)
                /* Inline argument temporaries are reserved frame locals, not
                 * lexical declarations, so no later declaration replay can
                 * publish their otherwise-valid memory locations. Keep them
                 * out of SSA promotion but make them addressable by selectors. */
                mir_note_declared_symbol(&locals[local]);
            if (locals[local].storage == SC_PARAM) {
                int declared;
                mir_note_declared_symbol(&locals[local]);
                for (declared = 0; declared < mir.declared_count; ++declared)
                    if (strcmp(mir.declared_names[declared],
                               locals[local].name) == 0) {
                        mir.declared_offsets[declared] = parameter_offset;
                        break;
                    }
                if (locals[local].dim_count > 0 ||
                    locals[local].runtime_stride_name[0] != 0)
                    mir.has_runtime_stride_param = 1;
            }
            if (locals[local].storage != SC_PARAM)
                continue;
            object_index = mir_object_eligible(&locals[local])
                ? mir_get_object(&locals[local], locals[local].name) : -1;
            if (object_index >= 0)
                mir.objects[object_index].offset = parameter_offset;
            value = mir_new_value();
            if (object_index >= 0)
                mir.objects[object_index].entry_value = value;
            insn = mir_emit(MIR_PARAM);
            insn->dst = value;
            insn->type = locals[local].type;
            insn->object = object_index;
            mir_copy_name(insn->name, locals[local].name);
            {
                int size = type_size(locals[local].type);
                if (size < 2)
                    size = 2;
                parameter_offset += size;
            }
        }
    }
}

void mir_capture_stmt(const struct AstNode *stmt)
{
    int i;
    if (mir.active) {
        for (i = 0; i < mir.deferred_sizeof_count; ++i)
            mir.deferred_sizeof_nodes[i] = NULL;
        ast_sizeof_reset_stmt();
        mir_lower_stmt(stmt);
    }
}

int mir_is_active(void)
{
    return mir.active;
}


/* Support probes can intern a scalar before preceding sibling scopes have
 * reserved their frame bytes. Keep harmless historical homes, but never let
 * such a stale home overlap either the symbol location or the MIR home of
 * an object still in lexical scope at real replay. */
static void mir_repair_overlapping_probe_home(const struct Sym *symbol)
{
    int object;
    int local;
    int offset;
    int size;

    if (scan_mode || !mir.declaration_active ||
        (g_func_pass.for_decl_seq < 0 && strstr(symbol->name, "#b") == NULL) ||
        symbol->storage != SC_LOCAL)
        return;
    object = mir_find_object(symbol->name);
    if (object < 0 || mir.objects[object].offset == symbol->offset)
        return;
    offset = mir.objects[object].offset;
    size = type_size(mir.objects[object].type);
    for (local = 0; local < g_frame.nlocals; ++local) {
        const struct Sym *other = &locals[local];
        const char *suffix = strchr(other->name, '#');
        int other_object;
        int other_offset;
        int other_size;

        if (other == symbol || other->storage != SC_LOCAL ||
            other->is_const_value || other->size <= 0)
            continue;
        /* For-init slots remain in locals[] after their rename is popped.
         * Unlike enclosing block objects, those slots are no longer live. */
        if (suffix != NULL && suffix != other->name) {
            int rename;
            for (rename = 0; rename < g_func_pass.forren_n; ++rename)
                if (strcmp(for_active_rename_target(rename), other->name) == 0)
                    break;
            if (rename == g_func_pass.forren_n)
                continue;
        }
        other_object = mir_find_object(other->name);
        other_offset = other_object >= 0
            ? mir.objects[other_object].offset : other->offset;
        other_size = other_object >= 0
            ? type_size(mir.objects[other_object].type) : other->size;
        /* Address-based accesses still use the symbol's frame location. */
        if ((offset < other->offset + other->size &&
             other->offset < offset + size) ||
            (offset < other_offset + other_size &&
             other_offset < offset + size)) {
            bind_stat("M11.probe_home");
            mir.objects[object].offset = symbol->offset;
            return;
        }
    }
    /* Arrays of closed sibling blocks leave locals[] but keep their frame
     * bytes, and no MIR object tracks their accesses. */
    for (local = 0; local < mir.declared_count; ++local) {
        if (!mir.declared_is_array[local] ||
            mir.declared_storage[local] != SC_LOCAL ||
            mir.declared_sizes[local] <= 0 ||
            strcmp(mir.declared_names[local], symbol->name) == 0 ||
            strstr(mir.declared_names[local], "#b") == NULL ||
            find_local(mir.declared_names[local]) != NULL)
            continue;
        if (offset < mir.declared_offsets[local] + mir.declared_sizes[local] &&
            mir.declared_offsets[local] < offset + size) {
            bind_stat("M11.probe_home");
            mir.objects[object].offset = symbol->offset;
            return;
        }
    }
}

void mir_note_declared_symbol(struct Sym *symbol)
{
    int i;
    int is_new;
    if (!mir.active || symbol == NULL)
        return;
    i = mir_declared_index(symbol->name);
    is_new = i < 0;
    if (is_new) {
        i = mir.declared_count;
        mir_reserve_declared(i);
        mir_copy_name(mir.declared_names[i], symbol->name);
        mir.debug_decl_names[i] = symbol->debug_name;
        ++mir.declared_count;
        mir.declared_type_unstable[i] = 0;
    } else if (mir.declared_types[i] != symbol->type) {
        /* Most re-declarations of an existing name are the same variable
         * seen again (e.g. every AST_IDENT for it) and keep the same type,
         * so this rarely trips - but #itmpN inline-call-argument slots
         * (dcc_ast_capture.c's prepare_inline_arg_temps) are a small pool
         * of names *reused with a fresh type per call* across unrelated
         * static-inline call sites, and mir.declared_types[] only has room
         * for one type per name. Once a name is seen with more than one
         * type, mir_scalar_memory_location()/mir_resolve_deferred_metadata()
         * must stop trusting this shared, name-indexed table for it (it can
         * only ever reflect the *last* call site by the time backend
         * emission runs) and fall back to each instruction's own
         * already-correct recorded type instead - found via tests/a1.c's
         * get_word_pagewrap(), where a later call reusing the same #itmp
         * slot with a narrower (uint8_t) parameter left this table
         * reporting 1 byte for an earlier, still-live uint16_t argument,
         * silently dropping its high byte. Scoped to only the names that
         * actually conflict so the common case (a stable-typed name) keeps
         * every existing table-based optimization untouched. */
        mir.declared_type_unstable[i] = 1;
    }
    mir.declared_types[i] = symbol->type;
    mir.declared_storage[i] = symbol->storage;
    mir.declared_offsets[i] = symbol->offset;
    mir.declared_sizes[i] = symbol->size;
    if (symbol->debug_name != NULL)
        mir.debug_decl_names[i] = symbol->debug_name;
    if (is_new || symbol->dim_count > 0) {
        mir.declared_dim_counts[i] = symbol->dim_count;
        memcpy(mir.declared_dims[i], symbol->dims,
               sizeof(mir.declared_dims[i]));
    }
    mir_copy_name(mir.declared_link_names[i], symbol->link_name);
    mir.declared_elem_sizes[i] = symbol->elem_size;
    mir.declared_vla_size_offsets[i] = symbol->vla_size_offset;
    mir.declared_is_vla[i] = symbol->is_vla;
    mir.declared_is_array[i] = symbol->is_array;
    mir.declared_is_volatile[i] = symbol->is_volatile;
    mir.declared_pointee_is_volatile[i] =
        symbol->pointee_is_volatile;
    mir.declared_pointee_volatile_masks[i] =
        symbol->pointee_volatile_mask |
        (unsigned int)(symbol->pointee_is_volatile != 0);
    mir.declared_dynamic_strides[i] = symbol->runtime_stride_name[0] != 0;
    mir_copy_name(mir.declared_runtime_stride_names[i],
                  symbol->runtime_stride_name);
    mir.declared_is_const[i] = symbol->is_const_value;
    mir.declared_const_values[i] = symbol->const_value;
    mir.declared_funcptr_return_types[i] = symbol->funcptr_return_type;
    mir.declared_is_funcptr[i] = symbol->is_funcptr ||
        (symbol->storage != SC_FUNC && symbol->has_proto &&
         type_ptr_depth(symbol->type) > 0);
    mir.declared_has_proto[i] = symbol->has_proto;
    mir.declared_proto_nargs[i] = symbol->proto_nargs;
    mir.declared_proto_variadic[i] = symbol->proto_variadic;
    memcpy(mir.declared_proto_types[i], symbol->proto_types,
           sizeof(mir.declared_proto_types[i]));
    /* Block replay can number the declaration differently from its support
     * probe. Publish its type first so object lookup can match that probe's
     * source name, then reject a home overlapping an enclosing live local. */
    mir_repair_overlapping_probe_home(symbol);
}

void mir_note_narrowed_for_counter(void)
{
    if (mir.active)
        mir.has_narrowed_for_counter = 1;
}

/* Census of the aliases M1 serves (DCC_BIND_STATS only): the kind of the
 * declared object and the flags of the declaration that noted it. */
enum {
    MIR_ALIAS_KIND_SLICE, MIR_ALIAS_KIND_FOR_INIT, MIR_ALIAS_KIND_SCALAR,
    MIR_ALIAS_KIND_POINTER, MIR_ALIAS_KIND_ARRAY, MIR_ALIAS_KIND_VLA,
    MIR_ALIAS_KIND_STRUCT, MIR_ALIAS_KIND_FLOAT, MIR_ALIAS_KIND_VOLATILE,
    MIR_ALIAS_KIND_CONST, MIR_ALIAS_KIND_STATIC, MIR_ALIAS_KIND_OTHER,
    MIR_ALIAS_KIND_COUNT
};
#define MIR_ALIAS_KIND_MASK 0xff
#define MIR_ALIAS_FLAG_FOR_INIT 0x100
#define MIR_ALIAS_FLAG_OUTSIDE_DECL 0x200
#define MIR_ALIAS_FLAG_INLINE 0x400
#define MIR_ALIAS_FLAG_UNBOUND 0x800
#define MIR_ALIAS_FLAG_ELIGIBLE 0x1000
#define MIR_ALIAS_SUB_SHIFT 16
#define MIR_ALIAS_SUB_MASK 0x1f

/* Partition of the `pointer` kind and of the `array` and `vla` kinds: the
 * exclusions first, so what the identity pass leaves to M1 is itemised, then
 * the families it can name. */
enum {
    MIR_ALIAS_SUB_NONE, MIR_ALIAS_SUB_DATA, MIR_ALIAS_SUB_STRUCT,
    MIR_ALIAS_SUB_FUNCPTR, MIR_ALIAS_SUB_ROW, MIR_ALIAS_SUB_VLASTRIDE,
    MIR_ALIAS_SUB_POINTEE_VOLATILE, MIR_ALIAS_SUB_ARRAY_OF,
    MIR_ALIAS_SUB_MULTI, MIR_ALIAS_SUB_FLOAT, MIR_ALIAS_SUB_VOLATILE,
    MIR_ALIAS_SUB_PLAIN, MIR_ALIAS_SUB_ROWSTRIDE, MIR_ALIAS_SUB_POINTER,
    MIR_ALIAS_SUB_UNION, MIR_ALIAS_SUB_ANON, MIR_ALIAS_SUB_ARRAY,
    MIR_ALIAS_SUB_COUNT
};

static const char *const mir_alias_sub_names[MIR_ALIAS_SUB_COUNT] = {
    "", "data", "struct", "funcptr", "row", "vlastride", "pointee_volatile",
    "array_of", "multi", "float", "volatile", "plain", "rowstride", "pointer",
    "union", "anon", "array"
};

static const char *const mir_alias_kind_names[MIR_ALIAS_KIND_COUNT] = {
    "slice", "for_init", "scalar", "pointer", "array", "vla",
    "struct", "float", "volatile", "const", "static", "other"
};

/* The kinds whose identity pass has no range: the A11 cut counters watch them. */
static int mir_alias_range_cut_kind(int census)
{
    switch (census & MIR_ALIAS_KIND_MASK) {
    case MIR_ALIAS_KIND_POINTER:
    case MIR_ALIAS_KIND_ARRAY:
    case MIR_ALIAS_KIND_VLA:
    case MIR_ALIAS_KIND_VOLATILE:
    case MIR_ALIAS_KIND_FLOAT:
    case MIR_ALIAS_KIND_CONST:
    case MIR_ALIAS_KIND_STRUCT:
    case MIR_ALIAS_KIND_STATIC:
        return 1;
    }
    return 0;
}

/* A struct local: `union` or `anon` (an anonymous aggregate: the tag
 * allocator names it __anon_<n>), else none. */
static int mir_alias_struct_sub(const struct Sym *symbol)
{
    int id = type_struct_id(symbol->type);

    if (id >= 1 && id <= nstruct_defs) {
        if (struct_defs[id - 1].is_union)
            return MIR_ALIAS_SUB_UNION;
        if (strncmp(struct_defs[id - 1].name, "__anon_", 7) == 0)
            return MIR_ALIAS_SUB_ANON;
    }
    return MIR_ALIAS_SUB_NONE;
}

static int mir_alias_pointer_sub(const struct Sym *symbol)
{
    if (symbol->dim_count > 0 || symbol->pointee_dim_count > 0)
        return MIR_ALIAS_SUB_ROW;
    if (symbol->is_funcptr)
        return MIR_ALIAS_SUB_FUNCPTR;
    if (symbol->runtime_stride_name[0] != 0)
        return MIR_ALIAS_SUB_VLASTRIDE;
    if (symbol->pointee_is_volatile || symbol->pointee_volatile_mask != 0)
        return MIR_ALIAS_SUB_POINTEE_VOLATILE;
    return (symbol->type & TYPE_STRUCT) != 0 ? MIR_ALIAS_SUB_STRUCT
                                             : MIR_ALIAS_SUB_DATA;
}

static int mir_alias_array_sub(const struct Sym *symbol, int vla)
{
    if (symbol->is_funcptr)
        return MIR_ALIAS_SUB_FUNCPTR;
    if (symbol->is_volatile || symbol->pointee_is_volatile ||
        symbol->pointee_volatile_mask != 0)
        return MIR_ALIAS_SUB_VOLATILE;
    if (type_ptr_depth(symbol->type) > 0)
        return MIR_ALIAS_SUB_ARRAY_OF;
    if (type_is_struct_object(symbol->type))
        return MIR_ALIAS_SUB_STRUCT;
    if (type_is_float(symbol->type))
        return MIR_ALIAS_SUB_FLOAT;
    if (vla)
        return symbol->dim_count > 1 || symbol->runtime_stride_name[0] != 0
                   ? MIR_ALIAS_SUB_ROWSTRIDE : MIR_ALIAS_SUB_PLAIN;
    return symbol->dim_count > 1 ? MIR_ALIAS_SUB_MULTI : MIR_ALIAS_SUB_DATA;
}

static int mir_alias_volatile_sub(const struct Sym *symbol)
{
    if (symbol->is_funcptr)
        return MIR_ALIAS_SUB_FUNCPTR;
    if (type_is_struct_object(symbol->type))
        return MIR_ALIAS_SUB_STRUCT;
    if (symbol->dim_count > 0 || symbol->pointee_dim_count > 0)
        return MIR_ALIAS_SUB_ROW;
    return type_ptr_depth(symbol->type) > 0 ? MIR_ALIAS_SUB_POINTER
                                            : MIR_ALIAS_SUB_DATA;
}

/* A function-scope static, by the flags the predicates read (exclusions
 * first: what the identity pass will leave to M1 is itemised by sub-key). */
static int mir_alias_static_sub(const struct Sym *symbol)
{
    if (symbol->is_funcptr)
        return MIR_ALIAS_SUB_FUNCPTR;
    if (!symbol->is_array && (symbol->dim_count > 0 ||
                              symbol->pointee_dim_count > 0 ||
                              symbol->runtime_stride_name[0] != 0))
        return MIR_ALIAS_SUB_ROW;
    if (symbol->pointee_is_volatile || symbol->pointee_volatile_mask != 0)
        return MIR_ALIAS_SUB_POINTEE_VOLATILE;
    if (symbol->is_volatile)
        return MIR_ALIAS_SUB_VOLATILE;
    if (type_is_struct_object(symbol->type))
        return MIR_ALIAS_SUB_STRUCT;
    if (symbol->is_array)
        return MIR_ALIAS_SUB_ARRAY;
    if (type_is_float(symbol->type))
        return MIR_ALIAS_SUB_FLOAT;
    return type_ptr_depth(symbol->type) > 0 ? MIR_ALIAS_SUB_POINTER
                                            : MIR_ALIAS_SUB_DATA;
}

static int mir_alias_census_word(const struct Sym *symbol)
{
    int is_static = strstr(symbol->name, "#__sl") != NULL;
    int bound = is_static ? ast_bind_static_census() : ast_bind_replay_census();
    int word;

    if (is_static) {
        word = MIR_ALIAS_KIND_STATIC |
               (mir_alias_static_sub(symbol) << MIR_ALIAS_SUB_SHIFT);
        if ((bound & (AST_BIND_CENSUS_STATIC | AST_BIND_CENSUS_STATIC_AGG |
                      AST_BIND_CENSUS_STATIC_VOL)) != 0)
            word |= MIR_ALIAS_FLAG_ELIGIBLE;
    }
    else if (symbol->is_const_value) {
        word = MIR_ALIAS_KIND_CONST;
        if ((bound & AST_BIND_CENSUS_CONST) != 0)
            word |= MIR_ALIAS_FLAG_ELIGIBLE;
    }
    else if (symbol->is_vla) {
        word = MIR_ALIAS_KIND_VLA |
               (mir_alias_array_sub(symbol, 1) << MIR_ALIAS_SUB_SHIFT);
        if ((bound & AST_BIND_CENSUS_VLA) != 0)
            word |= MIR_ALIAS_FLAG_ELIGIBLE;
    }
    else if (symbol->is_array) {
        word = MIR_ALIAS_KIND_ARRAY |
               (mir_alias_array_sub(symbol, 0) << MIR_ALIAS_SUB_SHIFT);
        if ((bound & AST_BIND_CENSUS_ARRAY) != 0)
            word |= MIR_ALIAS_FLAG_ELIGIBLE;
    }
    else if (symbol->is_volatile) {
        word = MIR_ALIAS_KIND_VOLATILE |
               (mir_alias_volatile_sub(symbol) << MIR_ALIAS_SUB_SHIFT);
        if (symbol->is_volatile && type_is_struct_object(symbol->type)
                ? (bound & AST_BIND_CENSUS_VSTRUCT) != 0
                : (bound & AST_BIND_CENSUS_VOLATILE) != 0)
            word |= MIR_ALIAS_FLAG_ELIGIBLE;
    }
    else if (type_is_struct_object(symbol->type)) {
        word = MIR_ALIAS_KIND_STRUCT |
               (mir_alias_struct_sub(symbol) << MIR_ALIAS_SUB_SHIFT);
        if ((bound & AST_BIND_CENSUS_STRUCT) != 0)
            word |= MIR_ALIAS_FLAG_ELIGIBLE;
    }
    else if (type_is_float(symbol->type)) {
        word = MIR_ALIAS_KIND_FLOAT;
        if ((bound & AST_BIND_CENSUS_FLOAT) != 0)
            word |= MIR_ALIAS_FLAG_ELIGIBLE;
    }
    else if (type_ptr_depth(symbol->type) > 0 || symbol->is_funcptr) {
        word = MIR_ALIAS_KIND_POINTER |
               (mir_alias_pointer_sub(symbol) << MIR_ALIAS_SUB_SHIFT);
        if ((bound & AST_BIND_CENSUS_POINTER) != 0)
            word |= MIR_ALIAS_FLAG_ELIGIBLE;
    }
    else if (type_size(symbol->type) < 1 || type_size(symbol->type) > 4)
        word = MIR_ALIAS_KIND_OTHER;
    else if ((bound & AST_BIND_CENSUS_FOR_INIT) != 0)
        word = MIR_ALIAS_KIND_FOR_INIT;
    else if ((bound & AST_BIND_CENSUS_SLICE) != 0)
        word = MIR_ALIAS_KIND_SLICE;
    else
        word = MIR_ALIAS_KIND_SCALAR;
    if ((bound & AST_BIND_CENSUS_FOR_INIT) != 0)
        word |= MIR_ALIAS_FLAG_FOR_INIT;
    if ((bound & AST_BIND_CENSUS_BOUND) == 0)
        word |= MIR_ALIAS_FLAG_UNBOUND;
    if (!mir.declaration_active)
        word |= MIR_ALIAS_FLAG_OUTSIDE_DECL;
    if (mir_inline_expand_depth > 0)
        word |= MIR_ALIAS_FLAG_INLINE;
    return word;
}

/* Counts `M1.<what>.<kind>` and one `M1.<what>.flag_<flag>` per flag set. */
static void mir_alias_census_count(const char *what, int word)
{
    char flag[24];
    static const struct { int bit; const char *name; } flags[] = {
        {MIR_ALIAS_FLAG_FOR_INIT, "for_init"},
        {MIR_ALIAS_FLAG_OUTSIDE_DECL, "outside_decl"},
        {MIR_ALIAS_FLAG_INLINE, "inline"},
        {MIR_ALIAS_FLAG_UNBOUND, "unbound"},
    };
    char head[40];
    char kind[40];
    unsigned i;
    int sub = (word >> MIR_ALIAS_SUB_SHIFT) & MIR_ALIAS_SUB_MASK;

    snprintf(head, sizeof(head), "M1.%s", what);
    bind_stat_join(head, mir_alias_kind_names[word & MIR_ALIAS_KIND_MASK], NULL);
    if (sub != MIR_ALIAS_SUB_NONE) {
        snprintf(kind, sizeof(kind), "%s.%s",
                 mir_alias_kind_names[word & MIR_ALIAS_KIND_MASK],
                 mir_alias_sub_names[sub]);
        bind_stat_join(head, kind, NULL);
    }
    if ((word & MIR_ALIAS_FLAG_ELIGIBLE) != 0) {
        snprintf(kind, sizeof(kind), "%s.eligible",
                 mir_alias_kind_names[word & MIR_ALIAS_KIND_MASK]);
        bind_stat_join(head, kind, NULL);
        if (sub != MIR_ALIAS_SUB_NONE) {
            snprintf(kind, sizeof(kind), "%s.%s.eligible",
                     mir_alias_kind_names[word & MIR_ALIAS_KIND_MASK],
                     mir_alias_sub_names[sub]);
            bind_stat_join(head, kind, NULL);
        }
    }
    for (i = 0; i < sizeof(flags) / sizeof(flags[0]); ++i)
        if ((word & flags[i].bit) != 0) {
            snprintf(flag, sizeof(flag), "flag_%s", flags[i].name);
            bind_stat_join(head, flag, NULL);
            if (mir_alias_range_cut_kind(word)) {
                snprintf(kind, sizeof(kind), "%s.flag_%s",
                         mir_alias_kind_names[word & MIR_ALIAS_KIND_MASK],
                         flags[i].name);
                bind_stat_join(head, kind, NULL);
            }
        }
}

/* The alias of a function-scope static is noted after its bind publish (the
 * install publishes, parses the initializer, then notes): link the slot the
 * publish left waiting. A note with no waiting publish is counted, and stays
 * unlinked, so the slot resolves to the source spelling, as M1 leaves it. */
static void mir_link_static_alias(const char *source_name, const char *internal_name)
{
    int id = mir_decl_id_last_static;
    struct MirDeclId *slot = id >= 1 && id <= mir_decl_id_capacity
                                 ? &mir_decl_ids[id - 1] : NULL;

    if (slot != NULL && slot->published && slot->await_alias) {
        if (strcmp(slot->source, source_name) != 0 ||
            strcmp(slot->internal, internal_name) != 0) {
            bind_stat("S2e7.static_link_name_mismatch");
            return;
        }
        slot->aliased = 1;
        slot->await_alias = 0;
        mir_decl_id_last_static = 0;
        mir_decl_id_alias_mark = mir.alias_count;
        bind_stat("S2e7.static_linked");
    } else
        bind_stat("S2e7.static_note_unpublished");
}

void mir_note_declared_alias(const char *source_name, struct Sym *symbol)
{
    if (!mir.active || source_name == NULL || symbol == NULL ||
        strcmp(source_name, symbol->name) == 0)
        return;
    if (!mir.declaration_active && strchr(symbol->name, '#') != NULL) {
        if (strstr(symbol->name, "#__sl") != NULL)
            bind_stat("S2e7.static_top_level");
        return;
    }
    mir_reserve_alias(mir.alias_count);
    bind_stat("M1.alias_noted");
    mir.alias_census[mir.alias_count] = 0;
    if (bind_stats_enabled()) {
        mir.alias_census[mir.alias_count] = mir_alias_census_word(symbol);
        mir_alias_census_count("alias_noted", mir.alias_census[mir.alias_count]);
    }
    mir_copy_name(mir.alias_source_names[mir.alias_count], source_name);
    mir_copy_name(mir.alias_internal_names[mir.alias_count], symbol->name);
    mir.alias_declaration_indices[mir.alias_count] =
        mir.declaration_active ? mir.declaration_active_index : -1;
    mir.alias_starts[mir.alias_count] =
        mir.declaration_active ? mir.count - mir.declaration_capture_start : 0;
    ++mir.alias_count;
    if (strstr(symbol->name, "#__sl") != NULL)
        mir_link_static_alias(source_name, symbol->name);
}

void mir_begin_declaration(const struct AstNode *node)
{
    int i;
    if (!mir.active) {
        mir.declaration_active = 0;
        return;
    }
    for (i = 0; i < mir.declaration_count; ++i)
        if (!mir.declaration_consumed[i] && mir.declaration_nodes[i] == node)
            break;
    if (i == mir.declaration_count) {
        mir.declaration_active = 0;
        return;
    }
    mir.declaration_consumed[i] = 1;
    mir.declaration_active_index = i;
    mir.declaration_placeholder = mir.declaration_placeholders[i];
    mir.declaration_capture_start = mir.count;
    mir.declaration_active = 1;
}

void mir_end_declaration(void)
{
    struct MirInsn *captured;
    int captured_count;
    int middle_count;
    int i;

    if (!mir.active || !mir.declaration_active)
        return;
    mir.declaration_active = 0;
    mir.initializer_target = NULL;
    mir.vla_target = NULL;
    captured_count = mir.count - mir.declaration_capture_start;
    if (mir.declaration_placeholder < 0 ||
        mir.declaration_placeholder >= mir.declaration_capture_start)
        fatal("invalid MIR declaration placeholder");
    mir.insns[mir.declaration_placeholder].opcode = MIR_NOP;
    mir_invalidate_use_cache();
    if (captured_count == 0)
        return;
    captured = (struct MirInsn *)malloc(
        (size_t)captured_count * sizeof(*captured));
    if (captured == NULL)
        fatal("out of memory splicing MIR declaration");
    memcpy(captured, &mir.insns[mir.declaration_capture_start],
           (size_t)captured_count * sizeof(*captured));
    middle_count = mir.declaration_capture_start -
                   mir.declaration_placeholder - 1;
    memmove(&mir.insns[mir.declaration_placeholder + 1 + captured_count],
            &mir.insns[mir.declaration_placeholder + 1],
            (size_t)middle_count * sizeof(*mir.insns));
    memcpy(&mir.insns[mir.declaration_placeholder + 1], captured,
           (size_t)captured_count * sizeof(*captured));
    free(captured);
    mir_invalidate_debug_event_index();
    for (i = 0; i < mir.debug_event_count; ++i) {
        int point = mir.debug_events[i].point;
        if (point >= mir.declaration_capture_start)
            mir.debug_events[i].point = mir.declaration_placeholder + 1 +
                point - mir.declaration_capture_start;
        else if (point > mir.declaration_placeholder)
            mir.debug_events[i].point += captured_count;
    }
    for (i = 0; i < mir.declaration_count; ++i)
        if (!mir.declaration_consumed[i] &&
            mir.declaration_placeholders[i] > mir.declaration_placeholder &&
            mir.declaration_placeholders[i] < mir.declaration_capture_start)
            mir.declaration_placeholders[i] += captured_count;
    for (i = 0; i < mir.declaration_count; ++i)
        if (mir.declaration_scope_ends[i] > mir.declaration_placeholder &&
            mir.declaration_scope_ends[i] <= mir.declaration_capture_start)
            mir.declaration_scope_ends[i] += captured_count;
}

int mir_instruction_checkpoint(void)
{
    return mir.active ? mir.count : 0;
}

void mir_neutralize_probe_since(int checkpoint)
{
    int instruction;
    int changed = 0;

    if (!mir.active || checkpoint < 0 || checkpoint > mir.count)
        return;
    for (instruction = checkpoint; instruction < mir.count; ++instruction) {
        if (mir.insns[instruction].opcode != MIR_NOP)
            changed = 1;
        mir.insns[instruction].opcode = MIR_NOP;
    }
    if (changed)
        bind_stat("P3.neutralize_since");
    mir_invalidate_use_cache();
}

void mir_neutralize_decl_probe_since(int checkpoint)
{
    int i;

    if (!mir.active || checkpoint < 0 || checkpoint >= mir.count)
        return;
    if (!opt_debug) {
        for (i = checkpoint; i < mir.count; ++i) {
            const struct MirInsn *insn = &mir.insns[i];

            if (insn->opcode == MIR_CALL || insn->opcode == MIR_CALL_AGGREGATE)
                break;
            if (insn->opcode == MIR_COMPOUND_ADDRESS)
                break;
            /* A struct initializer copies from its source expression, so a
             * probe whose source writes memory, as `*p++` does to p, must not
             * run again at function entry. */
            if (insn->opcode == MIR_COPY_AGGREGATE) {
                int effect;

                for (effect = checkpoint; effect < i; ++effect)
                    if (mir.insns[effect].opcode == MIR_STORE ||
                        mir.insns[effect].opcode == MIR_STORE_INDIRECT)
                        break;
                if (effect < i)
                    break;
            }
            /* Replay can identify a scalar probe by its promoted object even
             * if the block number changed. Without one, remove a probe whose
             * initializer writes memory, such as `volatile long t = s++`. */
            if (insn->opcode == MIR_STORE && (insn->memory_flags & 128) != 0 &&
                insn->object < 0 && insn->label >= checkpoint) {
                int effect;

                for (effect = insn->label; effect < i; ++effect)
                    if (mir.insns[effect].opcode == MIR_STORE ||
                        mir.insns[effect].opcode == MIR_STORE_INDIRECT)
                        break;
                if (effect < i)
                    break;
            }
        }
        if (i == mir.count) {
            bind_stat("P3.decl_preserved");
            return;
        }
    }
    bind_stat("P3.decl_neutralized");
    mir_neutralize_probe_since(checkpoint);
}

void mir_set_initializer_target(struct Sym *symbol)
{
    int i;
    if (mir.active) {
        if (mir.declaration_active) {
            int target_object = mir_find_object(symbol->name);

            for (i = 0; i < mir.count; ++i) {
                struct MirInsn *prior = &mir.insns[i];
                if (prior->opcode == MIR_STORE &&
                    (prior->memory_flags & 128) != 0 &&
                    (strcmp(prior->name, symbol->name) == 0 ||
                     (target_object >= 0 &&
                      prior->object == target_object))) {
                    int first = prior->label;
                    int j;
                    if (first < 0 || first > i)
                        first = i;
                    for (j = first; j <= i; ++j)
                        mir.insns[j].opcode = MIR_NOP;
                }
            }
        }
        mir.initializer_target = symbol;
        mir.initializer_capture_start = mir.count;
    }
}

/* A support probe numbers its blocks independently of the replay, so the
 * same VLA can carry another block suffix. If its hidden slots also differ
 * from the replayed declaration's, the probe's entry-time allocation would
 * overlap unrelated frame slots. */
static int mir_stale_vla_probe(const struct MirInsn *probe,
                               const struct Sym *symbol)
{
    const char *probe_end = strstr(probe->name, "#b");
    const char *symbol_end = strstr(symbol->name, "#b");

    return probe_end != NULL && symbol_end != NULL &&
           !mir_is_body_block_name(probe->name) &&
           !mir_is_body_block_name(symbol->name) &&
           probe_end - probe->name == symbol_end - symbol->name &&
           strncmp(probe->name, symbol->name, probe_end - probe->name) == 0 &&
           (probe->immediate != symbol->offset ||
            probe->secondary_offset != symbol->vla_size_offset);
}

void mir_set_vla_target(struct Sym *symbol)
{
    if (mir.active) {
        int i;
        if (mir.declaration_active)
            for (i = 0; i < mir.count; ++i) {
                struct MirInsn *prior = &mir.insns[i];
                if (prior->opcode == MIR_VLA_ALLOC &&
                    (prior->memory_flags & 128) != 0 &&
                    (strcmp(prior->name, symbol->name) == 0 ||
                     mir_stale_vla_probe(prior, symbol))) {
                    int first = prior->label;
                    int j;
                    if (first < 0 || first > i)
                        first = i;
                    for (j = first; j <= i; ++j)
                        mir.insns[j].opcode = MIR_NOP;
                }
            }
        mir.vla_target = symbol;
    }
}

void mir_capture_vla_save(int offset)
{
    struct MirInsn *insn;
    if (!mir.active)
        return;
    insn = mir_emit(MIR_VLA_SAVE);
    insn->immediate = offset;
    mir.vla_capture_start = mir.count - 1;
}

static struct MirInsn *mir_restore_point(int token)
{
    int i;
    for (i = 0; i < mir.count; ++i)
        if (mir.insns[i].opcode == MIR_VLA_RESTORE &&
            mir.insns[i].label == token)
            return &mir.insns[i];
    return NULL;
}

void mir_begin_scope_replay(void)
{
    if (!mir.active || mir.scope_cursor >= mir.scope_count ||
        mir.scope_replay_depth >= MAX_FLOW)
        return;
    mir.scope_replay_points[mir.scope_replay_depth++] =
        mir.scope_points[mir.scope_cursor++];
}

void mir_end_scope_replay(void)
{
    struct MirInsn *point;
    int token;
    if (!mir.active || mir.scope_replay_depth <= 0)
        return;
    token = mir.scope_replay_points[--mir.scope_replay_depth];
    point = mir_restore_point(token);
    if (point != NULL && point->immediate == 0) {
        point->opcode = MIR_NOP;
        point->label = -1;
    }
}

void mir_begin_flow_replay(void)
{
    if (!mir.active || mir.flow_cursor >= mir.flow_count)
        return;
    mir.flow_replay_point = mir.flow_points[mir.flow_cursor++];
    mir.flow_replay_active = 1;
}

/* A forward goto out of a VLA scope keeps its restore point until the label
 * resolves it; every other flow point that needed no restore is removed. */
void mir_end_flow_replay(int keep_goto_point)
{
    struct MirInsn *point;
    if (!mir.active || !mir.flow_replay_active)
        return;
    point = mir_restore_point(mir.flow_replay_point);
    if (point != NULL && point->immediate == 0 && !keep_goto_point) {
        point->opcode = MIR_NOP;
        point->label = -1;
    }
    mir.flow_replay_active = 0;
}

int mir_flow_replay_point(void)
{
    return mir.active && mir.flow_replay_active ? mir.flow_replay_point : -1;
}

void mir_capture_vla_restore_at(int point, int offset)
{
    struct MirInsn *insn;
    if (!mir.active || point < 0)
        return;
    insn = mir_restore_point(point);
    if (insn != NULL && insn->immediate == 0) {
        insn->opcode = MIR_VLA_RESTORE;
        insn->immediate = offset;
    }
}

void mir_begin_label_replay(const char *name)
{
    if (!mir.active)
        return;
    mir_copy_name(mir.label_replay_name, name);
    mir.label_replay_active = 1;
}

void mir_end_label_replay(void)
{
    int i;
    if (!mir.active || !mir.label_replay_active)
        return;
    for (i = 0; i < mir.count; ++i)
        if (mir.insns[i].opcode == MIR_VLA_RESTORE &&
            mir.insns[i].immediate == 0 &&
            strcmp(mir.insns[i].name, mir.label_replay_name) == 0) {
            mir.insns[i].opcode = MIR_NOP;
            mir.insns[i].label = -1;
        }
    mir.label_replay_active = 0;
}

void mir_capture_vla_restore(int offset)
{
    struct MirInsn *insn;
    if (!mir.active)
        return;
    if (mir.flow_replay_active) {
        int i;
        insn = mir_restore_point(mir.flow_replay_point);
        if (insn == NULL)
            for (i = mir.count - 1; i >= 0; --i)
                if (mir.insns[i].opcode == MIR_NOP &&
                    mir.insns[i].name[0] != 0 &&
                    mir.insns[i].immediate == 0) {
                    insn = &mir.insns[i];
                    break;
                }
        if (insn != NULL) {
            insn->opcode = MIR_VLA_RESTORE;
            insn->immediate = offset;
            return;
        }
    }
    if (mir.scope_replay_depth > 0) {
        insn = mir_restore_point(
            mir.scope_replay_points[mir.scope_replay_depth - 1]);
        if (insn != NULL) {
            insn->opcode = MIR_VLA_RESTORE;
            insn->immediate = offset;
            return;
        }
    }
    insn = mir_emit(MIR_VLA_RESTORE);
    insn->immediate = offset;
}

static int mir_initializer_type_at_offset(int aggregate_type, int offset)
{
    int struct_id = base_struct_id_from_type(aggregate_type);
    int i;

    if (struct_id <= 0 || offset < 0)
        return 0;
    /*
     * Offset-only fallback is ambiguous for overlapping union fields.
     * Callers preserve an already selected type first; unresolved targets
     * retain the established scalar-before-array preference here.
     */
    for (i = 0; i < nfield_defs; ++i) {
        const struct FieldDef *field = &field_defs[i];
        int relative;
        int nested_type;
        if (field->parent_struct_id != struct_id || field->is_promoted ||
            field->is_array ||
            offset < field->offset || offset >= field->offset + field->size)
            continue;
        relative = offset - field->offset;
        if (type_is_struct_object(field->type)) {
            nested_type = mir_initializer_type_at_offset(field->type,
                                                         relative);
            if (nested_type != 0)
                return nested_type;
        }
        if (relative == 0)
            return field->type;
    }
    for (i = 0; i < nfield_defs; ++i) {
        const struct FieldDef *field = &field_defs[i];
        int relative;
        int nested_type;
        if (field->parent_struct_id != struct_id || field->is_promoted ||
            !field->is_array || field->elem_size <= 0 ||
            offset < field->offset || offset >= field->offset + field->size)
            continue;
        relative = offset - field->offset;
        {
            int element_relative = relative % field->elem_size;
            if (type_is_struct_object(field->elem_type)) {
                nested_type = mir_initializer_type_at_offset(
                    field->elem_type, element_relative);
                if (nested_type != 0)
                    return nested_type;
            }
            if (element_relative == 0)
                return field->elem_type;
        }
    }
    return 0;
}

static int mir_initializer_offset_has_type(int aggregate_type, int offset,
                                           int expected_type)
{
    int struct_id = base_struct_id_from_type(aggregate_type);
    int i;

    if (struct_id <= 0 || offset < 0)
        return 0;
    for (i = 0; i < nfield_defs; ++i) {
        const struct FieldDef *field = &field_defs[i];
        int relative;

        if (field->parent_struct_id != struct_id || field->is_promoted ||
            offset < field->offset || offset >= field->offset + field->size)
            continue;
        relative = offset - field->offset;
        if (field->is_array && field->elem_size > 0) {
            int element_relative = relative % field->elem_size;
            if (element_relative == 0 && field->elem_type == expected_type)
                return 1;
            if (type_is_struct_object(field->elem_type) &&
                mir_initializer_offset_has_type(
                    field->elem_type, element_relative, expected_type))
                return 1;
        } else {
            if (relative == 0 && field->type == expected_type)
                return 1;
            if (type_is_struct_object(field->type) &&
                mir_initializer_offset_has_type(
                    field->type, relative, expected_type))
                return 1;
        }
    }
    return 0;
}

void mir_capture_init_constant(struct Sym *symbol, int offset, int type,
                               long value)
{
    struct MirInsn *constant;
    struct MirInsn *store;
    int result;

    if (!mir.active || symbol == NULL)
        return;
    {
        int aggregate_type = symbol->type;
        /* Byte stores also represent aggregate padding/zero-fill. */
        if (type_size(type) > 1 &&
            type_is_struct_object(aggregate_type) &&
            !mir_initializer_offset_has_type(
                aggregate_type, offset, type)) {
            int layout_type = mir_initializer_type_at_offset(
                aggregate_type, offset);
            if (layout_type != 0)
                type = layout_type;
        }
    }
    result = mir_new_value();
    constant = mir_emit(type_is_float(type) ? MIR_FLOAT_CONST : MIR_CONST);
    constant->dst = result;
    constant->type = type;
    constant->immediate = value;
    store = mir_emit(MIR_STORE);
    store->src1 = result;
    store->type = type;
    store->immediate = offset;
    store->memory_size = type_size(type);
    mir_copy_name(store->name, symbol->name);
    store->object = offset == 0 ? mir_get_object(symbol, store->name) : -1;
}

void mir_capture_init_char_array(struct Sym *symbol, const char *bytes,
                                 int length)
{
    int offset;
    int size;
    if (!mir.active || symbol == NULL || bytes == NULL)
        return;
    size = symbol->size > 0 ? symbol->size : symbol->array_len;
    for (offset = 0; offset < size; ++offset) {
        unsigned char value = offset < length
            ? (unsigned char)bytes[offset] : 0;
        mir_capture_init_constant(symbol, offset,
                                  TYPE_CHAR | TYPE_UNSIGNED, value);
    }
}

void mir_set_init_expression_target(struct Sym *symbol, int offset, int type)
{
    if (!mir.active)
        return;
    mir.init_expression_target = symbol;
    mir.init_expression_offset = offset;
    mir.init_expression_type = type;
}

void mir_begin_compound_literal(struct Sym *symbol)
{
    if (!mir.active || symbol == NULL)
        return;
    if (mir.compound_depth >= MAX_FLOW)
        fatal("compound literals nested too deeply");
    mir.has_compound_literal = 1;
    mir.compound_capture_starts[mir.compound_depth++] = mir.count;
}

void mir_end_compound_literal(struct Sym *symbol)
{
    struct MirInsn address;
    struct MirInsn *captured;
    int capture_start;
    int captured_count;
    int placeholder = -1;
    int middle_count;
    int i;

    if (!mir.active || symbol == NULL || mir.compound_depth <= 0)
        return;
    capture_start = mir.compound_capture_starts[--mir.compound_depth];
    for (i = capture_start - 1; i >= 0; --i)
        if (mir.insns[i].opcode == MIR_COMPOUND_ADDRESS &&
            strcmp(mir.insns[i].name, symbol->name) == 0) {
            placeholder = i;
            break;
        }
    if (placeholder < 0)
        return;
    address = mir.insns[placeholder];
    captured_count = mir.count - capture_start;
    if (captured_count > 0) {
        captured = (struct MirInsn *)malloc(
            (size_t)captured_count * sizeof(*captured));
        if (captured == NULL)
            fatal("out of memory splicing MIR compound literal");
        memcpy(captured, &mir.insns[capture_start],
               (size_t)captured_count * sizeof(*captured));
        middle_count = capture_start - placeholder - 1;
        memmove(&mir.insns[placeholder + captured_count + 1],
                &mir.insns[placeholder + 1],
                (size_t)middle_count * sizeof(*mir.insns));
        memcpy(&mir.insns[placeholder], captured,
               (size_t)captured_count * sizeof(*captured));
        free(captured);
        /* Declaration placeholders and debug points refer to instructions
         * in the displaced range. Replay must continue to address the same
         * instructions after inserting the compound literal's initializer. */
        for (i = 0; i < mir.declaration_count; ++i) {
            if (!mir.declaration_consumed[i] &&
                mir.declaration_placeholders[i] > placeholder &&
                mir.declaration_placeholders[i] < capture_start)
                mir.declaration_placeholders[i] += captured_count;
            if (mir.declaration_scope_ends[i] > placeholder &&
                mir.declaration_scope_ends[i] <= capture_start)
                mir.declaration_scope_ends[i] += captured_count;
        }
        for (i = 0; i < mir.debug_event_count; ++i) {
            int point = mir.debug_events[i].point;
            if (point >= capture_start)
                mir.debug_events[i].point = placeholder + point - capture_start;
            else if (point > placeholder)
                mir.debug_events[i].point += captured_count;
        }
        mir_invalidate_debug_event_index();
        placeholder += captured_count;
    }
    mir.insns[placeholder] = address;
    mir_invalidate_use_cache();
}

void mir_capture_initializer(const struct AstNode *expr)
{
    struct MirInsn *store;
    int value;

    if (!mir.active)
        return;
    if (mir.init_expression_target != NULL) {
        struct Sym *target = mir.init_expression_target;
        int offset = mir.init_expression_offset;
        int target_type = mir.init_expression_type;
        mir.init_expression_target = NULL;
        {
            int aggregate_type = target->type;
            /* Byte stores also represent aggregate padding/zero-fill. */
            if (type_size(target_type) > 1 &&
                type_is_struct_object(aggregate_type) &&
                !mir_initializer_offset_has_type(
                    aggregate_type, offset, target_type)) {
                int layout_type = mir_initializer_type_at_offset(
                    aggregate_type, offset);
                if (layout_type != 0)
                    target_type = layout_type;
            }
        }
        value = mir_lower_expr(expr);
        if (!type_is_struct_object(target_type))
            value = mir_lower_conversion(value, target_type);
        store = mir_emit(MIR_STORE);
        store->src1 = value;
        store->type = target_type;
        store->immediate = offset;
        store->memory_size = type_size(target_type);
        mir_copy_name(store->name, target->name);
        store->object = offset == 0 ? mir_get_object(target, store->name) : -1;
        return;
    }
    if (mir.vla_target != NULL) {
        struct Sym *target = mir.vla_target;
        mir.vla_target = NULL;
        value = mir_lower_expr(expr);
        if (target->elem_size > 1) {
            int scale = mir_new_value();
            int bytes = mir_new_value();
            struct MirInsn *insn = mir_emit(MIR_CONST);
            insn->dst = scale;
            insn->type = TYPE_INT;
            insn->immediate = target->elem_size;
            insn = mir_emit(MIR_BINARY);
            insn->dst = bytes;
            insn->src1 = value;
            insn->src2 = scale;
            insn->type = TYPE_INT;
            insn->immediate = '*';
            value = bytes;
        }
        store = mir_emit(MIR_VLA_ALLOC);
        store->src1 = value;
        store->type = target->type;
        store->immediate = target->offset;
        store->secondary_offset = target->vla_size_offset;
        store->memory_size = target->elem_size;
        mir_copy_name(store->name, target->name);
        if (!mir.declaration_active) {
            store->memory_flags |= 128;
            store->label = mir.vla_capture_start;
        }
        return;
    }
    if (mir.initializer_target == NULL)
        return;
    mir_expr_root_target = mir.initializer_target->type;
    value = mir_lower_expr(expr);
    if (!type_is_struct_object(mir.initializer_target->type))
        value = mir_lower_conversion(value, mir.initializer_target->type);
    store = mir_emit(MIR_STORE);
    store->src1 = value;
    store->type = mir.initializer_target->type;
    mir_copy_name(store->name, mir.initializer_target->name);
    store->object = mir_get_object(mir.initializer_target, store->name);
    if (!mir.declaration_active) {
        store->memory_flags |= 128;
        store->label = mir.initializer_capture_start;
    }
    mir.initializer_target = NULL;
}

void mir_capture_discarded_expr(const struct AstNode *expr)
{
    if (mir.active && expr != NULL)
        (void)mir_lower_expr(expr);
}

void mir_capture_struct_initializer(struct Sym *target,
                                    const struct AstNode *expr)
{
    struct MirInsn *insn;
    int destination;
    int source;

    if (!mir.active || target == NULL || expr == NULL)
        return;
    if (expr->kind == AST_CALL && type_is_struct_object(target->type)) {
        (void)mir_lower_aggregate_call_address(expr, target);
        return;
    }
    destination = mir_new_value();
    insn = mir_emit(MIR_ADDRESS);
    insn->dst = destination;
    insn->type = type_add_ptr(target->type);
    insn->object = mir_get_object(target, target->name);
    mir_copy_name(insn->name, target->name);
    source = mir_lower_expr(expr);
    if (source < 0) {
        insn = mir_emit(MIR_OPAQUE);
        insn->immediate = AST_DECL;
        return;
    }
    insn = mir_emit(MIR_COPY_AGGREGATE);
    insn->src1 = destination;
    insn->src2 = source;
    insn->type = target->type;
    insn->memory_size = type_size(target->type);
}

/* Copy a struct value into the element or member of an automatic aggregate
 * that begins `offset` bytes into target. */
void mir_capture_struct_element_copy(struct Sym *target, int offset, int type,
                                     const struct AstNode *expr)
{
    struct MirInsn *insn;
    int destination;
    int source;

    if (!mir.active || target == NULL || expr == NULL)
        return;
    destination = mir_new_value();
    insn = mir_emit(MIR_ADDRESS);
    insn->dst = destination;
    insn->type = type_add_ptr(target->type);
    insn->object = mir_get_object(target, target->name);
    mir_copy_name(insn->name, target->name);
    if (offset != 0) {
        int member = mir_new_value();

        insn = mir_emit(MIR_MEMBER_ADDRESS);
        insn->dst = member;
        insn->src1 = destination;
        insn->type = type_add_ptr(type);
        insn->immediate = offset;
        mir_copy_name(insn->base_name, target->name);
        destination = member;
    }
    source = mir_lower_expr(expr);
    if (source < 0) {
        insn = mir_emit(MIR_OPAQUE);
        insn->immediate = AST_DECL;
        return;
    }
    insn = mir_emit(MIR_COPY_AGGREGATE);
    insn->src1 = destination;
    insn->src2 = source;
    insn->type = type;
    insn->memory_size = type_size(type);
}

/*
 * Store a runtime-evaluated expression into a bit-field member of a local
 * (automatic) struct.  C89 6.5.7's constant-only initializer rule applies
 * only to objects with static storage duration, so unlike the global/static
 * init path, an automatic struct's bit-field may be initialized from any
 * expression.  That needs the same read-modify-write mask/shift/merge an
 * ordinary `s.field = expr;` assignment statement's AST_ASSIGN/AST_MEMBER
 * case already produces (mir_lower_expr's MIR_STORE_INDIRECT + bit_width),
 * so this mirrors that exact instruction sequence rather than adding a
 * second bit-field store scheme. offset is the field's byte offset from
 * symbol's own base (baseoff + field->offset), already flattened by the
 * caller for a nested/array context exactly like mir_capture_initializer's
 * target offset is.
 */
void mir_capture_bitfield_init_expr(struct Sym *symbol, int offset,
                                    const struct FieldDef *field,
                                    const struct AstNode *expr)
{
    struct MirInsn *insn;
    int base;
    int address;
    int value;

    if (!mir.active || symbol == NULL || field == NULL || expr == NULL)
        return;

    base = mir_new_value();
    insn = mir_emit(MIR_ADDRESS);
    insn->dst = base;
    insn->type = type_add_ptr(symbol->type);
    insn->object = mir_get_object(symbol, symbol->name);
    mir_copy_name(insn->name, symbol->name);

    address = mir_new_value();
    insn = mir_emit(MIR_MEMBER_ADDRESS);
    insn->dst = address;
    insn->src1 = base;
    insn->type = type_add_ptr(field->type);
    insn->immediate = offset;
    mir_copy_name(insn->name, field->name);
    mir_copy_name(insn->base_name, symbol->name);

    value = mir_lower_expr(expr);
    if (value < 0)
        return;
    value = mir_lower_conversion(value, field->type);

    insn = mir_emit(MIR_STORE_INDIRECT);
    insn->src1 = address;
    insn->src2 = value;
    insn->type = field->type;
    mir_copy_name(insn->name, field->name);
    mir_set_field_memory(insn, field);
}

static struct MirInsn *mir_mutable_definition_scan(int value)
{
    int i;
    for (i = 0; i < mir.count; ++i)
        if (mir.insns[i].dst == value)
            return &mir.insns[i];
    return NULL;
}

static int mir_use_cache_verify_enabled(void);

/* Lowering appends instructions between lookups. Extend a definition
 * index over just the new prefix instead of rebuilding all use lists.
 * Store indices, never pointers into the reallocatable instruction array.
 * A destination can be filled in late or cleared during type repair:
 * check every hit and fall back to the original scan on a miss. */
struct MirInsn *mir_mutable_definition(int value)
{
    static struct DefinitionSlot {
        unsigned epoch;
        int index;
    } *slots;
    static int capacity;
    static unsigned epoch;
    struct MirInsn *result;
    int index;

    if (value < 0 || value >= mir.next_value)
        return mir_mutable_definition_scan(value);
    if (mir_definition_prefix > mir.count)
        mir_definition_prefix = 0;
    if (mir_definition_prefix == 0 && ++epoch == 0) {
        if (slots)
            memset(slots, 0, (size_t)capacity * sizeof(*slots));
        ++epoch;
    }
    if (mir.next_value > capacity)
        slots = mir_grow_table(slots, &capacity, mir.next_value - 1,
                               sizeof(*slots), "definition slots");
    while (mir_definition_prefix < mir.count) {
        int i = mir_definition_prefix++;
        int dst = mir.insns[i].dst;

        if (dst >= 0 && dst < mir.next_value && slots[dst].epoch != epoch) {
            slots[dst].epoch = epoch;
            slots[dst].index = i;
        }
    }
    index = slots[value].index;
    if (slots[value].epoch != epoch || index >= mir.count ||
        mir.insns[index].dst != value)
        return mir_mutable_definition_scan(value);
    result = &mir.insns[index];
    if (mir_use_cache_verify_enabled() &&
        result != mir_mutable_definition_scan(value))
        fatal("MIR mutable definition cache mismatch");
    return result;
}

static void mir_replace_value_uses(int old_value, int new_value)
{
    int i;
    for (i = 0; i < mir.count; ++i) {
        if (mir.insns[i].src1 == old_value)
            mir.insns[i].src1 = new_value;
        if (mir.insns[i].src2 == old_value)
            mir.insns[i].src2 = new_value;
    }
}

static int mir_block_cse_count;
static int mir_global_field_vn_count;

int mir_global_field_value_numbering_count(void)
{
    return mir_global_field_vn_count;
}

static int mir_same_isolated_global_field_address(
    const struct MirResolvedNamedAddress *left,
    const struct MirResolvedNamedAddress *right)
{
    return left->storage == right->storage &&
           left->offset == right->offset &&
           !strcmp(left->base_name, right->base_name) &&
           !strcmp(left->leaf_member_name, right->leaf_member_name);
}

static int mir_isolated_global_field_call_safe(
    const struct MirResolvedNamedAddress *resolved)
{
    int writes = global_text_field_write_count(
        resolved->base_name, resolved->leaf_member_name);

    return writes == 0 ||
           (writes == 1 &&
            !global_text_field_written_in_function(
                resolved->base_name, resolved->leaf_member_name,
                g_current_compiling_func));
}

static int mir_resolve_isolated_global_field_load(
    const struct MirInsn *insn, struct MirResolvedNamedAddress *resolved)
{
    return insn != NULL && insn->opcode == MIR_LOAD_INDIRECT &&
           insn->bit_width == 0 &&
           insn->memory_size > 0 && insn->memory_size <= 2 &&
           mir_resolve_isolated_global_field_address(insn->src1, resolved);
}

static int mir_resolve_isolated_global_field_store(
    const struct MirInsn *insn, struct MirResolvedNamedAddress *resolved)
{
    return insn != NULL && insn->opcode == MIR_STORE_INDIRECT &&
           insn->bit_width == 0 &&
           insn->memory_size > 0 && insn->memory_size <= 2 &&
           mir_resolve_isolated_global_field_address(insn->src1, resolved);
}

static int mir_last_value_use(int value)
{
    int instruction;
    int last = -1;

    for (instruction = 0; instruction < mir.count; ++instruction) {
        const struct MirInsn *insn = &mir.insns[instruction];

        if (insn->src1 == value || insn->src2 == value ||
            mir_call_uses_value(insn, value))
            last = instruction;
    }
    return last;
}

static int mir_value_use_count_after(int value, int instruction)
{
    int count = 0;
    int i;

    for (i = instruction + 1; i < mir.count; ++i) {
        const struct MirInsn *insn = &mir.insns[i];

        if (insn->src1 == value)
            ++count;
        if (insn->src2 == value)
            ++count;
        if (mir_call_uses_value(insn, value))
            ++count;
    }
    return count;
}

int mir_value_live_out_of_instruction(int value, int instruction)
{
    if (instruction >= 0 && instruction < mir.count &&
        value >= 0 && value < mir.next_value &&
        mir.live_out != NULL)
        return MIR_LIVE_TEST(mir.live_out, instruction, value);
    return mir_value_has_use_after(value, instruction);
}

int mir_value_number_global_field_loads(void)
{
    struct MirGlobalFieldValue {
        struct MirResolvedNamedAddress address;
        int value;
        int call_safe;
    } available[128];
    int available_count = 0;
    int replaced = 0;
    int instruction;
    /* This pass mutates instructions (NOPs a redundant load) and, in the
     * same scan, calls mir_value_use_count on instructions it hasn't
     * reached yet - so unlike mir_verify_and_dump's liveness loop, this one
     * cannot safely run with the def-use cache active: an earlier mutation
     * in this same call would go unseen by a later cached query within it.
     * Force the uncached (always-correct) path for this call, then
     * invalidate once at the end so whatever ran this - possibly itself
     * inside the wider cache scope - picks up the mutations afterward. See
     * the mir_use_cache_dirty comment for the miscompilation this was
     * found fixing. */
    int mir_use_cache_saved_scope = mir_use_cache_scope_active;
    mir_use_cache_scope_active = 0;

    mir_global_field_vn_count = 0;
    for (instruction = 0; instruction < mir.count; ++instruction) {
        struct MirInsn *insn = &mir.insns[instruction];
        struct MirResolvedNamedAddress resolved;
        int entry;

        if (insn->opcode == MIR_LABEL)
            available_count = 0;
        if (mir_resolve_isolated_global_field_load(insn, &resolved)) {
            for (entry = 0; entry < available_count; ++entry)
                if (mir_same_isolated_global_field_address(
                        &available[entry].address, &resolved) &&
                    mir_value_use_count(insn->dst) > 0 &&
                    mir_value_use_count_after(
                        available[entry].value, instruction) > 0 &&
                    mir_value_live_out_of_instruction(
                        available[entry].value, instruction) &&
                    mir_last_value_use(available[entry].value) >=
                        mir_last_value_use(insn->dst)) {
                    mir_replace_value_uses(insn->dst, available[entry].value);
                    insn->opcode = MIR_NOP;
                    insn->dst = -1;
                    insn->src1 = -1;
                    insn->src2 = -1;
                    ++replaced;
                    break;
                }
            if (entry == available_count) {
                if (available_count < (int)(sizeof(available) /
                                            sizeof(available[0]))) {
                    available[available_count].address = resolved;
                    available[available_count].value = insn->dst;
                    available[available_count].call_safe =
                        mir_isolated_global_field_call_safe(&resolved);
                    ++available_count;
                } else {
                    available_count = 0;
                }
            }
        }
        if (mir_resolve_isolated_global_field_store(insn, &resolved))
            for (entry = 0; entry < available_count; ++entry)
                if (mir_same_isolated_global_field_address(
                        &available[entry].address, &resolved)) {
                    available[entry] = available[available_count - 1];
                    --available_count;
                    break;
                }
        if (insn->opcode == MIR_CALL || insn->opcode == MIR_CALL_AGGREGATE)
            for (entry = available_count - 1; entry >= 0; --entry)
                if (!available[entry].call_safe) {
                    available[entry] = available[available_count - 1];
                    --available_count;
                }
        if (insn->opcode == MIR_OPAQUE ||
            insn->opcode == MIR_COPY_AGGREGATE ||
            insn->opcode == MIR_VLA_SAVE ||
            insn->opcode == MIR_VLA_ALLOC ||
            insn->opcode == MIR_VLA_RESTORE ||
            insn->opcode == MIR_VA_START ||
            insn->opcode == MIR_VA_END ||
            insn->opcode == MIR_VA_ARG)
            available_count = 0;
        if (insn->opcode == MIR_JUMP ||
            insn->opcode == MIR_BRANCH_FALSE ||
            insn->opcode == MIR_RETURN ||
            insn->opcode == MIR_VLA_ALLOC ||
            insn->opcode == MIR_VLA_RESTORE)
            available_count = 0;
    }
    if (replaced != 0 && getenv("DCC_MIR_CSE_REPORT") != NULL)
        fprintf(stderr,
                "; MIR field-vn function=%s eliminated=%d\n",
                mir.name, replaced);
    mir_global_field_vn_count = replaced;
    mir_invalidate_use_cache();
    mir_use_cache_scope_active = mir_use_cache_saved_scope;
    return replaced;
}

int mir_repeated_named_pointer_load_count(void)
{
    struct MirNamedPointerLoad {
        int storage;
        long offset;
        int is_field;
        char base_name[64];
        char member_name[64];
    } seen[128];
    int seen_count = 0;
    int repeats = 0;
    int instruction;

    for (instruction = 0; instruction < mir.count; ++instruction) {
        const struct MirInsn *insn = &mir.insns[instruction];
        struct MirResolvedNamedAddress resolved;
        struct MirNamedPointerLoad key;
        int memory_type;
        int memory_storage;
        int memory_offset;
        int entry;

        memset(&key, 0, sizeof(key));
        key.storage = -1;
        if (type_ptr_depth(insn->type) == 0)
            continue;
        if (insn->opcode == MIR_LOAD &&
            mir_scalar_memory_location(
                insn, &memory_type, &memory_storage, &memory_offset) &&
            (memory_storage == SC_GLOBAL || memory_storage == SC_EXTERN) &&
            type_ptr_depth(memory_type) > 0) {
            key.storage = memory_storage;
            key.offset = memory_offset;
            snprintf(key.base_name, sizeof(key.base_name), "%s", insn->name);
        } else if (mir_resolve_isolated_global_field_load(insn, &resolved)) {
            key.storage = resolved.storage;
            key.offset = resolved.offset;
            key.is_field = 1;
            snprintf(key.base_name, sizeof(key.base_name), "%s",
                     resolved.base_name);
            snprintf(key.member_name, sizeof(key.member_name), "%s",
                     resolved.leaf_member_name);
        } else {
            continue;
        }

        for (entry = 0; entry < seen_count; ++entry)
            if (seen[entry].storage == key.storage &&
                seen[entry].offset == key.offset &&
                seen[entry].is_field == key.is_field &&
                !strcmp(seen[entry].base_name, key.base_name) &&
                !strcmp(seen[entry].member_name, key.member_name)) {
                ++repeats;
                break;
            }
        if (entry == seen_count) {
            if (seen_count < (int)(sizeof(seen) / sizeof(seen[0])))
                seen[seen_count++] = key;
            else
                return repeats + 1;
        }
    }
    return repeats;
}

static int mir_expression_is_address(const struct MirInsn *insn)
{
    return insn->opcode == MIR_ADDRESS ||
           insn->opcode == MIR_MEMBER_ADDRESS ||
           insn->opcode == MIR_INDEX_ADDRESS;
}

/* True if reusing an earlier MIR_LOAD of this object across any
 * intervening call (however deep or opaque) is safe. MIR_LOAD/MIR_LOADIND
 * are deliberately excluded from mir_common_expressions_equal's whitelist
 * in general, since an intervening call could write back to the loaded
 * location through an escaped alias and a static scan of this function's
 * own MIR cannot see that (mir-text-size-plan.md Item T390's cobint.
 * add_var finding). This carves out the one class where that concern
 * provably cannot apply: a `static` (internal-linkage) file-scope object
 * whose address is never taken and which is never written anywhere in
 * the whole translation unit. Both facts come from the same whole-file
 * lexical pre-scan (dcc_global_scan.c) that
 * ast_for_hoist_global_member_value_supported already uses for an
 * equivalent invariance proof, restricted here to `static` storage
 * specifically because that scan only sees the current file - a plain
 * `extern` global could still be written from another translation unit
 * the scan never looks at. A zero write count means the object's value
 * is exactly its static initializer for the program's entire execution:
 * with no writer anywhere and no way to alias it, no call can ever change
 * it, so two loads of it are always equal regardless of what runs
 * between them. */
static int mir_load_object_is_call_safe(int object)
{
    struct Sym *symbol;

    if (object < 0 || object >= mir.object_count)
        return 0;
    if (mir.objects[object].storage != SC_GLOBAL)
        return 0;
    symbol = find_sym(mir.objects[object].name);
    if (symbol == NULL || !symbol->is_static)
        return 0;
    if (global_text_addr_taken_count(mir.objects[object].name) != 0)
        return 0;
    if (global_text_write_count(mir.objects[object].name) != 0)
        return 0;
    return 1;
}

static int mir_block_local_load_reusable_between(
    const struct MirInsn *load, int previous, int current)
{
    struct Sym *symbol;
    const char *name;
    int instruction;

    if (load->memory_flags != 0)
        return 0;
    name = load->object >= 0 && load->object < mir.object_count
        ? mir.objects[load->object].name : load->name;
    symbol = name[0] != 0 ? find_sym(name) : NULL;
    if (symbol == NULL || symbol->storage != SC_GLOBAL ||
        !symbol->is_static || global_text_addr_taken_count(name) != 0)
        return 0;

    for (instruction = previous + 1; instruction < current; ++instruction) {
        const struct MirInsn *insn = &mir.insns[instruction];

        if (insn->opcode == MIR_CALL ||
            insn->opcode == MIR_CALL_AGGREGATE ||
            insn->opcode == MIR_OPAQUE)
            return 0;
        if (insn->opcode == MIR_STORE &&
            ((load->object >= 0 && insn->object == load->object) ||
             (insn->name[0] != 0 &&
              (!strcmp(insn->name, name) ||
               find_global(insn->name) == symbol))))
            return 0;
    }
    return 1;
}

/* Like mir_load_object_is_call_safe() above, but for the exact
 * `static_global.field` loadind shape already proven by T403's field-level
 * scan: isolated file-local global-field loads whose field address never
 * escapes, and whose one textual writer (if any) is not in the function
 * currently being optimized, can be reused safely across intervening calls. */
static int mir_load_indirect_is_call_safe(const struct MirInsn *insn)
{
    struct MirResolvedNamedAddress resolved;

    return mir_resolve_isolated_global_field_load(insn, &resolved) &&
           mir_isolated_global_field_call_safe(&resolved);
}

static int mir_common_expression_metadata_equal(const struct MirInsn *left,
                                                const struct MirInsn *right)
{
    return left->immediate == right->immediate &&
           left->object == right->object &&
           left->type == right->type &&
           left->secondary_offset == right->secondary_offset &&
           left->memory_size == right->memory_size &&
           left->memory_flags == right->memory_flags &&
           left->bit_width == right->bit_width &&
           left->bit_shift == right->bit_shift &&
           left->bit_mask == right->bit_mask &&
           left->narrowed_for_counter_update ==
               right->narrowed_for_counter_update &&
           (strcmp(left->name, right->name) == 0 ||
            (left->opcode == MIR_LOAD && left->object >= 0 &&
             left->object == right->object)) &&
           strcmp(left->base_name, right->base_name) == 0;
}

static int mir_common_expressions_equal(const struct MirInsn *left,
                                        const struct MirInsn *right)
{
    if (left->opcode != right->opcode)
        return 0;
    switch (left->opcode) {
    case MIR_ADDRESS:
    case MIR_MEMBER_ADDRESS:
    case MIR_INDEX_ADDRESS:
    case MIR_CONST:
    case MIR_FLOAT_CONST:
    case MIR_STRING_ADDRESS:
    case MIR_BINARY:
        break;
    case MIR_UNARY:
        if (left->memory_flags != 0 || right->memory_flags != 0)
            return 0;
        break;
    case MIR_LOAD:
        if (left->memory_flags != 0 ||
            (!mir_load_object_is_call_safe(left->object) &&
             mir_cfg_block_count() != 2))
            return 0;
        break;
    case MIR_LOAD_INDIRECT:
        if (!mir_load_indirect_is_call_safe(left))
            return 0;
        break;
    default:
        return 0;
    }
    return left->src1 == right->src1 && left->src2 == right->src2 &&
           mir_common_expression_metadata_equal(left, right);
}

/* Reuse equivalent pure SSA values within one block. Addresses may safely
 * remain live longer; other expressions are reused only when the earlier
 * value is already live beyond the duplicate, so allocation pressure cannot
 * increase. */
int mir_eliminate_common_block_expressions(void)
{
    int block_start = 0;
    int eliminated = 0;
    int instruction;
    /* Same self-interleaved read/mutate hazard as
     * mir_value_number_global_field_loads - see its comment. */
    int mir_use_cache_saved_scope = mir_use_cache_scope_active;
    mir_use_cache_scope_active = 0;

    for (instruction = 0; instruction < mir.count; ++instruction) {
        struct MirInsn *insn = &mir.insns[instruction];
        int previous;

        if (insn->opcode == MIR_LABEL)
            block_start = instruction;
        for (previous = instruction - 1;
             previous >= block_start; --previous) {
            struct MirInsn *candidate = &mir.insns[previous];
            if (!mir_common_expressions_equal(candidate, insn) ||
                (insn->opcode == MIR_LOAD &&
                 !mir_load_object_is_call_safe(insn->object) &&
                 !mir_block_local_load_reusable_between(
                     insn, previous, instruction)) ||
                (!mir_expression_is_address(insn) &&
                  (insn->opcode != MIR_LOAD ||
                   mir_cfg_block_count() != 2) &&
                  !mir_value_has_use_after(candidate->dst, instruction)))
                continue;
            mir_replace_value_uses(insn->dst, candidate->dst);
            insn->opcode = MIR_NOP;
            insn->dst = -1;
            insn->src1 = -1;
            insn->src2 = -1;
            ++eliminated;
            break;
        }
        if (insn->opcode == MIR_JUMP ||
            insn->opcode == MIR_BRANCH_FALSE ||
            insn->opcode == MIR_RETURN ||
            insn->opcode == MIR_VLA_ALLOC ||
            insn->opcode == MIR_VLA_RESTORE)
            block_start = instruction + 1;
    }
    if (eliminated != 0 && getenv("DCC_MIR_CSE_REPORT") != NULL)
        fprintf(stderr, "; MIR block-cse function=%s eliminated=%d\n",
                mir.name, eliminated);
    mir_block_cse_count = eliminated;
    mir_invalidate_use_cache();
    mir_use_cache_scope_active = mir_use_cache_saved_scope;
    return eliminated;
}

int mir_common_block_expression_elimination_count(void)
{
    return mir_block_cse_count;
}

static int mir_region_expression_boundary(const struct MirInsn *insn)
{
    if (insn == NULL)
        return 1;
    switch (insn->opcode) {
    case MIR_LABEL:
    case MIR_JUMP:
    case MIR_BRANCH_FALSE:
    case MIR_RETURN:
    case MIR_CALL:
    case MIR_CALL_AGGREGATE:
    case MIR_VLA_ALLOC:
    case MIR_VLA_RESTORE:
        return 1;
    default:
        return 0;
    }
}

static int mir_region_expression_supported(const struct MirInsn *insn)
{
    return insn != NULL &&
           (insn->opcode == MIR_LOAD ||
            insn->opcode == MIR_ADDRESS ||
            insn->opcode == MIR_MEMBER_ADDRESS ||
            insn->opcode == MIR_INDEX_ADDRESS);
}

static int mir_region_expressions_equal(const struct MirInsn *left,
                                        const struct MirInsn *right)
{
    if (left->opcode != MIR_LOAD || right->opcode != MIR_LOAD) {
        return mir_common_expressions_equal(left, right);
    }
    if (left->memory_flags != 0 || right->memory_flags != 0)
        return 0;
    return left->src1 == right->src1 &&
           left->src2 == right->src2 &&
           left->immediate == right->immediate &&
           left->object == right->object &&
           left->type == right->type &&
           left->secondary_offset == right->secondary_offset &&
           left->memory_size == right->memory_size &&
           left->memory_flags == right->memory_flags &&
           left->bit_width == right->bit_width &&
           left->bit_shift == right->bit_shift &&
           left->bit_mask == right->bit_mask &&
           (strcmp(left->name, right->name) == 0 ||
            (left->object >= 0 && left->object == right->object)) &&
           strcmp(left->base_name, right->base_name) == 0;
}

/*
 * Reuse stable loads and address chains only inside one call-free CFG
 * region. Unlike whole-block address CSE, this never retains a value across
 * a call, label, branch, jump, return, or VLA stack boundary; the existing
 * spilled backend therefore provides the explicit boundary home while the
 * value remains in SSA inside the region.
 */
int mir_eliminate_common_region_expressions(void)
{
    int region_start = 0;
    int eliminated = 0;
    int instruction;
    /* Same self-interleaved read/mutate hazard as
     * mir_value_number_global_field_loads - see its comment. */
    int mir_use_cache_saved_scope = mir_use_cache_scope_active;
    mir_use_cache_scope_active = 0;

    for (instruction = 0; instruction < mir.count; ++instruction) {
        struct MirInsn *insn = &mir.insns[instruction];
        int previous;

        if (mir_region_expression_boundary(insn)) {
            region_start = instruction + 1;
            continue;
        }
        if (!mir_region_expression_supported(insn))
            continue;
        for (previous = instruction - 1;
             previous >= region_start; --previous) {
            struct MirInsn *candidate = &mir.insns[previous];

            if (!mir_region_expression_supported(candidate) ||
                !mir_region_expressions_equal(candidate, insn) ||
                (insn->opcode == MIR_LOAD &&
                 !mir_load_object_is_call_safe(insn->object) &&
                 !mir_block_local_load_reusable_between(
                     insn, previous, instruction)))
                continue;
            mir_replace_value_uses(insn->dst, candidate->dst);
            insn->opcode = MIR_NOP;
            insn->dst = -1;
            insn->src1 = -1;
            insn->src2 = -1;
            ++eliminated;
            break;
        }
    }
    if (eliminated != 0 &&
        (getenv("DCC_MIR_CSE_REPORT") != NULL ||
         getenv("DCC_MIR_REGIONAL_HOME_REPORT") != NULL))
        fprintf(stderr,
                "; MIR regional-cse function=%s eliminated=%d\n",
                mir.name, eliminated);
    mir_invalidate_use_cache();
    mir_use_cache_scope_active = mir_use_cache_saved_scope;
    return eliminated;
}

static int mir_dominated_load_pure_value_equal(
    int left_value, int right_value, int depth)
{
    const struct MirInsn *left;
    const struct MirInsn *right;

    if (left_value == right_value)
        return 1;
    if (left_value < 0 || right_value < 0 || depth > 64)
        return 0;
    left = mir_definition(left_value);
    right = mir_definition(right_value);
    if (left == NULL || right == NULL || left->opcode != right->opcode)
        return 0;
    switch (left->opcode) {
    case MIR_CONST:
    case MIR_STRING_ADDRESS:
        return left->immediate == right->immediate &&
               left->type == right->type;
    case MIR_ADDRESS:
        return left->immediate == right->immediate &&
               left->object == right->object &&
               left->type == right->type &&
               !strcmp(left->name, right->name) &&
               !strcmp(left->base_name, right->base_name);
    case MIR_UNARY:
    case MIR_BINARY:
    case MIR_INDEX_ADDRESS:
        if (!mir_dominated_load_pure_value_equal(
                left->src1, right->src1, depth + 1) ||
            !mir_dominated_load_pure_value_equal(
                left->src2, right->src2, depth + 1))
            return 0;
        return left->immediate == right->immediate &&
               left->type == right->type &&
               left->secondary_offset == right->secondary_offset &&
               left->memory_size == right->memory_size &&
               left->memory_flags == right->memory_flags &&
               left->bit_width == right->bit_width &&
               left->bit_shift == right->bit_shift &&
               left->bit_mask == right->bit_mask &&
               left->narrowed_for_counter_update ==
                   right->narrowed_for_counter_update;
    case MIR_MEMBER_ADDRESS:
        return mir_dominated_load_pure_value_equal(
                   left->src1, right->src1, depth + 1) &&
               left->immediate == right->immediate &&
               left->type == right->type &&
               left->secondary_offset == right->secondary_offset &&
               left->memory_size == right->memory_size &&
               left->memory_flags == right->memory_flags &&
               left->bit_width == right->bit_width &&
               left->bit_shift == right->bit_shift &&
               left->bit_mask == right->bit_mask &&
               !strcmp(left->name, right->name) &&
               !strcmp(left->base_name, right->base_name);
    default:
        return 0;
    }
}

static int mir_dominated_load_memory_barrier(const struct MirInsn *insn)
{
    switch (insn->opcode) {
    case MIR_STORE:
    case MIR_STORE_INDIRECT:
    case MIR_COPY_AGGREGATE:
    case MIR_CALL:
    case MIR_CALL_AGGREGATE:
    case MIR_VLA_SAVE:
    case MIR_VLA_ALLOC:
    case MIR_VLA_RESTORE:
    case MIR_VA_START:
    case MIR_VA_END:
    case MIR_VA_ARG:
    case MIR_OPAQUE:
        return 1;
    default:
        return 0;
    }
}

/* A small, call-free address CSE window. Limit both the search distance and
 * expression depth so large straight-line functions do not incur a scan of
 * the entire function per index or an unbounded recursive DAG comparison. */
#define MIR_ADDRESS_CSE_WINDOW 64
#define MIR_ADDRESS_CSE_DEPTH 8

static struct Sym *mir_address_cse_array_root(int value)
{
    int depth;

    for (depth = 0; depth < MIR_ADDRESS_CSE_DEPTH; ++depth) {
        const struct MirInsn *def = mir_definition(value);
        struct Sym *symbol;

        if (def == NULL || (def->memory_flags & MIR_MEMORY_FLAG_VOLATILE))
            return NULL;
        if (def->opcode == MIR_ADDRESS) {
            int storage;
            if (def->object >= 0 ||
                (mir_declared_location(def->name, NULL, &storage, NULL) &&
                 storage != SC_GLOBAL))
                return NULL;
            symbol = find_global(def->name);
            if (symbol != NULL && symbol->storage == SC_GLOBAL &&
                symbol->is_static && symbol->is_array &&
                !symbol->is_volatile)
                return symbol;
            return NULL;
        }
        if ((def->opcode != MIR_INDEX_ADDRESS &&
             def->opcode != MIR_MEMBER_ADDRESS) ||
            (def->memory_flags & ~4) != 0 || def->base_name[0] != 0)
            return NULL;
        value = def->src1;
    }
    return NULL;
}

static int mir_address_cse_load_unchanged(const struct MirInsn *left,
                                          const struct MirInsn *right)
{
    struct Sym *root = NULL;
    const struct MirInsn *insn;

    if (left >= right || right - left > MIR_ADDRESS_CSE_WINDOW)
        return 0;
    if (left->opcode == MIR_LOAD_INDIRECT) {
        root = mir_address_cse_array_root(left->src1);
        if (root == NULL || root != mir_address_cse_array_root(right->src1))
            return 0;
    } else if (left->object < 0 || left->object >= mir.object_count ||
               left->object != right->object ||
               mir.objects[left->object].storage != SC_PARAM) {
        return 0;
    }
    for (insn = left + 1; insn < right; ++insn) {
        if (mir_region_expression_boundary(insn))
            return 0;
        if (mir_dominated_load_memory_barrier(insn)) {
            struct Sym *written = insn->opcode == MIR_STORE_INDIRECT
                ? mir_address_cse_array_root(insn->src1) : NULL;
            if (written == NULL || written == root)
                return 0;
        }
    }
    return 1;
}

static int mir_address_cse_equal(int left_value, int right_value,
                                 int region_start, int depth)
{
    const struct MirInsn *left, *right;

    if (left_value == right_value)
        return 1;
    if (left_value < 0 || right_value < 0 || depth == 0)
        return 0;
    left = mir_definition(left_value);
    right = mir_definition(right_value);
    if (left == NULL || right == NULL || left->opcode != right->opcode ||
        left < mir.insns + region_start || right < mir.insns + region_start ||
        (left->memory_flags & ~4) != 0 ||
        left->pointee_volatile_mask != right->pointee_volatile_mask ||
        left->has_pointer_qualifiers != right->has_pointer_qualifiers ||
        left->inline_temp_id != right->inline_temp_id ||
        left->pointer_offset_scale != right->pointer_offset_scale)
        return 0;
    switch (left->opcode) {
    case MIR_ADDRESS:
    case MIR_CONST:
    case MIR_INDEX_ADDRESS:
    case MIR_MEMBER_ADDRESS:
        break;
    case MIR_LOAD:
    case MIR_LOAD_INDIRECT:
        if (left->memory_flags != 0 || left->bit_width != 0 ||
            !mir_address_cse_load_unchanged(left, right))
            return 0;
        break;
    default:
        return 0;
    }
    return mir_common_expression_metadata_equal(left, right) &&
           mir_address_cse_equal(left->src1, right->src1, region_start, depth - 1) &&
           mir_address_cse_equal(left->src2, right->src2, region_start, depth - 1);
}

/* Reuse indexed addresses within a call-free region. Plan replacements
 * against the unchanged graph so definition queries share one cache. Then
 * rewrite uses and retire redundant input trees in two linear sweeps.
 * With N instructions and V values, the pass uses O(V) extra memory and
 * O(N + V) work: the search window, expression depth and intervening-store
 * scan are fixed bounds. The selector costs the resulting live ranges. */
int mir_eliminate_repeated_index_addresses(void)
{
    int *replacement, *uses;
    unsigned char *retire;
    int i, region_start = 0, eliminated = 0;
    unsigned long comparisons = 0;

    replacement = (int *)malloc((size_t)mir.next_value * sizeof(int));
    uses = (int *)calloc((size_t)mir.next_value, sizeof(int));
    retire = (unsigned char *)calloc((size_t)mir.next_value, 1);
    if (mir.next_value && (!replacement || !uses || !retire))
        fatal("out of memory eliminating repeated index addresses");
    for (i = 0; i < mir.next_value; ++i)
        replacement[i] = i;

    for (i = 0; i < mir.count; ++i) {
        const struct MirInsn *insn = &mir.insns[i];
        const struct MirInsn *index;
        int previous, start;

        if (mir_region_expression_boundary(insn) || insn->opcode == MIR_OPAQUE) {
            region_start = i + 1;
            continue;
        }
        if (insn->opcode != MIR_INDEX_ADDRESS || insn->dst < 0 ||
            mir_address_cse_array_root(insn->dst) == NULL)
            continue;
        index = mir_definition(insn->src2);
        if (index == NULL || index->opcode == MIR_CONST)
            continue;
        start = i - MIR_ADDRESS_CSE_WINDOW;
        if (start < region_start)
            start = region_start;
        for (previous = i - 1; previous >= start; --previous) {
            const struct MirInsn *candidate = &mir.insns[previous];
            if (candidate->opcode != MIR_INDEX_ADDRESS || candidate->dst < 0 ||
                replacement[candidate->dst] != candidate->dst)
                continue;
            ++comparisons;
            if (!mir_address_cse_equal(candidate->dst, insn->dst, start,
                                       MIR_ADDRESS_CSE_DEPTH))
                continue;
            replacement[insn->dst] = candidate->dst;
            retire[insn->dst] = 1;
            ++eliminated;
            break;
        }
    }
    if (eliminated) {
        for (i = 0; i < mir.count; ++i) {
            struct MirInsn *insn = &mir.insns[i];
            if (insn->src1 >= 0) {
                insn->src1 = replacement[insn->src1];
                ++uses[insn->src1];
            }
            if (insn->src2 >= 0) {
                insn->src2 = replacement[insn->src2];
                ++uses[insn->src2];
            }
        }
        for (i = mir.count - 1; i >= 0; --i) {
            struct MirInsn *insn = &mir.insns[i];
            if (insn->dst < 0 || !retire[insn->dst] || uses[insn->dst] != 0 ||
                (insn->opcode != MIR_ADDRESS && insn->opcode != MIR_CONST &&
                 insn->opcode != MIR_INDEX_ADDRESS &&
                 insn->opcode != MIR_MEMBER_ADDRESS &&
                 insn->opcode != MIR_LOAD &&
                 insn->opcode != MIR_LOAD_INDIRECT) ||
                (insn->memory_flags & ~4) != 0)
                continue;
            if (insn->src1 >= 0) {
                --uses[insn->src1];
                retire[insn->src1] = 1;
            }
            if (insn->src2 >= 0) {
                --uses[insn->src2];
                retire[insn->src2] = 1;
            }
            insn->opcode = MIR_NOP;
            insn->dst = insn->src1 = insn->src2 = -1;
        }
        mir_invalidate_use_cache();
    }
    if (comparisons && getenv("DCC_MIR_CSE_REPORT") != NULL)
        fprintf(stderr, "; MIR index-cse function=%s insns=%d comparisons=%lu eliminated=%d\n",
                mir.name, mir.count, comparisons, eliminated);
    free(retire);
    free(uses);
    free(replacement);
    return eliminated;
}

static int mir_private_scalar_object(const struct MirInsn *insn)
{
    int type, storage, offset;
    int i;

    if (insn->memory_flags != 0 || insn->bit_width != 0 ||
        type_size(insn->type) != 2 || type_is_float(insn->type) ||
        !mir_scalar_memory_location(insn, &type, &storage, &offset) ||
        (storage != SC_LOCAL && storage != SC_PARAM) ||
        local_name_address_taken_in_function(insn->name))
        return 0;
    for (i = 0; i < mir.count; ++i)
        if (mir.insns[i].opcode == MIR_ADDRESS &&
            ((insn->object >= 0 &&
              mir.insns[i].object == insn->object) ||
             (insn->name[0] != 0 &&
              !strcmp(mir.insns[i].name, insn->name))))
            return 0;
    return 1;
}

/* Replace reads of a private, once-initialized local pointer with its fixed
 * address. Restrict initialization to the entry prefix: no other block can
 * bypass it. Address-taking, shadowed names, and opaque operations decline
 * the proof; calls cannot modify a nonescaping automatic pointer object. */
static int mir_fixed_pointer_address(int value, int *root, long *addend, int depth)
{
    const struct MirInsn *d = mir_definition(value);
    const struct MirInsn *constant;
    int type, storage, offset;
    if (d == NULL || depth > 8 || d->memory_flags != 0)
        return 0;
    if (d->opcode == MIR_ADDRESS &&
        mir_scalar_memory_location(d, &type, &storage, &offset) &&
        (storage == SC_GLOBAL || storage == SC_EXTERN)) {
        *root = value;
        *addend = 0;
        return 1;
    }
    if (d->opcode == MIR_UNARY && d->immediate == 0 &&
        type_ptr_depth(d->type) > 0)
        return mir_fixed_pointer_address(d->src1, root, addend, depth + 1);
    if (d->opcode == MIR_BINARY && type_ptr_depth(d->type) > 0 &&
        (d->immediate == '+' || d->immediate == '-')) {
        constant = mir_definition(d->src2);
        if (constant != NULL && constant->opcode == MIR_CONST &&
            mir_fixed_pointer_address(d->src1, root, addend, depth + 1)) {
            *addend += d->immediate == '+' ? constant->immediate : -constant->immediate;
            *addend &= 65535L;
            return 1;
        }
    }
    return 0;
}

static int mir_pointer_loaded_in_loop(const char *name)
{
    int i, j, target;
    for (i = 0; i < mir.count; ++i) {
        const struct MirInsn *edge = &mir.insns[i];
        if (edge->opcode != MIR_JUMP && edge->opcode != MIR_BRANCH_FALSE)
            continue;
        target = mir_find_label(edge->label);
        if (target < 0 || target >= i)
            continue;
        for (j = target; j < i; ++j)
            if (mir.insns[j].opcode == MIR_LOAD &&
                !strcmp(mir.insns[j].name, name))
                return 1;
    }
    return 0;
}

static void mir_propagate_fixed_local_pointers(void)
{
    int saved_scope = mir_use_cache_scope_active;
    int i, j;
    mir_use_cache_scope_active = 0;
    for (i = 0; i < mir.count; ++i) {
        const struct MirInsn *store = &mir.insns[i];
        int type, storage, offset, root, safe = 1;
        struct MirInsn location;
        long addend;
        if (i != 0 && store->opcode == MIR_LABEL)
            break;
        if (store->opcode == MIR_JUMP || store->opcode == MIR_BRANCH_FALSE ||
            store->opcode == MIR_RETURN || store->opcode == MIR_OPAQUE ||
            store->opcode == MIR_VLA_SAVE || store->opcode == MIR_VLA_ALLOC ||
            store->opcode == MIR_VLA_RESTORE)
            break;
        if (store->opcode != MIR_STORE || store->immediate != 0 ||
            mir_declared_type_is_unstable(store->name) ||
            !mir_scalar_memory_location(store, &type, &storage, &offset) ||
            storage != SC_LOCAL || type_ptr_depth(type) == 0 ||
            !mir_fixed_pointer_address(store->src1, &root, &addend, 0))
            continue;
        location = *store;
        location.type = type;
        /* Bit 128 records deferred initializer capture, not volatility. */
        location.memory_flags &= ~128;
        if (!mir_private_scalar_object(&location) ||
            !mir_pointer_loaded_in_loop(store->name))
            continue;
        for (j = 0; j < mir.count; ++j) {
            const struct MirInsn *d = &mir.insns[j];
            int dt, ds, off;
            if (d->opcode == MIR_OPAQUE) { safe = 0; break; }
            if ((d->opcode != MIR_LOAD && d->opcode != MIR_STORE) ||
                strcmp(d->name, store->name) != 0)
                continue;
            if (!mir_scalar_memory_location(d, &dt, &ds, &off) ||
                ds != storage || off != offset || dt != type ||
                (d->opcode == MIR_LOAD && d->type != type) ||
                (d->memory_flags & ~(d->opcode == MIR_STORE ? 128 : 0)) != 0 ||
                d->bit_width != 0 ||
                (d->opcode == MIR_STORE && j != i) ||
                (d->opcode == MIR_LOAD && j < i)) {
                safe = 0; break;
            }
        }
        if (!safe)
            continue;
        for (j = i + 1; j < mir.count; ++j) {
            struct MirInsn *load = &mir.insns[j];
            int dst, pointer_type;
            unsigned int qualifiers;
            int has_qualifiers;
            if (load->opcode != MIR_LOAD || strcmp(load->name, store->name) != 0)
                continue;
            dst = load->dst;
            pointer_type = load->type;
            qualifiers = load->pointee_volatile_mask;
            has_qualifiers = load->has_pointer_qualifiers;
            *load = *mir_definition(root);
            load->dst = dst;
            load->type = pointer_type;
            load->pointee_volatile_mask = qualifiers;
            load->has_pointer_qualifiers = has_qualifiers;
            if (addend != 0) {
                load->opcode = MIR_MEMBER_ADDRESS;
                load->src1 = root;
                load->src2 = -1;
                load->object = -1;
                load->name[0] = load->base_name[0] = 0;
                load->immediate = addend;
            }
        }
        mir_invalidate_use_cache();
    }
    mir_invalidate_use_cache();
    mir_use_cache_scope_active = saved_scope;
}

static int mir_private_scalar_load(const struct MirInsn *insn)
{
    return (insn->opcode == MIR_LOAD || insn->opcode == MIR_PARAM) &&
           mir_private_scalar_object(insn);
}

static int mir_strip_word_bit_casts(int value)
{
    int depth;

    for (depth = 0; depth < 16; ++depth) {
        const struct MirInsn *insn = mir_definition(value);
        const struct MirInsn *source;

        if (insn == NULL || insn->opcode != MIR_UNARY ||
            insn->immediate != 0 || (insn->memory_flags & ~512) != 0 ||
            type_size(insn->type) != 2 || type_is_float(insn->type) ||
            type_is_bool(insn->type))
            return value;
        source = mir_definition(insn->src1);
        if (source == NULL || type_size(source->type) != 2 ||
            type_is_float(source->type) || type_is_bool(source->type))
            return value;
        value = insn->src1;
    }
    return -1;
}

int mir_private_load_can_rematerialize_at(int value, int instruction)
{
    const struct MirInsn *load = mir_definition(value);
    int i;

    if (load == NULL || !mir_private_scalar_load(load) ||
        load->opcode != MIR_LOAD || instruction < 0 ||
        instruction >= mir.count || load >= &mir.insns[instruction])
        return 0;
    for (i = (int)(load - mir.insns) + 1; i < instruction; ++i) {
        const struct MirInsn *insn = &mir.insns[i];

        if ((insn->opcode == MIR_STORE &&
             ((load->object >= 0 && insn->object == load->object) ||
              (load->name[0] != 0 && !strcmp(insn->name, load->name)))) ||
            insn->opcode == MIR_LABEL || insn->opcode == MIR_JUMP ||
            insn->opcode == MIR_BRANCH_FALSE || insn->opcode == MIR_RETURN ||
            insn->opcode == MIR_OPAQUE || insn->opcode == MIR_VLA_SAVE ||
            insn->opcode == MIR_VLA_ALLOC || insn->opcode == MIR_VLA_RESTORE ||
            insn->opcode == MIR_VA_START || insn->opcode == MIR_VA_END ||
            insn->opcode == MIR_VA_ARG)
            return 0;
    }
    return 1;
}

int mir_word_values_have_same_bits(int left_value, int right_value)
{
    const struct MirInsn *left;
    const struct MirInsn *right;
    int left_type, left_storage, left_offset;
    int right_type, right_storage, right_offset;
    int lower, upper, i;

    left_value = mir_strip_word_bit_casts(left_value);
    right_value = mir_strip_word_bit_casts(right_value);
    if (left_value < 0 || right_value < 0)
        return 0;
    if (left_value == right_value)
        return 1;
    left = mir_definition(left_value);
    right = mir_definition(right_value);
    if (left == NULL || right == NULL)
        return 0;
    if (left->opcode == MIR_CONST && right->opcode == MIR_CONST &&
        type_size(left->type) == 2 && type_size(right->type) == 2 &&
        !type_is_float(left->type) && !type_is_float(right->type))
        return ((unsigned long)left->immediate & 0xffffUL) ==
               ((unsigned long)right->immediate & 0xffffUL);
    if (!mir_private_scalar_load(left) || !mir_private_scalar_load(right) ||
        left->type != right->type ||
        !mir_scalar_memory_location(
            left, &left_type, &left_storage, &left_offset) ||
        !mir_scalar_memory_location(
            right, &right_type, &right_storage, &right_offset) ||
        left_storage != right_storage || left_offset != right_offset ||
        left->object != right->object ||
        strcmp(left->name, right->name))
        return 0;
    lower = (int)(left - mir.insns);
    upper = (int)(right - mir.insns);
    if (lower > upper) {
        int swap = lower;
        lower = upper;
        upper = swap;
    }
    /* A non-escaping frame object cannot alias a call or indirect store.
     * Direct writes and control/stack boundaries still invalidate reuse. */
    for (i = lower + 1; i < upper; ++i) {
        const struct MirInsn *insn = &mir.insns[i];

        if ((insn->opcode == MIR_STORE &&
             ((left->object >= 0 && insn->object == left->object) ||
              (left->name[0] != 0 && !strcmp(insn->name, left->name)))) ||
            insn->opcode == MIR_LABEL || insn->opcode == MIR_JUMP ||
            insn->opcode == MIR_BRANCH_FALSE || insn->opcode == MIR_RETURN ||
            insn->opcode == MIR_OPAQUE || insn->opcode == MIR_VLA_SAVE ||
            insn->opcode == MIR_VLA_ALLOC || insn->opcode == MIR_VLA_RESTORE ||
            insn->opcode == MIR_VA_START || insn->opcode == MIR_VA_END ||
            insn->opcode == MIR_VA_ARG)
            return 0;
    }
    return 1;
}

int mir_canonicalize_divmod_operands(void)
{
    int saved_scope = mir_use_cache_scope_active;
    int changed = 0;
    int first, second;

    mir_use_cache_scope_active = 0;
    mir_invalidate_use_cache();
    for (first = 0; first < mir.count; ++first) {
        const struct MirInsn *a = &mir.insns[first];

        if (a->opcode != MIR_BINARY ||
            (a->immediate != '/' && a->immediate != '%') ||
            a->word_divmod_partner != 0 ||
            type_size(a->secondary_offset) != 2 ||
            type_is_float(a->secondary_offset) ||
            type_ptr_depth(a->secondary_offset) != 0)
            continue;
        for (second = first + 1; second < mir.count; ++second) {
            struct MirInsn *b = &mir.insns[second];
            if (b->opcode == MIR_LABEL || b->opcode == MIR_JUMP ||
                b->opcode == MIR_BRANCH_FALSE || b->opcode == MIR_RETURN ||
                b->opcode == MIR_CALL || b->opcode == MIR_CALL_AGGREGATE ||
                b->opcode == MIR_OPAQUE || b->opcode == MIR_VLA_SAVE ||
                b->opcode == MIR_VLA_ALLOC || b->opcode == MIR_VLA_RESTORE ||
                b->opcode == MIR_VA_START || b->opcode == MIR_VA_END ||
                b->opcode == MIR_VA_ARG)
                break;
            if (b->opcode != MIR_BINARY ||
                !((a->immediate == '/' && b->immediate == '%') ||
                  (a->immediate == '%' && b->immediate == '/')) ||
                a->secondary_offset != b->secondary_offset ||
                a->type != b->type ||
                b->word_divmod_partner != 0 ||
                (a->src1 == b->src1 && a->src2 == b->src2) ||
                !mir_word_values_have_same_bits(a->src1, b->src1) ||
                !mir_word_values_have_same_bits(a->src2, b->src2))
                continue;
            mir.insns[first].word_divmod_partner = second + 1;
            b->word_divmod_partner = first + 1;
            ++changed;
            break;
        }
    }
    mir_invalidate_use_cache();
    mir_use_cache_scope_active = saved_scope;
    return changed;
}

int mir_divmod_early_store(int instruction)
{
    const struct MirInsn *binary;
    const struct MirInsn *store;
    int first, target, i;

    if (instruction < 0 || instruction >= mir.count)
        return -1;
    binary = &mir.insns[instruction];
    first = binary->word_divmod_partner - 1;
    if (first < 0 || first >= instruction ||
        mir_value_use_count(binary->dst) != 1)
        return -1;
    target = mir_next_use(binary->dst, instruction);
    if (target < 0)
        return -1;
    store = &mir.insns[target];
    if (store->opcode != MIR_STORE || store->src1 != binary->dst ||
        store->memory_size != 2 || !mir_private_scalar_object(store))
        return -1;
    for (i = first + 1; i < target; ++i) {
        const struct MirInsn *insn = &mir.insns[i];
        int same_object =
            (store->object >= 0 && insn->object == store->object) ||
            (store->name[0] != 0 && !strcmp(insn->name, store->name));

        if (same_object &&
            (insn->opcode == MIR_LOAD || insn->opcode == MIR_PARAM ||
             insn->opcode == MIR_STORE) &&
            !(insn->opcode == MIR_LOAD &&
              mir_value_use_count(insn->dst) == 1 &&
              mir_next_use(insn->dst, i) == instruction))
            return -1;
        if (insn->opcode == MIR_LABEL || insn->opcode == MIR_JUMP ||
            insn->opcode == MIR_BRANCH_FALSE || insn->opcode == MIR_RETURN ||
            insn->opcode == MIR_CALL || insn->opcode == MIR_CALL_AGGREGATE ||
            insn->opcode == MIR_OPAQUE || insn->opcode == MIR_VLA_SAVE ||
            insn->opcode == MIR_VLA_ALLOC || insn->opcode == MIR_VLA_RESTORE ||
            insn->opcode == MIR_VA_START || insn->opcode == MIR_VA_END ||
            insn->opcode == MIR_VA_ARG)
            return -1;
    }
    return target;
}

static unsigned int mir_pointer_volatile_mask(int value, int depth)
{
    const struct MirInsn *definition;
    const struct Sym *symbol;
    int declared;

    if (depth > 64)
        return ~0U;
    if (value < 0)
        return 0;
    definition = mir_definition(value);
    if (definition == NULL)
        return 0;
    if (definition->has_pointer_qualifiers)
        return definition->pointee_volatile_mask;
    if (definition->opcode == MIR_CALL) {
        if (!strcmp(definition->name, "<indirect>"))
            return mir_pointer_volatile_mask(definition->src1, depth + 1) >> 1;
        symbol = find_global(definition->name);
        return symbol != NULL ? symbol->pointee_volatile_mask |
            (unsigned int)(symbol->pointee_is_volatile != 0) : 0;
    }
    if (definition->opcode == MIR_PARAM || definition->opcode == MIR_LOAD) {
        for (declared = 0; declared < mir.declared_count; ++declared)
            if (!strcmp(mir.declared_names[declared], definition->name))
                return mir.declared_pointee_volatile_masks[declared];
        symbol = find_global(definition->name);
        return symbol != NULL ? symbol->pointee_volatile_mask |
            (unsigned int)(symbol->pointee_is_volatile != 0) : 0;
    }
    if (definition->opcode == MIR_ADDRESS) {
        for (declared = 0; declared < mir.declared_count; ++declared)
            if (!strcmp(mir.declared_names[declared], definition->name))
                                return (mir.declared_pointee_volatile_masks[declared] << 1) |
                                             (unsigned int)(mir.declared_is_volatile[declared] != 0);
        symbol = find_global(definition->name);
                return (unsigned int)((definition->memory_flags & 1) != 0) |
                             (symbol != NULL ?
                                ((symbol->pointee_volatile_mask |
                                    (unsigned int)(symbol->pointee_is_volatile != 0)) << 1) |
                                (unsigned int)(symbol->is_volatile != 0) : 0);
    }
        if (definition->opcode == MIR_LOAD_INDIRECT)
                return definition->pointee_volatile_mask |
                             (mir_pointer_volatile_mask(definition->src1, depth + 1) >> 1);
        if (definition->opcode == MIR_MEMBER_ADDRESS)
                return definition->pointee_volatile_mask |
                             (unsigned int)((definition->memory_flags & MIR_MEMORY_FLAG_VOLATILE) != 0) |
                             (mir_pointer_volatile_mask(definition->src1, depth + 1) & 1U);
    if (definition->opcode == MIR_INDEX_ADDRESS ||
        definition->opcode == MIR_UNARY)
            return mir_pointer_volatile_mask(definition->src1, depth + 1);
    if (definition->opcode == MIR_BINARY || definition->opcode == MIR_PHI)
        return mir_pointer_volatile_mask(
                   definition->src1, depth + 1) |
               mir_pointer_volatile_mask(
                   definition->src2, depth + 1);
    return 0;
}

static int mir_indirect_load_pointee_is_volatile_value(int value, int depth)
{
    return (mir_pointer_volatile_mask(value, depth) & 1U) != 0;
}

static int mir_indirect_load_pointee_is_volatile(
    const struct MirInsn *load)
{
    return load == NULL || load->opcode != MIR_LOAD_INDIRECT ||
           (load->memory_flags & 1) != 0 ||
           mir_indirect_load_pointee_is_volatile_value(load->src1, 0);
}

static int mir_dominated_load_path_is_stable(
    int candidate, int instruction, const int *predecessor_offsets,
    const int *predecessors, unsigned char *visited, int *worklist)
{
    int work_count = 0;

    memset(visited, 0, (size_t)mir.count);
    worklist[work_count++] = instruction;
    visited[instruction] = 1;
    while (work_count > 0) {
        int current = worklist[--work_count];
        int predecessor_index;

        for (predecessor_index = predecessor_offsets[current];
             predecessor_index < predecessor_offsets[current + 1];
             ++predecessor_index) {
            int predecessor = predecessors[predecessor_index];

            if (predecessor == candidate)
                continue;
            if (predecessor <= 0 ||
                mir_dominated_load_memory_barrier(
                    &mir.insns[predecessor]))
                return 0;
            if (!visited[predecessor]) {
                visited[predecessor] = 1;
                worklist[work_count++] = predecessor;
            }
        }
    }
    return 1;
}

static void mir_retire_dead_dominated_load_address(int value)
{
    struct MirInsn *definition;
    int src1;
    int src2;

    if (value < 0 || mir_value_use_count(value) != 0)
        return;
    definition = mir_mutable_definition(value);
    if (definition == NULL)
        return;
    switch (definition->opcode) {
    case MIR_CONST:
    case MIR_ADDRESS:
    case MIR_STRING_ADDRESS:
    case MIR_UNARY:
    case MIR_BINARY:
    case MIR_INDEX_ADDRESS:
    case MIR_MEMBER_ADDRESS:
        break;
    default:
        return;
    }
    src1 = definition->src1;
    src2 = definition->src2;
    definition->opcode = MIR_NOP;
    definition->dst = -1;
    definition->src1 = -1;
    definition->src2 = -1;
    mir_retire_dead_dominated_load_address(src1);
    mir_retire_dead_dominated_load_address(src2);
}

static int mir_dominated_load_address_operation_count(int value, int depth)
{
    const struct MirInsn *definition;

    if (value < 0 || depth > 64)
        return 0;
    definition = mir_definition(value);
    if (definition == NULL)
        return 0;
    switch (definition->opcode) {
    case MIR_INDEX_ADDRESS:
    case MIR_MEMBER_ADDRESS:
    case MIR_BINARY:
        return 1 +
            mir_dominated_load_address_operation_count(
                definition->src1, depth + 1) +
            mir_dominated_load_address_operation_count(
                definition->src2, depth + 1);
    case MIR_UNARY:
        return mir_dominated_load_address_operation_count(
            definition->src1, depth + 1);
    default:
        return 0;
    }
}

/* Reuse a nonvolatile indirect load across branch-only CFG regions when its
 * first occurrence dominates every replacement and no possible memory write
 * lies in between.  Three occurrences and at least two address operations are
 * required so removed rematerialization pays for the longer live range. */
static int mir_eliminate_dominated_indirect_loads(void)
{
    int *predecessor_offsets;
    int *predecessors;
    int *next_predecessor;
    int *worklist;
    unsigned char *visited;
    int eliminated = 0;
    int candidate;
    int instruction;
    int mir_use_cache_saved_scope = mir_use_cache_scope_active;

    if (mir.count <= 0)
        return 0;
    mir_use_cache_scope_active = 0;
    predecessor_offsets = (int *)calloc(
        (size_t)(mir.count + 1), sizeof(*predecessor_offsets));
    next_predecessor = (int *)malloc(
        (size_t)mir.count * sizeof(*next_predecessor));
    worklist = (int *)malloc((size_t)mir.count * sizeof(*worklist));
    visited = (unsigned char *)malloc((size_t)mir.count);
    if (predecessor_offsets == NULL || next_predecessor == NULL ||
        worklist == NULL || visited == NULL)
        fatal("out of memory eliminating dominated MIR loads");

    for (instruction = 0; instruction < mir.count; ++instruction) {
        struct MirInsn *insn = &mir.insns[instruction];
        int successor;

        insn->successor_count = 0;
        if (insn->opcode == MIR_JUMP ||
            insn->opcode == MIR_BRANCH_FALSE) {
            int target = mir_find_label(insn->label);
            if (target >= 0)
                insn->successors[insn->successor_count++] = target;
        }
        if (insn->opcode == MIR_BRANCH_FALSE && instruction + 1 < mir.count)
            insn->successors[insn->successor_count++] = instruction + 1;
        else if (insn->opcode != MIR_JUMP && insn->opcode != MIR_RETURN &&
                 instruction + 1 < mir.count)
            insn->successors[insn->successor_count++] = instruction + 1;
        for (successor = 0; successor < insn->successor_count; ++successor)
            ++predecessor_offsets[insn->successors[successor] + 1];
    }
    for (instruction = 1; instruction <= mir.count; ++instruction)
        predecessor_offsets[instruction] +=
            predecessor_offsets[instruction - 1];
    predecessors = (int *)malloc(
        (size_t)predecessor_offsets[mir.count] * sizeof(*predecessors));
    if (predecessor_offsets[mir.count] != 0 && predecessors == NULL)
        fatal("out of memory indexing dominated MIR loads");
    memcpy(next_predecessor, predecessor_offsets,
           (size_t)mir.count * sizeof(*next_predecessor));
    for (instruction = 0; instruction < mir.count; ++instruction) {
        int successor;
        for (successor = 0;
             successor < mir.insns[instruction].successor_count;
             ++successor) {
            int target = mir.insns[instruction].successors[successor];
            predecessors[next_predecessor[target]++] = instruction;
        }
    }

    for (candidate = 0; candidate < mir.count; ++candidate) {
        struct MirInsn *first = &mir.insns[candidate];
        int equivalent_count = 1;

        if (first->opcode != MIR_LOAD_INDIRECT || first->memory_flags != 0 ||
            mir_indirect_load_pointee_is_volatile(first) ||
            first->bit_width != 0 || first->dst < 0 ||
            mir_dominated_load_address_operation_count(
                first->src1, 0) < 2)
            continue;
        for (instruction = candidate + 1;
             instruction < mir.count; ++instruction) {
            const struct MirInsn *next = &mir.insns[instruction];
            int same_address;
            int stable;

            if (next->opcode != MIR_LOAD_INDIRECT ||
                next->memory_flags != 0 || next->bit_width != 0 ||
                mir_indirect_load_pointee_is_volatile(next) ||
                next->type != first->type ||
                next->memory_size != first->memory_size)
                continue;
            same_address = mir_dominated_load_pure_value_equal(
                first->src1, next->src1, 0);
            stable = mir_dominated_load_path_is_stable(
                candidate, instruction, predecessor_offsets,
                predecessors, visited, worklist);
            if (same_address && stable)
                ++equivalent_count;
        }
        if (equivalent_count < 3)
            continue;
        for (instruction = candidate + 1;
             instruction < mir.count; ++instruction) {
            struct MirInsn *next = &mir.insns[instruction];
            int address;

            if (next->opcode != MIR_LOAD_INDIRECT ||
                next->memory_flags != 0 || next->bit_width != 0 ||
                mir_indirect_load_pointee_is_volatile(next) ||
                next->type != first->type ||
                next->memory_size != first->memory_size ||
                !mir_dominated_load_pure_value_equal(
                    first->src1, next->src1, 0) ||
                !mir_dominated_load_path_is_stable(
                    candidate, instruction, predecessor_offsets,
                    predecessors, visited, worklist))
                continue;
            address = next->src1;
            mir_replace_value_uses(next->dst, first->dst);
            next->opcode = MIR_NOP;
            next->dst = -1;
            next->src1 = -1;
            next->src2 = -1;
            mir_retire_dead_dominated_load_address(address);
            ++eliminated;
        }
    }
    if (eliminated != 0 && getenv("DCC_MIR_CSE_REPORT") != NULL)
        fprintf(stderr,
                "; MIR dominated-load-cse function=%s eliminated=%d\n",
                mir.name, eliminated);
    free(visited);
    free(worklist);
    free(next_predecessor);
    free(predecessors);
    free(predecessor_offsets);
    mir_invalidate_use_cache();
    mir_use_cache_scope_active = mir_use_cache_saved_scope;
    return eliminated;
}

static const struct MirInsn *mir_unsigned_widened_byte_load(
    int value, const struct MirInsn **conversion_out)
{
    const struct MirInsn *outer = mir_definition(value);
    const struct MirInsn *inner;
    const struct MirInsn *load;
    int explicit_byte_conversion = 0;

    if (outer == NULL || outer->opcode != MIR_UNARY ||
        outer->immediate != 0 || type_size(outer->type) != 2 ||
        (outer->type & TYPE_UNSIGNED) == 0)
        return NULL;
    inner = mir_definition(outer->src1);
    if (inner != NULL && inner->opcode == MIR_LOAD_INDIRECT)
        load = inner;
    else if (inner != NULL && inner->opcode == MIR_UNARY &&
             inner->immediate == 0 && type_size(inner->type) == 1 &&
             (inner->type & TYPE_UNSIGNED) != 0) {
        load = mir_definition(inner->src1);
        explicit_byte_conversion = 1;
    } else
        return NULL;
    if (load == NULL || load->opcode != MIR_LOAD_INDIRECT ||
        load->memory_flags != 0 || load->bit_width != 0 ||
        mir_indirect_load_pointee_is_volatile(load) ||
        load->memory_size != 1 || type_size(load->type) != 1 ||
        (!explicit_byte_conversion && (load->type & TYPE_UNSIGNED) == 0))
        return NULL;
    *conversion_out = outer;
    return load;
}

static int mir_adjacent_little_endian_addresses(
    const struct MirInsn *low_access, const struct MirInsn *high_access)
{
    const struct MirInsn *low_address = mir_definition(low_access->src1);
    const struct MirInsn *high_address = mir_definition(high_access->src1);
    const struct MirInsn *low_index;
    const struct MirInsn *high_index;

    if (low_address == NULL || high_address == NULL ||
        low_address->opcode != MIR_INDEX_ADDRESS ||
        high_address->opcode != MIR_INDEX_ADDRESS ||
        low_address->immediate != 1 || high_address->immediate != 1 ||
        !mir_dominated_load_pure_value_equal(
            low_address->src1, high_address->src1, 0))
        return 0;
    low_index = mir_definition(low_address->src2);
    high_index = mir_definition(high_address->src2);
    return low_index != NULL && high_index != NULL &&
           low_index->opcode == MIR_CONST &&
           high_index->opcode == MIR_CONST &&
           high_index->immediate == low_index->immediate + 1;
}

static void mir_retire_dead_endian_tree(int value)
{
    struct MirInsn *definition;
    int src1;
    int src2;

    if (value < 0 || mir_value_use_count(value) != 0)
        return;
    definition = mir_mutable_definition(value);
    if (definition == NULL)
        return;
    switch (definition->opcode) {
    case MIR_CONST:
    case MIR_ADDRESS:
    case MIR_STRING_ADDRESS:
    case MIR_UNARY:
    case MIR_BINARY:
    case MIR_INDEX_ADDRESS:
    case MIR_MEMBER_ADDRESS:
    case MIR_LOAD_INDIRECT:
        break;
    default:
        return;
    }
    src1 = definition->src1;
    src2 = definition->src2;
    definition->opcode = MIR_NOP;
    definition->dst = -1;
    definition->src1 = -1;
    definition->src2 = -1;
    mir_retire_dead_endian_tree(src1);
    mir_retire_dead_endian_tree(src2);
}

static int mir_endian_loads_are_straight_line(
    const struct MirInsn *low_load, const struct MirInsn *high_load)
{
    int low = (int)(low_load - mir.insns);
    int high = (int)(high_load - mir.insns);
    int instruction;

    if (low < 0 || high <= low || high >= mir.count)
        return 0;
    for (instruction = low + 1; instruction < high; ++instruction) {
        const struct MirInsn *insn = &mir.insns[instruction];

        if (mir_dominated_load_memory_barrier(insn) ||
            insn->opcode == MIR_LABEL || insn->opcode == MIR_JUMP ||
            insn->opcode == MIR_BRANCH_FALSE || insn->opcode == MIR_RETURN)
            return 0;
    }
    return 1;
}

/* Fold unsigned `p[n] | (p[n + 1] << 8)` into one native little-endian
 * 16-bit indirect load.  The ordinary load opcode already owns the target
 * semantics; this pass only proves the source expression denotes adjacent
 * nonvolatile bytes and retires the now-dead widening/shift tree. */
/* Canonicalize complementary logical shifts of the same unsigned word.
 * Distinct named loads are equivalent only within a memory-barrier-free
 * straight-line region; volatile reads and side-effecting operands stay put. */
static int mir_rotate_same_source(int left, int right)
{
    const struct MirInsn *a = mir_definition(left);
    const struct MirInsn *b = mir_definition(right);
    int at, as, ao, bt, bs, bo;

    if (left == right)
        return 1;
    return a != NULL && b != NULL && a->opcode == MIR_LOAD &&
           b->opcode == MIR_LOAD && a->memory_flags == 0 && b->memory_flags == 0 &&
           a->object == b->object && !strcmp(a->name, b->name) &&
           mir_scalar_memory_location(a, &at, &as, &ao) &&
           mir_scalar_memory_location(b, &bt, &bs, &bo) &&
           at == bt && as == bs && ao == bo &&
           (a < b ? mir_endian_loads_are_straight_line(a, b)
                  : mir_endian_loads_are_straight_line(b, a));
}

/* Fuse an unsigned x ^ (x << k) / x ^ (x >> k) DAG before allocation.
 * Exact snapshots (or barrier-free identical named reads) preserve effects;
 * shared shifts and undefined counts stay on the ordinary path. */
static int mir_combine_unsigned_xorshifts(void)
{
    int i, changed = 0;
    for (i = 0; i < mir.count; ++i) {
        struct MirInsn *combine = &mir.insns[i], *shift;
        const struct MirInsn *count;
        int operand, old_shift;
        if (combine->opcode != MIR_BINARY || combine->immediate != '^' ||
            combine->type != (TYPE_LONG | TYPE_UNSIGNED) ||
            combine->secondary_offset != combine->type) continue;
        shift = mir_mutable_definition(combine->src2);
        operand = combine->src1;
        if (shift == NULL || shift->opcode != MIR_BINARY ||
            (shift->immediate != TOK_SHL && shift->immediate != TOK_SHR)) {
            shift = mir_mutable_definition(combine->src1);
            operand = combine->src2;
        }
        if (shift == NULL || shift->opcode != MIR_BINARY ||
            (shift->immediate != TOK_SHL && shift->immediate != TOK_SHR) ||
            shift->type != combine->type || shift->secondary_offset != combine->type ||
            mir_value_use_count(shift->dst) != 1 ||
            !mir_rotate_same_source(operand, shift->src1)) continue;
        count = mir_definition(shift->src2);
        if (count == NULL || count->opcode != MIR_CONST ||
            count->immediate < 0 || count->immediate >= 32) continue;
        old_shift = shift->dst;
        combine->immediate = shift->immediate == TOK_SHL ? MIR_OP_XOR_SHL32 : MIR_OP_XOR_SHR32;
        combine->src1 = shift->src1;
        combine->src2 = shift->src2;
        mir_invalidate_use_cache();
        mir_retire_dead_endian_tree(old_shift);
        ++changed;
    }
    return changed;
}

static void mir_combine_unsigned_rotates(void)
{
    int saved_scope = mir_use_cache_scope_active;
    int i;

    mir_use_cache_scope_active = 0;
    for (i = 0; i < mir.count; ++i) {
        struct MirInsn *combine = &mir.insns[i];
        struct MirInsn *left;
        struct MirInsn *right;
        const struct MirInsn *lc;
        const struct MirInsn *rc;
        int old_left, old_right, old_source;

        if (combine->opcode != MIR_BINARY || combine->immediate != '|' ||
            type_size(combine->type) != 4 ||
            (combine->type & TYPE_UNSIGNED) == 0 || type_ptr_depth(combine->type) != 0)
            continue;
        left = mir_mutable_definition(combine->src1);
        right = mir_mutable_definition(combine->src2);
        if (left == NULL || right == NULL)
            continue;
        if (left->immediate == TOK_SHR) {
            struct MirInsn *swap = left;
            left = right;
            right = swap;
        }
        if (left->opcode != MIR_BINARY || right->opcode != MIR_BINARY ||
            left->immediate != TOK_SHL || right->immediate != TOK_SHR ||
            type_size(left->secondary_offset) != 4 ||
            type_size(right->secondary_offset) != 4 ||
            (right->secondary_offset & TYPE_UNSIGNED) == 0 ||
            !mir_rotate_same_source(left->src1, right->src1) ||
            mir_value_use_count(left->dst) != 1 ||
            mir_value_use_count(right->dst) != 1)
            continue;
        lc = mir_definition(left->src2);
        rc = mir_definition(right->src2);
        if (lc == NULL || rc == NULL || lc->opcode != MIR_CONST ||
            rc->opcode != MIR_CONST || lc->immediate < 1 || lc->immediate > 31 ||
            rc->immediate != 32 - lc->immediate)
            continue;
        old_left = combine->src1;
        old_right = combine->src2;
        old_source = right->src1;
        combine->immediate = MIR_OP_ROTL32;
        combine->src1 = left->src1;
        combine->src2 = left->src2;
        mir_retire_dead_endian_tree(old_left);
        mir_retire_dead_endian_tree(old_right);
        /* Named loads are not retired by the byte-load tree helper. */
        if (old_source != combine->src1 && mir_value_use_count(old_source) == 0) {
            struct MirInsn *dead = mir_mutable_definition(old_source);
            if (dead != NULL && dead->opcode == MIR_LOAD && dead->memory_flags == 0) {
                dead->opcode = MIR_NOP;
                dead->dst = dead->src1 = dead->src2 = -1;
            }
        }
    }
    mir_invalidate_use_cache();
    mir_use_cache_scope_active = saved_scope;
}

/* Embedded byte-fold expressions are common in checksums and byte patterns.
 * Leaf byte functions already have their own demand-driven emitter. Here a
 * final unsigned-char cast lets us combine (x&255)^(x>>8)^constant without
 * computing either unused high byte. Keep shared subexpressions and distinct
 * or volatile memory snapshots on the original paths. */
static void mir_combine_embedded_byte_folds(void)
{
    int saved_scope = mir_use_cache_scope_active;
    int i;

    if (type_size(mir.return_type) == 1)
        return;
    mir_use_cache_scope_active = 0;
    for (i = 0; i < mir.count; ++i) {
        struct MirInsn *cast = &mir.insns[i];
        struct MirInsn *outer, *inner, *low, *high;
        const struct MirInsn *constant, *mask, *shift;
        int old_tree, old_high_source;
        int word_fold=cast->opcode==MIR_BINARY && cast->immediate=='^' &&
                      cast->type==(TYPE_INT|TYPE_UNSIGNED);

        if (!word_fold && (cast->opcode != MIR_UNARY || cast->immediate != 0 ||
            cast->type != (TYPE_CHAR | TYPE_UNSIGNED)))
            continue;
        if(word_fold) {
            int use,byte_cast=0;
            for(use=mir_next_use(cast->dst,-1);use>=0;use=mir_next_use(cast->dst,use))
                if(mir.insns[use].opcode==MIR_UNARY && mir.insns[use].immediate==0 &&
                   mir.insns[use].type==(TYPE_CHAR|TYPE_UNSIGNED)) byte_cast=1;
            if(byte_cast) continue;
        }
        outer = word_fold ? cast : mir_mutable_definition(cast->src1);
        if (outer == NULL || outer->opcode != MIR_BINARY || outer->immediate != '^' ||
            type_size(outer->secondary_offset) != 2 || (!word_fold && mir_value_use_count(outer->dst) != 1))
            continue;
        inner = mir_mutable_definition(outer->src1);
        constant = mir_definition(outer->src2);
        if (inner == NULL || inner->opcode != MIR_BINARY || inner->immediate != '^' ||
            constant == NULL || constant->opcode != MIR_CONST ||
            type_size(inner->secondary_offset) != 2 || mir_value_use_count(inner->dst) != 1)
            continue;
        low = mir_mutable_definition(inner->src1);
        high = mir_mutable_definition(inner->src2);
        if (low != NULL && low->immediate == TOK_SHR) {
            struct MirInsn *swap = low; low = high; high = swap;
        }
        if (low == NULL || high == NULL || low->opcode != MIR_BINARY ||
            high->opcode != MIR_BINARY || low->immediate != '&' || high->immediate != TOK_SHR ||
            low->secondary_offset != (TYPE_INT | TYPE_UNSIGNED) ||
            high->secondary_offset != (TYPE_INT | TYPE_UNSIGNED) ||
            !mir_rotate_same_source(low->src1, high->src1) ||
            mir_value_use_count(low->dst) != 1 || mir_value_use_count(high->dst) != 1)
            continue;
        mask = mir_definition(low->src2);
        shift = mir_definition(high->src2);
        if (mask == NULL || mask->opcode != MIR_CONST ||
            (mask->immediate & 255L) != 255L || shift == NULL ||
            shift->opcode != MIR_CONST || shift->immediate != 8)
            continue;
        if(word_fold && ((mask->immediate&65535L)!=255 ||
                         (constant->immediate&65535L)>255)) continue;
        old_tree = word_fold ? inner->dst : cast->src1;
        old_high_source = high->src1;
        cast->opcode = MIR_BINARY;
        cast->immediate = MIR_OP_BYTE_FOLD16;
        cast->secondary_offset = TYPE_INT | TYPE_UNSIGNED;
        cast->src1 = low->src1;
        cast->src2 = outer->src2;
        mir_retire_dead_endian_tree(old_tree);
        if (old_high_source != cast->src1 && mir_value_use_count(old_high_source) == 0) {
            struct MirInsn *dead = mir_mutable_definition(old_high_source);
            if (dead != NULL && dead->opcode == MIR_LOAD && dead->memory_flags == 0) {
                dead->opcode = MIR_NOP;
                dead->dst = dead->src1 = dead->src2 = -1;
            }
        }
    }
    mir_invalidate_use_cache();
    mir_use_cache_scope_active = saved_scope;
}

/* Retire just the pure expression nodes, retaining all memory snapshots,
 * volatile reads and calls even when their arithmetic result becomes dead. */
static void mir_retire_dead_byte_expression(int value)
{
    struct MirInsn *d=mir_mutable_definition(value);
    int a,b;
    if(d==NULL || mir_value_use_count(value)!=0 ||
       (d->opcode!=MIR_UNARY && d->opcode!=MIR_BINARY && d->opcode!=MIR_CONST)) return;
    a=d->src1; b=d->src2;
    d->opcode=MIR_NOP; d->dst=d->src1=d->src2=-1;
    mir_invalidate_use_cache();
    if(a>=0) mir_retire_dead_byte_expression(a);
    if(b>=0) mir_retire_dead_byte_expression(b);
}

static int mir_byte_fold_sources_equal(int left,int right)
{
    const struct MirInsn *a=mir_definition(left),*b=mir_definition(right);
    int i,j,first,last;
    if(mir_rotate_same_source(left,right)) return 1;
    if(a==NULL || b==NULL || a->opcode!=MIR_LOAD || b->opcode!=MIR_LOAD ||
       a->memory_flags!=0 || b->memory_flags!=0 || a->object<0 ||
       a->object!=b->object || a->type!=b->type ||
       a->object>=mir.object_count ||
       (mir.objects[a->object].storage!=SC_LOCAL && mir.objects[a->object].storage!=SC_PARAM) ||
       mir_object_address_taken(a->object)) return 0;
    first=(int)((a<b?a:b)-mir.insns); last=(int)((a<b?b:a)-mir.insns);
    for(i=first+1;i<last;++i) {
        const struct MirInsn *d=&mir.insns[i];
        if((d->opcode==MIR_JUMP || d->opcode==MIR_BRANCH_FALSE) &&
           mir_find_label(d->label)<=i) return 0;
        if(d->opcode==MIR_CALL || d->opcode==MIR_CALL_AGGREGATE || d->opcode==MIR_OPAQUE ||
           (d->opcode==MIR_STORE && (d->object==a->object || !strcmp(d->name,a->name)))) return 0;
    }
    for(i=0;i<mir.count;++i) {
        if(i>=first && i<last) continue;
        for(j=0;j<mir.insns[i].successor_count;++j)
            if(mir.insns[i].successors[j]>first && mir.insns[i].successors[j]<=last)
                return 0;
    }
    return 1;
}

static const struct MirInsn *mir_unsigned_byte_origin_for_equality(int value)
{
    const struct MirInsn *d=mir_definition(value);
    int depth=0;
    while(d!=NULL && ++depth<12) {
        if(d->type==(TYPE_CHAR|TYPE_UNSIGNED)) return d;
        if(d->opcode==MIR_BINARY && d->immediate==MIR_OP_BYTE_FOLD16) return d;
        if(d->opcode!=MIR_UNARY || d->immediate!=0 || type_size(d->type)!=2 ||
           type_is_float(d->type) || type_ptr_depth(d->type)!=0) return NULL;
        d=mir_definition(d->src1);
    }
    return NULL;
}

static int mir_low_byte_expression_match(int left,int right,int *budget,int arithmetic)
{
    const struct MirInsn *a=mir_definition(left),*b=mir_definition(right);
    if(--*budget<0 || a==NULL || b==NULL) return 0;
    if(left==right) return 1;
    if(a->opcode==MIR_UNARY && a->immediate==0 && type_size(a->type)<=2 &&
       !type_is_bool(a->type) && !type_is_float(a->type) && type_ptr_depth(a->type)==0)
        return mir_low_byte_expression_match(a->src1,right,budget,arithmetic);
    if(b->opcode==MIR_UNARY && b->immediate==0 && type_size(b->type)<=2 &&
       !type_is_bool(b->type) && !type_is_float(b->type) && type_ptr_depth(b->type)==0)
        return mir_low_byte_expression_match(left,b->src1,budget,arithmetic);
    if(a->opcode==MIR_CONST && b->opcode==MIR_CONST)
        return ((a->immediate^b->immediate)&255L)==0;
    if(mir_byte_fold_sources_equal(left,right)) return 1;
    if(a->opcode!=MIR_BINARY || b->opcode!=MIR_BINARY || a->immediate!=b->immediate ||
       type_size(a->secondary_offset)!=2 || type_size(b->secondary_offset)!=2) return 0;
    if(a->immediate==MIR_OP_BYTE_FOLD16) {
        const struct MirInsn *ka=mir_definition(a->src2),*kb=mir_definition(b->src2);
        return ka!=NULL && kb!=NULL && ka->opcode==MIR_CONST && kb->opcode==MIR_CONST &&
               ((ka->immediate^kb->immediate)&255L)==0 &&
               mir_byte_fold_sources_equal(a->src1,b->src1);
    }
    if(a->immediate!='&' && a->immediate!='|' && a->immediate!='^' &&
       (!arithmetic || (a->immediate!='+' && a->immediate!='-' && a->immediate!='*'))) return 0;
    return mir_low_byte_expression_match(a->src1,b->src1,budget,arithmetic) &&
           mir_low_byte_expression_match(a->src2,b->src2,budget,arithmetic);
}

static int mir_low_byte_expressions_equal(int left,int right,int *budget)
{
    return mir_low_byte_expression_match(left,right,budget,0);
}

int mir_instruction_dominates_by_reachability(int first,int second)
{
    unsigned char *seen;
    int *queue,head=0,tail=0,i,result=1;
    seen=(unsigned char *)calloc((size_t)mir.count,1);
    queue=(int *)malloc((size_t)mir.count*sizeof(int));
    if(seen==NULL || queue==NULL) fatal("out of memory checking byte expression dominance");
    if(first!=0) { queue[tail++]=0; seen[0]=1; }
    while(head<tail) {
        int at=queue[head++];
        if(at==second) { result=0; break; }
        for(i=0;i<mir.insns[at].successor_count;++i) {
            int next=mir.insns[at].successors[i];
            if(next!=first && !seen[next]) { seen[next]=1; queue[tail++]=next; }
        }
    }
    free(queue); free(seen); return result;
}

static int mir_forward_named_byte_stores(void)
{
    int i,j,k,changed=0;
    for(i=0;i<mir.count;++i) {
        struct MirInsn *load=&mir.insns[i];
        struct MirResolvedNamedAddress address;
        int candidate=-1,valid=1;
        if(load->opcode!=MIR_LOAD_INDIRECT || load->memory_flags || load->bit_width ||
           load->type!=(TYPE_CHAR|TYPE_UNSIGNED) || load->memory_size!=1 ||
           mir_indirect_load_pointee_is_volatile(load) ||
           !mir_resolve_named_address(load->src1,&address) ||
           (address.storage!=SC_GLOBAL && address.storage!=SC_LOCAL)) continue;
        for(j=i-1;j>=0;--j) {
            const struct MirInsn *d=&mir.insns[j];
            if((d->opcode==MIR_JUMP || d->opcode==MIR_BRANCH_FALSE) && mir_find_label(d->label)<=j) break;
            if(d->opcode==MIR_STORE_INDIRECT) {
                struct MirResolvedNamedAddress written;
                if(!mir_resolve_named_address(d->src1,&written) ||
                   (written.storage!=SC_GLOBAL && written.storage!=SC_LOCAL) ||
                   d->memory_flags || d->bit_width) break;
                if(address.storage!=written.storage || strcmp(address.base_name,written.base_name)) continue;
                if(written.offset+d->memory_size<=address.offset || written.offset>address.offset) continue;
                if(written.offset==address.offset && d->memory_size==1 &&
                   mir_definition(d->src2)!=NULL && mir_definition(d->src2)->type==load->type)
                    candidate=j;
                break;
            }
            if(d->opcode==MIR_STORE) {
                int type,storage,offset;
                if(!mir_scalar_memory_location(d,&type,&storage,&offset) ||
                   (((address.storage==SC_GLOBAL && (storage==SC_GLOBAL || storage==SC_EXTERN)) ||
                     (address.storage==SC_LOCAL && storage==SC_LOCAL)) &&
                    !strcmp(d->name,address.base_name))) break;
                continue;
            }
            if(mir_dominated_load_memory_barrier(d)) break;
        }
        if(candidate<0 || !mir_instruction_dominates_by_reachability(candidate,i)) continue;
        for(j=0;j<mir.count && valid;++j) {
            if(j>=candidate && j<i) continue;
            for(k=0;k<mir.insns[j].successor_count;++k)
                if(mir.insns[j].successors[k]>candidate && mir.insns[j].successors[k]<=i) valid=0;
        }
        if(!valid) continue;
        mir_replace_value_uses(load->dst,mir.insns[candidate].src2);
        j=load->src1; load->opcode=MIR_NOP; load->dst=load->src1=load->src2=-1;
        mir_invalidate_use_cache(); mir_retire_dead_dominated_load_address(j); ++changed;
    }
    return changed;
}

static int mir_reuse_repeated_byte_folds(void)
{
    int i,j,repeated=0,changed=0;
    for(i=0;i<mir.count;++i)
        if(mir.insns[i].opcode==MIR_BINARY && mir.insns[i].immediate==MIR_OP_BYTE_FOLD16)
            ++repeated;
    if(repeated<3) return 0;
    for(i=0;i<mir.count;++i) {
        struct MirInsn *d=&mir.insns[i];
        if(d->opcode!=MIR_BINARY || d->immediate!=MIR_OP_BYTE_FOLD16) continue;
        for(j=0;j<i;++j) {
            const struct MirInsn *prior=&mir.insns[j],*a,*b;
            if(prior->opcode!=MIR_BINARY || prior->immediate!=d->immediate ||
               prior->type!=d->type || !mir_byte_fold_sources_equal(prior->src1,d->src1)) continue;
            a=mir_definition(prior->src2); b=mir_definition(d->src2);
            if(a==NULL || b==NULL || a->opcode!=MIR_CONST || b->opcode!=MIR_CONST ||
               ((a->immediate^b->immediate)&255L)!=0 ||
               !mir_instruction_dominates_by_reachability(j,i)) continue;
            mir_replace_value_uses(d->dst,prior->dst);
            d->opcode=MIR_NOP; d->dst=d->src1=d->src2=-1;
            mir_invalidate_use_cache(); ++changed; break;
        }
    }
    return changed;
}

static void mir_fold_identical_byte_checks(void)
{
    int i;
    for(i=0;i<mir.count;++i) {
        struct MirInsn *c=&mir.insns[i];
        const struct MirInsn *a,*b;
        int left,right,result;
        if(c->opcode!=MIR_BINARY || (c->immediate!=TOK_EQ && c->immediate!=TOK_NE)) continue;
        a=mir_unsigned_byte_origin_for_equality(c->src1);
        b=mir_unsigned_byte_origin_for_equality(c->src2);
        if(a==NULL || b==NULL) continue;
        {
            int budget=64;
            if(!mir_low_byte_expressions_equal(a->dst,b->dst,&budget)) continue;
        }
        left=c->src1; right=c->src2; result=c->immediate==TOK_EQ;
        c->opcode=MIR_CONST; c->src1=c->src2=-1; c->immediate=result; c->secondary_offset=0;
        mir_invalidate_use_cache();
        mir_retire_dead_byte_expression(left); mir_retire_dead_byte_expression(right);
    }
}

static int mir_combine_little_endian_byte_loads(void)
{
    int mir_use_cache_saved_scope = mir_use_cache_scope_active;
    int combined = 0;
    int instruction;

    mir_use_cache_scope_active = 0;
    for (instruction = 0; instruction < mir.count; ++instruction) {
        struct MirInsn *combine = &mir.insns[instruction];
        const struct MirInsn *low_conversion;
        const struct MirInsn *high_conversion;
        const struct MirInsn *low_load;
        const struct MirInsn *high_load;
        struct MirInsn *shift;
        struct MirInsn *shift_amount;
        int combined_value;
        int high_tree;

        if (combine->opcode != MIR_BINARY || combine->immediate != '|' ||
            type_size(combine->type) != 2 ||
            (combine->type & TYPE_UNSIGNED) == 0)
            continue;
        low_load = mir_unsigned_widened_byte_load(
            combine->src1, &low_conversion);
        shift = mir_mutable_definition(combine->src2);
        if (low_load == NULL || shift == NULL ||
            shift->opcode != MIR_BINARY || shift->immediate != TOK_SHL ||
            type_size(shift->type) != 2 ||
            (shift->type & TYPE_UNSIGNED) == 0)
            continue;
        high_load = mir_unsigned_widened_byte_load(
            shift->src1, &high_conversion);
        shift_amount = mir_mutable_definition(shift->src2);
        if (high_load == NULL || shift_amount == NULL ||
            shift_amount->opcode != MIR_CONST ||
            shift_amount->immediate != 8 ||
            mir_value_use_count(low_load->dst) != 1 ||
            mir_value_use_count(low_conversion->dst) != 1 ||
            !mir_endian_loads_are_straight_line(low_load, high_load) ||
            !mir_adjacent_little_endian_addresses(low_load, high_load))
            continue;

        combined_value = combine->dst;
        high_tree = shift->dst;
        mir_replace_value_uses(combined_value, low_load->dst);
        ((struct MirInsn *)low_load)->type = TYPE_INT | TYPE_UNSIGNED;
        ((struct MirInsn *)low_load)->memory_size = 2;
        combine->opcode = MIR_NOP;
        combine->dst = -1;
        combine->src1 = -1;
        combine->src2 = -1;
        mir_retire_dead_endian_tree(high_tree);
        mir_retire_dead_dominated_load_address(low_conversion->dst);
        ++combined;
    }
    if (combined != 0 && getenv("DCC_MIR_CSE_REPORT") != NULL)
        fprintf(stderr,
                "; MIR little-endian-load function=%s combined=%d\n",
                mir.name, combined);
    mir_invalidate_use_cache();
    mir_use_cache_scope_active = mir_use_cache_saved_scope;
    return combined;
}

static int mir_endian_store_byte_value(int value)
{
    int budget = 16;

    while (budget-- > 0) {
        const struct MirInsn *insn = mir_definition(value);
        const struct MirInsn *mask;

        if (insn == NULL || type_is_float(insn->type) ||
            type_ptr_depth(insn->type) != 0 || type_is_bool(insn->type) ||
            (type_size(insn->type) != 1 && type_size(insn->type) != 2))
            return -1;
        if (insn->opcode == MIR_UNARY && insn->immediate == 0 &&
            insn->memory_flags == 0) {
            value = insn->src1;
            continue;
        }
        if (insn->opcode == MIR_BINARY && insn->immediate == '&' &&
            insn->memory_flags == 0) {
            mask = mir_definition(insn->src2);
            if (mask != NULL && mask->opcode == MIR_CONST &&
                mask->immediate == 255) {
                value = insn->src1;
                continue;
            }
        }
        return value;
    }
    return -1;
}

static int mir_is_nonvolatile_byte_store(const struct MirInsn *insn)
{
    return insn->opcode == MIR_STORE_INDIRECT && insn->memory_size == 1 &&
        type_size(insn->type) == 1 && !type_is_bool(insn->type) &&
        insn->memory_flags == 0 && insn->bit_width == 0 &&
        !mir_indirect_load_pointee_is_volatile_value(insn->src1, 0);
}

/* Delaying the first store must not cross an observer or a memory mutation.
 * The second store then writes both bytes in their original order. */
int mir_combine_little_endian_byte_stores(void)
{
    int saved_scope = mir_use_cache_scope_active;
    int combined = 0;
    int low;

    mir_use_cache_scope_active = 0;
    mir_invalidate_use_cache();
    for (low = 0; low < mir.count; ++low) {
        struct MirInsn *first = &mir.insns[low];
        const struct MirInsn *source;
        int value;
        int high;

        if (!mir_is_nonvolatile_byte_store(first))
            continue;
        value = mir_endian_store_byte_value(first->src2);
        source = mir_definition(value);
        if (source == NULL || type_size(source->type) != 2)
            continue;
        for (high = low + 1; high < mir.count; ++high) {
            struct MirInsn *second = &mir.insns[high];
            const struct MirInsn *shift;
            const struct MirInsn *amount;
            int low_tree;
            int high_tree;
            int low_address;
            int high_address;

            switch (second->opcode) {
            case MIR_NOP:
            case MIR_CONST:
            case MIR_ADDRESS:
            case MIR_STRING_ADDRESS:
            case MIR_UNARY:
            case MIR_BINARY:
            case MIR_INDEX_ADDRESS:
            case MIR_MEMBER_ADDRESS:
                continue;
            default:
                break;
            }
            if (!mir_is_nonvolatile_byte_store(second))
                break;
            shift = mir_definition(mir_endian_store_byte_value(second->src2));
            if (shift == NULL || shift->opcode != MIR_BINARY ||
                shift->immediate != TOK_SHR || shift->src1 != value ||
                shift->memory_flags != 0 ||
                type_size(shift->type) != 2 ||
                type_size(shift->secondary_offset) != 2 ||
                type_ptr_depth(shift->secondary_offset) != 0 ||
                type_is_float(shift->secondary_offset))
                break;
            amount = mir_definition(shift->src2);
            if (amount == NULL || amount->opcode != MIR_CONST ||
                amount->immediate != 8 ||
                !mir_adjacent_little_endian_addresses(first, second))
                break;

            low_tree = first->src2;
            high_tree = second->src2;
            low_address = first->src1;
            high_address = second->src1;
            second->src1 = low_address;
            second->src2 = value;
            second->type = source->type;
            second->memory_size = 2;
            first->opcode = MIR_NOP;
            first->src1 = -1;
            first->src2 = -1;
            mir_retire_dead_dominated_load_address(low_tree);
            mir_retire_dead_dominated_load_address(high_tree);
            mir_retire_dead_dominated_load_address(high_address);
            ++combined;
            break;
        }
    }
    if (combined != 0 && getenv("DCC_MIR_CSE_REPORT") != NULL)
        fprintf(stderr,
                "; MIR little-endian-store function=%s combined=%d\n",
                mir.name, combined);
    mir_invalidate_use_cache();
    mir_use_cache_scope_active = saved_scope;
    return combined;
}

/* A compound literal's type fallback comes from its first store, which can
 * be a zero-fill or a later member's designated store. The offset-0 store may
 * be narrowed to that type only when its constant still fits: the zero-fill
 * has already cleared the bytes above it. */
static int mir_clit_store_may_narrow(const struct MirInsn *store,
                                     int named_type)
{
    const struct MirInsn *value;
    int bits = type_size(named_type) * 8;

    if (type_size(named_type) >= store->memory_size)
        return 1;
    value = store->src1 >= 0 ? mir_mutable_definition(store->src1) : NULL;
    return value != NULL && value->opcode == MIR_CONST && bits > 0 &&
           bits < 32 && value->immediate >= 0 &&
           value->immediate < (1L << bits);
}

static int mir_named_type(const char *name)
{
    struct Sym *global;
    int object;
    int i;

    if (name == NULL || name[0] == 0)
        return 0;
    object = mir_find_object(name);
    if (object >= 0)
        return mir.objects[object].type;
    for (i = 0; i < mir.declared_count; ++i)
        if (strcmp(mir.declared_names[i], name) == 0)
            return mir.declared_types[i];
    global = find_global(name);
    if (global != NULL)
        return global->type;
    for (i = 0; i < mir.count; ++i)
        if (mir.insns[i].name[0] != 0 &&
            strcmp(mir.insns[i].name, name) == 0 &&
            mir.insns[i].type != 0 &&
            (mir.insns[i].opcode == MIR_STORE ||
             mir.insns[i].opcode == MIR_PARAM ||
             mir.insns[i].opcode == MIR_LOAD))
            return mir.insns[i].type;
    return 0;
}

int mir_declared_location(const char *name, int *type, int *storage,
                                 int *offset)
{
    int i;
    i = mir_declared_index(name);
    if (i >= 0) {
        if (type != NULL)
            *type = mir.declared_types[i];
        if (storage != NULL)
            *storage = mir.declared_storage[i];
        if (offset != NULL)
            *offset = mir.declared_offsets[i];
        return 1;
    }
    return 0;
}

int mir_declared_type_is_unstable(const char *name)
{
    int i = mir_declared_index(name);
    return i < 0 ? 0 : mir.declared_type_unstable[i];
}

const char *mir_declared_link_name(const char *name)
{
    int declared;
    for (declared = 0; declared < mir.declared_count; ++declared)
        if (strcmp(mir.declared_names[declared], name) == 0 &&
            mir.declared_link_names[declared][0] != 0)
            return mir.declared_link_names[declared];
    return name;
}

static int mir_declared_elem_size(const char *name)
{
    int i = mir_declared_index(name);
    return i < 0 ? 0 : mir.declared_elem_sizes[i];
}

static int mir_declared_object_size(const char *name)
{
    int i = mir_declared_index(name);
    return i < 0 ? 0 : mir.declared_sizes[i];
}

static int mir_declared_subobject_size(const char *name, int depth)
{
    int i;
    int dimension;
    i = mir_declared_index(name);
    if (i >= 0) {
        int size = mir.declared_sizes[i];
        for (dimension = 0;
             dimension < depth &&
             dimension < mir.declared_dim_counts[i];
             ++dimension) {
            if (mir.declared_dims[i][dimension] <= 0)
                return 0;
            size /= mir.declared_dims[i][dimension];
        }
        return size;
    }
    return 0;
}

static int mir_declared_has_dynamic_stride(const char *name)
{
    int i = mir_declared_index(name);
    return i < 0 ? 0 : mir.declared_dynamic_strides[i];
}

int mir_declared_is_vla_object(const char *name)
{
    int i = mir_declared_index(name);
    return i < 0 ? 0 : mir.declared_is_vla[i];
}

static int mir_declared_is_array_object(const char *name)
{
    int i = mir_declared_index(name);
    return i < 0 ? 0 : mir.declared_is_array[i] && !mir.declared_is_vla[i];
}

static struct MirInsn *mir_insert_instruction_before(int index, int opcode);

/* Scale the integer operand of a pointer-plus-integer sum whose pointer type
 * became known only after lowering. */
static void mir_repair_pointer_offset_scaling(void)
{
    int i;

    for (i = 0; i < mir.count; ++i)
        if (mir.insns[i].opcode == MIR_BINARY &&
            (mir.insns[i].immediate == '+' ||
             mir.insns[i].immediate == '-') &&
            type_ptr_depth(mir.insns[i].type) == 0) {
            struct MirInsn *left =
                mir_mutable_definition(mir.insns[i].src1);
            struct MirInsn *right =
                mir_mutable_definition(mir.insns[i].src2);
            struct MirInsn *pointer = NULL;
            struct MirInsn *offset = NULL;
            if (left != NULL && type_ptr_depth(left->type) > 0 &&
                right != NULL && type_ptr_depth(right->type) == 0) {
                pointer = left;
                offset = right;
            } else if (mir.insns[i].immediate == '+' && right != NULL &&
                       type_ptr_depth(right->type) > 0 && left != NULL &&
                       type_ptr_depth(left->type) == 0) {
                pointer = right;
                offset = left;
            }
            if (pointer != NULL && offset != NULL) {
                int stride = type_index_elem_size(pointer->type);
                int pointer_type = pointer->type;
                int pointer_value = pointer->dst;
                int offset_value = offset->dst;

                if (stride > 1 && offset->opcode == MIR_CONST &&
                    mir_value_use_count(offset_value) == 1) {
                    offset->immediate *= stride;
                } else if (stride > 1) {
                    int scale_value = mir_new_value();
                    int scaled_value = mir_new_value();
                    struct MirInsn *inserted =
                        mir_insert_instruction_before(i++, MIR_CONST);

                    inserted->dst = scale_value;
                    inserted->type = TYPE_INT;
                    inserted->immediate = stride;
                    inserted = mir_insert_instruction_before(i++, MIR_BINARY);
                    inserted->dst = scaled_value;
                    inserted->src1 = offset_value;
                    inserted->src2 = scale_value;
                    inserted->type = TYPE_INT;
                    inserted->secondary_offset = TYPE_INT;
                    inserted->immediate = '*';
                    offset_value = scaled_value;
                }
                mir.insns[i].src1 = pointer_value;
                mir.insns[i].src2 = offset_value;
                mir.insns[i].type = pointer_type;
                mir.insns[i].secondary_offset = TYPE_INT;
            }
        }
}

static void mir_repair_array_subscript(struct MirInsn *insn)
{
    const struct MirInsn *base;
    int depth;
    int decl;
    int type;
    int stride;
    int dimension;
    /* Neutralized declaration probes can retain this lowering-only marker. */
    if (insn->opcode == MIR_NOP) {
        insn->memory_flags &= ~MIR_MEMORY_FLAG_SUBSCRIPT_VALUE;
        return;
    }
    if (insn->opcode == MIR_LOAD_INDIRECT &&
        (insn->memory_flags & MIR_MEMORY_FLAG_SUBSCRIPT_VALUE) != 0)
        insn->memory_flags &= ~MIR_MEMORY_FLAG_SUBSCRIPT_VALUE;
    else if (insn->opcode != MIR_INDEX_ADDRESS)
        return;
    if (insn->src1 < 0)
        return;
    depth = insn->opcode == MIR_INDEX_ADDRESS;
    base = mir_definition(insn->src1);
    while (base != NULL && base->opcode == MIR_INDEX_ADDRESS) {
        ++depth;
        base = mir_definition(base->src1);
    }
    if (depth == 0 || base == NULL ||
        (base->opcode != MIR_LOAD && base->opcode != MIR_ADDRESS) ||
        base->name[0] == 0)
        return;
    for (decl = 0; decl < mir.declared_count; ++decl)
        if (strcmp(mir.declared_names[decl], base->name) == 0)
            break;
    if (decl == mir.declared_count || depth > mir.declared_dim_counts[decl])
        return;
    if (base->opcode == MIR_LOAD ? !mir.declared_is_vla[decl]
                                : !mir.declared_is_array[decl])
        return;

    /* An index under a deferred block declaration was built without its
     * dimensions. An intermediate array row decays to its address. */
    if (insn->opcode == MIR_LOAD_INDIRECT) {
        if (depth < mir.declared_dim_counts[decl]) {
            mir_replace_value_uses(insn->dst, insn->src1);
            insn->opcode = MIR_NOP;
            insn->dst = -1;
        }
        return;
    }
    /* The fixed-array root already gets its row stride from the named
     * address below. Inner subscripts need the remaining dimensions. */
    if (base->opcode == MIR_ADDRESS && depth == 1)
        return;
    type = mir.declared_types[decl];
    stride = type_size(type);
    if (stride <= 0)
        return;
    insn->memory_size = stride;
    insn->type = type_add_ptr(type);
    for (dimension = depth; dimension < mir.declared_dim_counts[decl]; ++dimension)
        stride *= mir.declared_dims[decl][dimension];
    insn->immediate = stride;
}

static int mir_declared_is_pointer_array(const char *name)
{
    int i;
    for (i = 0; i < mir.declared_count; ++i)
        if (strcmp(mir.declared_names[i], name) == 0)
            return type_ptr_depth(mir.declared_types[i]) > 0 &&
                   (mir.declared_dim_counts[i] > 0 ||
                    mir.declared_elem_sizes[i] >
                        type_size(type_decay_ptr(mir.declared_types[i])));
    return 0;
}

static int mir_named_pointer_has_unique_array_address(const char *name)
{
    int instruction;
    int stores = 0;
    int array_source = 0;

    for (instruction = 0; instruction < mir.count; ++instruction) {
        const struct MirInsn *store = &mir.insns[instruction];
        const struct MirInsn *source;
        if (store->opcode != MIR_STORE || strcmp(store->name, name) != 0)
            continue;
        ++stores;
        source = mir_definition(store->src1);
        while (source != NULL && source->opcode == MIR_UNARY &&
               source->immediate == 0)
            source = mir_definition(source->src1);
        if (source != NULL && source->opcode == MIR_ADDRESS &&
            (source->memory_flags & 1024) != 0 && source->name[0] != 0) {
            struct Sym *global = find_global(source->name);
            if ((global != NULL && global->is_array) ||
                mir_declared_is_array_object(source->name))
                array_source = 1;
        }
    }
    return stores == 1 && array_source;
}

static int mir_declared_vla_size_offset(const char *name)
{
    int i;
    for (i = 0; i < mir.declared_count; ++i)
        if (strcmp(mir.declared_names[i], name) == 0)
            return mir.declared_vla_size_offsets[i];
    return 0;
}

static int mir_declared_constant(const char *name, int *type,
                                 unsigned long *value)
{
    int i;
    for (i = 0; i < mir.declared_count; ++i)
        if (strcmp(mir.declared_names[i], name) == 0 &&
            mir.declared_is_const[i]) {
            if (type != NULL)
                *type = mir.declared_types[i];
            if (value != NULL)
                *value = mir.declared_const_values[i];
            return 1;
        }
    return 0;
}

static int mir_declared_is_function_pointer(const char *name)
{
    int i;
    for (i = 0; i < mir.declared_count; ++i)
        if (strcmp(mir.declared_names[i], name) == 0)
            return mir.declared_is_funcptr[i] ||
                   (mir.declared_storage[i] != SC_FUNC &&
                    type_ptr_depth(mir.declared_types[i]) > 0);
    return 0;
}


static struct MirInsn *mir_insert_instruction_before(int index, int opcode)
{
    struct MirInsn inserted;
    int declaration;
    int declaration_count;
    int event;
    int event_count;
    int old_count = mir.count;

    if (index < 0 || index > mir.count)
        return NULL;
    inserted = *mir_emit(opcode);
    mir_definition_prefix = 0;
    memmove(&mir.insns[index + 1], &mir.insns[index],
            (size_t)(mir.count - index - 1) * sizeof(*mir.insns));
    mir.insns[index] = inserted;
    event_count = mir.debug_events != NULL ? mir.debug_event_count : 0;
    if (event_count < 0)
        event_count = 0;
    if (event_count > mir.debug_event_capacity)
        event_count = mir.debug_event_capacity;
    mir_invalidate_debug_event_index();
    for (event = 0; event < event_count; ++event)
        if (mir.debug_events[event].point >= index &&
            mir.debug_events[event].point <= old_count)
            ++mir.debug_events[event].point;
    /* Keep valid lexical coordinates attached to the displaced MIR while
     * leaving malformed values unchanged for later diagnostics. An insertion
     * exactly at an exclusive scope end remains outside it. */
    declaration_count = mir.declaration_count;
    if (declaration_count < 0)
        declaration_count = 0;
    if (declaration_count > mir.declaration_capacity)
        declaration_count = mir.declaration_capacity;
    for (declaration = 0; declaration < declaration_count; ++declaration) {
        if (mir.declaration_placeholders[declaration] >= index &&
            mir.declaration_placeholders[declaration] < old_count)
            ++mir.declaration_placeholders[declaration];
        if (mir.declaration_scope_ends[declaration] > index &&
            mir.declaration_scope_ends[declaration] <= old_count)
            ++mir.declaration_scope_ends[declaration];
    }
    return &mir.insns[index];
}

/* Item 35/36 (mir-migration-plan-100): thread an explicit jump/branch
 * through a chain of labels whose only content is an immediately-
 * following unconditional jump, retargeting straight to the final
 * destination. The canonical case is a loop's "continue:" landing block
 * with no actual continue statement targeting it (and_expr,
 * tests/adaint.c: "L3575: jp L3573") - the legacy AST backend's loop
 * lowering never needs a separate continuation block for the simple
 * case, but mir_lower_stmt's AST_WHILE/AST_FOR/AST_DOWHILE handling
 * always allocates one so AST_CONTINUE has somewhere to target, whether
 * or not the loop body actually contains a continue statement.
 *
 * This is purely jump threading: every intermediate label was always
 * going to fall straight through to the next jump in the chain, so
 * retargeting an explicit predecessor to skip the whole chain cannot
 * change which instruction executes next for any input. Running this
 * before mir_cfg_block_count(), mir_has_cfg_backedge(), and the
 * phi-construction pass that all run later in mir_end_function/the
 * selectors means every one of those later analyses sees the
 * already-simplified CFG directly, rather than needing their own
 * special-casing for the redundant hops.
 *
 * Item 36 generalizes Item 35's single-hop chase to transitive chains
 * (label -> jump -> label -> jump -> ... -> final target), and also
 * skips over any MIR_NOP instructions between a label and the jump that
 * follows it - user-named goto labels (unlike compiler-synthesized loop
 * labels) get an MIR_NOP carrying the source name immediately after the
 * MIR_LABEL for diagnostics, which would otherwise hide an identical
 * jump-only shape from Item 35's original immediately-next-instruction
 * check. MIR_NOP never emits any code (dcc_mir.c's emitter simply
 * `break`s on it), so skipping past one changes nothing about which
 * instruction the retargeted jump actually reaches. The chase tracks
 * each label id visited so far in a small fixed-size buffer; if a
 * jump-only chain ever revisits an id (which cannot arise from real
 * lowering - a legitimate loop's label graph is acyclic through pure
 * unconditional jumps - but would otherwise spin the loop forever), the
 * chase stops at the last good target instead of following the cycle.
 * The buffer size bounds the longest chain threaded in one pass; a chain
 * longer than that is left partially threaded, which is only a missed
 * optimization, never a correctness problem. */
#define MIR_THREAD_JUMPS_MAX_CHAIN 256
void mir_thread_jumps(void)
{
    int i;

    for (i = 0; i < mir.count; ++i) {
        struct MirInsn *insn = &mir.insns[i];
        int visited[MIR_THREAD_JUMPS_MAX_CHAIN];
        int visited_count = 0;
        int current = insn->label;

        if (insn->opcode != MIR_JUMP && insn->opcode != MIR_BRANCH_FALSE)
            continue;
        visited[visited_count++] = current;
        for (;;) {
            int label_index = mir_find_label(current);
            int scan;
            int next;
            int j;
            int cyclic;

            if (label_index < 0)
                break;
            scan = label_index + 1;
            while (scan < mir.count && mir.insns[scan].opcode == MIR_NOP)
                ++scan;
            if (scan >= mir.count || mir.insns[scan].opcode != MIR_JUMP)
                break;
            next = mir.insns[scan].label;
            cyclic = 0;
            for (j = 0; j < visited_count; ++j) {
                if (visited[j] == next) {
                    cyclic = 1;
                    break;
                }
            }
            if (cyclic || visited_count >= MIR_THREAD_JUMPS_MAX_CHAIN)
                break;
            visited[visited_count++] = next;
            current = next;
        }
        insn->label = current;
    }

}
#undef MIR_THREAD_JUMPS_MAX_CHAIN

/* Metadata repair can restore a block-scoped operand's declared type after
 * lowering sized its call argument from the parser's default int, leaving a
 * narrowing or floating conversion implied by MIR_ARG alone. The general
 * emitters represent only same-width and integer-widening arguments, so make
 * every other implied conversion an explicit cast. Callers re-verify. */
int mir_materialize_folded_argument_conversions(void)
{
    int saved_scope = mir_use_cache_scope_active;
    int changed = 0;
    int instruction;

    mir_use_cache_scope_active = 0;
    mir_invalidate_use_cache();
    for (instruction = 0; instruction < mir.count; ++instruction) {
        const struct MirInsn *argument = &mir.insns[instruction];
        const struct MirInsn *source;
        struct MirInsn *conversion;
        int source_value = argument->src1;
        int argument_type = argument->type;
        int converted_value;

        if (argument->opcode != MIR_ARG || source_value < 0 ||
            type_is_struct_object(argument_type))
            continue;
        source = mir_definition(source_value);
        if (source == NULL || source->type == 0 ||
            mir_spilled_argument_source_type_valid(
                source->type, argument_type))
            continue;
        converted_value = mir_new_value();
        conversion = mir_insert_instruction_before(instruction, MIR_UNARY);
        if (conversion == NULL)
            fatal("cannot insert MIR argument conversion");
        conversion->dst = converted_value;
        conversion->src1 = source_value;
        conversion->type = argument_type;
        conversion->immediate = 0;
        ++instruction;
        mir.insns[instruction].src1 = converted_value;
        ++changed;
    }
    mir_invalidate_use_cache();
    mir_use_cache_scope_active = saved_scope;
    return changed;
}

void mir_canonicalize_signed_wide_relational_constants(void)
{
    int instruction;
    /* Same self-interleaved read/mutate hazard as
     * mir_value_number_global_field_loads (see its comment) - this reads
     * mir_definition (which mir_use_cache_def_index backs unconditionally,
     * not gated by mir_use_cache_scope_active) while mutating src1/src2 in
     * the same scan. dst never changes here, so mir_definition's answers
     * shouldn't actually be affected, but suspend anyway rather than lean
     * on that reasoning alone - two other "this one's fine" judgments in
     * this same audit (mir_resolve_deferred_metadata, and the original
     * wider-scope attempt itself) both turned out to be wrong. */
    int mir_use_cache_saved_scope = mir_use_cache_scope_active;
    mir_use_cache_scope_active = 0;

    for (instruction = 0; instruction < mir.count; ++instruction) {
        struct MirInsn *insn = &mir.insns[instruction];
        const struct MirInsn *left;
        const struct MirInsn *right;
        int operation;
        int source;

        if (insn->opcode != MIR_BINARY ||
            type_size(insn->secondary_offset) != 4 ||
            type_is_float(insn->secondary_offset) ||
            (insn->secondary_offset & TYPE_UNSIGNED) != 0)
            continue;
        operation = (int)insn->immediate;
        if (operation != '<' && operation != '>' &&
            operation != TOK_LE && operation != TOK_GE)
            continue;
        left = mir_definition(insn->src1);
        right = mir_definition(insn->src2);
        if (left == NULL || left->opcode != MIR_CONST ||
            (right != NULL && right->opcode == MIR_CONST))
            continue;
        source = insn->src1;
        insn->src1 = insn->src2;
        insn->src2 = source;
        insn->immediate =
            operation == '<' ? '>' :
            operation == '>' ? '<' :
            operation == TOK_LE ? TOK_GE : TOK_LE;
    }
    mir_invalidate_use_cache();
    mir_use_cache_scope_active = mir_use_cache_saved_scope;
}

static int mir_boolean_phi_predecessor_is_transparent(int label)
{
    int instruction = mir_find_label(label);

    if (instruction < 0)
        return 0;
    for (++instruction; instruction < mir.count; ++instruction) {
        int opcode = mir.insns[instruction].opcode;
        if (opcode == MIR_LABEL)
            return 1;
        if (opcode == MIR_NOP)
            continue;
        if (opcode == MIR_JUMP)
            return 1;
        return 0;
    }
    return 1;
}

static int mir_boolean_constant_edge_is_transparent(
    int definition_index, int predecessor_label)
{
    int instruction;

    if (mir_block_label_before(definition_index) != predecessor_label)
        return 0;
    for (instruction = definition_index + 1;
         instruction < mir.count; ++instruction) {
        int opcode = mir.insns[instruction].opcode;

        if (opcode == MIR_LABEL || opcode == MIR_JUMP)
            return 1;
        if (opcode != MIR_NOP)
            return 0;
    }
    return 1;
}

static int mir_collect_boolean_phi_chain(
    int value, int predecessor_label, unsigned char *actions,
    int *definition_indices, int depth)
{
    const struct MirInsn *definition;
    int definition_index;

    if (value < 0 || value >= mir.next_value || depth > mir.next_value)
        return 0;
    if (actions[value] != 0)
        return actions[value] != 4;
    definition = mir_definition(value);
    if (definition == NULL || mir_value_use_count(value) != 1)
        return 0;
    definition_index = (int)(definition - mir.insns);
    definition_indices[value] = definition_index;
    actions[value] = 4;
    if (definition->opcode == MIR_CONST) {
        if (type_size(definition->type) > 2 ||
            (definition->immediate != 0 && definition->immediate != 1) ||
            !mir_boolean_constant_edge_is_transparent(
                definition_index, predecessor_label))
            return 0;
        actions[value] = definition->immediate != 0 ? 2 : 3;
        return 1;
    }
    if (definition->opcode != MIR_PHI || type_size(definition->type) > 2 ||
        (predecessor_label >= 0 &&
         !mir_boolean_phi_predecessor_is_transparent(predecessor_label)) ||
        !mir_collect_boolean_phi_chain(
            definition->src1, definition->phi_pred1, actions,
            definition_indices, depth + 1) ||
        !mir_collect_boolean_phi_chain(
            definition->src2, definition->phi_pred2, actions,
            definition_indices, depth + 1))
        return 0;
    actions[value] = 1;
    return 1;
}

static void mir_make_nop(struct MirInsn *insn)
{
    insn->opcode = MIR_NOP;
    insn->dst = -1;
    insn->src1 = -1;
    insn->src2 = -1;
    insn->label = -1;
    insn->successor_count = 0;
}

int mir_prune_constant_unreachable(void)
{
    unsigned char *reachable;
    int *queue;
    int queue_head = 0;
    int queue_tail = 0;
    int changed = 0;
    int constant_branch_count = 0;
    int constant_branch_index = -1;
    int instruction;

    if (mir.count <= 0)
        return 0;
    for (instruction = 0; instruction < mir.count; ++instruction)
        if (mir.insns[instruction].opcode == MIR_PHI)
            return 0;
    for (instruction = 0; instruction < mir.count; ++instruction)
        if (mir.insns[instruction].opcode == MIR_BRANCH_FALSE) {
            const struct MirInsn *condition =
                mir_definition(mir.insns[instruction].src1);

            if (condition != NULL &&
                condition->opcode == MIR_CONST) {
                ++constant_branch_count;
                constant_branch_index = instruction;
            }
        }
    if (constant_branch_count != 1 || constant_branch_index > 4)
        return 0;
    for (instruction = 0; instruction < mir.count; ++instruction)
        if (mir.insns[instruction].opcode == MIR_JUMP ||
            mir.insns[instruction].opcode == MIR_BRANCH_FALSE) {
            int target;

            if (mir.insns[instruction].label < 0)
                return 0;
            for (target = 0; target < mir.count; ++target)
                if (mir.insns[target].opcode == MIR_LABEL &&
                    mir.insns[target].label ==
                        mir.insns[instruction].label)
                    break;
            if (target >= mir.count)
                return 0;
        }
    reachable = (unsigned char *)calloc((size_t)mir.count, 1);
    queue = (int *)malloc((size_t)mir.count * sizeof(*queue));
    if (reachable == NULL || queue == NULL)
        fatal("out of memory pruning constant MIR branches");
    reachable[0] = 1;
    queue[queue_tail++] = 0;
    while (queue_head < queue_tail) {
        const struct MirInsn *insn =
            &mir.insns[queue[queue_head++]];
        int index = (int)(insn - mir.insns);
        int successors[2];
        int successor_count = 0;
        int successor;

        if (insn->opcode == MIR_RETURN) {
            successor_count = 0;
        } else if (insn->opcode == MIR_JUMP) {
            successors[successor_count++] = insn->label;
        } else if (insn->opcode == MIR_BRANCH_FALSE) {
            const struct MirInsn *condition =
                mir_definition(insn->src1);

            if (condition != NULL &&
                condition->opcode == MIR_CONST) {
                if (condition->immediate == 0)
                    successors[successor_count++] = insn->label;
                else if (index + 1 < mir.count)
                    successors[successor_count++] = -1;
            } else {
                successors[successor_count++] = insn->label;
                if (index + 1 < mir.count)
                    successors[successor_count++] = -1;
            }
        } else if (index + 1 < mir.count) {
            successors[successor_count++] = -1;
        }
        for (successor = 0; successor < successor_count; ++successor) {
            int next = index + 1;

            if (successors[successor] >= 0) {
                for (next = 0; next < mir.count; ++next)
                    if (mir.insns[next].opcode == MIR_LABEL &&
                        mir.insns[next].label ==
                            successors[successor])
                        break;
                if (next >= mir.count) {
                    free(reachable);
                    free(queue);
                    return 0;
                }
            }
            if (!reachable[next]) {
                reachable[next] = 1;
                queue[queue_tail++] = next;
            }
        }
    }
    for (instruction = 0; instruction < mir.count; ++instruction) {
        struct MirInsn *insn = &mir.insns[instruction];

        if (!reachable[instruction]) {
            mir_make_nop(insn);
            changed = 1;
        } else if (insn->opcode == MIR_BRANCH_FALSE) {
            const struct MirInsn *condition =
                mir_definition(insn->src1);

            if (condition != NULL &&
                condition->opcode == MIR_CONST) {
                if (condition->immediate == 0) {
                    insn->opcode = MIR_JUMP;
                    insn->dst = -1;
                    insn->src1 = -1;
                    insn->src2 = -1;
                    insn->successor_count = 0;
                } else {
                    mir_make_nop(insn);
                }
                changed = 1;
            }
        }
    }
    free(reachable);
    free(queue);
    if (changed)
        mir_invalidate_use_cache();
    return changed;
}

static int mir_boolean_phi_branch_simplifications;

static int mir_boolean_phi_branch_target_has_phi(const struct MirInsn *branch)
{
    int instruction = mir_first_phi_or_block_end(mir_find_label(branch->label));

    /* Redirecting the boolean's false paths changes the incoming edges at
     * this join. Existing object PHIs still name the original predecessor;
     * leave those branches intact until their PHI inputs can also be rebuilt.
     * The PHI may follow calls or other ordinary instructions in the block. */
    return instruction >= 0 && instruction < mir.count &&
           mir.insns[instruction].opcode == MIR_PHI;
}

int mir_boolean_phi_branch_candidate_count(void)
{
    unsigned char *actions;
    int *definition_indices;
    int branch_index;
    int count = 0;

    if (mir.next_value <= 0)
        return 0;
    actions = (unsigned char *)calloc((size_t)mir.next_value, 1);
    definition_indices =
        (int *)malloc((size_t)mir.next_value * sizeof(*definition_indices));
    if (actions == NULL || definition_indices == NULL)
        fatal("out of memory counting MIR boolean phis");
    for (branch_index = 0; branch_index < mir.count; ++branch_index) {
        const struct MirInsn *branch = &mir.insns[branch_index];

        if (branch->opcode != MIR_BRANCH_FALSE)
            continue;
        memset(actions, 0, (size_t)mir.next_value);
        if (mir_collect_boolean_phi_chain(
                branch->src1, -1, actions, definition_indices, 0) &&
            actions[branch->src1] == 1)
            ++count;
    }
    free(definition_indices);
    free(actions);
    return count;
}

int mir_boolean_phi_branch_simplification_count(void)
{
    return mir_boolean_phi_branch_simplifications;
}

void mir_reset_boolean_phi_branch_simplification_count(void)
{
    mir_boolean_phi_branch_simplifications = 0;
}

static int mir_collect_phi_forward_predecessors(int successor,
                                                int *pred0, int *pred1)
{
    int instruction;
    int count = 0;

    *pred0 = -1;
    *pred1 = -1;
    for (instruction = 0; instruction < mir.count; ++instruction) {
        const struct MirInsn *insn = &mir.insns[instruction];
        int successor_index;

        for (successor_index = 0;
             successor_index < insn->successor_count;
             ++successor_index) {
            if (insn->successors[successor_index] != successor)
                continue;
            if (count == 0)
                *pred0 = instruction;
            else if (count == 1)
                *pred1 = instruction;
            else
                return 0;
            ++count;
            break;
        }
    }
    return count == 2;
}

static int mir_find_phi_forward_terminal(int phi_instruction,
                                         int *consumer_instruction,
                                         int *terminal_instruction)
{
    const struct MirInsn *phi;
    int instruction;

    if (phi_instruction < 0 || phi_instruction >= mir.count)
        return 0;
    phi = &mir.insns[phi_instruction];
    if (phi->opcode != MIR_PHI || type_size(phi->type) > 2 ||
        type_is_float(phi->type) || type_is_struct_object(phi->type) ||
        mir_value_use_count(phi->dst) != 1)
        return 0;
    instruction = phi_instruction + 1;
    while (instruction < mir.count &&
           mir.insns[instruction].opcode == MIR_NOP)
        ++instruction;
    if (instruction >= mir.count)
        return 0;
    if (mir.insns[instruction].opcode == MIR_RETURN &&
        mir.insns[instruction].src1 == phi->dst &&
        !type_is_struct_object(mir.return_type)) {
        *consumer_instruction = -1;
        *terminal_instruction = instruction;
        return 1;
    }
    if ((mir.insns[instruction].opcode == MIR_UNARY ||
         mir.insns[instruction].opcode == MIR_BINARY) &&
        type_size(mir.insns[instruction].type) <= 2 &&
        !type_is_float(mir.insns[instruction].type) &&
        !type_is_struct_object(mir.insns[instruction].type) &&
        (mir.insns[instruction].src1 == phi->dst ||
         mir.insns[instruction].src2 == phi->dst) &&
        mir.insns[instruction].dst >= 0 &&
        mir_value_use_count(mir.insns[instruction].dst) == 1) {
        int terminal = instruction + 1;

        while (terminal < mir.count &&
               mir.insns[terminal].opcode == MIR_NOP)
            ++terminal;
        if (terminal < mir.count &&
            mir.insns[terminal].opcode == MIR_RETURN &&
            mir.insns[terminal].src1 == mir.insns[instruction].dst &&
            !type_is_struct_object(mir.return_type)) {
            *consumer_instruction = instruction;
            *terminal_instruction = terminal;
            return 1;
        }
    }
    return 0;
}

static int mir_phi_forward_source_for_predecessor(const struct MirInsn *phi,
                                                  int predecessor)
{
    int predecessor_label = mir_block_label_before(predecessor);

    if (predecessor_label == phi->phi_pred1)
        return phi->src1;
    if (predecessor_label == phi->phi_pred2)
        return phi->src2;
    return -1;
}

static void mir_init_phi_forward_return(struct MirInsn *insn,
                                        int source_value,
                                        int terminal_type)
{
    mir_make_nop(insn);
    insn->opcode = MIR_RETURN;
    insn->src1 = source_value;
    insn->type = terminal_type;
}

static void mir_init_phi_forward_consumer(struct MirInsn *insn,
                                          int source_value,
                                          int phi_value,
                                          const struct MirInsn *consumer_template)
{
    *insn = *consumer_template;
    insn->dst = mir_new_value();
    if (insn->src1 == phi_value)
        insn->src1 = source_value;
    if (insn->src2 == phi_value)
        insn->src2 = source_value;
    insn->successor_count = 0;
}

static void mir_insert_phi_forward_return_before(int index,
                                                 int source_value,
                                                 int phi_value,
                                                 const struct MirInsn *consumer,
                                                 int terminal_type)
{
    if (consumer != NULL) {
        struct MirInsn *consumer_insn =
            mir_insert_instruction_before(
                index, consumer->opcode);
        struct MirInsn *ret;
        int consumer_value;

        if (consumer_insn == NULL)
            fatal("cannot insert MIR phi-forward consumer");
        mir_init_phi_forward_consumer(consumer_insn, source_value, phi_value,
                                      consumer);
        consumer_value = consumer_insn->dst;
        ret = mir_insert_instruction_before(index + 1, MIR_RETURN);
        if (ret == NULL)
            fatal("cannot insert MIR phi-forward return");
        mir_init_phi_forward_return(ret, consumer_value, terminal_type);
    } else {
        struct MirInsn *ret = mir_insert_instruction_before(index, MIR_RETURN);

        if (ret == NULL)
            fatal("cannot insert MIR phi-forward return");
        mir_init_phi_forward_return(ret, source_value, terminal_type);
    }
}

static int mir_forward_single_phi_return_join(int successor)
{
    const struct MirInsn *phi;
    int phi_instruction;
    int consumer_instruction;
    int terminal_instruction;
    int predecessor0;
    int predecessor1;
    int label_predecessor;
    int explicit_predecessor;
    int source0;
    int source1;
    int phi_value;
    struct MirInsn consumer_copy;
    const struct MirInsn *consumer_template = NULL;
    int terminal_type;

    if (successor < 0 || successor >= mir.count ||
        mir.insns[successor].opcode != MIR_LABEL ||
        !mir_collect_phi_forward_predecessors(
            successor, &predecessor0, &predecessor1))
        return 0;
    if (mir.insns[predecessor0].opcode == MIR_LABEL &&
        predecessor0 + 1 == successor) {
        label_predecessor = predecessor0;
        explicit_predecessor = predecessor1;
    } else if (mir.insns[predecessor1].opcode == MIR_LABEL &&
               predecessor1 + 1 == successor) {
        label_predecessor = predecessor1;
        explicit_predecessor = predecessor0;
    } else {
        return 0;
    }
    if (mir.insns[explicit_predecessor].opcode != MIR_JUMP &&
        (mir.insns[explicit_predecessor].opcode != MIR_BRANCH_FALSE ||
         mir_find_label(mir.insns[explicit_predecessor].label) != successor))
        return 0;
    phi_instruction = mir_first_phi_or_block_end(successor);
    if (phi_instruction < 0 || phi_instruction >= mir.count ||
        mir.insns[phi_instruction].opcode != MIR_PHI)
        return 0;
    if (phi_instruction + 1 < mir.count &&
        mir.insns[phi_instruction + 1].opcode == MIR_PHI)
        return 0;
    if (!mir_find_phi_forward_terminal(phi_instruction, &consumer_instruction,
                                       &terminal_instruction))
        return 0;
    phi = &mir.insns[phi_instruction];
    source0 = mir_phi_forward_source_for_predecessor(phi, explicit_predecessor);
    source1 = mir_phi_forward_source_for_predecessor(phi, label_predecessor);
    if (source0 < 0 || source1 < 0)
        return 0;
    phi_value = phi->dst;
    terminal_type = mir.insns[terminal_instruction].type;
    if (consumer_instruction >= 0) {
        consumer_copy = mir.insns[consumer_instruction];
        consumer_template = &consumer_copy;
    }
    mir_make_nop(&mir.insns[phi_instruction]);
    if (consumer_instruction >= 0)
        mir_make_nop(&mir.insns[consumer_instruction]);
    mir_make_nop(&mir.insns[terminal_instruction]);
    mir_insert_phi_forward_return_before(successor, source1, phi_value,
                                         consumer_template, terminal_type);
    if (consumer_template != NULL) {
        struct MirInsn *explicit_consumer = &mir.insns[explicit_predecessor];
        struct MirInsn *ret;
        int consumer_value;

        mir_init_phi_forward_consumer(explicit_consumer, source0, phi_value,
                                      consumer_template);
        consumer_value = explicit_consumer->dst;
        ret = mir_insert_instruction_before(explicit_predecessor + 1,
                                            MIR_RETURN);
        if (ret == NULL)
            fatal("cannot insert MIR phi-forward return");
        mir_init_phi_forward_return(ret, consumer_value,
                                    terminal_type);
    } else {
        mir_init_phi_forward_return(&mir.insns[explicit_predecessor], source0,
                                    terminal_type);
    }
    return 1;
}

static int mir_phi_return_forwarding_count;

int mir_phi_return_forwarding_count_value(void)
{
    return mir_phi_return_forwarding_count;
}

void mir_reset_phi_return_forwarding_count(void)
{
    mir_phi_return_forwarding_count = 0;
}

void mir_forward_immediate_phi_returns(void)
{
    int changed;
    /* Same self-interleaved read/mutate hazard as
     * mir_value_number_global_field_loads - see its comment.
     * mir_forward_single_phi_return_join reads mir_first_phi_or_block_end
     * (cached) and mutates via mir_make_nop/mir_insert_instruction_before,
     * in the same retry loop; mir_insert_instruction_before calls mir_emit,
     * which already invalidates, but the mir_make_nop calls do not. This is
     * also callable mid-selection as a retry after a first selector attempt
     * fails (dcc_mir_select.c), i.e. after mir_verify_and_dump has already
     * left the cache scope active from an earlier attempt in this same
     * mir_end_function call - exactly the situation this suspend/resume
     * guards against. */
    int mir_use_cache_saved_scope = mir_use_cache_scope_active;
    mir_use_cache_scope_active = 0;

    do {
        int successor;

        changed = 0;
        for (successor = 0; successor < mir.count; ++successor) {
            if (!mir_forward_single_phi_return_join(successor))
                continue;
            ++mir_phi_return_forwarding_count;
            changed = 1;
            break;
        }
    } while (changed);
    mir_invalidate_use_cache();
    mir_use_cache_scope_active = mir_use_cache_saved_scope;
}

void mir_simplify_boolean_phi_branches(void)
{
    unsigned char *actions;
    int *definition_indices;
    int branch_index;

    /* Short-circuit lowering can build a tree of one-use 0/1 constants and
     * PHIs solely to feed one false branch. Redirect each proven-transparent
     * false edge to the branch target and let true edges fall through. */
    mir_boolean_phi_branch_simplifications = 0;
    if (mir.next_value <= 0)
        return;
    {
    /* Same self-interleaved read/mutate hazard as
     * mir_value_number_global_field_loads - see its comment.
     * mir_collect_boolean_phi_chain below reads definitions/uses that an
     * earlier iteration of this same loop may have just NOP'd. */
    int mir_use_cache_saved_scope = mir_use_cache_scope_active;
    mir_use_cache_scope_active = 0;
    actions = (unsigned char *)calloc((size_t)mir.next_value, 1);
    definition_indices =
        (int *)malloc((size_t)mir.next_value * sizeof(*definition_indices));
    if (actions == NULL || definition_indices == NULL)
        fatal("out of memory simplifying MIR boolean phis");
    /* Normalization is selected as one whole-function candidate. Check all
     * affected joins before changing anything. Keep the feature count above
     * independent of this legality check: selection also uses that count to
     * classify the original, unnormalized function. */
    for (branch_index = 0; branch_index < mir.count; ++branch_index) {
        const struct MirInsn *branch = &mir.insns[branch_index];

        if (branch->opcode != MIR_BRANCH_FALSE ||
            !mir_boolean_phi_branch_target_has_phi(branch))
            continue;
        memset(actions, 0, (size_t)mir.next_value);
        if (mir_collect_boolean_phi_chain(
                branch->src1, -1, actions, definition_indices, 0) &&
            actions[branch->src1] == 1)
            goto done;
    }
    for (branch_index = 0; branch_index < mir.count; ++branch_index) {
        struct MirInsn *branch = &mir.insns[branch_index];
        int value;

        if (branch->opcode != MIR_BRANCH_FALSE)
            continue;
        memset(actions, 0, (size_t)mir.next_value);
        if (!mir_collect_boolean_phi_chain(
                branch->src1, -1, actions, definition_indices, 0) ||
            actions[branch->src1] != 1)
            continue;
        for (value = 0; value < mir.next_value; ++value) {
            struct MirInsn *definition;

            if (actions[value] == 0 || actions[value] == 4)
                continue;
            definition = &mir.insns[definition_indices[value]];
            if (actions[value] == 3) {
                mir_make_nop(definition);
                definition->opcode = MIR_JUMP;
                definition->label = branch->label;
            } else {
                mir_make_nop(definition);
            }
        }
        mir_make_nop(branch);
        ++mir_boolean_phi_branch_simplifications;
    }
done:
    free(definition_indices);
    free(actions);
    mir_invalidate_use_cache();
    mir_use_cache_scope_active = mir_use_cache_saved_scope;
    }
}

static int mir_block_name_has_multiple_declared_types(const char *name)
{
    const char *suffix = name != NULL ? strstr(name, "#b") : NULL;
    size_t source_length;
    int first_type = 0;
    int declaration;

    if (suffix == NULL)
        return 0;
    source_length = (size_t)(suffix - name);
    for (declaration = 0; declaration < mir.declared_count; ++declaration) {
        const char *candidate = mir.declared_names[declaration];
        const char *candidate_suffix = strstr(candidate, "#b");

        if (candidate_suffix == NULL ||
            (size_t)(candidate_suffix - candidate) != source_length ||
            strncmp(candidate, name, source_length) != 0)
            continue;
        if (first_type == 0)
            first_type = mir.declared_types[declaration];
        else if (mir.declared_types[declaration] != first_type)
            return 1;
    }
    return 0;
}

/* Deferred consumers can widen without an explicit conversion instruction. */
static int mir_use_widens_value(
    const struct MirInsn *use, int value, int type)
{
    if (use->opcode == MIR_UNARY && use->immediate == 0 &&
        use->src1 == value)
        return type_is_float(use->type) ||
               type_size(use->type) > type_size(type);
    if (use->opcode == MIR_STORE_INDIRECT && use->src2 == value)
        return use->memory_size > type_size(type);
    if (use->opcode == MIR_BINARY && use->deferred_operand_types &&
        (use->src1 == value ||
         (use->src2 == value && use->immediate != TOK_SHL &&
          use->immediate != TOK_SHR)))
        return type_size(use->secondary_offset) > type_size(type);
    return 0;
}

/* A reload of the named nested-block local is widened, possibly by an
 * argument's implicit conversion. Forwarding may hand such a reload the
 * stored value itself, so that value must carry the local's type (#380). */
static int mir_block_local_reload_widens(const char *name, int type)
{
    int load;
    int instruction;

    for (load = 0; load < mir.count; ++load) {
        const struct MirInsn *reload = &mir.insns[load];

        if (reload->opcode != MIR_LOAD || reload->dst < 0 ||
            strcmp(reload->name, name) != 0)
            continue;
        for (instruction = 0; instruction < mir.count; ++instruction) {
            const struct MirInsn *use = &mir.insns[instruction];

            if (mir_use_widens_value(use, reload->dst, type) ||
                (use->opcode == MIR_ARG && use->src1 == reload->dst &&
                 type_size(use->type) > type_size(type)))
                return 1;
        }
    }
    return 0;
}

/* Promotion may expose an initializer's raw bits. Preserve the declared
 * interpretation when a load's consumers can observe its signedness.
 * A nonnegative constant widens and shifts identically in either type,
 * but its type still chooses signed division when the other operand is
 * negative. */
static int mir_value_has_signedness_use(int value, int type, int depth,
                                         int nonnegative_constant)
{
    int instruction;

    if (depth >= 16)
        return 1;
    for (instruction = 0; instruction < mir.count; ++instruction) {
        const struct MirInsn *use = &mir.insns[instruction];

        if (!nonnegative_constant && mir_use_widens_value(use, value, type))
            return 1;
        if (use->opcode == MIR_UNARY && use->immediate == 0 &&
            use->src1 == value) {
            if (use->type == type &&
                mir_value_has_signedness_use(use->dst, type, depth + 1,
                                             nonnegative_constant))
                return 1;
        } else if (use->opcode == MIR_BINARY &&
                   !nonnegative_constant &&
                   use->immediate == TOK_SHR && use->src1 == value &&
                   type_size(use->secondary_offset) == type_size(type)) {
            return 1;
        } else if (use->opcode == MIR_BINARY &&
                   (use->immediate == '/' || use->immediate == '%') &&
                   type_size(use->secondary_offset) == 4 &&
                   type_size(type) == 4 &&
                   (use->src1 == value || use->src2 == value)) {
            return 1;
        } else if (use->opcode == MIR_PHI && use->type == type &&
                   (use->src1 == value || use->src2 == value) &&
                   mir_value_has_signedness_use(use->dst, type, depth + 1,
                                                nonnegative_constant)) {
            return 1;
        }
    }
    return 0;
}

/* A constant, possibly through conversions, negation or complement
 * (`(short)-32768L`). */
static int mir_value_is_constant_conversion(int value, int depth)
{
    const struct MirInsn *definition = mir_definition(value);

    if (definition == NULL || depth > 8)
        return 0;
    if (definition->opcode == MIR_CONST)
        return 1;
    return definition->opcode == MIR_UNARY &&
           (definition->immediate == 0 || definition->immediate == '-' ||
            definition->immediate == '~' || definition->immediate == '+') &&
           mir_value_is_constant_conversion(definition->src1, depth + 1);
}

static int mir_unary_is_representation_identity(
    const struct MirInsn *insn, const struct MirInsn *source)
{
    int instruction;
    int source_size;
    int target_size;

    if (insn == NULL || source == NULL ||
        insn->opcode != MIR_UNARY || insn->immediate != 0 ||
        type_is_struct_object(source->type) ||
        type_is_struct_object(insn->type))
        return 0;
    source_size = type_size(source->type);
    target_size = type_size(insn->type);
    if (insn->has_pointer_qualifiers &&
        insn->pointee_volatile_mask != mir_pointer_volatile_mask(insn->src1, 0))
        return 0;
    if (source->type == insn->type)
        return source_size == 1 || source_size == 2 || source_size == 4;
    if (source_size != target_size ||
        (source_size != 2 && source_size != 4) ||
        type_is_float(source->type) || type_is_float(insn->type))
        return 0;
    /*
     * Equal-width signed/unsigned casts preserve bits, but a later widening
     * or float conversion must still see the cast's signedness, including
     * implicit widening in deferred binaries and indirect stores.
     * Same-width consumers can use the original representation directly.
     * A signed field is sign-extended to the load's width, so its narrow
     * bit_width does not make an unsigned right-shift cast redundant.
     * A nested-block local's reloads may be forwarded the stored value, so
     * a cast stored there stays when a reload is widened (#380).
     */
    for (instruction = 0; instruction < mir.count; ++instruction)
        if (mir_use_widens_value(
                &mir.insns[instruction], insn->dst, insn->type) ||
            (mir.insns[instruction].opcode == MIR_BINARY &&
             mir.insns[instruction].immediate == TOK_SHR &&
             mir.insns[instruction].src1 == insn->dst &&
             type_size(mir.insns[instruction].secondary_offset) == source_size &&
             (source->bit_width == 0 ||
              source->bit_width >= source_size * 8 ||
              (source->type & TYPE_UNSIGNED) == 0) &&
             (mir.insns[instruction].secondary_offset & TYPE_UNSIGNED) !=
                 (source->type & TYPE_UNSIGNED)) ||
            (mir.insns[instruction].opcode == MIR_STORE &&
             mir.insns[instruction].src1 == insn->dst &&
             mir.insns[instruction].type == insn->type &&
             source->type != insn->type &&
             type_ptr_depth(source->type) == 0 &&
             type_ptr_depth(insn->type) == 0 &&
             (mir_block_name_has_multiple_declared_types(
                  mir.insns[instruction].name) ||
              (strstr(mir.insns[instruction].name, "#b") != NULL &&
               (mir_value_is_constant_conversion(insn->src1, 0) ||
                mir_block_local_reload_widens(
                    mir.insns[instruction].name, insn->type))))))
            return 0;
    return 1;
}

static int mir_divmod_cast_operand_type(int value)
{
    const struct MirInsn *cast = mir_definition(value);
    const struct MirInsn *source;

    if (cast == NULL || cast->opcode != MIR_UNARY ||
        cast->immediate != 0 || cast->src1 < 0 ||
        type_size(cast->type) != 4 || type_ptr_depth(cast->type) != 0 ||
        type_is_float(cast->type))
        return 0;
    source = mir_definition(cast->src1);
    if (source == NULL || type_size(source->type) != 4 ||
        type_ptr_depth(source->type) != 0 || type_is_float(source->type))
        return 0;
    return cast->type & 0xff;
}

static void mir_preserve_divmod_cast_types(void)
{
    int instruction;

    for (instruction = 0; instruction < mir.count; ++instruction) {
        struct MirInsn *consumer = &mir.insns[instruction];
        int left_type;
        int right_type;

        if (consumer->opcode != MIR_BINARY ||
            (consumer->immediate != '/' && consumer->immediate != '%') ||
            type_size(consumer->secondary_offset) != 4)
            continue;
        left_type = mir_divmod_cast_operand_type(consumer->src1);
        right_type = mir_divmod_cast_operand_type(consumer->src2);
        if (left_type != 0)
            consumer->divmod_cast_types =
                (consumer->divmod_cast_types & ~0xff) |
                left_type;
        if (right_type != 0)
            consumer->divmod_cast_types =
                (consumer->divmod_cast_types & 0xff) |
                (right_type << 8);
    }
}

/* Retype a one-use integer constant to a wider operation type, extending its
 * value as its own type requires (sign for signed, zero for unsigned). */
static void mir_extend_deferred_constant(int value, int operation_type)
{
    struct MirInsn *constant = mir_mutable_definition(value);
    long extended;

    if (constant == NULL || constant->opcode != MIR_CONST ||
        constant->type == 0 || constant->type == operation_type ||
        type_is_float(constant->type) || type_is_float(operation_type) ||
        type_ptr_depth(constant->type) != 0 ||
        type_size(constant->type) >= type_size(operation_type) ||
        mir_value_use_count(value) != 1)
        return;
    extended = constant->immediate & 0xffffL;
    if (type_size(constant->type) == 1)
        extended &= 0xff;
    if ((constant->type & TYPE_UNSIGNED) == 0 &&
        (extended & (type_size(constant->type) == 1 ? 0x80L : 0x8000L)))
        extended -= type_size(constant->type) == 1 ? 0x100L : 0x10000L;
    constant->immediate = extended;
    constant->type = operation_type;
}

static void mir_repair_divmod_types(void)
{
    int i;

    for (i = 0; i < mir.count; ++i) {
        struct MirInsn *insn = &mir.insns[i];
        struct MirInsn *left;
        struct MirInsn *right;
        int left_type;
        int right_type;
        int repaired_type;
        /* Narrow lowering already preserves explicit unsigned casts; deriving
         * those again from promoted definitions changed rand()%constant. */
        if (insn->opcode != MIR_BINARY ||
            (insn->immediate != '/' && insn->immediate != '%') ||
            insn->src1 < 0 || insn->src2 < 0 ||
            type_size(insn->secondary_offset) != 4)
            continue;
        left = mir_mutable_definition(insn->src1);
        right = mir_mutable_definition(insn->src2);
        if (left == NULL || right == NULL ||
            type_ptr_depth(left->type) != 0 ||
            type_ptr_depth(right->type) != 0)
            continue;
        left_type = left->type;
        right_type = right->type;
        if ((insn->divmod_cast_types & 0xff) != 0)
            left_type = insn->divmod_cast_types & 0xff;
        if ((insn->divmod_cast_types & 0xff00) != 0)
            right_type = (insn->divmod_cast_types >> 8) & 0xff;
        repaired_type = common_arith_type(left_type, right_type);
        if (type_size(repaired_type) != 4)
            continue;
        insn->type = repaired_type;
        insn->secondary_offset = repaired_type;
    }
}

/* Assignment lowering converts a typed source to the target assumed for a
 * pointer that is not yet typed (flag 2048). When indirect repair learns
 * the real pointee, that implicit conversion must follow it or only part
 * of the value reaches memory (BUG-063). An explicit cast is untouched. */
static void mir_retarget_store_conversion(struct MirInsn *store,
                                          int pointee_type)
{
    struct MirInsn *conversion = mir_mutable_definition(store->src2);
    const struct MirInsn *source;

    if (conversion == NULL || conversion->opcode != MIR_UNARY ||
        (conversion->memory_flags & 2048) == 0 ||
        conversion->type != store->type)
        return;
    source = mir_definition(conversion->src1);
    if (source != NULL && source->type == pointee_type) {
        mir_replace_value_uses(conversion->dst, conversion->src1);
        conversion->opcode = MIR_NOP;
        conversion->dst = -1;
        return;
    }
    conversion->type = pointee_type;
}

/* A subscript lowered over an unresolved member took its element type and
 * stride from a guess; once the member's field is known they follow from
 * its array dimensions. */
static void mir_repair_member_array_subscripts(int address_value,
                                               const struct FieldDef *field)
{
    int level;
    int element_size;
    int dimension;
    int stride;
    int i;

    if (!field->is_array || field->bit_width > 0)
        return;
    element_size = field->elem_size > 0 ? field->elem_size
                                        : type_size(field->elem_type);
    if (element_size <= 0)
        return;
    for (level = 1; level <= field->dim_count && address_value >= 0; ++level) {
        int next = -1;
        stride = element_size;
        for (dimension = level; dimension < field->dim_count; ++dimension)
            if (field->dims[dimension] > 0)
                stride *= field->dims[dimension];
        for (i = 0; i < mir.count; ++i) {
            struct MirInsn *insn = &mir.insns[i];
            const struct MirInsn *source;
            if (insn->opcode != MIR_INDEX_ADDRESS || insn->src1 < 0)
                continue;
            /* The array's decay may still be a deferred load of the
             * member address. */
            source = mir_definition(insn->src1);
            if (insn->src1 != address_value &&
                (source == NULL || source->opcode != MIR_LOAD_INDIRECT ||
                 source->src1 != address_value ||
                 (source->memory_flags & 8) == 0))
                continue;
            insn->type = type_add_ptr(field->elem_type);
            insn->memory_size = type_size(field->elem_type);
            insn->immediate = stride;
            next = insn->dst;
        }
        address_value = next;
    }
}

/*
 * Try to resolve one deferred (memory_flags & 8) MIR_MEMBER_ADDRESS
 * instruction's field now: derive the base struct type either from a named
 * object/declaration, or from the current type of the instruction that
 * defines src1.  Returns 1 and fills in the field's offset/type/memory
 * metadata on success, 0 (leaving insn untouched) if the base type still
 * cannot be determined.
 *
 * For a chained pointer-member access (`a.p->c`), src1's definition is
 * itself a deferred MIR_LOAD_INDIRECT whose own type is filled in by the
 * indirect-load pointee-type inference below - so a single pass over
 * member-address instructions run before that inference sees an
 * unresolved (type 0) src1 for the second link in the chain.  The caller
 * runs this twice, with the indirect-load inference in between, so a
 * second link gets a base type resolved by the first pass before the
 * retry.
 */
static int mir_try_resolve_deferred_member_address(struct MirInsn *insn)
{
    struct MirInsn *base_definition;
    struct FieldDef *field;
    int base_type = 0;
    int object;

    object = insn->base_name[0] != 0 ? mir_find_object(insn->base_name) : -1;
    if (object >= 0)
        base_type = mir.objects[object].type;
    else if (insn->base_name[0] != 0)
        base_type = mir_named_type(insn->base_name);
    if (base_type == 0) {
        base_definition = mir_mutable_definition(insn->src1);
        if (base_definition != NULL)
            base_type = base_definition->type;
    }
    if (type_ptr_depth(base_type) > 0)
        base_type = type_decay_ptr(base_type);
    field = find_field_def(base_struct_id_from_type(base_type), insn->name);
    if (field == NULL)
        field = ast_unique_field_by_name(insn->name);
    if (field == NULL)
        return 0;
    insn->immediate = field->offset;
    insn->type = type_add_ptr(field->type);
    mir_set_field_memory(insn, field);
    mir_repair_member_array_subscripts(insn->dst, field);
    return 1;
}

static int mir_deferred_call_arguments_are_well_ordered(
    int call_index, int has_proto, int parameter_count, int variadic)
{
    const struct MirInsn *call;
    int argument_count = 0;
    long last_position = -1;
    int matching_calls = 0;
    int instruction;

    /* Do not partially rewrite malformed calls: inserted conversions change
     * instruction indices, so a late/duplicate argument could otherwise make
     * the remainder of this pass skip or rewrite the wrong instruction. */
    if (call_index < 0 || call_index >= mir.count)
        return 0;
    call = &mir.insns[call_index];
    if (call->secondary_offset < 0 ||
        call->secondary_offset >= mir.next_call_id)
        return 0;
    for (instruction = 0; instruction < mir.count; ++instruction) {
        const struct MirInsn *insn = &mir.insns[instruction];
        int prior;

        if ((insn->opcode == MIR_CALL ||
             insn->opcode == MIR_CALL_AGGREGATE) &&
            insn->secondary_offset == call->secondary_offset)
            ++matching_calls;
        if (insn->opcode != MIR_ARG ||
            insn->secondary_offset != call->secondary_offset)
            continue;
        if (instruction >= call_index || insn->immediate < 0)
            return 0;
        for (prior = 0; prior < instruction; ++prior)
            if (mir.insns[prior].opcode == MIR_ARG &&
                mir.insns[prior].secondary_offset == call->secondary_offset &&
                mir.insns[prior].immediate == insn->immediate)
                return 0;
        ++argument_count;
        if (insn->immediate > last_position)
            last_position = insn->immediate;
    }
    if (matching_calls != 1 ||
        last_position != (long)argument_count - 1)
        return 0;
    if (has_proto) {
        if (parameter_count < 0 || parameter_count > MAX_PROTO_PARAMS ||
            argument_count < parameter_count ||
            (!variadic && argument_count != parameter_count))
            return 0;
    }
    return 1;
}

static int mir_deferred_function_pointer_call_is_well_ordered(
    int call_index, int declaration)
{
    if (declaration < 0 || declaration >= mir.declared_count ||
        call_index < 0 || call_index >= mir.count ||
        mir.insns[call_index].src1 >= 0)
        return 0;
    return mir_deferred_call_arguments_are_well_ordered(
        call_index, mir.declared_has_proto[declaration],
        mir.declared_proto_nargs[declaration],
        mir.declared_proto_variadic[declaration]);
}

/* A narrow integer constant's value as an operand of a 4-byte operation:
 * an operand lowering could not convert (a nested-block local's forwarded
 * update) still widens by its own type, so the unsigned short constant
 * whose bits are -68 is 65468 in `t + 1UL`, not -68. */
static long mir_repaired_operand_constant(const struct MirInsn *constant,
                                          int operand_type)
{
    int bytes = type_size(constant->type);
    unsigned long mask;
    unsigned long sign;
    unsigned long bits;

    if (type_size(operand_type) != 4 || (bytes != 1 && bytes != 2) ||
        type_ptr_depth(constant->type) != 0)
        return constant->immediate;
    mask = bytes == 1 ? 0xffUL : 0xffffUL;
    sign = bytes == 1 ? 0x80UL : 0x8000UL;
    bits = (unsigned long)constant->immediate & mask;
    if ((constant->type & TYPE_UNSIGNED) == 0 && (bits & sign) != 0)
        bits |= ~mask;
    return (long)bits;
}

static int mir_fold_repaired_integer_binary(struct MirInsn *insn)
{
    struct MirInsn *left;
    struct MirInsn *right;
    int operand_type = insn->secondary_offset;
    int left_value = insn->src1;
    int right_value = insn->src2;
    int compare = insn->immediate == TOK_EQ || insn->immediate == TOK_NE ||
        insn->immediate == '<' || insn->immediate == '>' ||
        insn->immediate == TOK_LE || insn->immediate == TOK_GE;
    long folded;
    int byte_update=type_size(insn->type)==1 && !type_is_bool(insn->type) &&
        !insn->narrowed_for_counter_update &&
        (insn->immediate=='+' || insn->immediate=='-');

    if (insn->opcode != MIR_BINARY)
        return 0;
    left = mir_mutable_definition(left_value);
    right = mir_mutable_definition(right_value);
    if (byte_update && right!=NULL && right->opcode==MIR_CONST && right->immediate==1)
        operand_type=TYPE_INT | TYPE_UNSIGNED;
    else byte_update=0;
    if (left == NULL || right == NULL ||
        left->opcode != MIR_CONST || right->opcode != MIR_CONST ||
        type_is_float(left->type) || type_is_float(right->type) ||
        type_is_float(operand_type) || type_ptr_depth(operand_type) != 0 ||
        (type_size(operand_type) != 2 && type_size(operand_type) != 4) ||
        !(compare
              ? mir_fold_constant_compare(
                    (int)insn->immediate,
                    mir_repaired_operand_constant(left, operand_type),
                    mir_repaired_operand_constant(right, operand_type),
                    operand_type, &folded)
              : mir_fold_constant_binary(
                    (int)insn->immediate,
                    mir_repaired_operand_constant(left, operand_type),
                    mir_repaired_operand_constant(right, operand_type),
                    operand_type, &folded)))
        return 0;
    if (byte_update) {
        folded &= 255L;
        if ((insn->type&TYPE_UNSIGNED)==0 && folded>=128L) folded-=256L;
    }
    insn->opcode = MIR_CONST;
    insn->src1 = -1;
    insn->src2 = -1;
    insn->immediate = folded;
    insn->secondary_offset = 0;
    if (type_size(insn->type) == 4)
        insn->memory_flags |= MIR_MEMORY_FLAG_DEFERRED_WIDE_CONST;
    if (mir_value_use_count(left_value) == 0) {
        left->opcode = MIR_NOP;
        left->dst = -1;
    }
    if (right_value != left_value &&
        mir_value_use_count(right_value) == 0) {
        right->opcode = MIR_NOP;
        right->dst = -1;
    }
    return 1;
}

static int mir_fold_repaired_integer_unary(struct MirInsn *insn)
{
    struct MirInsn *source;
    int bytes = type_size(insn->type);
    unsigned long mask;
    unsigned long bits;
    int operand = insn->src1;
    int source_nonzero;

    if (insn->opcode != MIR_UNARY || operand < 0 ||
        (bytes != 1 && bytes != 2 && bytes != 4) ||
        type_is_float(insn->type))
        return 0;
    source = mir_mutable_definition(operand);
    if (source == NULL || source->opcode != MIR_CONST ||
        type_is_float(source->type))
        return 0;
    source_nonzero = ((unsigned long)source->immediate &
        (type_size(source->type) == 4 ? 0xffffffffUL :
         type_size(source->type) == 1 ? 0xffUL : 0xffffUL)) != 0;
    if (type_is_bool(insn->type)) {
        if (insn->immediate != 0)
            return 0;
        bits = source_nonzero;
    } else {
        mask = bytes == 4 ? 0xffffffffUL : bytes == 2 ? 0xffffUL : 0xffUL;
        bits = (unsigned long)source->immediate & mask;
        if (bytes == 4 && type_size(source->type) != 4) {
            int source_bytes = type_size(source->type);
            unsigned long source_mask;
            unsigned long sign;

            if (insn->immediate != 0 ||
                (source_bytes != 1 && source_bytes != 2))
                return 0;
            source_mask = source_bytes == 1 ? 0xffUL : 0xffffUL;
            sign = source_bytes == 1 ? 0x80UL : 0x8000UL;
            bits = (unsigned long)source->immediate & source_mask;
            if ((source->type & TYPE_UNSIGNED) == 0 &&
                type_ptr_depth(source->type) == 0 && (bits & sign) != 0)
                bits |= ~source_mask;
            bits &= mask;
        }
        if (insn->immediate == '-')
            bits = (0UL - bits) & mask;
        else if (insn->immediate == '~')
            bits = (~bits) & mask;
        else if (insn->immediate == '!')
            bits = !source_nonzero;
        else if (insn->immediate != 0 && insn->immediate != '+')
            return 0;
        if (bytes == 1 && (insn->type & TYPE_UNSIGNED) == 0 &&
            type_ptr_depth(insn->type) == 0 && (bits & 0x80UL) != 0)
            bits |= ~0xffUL;
    }
    if (bytes == 1 || (bytes == 4 && type_size(source->type) != 4))
        ++mir_extended_integer_constant_conversion_fold_count;
    insn->opcode = MIR_CONST;
    insn->src1 = -1;
    insn->src2 = -1;
    insn->immediate = (long)bits;
    if (mir_value_use_count(operand) == 0) {
        source->opcode = MIR_NOP;
        source->dst = -1;
    }
    return 1;
}

/* Deferred arithmetic can acquire a float type only after its loads and
 * updates are repaired. Materialize implicit conversions at that point;
 * explicit casts remain authoritative and integer-only graphs stay intact. */
static void mir_repair_deferred_float_types(void)
{
    int changed;
    int i;

    do {
        changed = 0;
        for (i = 0; i < mir.count; ++i) {
            struct MirInsn *insn = &mir.insns[i];
            struct MirInsn *left;
            struct MirInsn *right;
            struct MirInsn *left_conversion = NULL;
            struct MirInsn *right_conversion = NULL;
            int operand_type;
            int result_type;
            int left_value;
            int right_value;
            int convert_left;
            int convert_right;

            if (insn->opcode == MIR_UNARY && insn->src1 >= 0 &&
                (insn->immediate == '+' || insn->immediate == '-')) {
                left = mir_mutable_definition(insn->src1);
                if (left != NULL && type_is_float(left->type) &&
                    insn->type != left->type) {
                    insn->type = left->type;
                    changed = 1;
                }
                continue;
            }
            if ((insn->opcode != MIR_BINARY && insn->opcode != MIR_PHI) ||
                !insn->deferred_operand_types ||
                insn->src1 < 0 || insn->src2 < 0)
                continue;
            left = mir_mutable_definition(insn->src1);
            right = mir_mutable_definition(insn->src2);
            if (left != NULL && left->opcode == MIR_UNARY &&
                left->deferred_operand_types) {
                left_conversion = left;
                left = mir_mutable_definition(left->src1);
            }
            if (right != NULL && right->opcode == MIR_UNARY &&
                right->deferred_operand_types) {
                right_conversion = right;
                right = mir_mutable_definition(right->src1);
            }
            if (left == NULL || right == NULL ||
                left->type == 0 || right->type == 0 ||
                type_ptr_depth(left->type) != 0 ||
                type_ptr_depth(right->type) != 0 ||
                (!type_is_float(left->type) && !type_is_float(right->type)))
                continue;
            operand_type = common_arith_type(left->type, right->type);
            result_type = insn->opcode == MIR_BINARY &&
                is_cmp_op((int)insn->immediate) ? TYPE_INT : operand_type;
            if (insn->type != result_type ||
                (insn->opcode == MIR_BINARY &&
                 insn->secondary_offset != operand_type)) {
                insn->type = result_type;
                if (insn->opcode == MIR_BINARY)
                    insn->secondary_offset = operand_type;
                changed = 1;
            }
            if (left_conversion != NULL &&
                left_conversion->type != operand_type) {
                left_conversion->type = operand_type;
                changed = 1;
            }
            if (right_conversion != NULL &&
                right_conversion->type != operand_type) {
                right_conversion->type = operand_type;
                changed = 1;
            }
            /* Deferred conditional arms already have edge-local conversions.
             * Binary conversions omitted as assumed identities do not. */
            if (insn->opcode != MIR_BINARY)
                continue;
            left_value = left->dst;
            right_value = right->dst;
            convert_left = left_conversion == NULL && left->type != operand_type;
            convert_right = right_conversion == NULL && right->type != operand_type;
            if (convert_left) {
                int value = mir_new_value();
                struct MirInsn *conversion =
                    mir_insert_instruction_before(i++, MIR_UNARY);
                if (conversion == NULL)
                    fatal("cannot insert deferred float conversion");
                conversion->dst = value;
                conversion->src1 = left_value;
                conversion->type = operand_type;
                conversion->deferred_operand_types = 1;
                mir.insns[i].src1 = value;
                changed = 1;
            }
            if (convert_right) {
                int value = mir_new_value();
                struct MirInsn *conversion =
                    mir_insert_instruction_before(i++, MIR_UNARY);
                if (conversion == NULL)
                    fatal("cannot insert deferred float conversion");
                conversion->dst = value;
                conversion->src1 = right_value;
                conversion->type = operand_type;
                conversion->deferred_operand_types = 1;
                mir.insns[i].src2 = value;
                changed = 1;
            }
        }
    } while (changed);
}

/* Whether `load` is the word load of a block-local pointer through its
 * address (the inner step of `*(*&p)`). */
static int mir_block_pointer_word_load(const struct MirInsn *load)
{
    const struct MirInsn *address;

    if (load->opcode != MIR_LOAD_INDIRECT ||
        (load->memory_flags & 256) == 0 || load->src1 < 0)
        return 0;
    address = mir_definition(load->src1);
    return address != NULL && address->opcode == MIR_ADDRESS &&
           strstr(address->name, "#b") != NULL;
}

/* The type of a value read through block-local pointers whose indirect loads
 * are not yet typed (`**pp`, `pp[0][0]`): each such load strips one pointer
 * level from the typed pointer it starts at. 0 if unknown. */
static int mir_untyped_chain_type(const struct MirInsn *value, int depth)
{
    const struct MirInsn *address;
    int base;

    if (value == NULL || depth > 4)
        return 0;
    if (type_ptr_depth(value->type) > 0)
        return value->type;
    if (value->opcode != MIR_LOAD_INDIRECT || value->bit_width != 0 ||
        value->src1 < 0 ||
        (value->type != 0 && (value->memory_flags & 256) == 0))
        return 0;
    address = mir_definition(value->src1);
    if (address == NULL)
        return 0;
    if (address->opcode == MIR_INDEX_ADDRESS) {
        if (address->src1 < 0)
            return 0;
        address = mir_definition(address->src1);
    }
    base = mir_untyped_chain_type(address, depth + 1);
    return type_ptr_depth(base) > 0 ? type_decay_ptr(base) : 0;
}

/* The promoted type of a deferred binary's operand during scoped repair. A
 * member load is typed only after that repair, but its member address
 * already is: assuming int for it would narrow a long target's operation
 * (`s.m %= (b -= 1)`). Other untyped operands keep the int assumption. */
static int mir_repair_operand_type(const struct MirInsn *operand)
{
    const struct MirInsn *address;
    const struct MirInsn *pointer;

    if (operand->opcode == MIR_LOAD_INDIRECT && operand->bit_width == 0 &&
        operand->src1 >= 0) {
        address = mir_definition(operand->src1);
        /* A load through a block-local pointer is untyped or was typed as if
         * that pointer were an int; the pointer it is read through has the
         * pointee. */
        pointer = address;
        if (pointer != NULL && pointer->opcode == MIR_BINARY &&
            type_ptr_depth(pointer->type) == 0 &&
            (pointer->immediate == '+' || pointer->immediate == '-') &&
            pointer->src1 >= 0)
            pointer = mir_definition(pointer->src1);
        if (pointer != NULL &&
            (pointer->opcode == MIR_LOAD || pointer->opcode == MIR_UNARY ||
             (pointer->opcode == MIR_ADDRESS && pointer->name[0] != 0 &&
              strchr(pointer->name + 1, '#') != NULL)) &&
            type_ptr_depth(pointer->type) == 1 &&
            type_ptr_depth(operand->type) == 0 &&
            !type_is_float(type_decay_ptr(pointer->type)) &&
            !type_is_struct_object(type_decay_ptr(pointer->type)) &&
            type_decay_ptr(pointer->type) != 0)
            return promote_int_type(type_decay_ptr(pointer->type));
    }
    /* A load through untyped block-local pointers was assumed int. */
    if (operand->opcode == MIR_LOAD_INDIRECT && operand->bit_width == 0 &&
        operand->src1 >= 0 &&
        (operand->type == 0 || operand->type == TYPE_INT)) {
        int chain = type_decay_ptr(mir_untyped_chain_type(
            mir_definition(operand->src1), 0));

        if (chain == 0)
            chain = mir_untyped_chain_type(operand, 0);
        if (chain != 0 && type_ptr_depth(chain) == 0 &&
            !type_is_float(chain) && !type_is_struct_object(chain))
            return promote_int_type(chain);
    }
    if (operand->type != 0)
        return mir_promoted_operand_type(operand);
    if (operand->opcode == MIR_LOAD_INDIRECT && operand->bit_width == 0 &&
        operand->src1 >= 0) {
        address = mir_definition(operand->src1);
        if (address != NULL &&
            (address->opcode == MIR_MEMBER_ADDRESS ||
             address->opcode == MIR_INDEX_ADDRESS) &&
            type_ptr_depth(address->type) == 1 &&
            !type_is_float(type_decay_ptr(address->type)) &&
            !type_is_struct_object(type_decay_ptr(address->type)))
            return promote_int_type(type_decay_ptr(address->type));
    }
    return TYPE_INT;
}

/* The type of an operand for a repaired operation: a word load through
 * untyped block pointers (`**pp`) still has the int it was assumed to be,
 * while its chain gives the four-byte type it really reads. */
static int mir_repaired_wide_operand_type(const struct MirInsn *operand)
{
    int chain_type;

    if (operand->opcode != MIR_LOAD_INDIRECT || operand->bit_width != 0)
        return operand->type;
    chain_type = mir_repair_operand_type(operand);
    if (operand->type != TYPE_INT) {
        /* A load through a block-local pointer plus a long offset was
         * assumed long; its pointee may be narrower. */
        return type_size(operand->type) == 4 &&
                       !type_is_float(operand->type) &&
                       type_ptr_depth(operand->type) == 0 &&
                       type_size(chain_type) < 4 &&
                       !type_is_float(chain_type) &&
                       type_ptr_depth(chain_type) == 0
            ? chain_type : operand->type;
    }
    return type_size(chain_type) == 4 && !type_is_float(chain_type) &&
                   type_ptr_depth(chain_type) == 0
        ? chain_type : operand->type;
}

/* The value of a constant seen through plain conversions and unary + - ~,
 * each truncating to its type and extending by that type's signedness. */
static int mir_converted_constant_value(const struct MirInsn *insn,
                                        long *value)
{
    int bytes;
    unsigned long mask;
    unsigned long bits;

    if (insn == NULL || type_ptr_depth(insn->type) != 0 ||
        type_is_float(insn->type))
        return 0;
    if (insn->opcode == MIR_UNARY && insn->src1 >= 0 &&
        (insn->immediate == 0 || insn->immediate == '+' ||
         insn->immediate == '-' || insn->immediate == '~')) {
        if (!mir_converted_constant_value(mir_definition(insn->src1), value))
            return 0;
        if (insn->immediate == '-')
            *value = (long)(0UL - (unsigned long)*value);
        else if (insn->immediate == '~')
            *value = ~*value;
    } else if (insn->opcode == MIR_CONST) {
        *value = insn->immediate;
    } else {
        return 0;
    }
    bytes = type_size(insn->type);
    if (bytes != 1 && bytes != 2 && bytes != 4)
        return 0;
    mask = bytes == 4 ? 0xffffffffUL : bytes == 2 ? 0xffffUL : 0xffUL;
    bits = (unsigned long)*value & mask;
    if ((insn->type & TYPE_UNSIGNED) == 0 &&
        (bits & ((mask >> 1) + 1)) != 0)
        bits |= ~mask;
    *value = (long)bits;
    return 1;
}

/* Whether a deferred binary's operand is a negative one- or two-byte
 * constant, or conversions of one, narrower than the operation's four-byte
 * integer type. A non-negative one widens to the same bits either way. */
static int mir_narrow_constant_operand(const struct MirInsn *operand,
                                       int operand_type)
{
    long value;

    if (operand == NULL || type_size(operand_type) != 4 ||
        type_is_float(operand_type) || type_ptr_depth(operand_type) != 0 ||
        (type_size(operand->type) != 1 && type_size(operand->type) != 2))
        return 0;
    return mir_converted_constant_value(operand, &value) && value < 0;
}

/* Convert operand 1 or 2 of the binary at `index` to `type`, marked like
 * lowering's conversions so later rounds retype rather than repeat it. */
static void mir_insert_repair_widening(int index, int operand, int type)
{
    int value = mir_new_value();
    struct MirInsn *conversion =
        mir_insert_instruction_before(index, MIR_UNARY);

    if (conversion == NULL)
        fatal("cannot insert deferred integer conversion");
    conversion->dst = value;
    conversion->src1 = operand == 1 ? mir.insns[index + 1].src1
                                    : mir.insns[index + 1].src2;
    conversion->type = type;
    conversion->immediate = 0;
    conversion->deferred_operand_types = 1;
    if (operand == 1)
        mir.insns[index + 1].src1 = value;
    else
        mir.insns[index + 1].src2 = value;
}

/* Types each indirect load and store from the pointer it goes through. */
static void mir_infer_indirect_pointee_types(void)
{
    int i;

    for (i = 0; i < mir.count; ++i) {
        struct MirInsn *insn = &mir.insns[i];
        struct MirInsn *address;
        int pointee_type;
        if (insn->opcode == MIR_INDEX_ADDRESS && insn->src1 >= 0) {
            struct MirInsn *base = mir_mutable_definition(insn->src1);
            if (base != NULL &&
                (base->opcode == MIR_CALL ||
                 (base->opcode == MIR_LOAD_INDIRECT &&
                  ((base->memory_flags & 256) != 0 ||
                   (type_ptr_depth(insn->type) == 1 &&
                    type_decay_ptr(insn->type) == 0)))) &&
                type_ptr_depth(base->type) > 0) {
                insn->type = base->type;
                insn->memory_size = type_size(type_decay_ptr(base->type));
                if ((insn->memory_flags & MIR_MEMORY_FLAG_ROW_STRIDE) == 0)
                    insn->immediate = type_index_elem_size(base->type);
            }
        }
        if ((insn->opcode != MIR_LOAD_INDIRECT &&
             insn->opcode != MIR_STORE_INDIRECT) ||
            insn->bit_width > 0 || insn->src1 < 0)
            continue;
        address = mir_mutable_definition(insn->src1);
        if (address == NULL || type_ptr_depth(address->type) == 0)
            continue;
        if (insn->opcode == MIR_LOAD_INDIRECT &&
            address->opcode == MIR_LOAD && address->name[0] != 0 &&
            (mir_declared_is_pointer_array(address->name) ||
             mir_named_pointer_has_unique_array_address(address->name))) {
            mir_replace_value_uses(insn->dst, insn->src1);
            insn->opcode = MIR_NOP;
            insn->dst = -1;
            continue;
        }
        if ((insn->memory_flags & 256) != 0) {
            if (type_ptr_depth(insn->type) == 0 &&
                type_ptr_depth(address->type) == 2)
                insn->type = type_decay_ptr(address->type);
            continue;
        }
        pointee_type = type_decay_ptr(address->type);
        if (type_size(pointee_type) <= 0)
            continue;
        /* TYPE_PTR2 is the deepest representable pointer type, so taking
         * the address of a pointer-to-pointer saturates instead of creating
         * a third pointer level.  Do not let repair infer a shallower load
         * type from that saturated address and lose the original pointee
         * depth; later index scaling needs the preserved pointer-to-pointer
         * type to select a two-byte pointer-element stride. */
        if (type_ptr_depth(address->type) == 2 &&
            type_ptr_depth(insn->type) >
                type_ptr_depth(pointee_type))
            continue;
        if (insn->opcode == MIR_LOAD_INDIRECT &&
            type_ptr_depth(pointee_type) == 0 &&
            type_is_struct_object(pointee_type)) {
            int use;
            /* A by-value aggregate argument lowered through a pointer that
             * was untyped then still carries the placeholder scalar type. */
            for (use = 0; use < mir.count; ++use)
                if (mir.insns[use].opcode == MIR_ARG &&
                    mir.insns[use].src1 == insn->dst &&
                    !type_is_struct_object(mir.insns[use].type))
                    mir.insns[use].type = pointee_type;
            mir_replace_value_uses(insn->dst, insn->src1);
            insn->opcode = MIR_NOP;
            insn->dst = -1;
            continue;
        }
        if (insn->opcode == MIR_STORE_INDIRECT && insn->type != pointee_type) {
            mir_retarget_store_conversion(insn, pointee_type);
            /* So does the conversion owed to a source still untyped. */
            if (type_is_struct_object(pointee_type))
                insn->deferred_conversion_type = 0;
            else if (insn->deferred_conversion_type != 0 ||
                     type_is_bool(pointee_type))
                insn->deferred_conversion_type = pointee_type;
        }
        insn->type = pointee_type;
        insn->memory_size = type_size(pointee_type);
    }
}

/* Reads an operand of a deferred-type binary through the conversion lowering
 * made to the assumed type. */
static struct MirInsn *mir_deferred_binary_operand(int value,
                                                   struct MirInsn **conversion)
{
    struct MirInsn *operand = mir_mutable_definition(value);

    *conversion = NULL;
    if (operand != NULL && operand->opcode == MIR_UNARY &&
        operand->deferred_operand_types) {
        *conversion = operand;
        operand = mir_mutable_definition(operand->src1);
    }
    return operand;
}

/* Widens a deferred-type arithmetic binary that reads a 32-bit member
 * resolved after it was lowered as int.  Only a consumer that needs the
 * whole value calls this: a result narrowed straight back to int is the same
 * at either width. */
static void mir_widen_deferred_arithmetic(struct MirInsn *insn)
{
    struct MirInsn *left;
    struct MirInsn *right;
    struct MirInsn *left_conversion;
    struct MirInsn *right_conversion;
    int widened;

    if (insn == NULL || insn->opcode != MIR_BINARY ||
        !insn->deferred_operand_types ||
        (insn->immediate != '+' && insn->immediate != '-' &&
         insn->immediate != '*' && insn->immediate != '&' &&
         insn->immediate != '|' && insn->immediate != '^' &&
         insn->immediate != '/' && insn->immediate != '%') ||
        type_ptr_depth(insn->type) > 0 || type_is_float(insn->type))
        return;
    left = mir_deferred_binary_operand(insn->src1, &left_conversion);
    right = mir_deferred_binary_operand(insn->src2, &right_conversion);
    if (left == NULL || right == NULL)
        return;
    mir_widen_deferred_arithmetic(left);
    mir_widen_deferred_arithmetic(right);
    if (type_ptr_depth(left->type) > 0 || type_ptr_depth(right->type) > 0 ||
        type_is_float(left->type) || type_is_float(right->type) ||
        (type_size(left->type) < 4 && type_size(right->type) < 4))
        return;
    widened = common_arith_type(mir_promoted_operand_type(left),
                                mir_promoted_operand_type(right));
    if (type_size(widened) <= type_size(insn->type))
        return;
    insn->type = widened;
    insn->secondary_offset = widened;
    if (left_conversion != NULL)
        left_conversion->type = widened;
    if (right_conversion != NULL)
        right_conversion->type = widened;
}

/* Gives each deferred member load and store the metadata of its member
 * address once that address has its field. A load of an array member only
 * decays to the member's address. */
static void mir_apply_resolved_member_metadata(void)
{
    int i;

    for (i = 0; i < mir.count; ++i) {
        struct MirInsn *insn = &mir.insns[i];
        struct MirInsn *address;
        if ((insn->opcode != MIR_LOAD_INDIRECT &&
             insn->opcode != MIR_STORE_INDIRECT) ||
            (insn->memory_flags & 8) == 0)
            continue;
        address = mir_mutable_definition(insn->src1);
        if (address == NULL || address->opcode == MIR_OPAQUE)
            continue;
        if (address->opcode != MIR_MEMBER_ADDRESS)
            continue;
        if ((address->memory_flags & 2) != 0 &&
            insn->opcode == MIR_LOAD_INDIRECT) {
            mir_replace_value_uses(insn->dst, insn->src1);
            insn->opcode = MIR_NOP;
            insn->dst = -1;
            continue;
        }
        if (insn->opcode == MIR_STORE_INDIRECT && address->bit_width == 0 &&
            type_ptr_depth(address->type) > 0)
            mir_retarget_store_conversion(insn,
                                          type_decay_ptr(address->type));
        insn->memory_size = address->memory_size;
        insn->memory_flags = address->memory_flags;
        insn->bit_width = address->bit_width;
        insn->bit_shift = address->bit_shift;
        insn->bit_mask = address->bit_mask;
        /* A bit-field is extracted with its declared signedness, which the
         * unresolved load's assumed type does not carry. */
        if (insn->opcode == MIR_LOAD_INDIRECT && address->bit_width > 0 &&
            type_ptr_depth(address->type) > 0)
            insn->type = type_decay_ptr(address->type);
    }
}

/* Reports whether a member address is indexed, directly or through the
 * decay load of an array member. */
static int mir_member_address_feeds_index(int instruction)
{
    int value = mir.insns[instruction].dst;
    int i;

    for (i = instruction + 1; value >= 0 && i < mir.count; ++i) {
        const struct MirInsn *use = &mir.insns[i];
        if (use->opcode == MIR_INDEX_ADDRESS && use->src1 == value)
            return 1;
        if (use->opcode == MIR_LOAD_INDIRECT && use->src1 == value &&
            use->dst >= 0) {
            int j;
            for (j = i + 1; j < mir.count; ++j)
                if (mir.insns[j].opcode == MIR_INDEX_ADDRESS &&
                    mir.insns[j].src1 == use->dst)
                    return 1;
        }
    }
    return 0;
}

/* Gives each argument of an unprototyped call, or past a prototype's fixed
 * parameters, the type of the value it passes.  A fixed parameter keeps its
 * prototype type.  Repeated after pointee inference, which can retype a load
 * a block-local pointer feeds into an argument; those later passes skip
 * calls with no recorded signature. */
static void mir_refresh_unprototyped_argument_types(int require_signature)
{
    int i;

    for (i = 0; i < mir.count; ++i)
        if (mir.insns[i].opcode == MIR_ARG && mir.insns[i].src1 >= 0) {
            int call_id = mir.insns[i].secondary_offset;
            long position = mir.insns[i].immediate;
            int target_type = 0;
            int source_value = mir.insns[i].src1;
            struct MirInsn *source =
                mir_mutable_definition(source_value);

            /* Declaration replay can refine a load or expression type, but
             * a fixed parameter's ABI type still comes from its prototype.
             * Keep conversions implied by MIR_ARG for exact call schedules. */
            if (call_id >= 0 && call_id < mir.call_signature_capacity &&
                mir.call_signatures[call_id].present &&
                mir.call_signatures[call_id].has_proto && position >= 0 &&
                position < MAX_PROTO_PARAMS &&
                position < mir.call_signatures[call_id].parameter_count)
                target_type =
                    mir.call_signatures[call_id].parameter_types[position];
            if (target_type != 0) {
                mir.insns[i].type = target_type;
                continue;
            }
            if (require_signature &&
                !(call_id >= 0 && call_id < mir.call_signature_capacity &&
                  mir.call_signatures[call_id].present))
                continue;
            if (source != NULL && source->type != 0 &&
                !type_is_struct_object(mir.insns[i].type))
                mir.insns[i].type = source->type;
        }
}

/* A ?: typed at build as if a nested-block local were int: its type is the
 * usual arithmetic conversion of the repaired arms, and both arm conversions
 * follow. Returns whether the type changed. */
static int mir_repair_deferred_conditional_phi(struct MirInsn *insn)
{
    struct MirInsn *left = mir_mutable_definition(insn->src1);
    struct MirInsn *right = mir_mutable_definition(insn->src2);
    struct MirInsn *left_source;
    struct MirInsn *right_source;
    int repaired_type;

    if (left == NULL || right == NULL ||
        left->opcode != MIR_UNARY || right->opcode != MIR_UNARY ||
        !left->deferred_operand_types || !right->deferred_operand_types)
        return 0;
    left_source = mir_mutable_definition(left->src1);
    right_source = mir_mutable_definition(right->src1);
    if (left_source == NULL || right_source == NULL ||
        type_ptr_depth(left_source->type) != 0 ||
        type_ptr_depth(right_source->type) != 0)
        return 0;
    /* An && or || arm is an untyped 0/1 phi that the arm conversion may
     * widen; give it its int type. */
    if (left_source->opcode == MIR_PHI && left_source->type == 0)
        left_source->type = TYPE_INT;
    if (right_source->opcode == MIR_PHI && right_source->type == 0)
        right_source->type = TYPE_INT;
    repaired_type = common_arith_type(
        left_source->type != 0
            ? mir_promoted_operand_type(left_source) : TYPE_INT,
        right_source->type != 0
            ? mir_promoted_operand_type(right_source) : TYPE_INT);
    if (insn->type == repaired_type)
        return 0;
    insn->type = repaired_type;
    left->type = repaired_type;
    right->type = repaired_type;
    return 1;
}

/* Whether an operand is a constant or conversion typed wider than the
 * operation, which a narrow operation cannot consume; loads are truncated by
 * the selector. */
static int mir_operand_wider_than(int value, int type)
{
    const struct MirInsn *operand = mir_definition(value);

    return operand != NULL &&
           (operand->opcode == MIR_CONST || operand->opcode == MIR_UNARY ||
            (operand->opcode == MIR_LOAD && operand->name[0] != 0 &&
             strchr(operand->name + 1, '#') != NULL)) &&
           operand->type != 0 &&
           type_ptr_depth(operand->type) == 0 &&
           !type_is_float(operand->type) &&
           type_size(operand->type) > type_size(type);
}

/* Whether an arithmetic result is only read back through a conversion no
 * wider than the operation, which keeps the low bits whatever the width. */
static int mir_result_only_narrowed(const struct MirInsn *insn)
{
    const struct MirInsn *user;
    int last;

    if (insn->immediate != '+' && insn->immediate != '-' &&
        insn->immediate != '*' && insn->immediate != '&' &&
        insn->immediate != '|' && insn->immediate != '^')
        return 0;
    if (mir_value_use_count(insn->dst) != 1)
        return 0;
    last = mir_last_value_use(insn->dst);
    if (last < 0)
        return 0;
    user = &mir.insns[last];
    return user->opcode == MIR_UNARY && user->immediate == 0 &&
           user->src1 == insn->dst && type_size(user->type) > 0 &&
           type_size(user->type) <= type_size(insn->type);
}

/* Propagates the stable type of a repaired operand through ordinary unary
 * expressions, conditional phis and the operations that consume them.  A
 * late run follows member types resolved after the first; it leaves alone
 * the arithmetic an earlier run already settled as narrow. */
static void mir_repair_scoped_types(int late)
{
    int i;
    int changed;

    /* A C99 for-init local is deferred like a block local; an
     * operation on it was typed as if it were int too. */
    if (mir.alias_count <= 0)
        return;
    do {
        changed = 0;
        for (i = 0; i < mir.count; ++i) {
            struct MirInsn *insn = &mir.insns[i];
            struct MirInsn *source;
            struct MirInsn *left;
            struct MirInsn *right;
            int repaired_type;
            /* An operand's arrow member address resolves once its
             * pointer has its type, before an operation reads the
             * member's type from it. */
            if (insn->opcode == MIR_MEMBER_ADDRESS &&
                (insn->memory_flags & 8) != 0 &&
                ((insn->memory_flags & 16) != 0 ||
                 (insn->src1 >= 0 &&
                  mir_member_address_feeds_index(i)))) {
                if (mir_try_resolve_deferred_member_address(insn))
                    changed = 1;
                continue;
            }
            /* A block pointer's load has been bound above, but its
             * dereference still has the AST's assumed int type. Infer
             * that integer pointee before repairing binary consumers and
             * their provisional conversions, not in the later memory pass. */
            if (insn->opcode == MIR_LOAD_INDIRECT &&
                (insn->type == 0 || insn->type == TYPE_INT) &&
                insn->src1 >= 0 && insn->bit_width == 0 &&
                (insn->memory_flags & 256) == 0) {
                source = mir_mutable_definition(insn->src1);
                /* An element of a member array takes its type from the
                 * resolved index address, which a comparison or shift
                 * reads before the memory pass types the load. */
                if (source != NULL && source->opcode == MIR_INDEX_ADDRESS &&
                    source->src1 >= 0 &&
                    type_ptr_depth(source->type) == 1) {
                    const struct MirInsn *member =
                        mir_definition(source->src1);
                    /* The array may still be a decay load of its
                     * member address. */
                    if (member != NULL &&
                        member->opcode == MIR_LOAD_INDIRECT &&
                        member->src1 >= 0)
                        member = mir_definition(member->src1);
                    repaired_type = type_decay_ptr(source->type);
                    if (member != NULL &&
                        member->opcode == MIR_MEMBER_ADDRESS &&
                        type_size(repaired_type) > 0 &&
                        !type_is_float(repaired_type) &&
                        !type_is_struct_object(repaired_type)) {
                        if (insn->type != repaired_type) {
                            insn->type = repaired_type;
                            insn->memory_size = type_size(repaired_type);
                            changed = 1;
                        }
                        continue;
                    }
                }
                /* `*(*&p)` reads through a word load of the block
                 * pointer itself. */
                if (source != NULL && type_ptr_depth(source->type) > 0 &&
                    mir_block_pointer_word_load(source)) {
                    repaired_type = type_decay_ptr(source->type);
                    if (type_size(repaired_type) > 0 &&
                        type_ptr_depth(repaired_type) == 0 &&
                        !type_is_float(repaired_type) &&
                        !type_is_struct_object(repaired_type) &&
                        insn->type != repaired_type) {
                        insn->type = repaired_type;
                        insn->memory_size = type_size(repaired_type);
                        changed = 1;
                    }
                    continue;
                }
                /* `p[i]` and `*(p + i)` read through an index address
                 * or a sum whose base is that block pointer's load. */
                if (source != NULL &&
                    (source->opcode == MIR_INDEX_ADDRESS ||
                     (source->opcode == MIR_BINARY &&
                      (source->immediate == '+' ||
                       source->immediate == '-'))) &&
                    source->src1 >= 0)
                    source = mir_mutable_definition(source->src1);
                /* `a[i][j]` nests one index address per dimension,
                 * each row read through a subscript-value load. */
                while (source != NULL && source->src1 >= 0 &&
                       (source->opcode == MIR_INDEX_ADDRESS ||
                        (source->opcode == MIR_LOAD_INDIRECT &&
                         (source->memory_flags &
                          MIR_MEMORY_FLAG_SUBSCRIPT_VALUE) != 0)))
                    source = mir_mutable_definition(source->src1);
                /* `*&x` reads the block local or for-init local
                 * itself. */
                if (source == NULL || type_ptr_depth(source->type) == 0)
                    continue;
                if (source->opcode == MIR_ADDRESS) {
                    if (source->name[0] == 0 ||
                        strchr(source->name + 1, '#') == NULL)
                        continue;
                } else if (source->opcode != MIR_LOAD ||
                           strstr(source->name, "#b") == NULL)
                    continue;
                repaired_type = type_decay_ptr(source->type);
                if (type_size(repaired_type) <= 0 ||
                    type_ptr_depth(repaired_type) != 0 ||
                    type_is_float(repaired_type) ||
                    type_is_struct_object(repaired_type))
                    continue;
                if (insn->type != repaired_type) {
                    insn->type = repaired_type;
                    insn->memory_size = type_size(repaired_type);
                    changed = 1;
                }
            } else if (insn->opcode == MIR_LOAD_INDIRECT &&
                       (insn->memory_flags & 256) != 0 &&
                       type_ptr_depth(insn->type) == 0 && insn->src1 >= 0) {
                source = mir_mutable_definition(insn->src1);
                if (source != NULL && source->opcode == MIR_ADDRESS &&
                    strstr(source->name, "#b") != NULL &&
                    type_ptr_depth(source->type) == 2) {
                    insn->type = type_decay_ptr(source->type);
                    changed = 1;
                }
            } else if (insn->opcode == MIR_UNARY && insn->src1 >= 0 &&
                (insn->immediate == '+' || insn->immediate == '-' ||
                 insn->immediate == '~')) {
                source = mir_mutable_definition(insn->src1);
                if (source == NULL || type_ptr_depth(source->type) != 0 ||
                    type_is_float(source->type))
                    continue;
                repaired_type = source->type != 0
                    ? mir_repair_operand_type(source)
                    : mir_promoted_operand_type(source);
                if (insn->type != repaired_type) {
                    insn->type = repaired_type;
                    changed = 1;
                }
            } else if (insn->opcode == MIR_BINARY &&
                       insn->deferred_operand_types &&
                       insn->src1 >= 0 && insn->src2 >= 0) {
                /* An operand typed wider only after the first repair still
                 * needs the operation widened to match it. */
                if (late && mir_result_only_narrowed(insn) &&
                    !mir_operand_wider_than(insn->src1, insn->type) &&
                    !mir_operand_wider_than(insn->src2, insn->type))
                    continue;
                /* Its AST typed the operation as int; derive it as C
                 * does from the repaired operand types. */
                int left_type;
                int right_type;
                int operand_type;
                struct MirInsn *left_conversion = NULL;
                struct MirInsn *right_conversion = NULL;
                left = mir_mutable_definition(insn->src1);
                right = mir_mutable_definition(insn->src2);
                /* Read operands through the conversions lowering made to
                 * the assumed type; they are retyped below. */
                if (left != NULL && left->opcode == MIR_UNARY &&
                    left->deferred_operand_types) {
                    left_conversion = left;
                    left = mir_mutable_definition(left->src1);
                }
                if (right != NULL && right->opcode == MIR_UNARY &&
                    right->deferred_operand_types) {
                    right_conversion = right;
                    right = mir_mutable_definition(right->src1);
                }
                if (left == NULL || right == NULL ||
                    type_ptr_depth(left->type) != 0 ||
                    type_ptr_depth(right->type) != 0)
                    continue;
                /* An && or || operand is an untyped 0/1 phi; a later
                 * conversion may widen it, so give it its int type. */
                if (left->opcode == MIR_PHI && left->type == 0)
                    left->type = TYPE_INT;
                if (right->opcode == MIR_PHI && right->type == 0)
                    right->type = TYPE_INT;
                left_type = mir_repair_operand_type(left);
                right_type = mir_repair_operand_type(right);
                operand_type =
                    insn->immediate == TOK_SHL || insn->immediate == TOK_SHR
                        ? left_type
                        : common_arith_type(left_type, right_type);
                repaired_type =
                    insn->immediate == '<' || insn->immediate == '>' ||
                    insn->immediate == TOK_LE || insn->immediate == TOK_GE ||
                    insn->immediate == TOK_EQ || insn->immediate == TOK_NE
                        ? TYPE_INT : operand_type;
                if (insn->type != repaired_type ||
                    insn->secondary_offset != operand_type) {
                    insn->type = repaired_type;
                    insn->secondary_offset = operand_type;
                    changed = 1;
                }
                /* A conversion's bits depend only on its width, but
                 * later passes rederive an arithmetic operation's type
                 * from its operands' types. Retype one only when its
                 * width is wrong or it would steer that rederivation
                 * elsewhere; other retypes would just defeat schedules
                 * matching it. A shift's count is never converted. */
                if (left_conversion != NULL &&
                    left_conversion->type != operand_type &&
                    (type_size(left_conversion->type) !=
                         type_size(operand_type) ||
                     (insn->immediate != TOK_SHL &&
                      insn->immediate != TOK_SHR &&
                      common_arith_type(
                          left_conversion->type,
                          right_conversion != NULL
                              ? right_conversion->type : right->type) !=
                          operand_type))) {
                    left_conversion->type = operand_type;
                    changed = 1;
                }
                if (right_conversion != NULL &&
                    right_conversion->type != operand_type &&
                    insn->immediate != TOK_SHL &&
                    insn->immediate != TOK_SHR &&
                    (type_size(right_conversion->type) !=
                         type_size(operand_type) ||
                     common_arith_type(
                         left_conversion != NULL
                             ? left_conversion->type : left->type,
                         right_conversion->type) != operand_type)) {
                    right_conversion->type = operand_type;
                    changed = 1;
                }
                /* A constant's widening that lowering omitted as an
                 * assumed identity (`(b = 933859954u) < l`, b a block
                 * short) still follows its own type; emitted as is, the
                 * short's bits 0x9272 would widen as 37490. */
                if (insn->immediate != TOK_SHL &&
                    insn->immediate != TOK_SHR) {
                    /* Decide both before an insertion moves them. */
                    int widen_left = left_conversion == NULL &&
                        mir_narrow_constant_operand(left, operand_type);
                    int widen_right = right_conversion == NULL &&
                        mir_narrow_constant_operand(right, operand_type);

                    if (widen_left)
                        mir_insert_repair_widening(i++, 1, operand_type);
                    if (widen_right)
                        mir_insert_repair_widening(i++, 2, operand_type);
                    if (widen_left || widen_right)
                        changed = 1;
                }
            } else if (insn->opcode == MIR_PHI &&
                       insn->deferred_operand_types &&
                       insn->src1 >= 0 && insn->src2 >= 0) {
                if (mir_repair_deferred_conditional_phi(insn))
                    changed = 1;
            } else if (insn->opcode == MIR_PHI && insn->src1 >= 0 &&
                       insn->src2 >= 0) {
                left = mir_mutable_definition(insn->src1);
                right = mir_mutable_definition(insn->src2);
                if (left != NULL && right != NULL &&
                    left->type != 0 && left->type == right->type &&
                    insn->type != left->type) {
                    insn->type = left->type;
                    changed = 1;
                }
            }
        }
    } while (changed);
}

/* Bind-stat scaffold (B0; removed by S8). The repair passes below are counted
 * by whether they change the instruction stream: the stream is digested
 * before and after a pass and a differing digest counts its key. Only runs
 * with DCC_BIND_STATS set. */
static unsigned long mir_bind_digest_mix(unsigned long h, unsigned long v)
{
    h = (h ^ v) * 16777619UL;
    return h ^ (h >> 15);
}

static unsigned long mir_bind_digest(void)
{
    unsigned long h = 2166136261UL;
    int i;
    const char *c;

    h = mir_bind_digest_mix(h, (unsigned long)mir.count);
    for (i = 0; i < mir.count; ++i) {
        const struct MirInsn *insn = &mir.insns[i];

        h = mir_bind_digest_mix(h, (unsigned long)insn->opcode);
        h = mir_bind_digest_mix(h, (unsigned long)insn->dst);
        h = mir_bind_digest_mix(h, (unsigned long)insn->src1);
        h = mir_bind_digest_mix(h, (unsigned long)insn->src2);
        h = mir_bind_digest_mix(h, (unsigned long)insn->type);
        h = mir_bind_digest_mix(h, (unsigned long)insn->immediate);
        h = mir_bind_digest_mix(h, (unsigned long)insn->object);
        h = mir_bind_digest_mix(h, (unsigned long)insn->memory_size);
        h = mir_bind_digest_mix(h, (unsigned long)insn->memory_flags);
        h = mir_bind_digest_mix(h, (unsigned long)insn->bit_width);
        h = mir_bind_digest_mix(h, (unsigned long)insn->secondary_offset);
        for (c = insn->name; *c != 0; ++c)
            h = mir_bind_digest_mix(h, (unsigned long)(unsigned char)*c);
        for (c = insn->base_name; *c != 0; ++c)
            h = mir_bind_digest_mix(h, (unsigned long)(unsigned char)*c);
    }
    return h;
}

/* Counts the deferral markers lowering left for the repairs to resolve. */
static void mir_bind_census_deferrals(void)
{
    int i;

    if (!bind_stats_enabled())
        return;
    for (i = 0; i < mir.count; ++i) {
        const struct MirInsn *insn = &mir.insns[i];

        if (insn->deferred_operand_types)
            bind_stat("D.operand_types");
        if (insn->deferred_pointer_difference)
            bind_stat("D.pointer_difference");
        if (insn->deferred_incdec_type)
            bind_stat("D.incdec_type");
        if (insn->deferred_conversion_type != 0)
            bind_stat("D.conversion_type");
        if ((insn->memory_flags & 8) == 0)
            continue;
        if (insn->opcode == MIR_VLA_SIZE)
            bind_stat("D.sizeof");
        else if (insn->opcode == MIR_MEMBER_ADDRESS)
            bind_stat("D.member_address");
    }
}

#define BIND_PHASE_BEGIN() \
    (bind_phase_digest = bind_stats_enabled() ? mir_bind_digest() : 0)
#define BIND_PHASE_END(key)                                          \
    do {                                                             \
        if (bind_stats_enabled() && mir_bind_digest() != bind_phase_digest) \
            bind_stat(key);                                          \
    } while (0)

static void mir_count_alias_rewrite(int census, const struct MirInsn *insn,
                                    const char *field)
{
    char site[48];
    char head[24];

    snprintf(head, sizeof(head), "M1.%s", "rewrite_site");
    snprintf(site, sizeof(site), "%s.%s", mir_opcode_name(insn->opcode), field);
    bind_stat_join(head, mir_alias_kind_names[census & MIR_ALIAS_KIND_MASK], site);
    if (((census & MIR_ALIAS_KIND_MASK) == MIR_ALIAS_KIND_STRUCT ||
         (census & MIR_ALIAS_KIND_MASK) == MIR_ALIAS_KIND_STATIC) &&
        ((census >> MIR_ALIAS_SUB_SHIFT) & MIR_ALIAS_SUB_MASK) != 0) {
        char kind[28];

        snprintf(kind, sizeof(kind), "%s.%s",
                 mir_alias_kind_names[census & MIR_ALIAS_KIND_MASK],
                 mir_alias_sub_names[(census >> MIR_ALIAS_SUB_SHIFT) &
                                     MIR_ALIAS_SUB_MASK]);
        bind_stat_join(head, kind, site);
    }
}

/* A member access is named after the member, and a goto after its label, which
 * a block local of the same spelling does not hide. */
static int mir_names_an_object(const struct MirInsn *insn)
{
    return insn->opcode != MIR_MEMBER_ADDRESS &&
           insn->opcode != MIR_LOAD_INDIRECT &&
           insn->opcode != MIR_STORE_INDIRECT &&
           insn->opcode != MIR_VLA_RESTORE;
}

/* M1: rewrites the source spellings of block locals declared under an alias
 * (source name -> internal name) inside the alias's recorded range. Works on
 * `insns` so the audit-only shadow check can run it on a scratch copy;
 * `count` (the real run only) feeds the DCC_BIND_STATS census. */
static void mir_rewrite_aliases(struct MirInsn *insns, int count)
{
    int i;

    for (i = mir.alias_count - 1; i >= 0; --i) {
        const char *internal_name = mir.alias_internal_names[i];
        int internal_object = mir_find_replayed_object(internal_name);
        int declaration = mir.alias_declaration_indices[i];
        int first = 0;
        int last = mir.count;
        int scope_label = -1;
        int instruction;
        if (declaration != -1) {
            if (declaration < 0 || declaration >= mir.declaration_count)
                continue;
            first = mir.declaration_placeholders[declaration];
            last = mir.declaration_scope_ends[declaration];
            scope_label = mir.declaration_scope_labels[declaration];
            if (first < 0 || first >= mir.count)
                continue;
            /* `a = w, w = 5`: the initializers before the declarator still
             * name the outer object. */
            first += mir.alias_starts[i];
            if (scope_label >= 0) {
                int scope_end = mir_find_label(scope_label);
                if (scope_end < first)
                    continue;
                last = scope_end;
            } else if (strstr(mir.alias_internal_names[i], "#b") == NULL &&
                       strstr(mir.alias_internal_names[i], "#__sl") == NULL) {
                if (last < first || last > mir.count)
                    continue;
                /* A for-init alias ends at its loop-exit branch.  General
                 * block and static-local aliases span conditional branches
                 * within the block. */
                for (instruction = first; instruction < last; ++instruction)
                    if (mir.insns[instruction].opcode == MIR_BRANCH_FALSE) {
                        int target =
                            mir_find_label(mir.insns[instruction].label);
                        if (target > instruction) {
                            if (bind_stats_enabled()) {
                                int cut;

                                for (cut = target; cut < last; ++cut)
                                    if (insns[cut].opcode == MIR_OBJECT_MERGE &&
                                        strcmp(insns[cut].name,
                                               mir.alias_source_names[i]) == 0)
                                        bind_stat(count ? "OM.range_cut"
                                                        : "OM.range_cut_shadow");
                            }
                            if (bind_stats_enabled() &&
                                mir_alias_range_cut_kind(mir.alias_census[i])) {
                                int cut;

                                /* The real run sees only what the identity
                                 * pass left under the spelling; the audit
                                 * shadow still sees every stamped insn. */
                                for (cut = target; cut < last; ++cut)
                                    if (strcmp(insns[cut].name,
                                               mir.alias_source_names[i]) == 0 ||
                                        strcmp(insns[cut].base_name,
                                               mir.alias_source_names[i]) == 0)
                                        bind_stat_join(
                                            count ? "M1.rewrite_note.range_cut"
                                                  : "M1.rewrite_note.range_cut_shadow",
                                            mir_alias_kind_names[
                                                mir.alias_census[i] &
                                                MIR_ALIAS_KIND_MASK], NULL);
                            }
                            last = target;
                            break;
                        }
                    }
            } else if (last < first || last > mir.count)
                continue;
        }
        for (instruction = first; instruction < last; ++instruction) {
            struct MirInsn *insn = &insns[instruction];
            int hit = 0;

            if (strcmp(insn->name, mir.alias_source_names[i]) == 0 &&
                mir_names_an_object(insn)) {
                if (count && bind_stats_enabled())
                    mir_count_alias_rewrite(mir.alias_census[i], insn, "name");
                if (count && bind_stats_enabled() &&
                    insn->opcode == MIR_VLA_SIZE &&
                    mir_symname_size_noted(insn->dst))
                    bind_stat_join("M1.rewrite_note.vlasize_symname",
                                   mir_alias_kind_names[
                                       mir.alias_census[i] &
                                       MIR_ALIAS_KIND_MASK], NULL);
                mir_copy_name(insn->name, mir.alias_internal_names[i]);
                insn->object = internal_object;
                hit = 1;
            }
            if (strcmp(insn->base_name, mir.alias_source_names[i]) == 0) {
                if (count && bind_stats_enabled())
                    mir_count_alias_rewrite(mir.alias_census[i], insn, "base_name");
                mir_copy_name(insn->base_name, mir.alias_internal_names[i]);
                hit = 1;
            }
            if (hit && count && bind_stats_enabled())
                mir_alias_census_count("rewrite", mir.alias_census[i]);
        }
    }
}

void mir_publish_decl(int id, const char *source_name, const char *internal_name,
                      int for_init, int kind, int is_static)
{
    struct MirDeclId *slot;
    int last;

    if (!mir.active)
        return;
    if (id < 1)
        fatal("internal error: declaration binding: publish of declaration id 0");
    if (id > mir_decl_id_capacity) {
        int capacity = mir_decl_id_capacity > 0 ? mir_decl_id_capacity : 64;
        struct MirDeclId *grown;

        while (capacity < id)
            capacity *= 2;
        grown = (struct MirDeclId *)realloc(
            (void *)mir_decl_ids, (size_t)capacity * sizeof(*grown));
        if (grown == NULL)
            fatal("out of memory publishing declaration ids");
        memset(&grown[mir_decl_id_capacity], 0,
               (size_t)(capacity - mir_decl_id_capacity) * sizeof(*grown));
        mir_decl_ids = grown;
        mir_decl_id_capacity = capacity;
    }
    slot = &mir_decl_ids[id - 1];
    if (slot->published)
        fatal("internal error: declaration binding: declaration id published to MIR twice");
    mir_copy_name(slot->source, source_name);
    mir_copy_name(slot->internal, internal_name);
    slot->published = 1;
    slot->for_init = for_init;
    slot->kind = kind;
    if (mir_id_kind_key(kind, 0) != NULL)
        bind_stat(mir_id_kind_key(kind, 0));
    if (is_static) {
        /* A static installs, publishes, parses its initializer and only then
         * notes its alias: the note links this slot (mir_note_declared_alias). */
        bind_stat("S2e7.static_published");
        slot->is_static = 1;
        slot->aliased = 0;
        slot->await_alias = 1;
        mir_decl_id_last_static = id;
        return;
    }
    /* The install noted its alias just before it was published. */
    last = mir.alias_count - 1;
    slot->aliased = mir.alias_count > mir_decl_id_alias_mark &&
                    strcmp(mir.alias_source_names[last], slot->source) == 0 &&
                    strcmp(mir.alias_internal_names[last], slot->internal) == 0;
    mir_decl_id_alias_mark = mir.alias_count;
}

/* The id of a `#d<digits>` placeholder, else 0. */
static int mir_decl_id_of(const char *name)
{
    int id = 0;
    const char *digit;

    if (name[0] != '#' || name[1] != 'd' || name[2] == 0)
        return 0;
    for (digit = name + 2; *digit != 0; ++digit) {
        if (*digit < '0' || *digit > '9' || id > 100000000)
            return 0;
        id = id * 10 + (*digit - '0');
    }
    return id;
}

/* Replaces the placeholder in `field` by what the declaration's own install
 * published: its internal name when the install noted an alias, else its
 * source spelling, which is what the lowering carried before. Returns the
 * declaration, or NULL when `field` is no placeholder. */
static const struct MirDeclId *mir_resolve_decl_id_field(char *field)
{
    int id = mir_decl_id_of(field);
    const struct MirDeclId *slot;

    if (id == 0)
        return NULL;
    if (id > mir_decl_id_capacity || !mir_decl_ids[id - 1].published) {
        bind_stat("S2c2.id_unpublished_live");
        fatal("internal error: declaration binding: a live instruction names an unpublished declaration id");
    }
    slot = &mir_decl_ids[id - 1];
    if (slot->is_static && !slot->aliased)
        fatal("internal error: declaration binding: a stamped static was never linked to its alias");
    mir_copy_name(field, slot->aliased ? slot->internal : slot->source);
    return slot;
}

/* Identity pass: the placeholder names the lowering emitted for nested-block
 * locals are replaced by what each declaration's own install published,
 * before the name-keyed M1 pass runs for everything else. */
static void mir_resolve_decl_ids(void)
{
    int i;

    if (bind_stats_enabled())
        for (i = 0; i < mir_decl_id_capacity; ++i)
            if (mir_decl_ids[i].published && mir_decl_ids[i].await_alias)
                bind_stat("S2e7.static_unlinked");
    for (i = 0; i < mir.count; ++i) {
        struct MirInsn *insn = &mir.insns[i];
        const struct MirDeclId *slot;
        const struct MirDeclId *base_slot;
        int named = 0;
        int for_init;

        /* A NOP keeps the name of the instruction it replaced, and the
         * reports and fingerprints read it, so it resolves like the rest. */
        slot = mir_resolve_decl_id_field(insn->name);
        if (slot != NULL) {
            named = 1;
            if (slot->aliased)
                insn->object = mir_find_replayed_object(slot->internal);
            if (insn->opcode == MIR_OBJECT_MERGE && bind_stats_enabled()) {
                char key[40];

                bind_stat("OM.id_stamped");
                if (slot->aliased)
                    bind_stat("OM.id_rewrite");
                snprintf(key, sizeof(key), "%s.%s",
                         om_kind_name(slot->kind, slot->for_init),
                         !slot->aliased ? "U" : insn->object >= 0 ? "A" : "B");
                bind_stat_join("OM.id_stamped", key, NULL);
            }
        }
        base_slot = mir_resolve_decl_id_field(insn->base_name);
        if (base_slot != NULL)
            named = 1;
        for_init = (slot != NULL && slot->for_init) ||
                   (base_slot != NULL && base_slot->for_init);
        if (named) {
            bind_stat("S2c2.id_insns");
            if (for_init)
                bind_stat("S2e1.id_insns_for_init");
            if (slot != NULL && insn->opcode == MIR_VLA_SIZE)
                bind_stat("S2e2.id_sizeof");
            if (base_slot != NULL && insn->opcode == MIR_MEMBER_ADDRESS)
                bind_stat("S2e2.id_member_base");
            if (slot != NULL && (insn->opcode == MIR_CALL ||
                                 insn->opcode == MIR_CALL_AGGREGATE))
                bind_stat("S2e2.id_callee");
            if (mir_id_kind_key(slot != NULL ? slot->kind : 0, 1) != NULL)
                bind_stat(mir_id_kind_key(slot->kind, 1));
            else if (base_slot != NULL &&
                     mir_id_kind_key(base_slot->kind, 1) != NULL)
                bind_stat(mir_id_kind_key(base_slot->kind, 1));
        }
    }
}

/* Audit-only shadow of the identity pass: the legacy name-keyed M1 applied to
 * a scratch copy that carries the source spelling instead of each
 * placeholder, compared after the real passes ran. Removable as one block. */
struct MirDeclIdShadow {
    struct MirInsn *insns;
    char *flagged;
};

static void mir_decl_id_shadow_begin(struct MirDeclIdShadow *shadow)
{
    int i;

    shadow->insns = NULL;
    shadow->flagged = NULL;
    if (!ast_bind_audit_enabled() || mir.count <= 0)
        return;
    shadow->insns = (struct MirInsn *)malloc((size_t)mir.count * sizeof(*shadow->insns));
    shadow->flagged = (char *)calloc((size_t)mir.count, 1);
    if (shadow->insns == NULL || shadow->flagged == NULL)
        fatal("out of memory in the declaration binding shadow check");
    memcpy(shadow->insns, mir.insns, (size_t)mir.count * sizeof(*shadow->insns));
    for (i = 0; i < mir.count; ++i) {
        struct MirInsn *insn = &shadow->insns[i];
        int id;

        id = mir_decl_id_of(insn->name);
        if (id > 0 && id <= mir_decl_id_capacity && mir_decl_ids[id - 1].published) {
            mir_copy_name(insn->name, mir_decl_ids[id - 1].source);
            shadow->flagged[i] = 1;
        }
        id = mir_decl_id_of(insn->base_name);
        if (id > 0 && id <= mir_decl_id_capacity && mir_decl_ids[id - 1].published) {
            mir_copy_name(insn->base_name, mir_decl_ids[id - 1].source);
            shadow->flagged[i] = 1;
        }
    }
    mir_rewrite_aliases(shadow->insns, 0);
}

static void mir_decl_id_shadow_end(struct MirDeclIdShadow *shadow)
{
    int i;

    if (shadow->insns == NULL)
        return;
    for (i = 0; i < mir.count; ++i) {
        const struct MirInsn *legacy = &shadow->insns[i];
        const struct MirInsn *now = &mir.insns[i];

        if (!shadow->flagged[i])
            continue;
        if (strcmp(legacy->name, now->name) != 0 ||
            strcmp(legacy->base_name, now->base_name) != 0 ||
            legacy->object != now->object) {
            char msg[512];

            snprintf(msg, sizeof(msg),
                     "internal error: declaration binding: identity pass and M1 differ at "
                     "instruction %d: id '%s'/'%s' object %d, M1 '%s'/'%s' object %d",
                     i, now->name, now->base_name, now->object,
                     legacy->name, legacy->base_name, legacy->object);
            fatal(msg);
        }
        bind_stat("S2c2.id_m1_agree");
    }
    free(shadow->insns);
    free(shadow->flagged);
    shadow->insns = NULL;
    shadow->flagged = NULL;
}

void mir_resolve_deferred_metadata(void)
{

    int i;
    int retry_resolved = 0;
    /* Same self-interleaved read/mutate hazard as
     * mir_value_number_global_field_loads (see its comment), found via
     * DCC_MIR_CACHE_VERIFY=1 on tests/tpromo.c: a mir_value_use_count
     * mismatch inside this function, called from mir_end_function before
     * *this* function's own mir_verify_and_dump - which looked safe in
     * isolation, but mir_use_cache_scope_active is a whole-process flag
     * that a PRIOR function's mir_verify_and_dump call already left set, so
     * by the second MIR function compiled it's already active here too.
     * Being "called before verify_and_dump" was never actually sufficient
     * on its own; only "does not itself mutate while reading" is. */
    int mir_use_cache_saved_scope = mir_use_cache_scope_active;
    unsigned long bind_phase_digest = 0;
    struct MirDeclIdShadow shadow;
    mir_use_cache_scope_active = 0;

    mir_bind_census_deferrals();
    BIND_PHASE_BEGIN();
    mir_decl_id_shadow_begin(&shadow);
    mir_resolve_decl_ids();
    mir_rewrite_aliases(mir.insns, 1);
    mir_decl_id_shadow_end(&shadow);
    BIND_PHASE_END("M1.alias_rewrite");

    BIND_PHASE_BEGIN();
    for (i = 0; i < mir.count; ++i)
        if (mir.insns[i].opcode == MIR_OBJECT_MERGE &&
            mir.insns[i].object < 0)
            mir.insns[i].opcode = MIR_LOAD;
    BIND_PHASE_END("M2.merge_to_load");

    for (i = 0; i < mir.count; ++i) {
        struct MirInsn *insn = &mir.insns[i];
        int named_type;
        int bind_old_opcode;
        int bind_old_type;
        int bind_old_size;
        if (insn->name[0] == 0)
            continue;
        /* #itmpN inline-call-argument slots (dcc_ast_capture.c's
         * prepare_inline_arg_temps) are a fixed pool of 16 names reused,
         * with a fresh type stamped per call, across every unrelated
         * static-inline call site in the function - unlike a real C99
         * declaration, the same name legitimately holds different types
         * across these disjoint, non-overlapping lifetimes, and each
         * instruction below already recorded the correct type for its own
         * call site when it was built. mir_named_type() has no notion of
         * "which call site" and would return whichever type the *last*
         * call site to reuse this slot happened to stamp, silently
         * retyping every earlier call's already-correct load/param/merge
         * to match it - found via tests/a1.c's get_word_pagewrap(), where
         * a later call site reusing the same #itmp slot with a narrower
         * (uint8_t) parameter retroactively truncated an earlier, still-
         * live-in-this-loop uint16_t argument load to a byte. */
        if (mir_declared_type_is_unstable(insn->name)) {
            /* A block local whose name a support probe declared with
             * another block's type (mir_find_object) still has the right
             * object. */
            if (strstr(insn->name, "#b") == NULL)
                continue;
            if (insn->object >= 0 && insn->object < mir.object_count)
                named_type = mir.objects[insn->object].type;
            /* An uninitialized shadowed scalar may have no object. Its
             * replayed declaration still determines the store width. */
            else if (!mir_declared_location(insn->name, &named_type, NULL, NULL) ||
                     type_is_struct_object(named_type))
                continue;
        } else
            named_type = mir_named_type(insn->name);
        if (named_type == 0)
            continue;
        bind_old_opcode = insn->opcode;
        bind_old_type = insn->type;
        bind_old_size = insn->memory_size;
        /* A C99 for-init alias can retarget a merge emitted while the
         * shadowed outer object's type was visible. */
        if (insn->opcode == MIR_LOAD &&
            mir_declared_is_array_object(insn->name)) {
            insn->opcode = MIR_ADDRESS;
            insn->type = type_add_ptr(named_type);
        } else if (insn->opcode == MIR_LOAD &&
                   mir_declared_is_vla_object(insn->name)) {
            /* A VLA identifier loads its saved base pointer, not an
             * element. Keep the pointer type assigned during lowering. */
            insn->type = type_add_ptr(named_type);
        } else if (insn->opcode == MIR_LOAD ||
                   insn->opcode == MIR_PARAM ||
                   insn->opcode == MIR_OBJECT_MERGE)
            insn->type = named_type;
        else if (insn->opcode == MIR_ADDRESS)
            insn->type = type_add_ptr(named_type);
        else if (insn->opcode == MIR_UNARY &&
                 (insn->memory_flags & 512) != 0) {
            insn->type = named_type;
            /* Replay the widening contract now that a block assignment's
             * destination type is known. */
            mir_type_untyped_widened_value(insn->src1, named_type);
        }
        else if (insn->opcode == MIR_STORE && insn->immediate == 0 &&
                 !type_is_struct_object(named_type) &&
                 (strncmp(insn->name, "#clit", 5) != 0 ||
                  mir_clit_store_may_narrow(insn, named_type))) {
            insn->type = named_type;
            insn->memory_size = type_size(named_type);
        }
        /* A store's memory size is filled in at lowering's end; only a type
         * or opcode change is a repair. */
        if (insn->opcode != bind_old_opcode || insn->type != bind_old_type ||
            (bind_old_opcode != MIR_STORE &&
             insn->memory_size != bind_old_size))
            bind_stat(bind_old_type == 0 ? "M2.retype_untyped" :
                      bind_old_opcode == MIR_STORE ? "M2.retype_store" :
                      bind_old_opcode == MIR_UNARY ? "M2.retype_unary" :
                      bind_old_opcode == MIR_ADDRESS ? "M2.retype_address" :
                      "M2.retype_load");
    }

    /* Identifier nodes captured after a deferred block declaration can begin
     * with the parser's default int type.  Once named loads have been repaired
     * above, propagate that stable type through ordinary unary expressions and
     * conditional phis before repairing their consumers. */
    BIND_PHASE_BEGIN();
    mir_repair_scoped_types(0);
    BIND_PHASE_END("M6.scoped_types");

    BIND_PHASE_BEGIN();
    for (i = 0; i < mir.count; ++i) {
        struct MirInsn *call = &mir.insns[i];
        struct MirInsn *load;
        char callee_name[64];
        int declaration;
        int callee_value;
        int callee_type;
        if (call->opcode != MIR_CALL || call->name[0] == 0 ||
            strcmp(call->name, "<indirect>") == 0 ||
            !mir_declared_is_function_pointer(call->name))
            continue;
        mir_copy_name(callee_name, call->name);
        declaration = mir_declared_index(callee_name);
        if (!mir_deferred_function_pointer_call_is_well_ordered(
                i, declaration))
            continue;
        callee_type = mir_named_type(callee_name);
        callee_value = mir_new_value();
        load = mir_insert_instruction_before(i, MIR_LOAD);
        if (load == NULL)
            fatal("cannot insert deferred function-pointer load");
        load->dst = callee_value;
        load->type = callee_type;
        load->object = mir_find_replayed_object(callee_name);
        mir_copy_name(load->name, callee_name);
        call = &mir.insns[i + 1];
        call->src1 = callee_value;
        call->type = declaration >= 0 && mir.declared_funcptr_return_types[declaration] != 0
            ? mir.declared_funcptr_return_types[declaration] : type_decay_ptr(callee_type);
        mir_copy_name(call->name, "<indirect>");
        if (declaration >= 0 && mir.declared_has_proto[declaration]) {
            int argument;
            int call_id = call->secondary_offset;
            for (argument = 0; argument < mir.count; ++argument)
                if (mir.insns[argument].opcode == MIR_ARG &&
                    mir.insns[argument].secondary_offset == call_id &&
                    mir.insns[argument].immediate >= 0 &&
                    mir.insns[argument].immediate < MAX_PROTO_PARAMS &&
                    mir.insns[argument].immediate <
                        mir.declared_proto_nargs[declaration]) {
                    int argument_type =
                        mir.declared_proto_types[declaration]
                                                [mir.insns[argument].immediate];
                    int source_value = mir.insns[argument].src1;
                    const struct MirInsn *source =
                        mir_definition(source_value);

                    if (!type_is_struct_object(argument_type) &&
                        source != NULL && source->type != 0 &&
                        source->type != argument_type) {
                        int converted_value = mir_new_value();
                        struct MirInsn *conversion =
                            mir_insert_instruction_before(argument, MIR_UNARY);

                        conversion->dst = converted_value;
                        conversion->src1 = source_value;
                        conversion->type = argument_type;
                        conversion->immediate = 0;
                        ++argument;
                        ++i;
                        mir.insns[argument].src1 = converted_value;
                    }
                    mir.insns[argument].type = argument_type;
                }
        }
        ++i;
    }
    BIND_PHASE_END("MX.funcptr_call");

    BIND_PHASE_BEGIN();
    for (i = 0; i < mir.count; ++i) {
        struct MirInsn *insn = &mir.insns[i];
        struct MirInsn *left;
        struct MirInsn *right;
        int comparison;
        int is_shift;
        int right_type;
        if (insn->opcode != MIR_BINARY || insn->src1 < 0 || insn->src2 < 0)
            continue;
        comparison = insn->immediate == TOK_EQ || insn->immediate == TOK_NE ||
                     insn->immediate == '<' || insn->immediate == '>' ||
                     insn->immediate == TOK_LE || insn->immediate == TOK_GE;
        is_shift = insn->immediate == TOK_SHL || insn->immediate == TOK_SHR;
        left = mir_mutable_definition(insn->src1);
        right = mir_mutable_definition(insn->src2);
        /* An address plus a long offset uses the offset's low word. */
        if ((insn->immediate == '+' || insn->immediate == '-') &&
            type_ptr_depth(insn->type) > 0 && left != NULL && right != NULL &&
            type_ptr_depth(left->type) > 0 && type_is_long(right->type))
            continue;
        /* A block-local offset can acquire its long type during replay.
         * Preserve the address-width multiply before any binary widening. */
        if (insn->pointer_offset_scale && left != NULL && type_is_long(left->type)) {
            int source = insn->src1;
            int narrowed = mir_new_value();
            struct MirInsn *conversion = mir_insert_instruction_before(i++, MIR_UNARY);

            conversion->src1 = source;
            conversion->dst = narrowed;
            conversion->type = TYPE_INT;
            conversion->immediate = 0;
            mir.insns[i].src1 = narrowed;
            continue;
        }
        /* Deferred block pointers initially look like signed ints. Repair
         * their comparison before emission so addresses above 0x7fff sort
         * after lower addresses. Preserve parsed float comparisons until
         * lvalue repair below. */
        if (comparison && insn->immediate != TOK_EQ && insn->immediate != TOK_NE &&
            left != NULL && right != NULL &&
            insn->deferred_operand_types &&
            type_ptr_depth(insn->secondary_offset) == 0 &&
            (type_ptr_depth(left->type) > 0 || type_ptr_depth(right->type) > 0))
            insn->secondary_offset = type_ptr_depth(left->type) > 0
                ? left->type : right->type;
        else if (comparison && left != NULL && right != NULL &&
            !type_is_float(insn->secondary_offset) &&
            type_ptr_depth(left->type) == 0 &&
            type_ptr_depth(right->type) == 0 &&
            !type_is_float(left->type) && !type_is_float(right->type))
            insn->secondary_offset = common_arith_type(
                insn->deferred_operand_types
                    ? mir_repaired_wide_operand_type(left) : left->type,
                insn->deferred_operand_types
                    ? mir_repaired_wide_operand_type(right) : right->type);
        /* Indirect updates can still have a provisional int type here.
         * Keep parsed float division until lvalue repair types its operands. */
        if (left != NULL && right != NULL &&
            (insn->immediate == '/' || insn->immediate == '%') &&
            left->type != 0 && right->type != 0 &&
            (!type_is_float(insn->secondary_offset) ||
             type_is_float(left->type) || type_is_float(right->type)) &&
            type_ptr_depth(left->type) == 0 &&
            type_ptr_depth(right->type) == 0) {
            int left_type = insn->deferred_operand_types
                ? mir_repaired_wide_operand_type(left) : left->type;

            insn->type = common_arith_type(left_type, right->type);
            insn->secondary_offset = insn->type;
        }
        if (left != NULL && right != NULL &&
            type_size(left->type) > type_size(insn->secondary_offset) &&
            !(insn->deferred_operand_types &&
              type_size(mir_repaired_wide_operand_type(left)) <=
                  type_size(insn->secondary_offset))) {
            insn->secondary_offset = left->type;
            if (!comparison)
                insn->type = left->type;
        }
        /* A shift has the type of its promoted left operand, never the
         * count's. Lowering narrows a long count to int, so a count typed only
         * after lowering (a nested-block local, a comma count) must give the
         * same result. A deferred-type shift's count was narrowed after repair
         * above. */
        right_type = right != NULL ? right->type : 0;
        if (right != NULL && is_shift && type_size(right_type) > 2 &&
            type_ptr_depth(right_type) == 0 && !type_is_float(right_type))
            right_type = TYPE_INT;
        if (right != NULL &&
            !(insn->deferred_operand_types && is_shift) &&
            type_size(right_type) > type_size(insn->secondary_offset) &&
            !(insn->deferred_operand_types &&
              type_size(mir_repaired_wide_operand_type(right)) <=
                  type_size(insn->secondary_offset))) {
            insn->secondary_offset = right_type;
            if (!comparison)
                insn->type = right_type;
        }
        /*
         * Full debug restores a named load's declared type after AST
         * coercion may have stamped the wider computation type on it.
         * Recreate the conversion the binary would otherwise assume.
         */
        if (opt_debug && comparison &&
            type_size(insn->secondary_offset) == 4) {
            if (left != NULL && left->opcode != MIR_CONST &&
                type_ptr_depth(left->type) == 0 &&
                !type_is_float(left->type) &&
                type_size(left->type) > 0 &&
                type_size(left->type) < 4) {
                int source_value = insn->src1;
                int target_type = insn->secondary_offset;
                int converted_value = mir_new_value();
                struct MirInsn *conversion =
                    mir_insert_instruction_before(i, MIR_UNARY);

                conversion->dst = converted_value;
                conversion->src1 = source_value;
                conversion->type = target_type;
                conversion->immediate = 0;
                ++i;
                insn = &mir.insns[i];
                insn->src1 = converted_value;
            }
            right = mir_mutable_definition(insn->src2);
            if (right != NULL && right->opcode != MIR_CONST &&
                type_ptr_depth(right->type) == 0 &&
                !type_is_float(right->type) &&
                type_size(right->type) > 0 &&
                type_size(right->type) < 4) {
                int source_value = insn->src2;
                int target_type = insn->secondary_offset;
                int converted_value = mir_new_value();
                struct MirInsn *conversion =
                    mir_insert_instruction_before(i, MIR_UNARY);

                conversion->dst = converted_value;
                conversion->src1 = source_value;
                conversion->type = target_type;
                conversion->immediate = 0;
                ++i;
                insn = &mir.insns[i];
                insn->src2 = converted_value;
            }
            left = mir_mutable_definition(insn->src1);
            right = mir_mutable_definition(insn->src2);
        }
        if (!type_is_float(insn->secondary_offset)) {
            if (left != NULL && left->opcode == MIR_CONST &&
                type_size(left->type) < type_size(insn->secondary_offset))
                left->type = insn->secondary_offset;
            if (right != NULL && right->opcode == MIR_CONST &&
                type_size(right->type) < type_size(insn->secondary_offset))
                right->type = insn->secondary_offset;
        }
    }
    BIND_PHASE_END("M6.binary_types");

    BIND_PHASE_BEGIN();
    mir_refresh_unprototyped_argument_types(0);
    BIND_PHASE_END("M6.refresh_args");

    BIND_PHASE_BEGIN();
    for (i = 0; i < mir.count; ++i)
        if ((mir.insns[i].opcode == MIR_CALL ||
             mir.insns[i].opcode == MIR_CALL_AGGREGATE) &&
            strcmp(mir.insns[i].name, "<indirect>") != 0) {
            struct Sym *callee = find_global(mir.insns[i].name);
            int call_id = mir.insns[i].secondary_offset;
            int argument;
            if (callee == NULL || callee->storage != SC_FUNC ||
                mir.insns[i].src1 >= 0 || mir.insns[i].src2 >= 0 ||
                !mir_deferred_call_arguments_are_well_ordered(
                    i, callee->has_proto, callee->proto_nargs,
                    callee->proto_variadic))
                continue;
            for (argument = 0; argument < mir.count; ++argument)
                if (mir.insns[argument].opcode == MIR_ARG &&
                    mir.insns[argument].secondary_offset ==
                        call_id &&
                    mir.insns[argument].immediate >= 0 &&
                    mir.insns[argument].immediate < callee->proto_nargs) {
                    int argument_type = callee->proto_types[
                        mir.insns[argument].immediate];
                    int source_value = mir.insns[argument].src1;
                    const struct MirInsn *source =
                        mir_definition(source_value);

                    /*
                     * As above, full debug can reveal the declared source
                     * type after lowering folded the prototype conversion
                     * into the named load.
                     */
                    if (opt_debug &&
                        !type_is_struct_object(argument_type) &&
                        source != NULL && source->type != 0 &&
                        source->type != argument_type) {
                        int converted_value = mir_new_value();
                        struct MirInsn *conversion =
                            mir_insert_instruction_before(argument, MIR_UNARY);

                        conversion->dst = converted_value;
                        conversion->src1 = source_value;
                        conversion->type = argument_type;
                        conversion->immediate = 0;
                        ++argument;
                        ++i;
                        mir.insns[argument].src1 = converted_value;
                    }
                    mir.insns[argument].type = argument_type;
                }
        }
    BIND_PHASE_END("MX.call_arg_types");

    BIND_PHASE_BEGIN();
    for (i = 0; i < mir.count; ++i)
        if (mir.insns[i].opcode == MIR_LOAD &&
            type_is_struct_object(mir.insns[i].type)) {
            mir.insns[i].opcode = MIR_ADDRESS;
            mir.insns[i].type = type_add_ptr(mir.insns[i].type);
        }
    BIND_PHASE_END("M2.struct_load_addr");

    BIND_PHASE_BEGIN();
    for (i = 0; i < mir.count; ++i)
        if (mir.insns[i].opcode == MIR_LOAD &&
            mir.insns[i].name[0] != 0) {
            int constant_type;
            unsigned long constant_value;
            if (mir_declared_constant(mir.insns[i].name, &constant_type,
                                      &constant_value)) {
                mir.insns[i].opcode = type_is_float(constant_type)
                    ? MIR_FLOAT_CONST : MIR_CONST;
                mir.insns[i].type = constant_type;
                mir.insns[i].immediate = (long)constant_value;
                mir.insns[i].object = -1;
            }
        }
    BIND_PHASE_END("M2.declared_constant");

    BIND_PHASE_BEGIN();
    for (i = 0; i < mir.count; ++i)
        if (mir.insns[i].opcode == MIR_STORE && mir.insns[i].src1 >= 0) {
            int target_type;
            int target_storage;
            int target_offset;
            struct MirInsn *conversion =
                mir_mutable_definition(mir.insns[i].src1);
            struct MirInsn *call = conversion;
            struct Sym *callee;
            if (conversion != NULL && conversion->opcode == MIR_UNARY &&
                conversion->immediate == 0 &&
                (conversion->memory_flags & 512) != 0)
                call = mir_mutable_definition(conversion->src1);
            if (!mir_scalar_memory_location(&mir.insns[i], &target_type,
                                            &target_storage, &target_offset) ||
                !type_is_struct_object(target_type) || call == NULL ||
                call->opcode != MIR_CALL)
                continue;
            callee = find_global(call->name);
            if (callee == NULL || !type_is_struct_object(callee->type) ||
                (target_storage != SC_LOCAL && target_storage != SC_PARAM &&
                 target_storage != SC_GLOBAL && target_storage != SC_EXTERN))
                continue;
            call->opcode = MIR_CALL_AGGREGATE;
            call->type = type_add_ptr(target_type);
            call->immediate = (target_storage == SC_GLOBAL ||
                               target_storage == SC_EXTERN)
                ? MIR_AGGREGATE_GLOBAL_DEST_OFFSET : target_offset;
            call->memory_size = type_size(target_type);
            mir_copy_name(call->base_name, mir.insns[i].name);
            mir.insns[i].opcode = MIR_NOP;
            mir.insns[i].src1 = -1;
            if (conversion != call) {
                conversion->opcode = MIR_NOP;
                conversion->dst = -1;
                conversion->src1 = -1;
            }
        }
    BIND_PHASE_END("MX.struct_call_store");

    BIND_PHASE_BEGIN();
    for (i = 0; i < mir.count; ++i) {
        struct MirInsn *insn = &mir.insns[i];
        int object;
        if ((insn->opcode != MIR_LOAD && insn->opcode != MIR_STORE &&
               insn->opcode != MIR_ADDRESS) ||
            insn->object >= 0 || insn->name[0] == 0)
            continue;
        object = mir_find_replayed_object(insn->name);
        if (object >= 0) {
            insn->object = object;
            if (insn->type == 0)
                insn->type = insn->opcode == MIR_ADDRESS
                    ? type_add_ptr(mir.objects[object].type)
                    : mir.objects[object].type;
        }
    }
    BIND_PHASE_END("M1.object_rebind");

    BIND_PHASE_BEGIN();
    for (i = 0; i < mir.count; ++i)
        if (mir.insns[i].opcode == MIR_VLA_SIZE &&
            (mir.insns[i].memory_flags & 8) != 0) {
            int offset = 0;
            int prior;
            int resolved = mir_deferred_sizeof_value(&mir.insns[i]);
            if (mir.insns[i].bit_width > 0) {
                int subobject_size =
                    mir_declared_is_array_object(mir.insns[i].name)
                    ? mir_declared_subobject_size(
                          mir.insns[i].name, mir.insns[i].bit_width)
                    : 0;
                mir.insns[i].opcode = MIR_CONST;
                mir.insns[i].immediate = subobject_size > 0
                    ? subobject_size
                    : resolved > 0 ? resolved
                    : mir.insns[i].secondary_offset;
                mir.insns[i].secondary_offset = 0;
                mir.insns[i].bit_width = 0;
                mir.insns[i].bit_shift = 0;
                mir.insns[i].memory_flags &= ~8;
                continue;
            }
            for (prior = i - 1; prior >= 0; --prior)
                if (mir.insns[prior].opcode == MIR_VLA_ALLOC &&
                    strcmp(mir.insns[prior].name, mir.insns[i].name) == 0) {
                    offset = mir.insns[prior].secondary_offset;
                    break;
                }
            if (offset == 0)
                offset = mir_declared_vla_size_offset(mir.insns[i].name);
            if (offset != 0) {
                mir.insns[i].immediate = offset;
                mir.insns[i].bit_shift = 0;
                mir.insns[i].memory_flags &= ~(8 | 16);
            } else {
                mir.insns[i].opcode = MIR_CONST;
                mir.insns[i].immediate =
                    (mir_declared_is_array_object(mir.insns[i].name) ||
                     ((mir.insns[i].memory_flags & 16) != 0 &&
                      !mir_declared_is_vla_object(mir.insns[i].name))) &&
                    mir_declared_object_size(mir.insns[i].name) > 0
                    ? (mir.insns[i].bit_width > 0
                       ? mir_declared_subobject_size(
                             mir.insns[i].name, mir.insns[i].bit_width)
                       : mir_declared_object_size(mir.insns[i].name))
                    : resolved > 0 ? resolved
                    : mir.insns[i].secondary_offset;
                mir.insns[i].secondary_offset = 0;
                mir.insns[i].bit_width = 0;
                mir.insns[i].bit_shift = 0;
                mir.insns[i].memory_flags &= ~(8 | 16);
            }
        }
    BIND_PHASE_END("M3.deferred_sizeof");

    BIND_PHASE_BEGIN();
    for (i = 0; i < mir.count; ++i) {
        struct MirInsn *insn = &mir.insns[i];
        if (insn->opcode != MIR_MEMBER_ADDRESS ||
            (insn->memory_flags & 8) == 0)
            continue;
        /* Leave an unresolved instruction as-is (still deferred) rather than
         * giving up immediately: a chained pointer-member access needs the
         * indirect-load pointee-type inference below to run first, and gets
         * retried after it (see the second pass a few loops down). */
        (void)mir_try_resolve_deferred_member_address(insn);
    }
    BIND_PHASE_END("M4.member_address");

    BIND_PHASE_BEGIN();
    for (i = 0; i < mir.count; ++i)
        mir_repair_array_subscript(&mir.insns[i]);
    BIND_PHASE_END("M5.array_subscript");

    BIND_PHASE_BEGIN();
    for (i = 0; i < mir.count; ++i) {
        struct MirInsn *insn = &mir.insns[i];
        struct MirInsn *base;
        int declared_type;
        int declared_size;
        int element_size;
        struct Sym *global;
        int old_size;
        if (insn->opcode != MIR_INDEX_ADDRESS || insn->src1 < 0)
            continue;
        base = mir_mutable_definition(insn->src1);
        if (base == NULL || base->opcode != MIR_ADDRESS ||
            base->name[0] == 0)
            continue;
        declared_type = mir_named_type(base->name);
        declared_size = type_size(declared_type);
        element_size = mir_declared_elem_size(base->name);
        global = find_global(base->name);
        if (element_size <= 0 && global != NULL && global->elem_size > 0)
            element_size = global->elem_size;
        if (element_size > 0)
            declared_size = element_size;
        if (declared_size <= 0)
            continue;
        old_size = insn->memory_size;
        insn->type = type_add_ptr(declared_type);
        insn->memory_size = declared_size;
        if (insn->immediate == old_size ||
            (element_size > 0 && insn->immediate < element_size))
            insn->immediate = declared_size;
    }
    BIND_PHASE_END("M5.index_address");

    BIND_PHASE_BEGIN();
    for (i = 0; i < mir.count; ++i)
        if (mir.insns[i].opcode == MIR_INDEX_ADDRESS &&
            mir.insns[i].src1 >= 0) {
            struct MirInsn *base =
                mir_mutable_definition(mir.insns[i].src1);
            if (base != NULL && base->opcode != MIR_MEMBER_ADDRESS &&
                base->opcode != MIR_INDEX_ADDRESS &&
                type_ptr_depth(base->type) > 0) {
                int named_base = (base->opcode == MIR_ADDRESS ||
                                  base->opcode == MIR_LOAD) &&
                                 base->name[0] != 0;
                struct Sym *global = named_base
                    ? find_global(base->name) : NULL;
                int stride = 0;
                if ((mir.insns[i].memory_flags &
                     MIR_MEMORY_FLAG_DEREFERENCED_POINTER_ARRAY) != 0)
                    stride = type_index_elem_size(base->type);
                else if (named_base && base->name[0] != 0 &&
                         !mir_declared_has_dynamic_stride(base->name))
                    stride = mir_declared_elem_size(base->name);
                if (stride <= 0 && global != NULL &&
                    global->dim_count > 0 && global->elem_size > 0)
                    stride = mir.insns[i].immediate;
                if (stride <= 0 &&
                    !(named_base &&
                      mir_declared_has_dynamic_stride(base->name)) &&
                    (mir.insns[i].memory_flags &
                     MIR_MEMORY_FLAG_ROW_STRIDE) == 0)
                    stride = type_index_elem_size(base->type);
                if (stride > 0)
                    mir.insns[i].immediate = stride;
                if (mir.insns[i].deferred_operand_types &&
                    base->opcode == MIR_LOAD &&
                    type_size(type_decay_ptr(base->type)) > 0) {
                    mir.insns[i].type = base->type;
                    mir.insns[i].memory_size =
                        type_size(type_decay_ptr(base->type));
                    mir.insns[i].deferred_operand_types = 0;
                }
            }
        }
    BIND_PHASE_END("M5.index_stride");

    /* A subscript read of a pending block declaration was lowered before
     * its element type was known; take it from the repaired address. */
    BIND_PHASE_BEGIN();
    for (i = 0; i < mir.count; ++i)
        if (mir.insns[i].opcode == MIR_LOAD_INDIRECT &&
            mir.insns[i].deferred_operand_types) {
            const struct MirInsn *address =
                mir_mutable_definition(mir.insns[i].src1);
            if (address != NULL && address->opcode == MIR_INDEX_ADDRESS &&
                type_ptr_depth(address->type) > 0) {
                mir.insns[i].type = type_decay_ptr(address->type);
                mir.insns[i].memory_size = type_size(mir.insns[i].type);
                mir.insns[i].deferred_operand_types = 0;
            }
        }
    BIND_PHASE_END("M5.index_load_type");

    BIND_PHASE_BEGIN();
    mir_repair_pointer_offset_scaling();
    BIND_PHASE_END("M5.pointer_offset_scaling");

    BIND_PHASE_BEGIN();
    mir_apply_resolved_member_metadata();
    BIND_PHASE_END("M4.apply_member_metadata");

    BIND_PHASE_BEGIN();
    mir_infer_indirect_pointee_types();
    BIND_PHASE_END("M4.infer_pointee");
    BIND_PHASE_BEGIN();
    mir_repair_pointer_offset_scaling();
    BIND_PHASE_END("M5.pointer_offset_scaling");
    /* Scaling gives a pointer step through a deferred pointee its pointer
     * type, which the access through the stepped pointer then adopts. */
    BIND_PHASE_BEGIN();
    mir_infer_indirect_pointee_types();
    BIND_PHASE_END("M4.infer_pointee");
    BIND_PHASE_BEGIN();
    mir_refresh_unprototyped_argument_types(1);
    BIND_PHASE_END("M6.refresh_args");
    /* The store-conversion mark is lowering metadata only; downstream
     * matchers require unflagged unaries. */
    for (i = 0; i < mir.count; ++i)
        if (mir.insns[i].opcode == MIR_UNARY)
            mir.insns[i].memory_flags &= ~2048;

    /* Retry any MIR_MEMBER_ADDRESS still left deferred by the pass above: a
     * chained access like `a.p->c` needs `a.p`'s MIR_LOAD_INDIRECT pointee
     * type (just filled in by the loop directly above) to resolve `c`'s
     * struct.  Whatever is still unresolved after this second attempt
     * genuinely has no known base type, so it falls back to MIR_OPAQUE. */
    BIND_PHASE_BEGIN();
    for (i = 0; i < mir.count; ++i) {
        struct MirInsn *insn = &mir.insns[i];
        if (insn->opcode != MIR_MEMBER_ADDRESS ||
            (insn->memory_flags & 8) == 0)
            continue;
        if (mir_try_resolve_deferred_member_address(insn))
            retry_resolved = 1;
        else {
            insn->opcode = MIR_OPAQUE;
            insn->immediate = AST_MEMBER;
            bind_stat("M4.member_opaque");
        }
    }
    BIND_PHASE_END("M4.member_retry");
    /* A member resolved only now gives the accesses through it, and the
     * subscripts of an array member, their types and sizes. */
    if (retry_resolved) {
        BIND_PHASE_BEGIN();
        mir_apply_resolved_member_metadata();
        mir_infer_indirect_pointee_types();
        mir_repair_pointer_offset_scaling();
        mir_refresh_unprototyped_argument_types(1);
        BIND_PHASE_END("M4.retry_metadata");
    }
    /* The operations on a member typed only now were typed for an int. */
    BIND_PHASE_BEGIN();
    mir_repair_scoped_types(1);
    BIND_PHASE_END("M6.scoped_types");
    /* An argument beyond the fixed parameters passes that operation's
     * repaired type, not the int it was lowered with. */
    BIND_PHASE_BEGIN();
    mir_refresh_unprototyped_argument_types(1);
    BIND_PHASE_END("M6.refresh_args");
    BIND_PHASE_BEGIN();
    {
        /* A comparison with a deferred member access was typed for an int
         * member; a 32-bit member widens it. A bool result tests the whole
         * value, so its arithmetic widens as well. */
        for (i = 0; i < mir.count; ++i) {
            struct MirInsn *insn = &mir.insns[i];
            struct MirInsn *left;
            struct MirInsn *right;
            struct MirInsn *left_conversion;
            struct MirInsn *right_conversion;
            int widened;

            if (insn->opcode == MIR_UNARY && insn->immediate == 0 &&
                type_is_bool(insn->type) && insn->src1 >= 0) {
                mir_widen_deferred_arithmetic(
                    mir_mutable_definition(insn->src1));
                continue;
            }
            /* A quotient or remainder differs at the two widths whatever
             * consumes it. */
            if (insn->opcode == MIR_BINARY && insn->deferred_operand_types &&
                (insn->immediate == '/' || insn->immediate == '%')) {
                mir_widen_deferred_arithmetic(insn);
                continue;
            }
            /* A four-byte store keeps the whole value. */
            if ((insn->opcode == MIR_STORE_INDIRECT ||
                 insn->opcode == MIR_STORE) && insn->memory_size == 4 &&
                insn->memory_flags == 0 &&
                (insn->opcode == MIR_STORE ? insn->src1 : insn->src2) >= 0) {
                mir_widen_deferred_arithmetic(mir_mutable_definition(
                    insn->opcode == MIR_STORE ? insn->src1 : insn->src2));
                continue;
            }
            if (insn->opcode != MIR_BINARY || !insn->deferred_operand_types ||
                (insn->immediate != '<' && insn->immediate != '>' &&
                 insn->immediate != TOK_LE && insn->immediate != TOK_GE &&
                 insn->immediate != TOK_EQ && insn->immediate != TOK_NE))
                continue;
            if (type_ptr_depth(insn->type) > 0 ||
                type_ptr_depth(insn->secondary_offset) > 0 ||
                type_is_float(insn->type) ||
                type_is_float(insn->secondary_offset))
                continue;
            left = mir_deferred_binary_operand(insn->src1, &left_conversion);
            right = mir_deferred_binary_operand(insn->src2, &right_conversion);
            if (left == NULL || right == NULL)
                continue;
            mir_widen_deferred_arithmetic(left);
            mir_widen_deferred_arithmetic(right);
            if (left == NULL || right == NULL ||
                type_ptr_depth(left->type) > 0 ||
                type_ptr_depth(right->type) > 0 ||
                type_is_float(left->type) || type_is_float(right->type) ||
                (type_size(left->type) < 4 && type_size(right->type) < 4))
                continue;
            widened = common_arith_type(mir_promoted_operand_type(left),
                                        mir_promoted_operand_type(right));
            /* A same-width result still differs in signedness when a
             * member resolved only now is unsigned. */
            if (type_size(widened) < type_size(insn->secondary_offset) ||
                (type_size(widened) == type_size(insn->secondary_offset) &&
                 (type_is_unsigned(insn->secondary_offset) ||
                  !type_is_unsigned(widened))))
                continue;
            insn->secondary_offset = widened;
            if (left_conversion != NULL)
                left_conversion->type = widened;
            if (right_conversion != NULL)
                right_conversion->type = widened;
        }
    }
    BIND_PHASE_END("M6.widening");

    BIND_PHASE_BEGIN();
    for (i = 0; i < mir.count; ++i) {
        struct MirInsn *insn = &mir.insns[i];
        if (insn->opcode == MIR_UNARY && insn->immediate == 0 &&
            type_is_struct_object(insn->type) && insn->src1 >= 0) {
            struct MirInsn *source = mir_mutable_definition(insn->src1);
            if (source != NULL && type_ptr_depth(source->type) > 0) {
                mir_replace_value_uses(insn->dst, insn->src1);
                insn->opcode = MIR_NOP;
                insn->dst = -1;
            }
        }
    }
    BIND_PHASE_END("MX.struct_unary_elide");
    /* A difference with a nested-block operand was lowered before that
     * operand's type was known, as pointer minus integer or plain integers.
     * Once both operands are pointers it is a pointer difference. */
    BIND_PHASE_BEGIN();
    for (i = 0; i < mir.count; ++i) {
        struct MirInsn *insn = &mir.insns[i];
        struct MirInsn *left;
        struct MirInsn *right;
        struct MirInsn *operand;
        int stride;
        int j;

        if (insn->opcode != MIR_BINARY || !insn->deferred_pointer_difference)
            continue;
        insn->deferred_pointer_difference = 0;
        left = mir_mutable_definition(insn->src1);
        right = mir_mutable_definition(insn->src2);
        if (left == NULL || right == NULL)
            continue;
        if (type_ptr_depth(left->type) > 0 && right->opcode == MIR_BINARY &&
            right->immediate == '*' && right->pointer_offset_scale) {
            operand = mir_mutable_definition(right->src1);
            if (operand != NULL && type_ptr_depth(operand->type) > 0) {
                int scale_value = right->src2;

                insn->src2 = right->src1;
                right->opcode = MIR_NOP;
                right->dst = -1;
                right->src1 = -1;
                right->src2 = -1;
                if (mir_value_use_count(scale_value) == 0) {
                    struct MirInsn *scale = mir_mutable_definition(scale_value);

                    if (scale != NULL) {
                        scale->opcode = MIR_NOP;
                        scale->dst = -1;
                    }
                }
                right = operand;
            }
        }
        if (type_ptr_depth(left->type) == 0 || type_ptr_depth(right->type) == 0)
            continue;
        stride = type_index_elem_size(left->type);
        /* Lowering already divided, by a stride assumed for the untyped
         * operand: correct it to the repaired one. */
        {
            struct MirInsn *division = i + 1 < mir.count
                ? &mir.insns[i + 1] : NULL;
            struct MirInsn *constant;

            for (j = i + 1; j < mir.count && j <= i + 3; ++j)
                if (mir.insns[j].opcode == MIR_BINARY &&
                    mir.insns[j].pointer_difference_stride &&
                    mir.insns[j].src1 == insn->dst) {
                    division = &mir.insns[j];
                    break;
                }
            if (division != NULL && division->opcode == MIR_BINARY &&
                division->pointer_difference_stride &&
                division->src1 == insn->dst) {
                constant = mir_mutable_definition(division->src2);
                if (constant != NULL && constant->opcode == MIR_CONST &&
                    mir_value_use_count(division->src2) == 1)
                    constant->immediate = stride > 0 ? stride : 1;
                continue;
            }
        }
        insn->type = TYPE_INT;
        insn->secondary_offset = TYPE_INT;
        mir.has_pointer_difference = 1;
        if (stride > 1) {
            int raw = mir_new_value();
            int divisor = mir_new_value();
            int difference = insn->dst;
            struct MirInsn *division;
            struct MirInsn *constant;

            insn->dst = raw;
            constant = mir_insert_instruction_before(i + 1, MIR_CONST);
            constant->dst = divisor;
            constant->type = TYPE_INT;
            constant->immediate = stride;
            division = mir_insert_instruction_before(i + 2, MIR_BINARY);
            division->dst = difference;
            division->src1 = raw;
            division->src2 = divisor;
            division->type = TYPE_INT;
            division->secondary_offset = TYPE_INT;
            division->immediate = '/';
            division->pointer_difference_stride = 1;
            i += 2;
        }
    }
    BIND_PHASE_END("M7.pointer_difference");
    /* An untyped inc/dec must follow the repaired lvalue, not the default
     * word arithmetic. Its private unit constant also needs float bits.
     * Leave byte/word shapes unchanged for the incumbent schedules. */
    BIND_PHASE_BEGIN();
    for (i = 0; i < mir.count; ++i) {
        struct MirInsn *insn = &mir.insns[i];
        struct MirInsn *old_value;
        struct MirInsn *one;

        if (insn->opcode != MIR_BINARY || !insn->deferred_incdec_type)
            continue;
        old_value = mir_mutable_definition(insn->src1);
        one = mir_mutable_definition(insn->src2);
        if (old_value == NULL || one == NULL ||
            one->opcode != MIR_CONST || one->immediate != 1)
            continue;
        /* A pointer lvalue steps by its pointee size, which lowering could
         * not know. */
        if (type_ptr_depth(old_value->type) > 0) {
            insn->type = old_value->type;
            insn->secondary_offset = old_value->type;
            one->type = old_value->type;
            one->immediate = type_index_elem_size(old_value->type);
            continue;
        }
        /* A used prefix update of a byte or word owes the stored type's
         * wrap and extension; an unused one is stored as it always was. */
        if (type_size(old_value->type) != 4 &&
            !(insn->deferred_operand_types && old_value->type != 0 &&
              type_size(old_value->type) < 4))
            continue;
        insn->type = old_value->type;
        insn->secondary_offset = old_value->type;
        one->type = old_value->type;
        if (type_is_float(old_value->type)) {
            one->opcode = MIR_FLOAT_CONST;
            one->immediate = 0x3f800000L;
        }
        /* A bool updates as int and its stored and used value is the
         * normalized result, as for a bool of known type. */
        if (type_is_bool(old_value->type)) {
            int updated = insn->dst;
            int normalized = mir_new_value();
            int bool_type = old_value->type;
            struct MirInsn *conversion;

            insn->type = TYPE_INT;
            insn->secondary_offset = TYPE_INT;
            one->type = TYPE_INT;
            mir_replace_value_uses(updated, normalized);
            conversion = mir_insert_instruction_before(i + 1, MIR_UNARY);
            if (conversion == NULL)
                fatal("cannot insert deferred bool conversion");
            conversion->dst = normalized;
            conversion->src1 = updated;
            conversion->type = bool_type;
            ++i;
        }
    }
    BIND_PHASE_END("M8.incdec");
    BIND_PHASE_BEGIN();
    mir_repair_deferred_float_types();
    BIND_PHASE_END("M6.float_types");
    /* Resolve conversion obligations only after load types are known.
     * Already-supported consumer representations keep the original graph. */
    BIND_PHASE_BEGIN();
    for (i = 0; i < mir.count; ++i) {
        struct MirInsn *consumer = &mir.insns[i];
        const struct MirInsn *source;
        struct MirInsn *conversion;
        int target_type = consumer->deferred_conversion_type;
        int store = consumer->opcode == MIR_STORE_INDIRECT;
        int source_value = store ? consumer->src2 : consumer->src1;
        int source_size;
        int target_size;
        int converted_value;

        if (target_type == 0 && !store)
            continue;
        source = mir_definition(source_value);
        if (source == NULL || source->type == 0)
            continue;
        if (target_type == 0) {
            /* A discarded compound assignment may have omitted its
             * conversion back to the lvalue when the binary still looked
             * like an identity. A repaired float result is not store-ready. */
            if (consumer->type == 0 || source->opcode != MIR_BINARY ||
                !source->deferred_operand_types || !type_is_float(source->type) ||
                !type_is_arith(consumer->type) || type_is_float(consumer->type) ||
                type_size(consumer->type) <= 0)
                continue;
            target_type = consumer->type;
        }
        consumer->deferred_conversion_type = 0;
        source_size = type_size(source->type);
        target_size = type_size(target_type);
        if (source->type == target_type ||
            (store && !type_is_bool(target_type) &&
             mir_spilled_argument_source_type_valid(source->type, target_type)) ||
            (!type_is_float(source->type) && !type_is_float(target_type) &&
             ((source_size == target_size &&
               (target_size == 2 || target_size == 4)) ||
              (consumer->opcode == MIR_RETURN && target_size == 2 &&
               source_size == 1))))
            continue;
        converted_value = mir_new_value();
        conversion = mir_insert_instruction_before(i, MIR_UNARY);
        if (conversion == NULL)
            fatal("cannot insert deferred MIR conversion");
        conversion->dst = converted_value;
        conversion->src1 = source_value;
        conversion->type = target_type;
        ++i;
        if (store)
            mir.insns[i].src2 = converted_value;
        else
            mir.insns[i].src1 = converted_value;
    }
    BIND_PHASE_END("M8.conversion");
    mir_preserve_divmod_cast_types();
    for (i = 0; i < mir.count; ++i) {
        struct MirInsn *insn = &mir.insns[i];
        struct MirInsn *source;
        if (insn->opcode != MIR_UNARY || insn->immediate != 0 ||
            insn->src1 < 0)
            continue;
        source = mir_mutable_definition(insn->src1);
        if (insn->memory_flags != 0 &&
            !(insn->memory_flags == 512 && source != NULL &&
              source->type == insn->type))
            continue;
        if (!mir_unary_is_representation_identity(insn, source))
            continue;
        mir_replace_value_uses(insn->dst, insn->src1);
        insn->opcode = MIR_NOP;
        insn->dst = -1;
        insn->src1 = -1;
        insn->src2 = -1;
    }
    for (i = 0; i < mir.count; ++i)
        mir_fold_repaired_integer_unary(&mir.insns[i]);
    /* A deferred-type binary's constant operand was lowered for the int it was
     * assumed to meet (a negative one is folded only just above); extend it to
     * the repaired operation's width. Other narrower operands get conversions
     * where 32-bit binaries are reconciled with their operands. */
    BIND_PHASE_BEGIN();
    for (i = 0; i < mir.count; ++i) {
        const struct MirInsn *insn = &mir.insns[i];

        if (insn->opcode != MIR_BINARY || !insn->deferred_operand_types)
            continue;
        if (insn->immediate == TOK_SHL || insn->immediate == TOK_SHR) {
            /* A word shift reads only a word count; narrow a long count that
             * was lowered as the int it was assumed to be. */
            const struct MirInsn *count = mir_definition(insn->src2);
            if (count != NULL && type_size(insn->secondary_offset) <= 2 &&
                type_size(count->type) == 4 && !type_is_float(count->type) &&
                type_ptr_depth(count->type) == 0) {
                int narrowed = mir_new_value();
                struct MirInsn *conversion =
                    mir_insert_instruction_before(i, MIR_UNARY);

                conversion->dst = narrowed;
                conversion->src1 = mir.insns[i + 1].src2;
                conversion->type = TYPE_INT;
                conversion->immediate = 0;
                ++i;
                mir.insns[i].src2 = narrowed;
            }
            continue;
        }
        mir_extend_deferred_constant(insn->src1, insn->secondary_offset);
        mir_extend_deferred_constant(insn->src2, insn->secondary_offset);
    }
    BIND_PHASE_END("M6.deferred_const_extend");
    /* Preserve the incumbent normalization used by existing exact schedules.
     * The general integer fold is evaluated separately as a costed candidate. */
    for (i = 0; i < mir.count; ++i) {
        const struct MirInsn *insn = &mir.insns[i];
        const struct MirInsn *left;
        const struct MirInsn *right;

        if (insn->opcode != MIR_BINARY ||
            !((insn->immediate == '*' &&
               type_size(insn->secondary_offset) == 4) ||
              insn->immediate == '/'))
            continue;
        left = mir_mutable_definition(insn->src1);
        right = mir_mutable_definition(insn->src2);
        if (left == NULL || right == NULL ||
            left->opcode != MIR_CONST || right->opcode != MIR_CONST)
            continue;
        if (insn->immediate == '/' &&
            (left->name[0] == 0 || right->name[0] == 0 ||
             (strncmp(mir.name, "nb_", 3) != 0 &&
              strncmp(mir.name, "vla_", 4) != 0)))
            continue;
        if (insn->immediate == '*' &&
            left->immediate != 256 && right->immediate != 256)
            continue;
        mir_fold_repaired_integer_binary(&mir.insns[i]);
    }
    for (i = 0; i < mir.count; ++i)
        if (mir.insns[i].opcode == MIR_STORE_INDIRECT &&
            mir.insns[i].memory_size > 4)
            mir.insns[i].opcode = MIR_COPY_AGGREGATE;
    for (i = 0; i < mir.count; ++i)
        if (mir.insns[i].opcode == MIR_STORE_INDIRECT &&
            mir.insns[i].src1 >= 0 && mir.insns[i].src2 >= 0) {
            struct MirInsn *destination = mir_mutable_definition(
                mir.insns[i].src1);
            struct MirInsn *source = mir_mutable_definition(
                mir.insns[i].src2);
            if (type_is_struct_object(mir.insns[i].type) &&
                destination != NULL && source != NULL &&
                type_ptr_depth(destination->type) > 0 &&
                type_ptr_depth(source->type) > 0 &&
                type_is_struct_object(type_decay_ptr(destination->type)) &&
                type_is_struct_object(type_decay_ptr(source->type))) {
                mir.insns[i].opcode = MIR_COPY_AGGREGATE;
                mir.insns[i].memory_size = type_size(
                    type_decay_ptr(destination->type));
            }
        }
    for (i = 0; i < mir.count; ++i)
        if (mir.insns[i].opcode == MIR_COPY_AGGREGATE &&
            mir.insns[i].src2 >= 0) {
            struct MirInsn *call = mir_mutable_definition(mir.insns[i].src2);
            struct Sym *callee;
            if (call == NULL || call->opcode != MIR_CALL)
                continue;
            callee = find_global(call->name);
            if (callee == NULL || !type_is_struct_object(callee->type))
                continue;
            call->opcode = MIR_CALL_AGGREGATE;
            call->src1 = mir.insns[i].src1;
            call->type = type_add_ptr(callee->type);
            call->immediate = MIR_AGGREGATE_VALUE_DEST_OFFSET;
            call->memory_size = type_size(callee->type);
            mir.insns[i].opcode = MIR_NOP;
            mir.insns[i].src1 = -1;
            mir.insns[i].src2 = -1;
        }
    for (i = 0; i < mir.count; ++i)
        if (mir.insns[i].opcode == MIR_STORE_INDIRECT &&
            mir.insns[i].src1 >= 0 && mir.insns[i].src2 >= 0) {
            struct MirInsn *call = mir_mutable_definition(mir.insns[i].src2);
            struct Sym *callee;
            if (call == NULL || call->opcode != MIR_CALL)
                continue;
            callee = find_global(call->name);
            if (callee == NULL || !type_is_struct_object(callee->type))
                continue;
            call->opcode = MIR_CALL_AGGREGATE;
            call->src1 = mir.insns[i].src1;
            call->type = type_add_ptr(callee->type);
            call->immediate = MIR_AGGREGATE_VALUE_DEST_OFFSET;
            call->memory_size = type_size(callee->type);
            mir.insns[i].opcode = MIR_NOP;
            mir.insns[i].src1 = -1;
            mir.insns[i].src2 = -1;
        }
    for (i = 0; i < mir.count; ++i) {
        struct MirInsn *insn = &mir.insns[i];
        int is_volatile = 0;

        if (insn->opcode == MIR_LOAD || insn->opcode == MIR_STORE ||
            insn->opcode == MIR_ADDRESS || insn->opcode == MIR_PARAM) {
            int declared = mir_declared_index(insn->name);
            const struct Sym *symbol = find_global(insn->name);

            is_volatile = declared >= 0 ? mir.declared_is_volatile[declared] :
                          symbol != NULL && symbol->is_volatile;
        } else if (insn->opcode == MIR_LOAD_INDIRECT ||
                   insn->opcode == MIR_STORE_INDIRECT ||
                   insn->opcode == MIR_COPY_AGGREGATE) {
            is_volatile = mir_indirect_load_pointee_is_volatile_value(
                insn->src1, 0);
            if (insn->opcode == MIR_COPY_AGGREGATE)
                is_volatile |= mir_indirect_load_pointee_is_volatile_value(
                    insn->src2, 0);
        }
        if (is_volatile)
            insn->memory_flags |= MIR_MEMORY_FLAG_VOLATILE;
    }
    mir_invalidate_use_cache();
    mir_use_cache_scope_active = mir_use_cache_saved_scope;
}

int mir_extended_integer_constant_conversion_folds(void)
{
    return mir_extended_integer_constant_conversion_fold_count;
}

static int mir_find_label_uncached(int label)
{
    int i;

    for (i = 0; i < mir.count; ++i)
        if (mir.insns[i].opcode == MIR_LABEL && mir.insns[i].label == label)
            return i;
    return -1;
}

static int mir_label_cache_verify_enabled(void)
{
    static int flag = -1;
    if (flag < 0)
        flag = getenv("DCC_MIR_LABEL_CACHE_VERIFY") != NULL;
    return flag;
}

struct MirLabelIndex {
    int label;
    int instruction;
};

static int mir_label_index_compare(const void *left, const void *right)
{
    const struct MirLabelIndex *a = (const struct MirLabelIndex *)left;
    const struct MirLabelIndex *b = (const struct MirLabelIndex *)right;

    if (a->label != b->label)
        return a->label < b->label ? -1 : 1;
    return a->instruction < b->instruction ? -1 :
           a->instruction > b->instruction;
}

/* Called per jump/branch target from selection, slot preparation, and CFG
 * walks for every cost candidate (~190K calls on tbytepre.c), each an
 * O(mir.count) rescan. Caches a label-sorted (label, instruction) table,
 * rebuilt when mir_use_cache_generation_id() changes. A cached hit is only
 * returned after re-checking that the instruction is still that MIR_LABEL
 * (label fields are rewritten by a few CFG passes); anything else falls
 * back to the plain scan, so a stale table can cost time but not change the
 * answer. DCC_MIR_LABEL_CACHE_VERIFY=1 also compares every answer with the
 * plain scan and fatals on a mismatch. */
int mir_find_label(int label)
{
    static unsigned cached_generation;
    static int cache_valid;
    static struct MirLabelIndex *table;
    static int table_capacity;
    static int table_count;
    unsigned generation = mir_use_cache_generation_id();
    int low;
    int high;
    int result = -1;
    int i;

    if (!cache_valid || generation != cached_generation) {
        table_count = 0;
        for (i = 0; i < mir.count; ++i) {
            if (mir.insns[i].opcode != MIR_LABEL)
                continue;
            if (table_count == table_capacity) {
                int capacity = table_capacity ? table_capacity * 2 : 64;
                struct MirLabelIndex *grown = (struct MirLabelIndex *)realloc(
                    table, (size_t)capacity * sizeof(*grown));
                if (grown == NULL)
                    fatal("out of memory building MIR label cache");
                table = grown;
                table_capacity = capacity;
            }
            table[table_count].label = mir.insns[i].label;
            table[table_count].instruction = i;
            ++table_count;
        }
        qsort(table, (size_t)table_count, sizeof(*table),
              mir_label_index_compare);
        cached_generation = generation;
        cache_valid = 1;
    }
    low = 0;
    high = table_count;
    while (low < high) {
        int middle = low + (high - low) / 2;
        if (table[middle].label < label)
            low = middle + 1;
        else
            high = middle;
    }
    if (low < table_count && table[low].label == label) {
        int instruction = table[low].instruction;
        if (instruction < mir.count &&
            mir.insns[instruction].opcode == MIR_LABEL &&
            mir.insns[instruction].label == label)
            result = instruction;
    }
    if (result < 0)
        result = mir_find_label_uncached(label);
    if (mir_label_cache_verify_enabled() &&
        result != mir_find_label_uncached(label)) {
        fprintf(stderr,
                "; MIR CACHE MISMATCH mir_find_label function=%s label=%d "
                "cached=%d uncached=%d\n",
                mir.name, label, result, mir_find_label_uncached(label));
        fatal("MIR use-cache mismatch");
    }
    return result;
}

/* Item T61 (mir-text-size-plan.md): every scalar-cfg backend emits one
 * MIR_LABEL per basic-block boundary unconditionally, whether or not the
 * block is ever entered by anything other than straight-line fallthrough
 * from its predecessor. A block whose only "predecessor" is the previous
 * instruction never needs a printed `Lnn:` line at all - nothing ever
 * jumps to it - yet the label text ("Lnn:\n") still counts toward the
 * generated-bytes text-size metric used to decide MIR acceptance
 * (mir_stream_size measures the literal generated assembly-text stream
 * length, not real assembled machine bytes; a label emits zero real
 * bytes either way). Found via tests/tbug.c's chk(): the MIR-emitted
 * form had two such labels (the function's very first block, entered
 * only by falling out of the prologue, and the true-branch's entry
 * block, entered only by falling through a MIR_BRANCH_FALSE that jumps
 * away on the false path) versus legacy's single unavoidable one,
 * accounting for the whole 5-byte generated/captured gap. Only
 * MIR_JUMP and MIR_BRANCH_FALSE ever cause a textual jump to a label by
 * name; MIR_PHI's phi_pred1/phi_pred2 fields only identify which
 * predecessor's value to select at a merge point and never require the
 * predecessor block itself to have a printed label. */
int mir_label_is_jump_target(int label)
{
    int i;

    for (i = 0; i < mir.count; ++i)
        if ((mir.insns[i].opcode == MIR_JUMP ||
             mir.insns[i].opcode == MIR_BRANCH_FALSE) &&
            mir.insns[i].label == label)
            return 1;
    return 0;
}

/* Item T62 (mir-text-size-plan.md), a direct follow-up to T61: a
 * MIR_JUMP whose only "predecessor in program order" - after skipping
 * over any immediately-preceding dead labels already elided by T61 -
 * is itself an unconditional MIR_JUMP or MIR_RETURN, is unreachable:
 * nothing can ever fall through to it (the prior unconditional
 * transfer never falls through) and nothing branches to it directly
 * (any label that could have been a branch target was already found
 * live and would have stopped the backward scan). Found via
 * tests/tbug.c's swdf() and tests/tc99scpe.c's switch_body_decl(): a
 * sequential if-else-if chain's final comparison emits `jump
 * <default-case-label>` immediately after its own true-branch's `jump
 * <case-label>`, guarded only by a now-elided dead label - MIR's own
 * liveness annotations already show `live in=0 out=0` for both the
 * dead label and this jump, confirming zero value dependency crosses
 * this point either way. Only used to gate MIR_JUMP emission for now;
 * generalizing to every opcode is deferred until corpus evidence shows
 * a non-jump instruction in this position.
 *
 * The backward scan also skips MIR_NOP, the same way (and for the same
 * reason) mir_thread_jumps()'s Item 36 chain-walk already does: user-
 * named goto labels get an MIR_NOP carrying the source name immediately
 * after the MIR_LABEL for diagnostics, and MIR_NOP never emits any code
 * (dcc_mir.c's emitter simply `break`s on it). Found via
 * tests/tgoto.c's gt_switch(): a `switch` with an explicit `case: goto`
 * and a fall-through `goto done` after the switch body lowers to three
 * separate `label(dead)/nop("done")/jump L10` groups back to back: only
 * the first jump is real, but without also skipping the intervening
 * MIR_NOP the scan stopped one instruction short of the prior jump and
 * treated the second and third copies as reachable. */
int mir_insn_is_reachable(int i)
{
    int j = i - 1;

    for (;;) {
        if (j >= 0 && mir.insns[j].opcode == MIR_NOP) {
            --j;
            continue;
        }
        if (j >= 0 && mir.insns[j].opcode == MIR_LABEL &&
            !mir_label_is_jump_target(mir.insns[j].label)) {
            --j;
            continue;
        }
        break;
    }
    if (j < 0)
        return 1;
    return mir.insns[j].opcode != MIR_JUMP && mir.insns[j].opcode != MIR_RETURN;
}

int mir_block_label_before(int instruction)
{
    int i;

    for (i = instruction; i >= 0; --i) {
        if (mir.insns[i].opcode == MIR_LABEL)
            return mir.insns[i].label;
        if (i < instruction &&
            (mir.insns[i].opcode == MIR_JUMP ||
             mir.insns[i].opcode == MIR_BRANCH_FALSE ||
             mir.insns[i].opcode == MIR_RETURN))
            break;
    }
    return -1;
}

/* A successor may start with one or more label pseudo-instructions; return
 * the first executable/pseudo-value operation in that block. */
int mir_first_nonlabel_successor(int successor)
{
    while (successor >= 0 && successor < mir.count &&
           (mir.insns[successor].opcode == MIR_LABEL ||
            mir.insns[successor].opcode == MIR_NOP))
        ++successor;
    return successor;
}

/* Item T65 (mir-migration): every phi-copy-collection site used to locate
 * a merge block's phi node(s) via mir_first_nonlabel_successor, which
 * only skips MIR_LABEL/MIR_NOP - implicitly assuming a phi is always the
 * very first "real" instruction of its block (the usual SSA-form
 * placement). That assumption does not hold for every shape this front
 * end lowers: a statement whose own value does not depend on which
 * predecessor edge was taken (e.g. an unrelated function call scheduled
 * before a merged local's use - a recursive-descent parser's `term();
 * emit(op, ...);`, where `op` was assigned differently in each branch of
 * an earlier if/else chain) can be emitted before the phi in program
 * order, even though the phi still logically belongs to the top of the
 * merged block. Every caller that stopped at that leading instruction
 * instead of the phi silently treated the edge as phi-free, skipping
 * phi-resolution copy insertion entirely and leaving the phi's
 * destination reading an uninitialized backend slot - a real, confirmed
 * miscompilation (tests/bint.c's sum(), tests/adaint.c's add_expr(),
 * both exactly this "for (;;) { if (...) op = A; else if (...) op = B;
 * else break; ...; use(op); }" shape). This helper keeps scanning past
 * ordinary non-branching instructions to find the phi if one exists
 * anywhere before the block truly ends (a jump, branch, return, or the
 * end of the instruction stream) - callers that only care whether a phi
 * exists on this edge, or need its exact position to insert copies, both
 * get the correct answer regardless of what was scheduled before it.
 *
 * A later label after a substantive instruction starts another basic block
 * and must stop the scan. Without that boundary, an edge entering an
 * intermediate labeled block can incorrectly inherit a phi from a later
 * block and copy that phi's source before the intermediate block defines it.
 * Leading/consecutive labels and NOP metadata still belong to the same entry
 * position and may be skipped safely. */
static int mir_first_phi_or_block_end_uncached(int successor)
{
    int saw_instruction = 0;

    while (successor >= 0 && successor < mir.count) {
        int opcode = mir.insns[successor].opcode;
        if (opcode == MIR_PHI || opcode == MIR_JUMP ||
            opcode == MIR_BRANCH_FALSE || opcode == MIR_RETURN)
            return successor;
        if (opcode == MIR_LABEL) {
            if (saw_instruction)
                return successor;
        } else if (opcode != MIR_NOP) {
            saw_instruction = 1;
        }
        ++successor;
    }
    return successor;
}

/* Def-use cache backing mir_first_phi_or_block_end/mir_call_uses_value/
 * mir_value_use_count/mir_definition. These are queried on the order of
 * 10^8 times per compile - from mir_verify_and_dump's liveness fixed point
 * (which asks "does instruction i use value v" and "where's the next phi/
 * block-end after this successor" for every (instruction, value) pair on
 * every dataflow iteration), and from ~150 "is this value only used by
 * pattern X" predicates scattered across dcc_mir_spilled_cfg.c,
 * dcc_mir_select.c, and dcc_mir_homed_cfg.c that instruction selection and
 * backend-slot preparation run per candidate. Every entry here stores an
 * instruction index rather than a pointer, since mir_emit can realloc
 * mir.insns out from under a cached pointer.
 *
 * The cache is gated by mir_use_cache_scope_active, which mir_verify_and_dump
 * sets once its liveness fixed point begins and leaves on through register
 * allocation, backend slot preparation, instruction selection, and emission
 * - the rest of that attempt (see the comment at the end of the liveness
 * loop, below, for exactly where).
 *
 * Getting there took two passes. The first pass proved the narrow case (just
 * the liveness loop, which only reads mir.insns and calls nothing that
 * mutates it) with a clean full-suite run, then widened on the strength of
 * an exhaustive grep across every .c file in this directory for an
 * assignment (not comparison) to opcode/src1/src2/secondary_offset/dst,
 * which found matches only in dcc_mir.c's construction code and
 * mir_promote_objects - both already covered by mir_invalidate_use_cache.
 * That grep was accurate but the conclusion was wrong: it only ruled out
 * OTHER FILES containing mutating code, not functions DEFINED in dcc_mir.c
 * (so invisible to a "which file" search) that are CALLED from those other
 * files mid-selection. The widened scope produced real wrong-answer
 * miscompilations (tpromo, tpostptr, tscanf, t, tmirslot, tc89comp). The
 * actual culprits: mir_value_number_global_field_loads,
 * mir_eliminate_common_block_expressions,
 * mir_eliminate_common_region_expressions,
 * mir_simplify_boolean_phi_branches, and mir_forward_immediate_phi_returns
 * all look like early/construction helpers by file position but were invoked
 * from dcc_mir_select.c during selection (the last one only found after the
 * first four already fixed the listed failures, by tracing every caller of
 * the mutator primitives mir_make_nop/mir_replace_value_uses/
 * mir_insert_instruction_before directly rather than trusting file position
 * or a same-file assignment grep again - it mutates only indirectly, via
 * mir_make_nop, so it never matched the direct-assignment grep at all).
 * Each mutates instructions while, in that same pass, reading use/
 * definition/phi-block data for instructions it hasn't reached yet - so
 * even invalidating at their return wouldn't have been enough. Each now
 * suspends mir_use_cache_scope_active for its own duration and invalidates
 * on the way out (see each one's own
 * comment). With those mutation scopes isolated, the "immutable after
 * promotion" argument below is what actually holds, and this scope has a clean,
 * full-suite-verified pass (0 failures, 0 codegen regressions) to show for
 * it at each of the last two states - the narrow one first, standing alone,
 * and this wider one after. In the current checkout only the Boolean PHI
 * pass retains a production selection caller; the field-VN, common-expression
 * and immediate-PHI passes remain host proof contracts. If a future change
 * reintroduces a
 * miscompilation shaped like the ones above, suspect a fifth function with
 * this same shape before suspecting this cache's core logic, which hasn't
 * changed since the narrow scope's clean run.
 *
 * Within dcc_mir.c itself, every assignment to these fields on an
 * already-emitted instruction - i.e. outside the initial mir_emit-adjacent
 * construction, which mir_emit already invalidates the cache for - lives
 * inside mir_promote_objects (and its sole callee mir_try_make_object_phi),
 * which runs to completion before this scope ever activates, and
 * mir_invalidate_use_cache is called immediately after it returns (see the
 * call site below); or inside the four suspend-and-invalidate functions
 * above. Every speculative regalloc attempt re-drives mir_begin_function
 * from scratch (see mir_end_function's dense-analysis-bound comment),
 * which invalidates the cache too, so nothing carries over stale between
 * attempts either.
 *
 * mir_use_cache_def_index (mir_definition's backing store) is the one part
 * of this cache not gated by mir_use_cache_scope_active - it's always
 * consulted, unconditionally, since mir_definition only depends on dst and
 * every dst-mutation site above is already covered the same way the rest of
 * this cache is.
 *
 * DCC_MIR_CACHE_VERIFY=1 makes every cached query above also compute the
 * uncached ground truth and fatal() on any mismatch, naming the function,
 * value/successor/call, and both answers - a debugging aid for auditing a
 * newly-widened scope or a newly-added mutating pass, not something normal
 * builds pay for (mir_use_cache_verify_enabled() caches the getenv lookup
 * so the check itself is one branch, not a syscall, per query). */
static int mir_use_cache_verify_flag = -1;
static int mir_use_cache_verify_enabled(void)
{
    if (mir_use_cache_verify_flag < 0)
        mir_use_cache_verify_flag = getenv("DCC_MIR_CACHE_VERIFY") != NULL;
    return mir_use_cache_verify_flag;
}
/* These read-only queries share the def-use cache's audited mutation
 * epoch. Mutating passes which suspend that cache retain reference scans. */
struct MirQueryIndex {
    unsigned generation;
    int valid;
    int count;
    int objects;
    int has_phi;
    int compound_count;
    unsigned char unpromoted[256];
    int *compound_buckets;
    size_t compound_capacity;
};
static struct MirQueryIndex mir_query_index;

static unsigned mir_query_name_hash(const char *name)
{
    unsigned hash = 0;
    while (*name != 0)
        hash = hash * 131u + (unsigned char)*name++;
    return hash;
}

static int mir_query_cache_verify_enabled(void)
{
    static int enabled = -1;
    if (enabled < 0)
        enabled = getenv("DCC_MIR_QUERY_CACHE_VERIFY") != NULL;
    return enabled;
}

static void mir_ensure_query_index(void)
{
    int i;
    size_t capacity;
    if (mir_query_index.valid &&
        mir_query_index.generation == mir_use_cache_generation &&
        mir_query_index.count == mir.count &&
        mir_query_index.objects == mir.object_count)
        return;
    mir_query_index.has_phi = 0;
    mir_query_index.compound_count = 0;
    memset(mir_query_index.unpromoted, 0, sizeof(mir_query_index.unpromoted));
    for (i = 0; i < mir.count; ++i) {
        const struct MirInsn *insn = &mir.insns[i];
        if (insn->opcode == MIR_PHI)
            mir_query_index.has_phi = 1;
        if (insn->opcode == MIR_LOAD && insn->object >= 0 &&
            insn->object < mir.object_count)
            mir_query_index.unpromoted[insn->object] = 1;
        if (insn->opcode == MIR_COMPOUND_ADDRESS && insn->name[0] != 0)
            ++mir_query_index.compound_count;
    }
    if (mir_query_index.compound_count != 0) {
        capacity = 16;
        while (capacity < (size_t)mir_query_index.compound_count * 2)
            capacity *= 2;
        if (capacity > mir_query_index.compound_capacity) {
            int *buckets = (int *)realloc(mir_query_index.compound_buckets,
                                         capacity * sizeof(*buckets));
            if (buckets == NULL)
                fatal("out of memory indexing MIR compound addresses");
            mir_query_index.compound_buckets = buckets;
            mir_query_index.compound_capacity = capacity;
        }
        memset(mir_query_index.compound_buckets, 0,
               mir_query_index.compound_capacity * sizeof(int));
        for (i = 0; i < mir.count; ++i) {
            const struct MirInsn *insn = &mir.insns[i];
            size_t slot;
            if (insn->opcode != MIR_COMPOUND_ADDRESS || insn->name[0] == 0)
                continue;
            slot = mir_query_name_hash(insn->name) &
                   (mir_query_index.compound_capacity - 1);
            while (mir_query_index.compound_buckets[slot] != 0 &&
                   strcmp(mir.insns[mir_query_index.compound_buckets[slot] - 1].name,
                          insn->name) != 0)
                slot = (slot + 1) & (mir_query_index.compound_capacity - 1);
            /* The original scan chooses the first matching instruction. */
            if (mir_query_index.compound_buckets[slot] == 0)
                mir_query_index.compound_buckets[slot] = i + 1;
        }
    }
    mir_query_index.generation = mir_use_cache_generation;
    mir_query_index.count = mir.count;
    mir_query_index.objects = mir.object_count;
    mir_query_index.valid = 1;
}

static int mir_object_is_fully_promoted_reference(int object)
{
    int i;
    if (object < 0 || object >= mir.object_count)
        return 0;
    for (i = 0; i < mir.count; ++i)
        if (mir.insns[i].opcode == MIR_LOAD && mir.insns[i].object == object)
            return 0;
    return 1;
}

int mir_object_is_fully_promoted(int object)
{
    int result;
    if (!mir_use_cache_scope_active || object < 0 || object >= mir.object_count)
        return mir_object_is_fully_promoted_reference(object);
    mir_ensure_query_index();
    result = !mir_query_index.unpromoted[object];
    if (mir_query_cache_verify_enabled() &&
        result != mir_object_is_fully_promoted_reference(object))
        fatal("MIR promotion query cache mismatch");
    return result;
}

static int mir_has_phi_instruction_reference(void)
{
    int i;
    for (i = 0; i < mir.count; ++i)
        if (mir.insns[i].opcode == MIR_PHI)
            return 1;
    return 0;
}

int mir_has_phi_instruction(void)
{
    int result;
    if (!mir_use_cache_scope_active)
        return mir_has_phi_instruction_reference();
    mir_ensure_query_index();
    result = mir_query_index.has_phi;
    if (mir_query_cache_verify_enabled() &&
        result != mir_has_phi_instruction_reference())
        fatal("MIR phi query cache mismatch");
    return result;
}

static const struct MirInsn *mir_find_compound_address_reference(const char *name)
{
    int i;
    for (i = 0; name[0] != 0 && i < mir.count; ++i)
        if (mir.insns[i].opcode == MIR_COMPOUND_ADDRESS &&
            strcmp(mir.insns[i].name, name) == 0)
            return &mir.insns[i];
    return NULL;
}

const struct MirInsn *mir_find_compound_address(const char *name)
{
    const struct MirInsn *result = NULL;
    if (!mir_use_cache_scope_active)
        return mir_find_compound_address_reference(name);
    mir_ensure_query_index();
    if (mir_query_index.compound_count != 0 && name[0] != 0) {
        size_t slot = mir_query_name_hash(name) &
                      (mir_query_index.compound_capacity - 1);
        while (mir_query_index.compound_buckets[slot] != 0) {
            const struct MirInsn *insn =
                &mir.insns[mir_query_index.compound_buckets[slot] - 1];
            if (strcmp(insn->name, name) == 0) {
                result = insn;
                break;
            }
            slot = (slot + 1) & (mir_query_index.compound_capacity - 1);
        }
    }
    if (mir_query_cache_verify_enabled() &&
        result != mir_find_compound_address_reference(name))
        fatal("MIR compound address query cache mismatch");
    return result;
}

static int mir_use_cache_dirty = 1;
static int *mir_use_cache_arg_head;
static unsigned char *mir_use_cache_arg_odd;
static int mir_use_cache_arg_head_capacity;
static int *mir_use_cache_arg_next;
static int *mir_use_cache_count;
static int *mir_use_cache_def_index;
static int mir_use_cache_count_capacity;
static int *mir_use_cache_phi_or_end;
static int mir_use_cache_insn_capacity;
/* Per-value use lists backing mir_next_use: the instructions using value v
 * (as src1, src2, or - for a call - as one of its MIR_ARGs, exactly the
 * mir_call_uses_value test) are mir_use_cache_use_list[use_start[v] ..
 * use_start[v + 1] - 1], ascending, each instruction listed once.
 * use_stamp is build-time scratch for that once-per-instruction dedup. */
static int *mir_use_cache_use_start;
static int *mir_use_cache_use_stamp;
static int mir_use_cache_use_start_capacity;
static int *mir_use_cache_use_list;
static int mir_use_cache_use_list_capacity;
static int mir_use_cache_use_value_count;

void mir_invalidate_use_cache(void)
{
    mir_definition_prefix = 0;
    mir_use_cache_dirty = 1;
    ++mir_use_cache_generation;
}

unsigned mir_use_cache_generation_id(void)
{
    return mir_use_cache_generation;
}

/* Records instruction `instruction` as a user of `value` - counting on the
 * first pass (fill == NULL), filling on the second. Instructions are
 * visited in ascending order, so the stamp alone dedups repeat operands. */
static void mir_note_use(int value, int instruction, int *fill)
{
    if (value < 0 || value >= mir.next_value ||
        mir_use_cache_use_stamp[value] == instruction)
        return;
    mir_use_cache_use_stamp[value] = instruction;
    if (fill == NULL)
        ++mir_use_cache_use_start[value + 1];
    else
        mir_use_cache_use_list[fill[value]++] = instruction;
}

/* Notes every value instruction i uses - the same test as
 * (src1 == v || src2 == v || mir_call_uses_value(insn, v)) with the cache
 * active, including mir_call_uses_value's uncached fallback for a call
 * with a negative id (and its "no uses" answer for an id past
 * next_call_id). */
static void mir_note_instruction_uses(int i, int *fill)
{
    const struct MirInsn *insn = &mir.insns[i];
    int arg;

    mir_note_use(insn->src1, i, fill);
    mir_note_use(insn->src2, i, fill);
    if (insn->opcode != MIR_CALL && insn->opcode != MIR_CALL_AGGREGATE)
        return;
    if (insn->secondary_offset >= 0) {
        if (insn->secondary_offset >= mir.next_call_id)
            return;
        for (arg = mir_use_cache_arg_head[insn->secondary_offset]; arg >= 0;
             arg = mir_use_cache_arg_next[arg])
            mir_note_use(mir.insns[arg].src1, i, fill);
        return;
    }
    for (arg = 0; arg < mir.count; ++arg)
        if (mir.insns[arg].opcode == MIR_ARG &&
            mir.insns[arg].secondary_offset == insn->secondary_offset)
            mir_note_use(mir.insns[arg].src1, i, fill);
}

static void mir_build_use_lists(void)
{
    int *fill;
    int total;
    int value;
    int i;

    if (mir.next_value + 1 > mir_use_cache_use_start_capacity) {
        mir_use_cache_use_start_capacity = mir.next_value + 1;
        mir_use_cache_use_start = (int *)realloc(mir_use_cache_use_start,
            (size_t)mir_use_cache_use_start_capacity *
                sizeof(*mir_use_cache_use_start));
        mir_use_cache_use_stamp = (int *)realloc(mir_use_cache_use_stamp,
            (size_t)mir_use_cache_use_start_capacity *
                sizeof(*mir_use_cache_use_stamp));
        if (mir_use_cache_use_start == NULL || mir_use_cache_use_stamp == NULL)
            fatal("out of memory building MIR use lists");
    }
    for (value = 0; value <= mir.next_value; ++value) {
        mir_use_cache_use_start[value] = 0;
        mir_use_cache_use_stamp[value] = -1;
    }
    for (i = 0; i < mir.count; ++i)
        mir_note_instruction_uses(i, NULL);
    for (value = 0; value < mir.next_value; ++value)
        mir_use_cache_use_start[value + 1] += mir_use_cache_use_start[value];
    mir_use_cache_use_value_count = mir.next_value;
    total = mir_use_cache_use_start[mir.next_value];
    if (total > mir_use_cache_use_list_capacity) {
        mir_use_cache_use_list_capacity = total;
        mir_use_cache_use_list = (int *)realloc(mir_use_cache_use_list,
            (size_t)total * sizeof(*mir_use_cache_use_list));
        if (mir_use_cache_use_list == NULL)
            fatal("out of memory building MIR use lists");
    }
    fill = (int *)malloc((size_t)(mir.next_value + 1) * sizeof(*fill));
    if (fill == NULL)
        fatal("out of memory building MIR use lists");
    for (value = 0; value <= mir.next_value; ++value) {
        fill[value] = mir_use_cache_use_start[value];
        mir_use_cache_use_stamp[value] = -1;
    }
    for (i = 0; i < mir.count; ++i)
        mir_note_instruction_uses(i, fill);
    free(fill);
}

static void mir_ensure_use_cache(void)
{
    int i;

    if (!mir_use_cache_dirty)
        return;
    if (mir.count > mir_use_cache_insn_capacity) {
        mir_use_cache_insn_capacity = mir.count;
        mir_use_cache_arg_next = (int *)realloc(mir_use_cache_arg_next,
            (size_t)mir_use_cache_insn_capacity *
                sizeof(*mir_use_cache_arg_next));
        mir_use_cache_phi_or_end = (int *)realloc(mir_use_cache_phi_or_end,
            (size_t)mir_use_cache_insn_capacity *
                sizeof(*mir_use_cache_phi_or_end));
        if (mir_use_cache_arg_next == NULL || mir_use_cache_phi_or_end == NULL)
            fatal("out of memory building MIR use cache");
    }
    if (mir.next_call_id > mir_use_cache_arg_head_capacity) {
        mir_use_cache_arg_head_capacity = mir.next_call_id;
        mir_use_cache_arg_head = (int *)realloc(mir_use_cache_arg_head,
            (size_t)mir_use_cache_arg_head_capacity *
                sizeof(*mir_use_cache_arg_head));
        mir_use_cache_arg_odd = (unsigned char *)realloc(mir_use_cache_arg_odd,
            (size_t)mir_use_cache_arg_head_capacity);
        if (mir_use_cache_arg_odd == NULL || mir_use_cache_arg_head == NULL)
            fatal("out of memory building MIR use cache");
    }
    if (mir.next_value > mir_use_cache_count_capacity) {
        mir_use_cache_count_capacity = mir.next_value;
        mir_use_cache_count = (int *)realloc(mir_use_cache_count,
            (size_t)mir_use_cache_count_capacity *
                sizeof(*mir_use_cache_count));
        mir_use_cache_def_index = (int *)realloc(mir_use_cache_def_index,
            (size_t)mir_use_cache_count_capacity *
                sizeof(*mir_use_cache_def_index));
        if (mir_use_cache_count == NULL || mir_use_cache_def_index == NULL)
            fatal("out of memory building MIR use cache");
    }
    /* mir_call_uses_value/mir_value_use_count/mir_definition bounds-check
     * against these *_capacity high-water marks (so a stale answer for an
     * index beyond this function's own next_call_id/next_value is never
     * treated as out of range), so every reset here must clear the full
     * allocated capacity, not just this function's smaller count - a
     * function with fewer calls/values than an earlier one would otherwise
     * leave high indices holding a previous, unrelated function's cached
     * answers. This was found and reproduced via DCC_MIR_CACHE_VERIFY=1 on
     * a trivial zero-value helper compiled immediately after a
     * larger function. */
    for (i = 0; i < mir_use_cache_arg_head_capacity; ++i) {
        mir_use_cache_arg_head[i] = -1;
        mir_use_cache_arg_odd[i] = 0;
    }
    for (i = 0; i < mir_use_cache_count_capacity; ++i) {
        mir_use_cache_count[i] = 0;
        mir_use_cache_def_index[i] = -1;
    }
    for (i = 0; i < mir.count; ++i) {
        const struct MirInsn *insn = &mir.insns[i];
        mir_use_cache_phi_or_end[i] = -2;
        if (insn->src1 >= 0 && insn->src1 < mir.next_value)
            ++mir_use_cache_count[insn->src1];
        if (insn->src2 >= 0 && insn->src2 < mir.next_value)
            ++mir_use_cache_count[insn->src2];
        if (insn->dst >= 0 && insn->dst < mir.next_value &&
            mir_use_cache_def_index[insn->dst] < 0)
            mir_use_cache_def_index[insn->dst] = i;
        if (insn->opcode == MIR_ARG && insn->secondary_offset >= 0 &&
            insn->secondary_offset < mir.next_call_id) {
            int size = type_size(insn->type);
            mir_use_cache_arg_next[i] =
                mir_use_cache_arg_head[insn->secondary_offset];
            mir_use_cache_arg_head[insn->secondary_offset] = i;
            mir_use_cache_arg_odd[insn->secondary_offset] ^=
                (unsigned char)((type_is_struct_object(insn->type) && size > 1
                    ? size : (size == 4 ? 4 : 2)) & 1);
        }
    }
    /* mir_call_uses_value returns a boolean (does this call use value v at
     * all), so mir_value_use_count's contribution per call is 0 or 1, never
     * the raw number of matching MIR_ARGs - dedup each call's own arg bucket
     * before folding it into the per-value totals above. Bucket sizes are
     * argument counts (small), so the O(k^2) dedup is cheap. */
    for (i = 0; i < mir.count; ++i) {
        const struct MirInsn *insn = &mir.insns[i];
        int arg;

        if (insn->opcode != MIR_CALL && insn->opcode != MIR_CALL_AGGREGATE)
            continue;
        if (insn->secondary_offset < 0 ||
            insn->secondary_offset >= mir.next_call_id)
            continue;
        for (arg = mir_use_cache_arg_head[insn->secondary_offset]; arg >= 0;
             arg = mir_use_cache_arg_next[arg]) {
            int value = mir.insns[arg].src1;
            int earlier;
            int duplicate = 0;

            if (value < 0 || value >= mir.next_value)
                continue;
            for (earlier = mir_use_cache_arg_head[insn->secondary_offset];
                 earlier != arg; earlier = mir_use_cache_arg_next[earlier])
                if (mir.insns[earlier].src1 == value) {
                    duplicate = 1;
                    break;
                }
            if (!duplicate)
                ++mir_use_cache_count[value];
        }
    }
    mir_build_use_lists();
    mir_use_cache_dirty = 0;
}

int mir_first_phi_or_block_end(int successor)
{
    int result;

    if (!mir_use_cache_scope_active)
        return mir_first_phi_or_block_end_uncached(successor);
    if (successor < 0 || successor >= mir.count)
        return successor;
    mir_ensure_use_cache();
    if (mir_phi_index_dirty || mir_use_cache_phi_or_end[successor] == -2) {
        /* Compute all suffixes once. A leading label is transparent,
         * but the same label ends a scan that has seen an instruction.
         * Keep both answers while walking backwards so a long straight
         * block does not require a fresh forward scan at every edge. */
        int entry = mir.count;
        int interior = mir.count;
        int i;
        mir_phi_index_dirty = 0;
        for (i = mir.count - 1; i >= 0; --i) {
            int op = mir.insns[i].opcode;
            if (op == MIR_PHI || op == MIR_JUMP ||
                op == MIR_BRANCH_FALSE || op == MIR_RETURN)
                entry = interior = i;
            else if (op == MIR_LABEL)
                interior = i;
            else if (op != MIR_NOP)
                entry = interior;
            mir_use_cache_phi_or_end[i] = entry;
        }
    }
    result = mir_use_cache_phi_or_end[successor];
    if (mir_use_cache_verify_enabled() &&
        result != mir_first_phi_or_block_end_uncached(successor)) {
        fprintf(stderr,
                "; MIR CACHE MISMATCH mir_first_phi_or_block_end "
                "function=%s successor=%d cached=%d uncached=%d\n",
                mir.name, successor, result,
                mir_first_phi_or_block_end_uncached(successor));
        fatal("MIR use-cache mismatch");
    }
    return result;
}

int mir_next_phi_in_block(int block_start, int from)
{
    int instruction;
    int saw_instruction = 0;

    if (from < block_start)
        from = block_start;
    if (from == block_start && mir_use_cache_scope_active) {
        int first = mir_first_phi_or_block_end(block_start);
        return first >= 0 && first < mir.count &&
               mir.insns[first].opcode == MIR_PHI ? first : -1;
    }
    for (instruction = block_start;
         instruction >= 0 && instruction < mir.count;
         ++instruction) {
        int opcode = mir.insns[instruction].opcode;

        if (opcode == MIR_JUMP ||
            opcode == MIR_BRANCH_FALSE ||
            opcode == MIR_RETURN)
            return -1;
        if (opcode == MIR_LABEL) {
            if (saw_instruction)
                return -1;
            continue;
        }
        if (opcode == MIR_PHI) {
            saw_instruction = 1;
            if (instruction >= from)
                return instruction;
            continue;
        }
        if (opcode != MIR_NOP)
            saw_instruction = 1;
    }
    return -1;
}

static int mir_call_has_odd_argument_bytes_uncached(const struct MirInsn *call)
{
    int argument_bytes = 0;
    int instruction;

    if (call == NULL || call->opcode != MIR_CALL)
        return 0;
    for (instruction = 0; instruction < mir.count; ++instruction) {
        const struct MirInsn *arg = &mir.insns[instruction];
        int size;
        if (arg->opcode != MIR_ARG ||
            arg->secondary_offset != call->secondary_offset)
            continue;
        size = type_size(arg->type);
        argument_bytes += type_is_struct_object(arg->type) && size > 1
            ? size : (size == 4 ? 4 : 2);
    }
    return (argument_bytes & 1) != 0;
}

/* Argument layout is stable under the same scopes as the def-use index.
 * Fold its parity once per call id instead of scanning every instruction
 * for each backend query. Invalid ids retain the reference behavior. */
int mir_call_has_odd_argument_bytes(const struct MirInsn *call)
{
    int result;
    if (call == NULL || call->opcode != MIR_CALL)
        return 0;
    if (!mir_use_cache_scope_active || call->secondary_offset < 0 ||
        call->secondary_offset >= mir.next_call_id)
        return mir_call_has_odd_argument_bytes_uncached(call);
    mir_ensure_use_cache();
    result = mir_use_cache_arg_odd[call->secondary_offset];
    if (mir_use_cache_verify_enabled() &&
        result != mir_call_has_odd_argument_bytes_uncached(call))
        fatal("MIR call argument parity cache mismatch");
    return result;
}

static int mir_call_uses_value_uncached(const struct MirInsn *call, int value)
{
    int i;
    if (call->opcode != MIR_CALL && call->opcode != MIR_CALL_AGGREGATE)
        return 0;
    for (i = 0; i < mir.count; ++i)
        if (mir.insns[i].opcode == MIR_ARG &&
            mir.insns[i].secondary_offset == call->secondary_offset &&
            mir.insns[i].src1 == value)
            return 1;
    return 0;
}

int mir_call_uses_value(const struct MirInsn *call, int value)
{
    int arg;
    int result;

    if (call->opcode != MIR_CALL && call->opcode != MIR_CALL_AGGREGATE)
        return 0;
    if (!mir_use_cache_scope_active || call->secondary_offset < 0 || value < 0)
        return mir_call_uses_value_uncached(call, value);
    mir_ensure_use_cache();
    result = 0;
    if (call->secondary_offset < mir_use_cache_arg_head_capacity) {
        for (arg = mir_use_cache_arg_head[call->secondary_offset]; arg >= 0;
             arg = mir_use_cache_arg_next[arg])
            if (mir.insns[arg].src1 == value) {
                result = 1;
                break;
            }
    }
    if (mir_use_cache_verify_enabled() &&
        result != mir_call_uses_value_uncached(call, value)) {
        fprintf(stderr,
                "; MIR CACHE MISMATCH mir_call_uses_value function=%s "
                "call_index=%ld value=%d secondary_offset=%d cached=%d "
                "uncached=%d\n",
                mir.name, (long)(call - mir.insns), value,
                call->secondary_offset, result,
                mir_call_uses_value_uncached(call, value));
        fatal("MIR use-cache mismatch");
    }
    return result;
}

static int mir_next_use_uncached(int value, int after)
{
    int i;

    for (i = after < 0 ? 0 : after + 1; i < mir.count; ++i) {
        const struct MirInsn *insn = &mir.insns[i];
        if (insn->src1 == value || insn->src2 == value ||
            mir_call_uses_value(insn, value))
            return i;
    }
    return -1;
}

/* Smallest instruction index > after that uses value - as src1, src2, or
 * a call argument (mir_call_uses_value) - or -1 if none. Lets "every use of
 * v is shaped like X" predicates walk just v's uses,
 *     for (i = mir_next_use(v, -1); i >= 0; i = mir_next_use(v, i))
 * in the same ascending order a full-function scan for those same uses
 * visits them, instead of testing every instruction - one such scan per
 * value is the O(values * instructions) pattern that dominated backend
 * slot preparation and selection under the per-candidate cost policy.
 * Backed by the def-use cache's per-value use lists while its scope is
 * active (DCC_MIR_CACHE_VERIFY covers it); a plain scan otherwise. */
int mir_next_use(int value, int after)
{
    const int *list;
    int low;
    int high;
    int result;

    if (!mir_use_cache_scope_active || value < 0)
        return mir_next_use_uncached(value, after);
    mir_ensure_use_cache();
    result = -1;
    if (value < mir_use_cache_use_value_count) {
        list = mir_use_cache_use_list;
        low = mir_use_cache_use_start[value];
        high = mir_use_cache_use_start[value + 1];
        while (low < high) {
            int middle = low + (high - low) / 2;
            if (list[middle] <= after)
                low = middle + 1;
            else
                high = middle;
        }
        if (low < mir_use_cache_use_start[value + 1])
            result = list[low];
    }
    if (mir_use_cache_verify_enabled() &&
        result != mir_next_use_uncached(value, after)) {
        fprintf(stderr,
                "; MIR CACHE MISMATCH mir_next_use function=%s value=%d "
                "after=%d cached=%d uncached=%d\n",
                mir.name, value, after, result,
                mir_next_use_uncached(value, after));
        fatal("MIR use-cache mismatch");
    }
    return result;
}

static int mir_last_use_uncached(int value)
{
    int i;

    for (i = mir.count - 1; i >= 0; --i) {
        const struct MirInsn *insn = &mir.insns[i];
        if (insn->src1 == value || insn->src2 == value ||
            mir_call_uses_value(insn, value))
            return i;
    }
    return -1;
}

/* Largest instruction index using value (same use test as mir_next_use),
 * or -1 if none. */
int mir_last_use(int value)
{
    int result;

    if (!mir_use_cache_scope_active || value < 0)
        return mir_last_use_uncached(value);
    mir_ensure_use_cache();
    result = -1;
    if (value < mir_use_cache_use_value_count &&
        mir_use_cache_use_start[value + 1] > mir_use_cache_use_start[value])
        result = mir_use_cache_use_list[mir_use_cache_use_start[value + 1] - 1];
    if (mir_use_cache_verify_enabled() &&
        result != mir_last_use_uncached(value)) {
        fprintf(stderr,
                "; MIR CACHE MISMATCH mir_last_use function=%s value=%d "
                "cached=%d uncached=%d\n",
                mir.name, value, result, mir_last_use_uncached(value));
        fatal("MIR use-cache mismatch");
    }
    return result;
}

int mir_value_has_use(int value)
{
    return mir_next_use(value, -1) >= 0;
}

int mir_value_has_use_after(int value, int instruction)
{
    return mir_next_use(value, instruction) >= 0;
}

/* True if a value occupies `color` on both sides of this instruction.
 * Prefer the verifier's CFG-aware liveness so mutually exclusive branch
 * values do not cause unnecessary saves; the textual scan is retained for
 * callers that run before verification has persisted those matrices. */
int mir_home_color_live_across(int instruction, int color)
{
    int value;

    if (instruction >= 0 && instruction < mir.count &&
        mir.live_in != NULL && mir.live_out != NULL) {
        for (value = 0; value < mir.next_value; ++value)
            if (mir.allocation_colors[value] == color &&
                MIR_LIVE_TEST(mir.live_in, instruction, value) &&
                MIR_LIVE_TEST(mir.live_out, instruction, value))
                return 1;
        return 0;
    }

    for (value = 0; value < mir.next_value; ++value) {
        const struct MirInsn *definition;
        int def_index;

        if (mir.allocation_colors[value] != color)
            continue;
        definition = mir_definition(value);
        if (definition == NULL)
            continue;
        def_index = (int)(definition - mir.insns);
        if (def_index >= instruction)
            continue;
        if (mir_value_has_use_after(value, instruction))
            return 1;
    }
    return 0;
}

int mir_de_home_live_in(int instruction)
{
    int value;

    if (instruction < 0 || instruction >= mir.count ||
        mir.live_in == NULL)
        return 0;
    for (value = 0; value < mir.next_value; ++value)
        if ((mir.allocation_colors[value] == MIR_COLOR_DE ||
             mir.allocation_colors[value] == MIR_COLOR_HL_DE) &&
            MIR_LIVE_TEST(mir.live_in, instruction, value))
            return 1;
    return 0;
}

static int mir_value_use_count_reference(int value)
{
    int count = 0;
    int instruction;
    for (instruction = 0; instruction < mir.count; ++instruction) {
        const struct MirInsn *insn = &mir.insns[instruction];
        if (insn->src1 == value)
            ++count;
        if (insn->src2 == value)
            ++count;
        if (mir_call_uses_value_uncached(insn, value))
            ++count;
    }
    return count;
}

/* Mutation passes deliberately query outside the cache scope. Rebuild only
 * the call-membership information needed for this one value, so rewrites
 * made between queries are immediately visible. The old implementation
 * scanned the entire function again for every call, even if no argument
 * used this value: O(instructions * calls) per query. */
static int mir_value_use_count_uncached(int value)
{
    static unsigned *call_marks;
    static int call_capacity;
    static unsigned stamp;
    int count = 0;
    int instruction;

    if (mir.next_call_id > call_capacity) {
        unsigned *grown = (unsigned *)realloc(call_marks,
            (size_t)mir.next_call_id * sizeof(*grown));
        if (grown == NULL)
            fatal("out of memory counting MIR call uses");
        call_marks = grown;
        memset(call_marks + call_capacity, 0,
            (size_t)(mir.next_call_id - call_capacity) * sizeof(*call_marks));
        call_capacity = mir.next_call_id;
    }
    if (++stamp == 0) {
        if (call_capacity > 0)
            memset(call_marks, 0, (size_t)call_capacity * sizeof(*call_marks));
        ++stamp;
    }
    for (instruction = 0; instruction < mir.count; ++instruction) {
        const struct MirInsn *insn = &mir.insns[instruction];
        if (insn->src1 == value)
            ++count;
        if (insn->src2 == value)
            ++count;
        if (insn->opcode == MIR_ARG && insn->src1 == value) {
            if (insn->secondary_offset < 0 ||
                insn->secondary_offset >= mir.next_call_id)
                return mir_value_use_count_reference(value);
            call_marks[insn->secondary_offset] = stamp;
        }
    }
    for (instruction = 0; instruction < mir.count; ++instruction) {
        const struct MirInsn *insn = &mir.insns[instruction];
        if ((insn->opcode == MIR_CALL ||
             insn->opcode == MIR_CALL_AGGREGATE) &&
            insn->secondary_offset >= 0 &&
            insn->secondary_offset < mir.next_call_id &&
            call_marks[insn->secondary_offset] == stamp)
            ++count;
    }
    if (mir_use_cache_verify_enabled() &&
        count != mir_value_use_count_reference(value))
        fatal("MIR uncached use count mismatch");
    return count;
}

int mir_value_use_count(int value)
{
    int result;

    if (!mir_use_cache_scope_active || value < 0)
        return mir_value_use_count_uncached(value);
    mir_ensure_use_cache();
    result = value < mir_use_cache_count_capacity ?
        mir_use_cache_count[value] : 0;
    if (mir_use_cache_verify_enabled() &&
        result != mir_value_use_count_reference(value)) {
        fprintf(stderr,
                "; MIR CACHE MISMATCH mir_value_use_count function=%s "
                "value=%d cached=%d uncached=%d\n",
                mir.name, value, result, mir_value_use_count_reference(value));
        fatal("MIR use-cache mismatch");
    }
    return result;
}

static int mir_resolve_alias(const int *aliases, int value)
{
    int hops = 0;

    while (value >= 0 && aliases[value] >= 0 && aliases[value] != value &&
           hops++ < mir.next_value)
        value = aliases[value];
    return value;
}

static void mir_object_transfer(const struct MirInsn *insn,
                                const int *input, int *output)
{
    int object;

    memcpy(output, input, (size_t)mir.object_count * sizeof(*output));
    if ((insn->opcode == MIR_STORE || insn->opcode == MIR_PARAM ||
         insn->opcode == MIR_PHI) &&
        insn->object >= 0)
        output[insn->object] =
            insn->opcode == MIR_STORE ? insn->src1 : insn->dst;
    else if ((insn->opcode == MIR_VA_START || insn->opcode == MIR_VA_END ||
              insn->opcode == MIR_VA_ARG) && insn->object >= 0)
        output[insn->object] = MIR_OBJECT_UNDEFINED;
    else if (insn->opcode == MIR_OPAQUE)
        for (object = 0; object < mir.object_count; ++object)
            output[object] = MIR_OBJECT_UNDEFINED;
}

static int mir_block_start_for_instruction(int instruction)
{
    int start = instruction;

    while (start > 0) {
        int previous_opcode;
        if (mir.insns[start].opcode == MIR_LABEL)
            break;
        previous_opcode = mir.insns[start - 1].opcode;
        if (previous_opcode == MIR_JUMP ||
            previous_opcode == MIR_BRANCH_FALSE ||
            previous_opcode == MIR_RETURN)
            break;
        --start;
    }
    return start;
}

int mir_phi_physical_start(int phi_instruction)
{
    if (phi_instruction < 0 || phi_instruction >= mir.count ||
        mir.insns[phi_instruction].opcode != MIR_PHI)
        return phi_instruction;
    return mir_block_start_for_instruction(phi_instruction);
}

static int mir_try_make_object_phi(int instruction, int object,
                                   const int *out_state,
                                   const unsigned char *reachable,
                                   const int *predecessor_offsets,
                                   const int *predecessors)
{
    int block_start = mir_block_start_for_instruction(instruction);
    int predecessor_values[2];
    int predecessor_labels[2];
    int predecessor_count = 0;
    int predecessor_index;
    struct MirInsn *load;
    int phi_report = getenv("DCC_MIR_PHI_REPORT") != NULL;

    /* Phi association uses labels, so decline unlabeled fallthrough blocks
     * rather than inventing an imprecise edge identity. */
    if (block_start < 0 || block_start >= mir.count ||
        mir.insns[block_start].opcode != MIR_LABEL) {
        if (phi_report)
            fprintf(stderr,
                    "; MIR phi miss function=%s insn=%d object=%s "
                    "reason=unlabeled-block block-start=%d\n",
                    mir.name, instruction, mir.objects[object].name,
                    block_start);
        return 0;
    }
    for (predecessor_index = predecessor_offsets[block_start];
         predecessor_index < predecessor_offsets[block_start + 1];
         ++predecessor_index) {
        int predecessor = predecessors[predecessor_index];
        int value;
        int label;
        if (!reachable[predecessor] ||
            (predecessor_index > predecessor_offsets[block_start] &&
             predecessors[predecessor_index - 1] == predecessor))
            continue;
        if (predecessor_count >= 2) {
            if (phi_report)
                fprintf(stderr,
                        "; MIR phi miss function=%s insn=%d object=%s "
                        "reason=too-many-predecessors\n",
                        mir.name, instruction, mir.objects[object].name);
            return 0;
        }
        value = out_state[(size_t)predecessor * mir.object_count + object];
        label = mir_block_label_before(predecessor);
        if (value < 0 || label < 0) {
            if (phi_report)
                fprintf(stderr,
                        "; MIR phi miss function=%s insn=%d object=%s "
                        "reason=predecessor-unresolved predecessor=%d "
                        "value=%d label=%d\n",
                        mir.name, instruction, mir.objects[object].name,
                        predecessor, value, label);
            return 0;
        }
        predecessor_values[predecessor_count] = value;
        predecessor_labels[predecessor_count] = label;
        ++predecessor_count;
    }
    if (predecessor_count != 2) {
        if (phi_report)
            fprintf(stderr,
                    "; MIR phi miss function=%s insn=%d object=%s "
                    "reason=insufficient-predecessors count=%d\n",
                    mir.name, instruction, mir.objects[object].name,
                    predecessor_count);
        return 0;
    }
    if (predecessor_values[0] == predecessor_values[1]) {
        if (phi_report)
            fprintf(stderr,
                    "; MIR phi miss function=%s insn=%d object=%s "
                    "reason=already-identical value=%d\n",
                    mir.name, instruction, mir.objects[object].name,
                    predecessor_values[0]);
        return 0;
    }
    load = &mir.insns[instruction];
    load->opcode = MIR_PHI;
    load->src1 = predecessor_values[0];
    load->src2 = predecessor_values[1];
    load->phi_pred1 = predecessor_labels[0];
    load->phi_pred2 = predecessor_labels[1];
    load->object = object;
    if (phi_report)
        fprintf(stderr,
                "; MIR phi hit function=%s insn=%d object=%s dst=%d "
                "pred1=v%d@L%d pred2=v%d@L%d\n",
                mir.name, instruction, mir.objects[object].name, load->dst,
                predecessor_values[0], predecessor_labels[0],
                predecessor_values[1], predecessor_labels[1]);
    return 1;
}

static int mir_is_profiled_boolean_reachable_join(void)
{
    int calls = 0;
    int instruction;

    if (mir_boolean_phi_branch_simplification_count() <= 0 ||
        (mir.return_type & 15) != TYPE_INT ||
        mir_cfg_block_count() != 14 || mir.local_bytes != 2)
        return 0;
    for (instruction = 0; instruction < mir.count; ++instruction)
        if (mir.insns[instruction].opcode == MIR_CALL ||
            mir.insns[instruction].opcode == MIR_CALL_AGGREGATE)
            ++calls;
    return calls == 10;
}

/* Whether a load of a typed object, about to be replaced by an untyped
 * stored value, must keep the load's type: a byte load narrows what the
 * store truncated from an arithmetic result, and a word one feeds a
 * widening, explicit or an argument's. */
static int mir_untyped_value_widened_as(int value, const struct MirInsn *load)
{
    const struct MirInsn *definition = mir_definition(value);
    int i;

    if (definition == NULL || definition->type != 0 || load->type == 0 ||
        type_ptr_depth(load->type) != 0 || type_is_float(load->type) ||
        type_is_struct_object(load->type) ||
        (type_size(load->type) != 1 && type_size(load->type) != 2))
        return 0;
    if (type_size(load->type) == 1)
        return definition->opcode == MIR_BINARY &&
               definition->immediate != '<' &&
               definition->immediate != '>' &&
               definition->immediate != TOK_LE &&
               definition->immediate != TOK_GE &&
               definition->immediate != TOK_EQ &&
               definition->immediate != TOK_NE;
    for (i = 0; i < mir.count; ++i)
        if (mir.insns[i].src1 == load->dst &&
            (mir.insns[i].opcode == MIR_ARG ||
             (mir.insns[i].opcode == MIR_UNARY &&
              mir.insns[i].immediate == 0 &&
              (type_size(mir.insns[i].type) > 2 ||
               type_is_float(mir.insns[i].type)))))
            return 1;
    return 0;
}

/* The 4-byte operation type a forwarded 1- or 2-byte load must be widened
 * to when it is used only as an operand of such operations, which lowering
 * could not convert for when the object was a nested-block local, and the
 * forwarded value reinterprets the sign of what it converts: widening reads
 * through such a conversion, so `{ int t = 255; t *= 256u; g = t | 255UL; }`
 * zero-extended the unsigned product instead of sign-extending t; 0
 * otherwise. */
static int mir_forwarded_load_widened_type(const struct MirInsn *load,
                                           const struct MirInsn *source)
{
    const struct MirInsn *converted;
    int operation_type = 0;
    int use_index;

    if (source == NULL || source->opcode != MIR_UNARY ||
        source->immediate != 0 || source->type == 0 ||
        type_ptr_depth(source->type) != 0 || type_is_float(source->type) ||
        type_ptr_depth(load->type) != 0 || type_is_float(load->type) ||
        (type_size(load->type) != 1 && type_size(load->type) != 2) ||
        /* Widening the stored value stands for widening the object only
         * when the two agree: `unsigned short u = (i = -1);` stores an int. */
        type_size(source->type) != type_size(load->type) ||
        (source->type & TYPE_UNSIGNED) != (load->type & TYPE_UNSIGNED))
        return 0;
    converted = mir_definition(source->src1);
    if (converted == NULL || converted->type == 0 ||
        type_ptr_depth(converted->type) != 0 ||
        type_is_float(converted->type) ||
        type_size(converted->type) != type_size(source->type) ||
        (converted->type & TYPE_UNSIGNED) == (source->type & TYPE_UNSIGNED))
        return 0;
    for (use_index = mir_next_use(load->dst, -1); use_index >= 0;
         use_index = mir_next_use(load->dst, use_index)) {
        const struct MirInsn *use = &mir.insns[use_index];

        if (use->opcode != MIR_BINARY ||
            type_size(use->secondary_offset) != 4 ||
            type_ptr_depth(use->secondary_offset) != 0 ||
            type_is_float(use->secondary_offset) ||
            (use->src2 == load->dst &&
             (use->immediate == TOK_SHL || use->immediate == TOK_SHR)) ||
            (operation_type != 0 && use->secondary_offset != operation_type))
            return 0;
        operation_type = use->secondary_offset;
    }
    return operation_type;
}

/* The extended value a forwarded negative narrow constant must have when
 * the load it replaces is used only as an operand of a 4-byte operation,
 * which lowering could not convert for when the object was a nested-block
 * local (`{ int k = -1; a &= k; }`); 0 otherwise. Other constants already
 * read the same in either width and keep the forwarded shape. */
static int mir_forwarded_constant_widened(const struct MirInsn *load,
                                          const struct MirInsn *constant,
                                          long *widened, int *operation_type)
{
    const struct MirInsn *use;
    int use_index;
    unsigned long bits;
    int bytes;

    if (constant == NULL || constant->opcode != MIR_CONST ||
        constant->type == 0 || type_is_float(constant->type) ||
        type_ptr_depth(constant->type) != 0 ||
        mir_value_use_count(load->dst) != 1)
        return 0;
    bytes = type_size(constant->type);
    if (bytes != 1 && bytes != 2)
        return 0;
    use_index = mir_next_use(load->dst, -1);
    if (use_index < 0)
        return 0;
    use = &mir.insns[use_index];
    if (use->opcode != MIR_BINARY ||
        type_size(use->secondary_offset) != 4 ||
        type_ptr_depth(use->secondary_offset) != 0 ||
        type_is_float(use->secondary_offset) ||
        (use->src2 == load->dst &&
         (use->immediate == TOK_SHL || use->immediate == TOK_SHR)))
        return 0;
    bits = (unsigned long)constant->immediate &
           (bytes == 1 ? 0xffUL : 0xffffUL);
    if ((constant->type & TYPE_UNSIGNED) != 0 ||
        (bits & (bytes == 1 ? 0x80UL : 0x8000UL)) == 0)
        return 0;
    /* The loaded object's type, not the stored constant's, decides the
     * extension: `unsigned short u = -1;` reads back as 0xffff. */
    if ((load->type & TYPE_UNSIGNED) == 0 ||
        type_size(load->type) != bytes)
        bits |= ~(bytes == 1 ? 0xffUL : 0xffffUL);
    *widened = (long)(bits & 0xffffffffUL);
    *operation_type = use->secondary_offset;
    return 1;
}

static int mir_object_value_is_defined_at_or_after(int value, int instruction)
{
    const struct MirInsn *definition = mir_definition(value);

    return definition != NULL && definition >= &mir.insns[instruction];
}

static int mir_value_is_untyped_boolean(int value, int depth)
{
    const struct MirInsn *source;

    if (depth >= 16 || (source = mir_definition(value)) == NULL ||
        source->type != 0)
        return 0;
    if (source->opcode == MIR_CONST)
        return source->immediate == 0 || source->immediate == 1;
    return source->opcode == MIR_PHI &&
           mir_value_is_untyped_boolean(source->src1, depth + 1) &&
           mir_value_is_untyped_boolean(source->src2, depth + 1);
}

/* A merge phi replaces an ambiguous output with a fresh value. Follow
 * that change through single-predecessor paths until a store kills it or
 * a join stays ambiguous because another edge carries a distinct value.
 * A concrete edge cannot depend on the old ambiguous output without an
 * intervening definition. For other joins or backedges, abandon the scratch
 * states and let the caller solve the graph again from scratch. */
static int mir_propagate_merge_phi(int phi, int *inputs, int *outputs,
                                   const int *offsets, const int *preds,
                                   const unsigned char *reachable, int *work)
{
    int object = mir.insns[phi].object;
    int value = mir.insns[phi].dst;
    size_t slot = (size_t)phi * mir.object_count + object;
    int pending = 0;

    if (!reachable[phi] || outputs[slot] != MIR_OBJECT_AMBIGUOUS)
        return 0;
    outputs[slot] = value;
    work[pending++] = phi;
    while (pending) {
        int i = work[--pending];
        int edge;

        for (edge = 0; edge < mir.insns[i].successor_count; ++edge) {
            int target = mir.insns[i].successors[edge];
            int first, other, incoming;

            if (target <= i || target >= mir.count || !reachable[target])
                return 0;
            first = offsets[target];
            slot = (size_t)target * mir.object_count + object;
            if (inputs[slot] != MIR_OBJECT_AMBIGUOUS)
                return 0;
            if (offsets[target + 1] - first != 1) {
                if (offsets[target + 1] - first != 2)
                    return 0;
                other = preds[first] == i ? preds[first + 1] : preds[first];
                incoming = outputs[(size_t)other * mir.object_count + object];
                if (!reachable[other] || incoming < 0 || incoming == value)
                    return 0;
                continue;
            }
            inputs[slot] = value;
            if (outputs[slot] != MIR_OBJECT_AMBIGUOUS)
                continue;
            /* Only pass-through instructions can still be ambiguous. */
            outputs[slot] = value;
            work[pending++] = target;
        }
    }
    return 1;
}

/* Folding a load or merge to NOP preserves both source fields. Retire
 * just its SSA definition until the final alias rewrite changes uses.
 * Other indexes keyed by the mutation generation must still expire. */
static void mir_retire_promoted_definition(struct MirInsn *insn)
{
    if (!mir_use_cache_dirty && insn->dst >= 0 && insn->dst < mir.next_value)
        mir_use_cache_def_index[insn->dst] = -1;
    insn->opcode = MIR_NOP;
    insn->dst = -1;
    mir_phi_index_dirty = 1;
    ++mir_use_cache_generation;
}

/* Promote agreeing reaching definitions or construct a two-predecessor PHI.
 * Undefined entry values and unresolved joins remain memory operations. */
static int mir_promote_objects(void)
{
    size_t state_count;
    int *in_state;
    int *out_state;
    int *next_state;
    int *aliases;
    int *predecessor_offsets;
    int *predecessors;
    unsigned char *reachable;
    int changed;
    int promoted = 0;
    int inserted_phi = 0;
    int *work = NULL;
    int can_propagate = 1;
    struct MergeValue {
        int definition_plus_one;
        int used;
    } *values = NULL;
    int saved_scope = mir_use_cache_scope_active;
    int i;

    if (mir.object_count == 0 || mir.count == 0)
        return 0;
    state_count = (size_t)mir.count * mir.object_count;
    in_state = (int *)malloc(state_count * sizeof(*in_state));
    out_state = (int *)malloc(state_count * sizeof(*out_state));
    next_state = (int *)malloc((size_t)mir.object_count * sizeof(*next_state));
    aliases = (int *)malloc((size_t)mir.next_value * sizeof(*aliases));
    predecessor_offsets = (int *)calloc(
        (size_t)(mir.count + 1), sizeof(*predecessor_offsets));
    predecessors = NULL;
    reachable = (unsigned char *)calloc((size_t)mir.count, 1);
    if (in_state == NULL || out_state == NULL || next_state == NULL ||
        aliases == NULL || predecessor_offsets == NULL || reachable == NULL)
        fatal("out of memory promoting MIR objects");
    for (i = 0; i < mir.count; ++i) {
        int successor;
        for (successor = 0; successor < mir.insns[i].successor_count;
             ++successor) {
            int target = mir.insns[i].successors[successor];
            if (target >= 0 && target < mir.count)
                ++predecessor_offsets[target + 1];
        }
    }
    for (i = 1; i <= mir.count; ++i)
        predecessor_offsets[i] += predecessor_offsets[i - 1];
    if (predecessor_offsets[mir.count] != 0) {
        int *next_predecessor = (int *)malloc(
            (size_t)mir.count * sizeof(*next_predecessor));
        predecessors = (int *)malloc(
            (size_t)predecessor_offsets[mir.count] * sizeof(*predecessors));
        if (next_predecessor == NULL || predecessors == NULL)
            fatal("out of memory indexing MIR predecessors");
        memcpy(next_predecessor, predecessor_offsets,
               (size_t)mir.count * sizeof(*next_predecessor));
        for (i = 0; i < mir.count; ++i) {
            int successor;
            for (successor = 0; successor < mir.insns[i].successor_count;
                 ++successor) {
                int target = mir.insns[i].successors[successor];
                if (target >= 0 && target < mir.count)
                    predecessors[next_predecessor[target]++] = i;
            }
        }
        free(next_predecessor);
    }
    if (mir_is_profiled_boolean_reachable_join()) {
        reachable[0] = 1;
        do {
            changed = 0;
            for (i = 0; i < mir.count; ++i) {
                int successor;
                if (!reachable[i])
                    continue;
                for (successor = 0;
                     successor < mir.insns[i].successor_count;
                     ++successor) {
                    int target = mir.insns[i].successors[successor];
                    if (target >= 0 && target < mir.count &&
                        !reachable[target]) {
                        reachable[target] = 1;
                        changed = 1;
                    }
                }
            }
        } while (changed);
    } else {
        memset(reachable, 1, (size_t)mir.count);
    }
    for (i = 0; i < (int)state_count; ++i) {
        in_state[i] = MIR_OBJECT_UNREACHED;
        out_state[i] = MIR_OBJECT_UNREACHED;
    }
    for (i = 0; i < mir.object_count; ++i)
        in_state[i] = MIR_OBJECT_UNDEFINED;
    for (i = 0; i < mir.next_value; ++i)
        aliases[i] = -1;

    do {
        changed = 0;
        for (i = 0; i < mir.count; ++i) {
            int *input = &in_state[(size_t)i * mir.object_count];
            int *output = &out_state[(size_t)i * mir.object_count];
            int object;

            if (!reachable[i])
                continue;
            if (i > 0) {
                int predecessor_count = 0;
                int predecessor_index;
                for (predecessor_index = predecessor_offsets[i];
                     predecessor_index < predecessor_offsets[i + 1];
                     ++predecessor_index) {
                    int predecessor = predecessors[predecessor_index];
                    if (!reachable[predecessor])
                        continue;
                    if (predecessor_count == 0) {
                            memcpy(next_state,
                                   &out_state[(size_t)predecessor * mir.object_count],
                                   (size_t)mir.object_count * sizeof(*next_state));
                    } else {
                            int *predecessor_out =
                                &out_state[(size_t)predecessor * mir.object_count];
                            for (object = 0; object < mir.object_count; ++object) {
                                if (next_state[object] == MIR_OBJECT_UNREACHED)
                                    next_state[object] = predecessor_out[object];
                                else if (predecessor_out[object] ==
                                         MIR_OBJECT_UNREACHED)
                                    continue;
                                else if (next_state[object] !=
                                         predecessor_out[object])
                                    next_state[object] = MIR_OBJECT_AMBIGUOUS;
                            }
                    }
                    ++predecessor_count;
                }
                if (predecessor_count == 0)
                    for (object = 0; object < mir.object_count; ++object)
                        next_state[object] = MIR_OBJECT_UNDEFINED;
                if (memcmp(input, next_state,
                           (size_t)mir.object_count * sizeof(*input)) != 0) {
                    memcpy(input, next_state,
                           (size_t)mir.object_count * sizeof(*input));
                    changed = 1;
                }
            }
            mir_object_transfer(&mir.insns[i], input, next_state);
            if (memcmp(output, next_state,
                       (size_t)mir.object_count * sizeof(*output)) != 0) {
                memcpy(output, next_state,
                       (size_t)mir.object_count * sizeof(*output));
                changed = 1;
            }
        }
    } while (changed);

    mir_use_cache_scope_active = 1;
    for (i = 0; i < mir.count; ++i) {
        struct MirInsn *insn = &mir.insns[i];
        int reaching;

        if (insn->opcode != MIR_OBJECT_MERGE || insn->object < 0)
            continue;
        /* Snapshot original uses and definition positions. Inserting
         * a phi invalidates the general cache but moves no definitions. */
        if (values == NULL) {
            int j;

            values = (struct MergeValue *)calloc((size_t)mir.next_value,
                                                sizeof(*values));
            if (values == NULL)
                fatal("out of memory indexing MIR merges");
            for (j = 0; j < mir.count; ++j) {
                const struct MirInsn *def = &mir.insns[j];
                if (def->dst >= 0 && !values[def->dst].definition_plus_one)
                    values[def->dst].definition_plus_one = j + 1;
                if (def->src1 >= 0)
                    values[def->src1].used = 1;
                if (def->src2 >= 0)
                    values[def->src2].used = 1;
            }
        }
        reaching = in_state[(size_t)i * mir.object_count + insn->object];
        /* A value learned only from a loop backedge does not dominate an
         * earlier use in the loop.  The entry path may still carry the object
         * in memory even when the fixed-point state collapsed UNREACHED into
         * the backedge value (GCC torture 961004-1). */
        if (reaching >= 0 &&
            values[reaching].definition_plus_one > i)
            reaching = MIR_OBJECT_AMBIGUOUS;
        if (reaching == MIR_OBJECT_AMBIGUOUS &&
            mir_try_make_object_phi(
                i, insn->object, out_state, reachable,
                predecessor_offsets, predecessors)) {
            mir_invalidate_use_cache();
            if (can_propagate) {
                if (work == NULL) {
                    work = (int *)malloc((size_t)mir.count * sizeof(*work));
                    if (work == NULL)
                        fatal("out of memory propagating MIR phi");
                }
                if (mir_propagate_merge_phi(i, in_state, out_state,
                                            predecessor_offsets, predecessors,
                                            reachable, work))
                    continue;
            }
            inserted_phi = 1;
            break;
        }
        /* Restart if a pending alias could change a later use.
         * Newly added phi inputs come from stores (already counted),
         * parameters or other phis, never from an unused merge. */
        if (values[insn->dst].used)
            can_propagate = 0;
        values[insn->dst].definition_plus_one = 0;
        if (reaching >= 0)
            aliases[insn->dst] = mir_resolve_alias(aliases, reaching);
        mir_retire_promoted_definition(insn);
    }
    if (!inserted_phi) {
        for (i = 0; i < mir.count; ++i) {
            struct MirInsn *insn = &mir.insns[i];
            int reaching;

            if (insn->opcode != MIR_LOAD || insn->object < 0)
                continue;
            reaching = in_state[(size_t)i * mir.object_count + insn->object];
            if (reaching >= 0 &&
                mir_object_value_is_defined_at_or_after(reaching, i))
                reaching = MIR_OBJECT_AMBIGUOUS;
            if (reaching == MIR_OBJECT_AMBIGUOUS &&
                mir_try_make_object_phi(
                    i, insn->object, out_state, reachable,
                    predecessor_offsets, predecessors)) {
                inserted_phi = 1;
                break;
            }
            if (reaching < 0 && getenv("DCC_MIR_OBJECT_REPORT") != NULL)
                fprintf(stderr,
                        "; MIR object unresolved function=%s insn=%d object=%s "
                        "state=%d block-start=%d\n",
                        mir.name, i, mir.objects[insn->object].name, reaching,
                        mir_block_start_for_instruction(i));
            if (reaching < 0)
                continue;
            reaching = mir_resolve_alias(aliases, reaching);
            {
                struct MirInsn *source =
                    (struct MirInsn *)mir_definition(reaching);
                int size = type_size(insn->type);
                long widened_constant;
                int widened_type;
                unsigned long sign_bit = size == 2
                    ? 0x8000UL : 0x80000000UL;

                /* Forwarding happens after conversion repair. A 0/1 phi
                 * fits either byte interpretation, but must retain a type
                 * when it replaces the source of an existing wide cast. */
                if (source != NULL && source->opcode == MIR_PHI &&
                    source->type == 0 && size == 1 &&
                    type_ptr_depth(insn->type) == 0 &&
                    mir_value_has_signedness_use(insn->dst, TYPE_INT, 0, 0) &&
                    mir_value_is_untyped_boolean(reaching, 0))
                    source->type = insn->type;

                if (mir_forwarded_constant_widened(
                        insn, source, &widened_constant,
                        &widened_type)) {
                    insn->opcode = MIR_CONST;
                    insn->type = widened_type;
                    insn->immediate = widened_constant;
                    insn->src1 = -1;
                    insn->object = -1;
                    insn->memory_size = 0;
                    insn->name[0] = 0;
                    mir_invalidate_use_cache();
                    ++promoted;
                    continue;
                }
                /* A nested-block local's update (`--t`) was built untyped;
                 * C computed it in the promoted type of what it is stored
                 * to. Say so, or a widening of its forwarded value reads
                 * it as unsigned (`4294967249UL < t` with short t == -1). */
                if (source != NULL && source->opcode == MIR_BINARY &&
                    source->type == 0 && size == 2 &&
                    type_ptr_depth(insn->type) == 0 &&
                    !type_is_float(insn->type) &&
                    source->immediate != '<' && source->immediate != '>' &&
                    source->immediate != TOK_LE &&
                    source->immediate != TOK_GE &&
                    source->immediate != TOK_EQ &&
                    source->immediate != TOK_NE) {
                    source->type = promote_int_type(insn->type);
                }
                widened_type = mir_forwarded_load_widened_type(insn, source);
                if (widened_type != 0) {
                    insn->opcode = MIR_UNARY;
                    insn->type = widened_type;
                    insn->src1 = reaching;
                    insn->immediate = 0;
                    insn->object = -1;
                    insn->memory_size = 0;
                    insn->name[0] = 0;
                    mir_invalidate_use_cache();
                    ++promoted;
                    continue;
                }
                if (mir_untyped_value_widened_as(reaching, insn)) {
                    /* The stored value was built untyped (a nested-block
                     * local's update); a widening needs the load's type. */
                    insn->opcode = MIR_UNARY;
                    insn->src1 = reaching;
                    insn->immediate = 0;
                    insn->object = -1;
                    insn->memory_size = 0;
                    mir_invalidate_use_cache();
                    ++promoted;
                    continue;
                }
                if (source != NULL && source->type != insn->type &&
                    (size == 2 || size == 4) &&
                    type_size(source->type) == size &&
                    type_ptr_depth(source->type) == 0 &&
                    type_ptr_depth(insn->type) == 0 &&
                    !type_is_float(source->type) &&
                    !type_is_float(insn->type) &&
                    mir_value_has_signedness_use(
                        insn->dst, insn->type, 0,
                        source->opcode == MIR_CONST &&
                        ((unsigned long)source->immediate & sign_bit) == 0)) {
                    /* Reusing bits is not reusing their interpretation. Keep
                     * the declared type at a signedness-observing SSA read. */
                    insn->opcode = MIR_UNARY;
                    insn->src1 = reaching;
                    insn->immediate = 0;
                    insn->object = -1;
                    insn->memory_size = 0;
                    mir_invalidate_use_cache();
                    ++promoted;
                    continue;
                }
            }
            aliases[insn->dst] = reaching;
            mir_retire_promoted_definition(insn);
            ++promoted;
        }
    }
    for (i = 0; i < mir.count; ++i) {
        struct MirInsn *insn = &mir.insns[i];
        if (insn->src1 >= 0)
            insn->src1 = mir_resolve_alias(aliases, insn->src1);
        if (insn->src2 >= 0)
            insn->src2 = mir_resolve_alias(aliases, insn->src2);
    }

    mir_use_cache_scope_active = saved_scope;
    free(values);
    free(work);
    free(aliases);
    free(predecessors);
    free(predecessor_offsets);
    free(reachable);
    free(next_state);
    free(out_state);
    free(in_state);
    mir_invalidate_use_cache();
    /* Negative encoding asks the caller to rerun dataflow after the inserted
     * phi: -(N+1) preserves how many ordinary loads were already folded. */
    return inserted_phi ? -(promoted + 1) : promoted;
}

struct MirAllocationSummary {
    int colors[MIR_COLOR_COUNT]; /* HL, DE, BC, IY, (reserved) HL:DE, BC:IY */
    int spills;
    int cross_call_values;
    int opaque_crossing_values;
    int fixed_moves;
    int operand_moves;
    int phi_moves;
};

static int mir_fixed_color_for_definition(const struct MirInsn *insn)
{
    if (insn->dst < 0)
        return -1;
    switch (insn->opcode) {
    case MIR_CALL:
    case MIR_CALL_AGGREGATE:
    case MIR_BINARY:
    case MIR_UNARY:
    case MIR_INDEX_LOAD:
    case MIR_VLA_SIZE:
    case MIR_INDEX_ADDRESS:
    case MIR_MEMBER_ADDRESS:
    case MIR_LOAD_INDIRECT:
    case MIR_VA_ARG:
        /* Current Z80 contracts return expression/call results in HL. A later
         * instruction selector may relax some arithmetic operations, but the
         * allocation simulation must not assume that work has happened. */
        return MIR_COLOR_HL;
    default:
        return -1;
    }
}

struct MirInterferenceGraph {
    int **neighbors;
    int *counts;
    int *capacities;
};

static void mir_add_interference_edge(struct MirInterferenceGraph *graph,
                                      int left, int right)
{
    int side;

    if (left == right)
        return;
    for (side = 0; side < graph->counts[left]; ++side)
        if (graph->neighbors[left][side] == right)
            return;
    if (graph->counts[left] == graph->capacities[left]) {
        int capacity = graph->capacities[left]
            ? graph->capacities[left] * 2 : 4;
        int *neighbors = (int *)realloc(
            graph->neighbors[left], (size_t)capacity * sizeof(*neighbors));
        if (neighbors == NULL)
            fatal("out of memory growing MIR interference");
        graph->neighbors[left] = neighbors;
        graph->capacities[left] = capacity;
    }
    if (graph->counts[right] == graph->capacities[right]) {
        int capacity = graph->capacities[right]
            ? graph->capacities[right] * 2 : 4;
        int *neighbors = (int *)realloc(
            graph->neighbors[right], (size_t)capacity * sizeof(*neighbors));
        if (neighbors == NULL)
            fatal("out of memory growing MIR interference");
        graph->neighbors[right] = neighbors;
        graph->capacities[right] = capacity;
    }
    graph->neighbors[left][graph->counts[left]++] = right;
    graph->neighbors[right][graph->counts[right]++] = left;
}

/* Compacts a dense value_count-wide liveness bitmap into the list of live
 * value indices, returning how many are live. Liveness sets are typically
 * sparse relative to value_count, so every consumer below walks this list
 * instead of re-scanning the full bitmap. */
static int mir_compact_live_set(const MirLiveWord *live, int value_count,
                                int *live_list)
{
    size_t words = MIR_LIVE_ROW_WORDS(value_count);
    size_t word;
    int count = 0;

    for (word = 0; word < words; ++word) {
        MirLiveWord bits = live[word];
        int value = (int)(word * 64);

        for (; bits != 0; bits >>= 1, ++value)
            if (bits & 1)
                live_list[count++] = value;
    }
    return count;
}

/* The previous set is already a clique in this graph. Only pairs
 * containing a newly live value can add edges. This holds even across
 * control-flow boundaries: we only rely on the edges already inserted. */
static void mir_add_live_set_interference(struct MirInterferenceGraph *graph,
                                          const int *live_list, int live_count,
                                          const MirLiveWord *previous)
{
    int left;

    for (left = 0; left < live_count; ++left) {
        int lv = live_list[left];
        int right;

        if (previous && MIR_LIVE_ROW_TEST(previous, lv))
            continue;
        for (right = 0; right < live_count; ++right) {
            int rv = live_list[right];
            /* Visit pairs of new values only in ascending order. */
            if (right > left || (previous && MIR_LIVE_ROW_TEST(previous, rv)))
                mir_add_interference_edge(graph, lv, rv);
        }
    }
}

static void mir_add_definition_live_out_interference(
    struct MirInterferenceGraph *graph, int value_count,
    const struct MirInsn *insn, const int *live_out_list, int live_out_count)
{
    int i;

    if (insn->dst < 0 || insn->dst >= value_count ||
        insn->opcode == MIR_NOP)
        return;
    for (i = 0; i < live_out_count; ++i) {
        int value = live_out_list[i];

        if (value == insn->dst)
            continue;
        mir_add_interference_edge(graph, insn->dst, value);
    }
}

/* Greedy upper-bound allocation over MIR values. This does NOT emit code and
 * does not yet model instruction-specific register constraints (HL result
 * conventions, DE address formation, byte halves). It answers the preceding
 * architectural question: with exact MIR liveness, is global pressure itself
 * low enough for the Z80's three caller-saved pairs plus callee-saved IY?
 *
 * Values live across a call may use only IY. Values live across an opaque
 * barrier are forced to spill. Everything else prefers HL, DE, BC, then IY.
 * Order is descending interference degree, with call-crossing values first. */
static int mir_color_shares_slot(int left, int right)
{
    /* Reserved wide pair-colors (mir-migration-plan-to-100pct.md Item 20)
     * occupy two adjacent single-register slots simultaneously; every
     * other color occupies exactly its own slot. This generalizes the
     * old `left == right` check to slot-overlap so a scalar value can
     * never share a physical register with a wide value's pair, while
     * reducing to the exact old behavior when neither side is a wide
     * color (each singleton footprint only overlaps itself). */
    if (left == right)
        return 1;
    if (left == MIR_COLOR_HL_DE || right == MIR_COLOR_HL_DE) {
        int other = (left == MIR_COLOR_HL_DE) ? right : left;
        if (other == MIR_COLOR_HL || other == MIR_COLOR_DE)
            return 1;
    }
    if (left == MIR_COLOR_BC_IY || right == MIR_COLOR_BC_IY) {
        int other = (left == MIR_COLOR_BC_IY) ? right : left;
        if (other == MIR_COLOR_BC || other == MIR_COLOR_IY)
            return 1;
    }
    return 0;
}

static int mir_instruction_clobbers_caller_registers(
    const struct MirInsn *insn)
{
    return insn != NULL &&
           (insn->opcode == MIR_CALL ||
            insn->opcode == MIR_CALL_AGGREGATE ||
            (insn->opcode == MIR_BINARY &&
             (insn->immediate == '/' || insn->immediate == '%')));
}

static int mir_late_phi_value_crosses_instruction(
    int value, int instruction)
{
    const struct MirInsn *definition = mir_definition(value);
    int definition_index;

    if (definition == NULL || definition->opcode != MIR_PHI)
        return 0;
    definition_index = (int)(definition - mir.insns);
    return instruction >= mir_phi_physical_start(definition_index) &&
           instruction < definition_index;
}

static int mir_late_phi_call_can_be_guarded(
    int value, int instruction)
{
    const struct MirInsn *insn = &mir.insns[instruction];

    return mir_late_phi_value_crosses_instruction(value, instruction) &&
           insn->opcode == MIR_CALL &&
           type_ptr_depth(insn->type) == 0 &&
           (insn->type & 15) == TYPE_VOID &&
           mir_homed_call_uses_guardable_stack_path(instruction);
}

/* Object promotion replaces named loads with SSA values, but parameter and
 * PHI definitions plus retained stores still preserve enough provenance to
 * apply C's `register` allocation hint after promotion. */
static int mir_value_backs_declared_register_object(int value)
{
    const struct MirInsn *definition = mir_definition(value);
    int instruction;

    if (definition != NULL && definition->object >= 0 &&
        definition->object < mir.object_count &&
        mir.objects[definition->object].is_register)
        return 1;
    for (instruction = 0; instruction < mir.count; ++instruction)
        if (mir.insns[instruction].opcode == MIR_STORE &&
            mir.insns[instruction].src1 == value &&
            mir.insns[instruction].object >= 0 &&
            mir.insns[instruction].object < mir.object_count &&
            mir.objects[mir.insns[instruction].object].is_register)
            return 1;
    return 0;
}

static int mir_declared_register_value_use_count(int value)
{
    int count = 0;
    int instruction;

    for (instruction = 0; instruction < mir.count; ++instruction) {
        const struct MirInsn *insn = &mir.insns[instruction];

        if (insn->opcode == MIR_STORE && insn->src1 == value &&
            insn->object >= 0 && insn->object < mir.object_count &&
            mir.objects[insn->object].is_register)
            continue;
        if (insn->src1 == value)
            ++count;
        if (insn->src2 == value)
            ++count;
        if (mir_call_uses_value(insn, value))
            ++count;
    }
    return count;
}

int mir_iy_home_live_across_caller_clobber(void)
{
    int instruction;

    for (instruction = 0; instruction < mir.count; ++instruction)
        if (mir_instruction_clobbers_caller_registers(
                &mir.insns[instruction]) &&
            mir_home_color_live_across(instruction, MIR_COLOR_IY))
            return 1;
    return 0;
}

struct MirAllocationPriority {
    int degree;
    unsigned flags;
};

static int mir_allocation_order_best(int left, int right, const int *order,
                                     const struct MirAllocationPriority *priority)
{
    const struct MirAllocationPriority *a;
    const struct MirAllocationPriority *b;
    if (left < 0) return right;
    if (right < 0) return left;
    a = &priority[order[left]];
    b = &priority[order[right]];
    if (a->flags != b->flags) return a->flags > b->flags ? left : right;
    if (a->degree != b->degree) return a->degree > b->degree ? left : right;
    return left < right ? left : right;
}

static void mir_allocation_order_update(int *tree, size_t base, int position,
                                         int present, const int *order,
                                         const struct MirAllocationPriority *priority)
{
    size_t node = base + (size_t)position;
    tree[node] = present ? position : -1;
    while (node > 1) {
        node /= 2;
        tree[node] = mir_allocation_order_best(tree[node * 2],
                                               tree[node * 2 + 1], order, priority);
    }
}

static void mir_sort_allocation_order(int *order, int count, const int *degree,
                                      const unsigned char *cross_call,
                                      const unsigned char *cross_guarded_call,
                                      const unsigned char *register_value,
                                      int prioritize_wide)
{
    struct MirAllocationPriority *priority;
    int *tree;
    int *reference = NULL;
    size_t base = 1;
    size_t node;
    int i;
    static int verify = -1;

    if (count < 2)
        return;
    if (verify < 0)
        verify = getenv("DCC_MIR_ALLOCATION_ORDER_VERIFY") != NULL;
    while (base < (size_t)count)
        base *= 2;
    tree = (int *)malloc(base * 2 * sizeof(*tree));
    priority = (struct MirAllocationPriority *)malloc((size_t)count * sizeof(*priority));
    if (tree == NULL || priority == NULL)
        fatal("out of memory sorting MIR allocation order");
    for (i = 0; i < count; ++i) {
        const struct MirInsn *definition = prioritize_wide ? mir_definition(i) : NULL;
        unsigned wide = definition != NULL && type_size(definition->type) == 4;
        unsigned crosses = cross_call[i] || cross_guarded_call[i];
        priority[i].flags = (crosses << 2) | (wide << 1) | (register_value[i] != 0);
        priority[i].degree = degree[i];
    }
    if (verify) {
        reference = (int *)malloc((size_t)count * sizeof(*reference));
        if (reference == NULL)
            fatal("out of memory checking MIR allocation order");
        memcpy(reference, order, (size_t)count * sizeof(*reference));
        for (i = 0; i < count; ++i) {
            int best = i;
            int candidate;
            for (candidate = i + 1; candidate < count; ++candidate)
                best = mir_allocation_order_best(best, candidate, reference, priority);
            if (best != i) {
                int temporary = reference[i];
                reference[i] = reference[best];
                reference[best] = temporary;
            }
        }
    }
    for (node = 0; node < base; ++node)
        tree[base + node] = node < (size_t)count ? (int)node : -1;
    for (node = base - 1; node > 0; --node)
        tree[node] = mir_allocation_order_best(tree[node * 2], tree[node * 2 + 1],
                                               order, priority);
    /* Reproduce selection sort's swaps and earliest-current-position ties,
     * rather than changing allocation order with a stable/value-id sort. */
    for (i = 0; i < count; ++i) {
        int best = tree[1];
        if (best != i) {
            int temporary = order[i];
            order[i] = order[best];
            order[best] = temporary;
            mir_allocation_order_update(tree, base, best, 1, order, priority);
        }
        mir_allocation_order_update(tree, base, i, 0, order, priority);
    }
    if (reference != NULL && memcmp(reference, order, (size_t)count * sizeof(*order)))
        fatal("MIR allocation order mismatch");
    free(reference);
    free(priority);
    free(tree);
}

static void mir_allocate_registers_stable(
    const MirLiveWord *live_in,
    const MirLiveWord *live_out,
    struct MirAllocationSummary *summary,
    int allow_wide_colors,
    const unsigned char *rematerializable,
    int prioritize_wide,
    const int *stable_colors)
{
    int value_count = mir.next_value;
    struct MirInterferenceGraph interference;
    unsigned char *cross_call;
    unsigned char *cross_guarded_call;
    unsigned char *cross_opaque;
    int *order;
    int *degree;
    int *color;
    int *fixed_color;
    int *preferences;
    unsigned char *register_value;
    int *live_in_list;
    int *live_out_list;
    int i;

    memset(summary, 0, sizeof(*summary));
    mir.allocation_fixed_moves = 0;
    mir.allocation_operand_moves = 0;
    mir.allocation_phi_moves = 0;
    if (value_count == 0)
        return;
    if (mir.allocation_capacity < value_count) {
        int *new_colors = (int *)realloc(
            mir.allocation_colors, (size_t)value_count * sizeof(*new_colors));
        int *new_spills = (int *)realloc(
            mir.allocation_spills, (size_t)value_count * sizeof(*new_spills));
        if (new_colors == NULL || new_spills == NULL)
            fatal("out of memory retaining MIR allocation");
        mir.allocation_colors = new_colors;
        mir.allocation_spills = new_spills;
        mir.allocation_capacity = value_count;
    }
    for (i = 0; i < value_count; ++i) {
        mir.allocation_colors[i] = -1;
        mir.allocation_spills[i] = -1;
    }
    mir.allocation_spill_count = 0;
    interference.neighbors = (int **)calloc(
        (size_t)value_count, sizeof(*interference.neighbors));
    interference.counts = (int *)calloc(
        (size_t)value_count, sizeof(*interference.counts));
    interference.capacities = (int *)calloc(
        (size_t)value_count, sizeof(*interference.capacities));
    cross_call = (unsigned char *)calloc((size_t)value_count, 1);
    cross_guarded_call =
        (unsigned char *)calloc((size_t)value_count, 1);
    cross_opaque = (unsigned char *)calloc((size_t)value_count, 1);
    order = (int *)malloc((size_t)value_count * sizeof(*order));
    degree = (int *)malloc((size_t)value_count * sizeof(*degree));
    color = (int *)malloc((size_t)value_count * sizeof(*color));
    fixed_color = (int *)malloc((size_t)value_count * sizeof(*fixed_color));
    preferences = (int *)calloc((size_t)value_count * MIR_COLOR_COUNT,
                                sizeof(*preferences));
    register_value = (unsigned char *)calloc((size_t)value_count, 1);
    live_in_list = (int *)malloc((size_t)value_count * sizeof(*live_in_list));
    live_out_list =
        (int *)malloc((size_t)value_count * sizeof(*live_out_list));
    if (interference.neighbors == NULL || interference.counts == NULL ||
        interference.capacities == NULL || cross_call == NULL ||
        cross_guarded_call == NULL || cross_opaque == NULL ||
        order == NULL || degree == NULL || color == NULL ||
        fixed_color == NULL || preferences == NULL ||
        register_value == NULL || live_in_list == NULL ||
        live_out_list == NULL)
        fatal("out of memory simulating MIR allocation");

    /* Keep definition lookup semantics (including retained no-op metadata)
     * while indexing register stores once, instead of once per value. */
    for (i = 0; i < value_count; ++i) {
        const struct MirInsn *definition = mir_definition(i);
        if (definition != NULL && definition->object >= 0 &&
            definition->object < mir.object_count &&
            mir.objects[definition->object].is_register)
            register_value[i] = 1;
    }
    for (i = 0; i < mir.count; ++i) {
        const struct MirInsn *insn = &mir.insns[i];
        if (insn->opcode == MIR_STORE && insn->src1 >= 0 &&
            insn->object >= 0 && insn->object < mir.object_count &&
            mir.objects[insn->object].is_register)
            register_value[insn->src1] = 1;
    }
    if (getenv("DCC_MIR_ALLOCATION_ORDER_VERIFY") != NULL)
        for (i = 0; i < value_count; ++i)
            if (register_value[i] != mir_value_backs_declared_register_object(i))
                fatal("MIR register-object discovery mismatch");

    for (i = 0; i < mir.count; ++i) {
        const MirLiveWord *in = MIR_LIVE_ROW(live_in, i);
        const MirLiveWord *out = MIR_LIVE_ROW(live_out, i);
        int in_count = mir_compact_live_set(in, value_count, live_in_list);
        int out_count =
            mir_compact_live_set(out, value_count, live_out_list);
        int value;

        mir_add_live_set_interference(&interference,
                                      live_in_list, in_count,
                                      i ? MIR_LIVE_ROW(live_out, i - 1) : NULL);
        mir_add_live_set_interference(&interference,
                                      live_out_list, out_count, in);
        mir_add_definition_live_out_interference(
            &interference, value_count, &mir.insns[i], live_out_list,
            out_count);
        if (mir_instruction_clobbers_caller_registers(&mir.insns[i]) ||
            mir.insns[i].opcode == MIR_OPAQUE) {
            for (value = 0; value < value_count; ++value) {
                if (!MIR_LIVE_ROW_TEST(in, value) ||
                    !MIR_LIVE_ROW_TEST(out, value))
                    continue;
                if (mir.insns[i].opcode == MIR_OPAQUE) {
                    cross_opaque[value] = 1;
                } else if (mir_late_phi_call_can_be_guarded(value, i)) {
                    cross_guarded_call[value] = 1;
                } else {
                    cross_call[value] = 1;
                }
            }
        }
    }
    for (i = 0; i < value_count; ++i) {
        int neighbor;
        order[i] = i;
        color[i] = -1;
        fixed_color[i] = -1;
        degree[i] = 0;
        if (!mir_is_lazy_parameter(i))
            for (neighbor = 0; neighbor < interference.counts[i]; ++neighbor)
                if (!mir_is_lazy_parameter(
                        interference.neighbors[i][neighbor]))
                    ++degree[i];
    }
    for (i = 0; i < mir.count; ++i)
        if (mir.insns[i].dst >= 0) {
            fixed_color[mir.insns[i].dst] =
                mir_fixed_color_for_definition(&mir.insns[i]);
            if (fixed_color[mir.insns[i].dst] >= 0)
                ++preferences[(size_t)mir.insns[i].dst * MIR_COLOR_COUNT +
                              fixed_color[mir.insns[i].dst]];
        }
    for (i = 0; i < mir.count; ++i) {
        const struct MirInsn *insn = &mir.insns[i];
        int required1 = -1;
        int required2 = -1;

        switch (insn->opcode) {
        case MIR_BINARY:
        case MIR_INDEX_LOAD:
            required1 = MIR_COLOR_HL;
            required2 = MIR_COLOR_DE;
            break;
        case MIR_UNARY:
        case MIR_ARG:
        case MIR_BRANCH_FALSE:
        case MIR_RETURN:
        case MIR_STORE:
            required1 = MIR_COLOR_HL;
            break;
        default:
            break;
        }
        if (required1 >= 0 && insn->src1 >= 0)
            ++preferences[(size_t)insn->src1 * MIR_COLOR_COUNT + required1];
        if (required2 >= 0 && insn->src2 >= 0)
            ++preferences[(size_t)insn->src2 * MIR_COLOR_COUNT + required2];
    }
    for (i = 0; i < value_count; ++i) {
        const struct MirInsn *definition = mir_definition(i);

        if (definition != NULL && type_size(definition->type) <= 2 &&
            register_value[i] &&
            mir_declared_register_value_use_count(i) >= 2)
            preferences[(size_t)i * MIR_COLOR_COUNT + MIR_COLOR_BC] +=
                mir.count + 1;
    }
    mir_sort_allocation_order(order, value_count, degree, cross_call,
                              cross_guarded_call, register_value, prioritize_wide);
    for (i = 0; i < value_count; ++i) {
        int value = order[i];
        int is_wide = 0;
        int first_color;
        int last_color;
        int chosen;

        if (mir_is_lazy_parameter(value) ||
            (rematerializable != NULL && rematerializable[value]))
            continue;
        if (allow_wide_colors) {
            const struct MirInsn *definition = mir_definition(value);
            is_wide = definition != NULL && type_size(definition->type) == 4;
        }
        if (is_wide) {
            /* A wide value crossing a call cannot be safely held in a
             * single register pair today (no callee-saved wide home
             * exists) - force it to spill instead of attempting an
             * unsupported color, leaving first_color > last_color so the
             * candidate loop below finds nothing available. */
            if (cross_call[value]) {
                first_color = MIR_COLOR_COUNT;
                last_color = MIR_COLOR_COUNT - 1;
            } else if (cross_guarded_call[value]) {
                first_color = MIR_COLOR_BC_IY;
                last_color = MIR_COLOR_BC_IY;
            } else {
                first_color = MIR_COLOR_HL_DE;
                last_color = MIR_COLOR_BC_IY;
            }
        } else {
            first_color = cross_call[value]
                ? MIR_COLOR_IY
                : (cross_guarded_call[value]
                    ? MIR_COLOR_DE
                    : MIR_COLOR_HL);
            last_color = MIR_COLOR_IY;
        }

        if (cross_call[value] || cross_guarded_call[value])
            ++summary->cross_call_values;
        if (cross_opaque[value]) {
            ++summary->opaque_crossing_values;
            ++summary->spills;
            mir.allocation_spills[value] = mir.allocation_spill_count++;
            continue;
        }
        chosen = -1;
        {
            int candidate;
            int best_preference = -1;
            int best_stability = -1;
            for (candidate = first_color; candidate <= last_color; ++candidate) {
                int other;
                int available = 1;
                int preference = preferences[(size_t)value * MIR_COLOR_COUNT +
                                             candidate];
                int stability =
                    stable_colors != NULL &&
                    stable_colors[value] == candidate;
                for (other = 0; other < interference.counts[value]; ++other) {
                    int neighbor = interference.neighbors[value][other];
                    if (color[neighbor] >= 0 &&
                        mir_color_shares_slot(color[neighbor], candidate) &&
                        !(mir_lazy_allocation_active &&
                          (mir_is_lazy_parameter(value) ||
                           mir_is_lazy_parameter(neighbor)))) {
                        available = 0;
                        break;
                    }
                }
                if (available &&
                    (stability > best_stability ||
                     (stability == best_stability &&
                      preference > best_preference))) {
                    chosen = candidate;
                    best_preference = preference;
                    best_stability = stability;
                }
            }
        }
        if (chosen < 0) {
            ++summary->spills;
            mir.allocation_spills[value] = mir.allocation_spill_count++;
        } else {
            color[value] = chosen;
            mir.allocation_colors[value] = chosen;
            ++summary->colors[chosen];
            /* The instruction produces the value in a fixed result register,
             * then a boundary move places it in its allocated lifetime home.
             * This is live-range splitting, not a spill to memory. */

            if (fixed_color[value] >= 0 && fixed_color[value] != chosen)
                ++summary->fixed_moves;
        }
    }

    /* Price the operand side of current Z80 instruction contracts. These are
     * boundary copies, not lifetime homes: the allocator may keep a value in
     * BC/IY and move it to HL only for an operation that requires HL. */
    for (i = 0; i < mir.count; ++i) {
        const struct MirInsn *insn = &mir.insns[i];
        int required1 = -1;
        int required2 = -1;

        switch (insn->opcode) {
        case MIR_BINARY:
        case MIR_INDEX_LOAD:
            required1 = MIR_COLOR_HL;
            required2 = MIR_COLOR_DE;
            break;
        case MIR_UNARY:
        case MIR_ARG:
        case MIR_BRANCH_FALSE:
        case MIR_RETURN:
        case MIR_STORE:
            required1 = MIR_COLOR_HL;
            break;
        case MIR_PHI:
            if (insn->dst >= 0 && insn->src1 >= 0 &&
                color[insn->dst] >= 0 && color[insn->src1] >= 0 &&
                color[insn->dst] != color[insn->src1])
                ++summary->phi_moves;
            if (insn->dst >= 0 && insn->src2 >= 0 &&
                color[insn->dst] >= 0 && color[insn->src2] >= 0 &&
                color[insn->dst] != color[insn->src2])
                ++summary->phi_moves;
            break;
        default:
            break;
        }
        if (required1 >= 0 && insn->src1 >= 0 &&
            color[insn->src1] >= 0 && color[insn->src1] != required1)
            ++summary->operand_moves;
        if (required2 >= 0 && insn->src2 >= 0 &&
            color[insn->src2] >= 0 && color[insn->src2] != required2)
            ++summary->operand_moves;
    }

    mir.allocation_fixed_moves = summary->fixed_moves;
    mir.allocation_operand_moves = summary->operand_moves;
    mir.allocation_phi_moves = summary->phi_moves;

    free(color);
    free(register_value);
    free(preferences);
    free(fixed_color);
    free(order);
    free(degree);
    free(cross_opaque);
    free(cross_guarded_call);
    free(cross_call);
    for (i = 0; i < value_count; ++i)
        free(interference.neighbors[i]);
    free(interference.capacities);
    free(interference.counts);
    free(interference.neighbors);
    free(live_in_list);
    free(live_out_list);
}

static void mir_allocate_registers(
    const MirLiveWord *live_in,
    const MirLiveWord *live_out,
    struct MirAllocationSummary *summary,
    int allow_wide_colors,
    const unsigned char *rematerializable,
    int prioritize_wide)
{
    mir_allocate_registers_stable(
        live_in, live_out, summary, allow_wide_colors,
        rematerializable, prioritize_wide, NULL);
}

static int mir_lazy_parameter_semantic_use_count(int value)
{
    int count = 0;
    int instruction;

    for (instruction = 0; instruction < mir.count; ++instruction) {
        const struct MirInsn *insn = &mir.insns[instruction];

        if (insn->src1 == value && insn->opcode != MIR_ARG)
            ++count;
        if (insn->src2 == value)
            ++count;
        if (mir_call_uses_value(insn, value))
            ++count;
    }
    return count;
}

static int mir_parameter_is_repeated_predicate_input(const struct MirInsn *parameter)
{
    int i,comparisons=0,calls=0;
    if(parameter->opcode!=MIR_PARAM || parameter->object<0 ||
       parameter->type!=(TYPE_INT|TYPE_UNSIGNED) || mir_object_address_taken(parameter->object)) return 0;
    for(i=0;i<mir.count;++i) {
        const struct MirInsn *d=&mir.insns[i],*constant;
        if(mir_call_uses_value(d,parameter->dst)) { ++calls; if(calls>1) return 0; }
        if(d->src1!=parameter->dst && d->src2!=parameter->dst) continue;
        if(d->opcode==MIR_ARG) continue;
        if(d->opcode!=MIR_BINARY || !is_cmp_op((int)d->immediate) || d->src1!=parameter->dst)
            return 0;
        constant=mir_definition(d->src2);
        if(constant==NULL || constant->opcode!=MIR_CONST) return 0;
        ++comparisons;
    }
    return comparisons>=3;
}

static int mir_lazy_parameter_eligible(const struct MirInsn *parameter)
{
    const struct MirObject *object;
    int instruction;

    if (parameter->opcode != MIR_PARAM || parameter->dst < 0 ||
        parameter->object < 0 || parameter->object >= mir.object_count ||
        mir.has_vla || type_ptr_depth(parameter->type) != 0 ||
        type_size(parameter->type) < 1 || type_size(parameter->type) > 4 ||
        type_is_struct_object(parameter->type) ||
        (mir_lazy_parameter_semantic_use_count(parameter->dst) != 1 &&
         !mir_parameter_is_repeated_predicate_input(parameter)))
        return 0;
    object = &mir.objects[parameter->object];
    if (object->storage != SC_PARAM || type_ptr_depth(object->type) != 0 ||
        type_size(object->type) < 1 || type_size(object->type) > 4 ||
        type_is_struct_object(object->type))
        return 0;
    for (instruction = 0; instruction < mir.count; ++instruction)
        if (mir.insns[instruction].opcode == MIR_STORE &&
            mir.insns[instruction].object == parameter->object)
            return 0;
    return 1;
}

int mir_is_lazy_parameter(int value)
{
    return mir_lazy_allocation_active && value >= 0 &&
        value < mir.next_value && mir.lazy_parameter_values != NULL &&
        mir.lazy_parameter_values[value] != 0;
}

int mir_has_lazy_parameters(void)
{
    return mir_lazy_parameter_count() != 0;
}

int mir_lazy_parameter_count(void)
{
    int count = 0;
    int value;

    if (!mir_lazy_allocation_active)
        return 0;
    for (value = 0; value < mir.next_value; ++value)
        if (mir_is_lazy_parameter(value))
            ++count;
    return count;
}

int mir_lazy_byte_parameter_count(void)
{
    int count = 0;
    int value;

    if (!mir_lazy_allocation_active)
        return 0;
    for (value = 0; value < mir.next_value; ++value) {
        int type;
        if (mir_lazy_parameter_offset(value, NULL, &type) &&
            type_size(type) == 1)
            ++count;
    }
    return count;
}

int mir_lazy_parameter_offset(int value, int *offset, int *type)
{
    const struct MirInsn *parameter;
    const struct MirObject *object;

    if (!mir_is_lazy_parameter(value))
        return 0;
    parameter = mir_definition(value);
    if (parameter == NULL || parameter->opcode != MIR_PARAM ||
        parameter->object < 0 || parameter->object >= mir.object_count)
        return 0;
    object = &mir.objects[parameter->object];
    if (offset != NULL)
        *offset = object->offset;
    if (type != NULL)
        *type = object->type;
    return 1;
}

int mir_begin_lazy_parameter_allocation(void)
{
    int value_count = mir.next_value;
    int instruction;
    int eligible_count = 0;
    struct MirAllocationSummary summary;

    if (mir_lazy_allocation_active || mir.live_in == NULL ||
        mir.live_out == NULL || value_count == 0)
        return 0;
    if (mir.lazy_parameter_capacity < value_count) {
        unsigned char *new_values = (unsigned char *)realloc(
            mir.lazy_parameter_values, (size_t)value_count);
        if (new_values == NULL)
            fatal("out of memory planning lazy MIR parameters");
        mir.lazy_parameter_values = new_values;
        mir.lazy_parameter_capacity = value_count;
    }
    memset(mir.lazy_parameter_values, 0, (size_t)value_count);
    for (instruction = 0; instruction < mir.count; ++instruction) {
        const struct MirInsn *insn = &mir.insns[instruction];
        if (mir_lazy_parameter_eligible(insn)) {
            mir.lazy_parameter_values[insn->dst] = 1;
            ++eligible_count;
        }
    }
    if (eligible_count == 0)
        return 0;

    mir_lazy_saved_colors =
        (int *)malloc((size_t)value_count * sizeof(*mir_lazy_saved_colors));
    mir_lazy_saved_spills =
        (int *)malloc((size_t)value_count * sizeof(*mir_lazy_saved_spills));
    if (mir_lazy_saved_colors == NULL || mir_lazy_saved_spills == NULL)
        fatal("out of memory saving MIR allocation");
    memcpy(mir_lazy_saved_colors, mir.allocation_colors,
           (size_t)value_count * sizeof(*mir_lazy_saved_colors));
    memcpy(mir_lazy_saved_spills, mir.allocation_spills,
           (size_t)value_count * sizeof(*mir_lazy_saved_spills));
    mir_lazy_saved_spill_count = mir.allocation_spill_count;
    mir_lazy_saved_fixed_moves = mir.allocation_fixed_moves;
    mir_lazy_saved_operand_moves = mir.allocation_operand_moves;
    mir_lazy_saved_phi_moves = mir.allocation_phi_moves;
    mir_lazy_allocation_active = 1;
    mir_allocate_registers(mir.live_in, mir.live_out, &summary, 0, NULL, 0);
    return 1;
}

void mir_end_lazy_parameter_allocation(void)
{
    int value_count = mir.next_value;

    if (!mir_lazy_allocation_active)
        return;
    memcpy(mir.allocation_colors, mir_lazy_saved_colors,
           (size_t)value_count * sizeof(*mir_lazy_saved_colors));
    memcpy(mir.allocation_spills, mir_lazy_saved_spills,
           (size_t)value_count * sizeof(*mir_lazy_saved_spills));
    mir.allocation_spill_count = mir_lazy_saved_spill_count;
    mir.allocation_fixed_moves = mir_lazy_saved_fixed_moves;
    mir.allocation_operand_moves = mir_lazy_saved_operand_moves;
    mir.allocation_phi_moves = mir_lazy_saved_phi_moves;
    memset(mir.lazy_parameter_values, 0, (size_t)value_count);
    mir_lazy_allocation_active = 0;
    free(mir_lazy_saved_colors);
    free(mir_lazy_saved_spills);
    mir_lazy_saved_colors = NULL;
    mir_lazy_saved_spills = NULL;
}

int mir_begin_rematerialized_home_allocation(void)
{
    int value_count = mir.next_value;

    if (mir_rematerialized_home_allocation_active || value_count == 0)
        return 0;
    mir_rematerialized_saved_colors = (int *)malloc(
        (size_t)value_count * sizeof(*mir_rematerialized_saved_colors));
    mir_rematerialized_saved_spills = (int *)malloc(
        (size_t)value_count * sizeof(*mir_rematerialized_saved_spills));
    if (mir_rematerialized_saved_colors == NULL ||
        mir_rematerialized_saved_spills == NULL)
        fatal("out of memory saving rematerialized MIR allocation");
    memcpy(mir_rematerialized_saved_colors, mir.allocation_colors,
           (size_t)value_count * sizeof(*mir_rematerialized_saved_colors));
    memcpy(mir_rematerialized_saved_spills, mir.allocation_spills,
           (size_t)value_count * sizeof(*mir_rematerialized_saved_spills));
    mir_rematerialized_saved_spill_count = mir.allocation_spill_count;
    mir_rematerialized_saved_fixed_moves = mir.allocation_fixed_moves;
    mir_rematerialized_saved_operand_moves = mir.allocation_operand_moves;
    mir_rematerialized_saved_phi_moves = mir.allocation_phi_moves;
    mir_rematerialized_home_allocation_active = 1;
    return 1;
}

void mir_end_rematerialized_home_allocation(void)
{
    int value_count = mir.next_value;

    if (!mir_rematerialized_home_allocation_active)
        return;
    memcpy(mir.allocation_colors, mir_rematerialized_saved_colors,
           (size_t)value_count * sizeof(*mir_rematerialized_saved_colors));
    memcpy(mir.allocation_spills, mir_rematerialized_saved_spills,
           (size_t)value_count * sizeof(*mir_rematerialized_saved_spills));
    mir.allocation_spill_count = mir_rematerialized_saved_spill_count;
    mir.allocation_fixed_moves = mir_rematerialized_saved_fixed_moves;
    mir.allocation_operand_moves = mir_rematerialized_saved_operand_moves;
    mir.allocation_phi_moves = mir_rematerialized_saved_phi_moves;
    mir_rematerialized_home_allocation_active = 0;
    free(mir_rematerialized_saved_colors);
    free(mir_rematerialized_saved_spills);
    mir_rematerialized_saved_colors = NULL;
    mir_rematerialized_saved_spills = NULL;
}

int mir_rematerialized_home_allocation_is_active(void)
{
    return mir_rematerialized_home_allocation_active;
}

static int mir_regional_boundary_instruction(int instruction)
{
    const struct MirInsn *insn;

    if (instruction < 0 || instruction >= mir.count)
        return 1;
    insn = &mir.insns[instruction];
    return insn->opcode == MIR_LABEL ||
           insn->opcode == MIR_PHI ||
           insn->opcode == MIR_JUMP ||
           insn->opcode == MIR_BRANCH_FALSE ||
           insn->opcode == MIR_RETURN ||
           mir_instruction_clobbers_caller_registers(insn);
}

static void mir_regional_reserve_regions(int count)
{
    if (mir.region_capacity < count) {
        struct MirRegion *new_regions = (struct MirRegion *)realloc(
            mir.regions, (size_t)count * sizeof(*new_regions));
        if (new_regions == NULL)
            fatal("out of memory planning MIR regions");
        mir.regions = new_regions;
        mir.region_capacity = count;
    }
    if (mir.instruction_region_capacity < mir.count) {
        int *new_instruction_regions = (int *)realloc(
            mir.instruction_regions,
            (size_t)mir.count * sizeof(*new_instruction_regions));
        if (new_instruction_regions == NULL)
            fatal("out of memory mapping MIR regions");
        mir.instruction_regions = new_instruction_regions;
        mir.instruction_region_capacity = mir.count;
    }
}

static void mir_build_call_free_regions(void)
{
    int instruction = 0;

    mir_regional_reserve_regions(mir.count > 0 ? mir.count : 1);
    mir.region_count = 0;
    for (instruction = 0; instruction < mir.count; ++instruction)
        mir.instruction_regions[instruction] = -1;
    instruction = 0;
    while (instruction < mir.count) {
        int first;
        int last;
        int region;

        while (instruction < mir.count &&
               mir_regional_boundary_instruction(instruction))
            ++instruction;
        if (instruction >= mir.count)
            break;
        first = instruction;
        region = mir.region_count++;
        while (instruction < mir.count &&
               !mir_regional_boundary_instruction(instruction)) {
            mir.instruction_regions[instruction] = region;
            ++instruction;
        }
        last = instruction - 1;
        mir.regions[region].first = first;
        mir.regions[region].last = last;
        mir.regions[region].boundary_after =
            instruction < mir.count ? instruction : -1;
    }
}

static int mir_regional_instruction_use_count(int instruction, int value)
{
    const struct MirInsn *insn = &mir.insns[instruction];
    int count = 0;

    if (insn->opcode == MIR_ARG)
        return 0;
    if (insn->src1 == value)
        ++count;
    if (insn->src2 == value)
        ++count;
    return count;
}

static int mir_regional_boundary_use_count(int region, int value)
{
    int boundary = mir.regions[region].boundary_after;
    const struct MirInsn *insn;
    int count = 0;

    if (boundary < 0 || boundary >= mir.count)
        return 0;
    insn = &mir.insns[boundary];
    if (insn->src1 == value)
        ++count;
    if (insn->src2 == value)
        ++count;
    if (mir_call_uses_value(insn, value))
        ++count;
    return count;
}

static int mir_regional_definition_index(int value)
{
    const struct MirInsn *definition = mir_definition(value);

    return definition != NULL ? (int)(definition - mir.insns) : -1;
}

static int mir_regional_value_call_crossings(int value)
{
    int count = 0;
    int instruction;

    for (instruction = 0; instruction < mir.count; ++instruction)
        if (mir_instruction_clobbers_caller_registers(
                &mir.insns[instruction]) &&
            MIR_LIVE_TEST(mir.live_in, instruction, value) &&
            MIR_LIVE_TEST(mir.live_out, instruction, value))
            ++count;
    return count;
}

static int mir_regional_used_region_count(int value)
{
    int count = 0;
    int definition = mir_regional_definition_index(value);
    int region;

    for (region = 0; region < mir.region_count; ++region) {
        int uses = 0;
        int instruction;

        for (instruction = mir.regions[region].first;
             instruction <= mir.regions[region].last; ++instruction)
            uses += mir_regional_instruction_use_count(instruction, value);
        uses += mir_regional_boundary_use_count(region, value);
        if (uses != 0 ||
            (definition >= mir.regions[region].first &&
             definition <= mir.regions[region].last))
            ++count;
    }
    return count;
}

static int mir_regional_value_crosses_region(int value)
{
    int region;

    for (region = 0; region < mir.region_count; ++region)
        if (MIR_LIVE_TEST(mir.live_out, mir.regions[region].last, value))
            return 1;
    return 0;
}

static int mir_regional_source_backs_object(int value, int object)
{
    const struct MirInsn *definition = mir_definition(value);
    int instruction;

    if (definition != NULL &&
        definition->opcode == MIR_PARAM &&
        definition->object == object)
        return 1;
    for (instruction = 0; instruction < mir.count; ++instruction)
        if (mir.insns[instruction].opcode == MIR_STORE &&
            mir.insns[instruction].object == object &&
            mir.insns[instruction].src1 == value)
            return 1;
    return 0;
}

static int mir_regional_object_home_bounds(
    const struct MirObject *object, int width)
{
    int effective_local_bytes;

    if (width != 1 && width != 2 && width != 4)
        return 0;
    if (object->storage == SC_LOCAL) {
        effective_local_bytes = mir_effective_local_bytes();
        return object->offset >= -effective_local_bytes &&
               object->offset < 0 &&
               object->offset + width <= 0 &&
               object->offset >= -128;
    }
    if (object->storage == SC_PARAM) {
        /* Saving IY shifts every parameter by two bytes. Prove both the
         * shifted and unshifted layouts before admitting the home. */
        return object->offset >= -128 &&
               object->offset + 2 + width - 1 <= 127;
    }
    return 0;
}

static int mir_regional_value_has_width(int value, int width)
{
    const struct MirInsn *definition = mir_definition(value);

    return definition != NULL &&
           type_size(definition->type) == width;
}

/* The named object whose slot can hold every value of this PHI, or -1. */
static int mir_regional_phi_object_home(const struct MirInsn *phi)
{
    const struct MirObject *object;
    int width;

    if (phi->opcode != MIR_PHI ||
        phi->object < 0 || phi->object >= mir.object_count)
        return -1;
    object = &mir.objects[phi->object];
    width = type_size(phi->type);
    if ((object->storage != SC_LOCAL &&
         object->storage != SC_PARAM) ||
        type_size(object->type) != width ||
        !mir_regional_object_home_bounds(object, width) ||
        !mir_regional_value_has_width(phi->dst, width) ||
        !mir_regional_value_has_width(phi->src1, width) ||
        !mir_regional_value_has_width(phi->src2, width) ||
        mir_object_address_taken(phi->object) ||
        !mir_regional_source_backs_object(phi->src1, phi->object) ||
        !mir_regional_source_backs_object(phi->src2, phi->object))
        return -1;
    return phi->object;
}

static int mir_regional_parameter_rematerializable(
    const struct MirInsn *parameter);
static int mir_regional_address_rematerializable(
    const struct MirInsn *address);

/* A PHI result lives in its own object. Any other value may live in the
 * one object whose PHIs consume it; a value feeding two objects has no
 * single slot, and a rematerialized value is never stored at all. */
static int mir_regional_object_home_candidate(int value)
{
    const struct MirInsn *definition = mir_definition(value);
    int object = -1;
    int instruction;

    if (definition != NULL && definition->opcode == MIR_PHI)
        return mir_regional_phi_object_home(definition);
    if (mir_regional_parameter_rematerializable(definition) ||
        mir_regional_address_rematerializable(definition))
        return -1;
    for (instruction = 0; instruction < mir.count; ++instruction) {
        const struct MirInsn *phi = &mir.insns[instruction];
        int candidate;

        if (phi->opcode != MIR_PHI ||
            (phi->src1 != value && phi->src2 != value))
            continue;
        candidate = mir_regional_phi_object_home(phi);
        if (candidate < 0)
            continue;
        if (object >= 0 && object != candidate)
            return -1;
        object = candidate;
    }
    return object;
}

/* Values that share an object's slot must never be live together: each is
 * written to the slot when defined, so an overlap would overwrite a value
 * that is still needed. An object with any such overlap gets no home. */
static void mir_regional_build_object_homes(void)
{
    size_t values = (size_t)(mir.next_value > 0 ? mir.next_value : 1);
    size_t objects = (size_t)(mir.object_count > 0 ? mir.object_count : 1);
    int *homed;
    int *live_count;
    unsigned char *overlaps;
    int homed_count = 0;
    int instruction;
    int value;
    int i;

    free(mir_regional_object_homes);
    mir_regional_object_homes =
        (int *)malloc(values * sizeof(*mir_regional_object_homes));
    homed = (int *)malloc(values * sizeof(*homed));
    live_count = (int *)malloc(objects * sizeof(*live_count));
    overlaps = (unsigned char *)calloc(objects, 1);
    if (mir_regional_object_homes == NULL || homed == NULL ||
        live_count == NULL || overlaps == NULL)
        fatal("out of memory planning regional MIR object homes");
    for (value = 0; value < mir.next_value; ++value) {
        mir_regional_object_homes[value] =
            mir_regional_object_home_candidate(value);
        if (mir_regional_object_homes[value] >= 0)
            homed[homed_count++] = value;
    }
    for (instruction = 0; homed_count > 1 && instruction < mir.count;
         ++instruction) {
        int pass;

        for (pass = 0; pass < 2; ++pass) {
            const MirLiveWord *live =
                pass == 0 ? mir.live_in : mir.live_out;

            for (i = 0; i < homed_count; ++i)
                live_count[mir_regional_object_homes[homed[i]]] = 0;
            for (i = 0; i < homed_count; ++i) {
                int object = mir_regional_object_homes[homed[i]];

                if (MIR_LIVE_TEST(live, instruction, homed[i]) &&
                    ++live_count[object] > 1)
                    overlaps[object] = 1;
            }
        }
    }
    for (i = 0; i < homed_count; ++i)
        if (overlaps[mir_regional_object_homes[homed[i]]])
            mir_regional_object_homes[homed[i]] = -1;
    free(overlaps);
    free(live_count);
    free(homed);
}

static int mir_regional_object_home_for_value(int value)
{
    if (!mir_regional_home_plan_active ||
        mir_regional_object_homes == NULL ||
        value < 0 || value >= mir.next_value)
        return -1;
    return mir_regional_object_homes[value];
}

int mir_regional_object_home_offset(int value, int *offset)
{
    int object = mir_regional_object_home_for_value(value);
    int result;
    int width;

    if (object < 0)
        return 0;
    width = type_size(mir.objects[object].type);
    if (!mir_regional_object_home_bounds(&mir.objects[object], width))
        fatal("regional MIR object home escaped its proven bounds");
    result = mir.objects[object].offset;
    if (mir.objects[object].storage == SC_PARAM &&
        mir_home_uses_iy())
        result += 2;
    if (result < -128 || result + width - 1 > 127)
        fatal("regional MIR object home exceeds IX displacement range");
    if (offset != NULL)
        *offset = result;
    return 1;
}

int mir_regional_store_uses_object_home(const struct MirInsn *store)
{
    return mir_regional_home_plan_active &&
           store != NULL &&
           store->opcode == MIR_STORE &&
           store->object >= 0 &&
           mir_regional_object_home_for_value(store->src1) ==
               store->object;
}

static void mir_regional_reserve_segments(int count)
{
    if (mir.regional_segment_capacity < count) {
        int new_capacity =
            mir.regional_segment_capacity > 0
                ? mir.regional_segment_capacity : 256;
        struct MirRegionalSegment *new_segments =
            NULL;

        while (new_capacity < count)
            new_capacity *= 2;
        new_segments = (struct MirRegionalSegment *)realloc(
            mir.regional_segments,
            (size_t)new_capacity * sizeof(*new_segments));
        if (new_segments == NULL)
            fatal("out of memory planning MIR regional homes");
        mir.regional_segments = new_segments;
        mir.regional_segment_capacity = new_capacity;
    }
    if (mir.regional_segment_head_capacity < mir.next_value) {
        int *new_heads = (int *)realloc(
            mir.regional_segment_heads,
            (size_t)mir.next_value * sizeof(*new_heads));
        if (new_heads == NULL)
            fatal("out of memory indexing MIR regional homes");
        mir.regional_segment_heads = new_heads;
        mir.regional_segment_head_capacity = mir.next_value;
    }
}

static int mir_regional_add_segment(int value, int region)
{
    struct MirRegionalSegment *segment;
    int index;
    int definition = mir_regional_definition_index(value);
    int instruction;

    mir_regional_reserve_segments(
        mir.regional_segment_count + 1);
    index = mir.regional_segment_count++;
    segment = &mir.regional_segments[index];
    memset(segment, 0, sizeof(*segment));
    segment->value = value;
    segment->region = region;
    segment->first_use = mir.regions[region].last + 1;
    segment->last_use = -1;
    segment->color = -1;
    segment->spill_slot = -1;
    segment->next_for_value =
        mir.regional_segment_heads[value];
    mir.regional_segment_heads[value] = index;
    if (MIR_LIVE_TEST(mir.live_in, mir.regions[region].first, value))
        segment->flags |= MIR_REGIONAL_LIVE_IN;
    if (MIR_LIVE_TEST(mir.live_out, mir.regions[region].last, value))
        segment->flags |= MIR_REGIONAL_LIVE_OUT;
    if (definition >= mir.regions[region].first &&
        definition <= mir.regions[region].last) {
        segment->flags |= MIR_REGIONAL_DEFINES;
        segment->first_use = definition;
        segment->last_use = definition;
    }
    for (instruction = mir.regions[region].first;
         instruction <= mir.regions[region].last; ++instruction) {
        int uses = mir_regional_instruction_use_count(
            instruction, value);
        if (uses == 0)
            continue;
        if (segment->first_use > instruction)
            segment->first_use = instruction;
        segment->last_use = instruction;
        segment->use_count += uses;
    }
    if (mir_regional_boundary_use_count(region, value)) {
        if (segment->first_use > mir.regions[region].last)
            segment->first_use = mir.regions[region].last;
        if (segment->last_use < mir.regions[region].last)
            segment->last_use = mir.regions[region].last;
        ++segment->use_count;
    }
    return index;
}

static int mir_regional_available_colors(
    int value, int first, int last,
    const unsigned char *candidate)
{
    const struct MirInsn *definition = mir_definition(value);
    int wide = definition != NULL &&
               type_size(definition->type) == 4;
    int available = wide
        ? (1 << MIR_COLOR_HL_DE) |
          (1 << MIR_COLOR_BC_IY)
        : (1 << MIR_COLOR_HL) |
          (1 << MIR_COLOR_DE) |
          (1 << MIR_COLOR_BC);
    int instruction;

    for (instruction = first; instruction <= last; ++instruction) {
        int other;

        for (other = 0; other < mir.next_value; ++other) {
            int color;

            if (other == value ||
                (candidate != NULL && candidate[other]) ||
                (!MIR_LIVE_TEST(mir.live_in, instruction, other) &&
                 !MIR_LIVE_TEST(mir.live_out, instruction, other) &&
                 mir.insns[instruction].dst != other))
                continue;
            color = mir_regional_base_colors[other];
            if (color < 0)
                continue;
            {
                int candidate_color;

                for (candidate_color = 0;
                     candidate_color < MIR_COLOR_COUNT;
                     ++candidate_color)
                    if ((available & (1 << candidate_color)) != 0 &&
                        mir_color_shares_slot(color, candidate_color))
                        available &= ~(1 << candidate_color);
            }
        }
    }
    return available;
}

static int mir_regional_color_slot_mask(int color)
{
    switch (color) {
    case MIR_COLOR_HL_DE:
        return (1 << MIR_COLOR_HL) | (1 << MIR_COLOR_DE);
    case MIR_COLOR_BC_IY:
        return (1 << MIR_COLOR_BC) | (1 << MIR_COLOR_IY);
    default:
        return color >= MIR_COLOR_HL && color <= MIR_COLOR_IY
            ? 1 << color : 0;
    }
}

static int mir_regional_segments_overlap(
    const struct MirRegionalSegment *left,
    const struct MirRegionalSegment *right)
{
    int left_last = (left->flags & MIR_REGIONAL_LIVE_OUT) != 0
        ? mir.regions[left->region].last : left->last_use;
    int right_last = (right->flags & MIR_REGIONAL_LIVE_OUT) != 0
        ? mir.regions[right->region].last : right->last_use;

    return left->first_use <= right_last &&
           right->first_use <= left_last;
}

static void mir_allocate_regional_colors(
    const unsigned char *candidate)
{
    int region;

    for (region = 0; region < mir.region_count; ++region) {
        for (;;) {
            int best = -1;
            int segment_index;
            int color = -1;

            for (segment_index = 0;
                 segment_index < mir.regional_segment_count;
                 ++segment_index) {
                struct MirRegionalSegment *segment =
                    &mir.regional_segments[segment_index];
                const struct MirInsn *definition =
                    mir_definition(segment->value);

                if (segment->region != region ||
                    segment->color != -1 ||
                    (segment->use_count < 2 &&
                     ((segment->flags & MIR_REGIONAL_DEFINES) == 0 ||
                      definition == NULL ||
                      type_size(definition->type) > 2)))
                    continue;
                if (best < 0 ||
                    segment->use_count >
                        mir.regional_segments[best].use_count)
                    best = segment_index;
            }
            if (best < 0)
                break;
            {
                static const int preference[] = {
                    MIR_COLOR_BC, MIR_COLOR_DE, MIR_COLOR_HL,
                    MIR_COLOR_HL_DE, MIR_COLOR_BC_IY
                };
                size_t preference_index;

                for (preference_index = 0;
                     preference_index <
                         sizeof(preference) / sizeof(preference[0]);
                     ++preference_index) {
                    int proposed = preference[preference_index];
                    int conflict = 0;

                    if ((mir.regional_segments[best].allocatable_colors &
                         (1 << proposed)) == 0)
                        continue;
                    for (segment_index = 0;
                         segment_index < mir.regional_segment_count;
                         ++segment_index) {
                        const struct MirRegionalSegment *other =
                            &mir.regional_segments[segment_index];

                        if (other->region != region ||
                            other->color < 0 ||
                            (mir_regional_color_slot_mask(other->color) &
                             mir_regional_color_slot_mask(proposed)) == 0 ||
                            !mir_regional_segments_overlap(
                                &mir.regional_segments[best], other))
                            continue;
                        conflict = 1;
                        break;
                    }
                    if (!conflict) {
                        color = proposed;
                        break;
                    }
                }
            }
            if (color >= 0) {
                mir.regional_segments[best].color = color;
            } else {
                mir.regional_segments[best].color = -2;
            }
        }
        {
            int segment_index;
            for (segment_index = 0;
                 segment_index < mir.regional_segment_count;
                 ++segment_index)
                if (mir.regional_segments[segment_index].region == region &&
                    mir.regional_segments[segment_index].color == -2)
                    mir.regional_segments[segment_index].color = -1;
        }
    }
    (void)candidate;
}

/* Whether the branch at instruction reads value through a comparison or
 * `!` fused into it. The homed emitter emits a fused operand's read at the
 * branch, not at its own instruction, so when the branch is a region's
 * boundary the read follows the region's spills: `(int16_t)l2 < g1` read
 * g1's widened value from a slot the end-of-region spill of l2 had just
 * overwritten (clang-oracle-fuzz seed 5004071, regional configs only). */
static int mir_regional_fused_branch_reads(int instruction, int value)
{
    int fused = mir_compare_definition_for_branch(instruction);
    const struct MirInsn *branch = &mir.insns[instruction];

    if (fused < 0 && branch->opcode == MIR_BRANCH_FALSE) {
        const struct MirInsn *definition = mir_definition(branch->src1);

        if (definition != NULL &&
            mir_direct_branch_for_unary_not(
                (int)(definition - mir.insns)) == instruction)
            fused = (int)(definition - mir.insns);
    }
    return fused >= 0 &&
           (mir.insns[fused].src1 == value ||
            mir.insns[fused].src2 == value);
}

static void mir_regional_mark_value_occupancy(
    unsigned char *occupancy, int value,
    const unsigned char *candidate)
{
    unsigned char *row =
        &occupancy[(size_t)value * mir.count];
    int instruction;

    for (instruction = 0; instruction < mir.count; ++instruction)
        if (MIR_LIVE_TEST(mir.live_in, instruction, value) ||
            MIR_LIVE_TEST(mir.live_out, instruction, value) ||
            mir.insns[instruction].dst == value ||
            mir_regional_instruction_use_count(instruction, value) != 0 ||
            mir_regional_fused_branch_reads(instruction, value))
            row[instruction] = 1;
    if (candidate[value]) {
        int segment_index =
            mir.regional_segment_heads[value];

        while (segment_index >= 0) {
            const struct MirRegionalSegment *segment =
                &mir.regional_segments[segment_index];
            const struct MirRegion *region =
                &mir.regions[segment->region];

            if (segment->color >= 0) {
                for (instruction = region->first;
                     instruction <= region->last; ++instruction)
                    row[instruction] = 0;
                if ((segment->flags & MIR_REGIONAL_LIVE_IN) != 0)
                    for (instruction = region->first;
                         instruction <= segment->first_use;
                         ++instruction)
                        row[instruction] = 1;
                if ((segment->flags & MIR_REGIONAL_LIVE_OUT) != 0)
                    row[region->boundary_after >= 0
                            ? region->boundary_after
                            : segment->last_use] = 1;
            }
            segment_index = segment->next_for_value;
        }
    }
}

static int mir_regional_occupancy_conflicts(
    const unsigned char *left, const unsigned char *right)
{
    int instruction;

    for (instruction = 0; instruction < mir.count; ++instruction)
        if (left[instruction] && right[instruction])
            return 1;
    return 0;
}

static int mir_regional_occupancy_nonempty(
    const unsigned char *occupancy)
{
    int instruction;

    for (instruction = 0; instruction < mir.count; ++instruction)
        if (occupancy[instruction])
            return 1;
    return 0;
}

static void mir_allocate_regional_spill_slots(
    const unsigned char *candidate)
{
    unsigned char *occupancy;
    unsigned char *slot_occupancy;
    int value;
    int slot_count = 0;

    occupancy = (unsigned char *)calloc(
        (size_t)mir.next_value * mir.count, 1);
    slot_occupancy = (unsigned char *)calloc(
        (size_t)mir.next_value * mir.count, 1);
    if (occupancy == NULL || slot_occupancy == NULL)
        fatal("out of memory allocating regional MIR spills");
    for (value = 0; value < mir.next_value; ++value)
        if (mir.regional_rematerializable[value] ==
                MIR_REGIONAL_REMAT_NONE &&
            !mir_regional_object_home_offset(value, NULL) &&
            !mir_homed_value_is_rematerializable(value) &&
            (candidate[value] ||
             mir_regional_base_spills[value] >= 0))
            mir_regional_mark_value_occupancy(
                occupancy, value, candidate);
    for (value = 0; value < mir.next_value; ++value) {
        const unsigned char *value_occupancy =
            &occupancy[(size_t)value * mir.count];
        int slot;

        mir.allocation_spills[value] = -1;
        if (mir.regional_rematerializable[value] !=
                MIR_REGIONAL_REMAT_NONE)
            continue;
        if (mir_regional_object_home_offset(value, NULL))
            continue;
        if (mir_homed_value_is_rematerializable(value))
            continue;
        if (!candidate[value] &&
            mir_regional_base_spills[value] < 0)
            continue;
        if (!mir_regional_occupancy_nonempty(value_occupancy))
            continue;
        for (slot = 0; slot < slot_count; ++slot)
            if (!mir_regional_occupancy_conflicts(
                    value_occupancy,
                    &slot_occupancy[(size_t)slot * mir.count]))
                break;
        if (slot == slot_count)
            ++slot_count;
        mir.allocation_spills[value] = slot;
        {
            unsigned char *target =
                &slot_occupancy[(size_t)slot * mir.count];
            int instruction;

            for (instruction = 0;
                 instruction < mir.count; ++instruction)
                target[instruction] |= value_occupancy[instruction];
        }
    }
    mir.allocation_spill_count = slot_count;
    mir.regional_spill_slot_count = slot_count;
    for (value = 0; value < mir.regional_segment_count; ++value)
        mir.regional_segments[value].spill_slot =
            mir.allocation_spills[
                mir.regional_segments[value].value];
    free(slot_occupancy);
    free(occupancy);
}

static void mir_report_regional_home_plan(
    const unsigned char *candidate)
{
    static const char *const homes[] = {
        "hl", "de", "bc", "iy", "hl:de", "bc:iy"
    };
    int region;
    int segment;

    if (getenv("DCC_MIR_REGIONAL_HOME_REPORT") == NULL)
        return;
    fprintf(stderr,
            "; MIR regional-plan function=%s regions=%d segments=%d "
            "spill-slots=%d spill-bytes=%d\n",
            mir.name, mir.region_count,
            mir.regional_segment_count,
            mir.regional_spill_slot_count,
            mir_home_spill_bytes());
    for (region = 0; region < mir.region_count; ++region)
        fprintf(stderr,
                "; MIR regional-region function=%s region=%d first=%d "
                "last=%d boundary=%d\n",
                mir.name, region, mir.regions[region].first,
                mir.regions[region].last,
                mir.regions[region].boundary_after);
    for (region = 0; region < mir.next_value; ++region)
        if (mir.regional_rematerializable[region] !=
            MIR_REGIONAL_REMAT_NONE)
            fprintf(stderr,
                    "; MIR regional-remat function=%s value=%d kind=%s\n",
                    mir.name, region,
                    mir.regional_rematerializable[region] ==
                            MIR_REGIONAL_REMAT_PARAMETER
                        ? "parameter" : "address");
    for (segment = 0;
         segment < mir.regional_segment_count; ++segment) {
        const struct MirRegionalSegment *item =
            &mir.regional_segments[segment];
        fprintf(stderr,
                "; MIR regional-segment function=%s value=%d region=%d "
                "first=%d last=%d uses=%d available=%c%c%c "
                "allocatable=%c%c%c home=%s "
                "slot=%d flags=%d\n",
                mir.name, item->value, item->region,
                item->first_use, item->last_use,
                item->use_count,
                (item->available_colors &
                 (1 << MIR_COLOR_HL)) ? 'h' : '-',
                (item->available_colors &
                 (1 << MIR_COLOR_DE)) ? 'd' : '-',
                (item->available_colors &
                 (1 << MIR_COLOR_BC)) ? 'b' : '-',
                (item->allocatable_colors &
                 (1 << MIR_COLOR_HL)) ? 'h' : '-',
                (item->allocatable_colors &
                 (1 << MIR_COLOR_DE)) ? 'd' : '-',
                (item->allocatable_colors &
                 (1 << MIR_COLOR_BC)) ? 'b' : '-',
                item->color >= 0 ? homes[item->color] : "spill",
                item->spill_slot, item->flags);
    }
    (void)candidate;
}

static int mir_regional_parameter_rematerializable(
    const struct MirInsn *parameter)
{
    int instruction;

    if (parameter == NULL || parameter->opcode != MIR_PARAM ||
        parameter->dst < 0 || parameter->object < 0 ||
        parameter->object >= mir.object_count ||
        mir.objects[parameter->object].storage != SC_PARAM ||
        type_size(parameter->type) < 1 ||
        type_size(parameter->type) > 2 ||
        mir_object_address_taken(parameter->object))
        return 0;
    for (instruction = 0; instruction < mir.count; ++instruction)
        if (mir.insns[instruction].opcode == MIR_STORE &&
            mir.insns[instruction].object == parameter->object)
            return 0;
    return 1;
}

static int mir_regional_address_rematerializable(
    const struct MirInsn *address)
{
    int memory_type;
    int memory_storage;
    int memory_offset;

    return address != NULL && address->opcode == MIR_ADDRESS &&
           !mir_declared_is_vla_object(address->name) &&
           mir_scalar_memory_location(
               address, &memory_type, &memory_storage,
               &memory_offset) &&
           (memory_storage == SC_LOCAL ||
            memory_storage == SC_PARAM ||
            memory_storage == SC_GLOBAL ||
            memory_storage == SC_EXTERN ||
            memory_storage == SC_FUNC);
}

static int mir_regional_has_wide_values(void)
{
    int instruction;

    if (type_size(mir.return_type) == 4)
        return 1;
    for (instruction = 0; instruction < mir.count; ++instruction)
        if ((mir.insns[instruction].dst >= 0 &&
             type_size(mir.insns[instruction].type) == 4) ||
            (mir.insns[instruction].opcode == MIR_BINARY &&
             type_size(mir.insns[instruction].secondary_offset) == 4))
            return 1;
    return 0;
}

static int mir_regional_prepare_wide_base(
    const unsigned char *excluded)
{
    struct MirAllocationSummary summary;
    int wide_spills = 0;
    int spill;

    if (!mir_regional_has_wide_values())
        return 1;
    mir_allocate_registers(
        mir.live_in, mir.live_out, &summary, 1, excluded, 1);
    for (spill = 0; spill < mir.allocation_spill_count; ++spill) {
        int value;
        int width = 0;

        for (value = 0; value < mir.next_value; ++value)
            if (mir.allocation_spills[value] == spill) {
                const struct MirInsn *definition =
                    mir_definition(value);
                int value_width = definition != NULL
                    ? type_size(definition->type) : 0;

                if (value_width > width)
                    width = value_width;
            }
        if (width > 2)
            ++wide_spills;
    }
    if (getenv("DCC_MIR_REGIONAL_HOME_REPORT") != NULL)
        fprintf(stderr,
                "; MIR regional-wide-base function=%s spills=%d "
                "wide-spills=%d\n",
                mir.name, mir.allocation_spill_count, wide_spills);
    return wide_spills <= 1;
}

/*
 * Split narrow values only at existing CFG/call boundaries. The verifier's
 * persisted live_in/live_out matrices define segment entry/exit state; no
 * second liveness solution is built. Colored segments keep a caller-saved
 * home locally, while their boundary slot is available to non-overlapping
 * segments and is restored before the value leaves the region.
 */
int mir_begin_regional_home_plan(void)
{
    unsigned char *candidate;
    unsigned char *excluded;
    int has_wide = 0;
    int value;
    int region;

    if (mir_regional_home_plan_active ||
        mir.live_in == NULL || mir.live_out == NULL ||
        mir.next_value <= 0 || mir.count <= 0)
        return 0;
    mir_regional_saved_colors = (int *)malloc(
        (size_t)mir.next_value * sizeof(*mir_regional_saved_colors));
    mir_regional_saved_spills = (int *)malloc(
        (size_t)mir.next_value * sizeof(*mir_regional_saved_spills));
    mir_regional_base_colors = (int *)malloc(
        (size_t)mir.next_value * sizeof(*mir_regional_base_colors));
    mir_regional_base_spills = (int *)malloc(
        (size_t)mir.next_value * sizeof(*mir_regional_base_spills));
    candidate = (unsigned char *)calloc(
        (size_t)mir.next_value, 1);
    excluded = (unsigned char *)calloc(
        (size_t)mir.next_value, 1);
    if (mir_regional_saved_colors == NULL ||
        mir_regional_saved_spills == NULL ||
        mir_regional_base_colors == NULL ||
        mir_regional_base_spills == NULL ||
        candidate == NULL || excluded == NULL)
        fatal("out of memory saving regional MIR allocation");
    if (mir.regional_rematerializable_capacity < mir.next_value) {
        unsigned char *new_rematerializable =
            (unsigned char *)realloc(
                mir.regional_rematerializable,
                (size_t)mir.next_value);
        if (new_rematerializable == NULL)
            fatal("out of memory planning regional rematerialization");
        mir.regional_rematerializable = new_rematerializable;
        mir.regional_rematerializable_capacity = mir.next_value;
    }
    memset(mir.regional_rematerializable, 0,
           (size_t)mir.next_value);
    memcpy(mir_regional_saved_colors, mir.allocation_colors,
           (size_t)mir.next_value *
               sizeof(*mir_regional_saved_colors));
    memcpy(mir_regional_saved_spills, mir.allocation_spills,
           (size_t)mir.next_value *
               sizeof(*mir_regional_saved_spills));
    mir_regional_saved_spill_count =
        mir.allocation_spill_count;
    mir_regional_saved_fixed_moves =
        mir.allocation_fixed_moves;
    mir_regional_saved_operand_moves =
        mir.allocation_operand_moves;
    mir_regional_saved_phi_moves =
        mir.allocation_phi_moves;
    for (value = 0; value < mir.next_value; ++value) {
        const struct MirInsn *definition = mir_definition(value);

        if (definition != NULL &&
            type_size(definition->type) == 4)
            has_wide = 1;
    }
    if (has_wide) {
        struct MirAllocationSummary summary;

        mir_allocate_registers(
            mir.live_in, mir.live_out, &summary, 1, NULL, 1);
        for (value = 0; value < mir.next_value; ++value)
            if (mir.allocation_colors[value] == MIR_COLOR_BC_IY) {
                mir.allocation_colors[value] = -1;
                mir.allocation_spills[value] =
                    mir.allocation_spill_count++;
            }
    }
    memcpy(mir_regional_base_spills, mir.allocation_spills,
           (size_t)mir.next_value *
               sizeof(*mir_regional_base_spills));
    mir_regional_home_plan_active = 1;
    mir_regional_build_object_homes();
    mir_build_call_free_regions();
    mir_regional_reserve_segments(
        mir.next_value > 0 ? mir.next_value : 1);
    for (value = 0; value < mir.next_value; ++value)
        mir.regional_segment_heads[value] = -1;
    mir.regional_segment_count = 0;
    for (value = 0; value < mir.next_value; ++value) {
        const struct MirInsn *definition = mir_definition(value);
        int crosses_call;
        int crosses_region;
        int used_regions;

        if (definition == NULL)
            continue;
        if (mir_regional_parameter_rematerializable(definition)) {
            mir.regional_rematerializable[value] =
                MIR_REGIONAL_REMAT_PARAMETER;
            continue;
        }
        if (mir_regional_address_rematerializable(definition)) {
            mir.regional_rematerializable[value] =
                MIR_REGIONAL_REMAT_ADDRESS;
            continue;
        }
        crosses_call = mir_regional_value_call_crossings(value);
        crosses_region = mir_regional_value_crosses_region(value);
        used_regions = mir_regional_used_region_count(value);
        if (getenv("DCC_MIR_REGIONAL_HOME_REPORT") != NULL &&
            crosses_call && used_regions >= 2)
            fprintf(stderr,
                    "; MIR regional-value function=%s value=%d opcode=%s "
                    "type=%d size=%d calls=%d regions=%d\n",
                    mir.name, value,
                    mir_opcode_name(definition->opcode),
                    definition->type, type_size(definition->type),
                    crosses_call, used_regions);
        if (type_size(definition->type) < 1 ||
            type_size(definition->type) > 4 ||
            (type_size(definition->type) == 4 &&
             !type_is_long(definition->type) &&
             !type_is_float(definition->type)) ||
            (mir_regional_base_spills[value] < 0 &&
             !crosses_call &&
             !(type_size(definition->type) == 4 &&
               crosses_region)) ||
            used_regions < 1)
            continue;
        candidate[value] = 1;
    }
    for (value = 0; value < mir.next_value; ++value)
        excluded[value] = (unsigned char)(
            candidate[value] ||
            mir.regional_rematerializable[value] !=
                MIR_REGIONAL_REMAT_NONE);
    if (!mir_regional_prepare_wide_base(excluded)) {
        free(excluded);
        free(candidate);
        mir_end_regional_home_plan();
        return 0;
    }
    memcpy(mir_regional_base_colors, mir.allocation_colors,
           (size_t)mir.next_value *
               sizeof(*mir_regional_base_colors));
    memcpy(mir_regional_base_spills, mir.allocation_spills,
           (size_t)mir.next_value *
               sizeof(*mir_regional_base_spills));
    for (value = 0; value < mir.next_value; ++value) {
        int definition;

        if (!candidate[value])
            continue;
        definition = mir_regional_definition_index(value);
        for (region = 0; region < mir.region_count; ++region) {
            int uses = 0;
            int instruction;

            for (instruction = mir.regions[region].first;
                 instruction <= mir.regions[region].last;
                 ++instruction)
                uses += mir_regional_instruction_use_count(
                    instruction, value);
            uses += mir_regional_boundary_use_count(
                region, value);
            if (uses != 0 ||
                (definition >= mir.regions[region].first &&
                 definition <= mir.regions[region].last))
                mir_regional_add_segment(value, region);
        }
    }
    for (value = 0;
         value < mir.regional_segment_count; ++value) {
        struct MirRegionalSegment *segment =
            &mir.regional_segments[value];
        int color_first =
            (segment->flags & MIR_REGIONAL_LIVE_IN) != 0
                ? mir.regions[segment->region].first
                : segment->first_use;
        int color_last =
            (segment->flags & MIR_REGIONAL_LIVE_OUT) != 0
                ? mir.regions[segment->region].last
                : segment->last_use;
        segment->available_colors =
            mir_regional_available_colors(
                segment->value, color_first,
                color_last, NULL);
        segment->allocatable_colors =
            mir_regional_available_colors(
                segment->value, color_first,
                color_last, candidate);
    }
    mir_allocate_regional_colors(candidate);
    mir_allocate_regional_spill_slots(candidate);
    for (value = 0; value < mir.next_value; ++value)
        if (candidate[value] ||
            mir_regional_object_home_offset(value, NULL) ||
            mir.regional_rematerializable[value] !=
                MIR_REGIONAL_REMAT_NONE)
            mir.allocation_colors[value] = -1;
    mir_report_regional_home_plan(candidate);
    free(excluded);
    free(candidate);
    if (mir.regional_segment_count == 0) {
        mir_end_regional_home_plan();
        return 0;
    }
    return 1;
}

void mir_end_regional_home_plan(void)
{
    if (!mir_regional_home_plan_active)
        return;
    memcpy(mir.allocation_colors, mir_regional_saved_colors,
           (size_t)mir.next_value *
               sizeof(*mir_regional_saved_colors));
    memcpy(mir.allocation_spills, mir_regional_saved_spills,
           (size_t)mir.next_value *
               sizeof(*mir_regional_saved_spills));
    mir.allocation_spill_count =
        mir_regional_saved_spill_count;
    mir.allocation_fixed_moves =
        mir_regional_saved_fixed_moves;
    mir.allocation_operand_moves =
        mir_regional_saved_operand_moves;
    mir.allocation_phi_moves =
        mir_regional_saved_phi_moves;
    mir_regional_home_plan_active = 0;
    mir.region_count = 0;
    mir.regional_segment_count = 0;
    mir.regional_spill_slot_count = 0;
    if (mir.regional_rematerializable != NULL)
        memset(mir.regional_rematerializable, 0,
               (size_t)mir.next_value);
    free(mir_regional_saved_colors);
    free(mir_regional_saved_spills);
    free(mir_regional_base_colors);
    free(mir_regional_base_spills);
    free(mir_regional_object_homes);
    mir_regional_object_homes = NULL;
    mir_regional_saved_colors = NULL;
    mir_regional_saved_spills = NULL;
    mir_regional_base_colors = NULL;
    mir_regional_base_spills = NULL;
}

int mir_regional_home_plan_is_active(void)
{
    return mir_regional_home_plan_active;
}

const struct MirRegionalSegment *mir_regional_segment_for(
    int value, int instruction)
{
    int region;
    int segment;

    if (!mir_regional_home_plan_active ||
        value < 0 || value >= mir.next_value ||
        instruction < 0 || instruction >= mir.count)
        return NULL;
    region = mir.instruction_regions[instruction];
    if (region < 0)
        return NULL;
    segment = mir.regional_segment_heads[value];
    while (segment >= 0) {
        if (mir.regional_segments[segment].region == region)
            return &mir.regional_segments[segment];
        segment =
            mir.regional_segments[segment].next_for_value;
    }
    return NULL;
}

int mir_regional_rematerialization_kind(int value)
{
    return mir_regional_home_plan_active &&
           value >= 0 && value < mir.next_value &&
           mir.regional_rematerializable != NULL
        ? mir.regional_rematerializable[value]
        : MIR_REGIONAL_REMAT_NONE;
}

int mir_regional_parameter_location(int value, int *offset, int *type)
{
    const struct MirInsn *definition;
    const struct MirObject *object;

    if (mir_regional_rematerialization_kind(value) !=
            MIR_REGIONAL_REMAT_PARAMETER)
        return 0;
    definition = mir_definition(value);
    if (definition == NULL || definition->object < 0 ||
        definition->object >= mir.object_count)
        return 0;
    object = &mir.objects[definition->object];
    if (offset != NULL)
        *offset = object->offset;
    if (type != NULL)
        *type = object->type;
    return 1;
}

static int mir_regional_slot_is_byte_object(int value, int *type)
{
    const struct MirInsn *definition;
    int width;

    if (!mir_regional_object_home_offset(value, NULL))
        return 0;
    definition = mir_definition(value);
    if (definition == NULL)
        fatal("regional MIR object home has no definition");
    width = type_size(definition->type);
    if (width != 1 && width != 2 && width != 4)
        fatal("regional MIR object home has invalid width");
    if (type != NULL)
        *type = definition->type;
    return width == 1;
}

static void mir_regional_emit_byte_extension(
    MirStream *out, int color, int type)
{
    int end_label;

    if (type_is_bool(type)) {
        end_label = new_label();
        if (color == MIR_COLOR_HL)
            mir_stream_puts("\tld a,l\n\tor a\n\tld hl,0\n", out);
        else if (color == MIR_COLOR_DE)
            mir_stream_puts("\tld a,e\n\tor a\n\tld de,0\n", out);
        else
            mir_stream_puts("\tld a,c\n\tor a\n\tld bc,0\n", out);
        mir_stream_printf(out, "\tjp z, L%d\n", end_label);
        if (color == MIR_COLOR_HL)
            mir_stream_puts("\tinc hl\n", out);
        else if (color == MIR_COLOR_DE)
            mir_stream_puts("\tinc de\n", out);
        else
            mir_stream_puts("\tinc bc\n", out);
        mir_stream_printf(out, "L%d:\n", end_label);
    } else if ((type & TYPE_UNSIGNED) != 0) {
        if (color == MIR_COLOR_HL)
            mir_stream_puts("\tld h,0\n", out);
        else if (color == MIR_COLOR_DE)
            mir_stream_puts("\tld d,0\n", out);
        else
            mir_stream_puts("\tld b,0\n", out);
    } else if (color == MIR_COLOR_HL) {
        mir_emit_signed_byte_extend(out);
    } else if (color == MIR_COLOR_DE) {
        mir_stream_puts(
            "\tld a,e\n\tadd a,a\n\tsbc a,a\n\tld d,a\n", out);
    } else {
        mir_stream_puts(
            "\tld a,c\n\tadd a,a\n\tsbc a,a\n\tld b,a\n", out);
    }
}

static int mir_regional_emit_slot_to_color(
    MirStream *out, int value, int color)
{
    int offset;
    int type;
    int byte_object;

    if (!mir_home_spill_offset(value, &offset))
        return 0;
    byte_object = mir_regional_slot_is_byte_object(value, &type);
    switch (color) {
    case MIR_COLOR_HL:
        mir_stream_printf(out, "\tld l,(ix%+d)\n", offset);
        if (byte_object)
            mir_regional_emit_byte_extension(out, color, type);
        else
            mir_stream_printf(out, "\tld h,(ix%+d)\n", offset + 1);
        return 1;
    case MIR_COLOR_DE:
        mir_stream_printf(out, "\tld e,(ix%+d)\n", offset);
        if (byte_object)
            mir_regional_emit_byte_extension(out, color, type);
        else
            mir_stream_printf(out, "\tld d,(ix%+d)\n", offset + 1);
        return 1;
    case MIR_COLOR_BC:
        mir_stream_printf(out, "\tld c,(ix%+d)\n", offset);
        if (byte_object)
            mir_regional_emit_byte_extension(out, color, type);
        else
            mir_stream_printf(out, "\tld b,(ix%+d)\n", offset + 1);
        return 1;
    case MIR_COLOR_HL_DE:
        if (byte_object)
            return 0;
        mir_stream_printf(out,
                "\tld l,(ix%+d)\n\tld h,(ix%+d)\n"
                "\tld e,(ix%+d)\n\tld d,(ix%+d)\n",
                offset, offset + 1, offset + 2, offset + 3);
        return 1;
    case MIR_COLOR_BC_IY:
        if (byte_object)
            return 0;
        mir_stream_puts("\tpush hl\n", out);
        mir_stream_printf(out,
                "\tld c,(ix%+d)\n\tld b,(ix%+d)\n"
                "\tld l,(ix%+d)\n\tld h,(ix%+d)\n",
                offset, offset + 1, offset + 2, offset + 3);
        mir_stream_puts("\tpush hl\n\tpop iy\n\tpop hl\n", out);
        return 1;
    default:
        return 0;
    }
}

static int mir_regional_emit_color_to_slot(
    MirStream *out, int value, int color)
{
    int offset;
    int byte_object;

    if (!mir_home_spill_offset(value, &offset))
        return 0;
    byte_object = mir_regional_slot_is_byte_object(value, NULL);
    switch (color) {
    case MIR_COLOR_HL:
        mir_stream_printf(out, "\tld (ix%+d),l\n", offset);
        if (!byte_object)
            mir_stream_printf(out, "\tld (ix%+d),h\n", offset + 1);
        return 1;
    case MIR_COLOR_DE:
        mir_stream_printf(out, "\tld (ix%+d),e\n", offset);
        if (!byte_object)
            mir_stream_printf(out, "\tld (ix%+d),d\n", offset + 1);
        return 1;
    case MIR_COLOR_BC:
        mir_stream_printf(out, "\tld (ix%+d),c\n", offset);
        if (!byte_object)
            mir_stream_printf(out, "\tld (ix%+d),b\n", offset + 1);
        return 1;
    case MIR_COLOR_HL_DE:
        if (byte_object)
            return 0;
        mir_stream_printf(out,
                "\tld (ix%+d),l\n\tld (ix%+d),h\n"
                "\tld (ix%+d),e\n\tld (ix%+d),d\n",
                offset, offset + 1, offset + 2, offset + 3);
        return 1;
    case MIR_COLOR_BC_IY:
        if (byte_object)
            return 0;
        mir_stream_printf(out, "\tld (ix%+d),c\n\tld (ix%+d),b\n",
                offset, offset + 1);
        mir_stream_puts("\tpush hl\n\tpush iy\n\tpop hl\n", out);
        mir_stream_printf(out, "\tld (ix%+d),l\n\tld (ix%+d),h\n",
                offset + 2, offset + 3);
        mir_stream_puts("\tpop hl\n", out);
        return 1;
    default:
        return 0;
    }
}

static void mir_regional_set_region_colors(int region)
{
    int value;

    for (value = 0; value < mir.next_value; ++value)
        if (mir.regional_segment_heads[value] >= 0)
            mir.allocation_colors[value] = -1;
    if (region >= 0)
        for (value = 0; value < mir.next_value; ++value) {
            int segment = mir.regional_segment_heads[value];

            while (segment >= 0) {
                if (mir.regional_segments[segment].region == region) {
                    mir.allocation_colors[value] =
                        mir.regional_segments[segment].color;
                    break;
                }
                segment =
                    mir.regional_segments[segment].next_for_value;
            }
        }
}

void mir_regional_begin_emission(void)
{
    if (!mir_regional_home_plan_active)
        return;
    if (mir_regional_register_valid_capacity < mir.next_value) {
        unsigned char *new_valid = (unsigned char *)realloc(
            mir_regional_register_valid,
            (size_t)mir.next_value);
        if (new_valid == NULL)
            fatal("out of memory tracking regional MIR homes");
        mir_regional_register_valid = new_valid;
        mir_regional_register_valid_capacity = mir.next_value;
    }
    memset(mir_regional_register_valid, 0,
           (size_t)mir.next_value);
    mir_regional_emission_region = -1;
    mir_regional_boundary_pending = 0;
    mir_regional_set_region_colors(-1);
}

static int mir_regional_spill_region(
    MirStream *out, int region)
{
    int segment;

    if (region < 0)
        return 1;
    for (segment = 0;
         segment < mir.regional_segment_count; ++segment) {
        const struct MirRegionalSegment *item =
            &mir.regional_segments[segment];

        if (item->region != region || item->color < 0 ||
            (item->flags & MIR_REGIONAL_LIVE_OUT) == 0 ||
            !mir_regional_register_valid[item->value])
            continue;
        if (!mir_regional_emit_color_to_slot(
                out, item->value, item->color))
            return 0;
    }
    return 1;
}

static int mir_regional_ensure_value(
    MirStream *out, int value, int instruction)
{
    const struct MirRegionalSegment *segment;

    if (value < 0 || value >= mir.next_value)
        return 1;
    segment = mir_regional_segment_for(value, instruction);
    if (segment == NULL || segment->color < 0 ||
        mir_regional_register_valid[value])
        return 1;
    if (!mir_regional_emit_slot_to_color(
            out, value, segment->color))
        return 0;
    mir_regional_register_valid[value] = 1;
    return 1;
}

int mir_regional_before_instruction(MirStream *out, int instruction)
{
    const struct MirInsn *insn;
    int region;

    if (!mir_regional_home_plan_active)
        return 1;
    region = instruction >= 0 && instruction < mir.count
        ? mir.instruction_regions[instruction] : -1;
    if (region != mir_regional_emission_region) {
        if (!mir_regional_spill_region(
                out, mir_regional_emission_region))
            return 0;
        if (region < 0 && mir_regional_emission_region >= 0 &&
            instruction >= 0 && instruction < mir.count &&
            !mir_instruction_clobbers_caller_registers(
                &mir.insns[instruction])) {
            mir_regional_boundary_pending = 1;
            return 1;
        }
        memset(mir_regional_register_valid, 0,
               (size_t)mir.next_value);
        mir_regional_emission_region = region;
        mir_regional_set_region_colors(region);
    }
    if (instruction < 0 || instruction >= mir.count ||
        region < 0)
        return 1;
    insn = &mir.insns[instruction];
    if (insn->opcode == MIR_ARG)
        return 1;
    if (!mir_regional_ensure_value(
            out, insn->src1, instruction) ||
        !mir_regional_ensure_value(
            out, insn->src2, instruction))
        return 0;
    return 1;
}

void mir_regional_after_instruction(int instruction)
{
    const struct MirInsn *insn;
    const struct MirRegionalSegment *segment;

    if (!mir_regional_home_plan_active ||
        instruction < 0 || instruction >= mir.count)
        return;
    if (mir_regional_boundary_pending) {
        memset(mir_regional_register_valid, 0,
               (size_t)mir.next_value);
        mir_regional_emission_region = -1;
        mir_regional_set_region_colors(-1);
        mir_regional_boundary_pending = 0;
        return;
    }
    insn = &mir.insns[instruction];
    if (insn->dst < 0 || insn->dst >= mir.next_value)
        return;
    /* A parameter whose home is its own frame slot loads nothing, so its
     * register holds no value: marking it valid would spill that stale
     * register over the argument at the region's end. */
    if (insn->opcode == MIR_PARAM && !mir_homed_param_is_loaded(insn))
        return;
    segment = mir_regional_segment_for(
        insn->dst, instruction);
    if (segment != NULL && segment->color >= 0)
        mir_regional_register_valid[insn->dst] = 1;
}

static int mir_physical_phi_liveness_needs_stable_recoloring(
    const MirLiveWord *live_out)
{
    int phi_instruction;

    for (phi_instruction = 0;
         phi_instruction < mir.count;
         ++phi_instruction) {
        const struct MirInsn *phi = &mir.insns[phi_instruction];
        int instruction;

        if (phi->opcode != MIR_PHI || phi->dst < 0 ||
            !MIR_LIVE_TEST(live_out, phi_instruction, phi->dst))
            continue;
        for (instruction = mir_phi_physical_start(phi_instruction);
             instruction < phi_instruction;
             ++instruction)
            if (mir.insns[instruction].opcode != MIR_LABEL &&
                mir.insns[instruction].opcode != MIR_NOP)
                return 1;
    }
    return 0;
}

static void mir_extend_physical_phi_liveness(
    MirLiveWord *live_in, MirLiveWord *live_out)
{
    int phi_instruction;

    for (phi_instruction = 0;
         phi_instruction < mir.count;
         ++phi_instruction) {
        const struct MirInsn *phi = &mir.insns[phi_instruction];
        int instruction;
        int physical_start;

        if (phi->opcode != MIR_PHI || phi->dst < 0 ||
            !MIR_LIVE_TEST(live_out, phi_instruction, phi->dst))
            continue;
        physical_start = mir_phi_physical_start(phi_instruction);
        for (instruction = physical_start;
             instruction < phi_instruction;
             ++instruction) {
            MIR_LIVE_SET(live_in, instruction, phi->dst);
            MIR_LIVE_SET(live_out, instruction, phi->dst);
        }
    }
}

static void mir_clear_physical_phi_liveness(
    MirLiveWord *live_in, MirLiveWord *live_out)
{
    int phi_instruction;

    for (phi_instruction = 0;
         phi_instruction < mir.count;
         ++phi_instruction) {
        const struct MirInsn *phi = &mir.insns[phi_instruction];
        int instruction;

        if (phi->opcode != MIR_PHI || phi->dst < 0 ||
            !mir_value_has_use(phi->dst))
            continue;
        for (instruction = mir_phi_physical_start(phi_instruction);
             instruction < phi_instruction;
             ++instruction) {
            MIR_LIVE_CLEAR(live_in, instruction, phi->dst);
            MIR_LIVE_CLEAR(live_out, instruction, phi->dst);
        }
    }
}

/* Item 20d (mir-migration-plan-to-100pct.md): permanent (non-disposable)
 * wide-coloring probe for mir_try_emit_homed_scalar_cfg. Re-runs the
 * shared allocator with allow_wide_colors=1 using the persisted
 * mir.live_in/mir.live_out (Item 20d part 1) and reports whether every
 * wide (4-byte long) value fits in one of the two pair colors with zero
 * spills. The homed emitter supports transfers between HL:DE and BC:IY;
 * wide values crossing calls still spill because neither pair is wholly
 * callee-saved.
 *
 * A bounded hybrid candidate may retain one wide spill alongside
 * narrow spills. The homed emitter owns width-aware slots and PHI copies;
 * larger spill sets still fall back to the universal spilled backend.
 *
 * mir.allocation_colors/allocation_spills/allocation_spill_count are
 * shared, per-function state that other selectors later in the same
 * dispatch chain read if mir_try_emit_homed_scalar_cfg ultimately
 * rejects the function for any other reason (see mir_try_emit_z80's
 * dispatch order) - so a failed or unused probe must restore the
 * original width-blind coloring exactly, not leave the wide attempt's
 * side effects behind. */
int mir_probe_wide_colors_for_homed(
    const unsigned char *rematerializable, int bounded_hybrid)
{
    int value_count = mir.next_value;
    int *saved_colors;
    int *saved_spills;
    int saved_spill_count;
    struct MirAllocationSummary summary;
    MirLiveWord *textual_live_in = NULL;
    MirLiveWord *textual_live_out = NULL;
    int *textual_colors = NULL;
    int narrow_spills = 0;
    int wide_spills = 0;
    int ok;
    int value;

    if (mir.live_in == NULL || mir.live_out == NULL || value_count == 0)
        return 0;
    saved_colors = (int *)malloc((size_t)value_count * sizeof(*saved_colors));
    saved_spills = (int *)malloc((size_t)value_count * sizeof(*saved_spills));
    if (saved_colors == NULL || saved_spills == NULL) {
        free(saved_colors);
        free(saved_spills);
        return 0;
    }
    memcpy(saved_colors, mir.allocation_colors,
           (size_t)value_count * sizeof(*saved_colors));
    memcpy(saved_spills, mir.allocation_spills,
           (size_t)value_count * sizeof(*saved_spills));
    saved_spill_count = mir.allocation_spill_count;

    if (mir_physical_phi_liveness_needs_stable_recoloring(
            mir.live_out)) {
        size_t bytes = MIR_LIVE_MATRIX_WORDS(mir.count, value_count) *
                       sizeof(MirLiveWord);

        textual_live_in = (MirLiveWord *)malloc(bytes);
        textual_live_out = (MirLiveWord *)malloc(bytes);
        textual_colors =
            (int *)malloc((size_t)value_count * sizeof(*textual_colors));
        if (textual_live_in == NULL || textual_live_out == NULL ||
            textual_colors == NULL)
            fatal("out of memory preserving wide MIR allocation");
        memcpy(textual_live_in, mir.live_in, bytes);
        memcpy(textual_live_out, mir.live_out, bytes);
        mir_clear_physical_phi_liveness(
            textual_live_in, textual_live_out);
        mir_allocate_registers(
            textual_live_in, textual_live_out, &summary, 1,
            rematerializable, bounded_hybrid);
        memcpy(textual_colors, mir.allocation_colors,
               (size_t)value_count * sizeof(*textual_colors));
    }
    mir_allocate_registers_stable(
        mir.live_in, mir.live_out, &summary, 1,
        rematerializable, bounded_hybrid, textual_colors);
    free(textual_colors);
    free(textual_live_out);
    free(textual_live_in);

    for (value = 0; value < mir.allocation_spill_count; ++value) {
        int member;
        int width = 0;

        for (member = 0; member < value_count; ++member)
            if (mir.allocation_spills[member] == value) {
                const struct MirInsn *definition = mir_definition(member);
                int member_width =
                    definition != NULL ? type_size(definition->type) : 0;
                if (member_width > width)
                    width = member_width;
            }
        if (width <= 2)
            ++narrow_spills;
        else
            ++wide_spills;
    }
    ok = bounded_hybrid
             ? mir.allocation_spill_count <= 4 && wide_spills <= 1
             : summary.spills == 0;
    if (mir.allocation_spill_count != 0 &&
        getenv("DCC_MIR_HOMED_REPORT") != NULL)
    {
        fprintf(stderr,
                "; MIR homed-wide-color function=%s narrow-spills=%d "
                "wide-spills=%d\n",
                mir.name, narrow_spills, wide_spills);
        for (value = 0; value < value_count; ++value)
            if (mir.allocation_spills[value] >= 0) {
                const struct MirInsn *definition = mir_definition(value);
                fprintf(stderr,
                        "; MIR homed-wide-color-spill function=%s value=%d "
                        "opcode=%s type=%d spill=%d\n",
                        mir.name, value,
                        definition != NULL
                            ? mir_opcode_name(definition->opcode) : "none",
                        definition != NULL ? definition->type : 0,
                        mir.allocation_spills[value]);
            }
    }
    if (!ok) {
        memcpy(mir.allocation_colors, saved_colors,
               (size_t)value_count * sizeof(*saved_colors));
        memcpy(mir.allocation_spills, saved_spills,
               (size_t)value_count * sizeof(*saved_spills));
        mir.allocation_spill_count = saved_spill_count;
    }
    free(saved_colors);
    free(saved_spills);
    return ok;
}

struct MirCallPrototype {
    int has_proto;
    int parameter_count;
    int variadic;
    int return_type;
    const int *parameter_types;
};

static int mir_call_prototypes_match(const struct MirCallPrototype *left,
                                     const struct MirCallPrototype *right)
{
    int parameter;

    if (!left->has_proto || !right->has_proto ||
        left->parameter_count != right->parameter_count ||
        left->variadic != right->variadic ||
        left->return_type != right->return_type ||
        left->parameter_count < 0 ||
        left->parameter_count > MAX_PROTO_PARAMS)
        return 0;
    for (parameter = 0; parameter < left->parameter_count; ++parameter)
        if (left->parameter_types[parameter] !=
            right->parameter_types[parameter])
            return 0;
    return 1;
}

static void mir_resolve_value_call_prototype(
    int value, int call_instruction, int depth,
    unsigned char *states, struct MirCallPrototype *cache,
    struct MirCallPrototype *prototype)
{
    const struct MirInsn *source = NULL;
    const struct Sym *callee;
    int declared;
    int definition;

    memset(prototype, 0, sizeof(*prototype));
    if (value < 0 || value >= mir.next_value || depth > mir.next_value)
        return;
    if (states[value] == 2) {
        *prototype = cache[value];
        return;
    }
    if (states[value] == 1)
        return;
    states[value] = 1;
    for (definition = 0; definition < call_instruction; ++definition)
        if (mir.insns[definition].dst == value) {
            source = &mir.insns[definition];
            break;
        }
    if (source == NULL)
        goto resolved;
    if (source->opcode == MIR_PHI) {
        struct MirCallPrototype left;
        struct MirCallPrototype right;

        mir_resolve_value_call_prototype(
            source->src1, call_instruction, depth + 1, states, cache, &left);
        mir_resolve_value_call_prototype(
            source->src2, call_instruction, depth + 1, states, cache, &right);
        if (mir_call_prototypes_match(&left, &right))
            *prototype = left;
        goto resolved;
    }
    if (source->opcode == MIR_ADDRESS) {
        callee = find_global(source->name);
        if (callee != NULL && callee->storage == SC_FUNC &&
            callee->has_proto) {
            prototype->has_proto = 1;
            prototype->parameter_count = callee->proto_nargs;
            prototype->variadic = callee->proto_variadic;
            prototype->return_type = callee->type;
            prototype->parameter_types = callee->proto_types;
        }
        goto resolved;
    }
    if (source->opcode != MIR_LOAD && source->opcode != MIR_PARAM)
        goto resolved;
    declared = mir_declared_index(source->name);
    if (declared >= 0) {
        if (mir.declared_has_proto[declared]) {
            prototype->has_proto = 1;
            prototype->parameter_count = mir.declared_proto_nargs[declared];
            prototype->variadic = mir.declared_proto_variadic[declared];
            prototype->return_type =
                mir.declared_funcptr_return_types[declared];
            prototype->parameter_types =
                mir.declared_proto_types[declared];
        }
    } else {
        callee = find_global(source->name);
        if (callee != NULL && callee->has_proto) {
            prototype->has_proto = 1;
            prototype->parameter_count = callee->proto_nargs;
            prototype->variadic = callee->proto_variadic;
            prototype->return_type = callee->is_funcptr
                ? callee->funcptr_return_type : callee->type;
            prototype->parameter_types = callee->proto_types;
        }
    }
resolved:
    cache[value] = *prototype;
    states[value] = 2;
}

static void mir_resolve_call_prototype(const struct MirInsn *call,
                                       int call_instruction,
                                       struct MirCallPrototype *prototype)
{
    const struct Sym *callee = NULL;

    memset(prototype, 0, sizeof(*prototype));
    if (call->secondary_offset >= 0 &&
        call->secondary_offset < mir.next_call_id &&
        call->secondary_offset < mir.call_signature_capacity &&
        mir.call_signatures[call->secondary_offset].present) {
        const struct MirCallSignature *signature =
            &mir.call_signatures[call->secondary_offset];

        if (signature->has_proto) {
            prototype->has_proto = 1;
            prototype->parameter_count = signature->parameter_count;
            prototype->variadic = signature->variadic;
            prototype->return_type = signature->return_type;
            prototype->parameter_types = signature->parameter_types;
        }
        return;
    }
    if (!strcmp(call->name, "<indirect>") && call->src1 >= 0) {
        unsigned char *states = (unsigned char *)calloc(
            (size_t)mir.next_value, sizeof(*states));
        struct MirCallPrototype *cache = (struct MirCallPrototype *)calloc(
            (size_t)mir.next_value, sizeof(*cache));

        if (mir.next_value > 0 && (states == NULL || cache == NULL))
            fatal("out of memory resolving MIR call prototype");
        mir_resolve_value_call_prototype(
            call->src1, call_instruction, 0, states, cache, prototype);
        free(states);
        free(cache);
        return;
    }
    callee = find_global(call->name);
    if (callee != NULL && callee->has_proto) {
        prototype->has_proto = 1;
        prototype->parameter_count = callee->proto_nargs;
        prototype->variadic = callee->proto_variadic;
        prototype->return_type = callee->type;
        prototype->parameter_types = callee->proto_types;
    }
}

static int mir_verify_structure(void)
{
    unsigned char *labels;
    unsigned char *definitions;
    unsigned char *calls;
    int instruction;
    int valid = 1;

    if (mir.count < 0 || mir.count > mir.capacity || mir.next_value < 0 ||
        mir.next_label < 0 || mir.next_call_id < 0 ||
        mir.object_count < 0 ||
        mir.object_count > (int)(sizeof(mir.objects) / sizeof(mir.objects[0])) ||
        (mir.next_value > 0 &&
         (size_t)mir.count > (size_t)-1 / (size_t)mir.next_value) ||
        (mir.count > 0 && mir.insns == NULL)) {
        fprintf(stderr, "; MIR %s: invalid function dimensions\n", mir.name);
        return 0;
    }
    labels = (unsigned char *)calloc((size_t)mir.next_label, 1);
    definitions = (unsigned char *)calloc((size_t)mir.next_value, 1);
    calls = (unsigned char *)calloc((size_t)mir.next_call_id, 1);
    if ((mir.next_label > 0 && labels == NULL) ||
        (mir.next_value > 0 && definitions == NULL) ||
        (mir.next_call_id > 0 && calls == NULL))
        fatal("out of memory verifying MIR structure");
    for (instruction = 0; instruction < mir.count; ++instruction) {
        const struct MirInsn *insn = &mir.insns[instruction];

        if (insn->opcode < MIR_NOP || insn->opcode > MIR_OPAQUE ||
            insn->src1 < -1 || insn->src1 >= mir.next_value ||
            insn->src2 < -1 || insn->src2 >= mir.next_value ||
            insn->dst < -1 || insn->dst >= mir.next_value ||
            insn->object < -1 || insn->object >= mir.object_count) {
            fprintf(stderr, "; MIR %s: instruction %d has invalid operands\n",
                    mir.name, instruction);
            valid = 0;
        }
        if (insn->dst >= 0 && insn->dst < mir.next_value)
            definitions[insn->dst] = 1;
        if (insn->word_divmod_partner != 0) {
            int partner = insn->word_divmod_partner - 1;

            if (partner < 0 || partner >= mir.count ||
                partner == instruction || insn->opcode != MIR_BINARY ||
                type_size(insn->secondary_offset) != 2 ||
                mir.insns[partner].opcode != MIR_BINARY ||
                mir.insns[partner].word_divmod_partner != instruction + 1 ||
                mir.insns[partner].secondary_offset != insn->secondary_offset ||
                !((insn->immediate == '/' &&
                   mir.insns[partner].immediate == '%') ||
                  (insn->immediate == '%' &&
                   mir.insns[partner].immediate == '/'))) {
                fprintf(stderr, "; MIR %s: instruction %d has invalid divmod pair\n",
                        mir.name, instruction);
                valid = 0;
            }
        }
        if ((insn->opcode == MIR_BINARY || insn->opcode == MIR_PHI ||
             insn->opcode == MIR_INDEX_ADDRESS ||
             insn->opcode == MIR_STORE_INDIRECT ||
             insn->opcode == MIR_COPY_AGGREGATE) &&
            (insn->src1 < 0 || insn->src2 < 0)) {
            fprintf(stderr, "; MIR %s: instruction %d is missing operands\n",
                    mir.name, instruction);
            valid = 0;
        }
        if ((insn->opcode == MIR_UNARY || insn->opcode == MIR_BRANCH_FALSE ||
             insn->opcode == MIR_LOAD_INDIRECT || insn->opcode == MIR_STORE ||
             insn->opcode == MIR_ARG) && insn->src1 < 0) {
            fprintf(stderr, "; MIR %s: instruction %d is missing its operand\n",
                    mir.name, instruction);
            valid = 0;
        }
        if (insn->opcode == MIR_CALL || insn->opcode == MIR_CALL_AGGREGATE) {
            if (insn->secondary_offset < 0 ||
                insn->secondary_offset >= mir.next_call_id ||
                calls[insn->secondary_offset]) {
                fprintf(stderr, "; MIR %s: instruction %d has invalid call ID\n",
                        mir.name, instruction);
                valid = 0;
            } else {
                calls[insn->secondary_offset] = 1;
            }
        }
        if ((insn->opcode == MIR_CALL ||
             insn->opcode == MIR_CALL_AGGREGATE) &&
            !strcmp(insn->name, "<indirect>") && insn->src1 < 0) {
            fprintf(stderr, "; MIR %s: instruction %d has no indirect callee\n",
                    mir.name, instruction);
            valid = 0;
        }
        if (insn->opcode == MIR_LABEL) {
            if (insn->label < 0 || insn->label >= mir.next_label ||
                labels[insn->label]) {
                fprintf(stderr, "; MIR %s: instruction %d has invalid label\n",
                        mir.name, instruction);
                valid = 0;
            } else {
                labels[insn->label] = 1;
            }
        }
    }
    for (instruction = 0; instruction < mir.count; ++instruction) {
        const struct MirInsn *insn = &mir.insns[instruction];

        if ((insn->opcode == MIR_JUMP || insn->opcode == MIR_BRANCH_FALSE) &&
            (insn->label < 0 || insn->label >= mir.next_label ||
             !labels[insn->label])) {
            fprintf(stderr, "; MIR %s: instruction %d has missing branch target\n",
                    mir.name, instruction);
            valid = 0;
        }
        if (insn->opcode == MIR_PHI &&
            (insn->src1 < 0 || insn->src1 >= mir.next_value ||
             insn->src2 < 0 || insn->src2 >= mir.next_value ||
             !definitions[insn->src1] || !definitions[insn->src2] ||
             insn->phi_pred1 < 0 || insn->phi_pred1 >= mir.next_label ||
             insn->phi_pred2 < 0 || insn->phi_pred2 >= mir.next_label ||
             !labels[insn->phi_pred1] || !labels[insn->phi_pred2] ||
             insn->phi_pred1 == insn->phi_pred2)) {
            fprintf(stderr, "; MIR %s: instruction %d has invalid PHI references\n",
                    mir.name, instruction);
            valid = 0;
        }
        if (insn->opcode == MIR_ARG &&
            (insn->secondary_offset < 0 ||
             insn->secondary_offset >= mir.next_call_id ||
             !calls[insn->secondary_offset] || insn->immediate < 0)) {
            fprintf(stderr, "; MIR %s: instruction %d has invalid argument ID\n",
                    mir.name, instruction);
            valid = 0;
        }
        if (insn->opcode == MIR_ARG) {
            int prior;

            for (prior = 0; prior < instruction; ++prior) {
                const struct MirInsn *other = &mir.insns[prior];
                if (other->secondary_offset == insn->secondary_offset &&
                    ((other->opcode == MIR_ARG &&
                      other->immediate == insn->immediate) ||
                     other->opcode == MIR_CALL ||
                     other->opcode == MIR_CALL_AGGREGATE)) {
                    fprintf(stderr,
                            "; MIR %s: instruction %d has duplicate or late argument\n",
                            mir.name, instruction);
                    valid = 0;
                }
            }
            for (prior = instruction + 1; prior < mir.count; ++prior) {
                const struct MirInsn *call = &mir.insns[prior];
                struct MirCallPrototype prototype;
                int target_type = 0;

                if ((call->opcode != MIR_CALL &&
                     call->opcode != MIR_CALL_AGGREGATE) ||
                    call->secondary_offset != insn->secondary_offset)
                    continue;
                mir_resolve_call_prototype(call, prior, &prototype);
                if (prototype.has_proto && insn->immediate >= 0 &&
                    insn->immediate < prototype.parameter_count &&
                    insn->immediate < MAX_PROTO_PARAMS)
                    target_type =
                        prototype.parameter_types[insn->immediate];
                if (target_type != 0 && insn->type != target_type) {
                    fprintf(stderr,
                            "; MIR %s: instruction %d has incorrect argument ABI type\n",
                            mir.name, instruction);
                    valid = 0;
                }
                break;
            }
        }
    }
    for (instruction = 0; instruction < mir.count; ++instruction) {
        const struct MirInsn *call = &mir.insns[instruction];
        struct MirCallPrototype prototype;
        int argument_count = 0;
        long last_position = -1;
        int prior;

        if (call->opcode != MIR_CALL && call->opcode != MIR_CALL_AGGREGATE)
            continue;
        mir_resolve_call_prototype(call, instruction, &prototype);
        for (prior = 0; prior < instruction; ++prior) {
            const struct MirInsn *argument = &mir.insns[prior];
            if (argument->opcode != MIR_ARG ||
                argument->secondary_offset != call->secondary_offset)
                continue;
            ++argument_count;
            if (argument->immediate > last_position)
                last_position = argument->immediate;
        }
        if (last_position != (long)argument_count - 1 ||
            (prototype.has_proto &&
             (argument_count < prototype.parameter_count ||
              (!prototype.variadic &&
               argument_count != prototype.parameter_count)))) {
            fprintf(stderr, "; MIR %s: instruction %d has incorrect argument arity\n",
                    mir.name, instruction);
            valid = 0;
        }
    }
    free(calls);
    free(definitions);
    free(labels);
    return valid;
}

/* The original per-instruction, per-value liveness fixed point - kept as
 * the reference implementation (DCC_MIR_LIVENESS_VERIFY) and as the path
 * for MIR with an out-of-range successor, whose per-value diagnostics and
 * error count it reports. Returns that error count. */
static int mir_compute_liveness_bytes(unsigned char *live_in,
                                      unsigned char *live_out)
{
    int errors = 0;
    int changed;
    int i;

    do {
        changed = 0;
        for (i = mir.count - 1; i >= 0; --i) {
            struct MirInsn *insn = &mir.insns[i];
            unsigned char *in = &live_in[(size_t)i * mir.next_value];
            unsigned char *out = &live_out[(size_t)i * mir.next_value];
            int value;
            int successor;
            int insn_is_call = (insn->opcode == MIR_CALL ||
                                 insn->opcode == MIR_CALL_AGGREGATE);
            /* mir_first_phi_or_block_end(successor) and the predecessor's
             * block label (mir_block_label_before) don't depend on `value`,
             * but this loop evaluates every value for every instruction on
             * every fixed-point iteration - precompute both once per
             * instruction instead of once per (successor, value) pair, the
             * same loop-invariant-hoisting rationale as insn_is_call above.
             * successors[] is fixed-size 2 (struct MirInsn), so these are
             * too. */
            int successor_valid[2];
            int successor_is_phi[2];
            int successor_phi_first[2];
            int predecessor_label = -1;
            int predecessor_label_known = 0;

            for (successor = 0; successor < insn->successor_count; ++successor) {
                successor_valid[successor] =
                    insn->successors[successor] >= 0 &&
                    insn->successors[successor] < mir.count;
                if (!successor_valid[successor]) {
                    successor_is_phi[successor] = 0;
                    continue;
                }
                successor_phi_first[successor] =
                    mir_first_phi_or_block_end(insn->successors[successor]);
                successor_is_phi[successor] =
                    successor_phi_first[successor] >= 0 &&
                    successor_phi_first[successor] < mir.count &&
                    mir.insns[successor_phi_first[successor]].opcode == MIR_PHI;
                if (successor_is_phi[successor] && !predecessor_label_known) {
                    predecessor_label = mir_block_label_before(i);
                    predecessor_label_known = 1;
                }
            }

            for (value = 0; value < mir.next_value; ++value) {
                int next_out = 0;
                int next_in;
                for (successor = 0; successor < insn->successor_count; ++successor) {
                    if (!successor_valid[successor]) {
                        fprintf(stderr,
                                "; MIR %s: instruction %d has invalid successor %d\n",
                                mir.name, i, insn->successors[successor]);
                        ++errors;
                        continue;
                    }
                    next_out |= live_in[(size_t)insn->successors[successor] *
                                        mir.next_value + value];
                    if (successor_is_phi[successor]) {
                        int first = successor_phi_first[successor];
                        /* Widenings can separate PHIs in the same header. */
                        for (; first >= 0;
                             first = mir_next_phi_in_block(
                                 insn->successors[successor], first + 1)) {
                            const struct MirInsn *phi = &mir.insns[first];
                            if ((predecessor_label == phi->phi_pred1 &&
                                 value == phi->src1) ||
                                (predecessor_label == phi->phi_pred2 &&
                                 value == phi->src2)) {
                                next_out = 1;
                                break;
                            }
                        }
                    }
                }
                next_in = next_out && value != insn->dst;
                if (insn->opcode != MIR_PHI &&
                    (value == insn->src1 || value == insn->src2))
                    next_in = 1;
                if (insn_is_call && mir_call_uses_value(insn, value))
                    next_in = 1;
                if (out[value] != next_out || in[value] != next_in) {
                    out[value] = (unsigned char)next_out;
                    in[value] = (unsigned char)next_in;
                    changed = 1;
                }
            }
        }
    } while (changed);
    return errors;
}

/* Runs mir_compute_liveness_bytes into scratch byte matrices and packs the
 * result into the bitset matrices - the path for MIR the bitset version
 * declines (an out-of-range successor). Returns its error count. */
static int mir_compute_liveness_packed(MirLiveWord *live_in,
                                       MirLiveWord *live_out)
{
    size_t size = (size_t)mir.count * mir.next_value;
    unsigned char *bytes_in = (unsigned char *)calloc(size ? size : 1, 1);
    unsigned char *bytes_out = (unsigned char *)calloc(size ? size : 1, 1);
    int errors;
    int value;
    int i;

    if (bytes_in == NULL || bytes_out == NULL)
        fatal("out of memory verifying MIR");
    errors = mir_compute_liveness_bytes(bytes_in, bytes_out);
    for (i = 0; i < mir.count; ++i)
        for (value = 0; value < mir.next_value; ++value) {
            if (bytes_in[(size_t)i * mir.next_value + value])
                MIR_LIVE_SET(live_in, i, value);
            if (bytes_out[(size_t)i * mir.next_value + value])
                MIR_LIVE_SET(live_out, i, value);
        }
    free(bytes_in);
    free(bytes_out);
    return errors;
}

static int mir_liveness_verify_enabled(void)
{
    static int flag = -1;
    if (flag < 0)
        flag = getenv("DCC_MIR_LIVENESS_VERIFY") != NULL;
    return flag;
}

/* The same liveness fixed point as mir_compute_liveness_bytes, on 64-bit
 * bitsets with each instruction's transfer function precomputed once:
 *     out[i] = OR over successors s of (in[s] | phi inputs on edge i->s)
 *     in[i]  = (out[i] - {dst}) | uses (src1/src2/call args; none for PHI)
 * Both start empty and only grow, so iterating to a fixed point yields the
 * same least solution the byte version computes - but at one word per 64
 * values instead of re-deriving every (instruction, value) pair, including
 * a scan of the successor's phis, on every iteration. That was the single
 * largest self-time cost for a large function. live_in/live_out must be
 * zeroed MIR_LIVE_MATRIX_WORDS(mir.count, mir.next_value) matrices.
 *
 * Returns 0, leaving the matrices untouched, if any successor is out of
 * range - the byte version reports those per value. Requires the def-use
 * cache scope to be active (mir_next_use). DCC_MIR_LIVENESS_VERIFY=1 also
 * runs the byte version and fatals if the matrices differ. */
static int mir_compute_liveness_bitsets(MirLiveWord *live_in,
                                        MirLiveWord *live_out)
{
    int count = mir.count;
    int values = mir.next_value;
    size_t words = ((size_t)values + 63) / 64;
    unsigned long long *in_bits;
    unsigned long long *out_bits;
    unsigned long long *gen_bits;
    unsigned long long *phi_bits;
    unsigned long long *next_out;
    int changed;
    int value;
    int i;

    if (count == 0 || values == 0)
        return 1;
    for (i = 0; i < count; ++i) {
        int successor;
        for (successor = 0; successor < mir.insns[i].successor_count;
             ++successor)
            if (mir.insns[i].successors[successor] < 0 ||
                mir.insns[i].successors[successor] >= count)
                return 0;
    }
    in_bits = live_in;
    out_bits = live_out;
    gen_bits = (unsigned long long *)calloc((size_t)count * words,
                                            sizeof(*gen_bits));
    phi_bits = (unsigned long long *)calloc((size_t)count * words,
                                            sizeof(*phi_bits));
    next_out = (unsigned long long *)malloc(words * sizeof(*next_out));
    if (in_bits == NULL || out_bits == NULL || gen_bits == NULL ||
        phi_bits == NULL || next_out == NULL)
        fatal("out of memory computing MIR liveness");

    /* gen: every non-PHI instruction using the value - mir_next_use's use
     * test is exactly the byte version's src1/src2/mir_call_uses_value. */
    for (value = 0; value < values; ++value) {
        int use;
        for (use = mir_next_use(value, -1); use >= 0;
             use = mir_next_use(value, use))
            if (mir.insns[use].opcode != MIR_PHI)
                gen_bits[(size_t)use * words + (size_t)value / 64] |=
                    1ULL << (value % 64);
    }
    /* Phi inputs flowing along each edge out of instruction i. */
    for (i = 0; i < count; ++i) {
        const struct MirInsn *insn = &mir.insns[i];
        unsigned long long *phi_row = &phi_bits[(size_t)i * words];
        int predecessor_label = -1;
        int predecessor_label_known = 0;
        int successor;

        for (successor = 0; successor < insn->successor_count; ++successor) {
            int first = mir_first_phi_or_block_end(insn->successors[successor]);

            if (first < 0 || first >= count ||
                mir.insns[first].opcode != MIR_PHI)
                continue;
            if (!predecessor_label_known) {
                predecessor_label = mir_block_label_before(i);
                predecessor_label_known = 1;
            }
            /* Match the emitter's block-bounded, interleaved PHI scan. */
            for (; first >= 0;
                 first = mir_next_phi_in_block(
                     insn->successors[successor], first + 1)) {
                const struct MirInsn *phi = &mir.insns[first];

                if (predecessor_label == phi->phi_pred1 &&
                    phi->src1 >= 0 && phi->src1 < values)
                    phi_row[phi->src1 / 64] |= 1ULL << (phi->src1 % 64);
                if (predecessor_label == phi->phi_pred2 &&
                    phi->src2 >= 0 && phi->src2 < values)
                    phi_row[phi->src2 / 64] |= 1ULL << (phi->src2 % 64);
            }
        }
    }

    do {
        changed = 0;
        for (i = count - 1; i >= 0; --i) {
            const struct MirInsn *insn = &mir.insns[i];
            unsigned long long *in_row = &in_bits[(size_t)i * words];
            unsigned long long *out_row = &out_bits[(size_t)i * words];
            const unsigned long long *gen_row = &gen_bits[(size_t)i * words];
            const unsigned long long *phi_row = &phi_bits[(size_t)i * words];
            size_t kill_word = words;
            unsigned long long kill_mask = 0;
            size_t word;
            int successor;

            if (insn->dst >= 0 && insn->dst < values) {
                kill_word = (size_t)insn->dst / 64;
                kill_mask = 1ULL << (insn->dst % 64);
            }
            memcpy(next_out, phi_row, words * sizeof(*next_out));
            for (successor = 0; successor < insn->successor_count;
                 ++successor) {
                const unsigned long long *successor_in =
                    &in_bits[(size_t)insn->successors[successor] * words];
                for (word = 0; word < words; ++word)
                    next_out[word] |= successor_in[word];
            }
            for (word = 0; word < words; ++word) {
                unsigned long long next_in = next_out[word];

                if (word == kill_word)
                    next_in &= ~kill_mask;
                next_in |= gen_row[word];
                if (out_row[word] != next_out[word] ||
                    in_row[word] != next_in) {
                    out_row[word] = next_out[word];
                    in_row[word] = next_in;
                    changed = 1;
                }
            }
        }
    } while (changed);

    free(gen_bits);
    free(phi_bits);
    free(next_out);

    if (mir_liveness_verify_enabled()) {
        size_t size = MIR_LIVE_MATRIX_WORDS(count, values);
        MirLiveWord *reference_in = (MirLiveWord *)calloc(size, sizeof(*reference_in));
        MirLiveWord *reference_out = (MirLiveWord *)calloc(size, sizeof(*reference_out));
        size_t cell;

        if (reference_in == NULL || reference_out == NULL)
            fatal("out of memory verifying MIR liveness");
        if (mir_compute_liveness_packed(reference_in, reference_out) != 0)
            fatal("MIR liveness reference rejected verified successors");
        /* Compare complete words, including unused tail bits. The packed
         * reference still computes the independent byte fixed point. */
        for (cell = 0; cell < size; ++cell) {
            if (live_in[cell] != reference_in[cell] ||
                live_out[cell] != reference_out[cell]) {
                fprintf(stderr,
                        "; MIR LIVENESS MISMATCH function=%s "
                        "instruction=%d word=%lu\n",
                        mir.name, (int)(cell / words),
                        (unsigned long)(cell % words));
                fatal("MIR liveness mismatch");
            }
        }
        free(reference_in);
        free(reference_out);
    }
    return 1;
}

/* Byte stores and anonymous integer expressions propagate low-bit demand.
 * Calls, PHIs and unknown operations require the complete value. */
static int mir_low_bit_demand(int value, int *budget)
{
    int demand = 0;
    int i;

    if (--*budget < 0)
        return 32;
    for (i = 0; i < mir.count; ++i) {
        const struct MirInsn *use = &mir.insns[i];
        int needed;

        if (use->opcode == MIR_NOP)
            continue;
        if (mir_call_uses_value(use, value))
            return 32;
        if (use->src1 != value && use->src2 != value)
            continue;
        if ((use->opcode == MIR_STORE && use->src1 == value &&
             use->memory_size == 1 && type_size(use->type) == 1 &&
             !type_is_bool(use->type) && use->bit_width == 0) ||
            (use->src2 == value && mir_is_nonvolatile_byte_store(use))) {
            if (demand < 8)
                demand = 8;
            continue;
        }
        if (use->dst < 0 || type_is_float(use->type) ||
            type_ptr_depth(use->type) != 0 ||
            type_is_bool(use->type))
            return 32;
        if (use->opcode == MIR_UNARY &&
            (use->immediate == 0 || use->immediate == '-' ||
             use->immediate == '~')) {
            const struct MirInsn *source = mir_definition(value);
            needed = mir_low_bit_demand(use->dst, budget);
            /* A byte cast that keeps the signedness emits no code: its H is
             * the source's H, so a word consumer of the result needs the
             * source extended. */
            if (needed > type_size(use->type) * 8 &&
                !(use->immediate == 0 && type_size(use->type) == 1 &&
                  source != NULL && type_size(source->type) == 1 &&
                  (source->type & TYPE_UNSIGNED) == (use->type & TYPE_UNSIGNED)))
                needed = type_size(use->type) * 8;
        } else if (use->opcode == MIR_BINARY &&
                   (use->immediate == '+' || use->immediate == '-' ||
                    use->immediate == '*' || use->immediate == '&' || use->immediate == '|' ||
                    use->immediate == '^') &&
                   !type_is_float(use->secondary_offset) &&
                   type_ptr_depth(use->secondary_offset) == 0) {
            needed = mir_low_bit_demand(use->dst, budget);
            if (use->immediate == '&') {
                const struct MirInsn *other = mir_mutable_definition(
                    use->src1 == value ? use->src2 : use->src1);
                if (other != NULL && other->opcode == MIR_CONST) {
                    unsigned long mask =
                        (unsigned long)other->immediate & 0xffffffffUL;
                    int bits = 0;
                    while (mask != 0) {
                        ++bits;
                        mask >>= 1;
                    }
                    if (needed > bits)
                        needed = bits;
                }
            }
        } else {
            return 32;
        }
        if (needed > demand)
            demand = needed;
        if (demand >= 32)
            return 32;
    }
    return demand;
}

int mir_value_low_bit_demand(int value)
{
    int budget = 64;

    return mir_low_bit_demand(value, &budget);
}

static int mir_narrow_demanded_right_shifts(void)
{
    int i;
    int changed = 0;

    for (i = 0; i < mir.count; ++i) {
        struct MirInsn *cast = &mir.insns[i];
        struct MirInsn *shift;
        struct MirInsn *count;
        const struct MirInsn *source;
        int budget = 64;
        int demand;

        if (cast->opcode != MIR_UNARY || cast->immediate != 0 ||
            type_size(cast->type) != 2 || type_is_float(cast->type) ||
            type_ptr_depth(cast->type) != 0 ||
            (cast->memory_flags & ~512) != 0)
            continue;
        shift = mir_mutable_definition(cast->src1);
        if (shift == NULL || shift->opcode != MIR_BINARY ||
            shift->immediate != TOK_SHR || shift->memory_flags != 0 ||
            type_size(shift->type) != 4 ||
            type_is_float(shift->type) ||
            type_ptr_depth(shift->type) != 0 ||
            type_size(shift->secondary_offset) != 4 ||
            type_is_float(shift->secondary_offset) ||
            type_ptr_depth(shift->secondary_offset) != 0 ||
            mir_value_use_count(shift->dst) != 1)
            continue;
        count = mir_mutable_definition(shift->src2);
        source = mir_mutable_definition(shift->src1);
        if (count == NULL || count->opcode != MIR_CONST ||
            count->immediate <= 0 || count->immediate >= 16 ||
            (type_size(count->type) == 4 &&
             mir_value_use_count(count->dst) != 1) ||
            source == NULL || type_size(source->type) != 4 ||
            type_is_float(source->type) ||
            type_ptr_depth(source->type) != 0)
            continue;
        demand = mir_low_bit_demand(cast->dst, &budget);
        if (demand == 0 || demand > 16 - count->immediate)
            continue;

        /* The demanded bits all originate in the low word. Move the
         * truncation before the shift without changing any source load. */
        cast->opcode = MIR_BINARY;
        cast->src2 = shift->src2;
        cast->immediate = TOK_SHR;
        cast->secondary_offset = TYPE_INT | TYPE_UNSIGNED;
        cast->memory_flags = 0;
        shift->opcode = MIR_UNARY;
        shift->src2 = -1;
        shift->immediate = 0;
        shift->type = TYPE_INT | TYPE_UNSIGNED;
        shift->secondary_offset = 0;
        if (type_size(count->type) == 4) {
            count->type = TYPE_INT;
            count->memory_flags &= ~MIR_MEMORY_FLAG_DEFERRED_WIDE_CONST;
        }
        ++changed;
    }
    mir_invalidate_use_cache();
    return changed;
}

/* Modular integer arithmetic needs only its demanded low bits. Keep all
 * original loads/calls, and insert explicit operand conversions so allocation
 * and helper selection see the same word-width operation as emission. Division,
 * right shifts and variable left shifts cannot discard their high bits here. */
static int mir_narrow_demanded_arithmetic(void)
{
    int i, changed = 0;

    for (i = mir.count - 1; i >= 0; --i) {
        struct MirInsn *operation = &mir.insns[i];
        int left, right, value, operand, demand;
        int binary = operation->opcode == MIR_BINARY;
        int unary = operation->opcode == MIR_UNARY;

        if ((!binary && !unary) || type_size(operation->type) != 4 ||
            type_is_float(operation->type) || type_ptr_depth(operation->type) ||
            operation->memory_flags != 0 || operation->word_divmod_partner != 0)
            continue;
        if (binary && (type_size(operation->secondary_offset) != 4 ||
            type_is_float(operation->secondary_offset) ||
            type_ptr_depth(operation->secondary_offset) ||
            (operation->immediate != '+' && operation->immediate != '-' &&
             operation->immediate != '*' && operation->immediate != '&' &&
             operation->immediate != '|' && operation->immediate != '^')))
            continue;
        if (unary && operation->immediate != '-' && operation->immediate != '~')
            continue;
        demand = mir_value_low_bit_demand(operation->dst);
        if (demand <= 0 || demand > 16)
            continue;
        left = operation->src1;
        right = operation->src2;
        operation->type = TYPE_INT | TYPE_UNSIGNED;
        operation->secondary_offset = binary ? operation->type : 0;
        for (operand = 0; operand < (binary ? 2 : 1); ++operand) {
            struct MirInsn *conversion;
            value = mir_new_value();
            conversion = mir_insert_instruction_before(i, MIR_UNARY);
            conversion->dst = value;
            conversion->src1 = operand == 0 ? left : right;
            conversion->type = TYPE_INT | TYPE_UNSIGNED;
            conversion->immediate = 0;
            ++i;
            if (operand == 0)
                mir.insns[i].src1 = value;
            else
                mir.insns[i].src2 = value;
        }
        i -= binary ? 2 : 1;
        mir_invalidate_use_cache();
        ++changed;
    }
    return changed;
}

/* A nonvolatile integer load whose high bits have no consumer can read
 * just its low byte. Preserve the original address and evaluation point;
 * volatile accesses, bit-fields and full-width consumers retain their width. */
int mir_narrow_demanded_loads(void)
{
    int i, changed = 0;

    for (i = 0; i < mir.count; ++i) {
        struct MirInsn *load = &mir.insns[i];
        int demand;

        if (load->opcode != MIR_LOAD_INDIRECT || load->memory_flags != 0 ||
            load->bit_width != 0 || type_is_float(load->type) ||
            type_ptr_depth(load->type) != 0 ||
            (load->memory_size != 2 && load->memory_size != 4) ||
            type_size(load->type) != load->memory_size)
            continue;
        demand = mir_value_low_bit_demand(load->dst);
        if (demand <= 0 || demand > 8)
            continue;
        {
            int address = load->src1;
            int byte_address = mir_new_value();
            struct MirInsn *cast = mir_insert_instruction_before(i, MIR_UNARY);
            cast->dst = byte_address;
            cast->src1 = address;
            cast->type = type_add_ptr(TYPE_CHAR | TYPE_UNSIGNED);
            cast->immediate = 0;
            load = &mir.insns[++i];
            load->src1 = byte_address;
            load->type = TYPE_CHAR | TYPE_UNSIGNED;
            load->memory_size = 1;
        }
        ++changed;
    }
    if (changed)
        mir_invalidate_use_cache();
    return changed;
}

/* A normalized unsigned byte already represents the same numeric value
 * after promotion to a word, or a cast back to unsigned byte. Preserve loads
 * and their evaluation order; only alias the redundant conversion result. */
int mir_fold_normalized_byte_conversions(void)
{
    int i, changed = 0;
    int scope = mir_use_cache_scope_active;

    mir_use_cache_scope_active = 0;
    mir_invalidate_use_cache();
    for (i = 0; i < mir.count; ++i) {
        struct MirInsn *cast = &mir.insns[i];
        const struct MirInsn *source;
        if (cast->opcode != MIR_UNARY || cast->immediate != 0 ||
            cast->memory_flags != 0 || type_is_float(cast->type) ||
            type_ptr_depth(cast->type) != 0 || type_is_bool(cast->type) ||
            (cast->type != (TYPE_CHAR | TYPE_UNSIGNED) && type_size(cast->type) != 2))
            continue;
        source = mir_definition(cast->src1);
        if (source == NULL || source->type != (TYPE_CHAR | TYPE_UNSIGNED) ||
            !mir_value_is_normalized_byte(source->dst, source->type, 0))
            continue;
        mir_replace_value_uses(cast->dst, cast->src1);
        mir_make_nop(cast);
        mir_invalidate_use_cache();
        ++changed;
    }
    mir_use_cache_scope_active = scope;
    return changed;
}

/* Remove one instruction, keeping divmod-partner, debug and declaration
 * coordinates attached to the instructions that follow it (the inverse of
 * mir_insert_instruction_before). */
static void mir_remove_instruction(int index)
{
    int declaration;
    int declaration_count;
    int event;
    int event_count;
    int old_count = mir.count;

    if (index < 0 || index >= mir.count)
        return;
    memmove(&mir.insns[index], &mir.insns[index + 1],
            (size_t)(mir.count - index - 1) * sizeof(*mir.insns));
    --mir.count;
    for (event = 0; event < mir.count; ++event)
        if (mir.insns[event].word_divmod_partner > index + 1)
            --mir.insns[event].word_divmod_partner;
    event_count = mir.debug_events != NULL ? mir.debug_event_count : 0;
    if (event_count < 0)
        event_count = 0;
    if (event_count > mir.debug_event_capacity)
        event_count = mir.debug_event_capacity;
    mir_invalidate_debug_event_index();
    for (event = 0; event < event_count; ++event)
        if (mir.debug_events[event].point > index &&
            mir.debug_events[event].point <= old_count)
            --mir.debug_events[event].point;
    declaration_count = mir.declaration_count;
    if (declaration_count < 0)
        declaration_count = 0;
    if (declaration_count > mir.declaration_capacity)
        declaration_count = mir.declaration_capacity;
    for (declaration = 0; declaration < declaration_count; ++declaration) {
        if (mir.declaration_placeholders[declaration] > index &&
            mir.declaration_placeholders[declaration] < old_count)
            --mir.declaration_placeholders[declaration];
        if (mir.declaration_scope_ends[declaration] > index &&
            mir.declaration_scope_ends[declaration] <= old_count)
            --mir.declaration_scope_ends[declaration];
    }
}

static int mir_is_plain_integer_type(int type)
{
    return type != 0 && !type_is_float(type) && !type_is_bool(type) &&
           !type_is_struct_object(type) && type_ptr_depth(type) == 0;
}

enum MirConversionRole {
    MIR_CONVERSION_ROLE_NONE,
    MIR_CONVERSION_ROLE_STORE_VALUE,
    MIR_CONVERSION_ROLE_SHIFT_COUNT,
    MIR_CONVERSION_ROLE_BINARY_OPERAND,
    MIR_CONVERSION_ROLE_RETURN_VALUE
};

/* The explicit width conversion that feeds operand `slot` of
 * mir.insns[index] and may be left implicit, or -1. The emitters extend a
 * narrow operand, stored value, shift count or returned value by its own
 * type, so a single-use integer conversion that only feeds such a consumer
 * is redundant. Roles: an indirect-store value widened 1/2 -> 2/4 bytes or
 * narrowed 2 -> 1, and stored in no more than the converted size; a shift
 * count of any integer type narrowed or widened to at most 2 bytes; a
 * non-shift binary operand
 * whose conversion width is the computation width (not a 16-bit division or
 * remainder); a 1/2-byte return value widened to the 2-byte return type.
 * Every role excludes constants, bit-fields, bool, pointers, object-tagged
 * and volatile accesses. A byte that feeds a binary operand or a return is
 * promoted implicitly only when its high byte is known clean: a typed u8
 * `n++` keeps debris there. */
static int mir_implicit_conversion_site(int index, int slot)
{
    const struct MirInsn *consumer = &mir.insns[index];
    const struct MirInsn *found;
    const struct MirInsn *source;
    int operand = slot == 0 ? consumer->src1 : consumer->src2;
    int op = (int)consumer->immediate;
    int role;
    int source_bytes;
    int widened_bytes;

    if (consumer->opcode == MIR_STORE_INDIRECT && slot == 1)
        role = MIR_CONVERSION_ROLE_STORE_VALUE;
    else if (consumer->opcode == MIR_BINARY && slot == 1 &&
             (op == TOK_SHL || op == TOK_SHR))
        role = MIR_CONVERSION_ROLE_SHIFT_COUNT;
    else if (consumer->opcode == MIR_BINARY && op != TOK_SHL && op != TOK_SHR)
        role = MIR_CONVERSION_ROLE_BINARY_OPERAND;
    else if (consumer->opcode == MIR_RETURN && slot == 0)
        role = MIR_CONVERSION_ROLE_RETURN_VALUE;
    else
        return -1;
    if (operand < 0 || consumer->bit_width != 0 ||
        (consumer->memory_flags & MIR_MEMORY_FLAG_VOLATILE) != 0 ||
        (role != MIR_CONVERSION_ROLE_RETURN_VALUE &&
         !mir_is_plain_integer_type(consumer->type)))
        return -1;
    found = mir_definition(operand);
    if (found == NULL || found->opcode != MIR_UNARY || found->immediate != 0 ||
        found->memory_flags != 0 || found->src1 < 0 || found->object >= 0 ||
        found->name[0] != 0 || !mir_is_plain_integer_type(found->type) ||
        mir_value_use_count(found->dst) != 1)
        return -1;
    source = mir_definition(found->src1);
    if (source == NULL || source->opcode == MIR_CONST ||
        source->bit_width != 0 || !mir_is_plain_integer_type(source->type))
        return -1;
    source_bytes = type_size(source->type);
    widened_bytes = type_size(found->type);
    if (widened_bytes < source_bytes && role != MIR_CONVERSION_ROLE_SHIFT_COUNT &&
        role != MIR_CONVERSION_ROLE_STORE_VALUE)
        return -1;
    if ((role == MIR_CONVERSION_ROLE_BINARY_OPERAND ||
         role == MIR_CONVERSION_ROLE_RETURN_VALUE) &&
        source_bytes == 1 &&
        !mir_value_is_normalized_byte(source->dst, source->type, 0))
        return -1;
    if (role == MIR_CONVERSION_ROLE_SHIFT_COUNT) {
        if (type_size(consumer->type) > 2 ||
            type_size(consumer->secondary_offset) > 2 || widened_bytes > 2)
            return -1;
    } else if (role == MIR_CONVERSION_ROLE_STORE_VALUE) {
        int store_bytes = type_size(consumer->type);

        if ((consumer->memory_size != 0 &&
             consumer->memory_size != store_bytes) ||
            (source_bytes != 1 && source_bytes != 2) ||
            widened_bytes == source_bytes ||
            (store_bytes != 1 && store_bytes != 2 && store_bytes != 4) ||
            store_bytes > widened_bytes)
            return -1;
    } else if (role == MIR_CONVERSION_ROLE_BINARY_OPERAND) {
        int computed = consumer->secondary_offset;

        if (!mir_is_plain_integer_type(computed) ||
            type_size(computed) != widened_bytes ||
            (widened_bytes == 2 && (op == '/' || op == '%')))
            return -1;
    } else {
        if (!mir_is_plain_integer_type(mir.return_type) ||
            type_size(mir.return_type) != 2 || widened_bytes != 2 ||
            source_bytes > 2)
            return -1;
    }
    return (int)(found - mir.insns);
}

/* With `apply` clear, report whether any conversion could be folded and
 * leave the MIR untouched. Otherwise replace each such conversion's use by
 * its source and delete the conversion (not a nop: a placeholder between a
 * constant and its consumer defeats the selectors' adjacency checks).
 * Returns the number of conversions found or folded. */
static int mir_scan_implicit_conversions(int apply)
{
    unsigned char *folded = NULL;
    int i, changed = 0;

    for (i = 0; i < mir.count; ++i) {
        int slot;

        for (slot = 0; slot < 2; ++slot) {
            struct MirInsn *consumer = &mir.insns[i];
            int conversion = mir_implicit_conversion_site(i, slot);

            if (conversion < 0)
                continue;
            if (!apply)
                return 1;
            if (folded == NULL) {
                folded = (unsigned char *)calloc((size_t)mir.count, 1);
                if (folded == NULL)
                    fatal("out of memory folding MIR conversions");
            }
            if (slot == 0)
                consumer->src1 = mir.insns[conversion].src1;
            else
                consumer->src2 = mir.insns[conversion].src1;
            folded[conversion] = 1;
            mir_make_nop(&mir.insns[conversion]);
            mir_invalidate_use_cache();
            ++changed;
        }
    }
    for (i = mir.count - 1; changed && i >= 0; --i)
        if (folded[i])
            mir_remove_instruction(i);
    free(folded);
    if (changed)
        mir_invalidate_use_cache();
    return changed;
}

int mir_has_implicit_conversion_fold(void)
{
    return mir_scan_implicit_conversions(0);
}

int mir_fold_implicit_conversions(void)
{
    return mir_scan_implicit_conversions(1);
}

/* A step that may stand between the left operand of a wide add and the
 * widening of its right operand: storing the left operand, or loading the
 * right one from memory. */
static int mir_wide_add_operand_step(const struct MirInsn *insn)
{
    return insn->opcode == MIR_NOP || insn->opcode == MIR_CONST ||
           insn->opcode == MIR_ADDRESS || insn->opcode == MIR_INDEX_ADDRESS ||
           insn->opcode == MIR_LOAD_INDIRECT || insn->opcode == MIR_LOAD ||
           insn->opcode == MIR_STORE;
}

/* Fold a 16 -> 32-bit widening into the 32-bit add it feeds. The widening
 * is the right operand of the add and the only instruction between it and
 * the single-use computed left operand (a binary operation or a call). That
 * placement keeps the left operand from reaching the add in DE:HL, so the
 * selector parks it in a frame slot and the add goes through a reload and a
 * carry handoff (about 22 bytes and 110 T-states more per site). Without the
 * widening the add takes the narrow operand in HL and extends it itself.
 *
 * Sound for signed and unsigned sources alike: mir_implicit_conversion_site
 * accepts only a plain integer source (no bool, pointer, float or bit-field),
 * and a 32-bit add widens its narrow operand by that operand's own type,
 * zero-extending an unsigned source and sign-extending a signed one. That is
 * what the removed conversion computed, since C widens by the type being
 * converted and the 32-bit computation type is the conversion's result type.
 *
 * The fold is not always a win (a signed widening folded into `v * 10 + c`
 * lost the byte-narrowed specialisation of pint's scan_number), so it must
 * never run unconditionally. mir_end_function runs it as normalization pass
 * 12 and adopts the folded function only when
 * mir_normalized_alternative_dominates and mir_generated_stream_is_better
 * accept it. It also must not run inside mir_verify_and_dump, where the
 * successors are computed before such a removal. Returns the number of
 * widenings folded. */
int mir_fold_wide_add_extensions(void)
{
    int i, changed = 0;

    for (i = 0; i < mir.count; ++i) {
        struct MirInsn *consumer = &mir.insns[i];
        const struct MirInsn *left;
        int conversion;
        int previous;
        int next;

        if (consumer->opcode != MIR_BINARY || consumer->immediate != '+' ||
            type_size(consumer->secondary_offset) != 4)
            continue;
        conversion = mir_implicit_conversion_site(i, 1);
        if (conversion < 0 ||
            type_size(mir_definition(mir.insns[conversion].src1)->type) > 2)
            continue;
        left = mir_definition(consumer->src1);
        if (left == NULL ||
            (left->opcode != MIR_BINARY && left->opcode != MIR_CALL) ||
            mir_value_use_count(consumer->src1) != 1)
            continue;
        for (previous = conversion - 1;
             previous >= 0 && &mir.insns[previous] != left &&
             mir_wide_add_operand_step(&mir.insns[previous]);
             --previous)
            ;
        for (next = conversion + 1;
             next < i && mir.insns[next].opcode == MIR_NOP; ++next)
            ;
        if (previous < 0 || &mir.insns[previous] != left || next != i)
            continue;
        consumer->src2 = mir.insns[conversion].src1;
        mir_remove_instruction(conversion);
        mir_invalidate_use_cache();
        ++changed;
        --i;
    }
    return changed;
}

/* Collect a closed, nontrapping address calculation invariant in a natural
 * loop. Loads are permitted only from unescaped scalar homes with no writes
 * in the loop; arbitrary memory reads and calls are never speculated. */
static int mir_collect_invariant_address(int value, int head, int back,
    int *components, int *count, int depth)
{
    const struct MirInsn *d = mir_definition(value);
    int at, i;

    if (d == NULL || depth > 16)
        return 0;
    at = (int)(d - mir.insns);
    if (at < head)
        return mir_instruction_dominates_by_reachability(at, head);
    if (at > back || d->memory_flags != 0)
        return 0;
    for (i = 0; i < *count; ++i)
        if (components[i] == at)
            return 1;
    switch (d->opcode) {
    case MIR_CONST:
    case MIR_ADDRESS:
        break;
    case MIR_LOAD:
        if (d->object < 0 || d->object >= mir.object_count ||
            (mir.objects[d->object].storage != SC_LOCAL &&
             mir.objects[d->object].storage != SC_PARAM) ||
            mir_object_address_taken(d->object) || d->bit_width != 0 ||
            type_size(d->type) > 2 || type_is_float(d->type))
            return 0;
        for (i = head; i <= back; ++i)
            if (mir.insns[i].opcode == MIR_CALL ||
                mir.insns[i].opcode == MIR_CALL_AGGREGATE ||
                mir.insns[i].opcode == MIR_OPAQUE)
                return 0;
        for (i = head; i <= back; ++i)
            if ((mir.insns[i].opcode == MIR_STORE ||
                 mir.insns[i].opcode == MIR_VLA_SAVE ||
                 mir.insns[i].opcode == MIR_VLA_RESTORE) &&
                mir.insns[i].object == d->object)
                return 0;
        break;
    case MIR_MEMBER_ADDRESS:
        if (!mir_collect_invariant_address(d->src1, head, back,
                                           components, count, depth + 1))
            return 0;
        break;
    case MIR_INDEX_ADDRESS:
        if (!mir_collect_invariant_address(d->src1, head, back,
                                           components, count, depth + 1) ||
            !mir_collect_invariant_address(d->src2, head, back,
                                           components, count, depth + 1))
            return 0;
        break;
    default:
        return 0;
    }
    if (*count >= 16)
        return 0;
    components[(*count)++] = at;
    return 1;
}

/* Give an unlabeled byte-loop entry a precise predecessor identity.
 * Running as a normalization alternative keeps existing exact schedules
 * available when their original CFG is already better. */
int mir_label_byte_loop_preheader(void)
{
    int head, i, has_byte, back, start;

    if (opt_debug || mir.has_vla || mir.has_runtime_stride_param || mir.count > 1000)
        return 0;
    for (head = 1; head < mir.count; ++head) {
        if (mir.insns[head].opcode != MIR_LABEL ||
            mir.insns[head - 1].opcode == MIR_JUMP ||
            mir.insns[head - 1].opcode == MIR_BRANCH_FALSE ||
            mir.insns[head - 1].opcode == MIR_RETURN)
            continue;
        start = mir_block_start_for_instruction(head - 1);
        if (mir.insns[start].opcode == MIR_LABEL)
            continue;
        has_byte = 0;
        for (i = head + 1; i < mir.count && i < head + 10; ++i) {
            if (mir.insns[i].opcode == MIR_BRANCH_FALSE || mir.insns[i].opcode == MIR_LABEL)
                break;
            if (mir.insns[i].opcode == MIR_LOAD && mir.insns[i].object >= 0 &&
                mir.insns[i].type == (TYPE_CHAR | TYPE_UNSIGNED) &&
                mir.insns[i].memory_flags == 0 &&
                !mir_object_address_taken(mir.insns[i].object))
                has_byte = 1;
        }
        if (!has_byte)
            continue;
        for (back = i + 1; back < mir.count; ++back)
            if (mir.insns[back].opcode == MIR_JUMP &&
                mir.insns[back].label == mir.insns[head].label) {
                int label = mir_new_label();
                struct MirInsn *entry = mir_insert_instruction_before(start, MIR_LABEL);
                entry->label = label;
                mir_invalidate_use_cache();
                return 1;
            }
    }
    return 0;
}

int mir_hoist_loop_address(void)
{
    int back, head, i, j, edge;

    if (opt_debug || mir.has_vla || mir.has_runtime_stride_param || mir.count > 1000)
        return 0;
    for (back = 0; back < mir.count; ++back) {
        int single_entry = 1;
        if (mir.insns[back].opcode != MIR_JUMP)
            continue;
        head = mir_find_label(mir.insns[back].label);
        if (head <= 0 || head >= back)
            continue;
        /* Keep this transformation to byte-index loops. Hoisting addresses
         * in larger word-indexed kernels can add long-lived spills and make
         * already strength-reduced code larger after peephole optimization. */
        {
            int byte_index = 0;
            for (i = head + 1; i < back && i < head + 12; ++i) {
                if (mir.insns[i].opcode == MIR_BRANCH_FALSE ||
                    mir.insns[i].opcode == MIR_LABEL)
                    break;
                if (mir.insns[i].opcode == MIR_PHI &&
                    mir.insns[i].type == (TYPE_CHAR | TYPE_UNSIGNED))
                    byte_index = 1;
            }
            if (!byte_index)
                continue;
        }
        for (i = 0; i < mir.count && single_entry; ++i) {
            if (i >= head && i <= back)
                continue;
            for (edge = 0; edge < mir.insns[i].successor_count; ++edge) {
                int target = mir.insns[i].successors[edge];
                if (target >= head && target <= back &&
                    !(i == head - 1 && target == head &&
                      mir.insns[i].opcode != MIR_JUMP &&
                      mir.insns[i].opcode != MIR_BRANCH_FALSE))
                    single_entry = 0;
            }
        }
        if (!single_entry)
            continue;
        for (i = head + 1; i < back; ++i) {
            int components[16], count = 0, safe = 1;
            struct MirInsn copies[16];
            if (mir.insns[i].opcode != MIR_INDEX_ADDRESS ||
                mir.insns[i].immediate <= 1 ||
                !mir_collect_invariant_address(mir.insns[i].dst, head, back,
                                               components, &count, 0))
                continue;
            for (j = 0; j < count; ++j) {
                int use;
                copies[j] = mir.insns[components[j]];
                for (use = mir_next_use(copies[j].dst, -1); use >= 0;
                     use = mir_next_use(copies[j].dst, use))
                    if (use < head || use > back)
                        safe = 0;
            }
            if (!safe)
                continue;
            for (j = 0; j < count; ++j)
                mir_make_nop(&mir.insns[components[j]]);
            for (j = 0; j < count; ++j) {
                struct MirInsn *inserted =
                    mir_insert_instruction_before(head + j, copies[j].opcode);
                *inserted = copies[j];
            }
            mir_invalidate_use_cache();
            return 1;
        }
    }
    return 0;
}

/* A narrow constant just folded from a unary that a long operation reads
 * unconverted (a nested-block local's `22L <= ~k`) takes the operation's
 * type, extended by its own, as the repair pass gives such constants. */
static void mir_extend_folded_long_operand(int value)
{
    const struct MirInsn *use;
    int use_index;

    if (value < 0 || mir_value_use_count(value) != 1 ||
        (use_index = mir_next_use(value, -1)) < 0)
        return;
    use = &mir.insns[use_index];
    if (use->opcode != MIR_BINARY ||
        type_size(use->secondary_offset) != 4 ||
        type_ptr_depth(use->secondary_offset) != 0 ||
        type_is_float(use->secondary_offset) ||
        (use->src2 == value &&
         (use->immediate == TOK_SHL || use->immediate == TOK_SHR)))
        return;
    mir_extend_deferred_constant(value, use->secondary_offset);
}

/* Negating a single-use integer comparison needs the opposite predicate,
 * not a materialized boolean followed by a second truth test. */
static int mir_fold_integer_comparison_not(int index)
{
    struct MirInsn *unary=&mir.insns[index], *compare;
    int operation,i;
    if (unary->opcode!=MIR_UNARY || unary->immediate!='!') return 0;
    compare=mir_mutable_definition(unary->src1);
    if (compare==NULL || compare->opcode!=MIR_BINARY ||
        type_is_float(compare->secondary_offset) ||
        type_size(compare->secondary_offset)>2 || mir_value_use_count(compare->dst)!=1)
        return 0;
    operation=(int)compare->immediate;
    switch(operation) {
    case '<': operation=TOK_GE;break;
    case '>': operation=TOK_LE;break;
    case TOK_LE: operation='>';break;
    case TOK_GE: operation='<';break;
    case TOK_EQ: operation=TOK_NE;break;
    case TOK_NE: operation=TOK_EQ;break;
    default:return 0;
    }
    for (i=(int)(compare-mir.insns)+1;i<index;++i)
        if (mir.insns[i].opcode!=MIR_NOP) return 0;
    unary->opcode=MIR_BINARY; unary->src1=compare->src1; unary->src2=compare->src2;
    unary->secondary_offset=compare->secondary_offset; unary->immediate=operation;
    unary->deferred_operand_types=compare->deferred_operand_types;
    compare->opcode=MIR_NOP; compare->dst=compare->src1=compare->src2=-1;
    mir_invalidate_use_cache();
    return 1;
}

/* The false edge of an integer truth branch proves its SSA value zero.
 * Continue down the unlabeled fallthrough chain only; no other path can
 * enter it. This commonly removes redundant byte-counter exit checks. */
static int mir_fold_byte_false_edge_checks(void)
{
    int i,j,k,changed=0;
    for (i=0;i<mir.count;++i) {
        const struct MirInsn *branch=&mir.insns[i];
        const struct MirInsn *value;
        int target,predecessors=0;
        if (branch->opcode!=MIR_BRANCH_FALSE) continue;
        value=mir_definition(branch->src1);
        if (value==NULL || type_size(value->type)!=1 || type_is_bool(value->type)) continue;
        target=mir_find_label(branch->label);
        if (target<=i) continue;
        for (j=0;j<mir.count;++j)
            for (k=0;k<mir.insns[j].successor_count;++k)
                if (mir.insns[j].successors[k]==target) ++predecessors;
        if (predecessors!=1) continue;
        for (j=target+1;j<mir.count;++j) {
            struct MirInsn *c=&mir.insns[j];
            const struct MirInsn *rhs,*lhs;
            int depth;
            if (c->opcode==MIR_LABEL || c->opcode==MIR_JUMP ||
                c->opcode==MIR_RETURN || c->opcode==MIR_OPAQUE) break;
            if (c->opcode!=MIR_BINARY || (c->immediate!=TOK_EQ && c->immediate!=TOK_NE)) continue;
            rhs=mir_definition(c->src2); lhs=mir_definition(c->src1);
            if (rhs==NULL || rhs->opcode!=MIR_CONST || rhs->immediate!=0) continue;
            for (depth=0;depth<4 && lhs!=NULL && lhs!=value;++depth) {
                if (lhs->opcode!=MIR_UNARY || lhs->immediate!=0 ||
                    type_is_float(lhs->type) || type_ptr_depth(lhs->type)>0) break;
                lhs=mir_definition(lhs->src1);
            }
            if (lhs!=value) continue;
            c->opcode=MIR_CONST; c->src1=c->src2=-1;
            c->immediate=c->immediate==TOK_EQ; c->secondary_offset=0;
            ++changed; mir_invalidate_use_cache();
        }
    }
    return changed;
}

static void mir_remove_never_taken_return_arm(int compare_index)
{
    struct MirInsn *compare=&mir.insns[compare_index],*branch;
    int use,target,i,last;
    if (compare->opcode!=MIR_CONST || compare->immediate!=0 ||
        mir_value_use_count(compare->dst)!=1) return;
    use=mir_next_use(compare->dst,-1);
    if (use<compare_index) return;
    branch=&mir.insns[use];
    if (branch->opcode!=MIR_BRANCH_FALSE || branch->src1!=compare->dst) return;
    target=mir_find_label(branch->label);
    if (target<=use) return;
    last=-1;
    for (i=use+1;i<target;++i) {
        if (mir.insns[i].opcode==MIR_LABEL || mir.insns[i].opcode==MIR_JUMP ||
            mir.insns[i].opcode==MIR_BRANCH_FALSE) return;
        if (mir.insns[i].opcode!=MIR_NOP) last=i;
    }
    if (last<0 || mir.insns[last].opcode!=MIR_RETURN) return;
    for (i=use+1;i<target;++i) {
        mir.insns[i].opcode=MIR_NOP;
        mir.insns[i].dst=mir.insns[i].src1=mir.insns[i].src2=-1;
    }
    branch->opcode=MIR_JUMP; branch->src1=-1;
    compare->opcode=MIR_NOP; compare->dst=-1;
    mir_invalidate_use_cache();
}

/* Hoist one pure unsigned parameter/literal expression in a small call-free
 * kernel. The natural loop must have a single fallthrough entry, and the
 * parameter must have neither writes nor an escaped address. Moving only
 * unsigned add/subtract/bitwise operations cannot introduce traps on a path
 * that skips the loop body. Run before candidate snapshots so insertion also
 * preserves lexical/debug coordinates through the existing insertion API. */
int mir_hoist_readonly_parameter_expression(void)
{
    int back, head, i, j, edge;
    if (opt_debug || mir.has_vla || mir.local_bytes != 0)
        return 0;
    for (i = 0; i < mir.count; ++i)
        if (mir.insns[i].opcode == MIR_CALL ||
            mir.insns[i].opcode == MIR_CALL_AGGREGATE ||
            mir.insns[i].opcode == MIR_OPAQUE ||
            mir.insns[i].word_divmod_partner != 0)
            return 0;
    for (back = 0; back < mir.count; ++back) {
        const struct MirInsn *jump = &mir.insns[back];
        int single_entry = 1;
        if (jump->opcode != MIR_JUMP)
            continue;
        head = mir_find_label(jump->label);
        if (head <= 0 || head >= back)
            continue;
        for (i = 0; i < mir.count && single_entry; ++i) {
            if (i >= head && i <= back)
                continue;
            for (edge = 0; edge < mir.insns[i].successor_count; ++edge) {
                int target = mir.insns[i].successors[edge];
                if (target >= head && target <= back &&
                    !(i == head - 1 && target == head &&
                      mir.insns[i].opcode != MIR_JUMP &&
                      mir.insns[i].opcode != MIR_BRANCH_FALSE))
                    single_entry = 0;
            }
        }
        if (!single_entry)
            continue;
        for (i = head + 1; i < back; ++i) {
            const struct MirInsn *expression = &mir.insns[i];
            const struct MirInsn *parameter, *constant;
            struct MirInsn expression_copy, constant_copy;
            struct MirInsn *inserted;
            int parameter_index, constant_index, write = 0;
            int move_constant;
            if (expression->opcode != MIR_BINARY ||
                expression->type != (TYPE_LONG | TYPE_UNSIGNED) ||
                expression->secondary_offset != expression->type ||
                (expression->immediate != '+' && expression->immediate != '-' &&
                 expression->immediate != '&' && expression->immediate != '|' &&
                 expression->immediate != '^') || expression->memory_flags != 0)
                continue;
            parameter = mir_definition(expression->src1);
            constant = mir_definition(expression->src2);
            if (parameter == NULL || parameter->opcode != MIR_PARAM ||
                parameter->type != expression->type || parameter->memory_flags != 0 ||
                parameter->object < 0 || parameter->object >= mir.object_count ||
                mir.objects[parameter->object].storage != SC_PARAM ||
                mir_object_address_taken(parameter->object) ||
                constant == NULL || constant->opcode != MIR_CONST ||
                type_is_float(constant->type) || mir_value_use_count(constant->dst) != 1)
                continue;
            parameter_index = (int)(parameter - mir.insns);
            constant_index = (int)(constant - mir.insns);
            if (parameter_index >= head || constant_index >= i)
                continue;
            for (j = 0; j < mir.count; ++j)
                if (mir.insns[j].opcode == MIR_STORE &&
                    (mir.insns[j].object == parameter->object ||
                     !strcmp(mir.insns[j].name, parameter->name)))
                    write = 1;
            if (write)
                continue;
            for (j = mir_next_use(expression->dst, -1); j >= 0;
                 j = mir_next_use(expression->dst, j))
                if (j < head || j > back)
                    write = 1;
            if (write)
                continue;
            expression_copy = *expression;
            constant_copy = *constant;
            move_constant = constant_index >= head;
            mir.insns[i].opcode = MIR_NOP;
            mir.insns[i].dst = mir.insns[i].src1 = mir.insns[i].src2 = -1;
            if (move_constant) {
                mir.insns[constant_index].opcode = MIR_NOP;
                mir.insns[constant_index].dst = -1;
                inserted = mir_insert_instruction_before(head++, MIR_CONST);
                *inserted = constant_copy;
            }
            inserted = mir_insert_instruction_before(head, MIR_BINARY);
            *inserted = expression_copy;
            mir_invalidate_use_cache();
            return 1;
        }
    }
    return 0;
}

/* A zero-initialized unsigned byte updated once at the do-while backedge
 * reaches zero within 256 iterations. A zero-based word PHI incremented
 * once on that same cycle cannot exceed 256. Reject calls and inner cycles,
 * and require the exact PHI/backedge association rather than infer a bound
 * merely from the variable's spelling or its byte type. */
static int mir_fold_byte_cycle_word_bounds(void)
{
    int i,j,k,changed=0;
    for (i=0;i<mir.count;++i) {
        const struct MirInsn *byte=&mir.insns[i], *entry,*step,*one,*condition;
        int head,label,back=-1,condition_at,safe=1;
        if (byte->opcode!=MIR_PHI || byte->type!=(TYPE_CHAR|TYPE_UNSIGNED)) continue;
        entry=mir_definition(byte->src1); step=mir_definition(byte->src2);
        if (entry==NULL || entry->opcode!=MIR_CONST || entry->immediate!=0 ||
            step==NULL || step->opcode!=MIR_BINARY || step->src1!=byte->dst ||
            step->type!=byte->type || step->narrowed_for_counter_update ||
            (step->immediate!='+' && step->immediate!='-')) continue;
        one=mir_definition(step->src2);
        if (one==NULL || one->opcode!=MIR_CONST || one->immediate!=1) continue;
        label=mir_block_label_before(i); head=mir_find_label(label);
        if (head<0) continue;
        for (j=i+1;j<mir.count;++j)
            if (mir.insns[j].opcode==MIR_JUMP && mir.insns[j].label==label) {
                back=j; break;
            }
        if (back<0 || mir_block_label_before(back)!=byte->phi_pred2) continue;
        condition_at=back-1;
        while(condition_at>i && (mir.insns[condition_at].opcode==MIR_NOP ||
              mir.insns[condition_at].opcode==MIR_LABEL)) --condition_at;
        condition=&mir.insns[condition_at];
        if (condition->opcode!=MIR_BRANCH_FALSE || condition->src1!=step->dst) continue;
        for (j=head+1;j<back;++j) {
            const struct MirInsn *d=&mir.insns[j];
            if (d->opcode==MIR_CALL || d->opcode==MIR_CALL_AGGREGATE || d->opcode==MIR_OPAQUE ||
                ((d->opcode==MIR_JUMP || d->opcode==MIR_BRANCH_FALSE) &&
                 mir_find_label(d->label)<=j)) { safe=0; break; }
        }
        if (!safe) continue;
        for (j=head+1;j<(int)(step-mir.insns);++j) {
            const struct MirInsn *word=&mir.insns[j],*initial,*increment,*amount;
            if (word->opcode!=MIR_PHI || word->type!=(TYPE_INT|TYPE_UNSIGNED) ||
                word->phi_pred1!=byte->phi_pred1 || word->phi_pred2!=byte->phi_pred2) continue;
            initial=mir_definition(word->src1); increment=mir_definition(word->src2);
            if (initial==NULL || initial->opcode!=MIR_CONST || initial->immediate!=0 ||
                increment==NULL || increment->opcode!=MIR_BINARY ||
                increment->immediate!='+' || increment->src1!=word->dst ||
                increment->type!=word->type || increment>=step) continue;
            amount=mir_definition(increment->src2);
            if (amount==NULL || amount->opcode!=MIR_CONST || amount->immediate!=1) continue;
            for (k=(int)(increment-mir.insns)+1;k<(int)(step-mir.insns);++k) {
                struct MirInsn *compare=&mir.insns[k];
                const struct MirInsn *bound;
                long limit; int result=-1;
                if (compare->opcode!=MIR_BINARY || compare->src1!=increment->dst ||
                    compare->secondary_offset!=(TYPE_INT|TYPE_UNSIGNED)) continue;
                bound=mir_definition(compare->src2);
                if (bound==NULL || bound->opcode!=MIR_CONST) continue;
                limit=bound->immediate;
                if (limit<256L || limit>65535L) continue;
                if (compare->immediate=='>') result=0;
                else if (compare->immediate==TOK_LE) result=1;
                else if (limit>256L && compare->immediate=='<') result=1;
                else if (limit>256L && compare->immediate==TOK_GE) result=0;
                if (result<0) continue;
                compare->opcode=MIR_CONST; compare->src1=compare->src2=-1;
                compare->immediate=result; compare->secondary_offset=0;
                ++changed; mir_invalidate_use_cache();
                mir_remove_never_taken_return_arm(k);
            }
        }
    }
    return changed;
}

/* Both promoted unsigned bytes lie in 0..255. Their integer promotions
 * may be bypassed and the comparison performed unsigned without changing
 * equality or ordering. Keep the byte-producing conversions themselves. */
static int mir_fold_promoted_byte_comparisons(void)
{
    int i, changed=0;
    for(i=0;i<mir.count;++i) {
        struct MirInsn *c=&mir.insns[i], *a, *b;
        const struct MirInsn *x, *y;
        int av,bv;
        if(c->opcode!=MIR_BINARY || !is_cmp_op((int)c->immediate) ||
           c->secondary_offset!=TYPE_INT) continue;
        a=mir_mutable_definition(c->src1); b=mir_mutable_definition(c->src2);
        if(a==NULL || b==NULL || a->opcode!=MIR_UNARY || b->opcode!=MIR_UNARY ||
           a->immediate!=0 || b->immediate!=0 || a->type!=TYPE_INT || b->type!=TYPE_INT)
            continue;
        x=mir_definition(a->src1); y=mir_definition(b->src1);
        if(x==NULL || y==NULL || x->type!=(TYPE_CHAR|TYPE_UNSIGNED) ||
           y->type!=(TYPE_CHAR|TYPE_UNSIGNED)) continue;
        av=a->dst; bv=b->dst;
        c->src1=a->src1; c->src2=b->src1;
        c->secondary_offset=TYPE_INT|TYPE_UNSIGNED;
        if(mir_value_use_count(av)==0) { a->opcode=MIR_NOP; a->dst=a->src1=-1; }
        if(mir_value_use_count(bv)==0) { b->opcode=MIR_NOP; b->dst=b->src1=-1; }
        mir_invalidate_use_cache(); ++changed;
    }
    return changed;
}

/* Rewrite division before allocation and helper-clobber planning. Doing this
 * only in the spill emitter leaves forwarding plans built for a helper call. */
static int mir_reduce_unsigned_power_divisions(void)
{
    int i,changed=0;
    for(i=0;i<mir.count;++i) {
        struct MirInsn *d=&mir.insns[i],*constant;
        unsigned long bits;
        int shift=0;
        if(d->opcode!=MIR_BINARY || (d->immediate!='/' && d->immediate!='%') ||
           d->type!=(TYPE_INT|TYPE_UNSIGNED) || d->secondary_offset!=d->type ||
           d->word_divmod_partner!=0) continue;
        constant=mir_mutable_definition(d->src2);
        if(constant==NULL || constant->opcode!=MIR_CONST ||
           mir_value_use_count(constant->dst)!=1) continue;
        bits=(unsigned long)constant->immediate&65535UL;
        if(bits==0 || (bits&(bits-1))!=0) continue;
        while(bits>1) { bits>>=1; ++shift; }
        if(d->immediate=='/') {
            constant->immediate=shift; constant->type=TYPE_INT;
            d->immediate=TOK_SHR;
        } else {
            constant->immediate=((unsigned long)constant->immediate&65535UL)-1;
            d->immediate='&';
        }
        mir_invalidate_use_cache(); ++changed;
    }
    return changed;
}

static int mir_fold_promoted_byte_right_shifts(void)
{
    int i,changed=0;
    for(i=0;i<mir.count;++i) {
        struct MirInsn *d=&mir.insns[i];
        const struct MirInsn *count,*source;
        if(d->opcode!=MIR_BINARY || d->immediate!=TOK_SHR ||
           type_size(d->secondary_offset)!=2 || type_is_float(d->secondary_offset) ||
           type_ptr_depth(d->secondary_offset)!=0) continue;
        count=mir_definition(d->src2); source=mir_definition(d->src1);
        if(count==NULL || count->opcode!=MIR_CONST || count->immediate<8 ||
           count->immediate>=16 || source==NULL) continue;
        if(source->opcode==MIR_UNARY && source->immediate==0 &&
           type_size(source->type)==2 && !type_is_float(source->type) &&
           type_ptr_depth(source->type)==0) source=mir_definition(source->src1);
        if(source==NULL || source->type!=(TYPE_CHAR|TYPE_UNSIGNED)) continue;
        d->opcode=MIR_CONST; d->src1=d->src2=-1; d->immediate=0;
        d->secondary_offset=0;
        mir_invalidate_use_cache(); ++changed;
    }
    return changed;
}

static int mir_equal_integer_values(int left,int right,int *budget)
{
    const struct MirInsn *a=mir_definition(left),*b=mir_definition(right);
    const struct MirInsn *ba,*bb;
    if(--*budget<0 || a==NULL || b==NULL) return 0;
    if(left==right) return 1;
    ba=mir_unsigned_byte_origin_for_equality(left);
    bb=mir_unsigned_byte_origin_for_equality(right);
    if(ba!=NULL && bb!=NULL) return mir_low_byte_expressions_equal(ba->dst,bb->dst,budget);
    if(a->type!=b->type) return 0;
    if(mir_byte_fold_sources_equal(left,right)) return 1;
    if(a->opcode==MIR_CONST && b->opcode==MIR_CONST) return a->immediate==b->immediate;
    if(a->opcode!=b->opcode || (a->opcode!=MIR_BINARY && a->opcode!=MIR_UNARY) ||
       a->immediate!=b->immediate || a->secondary_offset!=b->secondary_offset ||
       a->memory_flags || b->memory_flags || type_size(a->type)>2 || type_is_float(a->type) ||
       type_ptr_depth(a->type)!=0) return 0;
    return mir_equal_integer_values(a->src1,b->src1,budget) &&
           (a->opcode==MIR_UNARY || mir_equal_integer_values(a->src2,b->src2,budget));
}

/* Return whether two captured predicates agree or are complements. */
static int mir_predicates_related(int left,int right,int *opposite,int depth)
{
    const struct MirInsn *a=mir_definition(left),*b=mir_definition(right);
    int x=0,y=0,budget=64,op1,op2;
    if(depth>8 || a==NULL || b==NULL) return 0;
    if(left==right) {
        if(!((a->opcode==MIR_BINARY && is_cmp_op((int)a->immediate)) ||
             (a->opcode==MIR_UNARY && a->immediate=='!') ||
             (a->opcode==MIR_CONST && (a->immediate==0 || a->immediate==1)) ||
             type_is_bool(a->type))) return 0;
        *opposite=0; return 1;
    }
    if(a->opcode==MIR_UNARY && a->immediate=='!') {
        if(!mir_predicates_related(a->src1,right,opposite,depth+1)) return 0;
        *opposite=!*opposite; return 1;
    }
    if(b->opcode==MIR_UNARY && b->immediate=='!') {
        if(!mir_predicates_related(left,b->src1,opposite,depth+1)) return 0;
        *opposite=!*opposite; return 1;
    }
    if(a->opcode!=MIR_BINARY || b->opcode!=MIR_BINARY ||
       !is_cmp_op((int)a->immediate) || !is_cmp_op((int)b->immediate) ||
       a->secondary_offset!=b->secondary_offset || type_size(a->secondary_offset)!=2 ||
       type_is_float(a->secondary_offset)) return 0;
    op1=(int)a->immediate; op2=(int)b->immediate;
    if((op1==TOK_EQ || op1==TOK_NE) && (op2==TOK_EQ || op2==TOK_NE)) {
        if(mir_predicates_related(a->src1,b->src1,&x,depth+1) &&
           mir_predicates_related(a->src2,b->src2,&y,depth+1)) {
            *opposite=x^y^(op1!=op2); return 1;
        }
        budget=64;
        if(mir_equal_integer_values(a->src1,b->src2,&budget) &&
           mir_equal_integer_values(a->src2,b->src1,&budget)) {
            *opposite=op1!=op2; return 1;
        }
    }
    if(op1!=op2 && !((op1=='<' && op2==TOK_GE) || (op1==TOK_GE && op2=='<') ||
       (op1=='>' && op2==TOK_LE) || (op1==TOK_LE && op2=='>') ||
       (op1==TOK_EQ && op2==TOK_NE) || (op1==TOK_NE && op2==TOK_EQ))) return 0;
    budget=64;
    if(!mir_equal_integer_values(a->src1,b->src1,&budget) ||
       !mir_equal_integer_values(a->src2,b->src2,&budget)) return 0;
    *opposite=op1!=op2; return 1;
}

static int mir_edge_dominates_instruction(int branch,int target,int instruction)
{
    unsigned char *seen=(unsigned char *)calloc((size_t)mir.count,1);
    int *queue=(int *)malloc((size_t)mir.count*sizeof(int));
    int head=0,tail=0,i,result=1;
    if(seen==NULL || queue==NULL) fatal("out of memory checking predicate edge");
    seen[0]=1; queue[tail++]=0;
    while(head<tail) {
        int at=queue[head++];
        if(at==instruction) { result=0; break; }
        for(i=0;i<mir.insns[at].successor_count;++i) {
            int next=mir.insns[at].successors[i];
            if(at==branch && next==target) continue;
            if(!seen[next]) { seen[next]=1; queue[tail++]=next; }
        }
    }
    free(seen); free(queue); return result;
}

static int mir_fold_dominated_predicate_facts(void)
{
    int i,j,changed=0;
    if(mir.count>1000) return 0;
    for(i=0;i<mir.count;++i) {
        struct MirInsn *d=&mir.insns[i];
        if(d->opcode!=MIR_BINARY || !is_cmp_op((int)d->immediate)) continue;
        for(j=0;j<i;++j) {
            const struct MirInsn *branch=&mir.insns[j];
            int opposite=0,known=-1,target;
            if(branch->opcode!=MIR_BRANCH_FALSE ||
               !mir_predicates_related(branch->src1,d->dst,&opposite,0)) continue;
            target=mir_find_label(branch->label);
            if(target>=0 && mir_edge_dominates_instruction(j,target,i)) known=0;
            else if(j+1<mir.count && mir_edge_dominates_instruction(j,j+1,i)) known=1;
            if(known>=0) {
                int left=d->src1,right=d->src2;
                d->opcode=MIR_CONST; d->src1=d->src2=-1; d->secondary_offset=0;
                d->immediate=known^opposite;
                mir_invalidate_use_cache();
                mir_retire_dead_byte_expression(left); mir_retire_dead_byte_expression(right);
                ++changed; break;
            }
        }
    }
    return changed;
}

struct MirPredicateMaskField { int value; unsigned short bound; unsigned char mask,less; };
struct MirPredicateMask { int count; struct MirPredicateMaskField fields[8]; };

static int mir_append_mask_field(struct MirPredicateMask *out,int value,long bound,int mask,int less)
{
    int i;
    if(out->count>=8 || mask<=0 || mask>128 || (mask&(mask-1))) return 0;
    for(i=0;i<out->count;++i) if(out->fields[i].mask&mask) return 0;
    out->fields[out->count].value=value;
    out->fields[out->count].bound=(unsigned short)bound;
    out->fields[out->count].mask=(unsigned char)mask;
    out->fields[out->count].less=(unsigned char)less;
    ++out->count;return 1;
}

static int mir_describe_predicate_mask(int value,struct MirPredicateMask *out,int depth)
{
    const struct MirInsn *d=mir_definition(value);
    int i,j;
    if(d==NULL || depth>12) return 0;
    if(d->opcode==MIR_CONST && d->immediate==0) return 1;
    if(d->opcode==MIR_UNARY && d->immediate==0 &&
       (d->type==TYPE_INT || d->type==(TYPE_INT|TYPE_UNSIGNED) || d->type==(TYPE_CHAR|TYPE_UNSIGNED)))
        return mir_describe_predicate_mask(d->src1,out,depth+1);
    if(d->opcode==MIR_BINARY && d->immediate=='|' && type_size(d->type)==2)
        return mir_describe_predicate_mask(d->src1,out,depth+1) &&
               mir_describe_predicate_mask(d->src2,out,depth+1);
    if(d->opcode==MIR_CALL) {
        struct Sym *fn=find_global(d->name);
        int argument=-1;
        if(fn==NULL || fn->predicate_mask_count<1 || fn->predicate_mask_count>8 ||
           fn->proto_nargs!=1 || d->type!=(TYPE_INT|TYPE_UNSIGNED)) return 0;
        for(i=0;i<mir.count;++i) if(mir.insns[i].opcode==MIR_ARG &&
            mir.insns[i].secondary_offset==d->secondary_offset) {
            if(argument>=0 || mir.insns[i].type!=(TYPE_INT|TYPE_UNSIGNED)) return 0;
            argument=mir.insns[i].src1;
        }
        if(argument<0) return 0;
        for(i=0;i<fn->predicate_mask_count;++i)
            if(!mir_append_mask_field(out,argument,fn->predicate_bounds[i],fn->predicate_masks[i],fn->predicate_less[i])) return 0;
        return 1;
    }
    if(d->opcode!=MIR_PHI || type_size(d->type)!=2) return 0;
    /* Exact constant-arm conditional diamond, including predecessor labels. */
    for(i=(int)(d-mir.insns)-1;i>=0 && i>(int)(d-mir.insns)-20;--i) {
        int semantic[8],n=0,at,negated,mask,op;
        const struct MirInsn *branch=&mir.insns[i],*condition,*constant,*yes,*no;
        if(branch->opcode!=MIR_BRANCH_FALSE) continue;
        for(j=i+1;j<mir.count && n<8;++j)
            if(mir.insns[j].opcode!=MIR_NOP) semantic[n++]=j;
        if(n!=8 || semantic[7]!=(int)(d-mir.insns)) continue;
        if(mir.insns[semantic[0]].opcode!=MIR_CONST || mir.insns[semantic[1]].opcode!=MIR_LABEL ||
           mir.insns[semantic[2]].opcode!=MIR_JUMP || mir.insns[semantic[3]].opcode!=MIR_LABEL ||
           mir.insns[semantic[4]].opcode!=MIR_CONST || mir.insns[semantic[5]].opcode!=MIR_LABEL ||
           mir.insns[semantic[6]].opcode!=MIR_LABEL ||
           branch->label!=mir.insns[semantic[3]].label ||
           mir.insns[semantic[2]].label!=mir.insns[semantic[6]].label ||
           d->phi_pred1!=mir.insns[semantic[1]].label || d->phi_pred2!=mir.insns[semantic[5]].label)
            continue;
        yes=&mir.insns[semantic[0]];no=&mir.insns[semantic[4]];
        if(d->src1!=yes->dst || d->src2!=no->dst ||
           !((yes->immediate==0 && no->immediate>0) || (no->immediate==0 && yes->immediate>0))) continue;
        mask=(int)(yes->immediate|no->immediate);
        condition=mir_definition(branch->src1); negated=no->immediate!=0;
        if(condition!=NULL && condition->opcode==MIR_UNARY && condition->immediate=='!') {
            condition=mir_definition(condition->src1);negated=!negated;
        }
        if(condition==NULL || condition->opcode!=MIR_BINARY ||
           condition->secondary_offset!=(TYPE_INT|TYPE_UNSIGNED) ||
           (condition->immediate!='<' && condition->immediate!=TOK_GE)) continue;
        constant=mir_definition(condition->src2);
        if(constant==NULL || constant->opcode!=MIR_CONST || constant->immediate<0 || constant->immediate>65535L) continue;
        op=condition->immediate=='<';
        at=condition->src1;
        return mir_append_mask_field(out,at,constant->immediate,mask,op^negated);
    }
    return 0;
}

static int mir_predicate_matches_mask_field(int value,const struct MirPredicateMaskField *field,int *opposite)
{
    const struct MirInsn *d=mir_definition(value),*constant;
    int negated=0,budget=64;
    if(d!=NULL && d->opcode==MIR_UNARY && d->immediate=='!') {
        d=mir_definition(d->src1);negated=1;
    }
    if(d==NULL || d->opcode!=MIR_BINARY || d->secondary_offset!=(TYPE_INT|TYPE_UNSIGNED) ||
       (d->immediate!='<' && d->immediate!=TOK_GE)) return 0;
    constant=mir_definition(d->src2);
    if(constant==NULL || constant->opcode!=MIR_CONST || constant->immediate!=field->bound ||
       !mir_equal_integer_values(d->src1,field->value,&budget)) return 0;
    *opposite=((d->immediate=='<')!=field->less)^negated;return 1;
}

static int mir_fold_predicate_mask_facts(void)
{
    int i,j,k,n,changed=0;
    if(mir.count>1000) return 0;
    for(i=0;i<mir.count;++i) {
        const struct MirInsn *branch=&mir.insns[i],*equality;
        struct MirPredicateMask left,right;
        int target,valid=1;
        if(branch->opcode!=MIR_BRANCH_FALSE) continue;
        equality=mir_definition(branch->src1);
        if(equality==NULL || equality->opcode!=MIR_BINARY ||
           (equality->immediate!=TOK_EQ && equality->immediate!=TOK_NE) ||
           type_size(equality->secondary_offset)!=2) continue;
        memset(&left,0,sizeof(left));memset(&right,0,sizeof(right));
        if(!mir_describe_predicate_mask(equality->src1,&left,0) ||
           !mir_describe_predicate_mask(equality->src2,&right,0) ||
           left.count==0 || left.count!=right.count) continue;
        for(k=0;k<left.count;++k) {
            for(n=0;n<right.count;++n) if(left.fields[k].mask==right.fields[n].mask) break;
            if(n==right.count) { valid=0;break; }
        }
        if(!valid) continue;
        target=equality->immediate==TOK_NE?mir_find_label(branch->label):i+1;
        if(target<0) continue;
        for(j=i+1;j<mir.count;++j) {
            struct MirInsn *d=&mir.insns[j];
            if(d->opcode!=MIR_BINARY || (d->immediate!=TOK_EQ && d->immediate!=TOK_NE)) continue;
            for(k=0;k<left.count;++k) {
                int a,b,opposite=0;
                for(n=0;n<right.count;++n) if(left.fields[k].mask==right.fields[n].mask) break;
                if(n==right.count) continue;
                if((mir_predicate_matches_mask_field(d->src1,&left.fields[k],&a) &&
                    mir_predicate_matches_mask_field(d->src2,&right.fields[n],&b)) ||
                   (mir_predicate_matches_mask_field(d->src2,&left.fields[k],&a) &&
                    mir_predicate_matches_mask_field(d->src1,&right.fields[n],&b))) opposite=a^b;
                else continue;
                if(!mir_edge_dominates_instruction(i,target,j)) continue;
                a=d->src1;b=d->src2;
                opposite^=d->immediate==TOK_EQ;
                d->opcode=MIR_CONST;d->src1=d->src2=-1;d->secondary_offset=0;d->immediate=opposite;
                mir_invalidate_use_cache();mir_retire_dead_byte_expression(a);mir_retire_dead_byte_expression(b);
                ++changed;break;
            }
        }
    }
    return changed;
}

struct MirEqualityAssumption { int left,right; };
struct MirAffineValue { unsigned long coefficient,constant; };
struct MirXorValue { int atom; unsigned int mask; };

static int mir_value_is_equality_atom(int value,const struct MirEqualityAssumption *known)
{
    int budget=64;
    if(mir_equal_integer_values(value,known->left,&budget)) return 1;
    budget=64;return mir_equal_integer_values(value,known->right,&budget);
}

static int mir_describe_xor_value(int value,const struct MirEqualityAssumption *known,
    struct MirXorValue *out,int depth)
{
    const struct MirInsn *d=mir_definition(value);
    struct MirXorValue a,b;
    if(d==NULL || depth>12) return 0;
    if(mir_value_is_equality_atom(value,known)) { out->atom=1;out->mask=0;return 1; }
    if(d->opcode==MIR_CONST) { out->atom=0;out->mask=(unsigned int)d->immediate&255U;return 1; }
    if(d->opcode==MIR_UNARY && d->immediate==0 && type_size(d->type)<=2 &&
       !type_is_bool(d->type) && !type_is_float(d->type) && type_ptr_depth(d->type)==0)
        return mir_describe_xor_value(d->src1,known,out,depth+1);
    if(d->opcode!=MIR_BINARY || d->immediate!='^' || type_size(d->secondary_offset)!=2 ||
       !mir_describe_xor_value(d->src1,known,&a,depth+1) ||
       !mir_describe_xor_value(d->src2,known,&b,depth+1)) return 0;
    out->atom=a.atom^b.atom;out->mask=a.mask^b.mask;return 1;
}

static int mir_describe_affine_value(int value,const struct MirEqualityAssumption *known,
    struct MirAffineValue *out,int depth)
{
    const struct MirInsn *d=mir_definition(value),*source;
    struct MirAffineValue a,b;
    if(d==NULL || depth>12 || type_is_float(d->type) || type_ptr_depth(d->type)!=0 || type_size(d->type)>2) return 0;
    if(mir_value_is_equality_atom(value,known)) { out->coefficient=1;out->constant=0;return 1; }
    if(d->opcode==MIR_CONST) { out->coefficient=0;out->constant=(unsigned long)d->immediate&65535UL;return 1; }
    if(d->opcode==MIR_UNARY && d->immediate==0 && !type_is_bool(d->type)) {
        if(type_size(d->type)==1 && d->type!=(TYPE_CHAR|TYPE_UNSIGNED)) return 0;
        source=mir_definition(d->src1);
        if(source==NULL || (type_size(source->type)==1 && source->type!=(TYPE_CHAR|TYPE_UNSIGNED)) ||
           (type_size(d->type)==1 && !mir_value_has_unsigned_byte_range(d->src1,0))) return 0;
        return mir_describe_affine_value(d->src1,known,out,depth+1);
    }
    if(d->opcode!=MIR_BINARY || type_size(d->type)!=2 ||
       (d->immediate!='+' && d->immediate!='-' && d->immediate!='*' && d->immediate!=TOK_SHL) ||
       !mir_describe_affine_value(d->src1,known,&a,depth+1) ||
       !mir_describe_affine_value(d->src2,known,&b,depth+1)) return 0;
    if(d->immediate=='+') { out->coefficient=a.coefficient+b.coefficient;out->constant=a.constant+b.constant; }
    else if(d->immediate=='-') { out->coefficient=a.coefficient-b.coefficient;out->constant=a.constant-b.constant; }
    else if(d->immediate=='*') {
        if(a.coefficient && b.coefficient) return 0;
        out->coefficient=a.coefficient*b.constant+b.coefficient*a.constant;
        out->constant=a.constant*b.constant;
    } else {
        if(b.coefficient || b.constant>15) return 0;
        out->coefficient=a.coefficient<<b.constant;out->constant=a.constant<<b.constant;
    }
    out->coefficient&=65535UL;out->constant&=65535UL;return 1;
}

static int mir_fold_guarded_equality_arithmetic(void)
{
    int i,j,changed=0;
    if(mir.count>1000) return 0;
    for(i=0;i<mir.count;++i) {
        const struct MirInsn *branch=&mir.insns[i],*guard;
        struct MirEqualityAssumption known;
        int target,byte_guard;
        if(branch->opcode!=MIR_BRANCH_FALSE) continue;
        guard=mir_definition(branch->src1);
        if(guard==NULL || guard->opcode!=MIR_BINARY ||
           (guard->immediate!=TOK_EQ && guard->immediate!=TOK_NE) ||
           type_size(guard->secondary_offset)!=2 || type_is_float(guard->secondary_offset) ||
           type_ptr_depth(guard->secondary_offset)!=0) continue;
        known.left=guard->src1;known.right=guard->src2;
        byte_guard=mir_value_has_unsigned_byte_range(known.left,0) && mir_value_has_unsigned_byte_range(known.right,0);
        if(!byte_guard && (type_size(mir_definition(known.left)->type)!=2 ||
                          type_size(mir_definition(known.right)->type)!=2)) continue;
        target=guard->immediate==TOK_NE?mir_find_label(branch->label):i+1;
        if(target<0) continue;
        for(j=i+1;j<mir.count;++j) {
            struct MirInsn *d=&mir.insns[j];
            struct MirXorValue xa,xb;
            struct MirAffineValue a,b;
            int equal=-1,left,right,result;
            if(d->opcode!=MIR_BINARY || (d->immediate!=TOK_EQ && d->immediate!=TOK_NE) ||
               type_size(d->secondary_offset)!=2 || type_is_float(d->secondary_offset) ||
               type_ptr_depth(d->secondary_offset)!=0) continue;
            if(byte_guard && mir_value_has_unsigned_byte_range(d->src1,0) &&
               mir_value_has_unsigned_byte_range(d->src2,0) &&
               mir_describe_xor_value(d->src1,&known,&xa,0) &&
               mir_describe_xor_value(d->src2,&known,&xb,0) && xa.atom==xb.atom)
                equal=xa.mask==xb.mask;
            else if(mir_describe_affine_value(d->src1,&known,&a,0) &&
                    mir_describe_affine_value(d->src2,&known,&b,0) && a.coefficient==b.coefficient)
                equal=a.constant==b.constant;
            if(equal<0 || !mir_edge_dominates_instruction(i,target,j)) continue;
            left=d->src1;right=d->src2;result=(d->immediate==TOK_EQ)?equal:!equal;
            d->opcode=MIR_CONST;d->src1=d->src2=-1;d->secondary_offset=0;d->immediate=result;
            mir_invalidate_use_cache();mir_retire_dead_byte_expression(left);mir_retire_dead_byte_expression(right);++changed;
        }
    }
    return changed;
}

/* Keep a small constant on the right of a comparison-result multiply.
 * This runs before allocation/forwarding: swapping during emission can
 * invalidate a planned stack handoff for the original operand order. */
static int mir_canonicalize_boolean_multiplication(void)
{
    int i, changed = 0;
    for (i = 0; i < mir.count; ++i) {
        struct MirInsn *d = &mir.insns[i];
        const struct MirInsn *constant, *boolean;
        int tmp;
        if (d->opcode != MIR_BINARY || d->immediate != '*' ||
            type_size(d->secondary_offset) != 2 || type_is_float(d->secondary_offset)) continue;
        constant = mir_definition(d->src1); boolean = mir_definition(d->src2);
        if (constant == NULL || constant->opcode != MIR_CONST ||
            boolean == NULL || boolean->opcode == MIR_CONST ||
            !((boolean->opcode == MIR_BINARY && is_cmp_op((int)boolean->immediate)) ||
              mir_ulong_log2_pow2((unsigned long)constant->immediate & 65535UL) >= 0) ||
            !mir_mul_const_fast_path_eligible((unsigned long)constant->immediate & 65535UL, d->dst)) continue;
        tmp = d->src1; d->src1 = d->src2; d->src2 = tmp; ++changed;
    }
    if (changed) mir_invalidate_use_cache();
    return changed;
}

int mir_optimize_boolean_multiplication(void)
{
    int scope = mir_use_cache_scope_active;
    int changed;
    mir_use_cache_scope_active = 0;
    mir_invalidate_use_cache();
    changed = mir_canonicalize_boolean_multiplication();
    mir_use_cache_scope_active = scope;
    return changed;
}

/* A signed long comparison of an extended byte/word has the original
 * narrow range. Keep the source conversion (and its reads) but compare in
 * word width, or fold an out-of-range bound. Shared constants stay intact. */
static int mir_narrow_extended_comparisons(void)
{
    int i,changed=0;
    for(i=0;i<mir.count;++i) {
        struct MirInsn *d=&mir.insns[i],*c;
        const struct MirInsn *wide,*source;
        long lo,hi,bound; int width,common,result=-1,op;
        if(d->opcode!=MIR_BINARY || !is_cmp_op((int)d->immediate) ||
           d->secondary_offset!=TYPE_LONG) continue;
        wide=mir_definition(d->src1);c=mir_mutable_definition(d->src2);
        if(wide==NULL || wide->opcode!=MIR_UNARY || wide->immediate!=0 ||
           wide->type!=TYPE_LONG || c==NULL || c->opcode!=MIR_CONST ||
           type_is_float(c->type) || type_ptr_depth(c->type)) continue;
        source=mir_definition(wide->src1);
        if(source==NULL || type_is_float(source->type) || type_ptr_depth(source->type)) continue;
        width=type_size(source->type);
        if(width<1 || width>2) continue;
        if(source->type & TYPE_UNSIGNED) { lo=0; hi=width==1?255:65535; }
        else { lo=width==1?-128:-32768; hi=width==1?127:32767; }
        bound=ast_const_apply_int_cast(c->immediate,d->secondary_offset);op=(int)d->immediate;
        if(bound<lo) result=(op=='>' || op==TOK_GE || op==TOK_NE);
        else if(bound>hi) result=(op=='<' || op==TOK_LE || op==TOK_NE);
        if(result>=0) {
            d->opcode=MIR_CONST; d->src1=d->src2=-1;d->type=TYPE_INT;
            d->secondary_offset=0;d->immediate=result;
        } else {
            if(mir_value_use_count(c->dst)!=1) continue;
            common=TYPE_INT | ((width==2 && (source->type & TYPE_UNSIGNED))?TYPE_UNSIGNED:0);
            d->src1=wide->src1;d->secondary_offset=common;c->type=common;c->immediate=bound;
        }
        mir_invalidate_use_cache();
        mir_retire_dead_byte_expression(wide->dst);
        mir_retire_dead_byte_expression(c->dst);
        ++changed;
    }
    return changed;
}

/* Extremal word comparisons are constants or endpoint equalities. Use
 * the operation's computation type, including explicit signed casts. */
static int mir_fold_word_endpoint_comparisons(void)
{
    int i,changed=0;
    for(i=0;i<mir.count;++i) {
        struct MirInsn *d=&mir.insns[i],*c;
        long lo,hi,bound;int op,result=-1,newop=0;long newbound=0;
        if(d->opcode!=MIR_BINARY || !is_cmp_op((int)d->immediate) ||
           type_size(d->secondary_offset)!=2 || type_is_float(d->secondary_offset) ||
           type_ptr_depth(d->secondary_offset)) continue;
        c=mir_mutable_definition(d->src2);
        if(c==NULL || c->opcode!=MIR_CONST) continue;
        lo=(d->secondary_offset&TYPE_UNSIGNED)?0:-32768;
        hi=(d->secondary_offset&TYPE_UNSIGNED)?65535:32767;
        bound=ast_const_apply_int_cast(c->immediate,d->secondary_offset);op=(int)d->immediate;
        /* Mask-fact recognition retains its canonical <1/>=1 predicates. */
        if ((d->secondary_offset & TYPE_UNSIGNED) && bound==1 &&
            (op=='<' || op==TOK_GE) && !mir_has_only_word_parameters(3)) continue;
        if((op=='<' && bound==lo) || (op=='>' && bound==hi)) result=0;
        else if((op==TOK_GE && bound==lo) || (op==TOK_LE && bound==hi)) result=1;
        else if((op=='<' && bound==lo+1) || (op==TOK_LE && bound==lo)) { newop=TOK_EQ;newbound=lo; }
        else if((op==TOK_GE && bound==lo+1) || (op=='>' && bound==lo)) { newop=TOK_NE;newbound=lo; }
        else if((op=='>' && bound==hi-1) || (op==TOK_GE && bound==hi)) { newop=TOK_EQ;newbound=hi; }
        else if((op==TOK_LE && bound==hi-1) || (op=='<' && bound==hi)) { newop=TOK_NE;newbound=hi; }
        if(result>=0) { d->opcode=MIR_CONST;d->src1=d->src2=-1;d->immediate=result;d->secondary_offset=0; }
        else if(newop && mir_value_use_count(c->dst)==1) { d->immediate=newop;c->immediate=newbound;c->type=d->secondary_offset; }
        else continue;
        mir_invalidate_use_cache();++changed;
    }
    return changed;
}

static int mir_fold_identical_integer_comparisons(void)
{
    int i,use,changed=0;
    for(i=0;i<mir.count;++i) {
        struct MirInsn *d=&mir.insns[i];int budget=64;
        if(d->opcode!=MIR_BINARY || (d->immediate!=TOK_EQ && d->immediate!=TOK_NE) ||
           type_size(d->secondary_offset)>2 || type_is_float(d->secondary_offset) ||
           type_ptr_depth(d->secondary_offset) || !mir_equal_integer_values(d->src1,d->src2,&budget)) continue;
        d->opcode=MIR_CONST;d->immediate=d->immediate==TOK_EQ;
        d->src1=d->src2=-1;d->secondary_offset=0;mir_invalidate_use_cache();++changed;
        /* 0 and 1 are the same value in every word type. */
        for(use=mir_next_use(d->dst,-1);use>=0;use=mir_next_use(d->dst,use)) {
            struct MirInsn *cast=&mir.insns[use];
            if(cast->opcode==MIR_UNARY && cast->immediate==0 && type_size(cast->type)==2 &&
               !type_is_float(cast->type) && !type_ptr_depth(cast->type)) {
                cast->opcode=MIR_CONST;cast->immediate=d->immediate;cast->src1=-1;
                mir_invalidate_use_cache();use=-1;
            }
        }
    }
    return changed;
}

/* A nonnegative upper bound at one use. Guard facts belong to SSA values
 * and must dominate this exact use; a loop exit never inherits its body's
 * byte-range fact. Only nontrapping integer operations are modeled. */
/* A word induction snapshot includes the final failing header test. Prove
 * the initial and final values fit a byte, and every increment is guarded
 * by the strict bound, rather than borrowing a fact from a later exit. */
static int mir_load_is_byte_induction(int value)
{
    const struct MirInsn *load=mir_definition(value), *initial, *step, *source, *one;
    int writes[2],count=0,i,type,storage,offset,at;
    if(!load || load->opcode!=MIR_LOAD || load->memory_flags || load->object<0 ||
       mir_object_address_taken(load->object) || type_size(load->type)!=2 ||
       type_is_float(load->type) || type_ptr_depth(load->type) ||
       !mir_scalar_memory_location(load,&type,&storage,&offset) || storage!=SC_LOCAL || mir.count>1000)return 0;
    for(i=0;i<mir.count;++i)if(mir.insns[i].object==load->object) {
        if(mir.insns[i].opcode==MIR_PHI || mir.insns[i].opcode==MIR_PARAM)return 0;
        if(mir.insns[i].opcode==MIR_STORE) {if(count>=2)return 0;writes[count++]=i;}
    }
    if(count!=2)return 0;
    initial=mir_definition(mir.insns[writes[0]].src1);
    step=mir_definition(mir.insns[writes[1]].src1);
    at=(int)(load-mir.insns);
    if(!initial || initial->opcode!=MIR_CONST || initial->immediate<0 || initial->immediate>254 ||
       !step || step->opcode!=MIR_BINARY || step->immediate!='+' || step->type!=load->type ||
       step->secondary_offset!=load->type || !mir_instruction_dominates_by_reachability(writes[0],at))return 0;
    source=mir_definition(step->src1);one=mir_definition(step->src2);
    if(!source || source->opcode!=MIR_LOAD || source->object!=load->object || source->memory_flags ||
       source<=&mir.insns[writes[0]] || source>=step ||
       !mir_instruction_dominates_by_reachability(writes[0],(int)(source-mir.insns)) ||
       !one || one->opcode!=MIR_CONST || one->immediate!=1)return 0;
    for(i=writes[0]+1;i<writes[1];++i)if(mir.insns[i].opcode==MIR_BRANCH_FALSE) {
        const struct MirInsn *test=mir_definition(mir.insns[i].src1), *lhs, *bound;
        int back=writes[1]+1,header;
        if(!test || test->opcode!=MIR_BINARY || test->immediate!='<' ||
           test->secondary_offset!=load->type)continue;
        lhs=mir_definition(test->src1);bound=mir_definition(test->src2);
        if(!lhs || lhs->opcode!=MIR_LOAD || lhs->object!=load->object || lhs->memory_flags ||
           !bound || bound->opcode!=MIR_CONST || bound->immediate<=initial->immediate || bound->immediate>255)continue;
        while(back<mir.count && (mir.insns[back].opcode==MIR_NOP || mir.insns[back].opcode==MIR_LABEL))++back;
        if(back>=mir.count || mir.insns[back].opcode!=MIR_JUMP)continue;
        header=mir_find_label(mir.insns[back].label);
        if(header<=writes[0] || header>(int)(lhs-mir.insns) ||
           !mir_edge_dominates_instruction(i,i+1,(int)(step-mir.insns)))continue;
        return 1;
    }
    return 0;
}

int mir_value_is_byte_induction(int value)
{
    const struct MirInsn *phi=mir_definition(value), *initial, *step, *one;
    int i;
    if(phi && phi->opcode==MIR_LOAD)return mir_load_is_byte_induction(value);
    if(!phi || phi->opcode!=MIR_PHI || type_size(phi->type)!=2 ||
       type_is_float(phi->type) || type_ptr_depth(phi->type) || phi->memory_flags ||
       mir.count>1000) return 0;
    initial=mir_definition(phi->src1);step=mir_definition(phi->src2);
    if(!initial || initial->opcode!=MIR_CONST || initial->immediate<0 || initial->immediate>254 ||
       !step || step->opcode!=MIR_BINARY || step->immediate!='+' ||
       step->src1!=value || step->type!=phi->type || step->secondary_offset!=phi->type) return 0;
    one=mir_definition(step->src2);
    if(!one || one->opcode!=MIR_CONST || one->immediate!=1)return 0;
    for(i=0;i<mir.count;++i) if(mir.insns[i].opcode==MIR_BRANCH_FALSE) {
        const struct MirInsn *test=mir_definition(mir.insns[i].src1), *bound;
        if(!test || test->opcode!=MIR_BINARY || test->immediate!='<' || test->src1!=value ||
           test->secondary_offset!=phi->type)continue;
        bound=mir_definition(test->src2);
        if(bound && bound->opcode==MIR_CONST && bound->immediate>initial->immediate &&
           bound->immediate<=255 && mir_edge_dominates_instruction(i,i+1,(int)(step-mir.insns)))return 1;
    }
    return 0;
}

static int mir_unsigned_bound_at(int value, int at, unsigned long *maximum, int depth)
{
    const struct MirInsn *d = mir_definition(value);
    unsigned long a, b, limit;
    int i;
    if (d == NULL || depth > 12 || type_is_float(d->type) || type_ptr_depth(d->type))
        return 0;
    if (d->type == (TYPE_CHAR | TYPE_UNSIGNED)) { *maximum = 255; return 1; }
    if (type_size(d->type) != 2)
        return 0;
    limit = (d->type & TYPE_UNSIGNED) ? 65535UL : 32767UL;
    if (d->opcode == MIR_CONST) {
        long number = ast_const_apply_int_cast(d->immediate, d->type);
        if (number < 0) return 0;
        *maximum = (unsigned long)number;
        return 1;
    }
    if (d->opcode == MIR_UNARY && d->immediate == 0 &&
        mir_unsigned_bound_at(d->src1, at, &a, depth + 1) && a <= limit) {
        *maximum = a; return 1;
    }
    if (d->opcode == MIR_BINARY) {
        if (is_cmp_op((int)d->immediate)) { *maximum = 1; return 1; }
        if (d->immediate == '+' &&
            mir_unsigned_bound_at(d->src1, at, &a, depth + 1) &&
            mir_unsigned_bound_at(d->src2, at, &b, depth + 1) && a + b <= limit) {
            *maximum = a + b; return 1;
        }
    }
    if (d->type != (TYPE_INT | TYPE_UNSIGNED))
        return 0;
    *maximum = 65535UL;
    for (i = 0; i < at; ++i) {
        const struct MirInsn *branch = &mir.insns[i], *condition, *bound;
        unsigned long cap;
        if (branch->opcode != MIR_BRANCH_FALSE)
            continue;
        condition = mir_definition(branch->src1);
        if (condition == NULL || condition->opcode != MIR_BINARY ||
            condition->src1 != value || condition->secondary_offset != d->type ||
            (condition->immediate != '<' && condition->immediate != TOK_LE))
            continue;
        bound = mir_definition(condition->src2);
        if (bound == NULL || bound->opcode != MIR_CONST)
            continue;
        cap = (unsigned long)bound->immediate & 65535UL;
        if (condition->immediate == '<') {
            if (cap == 0) continue;
            --cap;
        }
        if (cap < *maximum && mir_edge_dominates_instruction(i, i + 1, at))
            *maximum = cap;
    }
    return 1;
}

static int mir_unsigned_identity_source(int value, int at)
{
    int depth;
    for (depth = 0; depth < 8; ++depth) {
        const struct MirInsn *d = mir_definition(value);
        unsigned long bound, limit;
        if (d == NULL || d->opcode != MIR_UNARY || d->immediate != 0 ||
            type_is_float(d->type) || type_ptr_depth(d->type) || type_is_bool(d->type) ||
            (type_size(d->type) != 1 && type_size(d->type) != 2) ||
            !mir_unsigned_bound_at(d->src1, at, &bound, 0))
            break;
        limit = type_size(d->type) == 1 ? ((d->type & TYPE_UNSIGNED) ? 255UL : 127UL) :
            ((d->type & TYPE_UNSIGNED) ? 65535UL : 32767UL);
        if (bound > limit) break;
        value = d->src1;
    }
    return value;
}

static int mir_equal_unsigned_at(int left, int right, int at, int depth)
{
    const struct MirInsn *a, *b;
    unsigned long max_a, max_b;
    if (depth > 12) return 0;
    left = mir_unsigned_identity_source(left, at);
    right = mir_unsigned_identity_source(right, at);
    if (left == right) return 1;
    a = mir_definition(left); b = mir_definition(right);
    if (a == NULL || b == NULL ||
        !mir_unsigned_bound_at(left, at, &max_a, 0) ||
        !mir_unsigned_bound_at(right, at, &max_b, 0)) return 0;
    if (a->opcode == MIR_CONST && b->opcode == MIR_CONST)
        return ast_const_apply_int_cast(a->immediate,a->type) == ast_const_apply_int_cast(b->immediate,b->type);
    if (a->opcode != MIR_BINARY || b->opcode != MIR_BINARY ||
        a->immediate != b->immediate || a->immediate != '+' ||
        max_a > 32767UL || max_b > 32767UL)
        return 0;
    return mir_equal_unsigned_at(a->src1,b->src1,at,depth+1) &&
           mir_equal_unsigned_at(a->src2,b->src2,at,depth+1);
}

/* (unsigned char)x == y is y<=255 when both have the same low bits and
 * y is nonnegative. Equivalent range predicates can then be compared as
 * constants, even when a dominating guard made a byte cast lossless. */
int mir_fold_byte_range_checks(void)
{
    int i, scope = mir_use_cache_scope_active;
    if (mir.count > 1000) return 0;
    mir_use_cache_scope_active = 0;
    mir_invalidate_use_cache();
    for (i = 0; i < mir.count; ++i) {
        struct MirInsn *compare = &mir.insns[i];
        const struct MirInsn *a, *b, *byte;
        unsigned long maximum;
        int left, right, budget = 64;
        if (compare->opcode != MIR_BINARY ||
            (compare->immediate != TOK_EQ && compare->immediate != TOK_NE) ||
            type_size(compare->secondary_offset) != 2 || type_is_float(compare->secondary_offset) ||
            type_ptr_depth(compare->secondary_offset)) continue;
        a = mir_definition(compare->src1); b = mir_definition(compare->src2);
        if (a != NULL && b != NULL && a->opcode == MIR_BINARY && b->opcode == MIR_BINARY &&
            is_cmp_op((int)a->immediate) && a->immediate == b->immediate &&
            a->secondary_offset == b->secondary_offset &&
            type_size(a->secondary_offset) <= 2 &&
            !type_is_float(a->secondary_offset) && !type_ptr_depth(a->secondary_offset) &&
            mir_equal_unsigned_at(a->src1,b->src1,i,0) &&
            mir_equal_unsigned_at(a->src2,b->src2,i,0)) {
            left = compare->src1; right = compare->src2;
            compare->opcode = MIR_CONST;
            compare->immediate = compare->immediate == TOK_EQ;
            compare->src1 = compare->src2 = -1;
            compare->secondary_offset = 0;
            mir_invalidate_use_cache();
            mir_retire_dead_byte_expression(left); mir_retire_dead_byte_expression(right);
            mir_use_cache_scope_active = scope;
            return 1;
        }
        byte = mir_unsigned_byte_origin_for_equality(compare->src1);
        right = compare->src2;
        if (byte == NULL || byte->opcode != MIR_UNARY || byte->immediate != 0) {
            byte = mir_unsigned_byte_origin_for_equality(compare->src2);
            right = compare->src1;
        }
        if (byte == NULL || byte->opcode != MIR_UNARY || byte->immediate != 0 ||
            byte->type != (TYPE_CHAR | TYPE_UNSIGNED) ||
            !mir_unsigned_bound_at(right,i,&maximum,0) ||
            !mir_low_byte_expression_match(byte->src1,right,&budget,1)) continue;
        left = compare->src1 == right ? compare->src2 : compare->src1;
        if (maximum <= 255UL) {
            compare->opcode = MIR_CONST;
            compare->immediate = compare->immediate == TOK_EQ;
            compare->src1 = compare->src2 = -1; compare->secondary_offset = 0;
        } else {
            int constant = mir_new_value();
            struct MirInsn *bound = mir_insert_instruction_before(i, MIR_CONST);
            bound->dst = constant; bound->type = TYPE_INT | TYPE_UNSIGNED; bound->immediate = 255;
            compare = &mir.insns[++i];
            compare->src1 = right; compare->src2 = constant;
            compare->immediate = compare->immediate == TOK_EQ ? TOK_LE : '>';
            compare->secondary_offset = TYPE_INT | TYPE_UNSIGNED;
        }
        mir_invalidate_use_cache();
        mir_retire_dead_byte_expression(left);
        mir_use_cache_scope_active = scope;
        return 1;
    }
    mir_use_cache_scope_active = scope;
    return 0;
}

/* Inline argument slots are private but pooled. Forward only an exact
 * byte/pointer store/load pair in one straight-line region with the same call-site
 * identity, stopping at every possible overwrite or control-flow edge. */
struct MirInlineTempRead {
    const char *name;
    int identity;
};

static struct MirInlineTempRead *mir_inline_temp_read_slot(
    struct MirInlineTempRead *table, size_t capacity,
    const char *name, int identity)
{
    const unsigned char *text = (const unsigned char *)name;
    unsigned hash = (unsigned)identity;
    size_t slot;

    while (*text != 0)
        hash = hash * 131u + *text++;
    slot = hash & (capacity - 1);
    while (table[slot].name != NULL &&
           (table[slot].identity != identity ||
            strcmp(table[slot].name, name) != 0))
        slot = (slot + 1) & (capacity - 1);
    return &table[slot];
}

static int mir_forward_inline_byte_temps(void)
{
    int i, j, changed = 0;
    size_t read_capacity = 16;
    struct MirInlineTempRead *reads;
    for (i = 0; i < mir.count; ++i) {
        struct MirInsn *load = &mir.insns[i];
        if (load->opcode != MIR_LOAD ||
            (load->type != (TYPE_CHAR | TYPE_UNSIGNED) && type_ptr_depth(load->type) == 0) ||
            load->memory_flags != 0 || load->inline_temp_id == 0 ||
            strncmp(load->name, "#itmp", 5))
            continue;
        for (j = i - 1; j >= 0; --j) {
            const struct MirInsn *store = &mir.insns[j], *source;
            if (store->opcode == MIR_LABEL || store->opcode == MIR_JUMP ||
                store->opcode == MIR_BRANCH_FALSE || store->opcode == MIR_CALL ||
                store->opcode == MIR_CALL_AGGREGATE || store->opcode == MIR_OPAQUE ||
                store->opcode == MIR_STORE_INDIRECT)
                break;
            if (store->opcode != MIR_STORE || strcmp(store->name, load->name))
                continue;
            source = mir_definition(store->src1);
            if (store->inline_temp_id == load->inline_temp_id && store->type == load->type &&
                (store->memory_size == 0 || store->memory_size == type_size(load->type)) &&
                store->memory_flags == 0 && source != NULL &&
                (source->memory_flags == 0 ||
                 ((source->opcode == MIR_ADDRESS || source->opcode == MIR_MEMBER_ADDRESS) &&
                  (source->memory_flags & ~2) == 0)) &&
                source->type == load->type) {
                mir_replace_value_uses(load->dst, store->src1);
                mir_make_nop(load);
                mir_invalidate_use_cache();
                ++changed;
            }
            break;
        }
    }
    /* No read index is needed unless there is a removable pooled store. */
    for (i = 0; i < mir.count; ++i) {
        const struct MirInsn *store = &mir.insns[i];
        if (store->opcode == MIR_STORE && store->inline_temp_id != 0 &&
            store->object < 0 && store->memory_flags == 0 &&
            (store->type == (TYPE_CHAR | TYPE_UNSIGNED) || type_ptr_depth(store->type)) &&
            !strncmp(store->name, "#itmp", 5))
            break;
    }
    if (i == mir.count)
        return changed;
    while (read_capacity < (size_t)mir.count * 2)
        read_capacity *= 2;
    reads = (struct MirInlineTempRead *)calloc(read_capacity, sizeof(*reads));
    if (reads == NULL)
        fatal("out of memory indexing inline temporary reads");
    for (i = 0; i < mir.count; ++i) {
        const struct MirInsn *use = &mir.insns[i];
        struct MirInlineTempRead *slot;
        if ((use->opcode != MIR_LOAD && use->opcode != MIR_ADDRESS) ||
            strncmp(use->name, "#itmp", 5))
            continue;
        slot = mir_inline_temp_read_slot(reads, read_capacity, use->name,
                    use->opcode == MIR_ADDRESS ? 0 : use->inline_temp_id);
        slot->name = use->name;
        slot->identity = use->opcode == MIR_ADDRESS ? 0 : use->inline_temp_id;
    }
    /* A pooled slot is private unless its address escaped. After forwarding
     * all reads for one logical call site, its snapshot write is dead even
     * if a different call site reuses the physical slot later. Keep value
     * evaluation intact: calls and volatile loads retain their effects. */
    for (i = 0; i < mir.count; ++i) {
        struct MirInsn *store = &mir.insns[i];
        int observed = 0;
        if (store->opcode != MIR_STORE || store->inline_temp_id == 0 || store->object >= 0 ||
            (store->type != (TYPE_CHAR | TYPE_UNSIGNED) && !type_ptr_depth(store->type)) ||
            store->memory_flags != 0 || strncmp(store->name, "#itmp", 5)) continue;
        observed = mir_inline_temp_read_slot(
            reads, read_capacity, store->name, 0)->name != NULL ||
            mir_inline_temp_read_slot(reads, read_capacity, store->name,
                                      store->inline_temp_id)->name != NULL;
        if (!observed) {
            mir_make_nop(store);
            mir_invalidate_use_cache();
            ++changed;
        }
    }
    free(reads);
    return changed;
}

int mir_optimize_byte_checks(void)
{
    int scope = mir_use_cache_scope_active;
    int i, changed = 0;
    mir_use_cache_scope_active = 0;
    mir_invalidate_use_cache();
    changed += mir_forward_inline_byte_temps();
    changed += mir_forward_named_byte_stores();
    for (i = 0; i < mir.count; ++i)
        changed += mir_fold_integer_comparison_not(i);
    mir_use_cache_scope_active = scope;
    return changed;
}

/* Keep a dominating long equality as a Boolean SSA value when it is
 * tested repeatedly. Only exact SSA operands (possibly commuted) qualify:
 * fresh memory reads, volatile reads and changed loop values cannot be
 * confused with the earlier snapshot. The normal candidate cost gate
 * decides whether extending this Boolean's lifetime is worthwhile. */
int mir_reuse_wide_equality_predicates(void)
{
    int i, j, changed = 0, scope = mir_use_cache_scope_active;
    if (mir.count > 1000) return 0;
    mir_use_cache_scope_active = 0;
    mir_invalidate_use_cache();
    for (i = 0; i < mir.count; ++i) {
        struct MirInsn *current = &mir.insns[i];
        if (current->opcode != MIR_BINARY || current->memory_flags != 0 ||
            !type_is_long(current->secondary_offset) ||
            type_ptr_depth(current->secondary_offset) ||
            (current->immediate != TOK_EQ && current->immediate != TOK_NE))
            continue;
        for (j = 0; j < i; ++j) {
            const struct MirInsn *prior = &mir.insns[j];
            if (prior->opcode != MIR_BINARY || prior->memory_flags != 0 ||
                prior->secondary_offset != current->secondary_offset ||
                prior->type != current->type ||
                (prior->immediate != TOK_EQ && prior->immediate != TOK_NE) ||
                !((prior->src1 == current->src1 && prior->src2 == current->src2) ||
                  (prior->src1 == current->src2 && prior->src2 == current->src1)) ||
                !mir_instruction_dominates_by_reachability(j, i))
                continue;
            if (prior->immediate == current->immediate) {
                mir_replace_value_uses(current->dst, prior->dst);
                mir_make_nop(current);
            } else {
                current->opcode = MIR_UNARY;
                current->immediate = '!';
                current->src1 = prior->dst;
                current->src2 = -1;
                current->secondary_offset = 0;
            }
            mir_invalidate_use_cache();
            ++changed;
            break;
        }
    }
    /* Reusing an opposite predicate may expose !!comparison. Comparison
     * results are exactly 0/1, so the double negation is an identity. */
    if (changed) for (i = 0; i < mir.count; ++i) {
        struct MirInsn *outer = &mir.insns[i];
        const struct MirInsn *inner, *source;
        if (outer->opcode != MIR_UNARY || outer->immediate != '!') continue;
        inner = mir_definition(outer->src1);
        if (inner == NULL || inner->opcode != MIR_UNARY || inner->immediate != '!') continue;
        source = mir_definition(inner->src1);
        if (source == NULL || source->opcode != MIR_BINARY ||
            !is_cmp_op((int)source->immediate) ||
            !type_is_long(source->secondary_offset) || source->type != outer->type) continue;
        mir_replace_value_uses(outer->dst, source->dst);
        mir_make_nop(outer);
        mir_invalidate_use_cache();
        ++changed;
    }
    mir_use_cache_scope_active = scope;
    return changed;
}

int mir_optimize_integer_expressions(void)
{
    int changed = 0;
    int i;
    int saved_conversion_fold_count =
        mir_extended_integer_constant_conversion_fold_count;
    int saved_scope = mir_use_cache_scope_active;

    mir_use_cache_scope_active = 0;
    mir_invalidate_use_cache();
    for (i = 0; i < mir.count; ++i) {
        changed += mir_fold_integer_comparison_not(i);
        if (mir_fold_repaired_integer_unary(&mir.insns[i])) {
            mir_extend_folded_long_operand(mir.insns[i].dst);
            ++changed;
        }
        changed += mir_fold_repaired_integer_binary(&mir.insns[i]);
    }
    changed += mir_canonicalize_boolean_multiplication();
    changed += mir_combine_unsigned_xorshifts();
    changed += mir_narrow_extended_comparisons();
    changed += mir_fold_word_endpoint_comparisons();
    changed += mir_fold_identical_integer_comparisons();
    changed += mir_forward_named_byte_stores();
    changed += mir_reuse_repeated_byte_folds();
    changed += mir_fold_dominated_predicate_facts();
    changed += mir_fold_predicate_mask_facts();
    changed += mir_fold_guarded_equality_arithmetic();
    changed += mir_reduce_unsigned_power_divisions();
    changed += mir_fold_promoted_byte_right_shifts();
    changed += mir_fold_promoted_byte_comparisons();
    changed += mir_fold_byte_cycle_word_bounds();
    changed += mir_fold_byte_false_edge_checks();
    changed += mir_narrow_demanded_right_shifts();
    changed += mir_narrow_demanded_arithmetic();
    mir_invalidate_use_cache();
    mir_use_cache_scope_active = saved_scope;
    mir_extended_integer_constant_conversion_fold_count =
        saved_conversion_fold_count;
    return changed;
}

int mir_verify_and_dump(void)
{
    unsigned char *defined;
    MirLiveWord *live_in;
    MirLiveWord *live_out;
    int errors = 0;
    int block_count = 0;
    int max_live = 0;
    int opaque_count = 0;
    int opaque_kinds[AST_LAST_KIND + 1];
    int promoted_objects;
    struct MirAllocationSummary allocation;
    int i;

    if (!mir_verify_structure())
        return 0;
    defined = (unsigned char *)calloc((size_t)mir.next_value, 1);
    live_in = (MirLiveWord *)calloc(
        MIR_LIVE_MATRIX_WORDS(mir.count, mir.next_value), sizeof(*live_in));
    live_out = (MirLiveWord *)calloc(
        MIR_LIVE_MATRIX_WORDS(mir.count, mir.next_value), sizeof(*live_out));
    if ((mir.next_value && defined == NULL) ||
        (mir.count && mir.next_value && (live_in == NULL || live_out == NULL)))
        fatal("out of memory verifying MIR");

    for (i = 0; i < mir.count; ++i) {
        struct MirInsn *insn = &mir.insns[i];
        int target;

        insn->successor_count = 0;
        if (insn->opcode == MIR_JUMP || insn->opcode == MIR_BRANCH_FALSE) {
            target = mir_find_label(insn->label);
            if (target < 0)
                ++errors;
            else
                insn->successors[insn->successor_count++] = target;
        }
        if (insn->opcode == MIR_BRANCH_FALSE && i + 1 < mir.count)
            insn->successors[insn->successor_count++] = i + 1;
        else if (insn->opcode != MIR_JUMP && insn->opcode != MIR_RETURN &&
                 i + 1 < mir.count)
            insn->successors[insn->successor_count++] = i + 1;
        if (i == 0 || insn->opcode == MIR_LABEL)
            ++block_count;
    }

    memset(opaque_kinds, 0, sizeof(opaque_kinds));
    mir_report_pointer_parameter_eligibility();
    mir_filter_pointer_parameter_objects();
    mir_filter_address_taken_scalar_objects();
    promoted_objects = 0;
    for (;;) {
        int promoted_pass = mir_promote_objects();
        if (promoted_pass < 0) {
            promoted_objects += -promoted_pass - 1;
            continue;
        }
        promoted_objects += promoted_pass;
        break;
    }
    /* mir_promote_objects clears insn->dst in place (see the big comment
     * above mir_use_cache_def_index) - invalidate so mir_definition's
     * always-on cache picks up the post-promotion definitions instead of
     * whatever was cached (if anything) before this ran. */
    mir_invalidate_use_cache();
    /*
     * Promotion exposes the declared types behind stale lowering-time
     * conversions, so refresh div/mod signedness before selection/emission.
     */
    mir_repair_divmod_types();
    /* Promotion/type repair can expose new constant-left long comparisons. */
    mir_canonicalize_signed_wide_relational_constants();
    mir_propagate_fixed_local_pointers();
    mir_eliminate_dominated_indirect_loads();
    mir_combine_little_endian_byte_loads();
    mir_combine_unsigned_rotates();
    mir_combine_embedded_byte_folds();
    mir_fold_identical_byte_checks();

    if (!mir_verify_structure()) {
        free(defined);
        free(live_in);
        free(live_out);
        return 0;
    }

    memset(defined, 0, (size_t)mir.next_value);
    for (i = 0; i < mir.count; ++i) {
        struct MirInsn *insn = &mir.insns[i];
        if (insn->dst >= 0) {
            if (defined[insn->dst]) {
                if (mir.report_mode)
                    fprintf(stderr, "; MIR %s: instruction %d redefines v%d\n",
                            mir.name, i, insn->dst);
                ++errors;
            }
            defined[insn->dst] = 1;
        }
    }

    if (errors != 0 || !mir_verify_dominance()) {
        free(defined);
        free(live_in);
        free(live_out);
        return 0;
    }

    /* This loop only reads mir.insns (opcodes, src1/src2, successors) - it
     * never rewrites an instruction in place and never calls mir_emit or
     * anything that does - so it's safe to enable the def-use cache's fast
     * path for exactly its duration. See the mir_use_cache_scope_active
     * comment above mir_first_phi_or_block_end_uncached's cache for why that
     * safety property matters and why it must not be assumed to hold for
     * any other caller of mir_call_uses_value/mir_value_use_count/
     * mir_first_phi_or_block_end. */
    mir_invalidate_use_cache();
    mir_use_cache_scope_active = 1;
    if (!mir_compute_liveness_bitsets(live_in, live_out))
        errors += mir_compute_liveness_packed(live_in, live_out);
    if (mir_physical_phi_liveness_needs_stable_recoloring(live_out)) {
        int *stable_colors = (int *)malloc(
            (size_t)mir.next_value * sizeof(*stable_colors));

        if (stable_colors == NULL)
            fatal("out of memory preserving textual MIR allocation");
        mir_allocate_registers(
            live_in, live_out, &allocation, 0, NULL, 0);
        memcpy(stable_colors, mir.allocation_colors,
               (size_t)mir.next_value * sizeof(*stable_colors));
        mir_extend_physical_phi_liveness(live_in, live_out);
        mir_allocate_registers_stable(
            live_in, live_out, &allocation, 0, NULL, 0,
            stable_colors);
        free(stable_colors);
    } else {
        mir_extend_physical_phi_liveness(live_in, live_out);
        mir_allocate_registers(
            live_in, live_out, &allocation, 0, NULL, 0);
    }
    /* Keep the cache active through allocation and candidate emission.
     * The production Boolean PHI rewrite and host-only field-VN/common-
     * expression/immediate-PHI passes suspend it during interleaved mutation
     * and queries, then invalidate on return. Candidate rollback also
     * invalidates before reverification. New graph mutators must preserve
     * these contracts; absence of writes in emitter files is not enough. */

    if (getenv("DCC_MIR_ALLOCATION_REPORT") != NULL)
        fprintf(stderr,
                "; MIR allocation function=%s spills=%d "
                "hl=%d de=%d bc=%d iy=%d moves=%d phi-moves=%d "
                "return-base=%d return-size=%d locals=%d\n",
                mir.name, allocation.spills,
                allocation.colors[MIR_COLOR_HL],
                allocation.colors[MIR_COLOR_DE],
                allocation.colors[MIR_COLOR_BC],
                allocation.colors[MIR_COLOR_IY],
                allocation.operand_moves + allocation.fixed_moves,
                allocation.phi_moves, mir.return_type & 15,
                type_size(mir.return_type), mir_effective_local_bytes());
    if (mir.report_mode)
        fprintf(stderr,
                "; MIR function=%s sink=%s insns=%d values=%d errors=%d\n",
                mir.name, mir_sink_name(mir.sink_purpose), mir.count,
                mir.next_value, errors);
    for (i = 0; i < mir.count; ++i) {
        struct MirInsn *insn = &mir.insns[i];
        int in_count = 0;
        int out_count = 0;
        int value;

        if (insn->opcode == MIR_OPAQUE) {
            ++opaque_count;
            if (insn->immediate >= AST_NONE &&
                insn->immediate <= AST_LAST_KIND)
                ++opaque_kinds[insn->immediate];
        }
        if (!mir.report_mode)
            continue;
        for (value = 0; value < mir.next_value; ++value) {
            in_count += MIR_LIVE_TEST(live_in, i, value);
            out_count += MIR_LIVE_TEST(live_out, i, value);
        }
        if (in_count > max_live)
            max_live = in_count;
        if (out_count > max_live)
            max_live = out_count;
        fprintf(stderr, ";   %4d %-8s", i, mir_opcode_name(insn->opcode));
        if (insn->dst >= 0)
            fprintf(stderr, " v%d =", insn->dst);
        if (insn->src1 >= 0)
            fprintf(stderr, " v%d", insn->src1);
        if (insn->src2 >= 0)
            fprintf(stderr, ",v%d", insn->src2);
        if (insn->name[0])
            fprintf(stderr, " %s", insn->name);
        if (insn->object >= 0)
            fprintf(stderr, " {o%d}", insn->object);
        if (insn->inline_temp_id != 0)
            fprintf(stderr, " {it%d}", insn->inline_temp_id);
        if (insn->dst >= 0 && insn->type != 0)
            fprintf(stderr, " type=%d", insn->type);
        if (insn->memory_size > 0)
            fprintf(stderr, " mem=%d%s", insn->memory_size,
                    (insn->memory_flags & 1) != 0 ? "v" : "");
        if (insn->bit_width > 0)
            fprintf(stderr, " bit=%d:%d/%u", insn->bit_shift,
                    insn->bit_width, insn->bit_mask);
                if (insn->secondary_offset != 0)
                    fprintf(stderr, " off2=%d", insn->secondary_offset);
        if (insn->opcode == MIR_CONST || insn->opcode == MIR_FLOAT_CONST ||
            insn->opcode == MIR_STRING_ADDRESS ||
            insn->opcode == MIR_VLA_SIZE)
            fprintf(stderr, " %ld", insn->immediate);
        if (insn->opcode == MIR_UNARY || insn->opcode == MIR_BINARY)
            fprintf(stderr, " op=%ld", insn->immediate);
        if (insn->opcode == MIR_INDEX_ADDRESS)
            fprintf(stderr, " stride=%ld", insn->immediate);
        if (insn->opcode == MIR_STORE && insn->immediate != 0)
            fprintf(stderr, " off=%ld", insn->immediate);
        if (insn->opcode == MIR_OPAQUE)
            fprintf(stderr, " ast=%ld", insn->immediate);
        if (insn->opcode == MIR_LABEL || insn->opcode == MIR_JUMP ||
            insn->opcode == MIR_BRANCH_FALSE)
            fprintf(stderr, " L%d", insn->label);
        if (insn->opcode == MIR_PHI)
            fprintf(stderr, " [L%d,L%d]", insn->phi_pred1, insn->phi_pred2);
        if (insn->dst >= 0 && insn->dst < mir.next_value) {
            static const char *homes[] = { "hl", "de", "bc", "iy",
                                            "hl:de", "bc:iy" };
            if (mir.allocation_colors[insn->dst] >= 0)
                fprintf(stderr, " home=%s",
                        homes[mir.allocation_colors[insn->dst]]);
            else if (mir.allocation_spills[insn->dst] >= 0)
                fprintf(stderr, " spill=%d",
                        mir.allocation_spills[insn->dst]);
        }
        fprintf(stderr, "  ; live in=%d out=%d\n", in_count, out_count);
    }

    if (mir.report_mode) {
        fprintf(stderr,
                "; MIR summary function=%s blocks=%d max-live=%d opaque=%d "
                "objects=%d promoted-loads=%d\n",
                mir.name, block_count, max_live, opaque_count,
                mir.object_count, promoted_objects);
        fprintf(stderr,
            "; MIR allocation function=%s hl=%d de=%d bc=%d iy=%d spills=%d "
            "cross-call=%d opaque-cross=%d fixed-moves=%d operand-moves=%d "
            "phi-moves=%d\n",
            mir.name, allocation.colors[0], allocation.colors[1],
            allocation.colors[2], allocation.colors[3], allocation.spills,
            allocation.cross_call_values,
            allocation.opaque_crossing_values, allocation.fixed_moves,
            allocation.operand_moves, allocation.phi_moves);
    }
    if (getenv("DCC_MIR_COVERAGE") != NULL && opaque_count != 0) {
        int kind;
        int first = 1;
        fprintf(stderr, "; MIR coverage function=%s opaque=%d kinds=",
                mir.name, opaque_count);
        for (kind = AST_NONE; kind <= AST_LAST_KIND; ++kind)
            if (opaque_kinds[kind] != 0) {
            fprintf(stderr, "%s%s:%d", first ? "" : ",",
                ast_kind_name(kind), opaque_kinds[kind]);
            first = 0;
            }
        fputc('\n', stderr);
    }
    mir_record_incomplete_function(opaque_count, opaque_kinds);
    mir.opaque_count = opaque_count;

    free(defined);
    /* Transfer ownership to the persistent mir.live_in/mir.live_out fields
     * (Item 20d) instead of freeing here, so a later selector's acceptance
     * probe can reuse this exact liveness data. mir_end_function() frees
     * these once every selector has run. */
    free(mir.live_in);
    free(mir.live_out);
    mir.live_in = live_in;
    mir.live_out = live_out;
    return errors == 0;
}

static const struct MirInsn *mir_definition_uncached(int value)
{
    int i;

    for (i = 0; i < mir.count; ++i)
        if (mir.insns[i].dst == value)
            return &mir.insns[i];
    return NULL;
}

const struct MirInsn *mir_definition(int value)
{
    const struct MirInsn *result;

    if (value < 0)
        return mir_definition_uncached(value);
    mir_ensure_use_cache();
    result = (value >= mir_use_cache_count_capacity ||
              mir_use_cache_def_index[value] < 0) ?
        NULL : &mir.insns[mir_use_cache_def_index[value]];
    if (mir_use_cache_verify_enabled() && result != mir_definition_uncached(value)) {
        fprintf(stderr,
                "; MIR CACHE MISMATCH mir_definition function=%s value=%d "
                "cached=%ld uncached=%ld\n",
                mir.name, value,
                result ? (long)(result - mir.insns) : -1L,
                mir_definition_uncached(value) ?
                    (long)(mir_definition_uncached(value) - mir.insns) : -1L);
        fatal("MIR use-cache mismatch");
    }
    return result;
}
