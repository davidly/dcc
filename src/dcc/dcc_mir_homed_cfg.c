/**
 * @file dcc_mir_homed_cfg.c
 * @brief Emits the fixed-home scalar CFG candidate.
 *
 * @par Role
 * Proves and emits supported acyclic control flow when scalar values can stay
 * in allocated register or temporary homes, avoiding the general spill-slot
 * frame. It handles home-aware calls, PHI edges, memory operations, and
 * selected forwarding/fusion forms.
 *
 * @par Key entry point
 * mir_try_emit_homed_scalar_cfg().
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "dcc.h"
#include "dcc_ast.h"
#include "dcc_ast_internal.h"
#include "dcc_mir.h"
#include "dcc_mir_internal.h"

static int mir_homed_previous_wide_value_in_hl_de(
    const struct MirInsn *consumer, int value);

static int mir_homed_constant_absolute_access_supported(
    const struct MirInsn *insn);
static int mir_homed_cfg_used_unary_not_branch;
static int mir_hybrid_homed_selection;
static int mir_homed_cfg_frameless;

int mir_homed_cfg_depends_on_unary_not_branch(void)
{
    return mir_homed_cfg_used_unary_not_branch;
}

int mir_homed_cfg_was_frameless(void)
{
    return mir_homed_cfg_frameless;
}

/* mir-text-size Item T19: this selector's own MIR_INDEX_ADDRESS acceptance
 * (Item 22, below) already restricts to the fixed-stride, constant-index
 * shape only (insn->base_name[0] == 0, index_definition->opcode ==
 * MIR_CONST) - and emission (mir_emit_pointer_offset_address_to_home,
 * dcc_mir_emit_common.c) folds the byte offset entirely at compile time,
 * exactly like dcc_mir_spilled_cfg.c's own constant-index fast path, and
 * likewise never reads the index constant's own runtime value. A
 * MIR_CONST whose sole use is exactly this shape is therefore just as
 * dead here as Item T18 found it to be in the spilled-scalar-cfg
 * selector - this is the same predicate, ported to this file's own MIR
 * instruction table (a static duplicate rather than a shared symbol,
 * since dcc_mir_spilled_cfg.c and dcc_mir_homed_cfg.c are separate
 * translation units - see dcc_mir_internal.h). */
static int mir_index_only_constant(int value)
{
    const struct MirInsn *definition = mir_definition(value);
    int match_count = 0;
    int instruction;

    if (definition == NULL || definition->opcode != MIR_CONST)
        return 0;
    for (instruction = 0; instruction < mir.count; ++instruction) {
        const struct MirInsn *insn = &mir.insns[instruction];
        if (insn->opcode == MIR_INDEX_ADDRESS && insn->src2 == value &&
            insn->base_name[0] == 0) {
            ++match_count;
            continue;
        }
        if (insn->src1 == value || insn->src2 == value)
            return 0;
    }
    return match_count == 1;
}

static int mir_homed_constant_binary(const struct MirInsn *insn,
                                     int *operation, long *value)
{
    const struct MirInsn *right;

    if (insn->opcode != MIR_BINARY ||
        type_size(insn->secondary_offset) > 2 ||
        type_size(insn->type) > 2)
        return 0;
    right = mir_definition(insn->src2);
    if (right == NULL || right->opcode != MIR_CONST)
        return 0;
    if (insn->immediate == '*') {
        unsigned long multiplier =
            (unsigned long)right->immediate & 0xffffUL;
        if (!mir_mul_const_fast_path_eligible(multiplier, insn->dst))
            return 0;
        *operation = '*';
        *value = (long)multiplier;
        return 1;
    }
    if ((insn->immediate == TOK_SHL || insn->immediate == TOK_SHR) &&
        right->immediate >= 0 && right->immediate < 16) {
        *operation = (int)insn->immediate;
        *value = right->immediate;
        return 1;
    }
    return 0;
}

static int mir_homed_binary_only_constant(int value)
{
    int instruction;
    int uses = 0;

    for (instruction = 0; instruction < mir.count; ++instruction) {
        const struct MirInsn *insn = &mir.insns[instruction];
        int operation;
        long count;
        if (insn->src2 == value &&
            mir_homed_constant_binary(insn, &operation, &count)) {
            ++uses;
        } else if (insn->src1 == value || insn->src2 == value) {
            return 0;
        }
    }
    return uses == 1;
}

static int mir_homed_wide_constant_binary(const struct MirInsn *insn,
                                           long *value)
{
    const struct MirInsn *right;

    if (insn->opcode != MIR_BINARY ||
        !type_is_long(insn->type) ||
        !type_is_long(insn->secondary_offset) ||
        type_size(insn->secondary_offset) != 4)
        return 0;
    right = mir_definition(insn->src2);
    if (right == NULL || right->opcode != MIR_CONST ||
        type_size(right->type) != 4)
        return 0;
    if (insn->immediate != '+' && insn->immediate != '-' &&
        insn->immediate != '&' && insn->immediate != '|' &&
        insn->immediate != '^' &&
        !((insn->immediate == TOK_SHL || insn->immediate == TOK_SHR) &&
          right->immediate >= 0 && right->immediate < 32) &&
        !(insn->immediate == '*' &&
          mir_ulong_log2_pow2((unsigned long)right->immediate) > 0))
        return 0;
    *value = right->immediate;
    return 1;
}

static int mir_homed_wide_binary_only_constant(int value)
{
    int instruction;
    int uses = 0;

    for (instruction = 0; instruction < mir.count; ++instruction) {
        long constant;
        const struct MirInsn *insn = &mir.insns[instruction];
        if (insn->src2 == value &&
            mir_homed_wide_constant_binary(insn, &constant))
            ++uses;
        else if (insn->src1 == value || insn->src2 == value)
            return 0;
    }
    return uses == 1;
}

int mir_homed_value_is_rematerializable(int value)
{
    const struct MirInsn *definition = mir_definition(value);

    return definition != NULL &&
           ((definition->opcode == MIR_CONST &&
             mir_homed_wide_binary_only_constant(value)) ||
            (definition->opcode == MIR_STRING_ADDRESS &&
             mir_homed_string_call_argument(value)));
}

int mir_homed_rematerializable_wide_candidate_count(void)
{
    int has_wide = type_size(mir.return_type) == 4;
    int count = 0;
    int instruction;

    for (instruction = 0; instruction < mir.count; ++instruction) {
        const struct MirInsn *insn = &mir.insns[instruction];

        if ((insn->dst >= 0 && type_size(insn->type) == 4) ||
            (insn->opcode == MIR_BINARY &&
             type_size(insn->secondary_offset) == 4))
            has_wide = 1;
        if (insn->dst >= 0 &&
            mir_homed_value_is_rematerializable(insn->dst))
            ++count;
    }
    return has_wide ? count : 0;
}

static int mir_homed_wide_type_supported(int type)
{
    return type_size(type) == 4 &&
           (type_is_long(type) || type_is_float(type));
}

static int mir_homed_byte_indirect_count(void)
{
    int count = 0;
    int instruction;

    for (instruction = 0; instruction < mir.count; ++instruction) {
        const struct MirInsn *insn = &mir.insns[instruction];

        if (mir_insn_is_reachable(instruction) &&
            (insn->opcode == MIR_LOAD_INDIRECT ||
             insn->opcode == MIR_STORE_INDIRECT) &&
            insn->memory_size == 1 &&
            !mir_homed_constant_absolute_access_supported(insn))
            ++count;
    }

    return count;
}

static int mir_homed_has_wide_values(void)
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

void mir_begin_hybrid_homed_selection(void)
{
    mir_hybrid_homed_selection = 1;
}

void mir_end_hybrid_homed_selection(void)
{
    mir_hybrid_homed_selection = 0;
}

static int mir_homed_float_cast_supported(const struct MirInsn *insn)
{
    const struct MirInsn *source;

    if (insn == NULL || insn->opcode != MIR_UNARY ||
        insn->immediate != 0)
        return 0;
    source = mir_definition(insn->src1);
    if (source == NULL ||
        type_is_float(source->type) == type_is_float(insn->type))
        return 0;
    return (type_is_float(source->type) &&
            type_size(source->type) == 4 &&
            (type_size(insn->type) == 1 ||
             type_size(insn->type) == 2 ||
             type_is_long(insn->type))) ||
           (type_is_float(insn->type) &&
            type_size(insn->type) == 4 &&
            (type_size(source->type) == 1 ||
             type_size(source->type) == 2 ||
             type_is_long(source->type)));
}

static int mir_homed_wide_binary_supported(const struct MirInsn *insn)
{
    long constant;
    const struct MirInsn *right;

    if (insn->opcode != MIR_BINARY ||
        !mir_homed_wide_type_supported(insn->secondary_offset))
        return 0;
    if (type_size(insn->type) <= 2)
        return insn->immediate == TOK_EQ || insn->immediate == TOK_NE ||
               insn->immediate == '<' || insn->immediate == '>' ||
               insn->immediate == TOK_LE || insn->immediate == TOK_GE;
    if ((!mir_hybrid_homed_selection &&
         mir_cfg_block_count() != 1) ||
        !mir_homed_wide_type_supported(insn->type))
        return 0;
    if (type_is_float(insn->secondary_offset))
        return mir_cfg_block_count() == 1 &&
               type_is_float(insn->type) &&
               (insn->immediate == '+' || insn->immediate == '-' ||
                insn->immediate == '*' || insn->immediate == '/');
    right = mir_definition(insn->src2);
    return type_is_long(insn->type) &&
           (insn->immediate == '+' || insn->immediate == '-' ||
            insn->immediate == '&' || insn->immediate == '|' ||
            insn->immediate == '^' ||
            (mir_hybrid_homed_selection &&
             (insn->immediate == '/' || insn->immediate == '%')) ||
            (mir_hybrid_homed_selection &&
             insn->immediate == '*' && right != NULL &&
             right->opcode == MIR_CONST) ||
            mir_homed_wide_constant_binary(insn, &constant));
}

/* Recognize a 32-bit indirect x = x + 1 update. The original load may
 * remain live for postfix semantics; only the constant and sum are dead. */
static int mir_homed_wide_indirect_increment(
    int store_instruction)
{
    const struct MirInsn *store;
    const struct MirInsn *binary;
    const struct MirInsn *right;
    const struct MirInsn *load;

    if (store_instruction < 0 ||
        store_instruction >= mir.count)
        return 0;
    store = &mir.insns[store_instruction];
    if (store->opcode != MIR_STORE_INDIRECT ||
        store->memory_size != 4 || store->bit_width != 0 ||
        store->memory_flags != 0)
        return 0;
    binary = mir_definition(store->src2);
    if (binary == NULL || binary->opcode != MIR_BINARY ||
        binary->immediate != '+' ||
        !type_is_long(binary->type) ||
        type_size(binary->type) != 4 ||
        !type_is_long(binary->secondary_offset) ||
        type_size(binary->secondary_offset) != 4 ||
        mir_value_use_count(binary->dst) != 1)
        return 0;
    right = mir_definition(binary->src2);
    if (right == NULL || right->opcode != MIR_CONST ||
        right->immediate != 1 ||
        type_size(right->type) != 4 ||
        mir_value_use_count(right->dst) != 1)
        return 0;
    load = mir_definition(binary->src1);
    if (load == NULL || load->opcode != MIR_LOAD_INDIRECT ||
        load->memory_size != 4 || load->memory_flags != 0 ||
        load->src1 != store->src1)
        return 0;
    return 1;
}

static int mir_homed_wide_increment_component(int value)
{
    const struct MirInsn *definition = mir_definition(value);
    int instruction;

    if (definition == NULL ||
        type_size(definition->type) != 4)
        return 0;
    for (instruction = 0; instruction < mir.count; ++instruction)
        if (mir_homed_wide_indirect_increment(
                instruction)) {
            const struct MirInsn *binary =
                mir_definition(mir.insns[instruction].src2);
            const struct MirInsn *right =
                mir_definition(binary->src2);
            const struct MirInsn *load =
                mir_definition(binary->src1);

            if (binary->dst == value || right->dst == value ||
                (load->dst == value &&
                 mir_value_use_count(load->dst) == 1))
                return 1;
        }
    return 0;
}

static int mir_emit_homed_wide_indirect_increment(
    MirStream *out, const struct MirInsn *store)
{
    int instruction = (int)(store - mir.insns);
    int preserve_hl_de =
        mir_home_color_live_across(
            instruction, MIR_COLOR_HL_DE);
    int preserve_hl = !preserve_hl_de &&
        mir_home_color_live_across(
            instruction, MIR_COLOR_HL);
    int done_label = new_label();
    int byte;

    if (preserve_hl_de)
        mir_stream_puts("\tpush de\n\tpush hl\n", out);
    if (preserve_hl)
        mir_stream_puts("\tpush hl\n", out);
    if (!mir_emit_home_to_hl(out, store->src1))
        return 0;
    for (byte = 0; byte < 4; ++byte) {
        mir_stream_puts("\tinc (hl)\n", out);
        if (byte != 3) {
            mir_stream_printf(out, "\tjp nz, L%d\n", done_label);
            mir_stream_puts("\tinc hl\n", out);
        }
    }
    mir_stream_printf(out, "L%d:\n", done_label);
    if (preserve_hl)
        mir_stream_puts("\tpop hl\n", out);
    if (preserve_hl_de)
        mir_stream_puts("\tpop hl\n\tpop de\n", out);
    return 1;
}

/* Forwarding a wide value in HL:DE from one instruction to the next reads
 * register liveness through the current colors. A regional plan recolors
 * and spills at region boundaries, so the two instructions must share one
 * region for that reading to describe both. */
static int mir_homed_share_emission_region(int first, int second)
{
    if (!mir_regional_home_plan_is_active())
        return 1;
    return first >= 0 && second >= 0 &&
           first < mir.count && second < mir.count &&
           mir.instruction_regions[first] >= 0 &&
           mir.instruction_regions[first] ==
               mir.instruction_regions[second];
}

static int mir_homed_forwarded_wide_rhs(
    int value, int consumer)
{
    const struct MirInsn *definition = mir_definition(value);
    int definition_index;
    int next;

    if (definition == NULL ||
        definition->opcode != MIR_LOAD_INDIRECT ||
        definition->memory_size != 4 ||
        mir_value_use_count(value) != 1)
        return 0;
    definition_index = (int)(definition - mir.insns);
    next = definition_index + 1;
    while (next < mir.count &&
           mir.insns[next].opcode == MIR_NOP)
        ++next;
    if (next != consumer ||
        next >= mir.count ||
        mir.insns[next].opcode != MIR_BINARY ||
        mir.insns[next].src2 != value ||
        type_size(mir.insns[next].secondary_offset) != 4 ||
        !mir_homed_share_emission_region(definition_index, next))
        return 0;
    return !mir_home_color_live_across(
               definition_index, MIR_COLOR_HL_DE) &&
           !mir_home_color_live_across(
               definition_index, MIR_COLOR_HL) &&
           !mir_home_color_live_across(
               definition_index, MIR_COLOR_DE);
}

/* A right-hand wide load can consume the HL:DE preservation push for its
 * dying left operand as the following binary instruction's stack operand. */
static int mir_homed_stack_forwarded_wide_rhs(
    int value, int consumer)
{
    const struct MirInsn *definition = mir_definition(value);
    const struct MirInsn *binary;
    int definition_index;
    int next;

    if (definition == NULL ||
        definition->opcode != MIR_LOAD_INDIRECT ||
        definition->memory_size != 4 ||
        mir_value_use_count(value) != 1)
        return 0;
    definition_index = (int)(definition - mir.insns);
    next = definition_index + 1;
    while (next < mir.count &&
           mir.insns[next].opcode == MIR_NOP)
        ++next;
    if (next != consumer || next >= mir.count ||
        !mir_homed_share_emission_region(definition_index, next))
        return 0;
    binary = &mir.insns[next];
    /* The consumer pushes its own register saves before its operands, which
     * would land between this stacked left operand and the right one. */
    return binary->opcode == MIR_BINARY &&
           binary->src2 == value &&
           type_size(binary->secondary_offset) == 4 &&
           mir_value_use_count(binary->src1) == 1 &&
           mir.allocation_colors[binary->src1] ==
               MIR_COLOR_HL_DE &&
           mir_home_color_live_across(
               definition_index, MIR_COLOR_HL_DE) &&
           !mir_home_color_live_across(next, MIR_COLOR_BC_IY) &&
           !mir_home_color_live_across(next, MIR_COLOR_BC) &&
           !mir_home_color_live_across(next, MIR_COLOR_HL) &&
           !mir_home_color_live_across(next, MIR_COLOR_DE);
}

static int mir_emit_homed_wide_comparison_instruction(
    MirStream *out, const struct MirInsn *insn)
{
    int instruction = (int)(insn - mir.insns);
    int stack_rhs = mir_homed_stack_forwarded_wide_rhs(
        insn->src2, instruction);
    int direct_right = mir_homed_previous_wide_value_in_hl_de(
        insn, insn->src2);
    int dst_color = mir.allocation_colors[insn->dst];
    int preserve_hl_de =
        mir_home_color_live_across(instruction, MIR_COLOR_HL_DE);
    int preserve_bc_iy =
        mir_home_color_live_across(instruction, MIR_COLOR_BC_IY);
    int preserve_hl =
        dst_color != MIR_COLOR_HL &&
        mir_home_color_live_across(instruction, MIR_COLOR_HL);
    int preserve_de =
        dst_color != MIR_COLOR_DE &&
        mir_home_color_live_across(instruction, MIR_COLOR_DE);
    int preserve_bc =
        dst_color != MIR_COLOR_BC &&
        mir_home_color_live_across(instruction, MIR_COLOR_BC);

    if (preserve_hl_de) mir_stream_puts("\tpush de\n\tpush hl\n", out);
    if (preserve_bc_iy) mir_stream_puts("\tpush iy\n\tpush bc\n", out);
    if (preserve_hl) mir_stream_puts("\tpush hl\n", out);
    if (preserve_de) mir_stream_puts("\tpush de\n", out);
    if (preserve_bc) mir_stream_puts("\tpush bc\n", out);
    /* The signed-constant fast path compares DE:HL with the literal and
     * takes no stack operand, so it needs the left value, not the constant. */
    if (mir_wide_operation_is_signed_const_relational(insn)) {
        if (!mir_emit_wide_home_to_hl_de(out, insn->src1))
            return 0;
    } else if ((!stack_rhs &&
                !mir_emit_wide_home_to_stack(out, insn->src1)) ||
               (!stack_rhs &&
                !direct_right &&
                !mir_homed_forwarded_wide_rhs(
                    insn->src2, instruction) &&
                !mir_emit_wide_home_to_hl_de(out, insn->src2))) {
        return 0;
    }
    if (!mir_emit_wide_operation(out, insn) ||
        !mir_emit_hl_to_home(out, insn->dst))
        return 0;
    if (preserve_bc) mir_stream_puts("\tpop bc\n", out);
    if (preserve_de) mir_stream_puts("\tpop de\n", out);
    if (preserve_hl) mir_stream_puts("\tpop hl\n", out);
    if (preserve_bc_iy) mir_stream_puts("\tpop bc\n\tpop iy\n", out);
    if (preserve_hl_de) mir_stream_puts("\tpop hl\n\tpop de\n", out);
    return 1;
}

static int mir_emit_homed_condition_jump(
    MirStream *out, int value, int instruction, int label, int jump_if_true)
{
    const struct MirInsn *condition = mir_definition(value);
    if (condition != NULL &&
        mir_bool_branch_load_supported((int)(condition - mir.insns)) &&
        ((int)(condition - mir.insns) + 1 == instruction ||
         (int)(condition - mir.insns) + 2 == instruction)) {
        mir_emit_bool_branch_load(out, (int)(condition - mir.insns));
    } else if (condition != NULL && type_size(condition->type) == 4) {
        int preserve_hl_de =
            mir_home_color_live_across(
                instruction, MIR_COLOR_HL_DE) ||
            mir_home_color_live_across(
                instruction, MIR_COLOR_HL) ||
            mir_home_color_live_across(
                instruction, MIR_COLOR_DE);
        if (preserve_hl_de)
            mir_stream_puts("\tpush de\n\tpush hl\n", out);
        if (!mir_emit_wide_home_to_hl_de(out, value))
            return 0;
        mir_stream_puts("\tld a,d\n", out);
        if (type_is_float(condition->type))
            mir_stream_puts("\tand 7fh\n", out);
        mir_stream_puts("\tor e\n\tor h\n\tor l\n", out);
        if (preserve_hl_de)
            mir_stream_puts("\tpop hl\n\tpop de\n", out);
    } else {
        int preserve_hl = mir.allocation_colors[value] != MIR_COLOR_HL;
        if (preserve_hl)
            mir_stream_puts("\tpush hl\n", out);
        if (!mir_emit_home_to_hl(out, value))
            return 0;
        mir_emit_scalar_truth_test(out, value);
        if (preserve_hl)
            mir_stream_puts("\tpop hl\n", out);
    }
    mir_stream_printf(out, jump_if_true ? "\tjp nz, L%d\n" : "\tjp z, L%d\n",
            label);
    return 1;
}

static int mir_emit_homed_truth_jump(MirStream *out, int value, int instruction,
                                     int true_label)
{
    return mir_emit_homed_condition_jump(
        out, value, instruction, true_label, 1);
}

static int mir_homed_reject(const char *reason)
{
    if (getenv("DCC_MIR_HOMED_REPORT") != NULL)
        fprintf(stderr, "; MIR homed function=%s reject=%s spills=%d\n",
                mir.name, reason, mir.allocation_spill_count);
    return 0;
}

static int mir_homed_dimensions_valid(void)
{
    return mir.count >= 0 && mir.count <= mir.capacity &&
           mir.next_value >= 0 && mir.next_value <= mir.capacity &&
           mir.next_label >= 0 && mir.next_label <= mir.capacity &&
           mir.next_call_id >= 0 &&
           mir.object_count >= 0 &&
           mir.object_count <=
               (int)(sizeof(mir.objects) / sizeof(mir.objects[0])) &&
           (mir.count == 0 || mir.insns != NULL) &&
           (mir.next_value == 0 ||
            (mir.allocation_colors != NULL &&
             mir.allocation_spills != NULL &&
             mir.allocation_capacity >= mir.next_value)) &&
           (mir.count == 0 || mir.next_value == 0 ||
            (mir.live_in != NULL && mir.live_out != NULL));
}

static int mir_homed_type_valid(int type)
{
    int base;
    int struct_id;

    if (type < 0 || (unsigned int)type > 0xffffU)
        return 0;
    if (type == 0)
        return 1;
    if ((type & TYPE_PTR2) != 0 && (type & TYPE_PTR) == 0)
        return 0;
    base = type & 15;
    if ((type & TYPE_STRUCT) != 0) {
        struct_id = type_struct_id(type);
        return base == 0 && (type & TYPE_UNSIGNED) == 0 &&
               struct_id > 0 &&
               struct_id <= nstruct_defs;
    }
    if ((type & ~(15 | TYPE_PTR | TYPE_PTR2 | TYPE_UNSIGNED)) != 0 ||
        base < TYPE_CHAR || base > TYPE_BOOL)
        return 0;
    return (type & TYPE_UNSIGNED) == 0 ||
           base == TYPE_CHAR || base == TYPE_INT || base == TYPE_LONG;
}

static int mir_homed_narrow_representation(int type)
{
    return mir_homed_type_valid(type) &&
           !type_is_struct_object(type) &&
           !type_is_float(type) &&
           type_size(type) >= 1 && type_size(type) <= 2;
}

static int mir_homed_value_representation_matches(
    int value, int expected_type)
{
    const struct MirInsn *definition = mir_definition(value);
    int expected_size;
    int source_size;

    if (definition == NULL ||
        !mir_homed_type_valid(definition->type) ||
        !mir_homed_type_valid(expected_type) ||
        type_is_struct_object(definition->type) ||
        type_is_struct_object(expected_type))
        return 0;
    source_size = type_size(definition->type);
    expected_size = type_size(expected_type);
    if (source_size <= 2 && expected_size <= 2)
        return !type_is_float(definition->type) &&
               !type_is_float(expected_type);
    return source_size == 4 && expected_size == 4 &&
           type_is_float(definition->type) ==
               type_is_float(expected_type);
}

/*
 * Homed emission indexes allocation and liveness arrays directly by MIR
 * values. Reject malformed references before selector probes or output can
 * observe them, so a failed candidate remains safe and transactional.
 */
static int mir_homed_value_operands_valid(void)
{
    int instruction;

    for (instruction = 0; instruction < mir.count; ++instruction) {
        const struct MirInsn *insn = &mir.insns[instruction];
        int require_src1 = 0;
        int require_src2 = 0;
        int require_dst = 0;

        if (insn->opcode < MIR_NOP || insn->opcode > MIR_OPAQUE ||
            insn->src1 < -1 || insn->src1 >= mir.next_value ||
            insn->src2 < -1 || insn->src2 >= mir.next_value ||
            insn->dst < -1 || insn->dst >= mir.next_value ||
            insn->object < -1 || insn->object >= mir.object_count)
            return 0;
        switch (insn->opcode) {
        case MIR_PARAM:
        case MIR_CONST:
        case MIR_FLOAT_CONST:
        case MIR_STRING_ADDRESS:
        case MIR_ADDRESS:
        case MIR_LOAD:
            require_dst = 1;
            break;
        case MIR_MEMBER_ADDRESS:
        case MIR_LOAD_INDIRECT:
        case MIR_UNARY:
            require_src1 = 1;
            require_dst = 1;
            break;
        case MIR_INDEX_ADDRESS:
        case MIR_PHI:
        case MIR_BINARY:
            require_src1 = 1;
            require_src2 = 1;
            require_dst = 1;
            break;
        case MIR_STORE:
        case MIR_ARG:
        case MIR_BRANCH_FALSE:
            require_src1 = 1;
            break;
        case MIR_STORE_INDIRECT:
        case MIR_COPY_AGGREGATE:
            require_src1 = 1;
            require_src2 = 1;
            break;
        case MIR_CALL:
            require_src1 = strcmp(insn->name, "<indirect>") == 0;
            require_dst = type_ptr_depth(insn->type) > 0 ||
                          (insn->type & 15) != TYPE_VOID;
            break;
        case MIR_RETURN:
            require_src1 = type_ptr_depth(mir.return_type) > 0 ||
                           (mir.return_type & 15) != TYPE_VOID;
            break;
        default:
            break;
        }
        if ((require_src1 && insn->src1 < 0) ||
            (require_src2 && insn->src2 < 0) ||
            (require_dst && insn->dst < 0))
            return 0;
    }
    return 1;
}

static int mir_homed_ssa_valid(void)
{
    unsigned char *definitions;
    int instruction;
    int valid = 1;

    definitions = (unsigned char *)calloc(
        (size_t)(mir.next_value > 0 ? mir.next_value : 1), 1);
    if (definitions == NULL)
        fatal("out of memory validating homed MIR SSA");
    for (instruction = 0; instruction < mir.count; ++instruction) {
        const struct MirInsn *insn = &mir.insns[instruction];

        if (insn->dst < 0)
            continue;
        if (definitions[insn->dst]) {
            valid = 0;
            break;
        }
        definitions[insn->dst] = 1;
    }
    free(definitions);
    return valid && mir_verify_dominance();
}

static int mir_homed_home_assignments_valid(void)
{
    int value;

    if (mir.allocation_spill_count < 0 ||
        mir.allocation_spill_count > mir.next_value)
        return 0;
    for (value = 0; value < mir.next_value; ++value) {
        int color = mir.allocation_colors[value];
        int spill = mir.allocation_spills[value];

        if (color < -1 || color >= MIR_COLOR_COUNT ||
            spill < -1 || spill >= mir.allocation_spill_count ||
            (color >= 0 && spill >= 0))
            return 0;
    }
    return 1;
}

static int mir_homed_bitfield_valid(const struct MirInsn *insn)
{
    unsigned int value_mask;

    if (insn->bit_width == 0)
        return 1;
    if (insn->bit_width < 1 || insn->bit_width > 16 ||
        insn->bit_shift < 0 || insn->bit_shift > 15 ||
        insn->bit_width + insn->bit_shift > 16)
        return 0;
    value_mask = insn->bit_width == 16
        ? 0xffffU : (1U << insn->bit_width) - 1U;
    return insn->bit_mask ==
        ((value_mask << insn->bit_shift) & 0xffffU);
}

static int mir_homed_noncall_types_valid(void)
{
    int instruction;

    if (!mir_homed_type_valid(mir.return_type))
        return 0;
    for (instruction = 0; instruction < mir.count; ++instruction) {
        const struct MirInsn *insn = &mir.insns[instruction];
        const struct MirInsn *source;

        if (insn->dst >= 0 &&
            !mir_homed_type_valid(insn->type))
            return 0;
        switch (insn->opcode) {
        case MIR_PARAM:
            if (insn->object < -1 ||
                (insn->object >= 0 &&
                 (!mir_homed_type_valid(
                      mir.objects[insn->object].type) ||
                  !mir_homed_value_representation_matches(
                      insn->dst, mir.objects[insn->object].type))))
                return 0;
            break;
        case MIR_FLOAT_CONST:
            if (!type_is_float(insn->type) ||
                type_size(insn->type) != 4)
                return 0;
            break;
        case MIR_ADDRESS:
        case MIR_STRING_ADDRESS:
            if (!mir_homed_narrow_representation(insn->type))
                return 0;
            break;
        case MIR_MEMBER_ADDRESS:
            source = mir_definition(insn->src1);
            if (!mir_homed_narrow_representation(insn->type) ||
                source == NULL ||
                !mir_homed_narrow_representation(source->type))
                return 0;
            break;
        case MIR_INDEX_ADDRESS:
            source = mir_definition(insn->src1);
            if (!mir_homed_narrow_representation(insn->type) ||
                source == NULL ||
                !mir_homed_narrow_representation(source->type))
                return 0;
            source = mir_definition(insn->src2);
            if (source == NULL ||
                !mir_homed_type_valid(source->type) ||
                type_is_struct_object(source->type) ||
                type_is_float(source->type) ||
                (type_size(source->type) != 1 &&
                 type_size(source->type) != 2 &&
                 type_size(source->type) != 4))
                return 0;
            break;
        case MIR_LOAD_INDIRECT:
            source = mir_definition(insn->src1);
            if (source == NULL ||
                !mir_homed_narrow_representation(source->type) ||
                !mir_homed_bitfield_valid(insn))
                return 0;
            break;
        case MIR_STORE_INDIRECT:
            source = mir_definition(insn->src1);
            if (source == NULL ||
                !mir_homed_narrow_representation(source->type) ||
                !mir_homed_bitfield_valid(insn))
                return 0;
            source = mir_definition(insn->src2);
            if (source == NULL)
                return 0;
            if (insn->memory_size == 4) {
                if (!mir_homed_wide_type_supported(source->type))
                    return 0;
            } else if (!mir_homed_narrow_representation(source->type)) {
                return 0;
            }
            break;
        case MIR_COPY_AGGREGATE:
            source = mir_definition(insn->src1);
            if (source == NULL ||
                !mir_homed_narrow_representation(source->type))
                return 0;
            source = mir_definition(insn->src2);
            if (source == NULL ||
                !mir_homed_narrow_representation(source->type))
                return 0;
            break;
        case MIR_PHI:
            if (!mir_homed_value_representation_matches(
                    insn->src1, insn->type) ||
                !mir_homed_value_representation_matches(
                    insn->src2, insn->type))
                return 0;
            break;
        case MIR_BINARY:
            if (!mir_homed_type_valid(insn->secondary_offset) ||
                !mir_homed_value_representation_matches(
                    insn->src1, insn->secondary_offset) ||
                !mir_homed_value_representation_matches(
                    insn->src2, insn->secondary_offset))
                return 0;
            if (insn->immediate == TOK_EQ ||
                insn->immediate == TOK_NE ||
                insn->immediate == '<' ||
                insn->immediate == '>' ||
                insn->immediate == TOK_LE ||
                insn->immediate == TOK_GE) {
                if (!mir_homed_narrow_representation(insn->type))
                    return 0;
            } else if (!mir_homed_value_representation_matches(
                           insn->dst, insn->secondary_offset)) {
                return 0;
            }
            break;
        case MIR_RETURN:
            if ((type_ptr_depth(mir.return_type) > 0 ||
                 (mir.return_type & 15) != TYPE_VOID) &&
                !mir_homed_value_representation_matches(
                    insn->src1, mir.return_type))
                return 0;
            break;
        default:
            break;
        }
    }
    return 1;
}

/* Generic call emission otherwise discovers malformed ARG groups only after
 * writing the function prologue and earlier instructions. Rebuild edges from
 * instruction fields so direct malformed-MIR probes cannot rely on stale
 * cached successors. */
static int mir_homed_instruction_dominates(
    int dominator, int target, const int *labels,
    int *work, unsigned char *visited)
{
    int work_count = 0;

    if (dominator < 0 || dominator >= mir.count ||
        target < 0 || target >= mir.count)
        return 0;
    if (dominator == target)
        return 1;
    memset(visited, 0, (size_t)mir.count);
    if (dominator == 0)
        return 1;
    visited[0] = 1;
    work[work_count++] = 0;
    while (work_count > 0) {
        int instruction = work[--work_count];
        const struct MirInsn *insn = &mir.insns[instruction];
        int successors[2];
        int successor_count = 0;
        int successor;

        if (instruction == target)
            return 0;
        if (insn->opcode == MIR_JUMP ||
            insn->opcode == MIR_BRANCH_FALSE)
            successors[successor_count++] = labels[insn->label];
        if (insn->opcode != MIR_JUMP &&
            insn->opcode != MIR_RETURN &&
            instruction + 1 < mir.count)
            successors[successor_count++] = instruction + 1;
        for (successor = 0; successor < successor_count; ++successor) {
            int next = successors[successor];

            if (next < 0 || next >= mir.count ||
                next == dominator || visited[next])
                continue;
            visited[next] = 1;
            work[work_count++] = next;
        }
    }
    return 1;
}

static int mir_homed_value_has_unique_definition(
    int value, const struct MirInsn *expected)
{
    const struct MirInsn *definition = NULL;
    int instruction;

    for (instruction = 0; instruction < mir.count; ++instruction)
        if (mir.insns[instruction].dst == value) {
            if (definition != NULL)
                return 0;
            definition = &mir.insns[instruction];
        }
    return definition == expected;
}

/*
 * Representation-identity casts may be removed before selection while their
 * consumer retains the converted type. Mirror that optimizer contract here:
 * only equal-width, non-floating scalar casts of 2 or 4 bytes are identities.
 */
static int mir_homed_argument_source_type_valid(
    int source_type, int argument_type)
{
    int size;

    if (source_type == argument_type)
        return 1;
    if (type_is_struct_object(source_type) ||
        type_is_struct_object(argument_type) ||
        type_is_float(source_type) ||
        type_is_float(argument_type))
        return 0;
    size = type_size(source_type);
    return size == type_size(argument_type) && (size == 2 || size == 4);
}

static int mir_homed_call_valid(
    int call_instruction, const int *labels,
    int *work, unsigned char *visited)
{
    const struct MirInsn *call = &mir.insns[call_instruction];
    struct Sym *callee;
    int returns_value;
    int argument_count = 0;
    int instruction;

    returns_value = type_ptr_depth(call->type) > 0 ||
                    (call->type & 15) != TYPE_VOID;
    if (call->secondary_offset < 0 ||
        call->secondary_offset >= mir.next_call_id ||
        call->src1 >= 0 || call->src2 >= 0 ||
        (!strcmp(call->name, "<indirect>")) ||
        (returns_value &&
         (call->dst < 0 ||
          mir_definition(call->dst) != call ||
          !mir_homed_value_has_unique_definition(call->dst, call))))
        return 0;
    callee = find_global(call->name);
    if (callee == NULL || callee->storage != SC_FUNC ||
        callee->is_funcptr || callee->type != call->type ||
        (callee->has_proto &&
         (callee->proto_nargs < 0 ||
          callee->proto_nargs > MAX_PROTO_PARAMS)))
        return 0;
    for (instruction = 0; instruction < mir.count; ++instruction) {
        const struct MirInsn *argument = &mir.insns[instruction];
        const struct MirInsn *definition;

        if (instruction != call_instruction &&
            argument->opcode == MIR_CALL &&
            argument->secondary_offset == call->secondary_offset)
            return 0;
        if (argument->opcode != MIR_ARG ||
            argument->secondary_offset != call->secondary_offset)
            continue;
        if (instruction >= call_instruction ||
            argument->immediate != argument_count)
            return 0;
        definition = mir_definition(argument->src1);
        if (definition == NULL ||
            definition >= argument ||
            !mir_homed_argument_source_type_valid(
                definition->type, argument->type) ||
            !mir_homed_instruction_dominates(
                instruction, call_instruction,
                labels, work, visited) ||
            !mir_homed_instruction_dominates(
                (int)(definition - mir.insns), call_instruction,
                labels, work, visited))
            return 0;
        if (callee->has_proto &&
            argument->immediate < callee->proto_nargs &&
            argument->immediate < MAX_PROTO_PARAMS &&
            argument->type !=
                callee->proto_types[argument->immediate])
            return 0;
        ++argument_count;
    }
    if (callee->has_proto &&
        (argument_count < callee->proto_nargs ||
         (!callee->proto_variadic &&
          argument_count != callee->proto_nargs)))
        return 0;
    return 1;
}

static int mir_homed_calls_valid(void)
{
    int *labels;
    int *work;
    unsigned char *visited;
    int has_calls = 0;
    int instruction;
    int valid = 1;

    for (instruction = 0; instruction < mir.count; ++instruction)
        if (mir.insns[instruction].opcode == MIR_CALL ||
            mir.insns[instruction].opcode == MIR_ARG) {
            has_calls = 1;
            break;
        }
    if (!has_calls)
        return 1;
    labels = (int *)malloc(
        (size_t)(mir.next_label > 0 ? mir.next_label : 1) *
        sizeof(*labels));
    work = (int *)malloc(
        (size_t)(mir.count > 0 ? mir.count : 1) * sizeof(*work));
    visited = (unsigned char *)malloc(
        (size_t)(mir.count > 0 ? mir.count : 1) * sizeof(*visited));
    if (labels == NULL || work == NULL || visited == NULL) {
        free(visited);
        free(work);
        free(labels);
        return 0;
    }
    for (instruction = 0; instruction < mir.next_label; ++instruction)
        labels[instruction] = -1;
    for (instruction = 0; instruction < mir.count; ++instruction)
        if (mir.insns[instruction].opcode == MIR_LABEL &&
            mir.insns[instruction].label >= 0 &&
            mir.insns[instruction].label < mir.next_label)
            labels[mir.insns[instruction].label] = instruction;
    for (instruction = 0; instruction < mir.count; ++instruction) {
        const struct MirInsn *insn = &mir.insns[instruction];

        if (insn->opcode == MIR_CALL &&
            !mir_homed_call_valid(
                instruction, labels, work, visited)) {
            valid = 0;
            break;
        }
        if (insn->opcode == MIR_ARG) {
            int call_count = 0;
            int scan;

            for (scan = instruction + 1; scan < mir.count; ++scan)
                if (mir.insns[scan].opcode == MIR_CALL &&
                    mir.insns[scan].secondary_offset ==
                        insn->secondary_offset)
                    ++call_count;
            if (call_count != 1) {
                valid = 0;
                break;
            }
        }
    }
    free(visited);
    free(work);
    free(labels);
    return valid;
}

static int mir_homed_branch_targets_valid(void)
{
    unsigned char *definitions;
    int instruction;
    int valid = 1;

    /* Every label must be in range and unique because dominance and emission
     * index the label table even when no branch currently targets it. */
    definitions = (unsigned char *)calloc(
        (size_t)(mir.next_label > 0 ? mir.next_label : 1), 1);
    if (definitions == NULL)
        fatal("out of memory validating homed MIR branch targets");
    for (instruction = 0; instruction < mir.count; ++instruction) {
        const struct MirInsn *insn = &mir.insns[instruction];

        if (insn->opcode != MIR_LABEL)
            continue;
        if (insn->label < 0 || insn->label >= mir.next_label ||
            definitions[insn->label] != 0) {
            valid = 0;
            break;
        }
        definitions[insn->label] = 1;
    }
    for (instruction = 0; valid && instruction < mir.count; ++instruction) {
        const struct MirInsn *insn = &mir.insns[instruction];

        if (insn->opcode != MIR_JUMP &&
            insn->opcode != MIR_BRANCH_FALSE)
            continue;
        if (insn->label >= 0 && insn->label < mir.next_label &&
            definitions[insn->label] == 1)
            continue;
        valid = 0;
        break;
    }
    free(definitions);
    return valid;
}

int mir_homed_cfg_depends_on_word_store(void)
{
    int instruction;

    for (instruction = 0; instruction < mir.count; ++instruction)
        if (mir.insns[instruction].opcode == MIR_STORE &&
            !mir_object_is_fully_promoted(mir.insns[instruction].object))
            return 1;
    return 0;
}

int mir_homed_cfg_depends_on_dynamic_index(void)
{
    int instruction;

    for (instruction = 0; instruction < mir.count; ++instruction) {
        const struct MirInsn *insn = &mir.insns[instruction];
        const struct MirInsn *index_definition;
        if (insn->opcode != MIR_INDEX_ADDRESS)
            continue;
        index_definition = mir_definition(insn->src2);
        if (index_definition == NULL ||
            index_definition->opcode != MIR_CONST)
            return 1;
    }
    return 0;
}

/* Keep index-only stores on their incumbent path, which peephole can fuse
 * with a preceding bulk operation. */
static int mir_homed_byte_member_address_is_disposable(int value)
{
    int has_member_offset = 0;
    int budget = 64;

    while (budget-- > 0) {
        const struct MirInsn *address = mir_definition(value);

        if (address == NULL || mir_value_use_count(value) != 1)
            return 0;
        if (address->opcode == MIR_ADDRESS)
            return has_member_offset;
        if (address->opcode == MIR_MEMBER_ADDRESS) {
            has_member_offset |=
                ((unsigned long)address->immediate & 0xffffUL) != 0;
        } else if (address->opcode == MIR_INDEX_ADDRESS) {
            const struct MirInsn *index = mir_definition(address->src2);

            if (index == NULL || index->opcode != MIR_CONST)
                return 0;
        } else {
            return 0;
        }
        value = address->src1;
    }
    return 0;
}

static int mir_homed_constant_absolute_access_supported(
    const struct MirInsn *insn)
{
    const struct MirInsn *source;

    if (!mir_constant_absolute_access_supported(insn))
        return 0;
    if (insn->memory_size != 1)
        return 1;
    if (insn->opcode != MIR_STORE_INDIRECT)
        return 0;
    source = mir_definition(insn->src2);
    return mir_cfg_block_count() == 1 ||
        (source != NULL && source->opcode == MIR_CONST &&
         mir_homed_byte_member_address_is_disposable(insn->src1));
}

int mir_homed_cfg_depends_on_constant_absolute(void)
{
    int instruction;

    for (instruction = 0; instruction < mir.count; ++instruction)
        if (mir_homed_constant_absolute_access_supported(
                &mir.insns[instruction]))
            return 1;
    return 0;
}

static int mir_homed_requires_ix_frame(void)
{
    int instruction;

    if (mir_has_lazy_parameters())
        return 1;
    /* A regional plan reads rematerialized parameters and named object
     * homes through IX, whatever the frame size. */
    if (mir_regional_home_plan_is_active()) {
        int value;

        for (value = 0; value < mir.next_value; ++value)
            if ((mir_regional_rematerialization_kind(value) ==
                     MIR_REGIONAL_REMAT_PARAMETER &&
                 mir_value_has_use(value)) ||
                mir_regional_object_home_offset(value, NULL))
                return 1;
    }
    for (instruction = 0; instruction < mir.count; ++instruction) {
        const struct MirInsn *insn = &mir.insns[instruction];
        int memory_type, memory_storage, memory_offset;

        if (!mir_insn_is_reachable(instruction))
            continue;
        if (insn->opcode == MIR_PARAM && insn->dst >= 0 &&
            type_size(insn->type) == 4 &&
            mir_value_has_use(insn->dst))
            return 1;
        if (insn->opcode != MIR_LOAD && insn->opcode != MIR_ADDRESS &&
            (insn->opcode != MIR_STORE ||
             mir_object_is_fully_promoted(insn->object)))
            continue;
        if (mir_scalar_memory_location(insn, &memory_type, &memory_storage,
                                       &memory_offset) &&
            (memory_storage == SC_LOCAL || memory_storage == SC_PARAM))
            return 1;
    }
    return 0;
}

static int mir_homed_frame_offset(int storage, int offset, int uses_iy)
{
    return storage == SC_PARAM && uses_iy ? offset + 2 : offset;
}

static const struct MirInsn *mir_homed_immediate_wide_named_store(
    const struct MirInsn *producer)
{
    int instruction = (int)(producer - mir.insns);
    const struct MirInsn *store;
    int memory_type, memory_storage, memory_offset;

    if (!mir_regional_home_plan_is_active() ||
        instruction + 1 >= mir.count ||
        producer->dst < 0 ||
        mir_value_use_count(producer->dst) != 1)
        return NULL;
    store = &mir.insns[instruction + 1];
    if (store->opcode != MIR_STORE ||
        store->src1 != producer->dst ||
        !mir_scalar_memory_location(
            store, &memory_type, &memory_storage, &memory_offset) ||
        type_size(memory_type) != 4 ||
        (memory_storage != SC_GLOBAL &&
         memory_storage != SC_EXTERN))
        return NULL;
    return store;
}

/* The linker cannot resolve an external symbol plus an offset, so the high
 * word of a 32-bit extern object is reached through HL instead of name+2.
 * Both forms change only the registers the direct form changes. */
static int mir_homed_named_object_is_extern(const struct MirInsn *insn)
{
    int memory_type, memory_storage, memory_offset;

    return mir_scalar_memory_location(
               insn, &memory_type, &memory_storage, &memory_offset) &&
           memory_storage == SC_EXTERN;
}

static void mir_emit_homed_wide_symbol_load(
    MirStream *out, const struct MirInsn *insn, const char *assembly_name)
{
    if (mir_homed_named_object_is_extern(insn))
        mir_stream_printf(out,
                "\tld hl,%s\n\tinc hl\n\tinc hl\n"
                "\tld e,(hl)\n\tinc hl\n\tld d,(hl)\n\tld hl,(%s)\n",
                assembly_name, assembly_name);
    else
        mir_stream_printf(out, "\tld hl,(%s)\n\tld de,(%s+2)\n",
                assembly_name, assembly_name);
}

static void mir_emit_homed_wide_symbol_store(
    MirStream *out, const struct MirInsn *insn, const char *assembly_name)
{
    if (mir_homed_named_object_is_extern(insn))
        mir_stream_printf(out,
                "\tld (%s),hl\n\tpush hl\n\tld hl,%s\n\tinc hl\n\tinc hl\n"
                "\tld (hl),e\n\tinc hl\n\tld (hl),d\n\tpop hl\n",
                assembly_name, assembly_name);
    else
        mir_stream_printf(out, "\tld (%s),hl\n\tld (%s+2),de\n",
                assembly_name, assembly_name);
}

static int mir_emit_current_wide_named_store(
    MirStream *out, const struct MirInsn *store)
{
    int memory_type, memory_storage, memory_offset;
    struct Sym *global;
    const char *assembly_name;

    if (!mir_scalar_memory_location(
            store, &memory_type, &memory_storage, &memory_offset))
        return 0;
    global = find_global(store->name);
    assembly_name = asm_name_for(
        global != NULL ? sym_asm_name(global)
                       : mir_declared_link_name(store->name));
    if ((memory_storage == SC_EXTERN ||
         (global != NULL && global->needs_extrn)) &&
        mir_extrn_should_emit(global))
        mir_stream_printf(out, "\textrn %s\n", assembly_name);
    mir_emit_homed_wide_symbol_store(out, store, assembly_name);
    return 1;
}

static int mir_emit_homed_wide_binary_instruction(
    MirStream *out, const struct MirInsn *insn,
    int *stored_directly)
{
    int instruction = (int)(insn - mir.insns);
    int stack_rhs = mir_homed_stack_forwarded_wide_rhs(
        insn->src2, instruction);
    int direct_right = mir_homed_previous_wide_value_in_hl_de(
        insn, insn->src2);
    int dst_color = mir.allocation_colors[insn->dst];
    int preserve_hl_de =
        dst_color != MIR_COLOR_HL_DE &&
        mir_home_color_live_across(instruction, MIR_COLOR_HL_DE);
    int preserve_bc_iy =
        dst_color != MIR_COLOR_BC_IY &&
        mir_home_color_live_across(instruction, MIR_COLOR_BC_IY);
    int preserve_hl =
        dst_color != MIR_COLOR_HL_DE &&
        mir_home_color_live_across(instruction, MIR_COLOR_HL);
    int preserve_de =
        dst_color != MIR_COLOR_HL_DE &&
        mir_home_color_live_across(instruction, MIR_COLOR_DE);
    int preserve_bc =
        dst_color != MIR_COLOR_BC_IY &&
        mir_home_color_live_across(instruction, MIR_COLOR_BC);
    const struct MirInsn *store =
        mir_homed_immediate_wide_named_store(insn);
    long constant;

    *stored_directly = 0;
    if (preserve_hl_de) mir_stream_puts("\tpush de\n\tpush hl\n", out);
    if (preserve_bc_iy) mir_stream_puts("\tpush iy\n\tpush bc\n", out);
    if (preserve_hl) mir_stream_puts("\tpush hl\n", out);
    if (preserve_de) mir_stream_puts("\tpush de\n", out);
    if (preserve_bc) mir_stream_puts("\tpush bc\n", out);
    if (mir_homed_wide_constant_binary(insn, &constant)) {
        unsigned long bits = (unsigned long)constant;
        unsigned int low = (unsigned int)(bits & 0xffffUL);
        unsigned int high = (unsigned int)((bits >> 16) & 0xffffUL);
        if (!mir_emit_wide_home_to_hl_de(out, insn->src1))
            return 0;
        if (insn->immediate == '+' && bits == 1) {
            int no_carry = new_label();
            mir_stream_puts("\tinc hl\n\tld a,h\n\tor l\n", out);
            mir_stream_printf(out, "\tjp nz, L%d\n\tinc de\nL%d:\n",
                    no_carry, no_carry);
        } else if (insn->immediate == '-' && bits == 1) {
            int no_borrow = new_label();
            mir_stream_puts("\tld a,h\n\tor l\n", out);
            mir_stream_printf(out, "\tjp nz, L%d\n\tdec de\nL%d:\n\tdec hl\n",
                    no_borrow, no_borrow);
        } else if (insn->immediate == '+' || insn->immediate == '-') {
            mir_stream_printf(out, "\tld bc,%u\n\t%s\n\tex de,hl\n\tld bc,%u\n\t%s\n"
                         "\tex de,hl\n",
                    low, insn->immediate == '+' ? "add hl,bc"
                                                : "or a\n\tsbc hl,bc",
                    high, insn->immediate == '+' ? "adc hl,bc"
                                                 : "sbc hl,bc");
        } else if (insn->immediate == '*' ||
                   insn->immediate == TOK_SHL ||
                   insn->immediate == TOK_SHR) {
            long shift = insn->immediate == '*'
                ? mir_ulong_log2_pow2(bits)
                : constant;
            mir_emit_wide_shift_by_constant(
                out, insn->immediate != TOK_SHR,
                (insn->secondary_offset & TYPE_UNSIGNED) != 0, shift);
        } else {
            const char *operation = insn->immediate == '&' ? "and" :
                                    insn->immediate == '|' ? "or" : "xor";
            mir_stream_printf(out,
                    "\tld a,l\n\t%s %u\n\tld l,a\n"
                    "\tld a,h\n\t%s %u\n\tld h,a\n"
                    "\tld a,e\n\t%s %u\n\tld e,a\n"
                    "\tld a,d\n\t%s %u\n\tld d,a\n",
                    operation, low & 255, operation, low >> 8,
                    operation, high & 255, operation, high >> 8);
        }
        if (store != NULL) {
            if (!mir_emit_current_wide_named_store(out, store))
                return 0;
            *stored_directly = 1;
        } else if (!mir_emit_hl_de_to_wide_home(out, insn->dst)) {
            return 0;
        }
    } else {
        if ((!stack_rhs &&
            !mir_emit_wide_home_to_stack(out, insn->src1)) ||
            (!stack_rhs &&
            !direct_right &&
            !mir_homed_forwarded_wide_rhs(
                insn->src2, instruction) &&
            !mir_emit_wide_home_to_hl_de(out, insn->src2)) ||
            !mir_emit_wide_operation(out, insn)) {
            return 0;
        }
        if (store != NULL) {
            if (!mir_emit_current_wide_named_store(out, store))
                return 0;
            *stored_directly = 1;
        } else if (!mir_emit_hl_de_to_wide_home(out, insn->dst)) {
            return 0;
        }
    }
    if (preserve_bc) mir_stream_puts("\tpop bc\n", out);
    if (preserve_de) mir_stream_puts("\tpop de\n", out);
    if (preserve_hl) mir_stream_puts("\tpop hl\n", out);
    if (preserve_bc_iy) mir_stream_puts("\tpop bc\n\tpop iy\n", out);
    if (preserve_hl_de) mir_stream_puts("\tpop hl\n\tpop de\n", out);
    return 1;
}

static int mir_only_value_homed_across(
    int instruction, int allowed_value)
{
    int value;

    if (mir.live_in == NULL || mir.live_out == NULL)
        return 0;
    for (value = 0; value < mir.next_value; ++value)
        if (value != allowed_value &&
            mir.allocation_colors[value] >= 0 &&
            MIR_LIVE_TEST(mir.live_in, instruction, value) &&
            MIR_LIVE_TEST(mir.live_out, instruction, value))
            return 0;
    return 1;
}

static int mir_homed_deferred_wide_rhs_consumer(int instruction)
{
    const struct MirInsn *unary;
    const struct MirInsn *source;
    const struct MirInsn *consumer;

    if (!mir_regional_home_plan_is_active() ||
        instruction < 0 || instruction + 1 >= mir.count)
        return -1;
    unary = &mir.insns[instruction];
    consumer = &mir.insns[instruction + 1];
    source = mir_definition(unary->src1);
    if (unary->opcode != MIR_UNARY ||
        unary->immediate != 0 ||
        source == NULL ||
        type_size(source->type) > 2 ||
        !type_is_long(unary->type) ||
        type_size(unary->type) != 4 ||
        mir_value_use_count(unary->dst) != 1 ||
        consumer->opcode != MIR_BINARY ||
        consumer->src2 != unary->dst ||
        !mir_homed_wide_binary_supported(consumer) ||
        !mir_only_value_homed_across(
            instruction, consumer->src1) ||
        !mir_only_value_homed_across(
            instruction + 1, -1))
        return -1;
    return instruction + 1;
}

static int mir_emit_homed_deferred_wide_rhs(
    MirStream *out, const struct MirInsn *unary,
    const struct MirInsn *consumer)
{
    const struct MirInsn *source = mir_definition(unary->src1);

    return source != NULL &&
           mir_emit_wide_home_to_stack(out, consumer->src1) &&
           mir_emit_home_to_hl(out, unary->src1) &&
           mir_emit_cast(out, source->type, unary->type);
}

static int mir_homed_deferred_wide_load_pair_consumer(
    int instruction)
{
    const struct MirInsn *left;
    const struct MirInsn *right;
    const struct MirInsn *consumer;
    int left_type, left_storage, left_offset;
    int right_type, right_storage, right_offset;

    if (!mir_regional_home_plan_is_active() ||
        instruction < 0 || instruction + 2 >= mir.count)
        return -1;
    left = &mir.insns[instruction];
    right = &mir.insns[instruction + 1];
    consumer = &mir.insns[instruction + 2];
    if (left->opcode != MIR_LOAD ||
        right->opcode != MIR_LOAD ||
        consumer->opcode != MIR_BINARY ||
        consumer->src1 != left->dst ||
        consumer->src2 != right->dst ||
        type_size(left->type) != 4 ||
        type_size(right->type) != 4 ||
        mir_value_use_count(left->dst) != 1 ||
        mir_value_use_count(right->dst) != 1 ||
        !mir_homed_wide_binary_supported(consumer) ||
        !mir_scalar_memory_location(
            left, &left_type, &left_storage, &left_offset) ||
        !mir_scalar_memory_location(
            right, &right_type, &right_storage, &right_offset) ||
        (left_storage != SC_GLOBAL &&
         left_storage != SC_EXTERN) ||
        (right_storage != SC_GLOBAL &&
         right_storage != SC_EXTERN) ||
        !mir_only_value_homed_across(instruction, -1) ||
        !mir_only_value_homed_across(instruction + 1, -1) ||
        !mir_only_value_homed_across(instruction + 2, -1))
        return -1;
    return instruction + 2;
}

static int mir_emit_homed_named_wide_load_to_hl_de(
    MirStream *out, const struct MirInsn *load)
{
    int memory_type, memory_storage, memory_offset;
    struct Sym *global;
    const char *assembly_name;

    if (!mir_scalar_memory_location(
            load, &memory_type, &memory_storage,
            &memory_offset) ||
        (memory_storage != SC_GLOBAL &&
         memory_storage != SC_EXTERN))
        return 0;
    global = find_global(load->name);
    assembly_name = asm_name_for(
        global != NULL ? sym_asm_name(global)
                       : mir_declared_link_name(load->name));
    if ((memory_storage == SC_EXTERN ||
         (global != NULL && global->needs_extrn)) &&
        mir_extrn_should_emit(global))
        mir_stream_printf(out, "\textrn %s\n", assembly_name);
    mir_emit_homed_wide_symbol_load(out, load, assembly_name);
    return 1;
}

static int mir_emit_homed_wide_indirect_load(MirStream *out,
                                             const struct MirInsn *insn)
{
    int instruction = (int)(insn - mir.insns);
    int next_instruction = instruction + 1;
    int forward_rhs;
    int stack_rhs;
    int dst_color = mir.allocation_colors[insn->dst];
    int preserve_hl_de =
        dst_color != MIR_COLOR_HL_DE &&
        mir_home_color_live_across(instruction, MIR_COLOR_HL_DE);
    int preserve_bc_iy =
        dst_color != MIR_COLOR_BC_IY &&
        mir_home_color_live_across(instruction, MIR_COLOR_BC_IY);
    int preserve_hl =
        dst_color != MIR_COLOR_HL_DE &&
        mir_home_color_live_across(instruction, MIR_COLOR_HL);
    int preserve_de =
        dst_color != MIR_COLOR_HL_DE &&
        mir_home_color_live_across(instruction, MIR_COLOR_DE);

    while (next_instruction < mir.count &&
           mir.insns[next_instruction].opcode == MIR_NOP)
        ++next_instruction;
    forward_rhs = mir_homed_forwarded_wide_rhs(
        insn->dst, next_instruction);
    stack_rhs = mir_homed_stack_forwarded_wide_rhs(
        insn->dst, next_instruction);
    if (preserve_hl_de) mir_stream_puts("\tpush de\n\tpush hl\n", out);
    if (preserve_bc_iy) mir_stream_puts("\tpush iy\n\tpush bc\n", out);
    if (preserve_hl) mir_stream_puts("\tpush hl\n", out);
    if (preserve_de) mir_stream_puts("\tpush de\n", out);
    if (!mir_emit_home_to_hl(out, insn->src1))
        return 0;
    if (dst_color == MIR_COLOR_HL_DE &&
        mir_homed_cfg_depends_on_dynamic_index() &&
        mir.allocation_colors[insn->src1] != MIR_COLOR_DE &&
        mir.allocation_colors[insn->src1] != MIR_COLOR_HL_DE) {
        mir_stream_puts("\tld e,(hl)\n\tinc hl\n\tld d,(hl)\n\tinc hl\n"
              "\tld a,(hl)\n\tinc hl\n\tld h,(hl)\n\tld l,a\n"
              "\tex de,hl\n", out);
    } else {
        mir_stream_puts("\tpush hl\n\tld a,(hl)\n\tinc hl\n"
              "\tld h,(hl)\n\tld l,a\n\tex (sp),hl\n"
              "\tinc hl\n\tinc hl\n\tld e,(hl)\n\tinc hl\n"
              "\tld d,(hl)\n\tpop hl\n", out);
    }
    if (!forward_rhs && !stack_rhs &&
        !mir_emit_hl_de_to_wide_home(out, insn->dst))
        return 0;
    if (preserve_de) mir_stream_puts("\tpop de\n", out);
    if (preserve_hl) mir_stream_puts("\tpop hl\n", out);
    if (preserve_bc_iy) mir_stream_puts("\tpop bc\n\tpop iy\n", out);
    if (preserve_hl_de && !stack_rhs)
        mir_stream_puts("\tpop hl\n\tpop de\n", out);
    return 1;
}

static int mir_emit_homed_wide_indirect_store(MirStream *out,
                                              const struct MirInsn *insn)
{
    int instruction = (int)(insn - mir.insns);
    int preserve_hl_de =
        mir_home_color_live_across(instruction, MIR_COLOR_HL_DE);
    int preserve_bc_iy =
        mir_home_color_live_across(instruction, MIR_COLOR_BC_IY);
    int preserve_hl =
        mir_home_color_live_across(instruction, MIR_COLOR_HL);
    int preserve_de =
        mir_home_color_live_across(instruction, MIR_COLOR_DE);
    int preserve_bc =
        mir_home_color_live_across(instruction, MIR_COLOR_BC);

    if (preserve_hl_de) mir_stream_puts("\tpush de\n\tpush hl\n", out);
    if (preserve_bc_iy) mir_stream_puts("\tpush iy\n\tpush bc\n", out);
    if (preserve_hl) mir_stream_puts("\tpush hl\n", out);
    if (preserve_de) mir_stream_puts("\tpush de\n", out);
    if (preserve_bc) mir_stream_puts("\tpush bc\n", out);
    if (!mir_emit_home_push(out, insn->src1))
        return 0;
    if (!mir_emit_wide_home_to_hl_de(out, insn->src2))
        return 0;
    mir_stream_puts("\tpop bc\n\tpush de\n\tex de,hl\n"
          "\tld h,b\n\tld l,c\n\tld (hl),e\n\tinc hl\n"
          "\tld (hl),d\n\tinc hl\n\tpop de\n"
          "\tld (hl),e\n\tinc hl\n\tld (hl),d\n", out);
    if (preserve_bc) mir_stream_puts("\tpop bc\n", out);
    if (preserve_de) mir_stream_puts("\tpop de\n", out);
    if (preserve_hl) mir_stream_puts("\tpop hl\n", out);
    if (preserve_bc_iy) mir_stream_puts("\tpop bc\n\tpop iy\n", out);
    if (preserve_hl_de) mir_stream_puts("\tpop hl\n\tpop de\n", out);
    return 1;
}

static int mir_emit_homed_wide_named_load(MirStream *out,
                                          const struct MirInsn *insn,
                                          const char *assembly_name)
{
    int instruction = (int)(insn - mir.insns);
    int dst_color = mir.allocation_colors[insn->dst];
    int preserve_hl_de =
        dst_color != MIR_COLOR_HL_DE &&
        mir_home_color_live_across(instruction, MIR_COLOR_HL_DE);
    int preserve_bc_iy =
        dst_color != MIR_COLOR_BC_IY &&
        mir_home_color_live_across(instruction, MIR_COLOR_BC_IY);
    int preserve_hl =
        dst_color != MIR_COLOR_HL_DE &&
        mir_home_color_live_across(instruction, MIR_COLOR_HL);
    int preserve_de =
        dst_color != MIR_COLOR_HL_DE &&
        mir_home_color_live_across(instruction, MIR_COLOR_DE);

    if (preserve_hl_de) mir_stream_puts("\tpush de\n\tpush hl\n", out);
    if (preserve_bc_iy) mir_stream_puts("\tpush iy\n\tpush bc\n", out);
    if (preserve_hl) mir_stream_puts("\tpush hl\n", out);
    if (preserve_de) mir_stream_puts("\tpush de\n", out);
    mir_emit_homed_wide_symbol_load(out, insn, assembly_name);
    if (!mir_emit_hl_de_to_wide_home(out, insn->dst))
        return 0;
    if (preserve_de) mir_stream_puts("\tpop de\n", out);
    if (preserve_hl) mir_stream_puts("\tpop hl\n", out);
    if (preserve_bc_iy) mir_stream_puts("\tpop bc\n\tpop iy\n", out);
    if (preserve_hl_de) mir_stream_puts("\tpop hl\n\tpop de\n", out);
    return 1;
}

/* Whether MIR_PARAM loads its value into the home. A lazy or rematerialized
 * parameter, or one whose home is its own frame slot, is read where it is
 * used and loads nothing. */
int mir_homed_param_is_loaded(const struct MirInsn *insn)
{
    int home_offset;

    if (!mir_value_has_use(insn->dst) ||
        mir_regional_rematerialization_kind(insn->dst) ==
            MIR_REGIONAL_REMAT_PARAMETER ||
        mir_is_lazy_parameter(insn->dst))
        return 0;
    return !mir_regional_object_home_offset(insn->dst, &home_offset) ||
           home_offset != mir.objects[insn->object].offset +
               (mir_home_uses_iy() ? 2 : 0);
}

static int mir_homed_previous_wide_value_in_hl_de(
    const struct MirInsn *consumer, int value)
{
    int previous = (int)(consumer - mir.insns) - 1;

    if (!mir_regional_home_plan_is_active() &&
        mir_cfg_block_count() <= 1)
        return 0;
    while (previous >= 0 &&
           mir.insns[previous].opcode == MIR_NOP)
        --previous;
    if (previous < 0 ||
        mir.insns[previous].dst != value ||
        type_size(mir.insns[previous].type) != 4 ||
        !mir_homed_share_emission_region(
            previous, (int)(consumer - mir.insns)))
        return 0;
    /* A wide parameter is loaded straight into its home, not through HL:DE,
     * and some parameters load nothing at all. */
    if (mir.insns[previous].opcode == MIR_PARAM &&
        (mir.allocation_colors[value] != MIR_COLOR_HL_DE ||
         !mir_homed_param_is_loaded(&mir.insns[previous])))
        return 0;
    return !mir_home_color_live_across(
               previous, MIR_COLOR_HL_DE) &&
           !mir_home_color_live_across(
               previous, MIR_COLOR_HL) &&
           !mir_home_color_live_across(
               previous, MIR_COLOR_DE);
}

static int mir_emit_homed_wide_named_store(MirStream *out,
                                           const struct MirInsn *insn,
                                           const char *assembly_name)
{
    int instruction = (int)(insn - mir.insns);
    int direct = mir_homed_previous_wide_value_in_hl_de(
        insn, insn->src1);
    int preserve_hl_de =
        mir_home_color_live_across(instruction, MIR_COLOR_HL_DE);
    int preserve_bc_iy =
        mir_home_color_live_across(instruction, MIR_COLOR_BC_IY);
    int preserve_hl =
        mir_home_color_live_across(instruction, MIR_COLOR_HL);
    int preserve_de =
        mir_home_color_live_across(instruction, MIR_COLOR_DE);
    int preserve_bc =
        mir_home_color_live_across(instruction, MIR_COLOR_BC);

    if (!direct) {
        if (preserve_hl_de) mir_stream_puts("\tpush de\n\tpush hl\n", out);
        if (preserve_bc_iy) mir_stream_puts("\tpush iy\n\tpush bc\n", out);
        if (preserve_hl) mir_stream_puts("\tpush hl\n", out);
        if (preserve_de) mir_stream_puts("\tpush de\n", out);
        if (preserve_bc) mir_stream_puts("\tpush bc\n", out);
        if (!mir_emit_wide_home_to_hl_de(out, insn->src1))
            return 0;
    }
    mir_emit_homed_wide_symbol_store(out, insn, assembly_name);
    if (!direct) {
        if (preserve_bc) mir_stream_puts("\tpop bc\n", out);
        if (preserve_de) mir_stream_puts("\tpop de\n", out);
        if (preserve_hl) mir_stream_puts("\tpop hl\n", out);
        if (preserve_bc_iy) mir_stream_puts("\tpop bc\n\tpop iy\n", out);
        if (preserve_hl_de) mir_stream_puts("\tpop hl\n\tpop de\n", out);
    }
    return 1;
}

static int mir_emit_homed_wide_frame_load(MirStream *out,
                                           const struct MirInsn *insn,
                                           int offset)
{
    int instruction = (int)(insn - mir.insns);
    int dst_color = mir.allocation_colors[insn->dst];
    int preserve_hl_de =
        dst_color != MIR_COLOR_HL_DE &&
        mir_home_color_live_across(instruction, MIR_COLOR_HL_DE);
    int preserve_bc_iy =
        dst_color != MIR_COLOR_BC_IY &&
        mir_home_color_live_across(instruction, MIR_COLOR_BC_IY);
    int preserve_hl =
        dst_color != MIR_COLOR_HL_DE &&
        mir_home_color_live_across(instruction, MIR_COLOR_HL);
    int preserve_de =
        dst_color != MIR_COLOR_HL_DE &&
        mir_home_color_live_across(instruction, MIR_COLOR_DE);

    if (preserve_hl_de) mir_stream_puts("\tpush de\n\tpush hl\n", out);
    if (preserve_bc_iy) mir_stream_puts("\tpush iy\n\tpush bc\n", out);
    if (preserve_hl) mir_stream_puts("\tpush hl\n", out);
    if (preserve_de) mir_stream_puts("\tpush de\n", out);
    mir_stream_printf(out,
            "\tld l,(ix%+d)\n\tld h,(ix%+d)\n"
            "\tld e,(ix%+d)\n\tld d,(ix%+d)\n",
            offset, offset + 1, offset + 2, offset + 3);
    if (!mir_emit_hl_de_to_wide_home(out, insn->dst))
        return 0;
    if (preserve_de) mir_stream_puts("\tpop de\n", out);
    if (preserve_hl) mir_stream_puts("\tpop hl\n", out);
    if (preserve_bc_iy) mir_stream_puts("\tpop bc\n\tpop iy\n", out);
    if (preserve_hl_de) mir_stream_puts("\tpop hl\n\tpop de\n", out);
    return 1;
}

static int mir_emit_homed_wide_frame_store(MirStream *out,
                                            const struct MirInsn *insn,
                                            int offset)
{
    int instruction = (int)(insn - mir.insns);
    int direct = mir_homed_previous_wide_value_in_hl_de(
        insn, insn->src1);
    int source_offset;
    int preserve_hl_de =
        mir_home_color_live_across(instruction, MIR_COLOR_HL_DE);
    int preserve_bc_iy =
        mir_home_color_live_across(instruction, MIR_COLOR_BC_IY);
    int preserve_hl =
        mir_home_color_live_across(instruction, MIR_COLOR_HL);
    int preserve_de =
        mir_home_color_live_across(instruction, MIR_COLOR_DE);
    int preserve_bc =
        mir_home_color_live_across(instruction, MIR_COLOR_BC);

    if (mir_home_spill_offset(insn->src1, &source_offset) &&
        source_offset == offset)
        return 1;
    if (!direct) {
        if (preserve_hl_de) mir_stream_puts("\tpush de\n\tpush hl\n", out);
        if (preserve_bc_iy) mir_stream_puts("\tpush iy\n\tpush bc\n", out);
        if (preserve_hl) mir_stream_puts("\tpush hl\n", out);
        if (preserve_de) mir_stream_puts("\tpush de\n", out);
        if (preserve_bc) mir_stream_puts("\tpush bc\n", out);
        if (!mir_emit_wide_home_to_hl_de(out, insn->src1))
            return 0;
    }
    mir_stream_printf(out,
            "\tld (ix%+d),l\n\tld (ix%+d),h\n"
            "\tld (ix%+d),e\n\tld (ix%+d),d\n",
            offset, offset + 1, offset + 2, offset + 3);
    if (!direct) {
        if (preserve_bc) mir_stream_puts("\tpop bc\n", out);
        if (preserve_de) mir_stream_puts("\tpop de\n", out);
        if (preserve_hl) mir_stream_puts("\tpop hl\n", out);
        if (preserve_bc_iy) mir_stream_puts("\tpop bc\n\tpop iy\n", out);
        if (preserve_hl_de) mir_stream_puts("\tpop hl\n\tpop de\n", out);
    }
    return 1;
}

static int mir_emit_homed_constant_absolute_load(
    MirStream *out, const struct MirInsn *insn)
{
    char operand[160];
    int instruction = (int)(insn - mir.insns);
    int preserve_hl_de = mir_home_color_live_across(
        instruction, MIR_COLOR_HL_DE);
    int preserve_hl = !preserve_hl_de &&
        mir.allocation_colors[insn->dst] != MIR_COLOR_HL &&
        mir_home_color_live_across(instruction, MIR_COLOR_HL);

    if (!mir_prepare_constant_absolute_operand(
            out, insn->src1, operand, sizeof(operand)))
        return 0;
    if (preserve_hl_de)
        mir_stream_puts("\tpush de\n\tpush hl\n", out);
    if (preserve_hl)
        mir_stream_puts("\tpush hl\n", out);
    if (insn->memory_size == 1) {
        mir_stream_printf(out, "\tld a,(%s)\n\tld l,a\n", operand);
        if (type_is_bool(insn->type)) {
            int end_label = new_label();
            mir_stream_puts("\tld a,l\n\tor a\n\tld hl,0\n", out);
            mir_stream_printf(out, "\tjp z, L%d\n\tinc hl\nL%d:\n",
                    end_label, end_label);
        } else if ((insn->type & TYPE_UNSIGNED) != 0) {
            mir_stream_puts("\tld h,0\n", out);
        } else {
            mir_emit_signed_byte_extend(out);
        }
    } else {
        mir_stream_printf(out, "\tld hl,(%s)\n", operand);
    }
    if (mir.allocation_colors[insn->dst] != MIR_COLOR_HL &&
        !mir_emit_hl_to_home(out, insn->dst))
        return 0;
    if (preserve_hl)
        mir_stream_puts("\tpop hl\n", out);
    if (preserve_hl_de)
        mir_stream_puts("\tpop hl\n\tpop de\n", out);
    return 1;
}

static int mir_emit_homed_constant_absolute_store(
    MirStream *out, const struct MirInsn *insn)
{
    char operand[160];
    const struct MirInsn *source = mir_definition(insn->src2);
    int instruction = (int)(insn - mir.insns);
    int preserve_hl_de = mir_home_color_live_across(
        instruction, MIR_COLOR_HL_DE);
    int preserve_hl = !preserve_hl_de &&
        mir.allocation_colors[insn->src2] != MIR_COLOR_HL &&
        mir_home_color_live_across(instruction, MIR_COLOR_HL);

    if (!mir_prepare_constant_absolute_operand(
            out, insn->src1, operand, sizeof(operand)))
        return 0;
    if (insn->memory_size == 1 && source != NULL &&
        source->opcode == MIR_CONST) {
        if ((source->immediate & 255L) == 0)
            mir_stream_puts("\txor a\n", out);
        else
            mir_stream_printf(out, "\tld a,%ld\n", source->immediate & 255L);
        mir_stream_printf(out, "\tld (%s),a\n", operand);
        return 1;
    }
    if (preserve_hl_de)
        mir_stream_puts("\tpush de\n\tpush hl\n", out);
    if (preserve_hl)
        mir_stream_puts("\tpush hl\n", out);
    if (!mir_emit_home_to_hl(out, insn->src2))
        return 0;
    if (insn->memory_size == 1)
        mir_stream_printf(out, "\tld a,l\n\tld (%s),a\n", operand);
    else
        mir_stream_printf(out, "\tld (%s),hl\n", operand);
    if (preserve_hl)
        mir_stream_puts("\tpop hl\n", out);
    if (preserve_hl_de)
        mir_stream_puts("\tpop hl\n\tpop de\n", out);
    return 1;
}

static int mir_homed_is_single_call_boolean_phi(void)
{
    int calls = 0;
    int branches = 0;
    int phis = 0;
    int instruction;

    for (instruction = 0; instruction < mir.count; ++instruction) {
        if (mir.insns[instruction].opcode == MIR_CALL)
            ++calls;
        else if (mir.insns[instruction].opcode == MIR_BRANCH_FALSE)
            ++branches;
        else if (mir.insns[instruction].opcode == MIR_PHI)
            ++phis;
    }
    return calls == 1 && branches == 2 && phis != 0;
}

static int mir_homed_is_large_call_phi_cfg(void)
{
    int has_call = 0;
    int has_phi = 0;
    int instruction;

    for (instruction = 0; instruction < mir.count; ++instruction) {
        has_call |= mir.insns[instruction].opcode == MIR_CALL;
        has_phi |= mir.insns[instruction].opcode == MIR_PHI;
    }
    return has_call && has_phi && mir_cfg_block_count() >= 16;
}


/* Share address formation and one word fetch for adjacent unsigned byte
 * fields passed to the same ordinary two-argument call. */
struct MirPairedByteCall {
    int base;
    int member_values[2];
    int load_values[2];
    int argument_values[2];
    int offsets[2];
};

static int mir_homed_paired_byte_call(
    int call_index, struct MirPairedByteCall *out)
{
    const struct MirInsn *arguments[2] = { NULL, NULL };
    const struct MirInsn *call;
    const struct Sym *callee;
    int scan;
    int argument_count = 0;
    int index;

    if (!mir_regional_home_plan_is_active() ||
        call_index < 0 || call_index >= mir.count ||
        mir.insns[call_index].opcode != MIR_CALL)
        return 0;
    call = &mir.insns[call_index];
    callee = find_global(call->name);
    if (callee == NULL || !callee->is_defined ||
        callee->needs_extrn || type_size(call->type) > 2)
        return 0;
    for (scan = 0; scan < call_index; ++scan) {
        const struct MirInsn *argument = &mir.insns[scan];
        int argument_index;

        if (argument->opcode != MIR_ARG ||
            argument->secondary_offset != call->secondary_offset)
            continue;
        argument_index = (int)argument->immediate;
        if (argument_index < 0 || argument_index >= 2 ||
            arguments[argument_index] != NULL)
            return 0;
        arguments[argument_index] = argument;
        ++argument_count;
    }
    if (argument_count != 2)
        return 0;
    memset(out, 0, sizeof(*out));
    out->base = -1;
    for (index = 0; index < 2; ++index) {
        const struct MirInsn *unary =
            mir_definition(arguments[index]->src1);
        const struct MirInsn *load;
        const struct MirInsn *member;

        if (unary == NULL || unary->opcode != MIR_UNARY ||
            unary->immediate != 0 ||
            mir_value_use_count(unary->dst) != 2)
            return 0;
        load = mir_definition(unary->src1);
        if (load == NULL || load->opcode != MIR_LOAD_INDIRECT ||
            load->memory_size != 1 || load->bit_width != 0 ||
            load->memory_flags != 0 ||
            mir_value_use_count(load->dst) != 1 ||
            (!type_is_bool(load->type) &&
             (load->type & TYPE_UNSIGNED) == 0))
            return 0;
        member = mir_definition(load->src1);
        if (member == NULL || member->opcode != MIR_MEMBER_ADDRESS ||
            mir_value_use_count(member->dst) != 1)
            return 0;
        if (out->base < 0)
            out->base = member->src1;
        else if (out->base != member->src1)
            return 0;
        out->member_values[index] = member->dst;
        out->load_values[index] = load->dst;
        out->argument_values[index] = unary->dst;
        out->offsets[index] = (int)member->immediate;
    }
    if (out->offsets[0] + 1 != out->offsets[1] &&
        out->offsets[1] + 1 != out->offsets[0])
        return 0;
    return mir_value_use_count(out->base) == 2;
}

int mir_homed_call_uses_guardable_stack_path(int instruction)
{
    const char *rtl_name;
    struct MirPairedByteCall paired_byte_call;
    int a, b, c;

    return instruction >= 0 && instruction < mir.count &&
           mir.insns[instruction].opcode == MIR_CALL &&
           !mir_homed_paired_byte_call(
               instruction, &paired_byte_call) &&
           !mir_call_is_memset_fastcall(instruction, &a, &b, &c) &&
           !mir_call_is_strlen_fastcall(instruction, &a) &&
           !mir_call_is_heap_fastcall(instruction, &rtl_name, &a) &&
           !mir_call_is_strchr_fastcall(instruction, &a, &b) &&
           !mir_call_is_strrchr_fastcall(instruction, &a, &b) &&
           !mir_call_is_memchr_fastcall(instruction, &a, &b, &c) &&
           !mir_call_is_memcmp_fastcall(instruction, &a, &b, &c) &&
           !mir_call_is_strncmp_fastcall(instruction, &a, &b, &c) &&
           !mir_call_is_memcpy_fastcall(instruction, &a, &b, &c) &&
           !mir_call_is_de_hl_fastcall(
               instruction, &rtl_name, &a, &b) &&
           !mir_call_is_bdos_family_fastcall(
               instruction, &rtl_name, &a, &b);
}

static int mir_homed_paired_byte_value(int value)
{
    int call_index;

    for (call_index = 0; call_index < mir.count; ++call_index) {
        struct MirPairedByteCall pair;
        int index;

        if (!mir_homed_paired_byte_call(call_index, &pair))
            continue;
        for (index = 0; index < 2; ++index)
            if (pair.member_values[index] == value ||
                pair.load_values[index] == value ||
                pair.argument_values[index] == value)
                return 1;
    }
    return 0;
}

static int mir_emit_homed_paired_byte_call(
    MirStream *out, int call_index, const char *assembly_name,
    const struct Sym *callee)
{
    struct MirPairedByteCall pair;
    int lower_index;
    int upper_index;
    int argument;

    if (!mir_homed_paired_byte_call(call_index, &pair))
        return 0;
    lower_index = pair.offsets[0] < pair.offsets[1] ? 0 : 1;
    upper_index = 1 - lower_index;
    if (!mir_emit_home_to_hl(out, pair.base))
        return 0;
    mir_stream_puts(";@dcc.mir paired-byte-call\n", out);
    if (pair.offsets[lower_index] != 0)
        mir_stream_printf(out, "\tld de,%d\n\tadd hl,de\n",
                pair.offsets[lower_index]);
    mir_stream_puts("\tld e,(hl)\n\tinc hl\n\tld d,(hl)\n\tld h,0\n", out);
    for (argument = 1; argument >= 0; --argument) {
        if (argument == lower_index)
            mir_stream_puts("\tld l,e\n", out);
        else if (argument == upper_index)
            mir_stream_puts("\tld l,d\n", out);
        else
            return 0;
        mir_stream_puts("\tpush hl\n", out);
    }
    if (callee->needs_extrn &&
        mir_extrn_should_emit_name(assembly_name))
        mir_stream_printf(out, "\textrn %s\n", assembly_name);
    mir_stream_printf(out, "\tcall %s\n\tpop bc\n\tpop bc\n", assembly_name);
    if (type_ptr_depth(mir.insns[call_index].type) > 0 ||
        (mir.insns[call_index].type & 15) != TYPE_VOID)
        return mir_emit_hl_to_home(
            out, mir.insns[call_index].dst);
    return 1;
}

int mir_try_emit_homed_scalar_cfg(MirStream *out)
{
    int *labels;
    int uses_iy;
    int frameless;
    int return_count = 0;
    int last_insn_is_return;
    int shared_epilogue_label = -1;
    int deferred_wide_left = -1;
    int deferred_wide_rhs = -1;
    int deferred_wide_store = -1;
    int i;
    int value;
    int accepted = 0;
    /* Ordinary homed selection retains the original zero-spill wide policy.
     * The final boolean-cost hybrid retry may use one reusable wide slot. */
    int has_wide = 0;
    int wide_return = mir_homed_wide_type_supported(mir.return_type);
    int *wide_saved_colors = NULL;
    int *wide_saved_spills = NULL;
    int wide_saved_spill_count = 0;

    mir_homed_cfg_frameless = 0;
    mir_homed_cfg_used_unary_not_branch = 0;
    if (!mir_homed_dimensions_valid())
        return mir_homed_reject("dimensions");
    if (!mir_homed_value_operands_valid())
        return mir_homed_reject("value-operand");
    if (!mir_homed_branch_targets_valid())
        return mir_homed_reject("branch-target");
    if (!mir_homed_ssa_valid())
        return mir_homed_reject("ssa");
    if (!mir_homed_home_assignments_valid())
        return mir_homed_reject("home");
    if (!mir_homed_noncall_types_valid())
        return mir_homed_reject("value-type");
    if (!mir_homed_calls_valid())
        return mir_homed_reject("call");
    /* Phase 1 (mir-migration-plan-to-100pct.md), Item 8: a corpus-wide
     * zero-spill-fallback survey found "return-type" (base type != int)
     * is by far the single largest homed-scalar-cfg rejection cause
     * (997 of 1861 zero-spill functions surveyed). void is the safest
     * subset to add first: no calling-convention width change, no new
     * return-value register to track, and MIR_CALL's own void handling
     * below (skip storing a result to home when the callee's type is
     * void) already establishes the pattern MIR_RETURN reuses. */
    if (type_ptr_depth(mir.return_type) == 0 &&
        (mir.return_type & 15) != TYPE_VOID &&
        (mir.return_type & 15) != TYPE_INT &&
        !wide_return) {
        if (getenv("DCC_MIR_HOMED_REPORT") != NULL)
            fprintf(stderr,
                    "; MIR homed-return-type function=%s type=%d size=%d\n",
                    mir.name, mir.return_type, type_size(mir.return_type));
        return mir_homed_reject("return-type");
    }
    if (mir_hybrid_homed_selection &&
        !mir_regional_home_plan_is_active() &&
        mir_homed_byte_indirect_count() == 0 &&
        !(mir_homed_has_wide_values() &&
          mir_cfg_block_count() <= 3 &&
          mir.allocation_spill_count == 0) &&
        !(mir_homed_is_large_call_phi_cfg() &&
          mir_cfg_block_count() <= 92 &&
          mir.allocation_spill_count <= 7))
        return mir_homed_reject("hybrid-shape");
    if (!mir_hybrid_homed_selection &&
        mir_homed_byte_indirect_count() > 0 &&
        (mir_cfg_block_count() > 1 || mir.count <= 20))
        return mir_homed_reject("byte-indirect-cost");
    if (!mir_regional_home_plan_is_active() &&
        mir.allocation_spill_count >
            (mir_hybrid_homed_selection ? 7 : 4))
        return mir_homed_reject("spill");
    for (value = 0; value < mir.next_value; ++value)
        if (mir_home_spill_offset(value, NULL)) {
            const struct MirInsn *definition = mir_definition(value);
            if (definition == NULL ||
                (type_size(definition->type) != 1 &&
                 type_size(definition->type) != 2 &&
                 (!mir_hybrid_homed_selection ||
                  !mir_homed_wide_type_supported(definition->type))))
                return mir_homed_reject("spill-type");
        }
    /* Address-taken locals and the bounded scalar spill slot share the
     * IX-relative frame. Keep both within the selector's signed-byte
     * addressing range. */
    if (mir_effective_local_bytes() +
            mir_home_spill_bytes() > 120)
        return mir_homed_reject("frame-size");
    for (i = 0; i < mir.count; ++i) {
        const struct MirInsn *insn = &mir.insns[i];
        if (insn->dst >= 0 && type_size(insn->type) > 2) {
            if (((insn->opcode == MIR_CONST ||
                  insn->opcode == MIR_FLOAT_CONST ||
                  insn->opcode == MIR_PARAM ||
                  insn->opcode == MIR_BINARY ||
                  insn->opcode == MIR_LOAD ||
                  insn->opcode == MIR_CALL ||
                  (insn->opcode == MIR_PHI &&
                   mir_regional_home_plan_is_active())) &&
                 mir_homed_wide_type_supported(insn->type)) ||
                (insn->opcode == MIR_LOAD_INDIRECT &&
                 mir_homed_wide_type_supported(insn->type)) ||
                (insn->opcode == MIR_UNARY &&
                 ((type_is_long(insn->type) &&
                   type_size(insn->type) == 4) ||
                  mir_float_identity_unary(insn) ||
                  mir_homed_float_cast_supported(insn))))
                has_wide = 1;
            else {
                if (getenv("DCC_MIR_HOMED_REPORT") != NULL)
                    fprintf(stderr,
                            "; MIR homed-wide-value function=%s opcode=%s "
                            "type=%d\n",
                            mir.name, mir_opcode_name(insn->opcode),
                            insn->type);
                return mir_homed_reject("wide-value");
            }
        }
        if (insn->opcode == MIR_BINARY &&
            type_size(insn->secondary_offset) > 2) {
            if (!mir_homed_wide_binary_supported(insn)) {
                if (getenv("DCC_MIR_HOMED_REPORT") != NULL)
                    fprintf(stderr,
                            "; MIR homed-wide-binary function=%s op=%ld "
                            "type=%d operand-type=%d blocks=%d\n",
                            mir.name, insn->immediate, insn->type,
                            insn->secondary_offset, mir_cfg_block_count());
                return mir_homed_reject("wide-binary");
            }
            has_wide = 1;
        }
        if (!mir_hybrid_homed_selection &&
            insn->opcode == MIR_PHI &&
            (mir_home_spill_offset(insn->dst, NULL) ||
             mir_home_spill_offset(insn->src1, NULL) ||
             mir_home_spill_offset(insn->src2, NULL)))
            return mir_homed_reject("spill-phi");
        if (insn->dst >= 0 && mir.allocation_colors[insn->dst] < 0 &&
            !mir_home_spill_offset(insn->dst, NULL) &&
            !(mir_regional_home_plan_is_active() &&
              mir.regional_segment_heads[insn->dst] >= 0) &&
            mir_regional_rematerialization_kind(insn->dst) ==
                MIR_REGIONAL_REMAT_NONE &&
            !mir_is_lazy_parameter(insn->dst) &&
            (!mir_hybrid_homed_selection ||
             !mir_homed_value_is_rematerializable(insn->dst))) {
            if (getenv("DCC_MIR_HOMED_REPORT") != NULL)
                fprintf(stderr,
                        "; MIR homed-uncolored function=%s instruction=%d "
                        "value=%d opcode=%s type=%d\n",
                        mir.name, i, insn->dst,
                        mir_opcode_name(insn->opcode), insn->type);
            return mir_homed_reject("uncolored-value");
        }
        switch (insn->opcode) {
        case MIR_NOP: case MIR_LABEL: case MIR_CONST:
        case MIR_FLOAT_CONST:
        case MIR_PHI: case MIR_JUMP: case MIR_BRANCH_FALSE:
            break;
        case MIR_PARAM:
            if (mir_value_has_use(insn->dst) ||
                !mir_regional_home_plan_is_active()) {
                int parameter_size;

                if (insn->object < 0 ||
                    insn->object >= mir.object_count ||
                    mir.objects[insn->object].storage != SC_PARAM)
                    return mir_homed_reject("parameter-object");
                parameter_size =
                    type_size(mir.objects[insn->object].type);
                if (parameter_size != 1 &&
                    parameter_size != 2 &&
                    parameter_size != 4)
                    return mir_homed_reject("parameter-type");
            }
            break;
        case MIR_STORE:
            if (!mir_object_is_fully_promoted(insn->object) ||
                mir_regional_store_uses_object_home(insn)) {
                int memory_type, memory_storage, memory_offset;
                const struct MirInsn *source = mir_definition(insn->src1);

                if (source == NULL ||
                    !mir_scalar_memory_location(insn, &memory_type,
                                                &memory_storage,
                                                &memory_offset))
                    return mir_homed_reject("store-location");
                if (memory_storage != SC_LOCAL &&
                    memory_storage != SC_PARAM &&
                    memory_storage != SC_GLOBAL &&
                    memory_storage != SC_EXTERN)
                    return mir_homed_reject("store-storage");
                if (memory_storage == SC_PARAM &&
                    !mir_regional_store_uses_object_home(insn))
                    return mir_homed_reject("parameter-store");
                if (type_is_struct_object(memory_type) ||
                    (!((type_size(memory_type) == 1 ||
                        type_size(memory_type) == 2) &&
                       (type_size(source->type) == 1 ||
                        type_size(source->type) == 2)) &&
                     !(mir_homed_wide_type_supported(memory_type) &&
                       mir_homed_wide_type_supported(source->type) &&
                       type_is_float(memory_type) ==
                           type_is_float(source->type) &&
                       (mir_hybrid_homed_selection ||
                        memory_storage == SC_GLOBAL ||
                        memory_storage == SC_EXTERN)))) {
                    if (getenv("DCC_MIR_HOMED_REPORT") != NULL)
                        fprintf(stderr,
                                "; MIR homed-store-width function=%s "
                                "instruction=%d memory-type=%d source-type=%d "
                                "storage=%d object=%d name=%s\n",
                                mir.name, i, memory_type, source->type,
                                memory_storage, insn->object, insn->name);
                    return mir_homed_reject("store-width");
                }
                if ((memory_storage == SC_LOCAL ||
                     memory_storage == SC_PARAM) &&
                    (memory_offset < -128 ||
                     memory_offset + type_size(memory_type) - 1 > 127))
                    return mir_homed_reject("store-offset");
            }
            break;
        case MIR_ADDRESS:
            if (mir_value_only_used_by_absolute_access(
                    insn->dst,
                    mir_homed_constant_absolute_access_supported, 0))
                break;
            {
                /* Item 16 (mir-migration-plan-to-100pct.md): address-of a
                 * scalar object, mirroring mir_scalar_memory_location's
                 * existing storage dispatch (same as the spilled-scalar-cfg
                 * selector's own MIR_ADDRESS case). VLA objects are
                 * excluded here - their address is itself loaded from a
                 * memory slot (ix-relative pointer read), a different
                 * shape not yet worth widening this selector for. */
                int memory_type, memory_storage, memory_offset;
                if (!mir_scalar_memory_location(insn, &memory_type,
                                                &memory_storage,
                                                &memory_offset))
                    return mir_homed_reject("address-location");
                if (memory_storage != SC_LOCAL && memory_storage != SC_PARAM &&
                    memory_storage != SC_GLOBAL &&
                    memory_storage != SC_EXTERN && memory_storage != SC_FUNC)
                    return mir_homed_reject("address-storage");
                if (mir_declared_is_vla_object(insn->name))
                    return mir_homed_reject("vla-address");
            }
            break;
        case MIR_STRING_ADDRESS:
            /* Item 21 (mir-migration-plan-to-100pct.md): the address of a
             * string literal is always a plain 2-byte pointer immediate
             * (assembler label `S<n>`) - no memory-storage dispatch or
             * width concern at all, unlike MIR_ADDRESS above, so there is
             * nothing further to validate here; emission reuses Item 16's
             * mir_emit_label_address_to_home exactly like MIR_ADDRESS's
             * global/extern/func case. */
            break;
        case MIR_MEMBER_ADDRESS:
            /* Item 22 (mir-migration-plan-to-100pct.md): a struct/union
             * member's address is always src1 (an already-homed pointer
             * value, not a memory location) plus a compile-time-constant
             * byte offset (insn->immediate) - the single biggest opcode
             * gap found by a fresh disposable-survey re-run after Item 21
             * (261 hits across the corpus). Unlike MIR_ADDRESS, there is
             * no memory-storage dispatch at all here: src1's color was
             * already validated when its own defining instruction was
             * visited (every value assigned a color earlier in the
             * function has already passed the generic dst-color check at
             * the top of this loop), so nothing further needs validating
             * before accepting. Emission is mir_emit_pointer_address_to_
             * home (a new, general "base value + constant offset" helper
             * shared with MIR_INDEX_ADDRESS's constant-index case below). */
            break;
        case MIR_INDEX_ADDRESS:
            /* Constant indexes fold into the member-style address helper.
             * Dynamic indexes are accepted only when the fixed stride clears
             * the shared bounded constant-multiply policy; runtime VLA
             * strides remain on the spilled path. */
            {
                const struct MirInsn *index_definition =
                    mir_definition(insn->src2);
                if (insn->base_name[0] != 0)
                    return mir_homed_reject("runtime-stride");
                if ((index_definition == NULL ||
                     index_definition->opcode != MIR_CONST) &&
                    !mir_mul_const_fast_path_eligible(
                        (unsigned long)insn->immediate & 0xffffUL,
                        insn->dst))
                    return mir_homed_reject("dynamic-index");
            }
            break;
        case MIR_LOAD_INDIRECT:
            /* Dereference an arbitrary homed pointer. Word, bitfield, and
             * wide loads share the spilled emitter's width rules. */
            if (!mir_homed_constant_absolute_access_supported(insn) &&
                (type_is_struct_object(insn->type) ||
                (insn->bit_width > 0 && insn->memory_size != 2) ||
                !((type_size(insn->type) == 1 &&
                   insn->memory_size == 1) ||
                  (type_size(insn->type) == 2 &&
                   (insn->memory_size == 0 || insn->memory_size == 2)) ||
                  (mir_homed_wide_type_supported(insn->type) &&
                   insn->memory_size == 4))))
                return mir_homed_reject("indirect-load-type");
            break;
        case MIR_STORE_INDIRECT:
            /* Write through an arbitrary homed pointer. Word, bitfield, and
             * wide stores mirror the spilled backend's width rules. */
            if (!mir_homed_constant_absolute_access_supported(insn) &&
                ((insn->bit_width > 0 && insn->memory_size != 2) ||
                !((insn->memory_size == 0 || insn->memory_size == 1 ||
                   insn->memory_size == 2) ||
                  (insn->memory_size == 4 &&
                   mir_definition(insn->src2) != NULL &&
                   mir_homed_wide_type_supported(
                       mir_definition(insn->src2)->type)))))
                return mir_homed_reject("indirect-store-type");
            break;
        case MIR_COPY_AGGREGATE:
            /* Item 24 (mir-migration-plan-to-100pct.md): struct/union
             * assignment by value between two already-homed pointer
             * values (dst/src addresses), mirroring the byte-copy loop
             * mir_try_emit_spilled_scalar_cfg already uses (ld a,(bc)/
             * ld (hl),a, walking both pointers in lockstep via bc/hl).
             * Same size cap as that selector's own case (1..1024 bytes)
             * to bound the emitted instruction stream; zero-size or
             * negative-size aggregates are not valid C and are rejected
             * defensively. */
            if (insn->memory_size <= 0 || insn->memory_size > 1024)
                return mir_homed_reject("aggregate-copy-size");
            break;
        case MIR_LOAD:
            {
                /* Item 9 (mir-migration-plan-to-100pct.md): the "opcode-load"
                 * fallback bucket found by Item 8's groundwork survey is
                 * mostly reads of globals or non-promoted (address-taken,
                 * aliased, or too-large-to-register-fully) locals/params.
                 * Only the narrowest, unambiguous slice is accepted here:
                 * a plain 2-byte scalar whose storage type is exactly the
                 * loaded value's type (no implicit sign/zero-extension or
                 * bool normalization needed), read from a local, parameter,
                 * or global/extern/func-linkage location. 1-byte (char) and
                 * mismatched-width loads are deliberately deferred - they
                 * need the same sign/zero-extend and bool-normalization
                 * logic mir_try_emit_spilled_scalar_cfg's MIR_LOAD case
                 * carries, which is real but separate scope creep from this
                 * narrow first step. */
                int memory_type, memory_storage, memory_offset;
                if (!mir_scalar_memory_location(insn, &memory_type,
                                                &memory_storage,
                                                &memory_offset))
                    return mir_homed_reject("load-location");
                if (memory_storage != SC_LOCAL && memory_storage != SC_PARAM &&
                    memory_storage != SC_GLOBAL &&
                    memory_storage != SC_EXTERN && memory_storage != SC_FUNC)
                    return mir_homed_reject("load-storage");
                if (type_is_struct_object(memory_type) ||
                    type_is_struct_object(insn->type))
                    return mir_homed_reject("aggregate-load");
                if (!((type_size(memory_type) == 1 ||
                       type_size(memory_type) == 2) &&
                      type_size(insn->type) == type_size(memory_type)) &&
                    !(mir_homed_wide_type_supported(memory_type) &&
                      mir_homed_wide_type_supported(insn->type) &&
                      type_is_float(memory_type) ==
                          type_is_float(insn->type) &&
                      (mir_hybrid_homed_selection ||
                       memory_storage == SC_GLOBAL ||
                       memory_storage == SC_EXTERN)))
                    return mir_homed_reject("load-width");
                if (!mir_hybrid_homed_selection &&
                    mir_general_comparison_count() > 1 &&
                    (mir_has_phi_instruction() ||
                     mir_cfg_block_count() > 18))
                    return mir_homed_reject("load-comparison-cfg");
            }
            break;
        case MIR_UNARY:
            {
                const struct MirInsn *source = mir_definition(insn->src1);
                int source_type = source != NULL ? source->type : 0;
                int source_wide = type_size(source_type) == 4;
                int target_wide = type_size(insn->type) == 4;
                int unsupported_float =
                    (type_is_float(source_type) ||
                     type_is_float(insn->type)) &&
                    (mir_cfg_block_count() != 1 ||
                     (!mir_float_identity_unary(insn) &&
                      !mir_homed_float_cast_supported(insn)));
                int unsupported_operation =
                    insn->immediate != 0 &&
                    !mir_float_identity_unary(insn) &&
                    !(source_wide && target_wide &&
                      (insn->immediate == '+' ||
                       insn->immediate == '-' ||
                       insn->immediate == '~')) &&
                    !(source_wide && !target_wide &&
                      insn->immediate == '!');
                if ((source_wide || target_wide) &&
                    ((!mir_hybrid_homed_selection &&
                      mir_cfg_block_count() != 1) ||
                     unsupported_float || unsupported_operation)) {
                    if (getenv("DCC_MIR_HOMED_REPORT") != NULL)
                        fprintf(stderr,
                                "; MIR homed-wide-unary function=%s op=%ld "
                                "source-type=%d target-type=%d blocks=%d\n",
                                mir.name, insn->immediate, source_type,
                                insn->type, mir_cfg_block_count());
                    return mir_homed_reject("wide-unary");
                }
                if (source_wide || target_wide)
                    has_wide = 1;
            }
            if (insn->immediate != 0 && insn->immediate != '+' &&
                insn->immediate != '-' && insn->immediate != '~' &&
                insn->immediate != '!')
                return mir_homed_reject("unary-op");
            break;
        case MIR_BINARY:
            {
                int operation;
                long count;
            /* Wide operations were fully validated by
             * mir_homed_wide_binary_supported() in the value pass above.
             * The remaining whitelist and constant-strength checks describe
             * only the narrow emitter. */
            if (type_size(insn->secondary_offset) > 2)
                break;
            if (insn->immediate != '+' && insn->immediate != '-' &&
                insn->immediate != '&' && insn->immediate != '|' &&
                insn->immediate != '^' && insn->immediate != TOK_EQ &&
                insn->immediate != TOK_NE && insn->immediate != '<' &&
                insn->immediate != '>' && insn->immediate != TOK_LE &&
                insn->immediate != TOK_GE &&
                !(type_size(insn->secondary_offset) <= 2 &&
                  ((insn->immediate == '*' &&
                    (mir_definition(insn->src1) == NULL ||
                     mir_definition(insn->src1)->opcode != MIR_CONST)) ||
                   insn->immediate == '/' || insn->immediate == '%')) &&
                !mir_homed_constant_binary(insn, &operation, &count)) {
                if (getenv("DCC_MIR_HOMED_REPORT") != NULL)
                {
                    const struct MirInsn *right =
                        mir_definition(insn->src2);
                    fprintf(stderr,
                            "; MIR homed-binary-op function=%s op=%ld "
                            "type=%d operand-type=%d right-op=%s "
                            "right-imm=%ld\n",
                            mir.name, insn->immediate, insn->type,
                            insn->secondary_offset,
                            right != NULL ? mir_opcode_name(right->opcode)
                                          : "none",
                            right != NULL ? right->immediate : 0);
                }
                return mir_homed_reject("binary-op");
            }
            }
            break;
        case MIR_RETURN:
            ++return_count;
            break;
        case MIR_ARG:
            if (type_is_struct_object(insn->type) ||
                (type_size(insn->type) > 2 &&
                 !mir_homed_wide_type_supported(insn->type)))
                return mir_homed_reject("argument-type");
            break;
        case MIR_CALL:
            {
                struct Sym *callee = find_global(insn->name);
                int is_indirect = strcmp(insn->name, "<indirect>") == 0;
                /* The emission pass explicitly saves/restores IY (and BC)
                 * around this call whenever mir_home_color_live_across
                 * says a homed value is live across it, so this no longer
                 * depends on every possible callee honoring an IY
                 * callee-saved contract. Only an indirect call, whose
                 * target and argument shape cannot be validated here,
                 * remains excluded. */
                if (is_indirect || callee == NULL)
                    return mir_homed_reject("call-target");
                if ((insn->memory_flags & MIR_CALL_FLAG_FORMAT_RUNTIME) != 0 &&
                    !mir_regional_home_plan_is_active())
                    return mir_homed_reject("format-runtime");
            }
            break;
        default:
            if (getenv("DCC_MIR_HOMED_REPORT") != NULL)
                fprintf(stderr,
                        "; MIR homed-opcode function=%s instruction=%d "
                        "opcode=%s\n",
                        mir.name, i,
                        mir_opcode_name(insn->opcode));
            return mir_homed_reject("opcode");
        }
    }
    /* A void function may legitimately fall off the end with no explicit
     * "return;" at all - mir_try_emit_spilled_scalar_cfg's own preflight
     * (the "implicit-return" reject reason) already treats this as valid
     * only for TYPE_VOID; mirror that here instead of requiring at least
     * one MIR_RETURN unconditionally. */
    if (return_count == 0 && (mir.return_type & 15) != TYPE_VOID)
        return mir_homed_reject("missing-return");
    /* A one-call short-circuit boolean that merges through a phi measured
     * slower after peephole optimization even though MIR removed six
     * instructions. Keep this distinct call/branch/merge class on the
     * established backend; call-heavier boolean phis have separate measured
     * wins and are intentionally unaffected. */
    if (mir_homed_is_single_call_boolean_phi())
        return mir_homed_reject("single-call-boolean-phi");
    /* Large call/phi CFGs exposed by the corrected block-boundary scan saved
     * instructions before peephole optimization but increased shipping code
     * size and cycles. Keep that high-interaction class on the established
     * backend; smaller call/phi CFGs retain their existing measured wins. */
    if (!mir_hybrid_homed_selection &&
        mir_homed_is_large_call_phi_cfg())
        return mir_homed_reject("large-call-phi-cfg");
    /* Item 20d: a wide long return with no wide value at all (e.g. an
     * implicit-int-promoted narrow expression) still needs the probe, so
     * gate on wide_return too, not just has_wide. */
    if ((has_wide || wide_return) &&
        !mir_regional_home_plan_is_active()) {
        unsigned char *rematerializable = NULL;
        int wide_colors_ok;

        wide_saved_colors = (int *)malloc(
            (size_t)mir.next_value * sizeof(*wide_saved_colors));
        wide_saved_spills = (int *)malloc(
            (size_t)mir.next_value * sizeof(*wide_saved_spills));
        if (wide_saved_colors == NULL || wide_saved_spills == NULL)
            fatal("out of memory saving homed wide allocation");
        memcpy(wide_saved_colors, mir.allocation_colors,
               (size_t)mir.next_value * sizeof(*wide_saved_colors));
        memcpy(wide_saved_spills, mir.allocation_spills,
               (size_t)mir.next_value * sizeof(*wide_saved_spills));
        wide_saved_spill_count = mir.allocation_spill_count;
        if (mir_rematerialized_home_allocation_is_active()) {
            rematerializable = (unsigned char *)calloc(
                (size_t)mir.next_value, 1);
            if (rematerializable == NULL)
                fatal("out of memory planning rematerializable MIR homes");
            for (value = 0; value < mir.next_value; ++value)
                rematerializable[value] =
                    (unsigned char)mir_homed_value_is_rematerializable(value);
        }
        wide_colors_ok =
            mir_probe_wide_colors_for_homed(
                rematerializable, mir_hybrid_homed_selection);
        free(rematerializable);
        if (!wide_colors_ok) {
            free(wide_saved_colors);
            free(wide_saved_spills);
            return mir_homed_reject("wide-color");
        }
    }
    for (i = 0; i < mir.count; ++i)
        if (mir.insns[i].dst >= 0 &&
            mir_homed_value_is_rematerializable(mir.insns[i].dst))
            mir.allocation_colors[mir.insns[i].dst] = -1;

    labels = (int *)malloc((size_t)mir.next_label * sizeof(*labels));
    if (labels == NULL)
        fatal("out of memory selecting homed MIR CFG labels");
    for (i = 0; i < mir.next_label; ++i)
        labels[i] = new_label();

    mir_regional_begin_emission();
    mir_homed_parameter_partition_scope(1);
    uses_iy = mir_home_uses_iy();
    frameless = !uses_iy && mir_effective_local_bytes() == 0 &&
                mir.allocation_spill_count == 0 &&
                !mir_homed_requires_ix_frame();
    /* mir-text-size Item T14: mirror dcc_mir_spilled_cfg.c's shared-
     * epilogue optimization - a function with more than one MIR_RETURN
     * only needs the real epilogue text once; every other return can
     * `jp` to it instead of duplicating ix/iy restore + ret. */
    last_insn_is_return =
        mir.count > 0 && mir.insns[mir.count - 1].opcode == MIR_RETURN;
    mir.debug_param_shift = uses_iy ? 2 : 0;
    if (frameless) {
        if (opt_stack_check)
            mir_emit_runtime_call(out, "__stchk");
    } else {
        mir_emit_home_prologue(out, uses_iy);
    }

    for (i = 0; i < mir.count; ++i) {
        const struct MirInsn *insn = &mir.insns[i];
        const struct MirObject *object;
        int target;
        int true_label;
        int preserve_hl;

        mir_emit_debug_events(out, i);
        mir_emit_instruction_index = i;
        if (!mir_regional_before_instruction(out, i))
            goto done;
        switch (insn->opcode) {
        case MIR_NOP: case MIR_PHI:
            break;
        case MIR_STORE:
            if (deferred_wide_store == insn->src1) {
                deferred_wide_store = -1;
                break;
            }
            if (!mir_object_is_fully_promoted(insn->object) ||
                mir_regional_store_uses_object_home(insn)) {
                int memory_type, memory_storage, memory_offset;
                int instruction = (int)(insn - mir.insns);
                int preserve_hl_de;

                if (!mir_scalar_memory_location(insn, &memory_type,
                                                &memory_storage,
                                                &memory_offset))
                    goto done;
                if (type_size(memory_type) == 4) {
                    if (memory_storage == SC_LOCAL ||
                        memory_storage == SC_PARAM) {
                        memory_offset = mir_homed_frame_offset(
                            memory_storage, memory_offset, uses_iy);
                        if (!mir_emit_homed_wide_frame_store(
                                out, insn, memory_offset))
                            goto done;
                    } else {
                        struct Sym *global = find_global(insn->name);
                        const char *assembly_name = asm_name_for(
                            global != NULL ? sym_asm_name(global)
                                           : mir_declared_link_name(insn->name));
                        if ((memory_storage == SC_EXTERN ||
                             (global != NULL && global->needs_extrn)) &&
                            mir_extrn_should_emit(global))
                            mir_stream_printf(out, "\textrn %s\n", assembly_name);
                        if (!mir_emit_homed_wide_named_store(
                                out, insn, assembly_name))
                            goto done;
                    }
                    break;
                }
                memory_offset = mir_homed_frame_offset(
                    memory_storage, memory_offset, uses_iy);
                if ((memory_storage == SC_LOCAL ||
                     memory_storage == SC_PARAM)) {
                    int source_offset;

                    if (mir_home_spill_offset(
                            insn->src1, &source_offset) &&
                        source_offset == memory_offset)
                        break;
                }
                preserve_hl_de = mir_home_color_live_across(
                    instruction, MIR_COLOR_HL_DE);
                preserve_hl = !preserve_hl_de &&
                    mir.allocation_colors[insn->src1] != MIR_COLOR_HL &&
                    mir_home_color_live_across(instruction, MIR_COLOR_HL);
                if (preserve_hl_de)
                    mir_stream_puts("\tpush de\n\tpush hl\n", out);
                if (preserve_hl)
                    mir_stream_puts("\tpush hl\n", out);
                if (!mir_emit_home_to_hl(out, insn->src1))
                    goto done;
                if (memory_storage == SC_LOCAL ||
                    memory_storage == SC_PARAM) {
                    mir_stream_printf(out, "\tld (ix%+d),l\n", memory_offset);
                    if (type_size(memory_type) == 2)
                        mir_stream_printf(out, "\tld (ix%+d),h\n",
                                memory_offset + 1);
                } else {
                    struct Sym *global = find_global(insn->name);
                    const char *assembly_name = asm_name_for(
                        global != NULL ? sym_asm_name(global)
                                       : mir_declared_link_name(insn->name));
                    if ((memory_storage == SC_EXTERN ||
                         (global != NULL && global->needs_extrn)) &&
                        mir_extrn_should_emit(global))
                        mir_stream_printf(out, "\textrn %s\n", assembly_name);
                    if (type_size(memory_type) == 1)
                        mir_stream_printf(out, "\tld a,l\n\tld (%s),a\n",
                                assembly_name);
                    else
                        mir_stream_printf(out, "\tld (%s),hl\n", assembly_name);
                }
                if (preserve_hl)
                    mir_stream_puts("\tpop hl\n", out);
                if (preserve_hl_de)
                    mir_stream_puts("\tpop hl\n\tpop de\n", out);
            }
            break;
        case MIR_LOAD:
            if (mir_bool_branch_load_supported(i) ||
                mir_homed_immediate_compare_component(insn->dst))
                break;
            {
                int memory_type, memory_storage, memory_offset;
                int instruction = (int)(insn - mir.insns);
                int preserve_hl_de;
                int pair_consumer =
                    mir_homed_deferred_wide_load_pair_consumer(i);

                if (pair_consumer >= 0) {
                    if (!mir_emit_homed_named_wide_load_to_hl_de(
                            out, insn))
                        goto done;
                    mir_stream_puts("\tpush de\n\tpush hl\n", out);
                    deferred_wide_left = insn->dst;
                    break;
                }
                if (deferred_wide_left >= 0 &&
                    i + 1 < mir.count &&
                    mir.insns[i + 1].opcode == MIR_BINARY &&
                    mir.insns[i + 1].src1 ==
                        deferred_wide_left &&
                    mir.insns[i + 1].src2 == insn->dst) {
                    if (!mir_emit_homed_named_wide_load_to_hl_de(
                            out, insn))
                        goto done;
                    deferred_wide_rhs = insn->dst;
                    break;
                }
                if (!mir_scalar_memory_location(insn, &memory_type,
                                                &memory_storage,
                                                &memory_offset))
                    goto done;
                if (type_size(memory_type) == 4) {
                    memory_offset = mir_homed_frame_offset(
                        memory_storage, memory_offset, uses_iy);
                    if (memory_storage == SC_LOCAL ||
                        memory_storage == SC_PARAM) {
                        if (!mir_emit_homed_wide_frame_load(
                                out, insn, memory_offset))
                            goto done;
                    } else {
                        struct Sym *global = find_global(insn->name);
                        const char *assembly_name = asm_name_for(
                            global != NULL ? sym_asm_name(global)
                                           : mir_declared_link_name(insn->name));
                        if ((memory_storage == SC_EXTERN ||
                             (global != NULL && global->needs_extrn)) &&
                            mir_extrn_should_emit(global))
                            mir_stream_printf(out, "\textrn %s\n", assembly_name);
                        if (!mir_emit_homed_wide_named_load(
                                out, insn, assembly_name))
                            goto done;
                    }
                    break;
                }
                memory_offset = mir_homed_frame_offset(
                    memory_storage, memory_offset, uses_iy);
                preserve_hl_de = mir_home_color_live_across(
                    instruction, MIR_COLOR_HL_DE);
                preserve_hl = !preserve_hl_de &&
                    mir.allocation_colors[insn->dst] != MIR_COLOR_HL &&
                    mir_home_color_live_across(instruction, MIR_COLOR_HL);
                if (preserve_hl_de)
                    mir_stream_puts("\tpush de\n\tpush hl\n", out);
                if (preserve_hl)
                    mir_stream_puts("\tpush hl\n", out);
                if (memory_storage == SC_LOCAL ||
                    memory_storage == SC_PARAM) {
                    if (type_size(memory_type) == 1) {
                        mir_stream_printf(out, "\tld l,(ix%+d)\n", memory_offset);
                    } else if (memory_offset >= -128 &&
                        memory_offset + 1 <= 127) {
                        mir_stream_printf(out, "\tld l,(ix%+d)\n\tld h,(ix%+d)\n",
                                memory_offset, memory_offset + 1);
                    } else {
                        mir_stream_puts("\tpush ix\n\tpop hl\n", out);
                        mir_stream_printf(out,
                                "\tld de,%d\n\tadd hl,de\n"
                                "\tld a,(hl)\n\tinc hl\n\tld h,(hl)\n"
                                "\tld l,a\n",
                                memory_offset);
                    }
                } else {
                    struct Sym *global = find_global(insn->name);
                    const char *assembly_name = asm_name_for(
                        global != NULL ? sym_asm_name(global)
                                       : mir_declared_link_name(insn->name));
                    if ((memory_storage == SC_EXTERN ||
                         (memory_storage == SC_FUNC && global != NULL &&
                          global->needs_extrn)) &&
                        mir_extrn_should_emit(global))
                        mir_stream_printf(out, "\textrn %s\n", assembly_name);
                    if (type_size(memory_type) == 1)
                        mir_stream_printf(out, "\tld a,(%s)\n\tld l,a\n",
                                assembly_name);
                    else
                        mir_stream_printf(out, "\tld hl,(%s)\n", assembly_name);
                }
                if (type_size(memory_type) == 1) {
                    if (type_is_bool(memory_type)) {
                        int end_label = new_label();
                        mir_stream_puts("\tld a,l\n\tor a\n\tld hl,0\n", out);
                        mir_stream_printf(out, "\tjp z, L%d\n\tinc hl\nL%d:\n",
                                end_label, end_label);
                    } else if ((memory_type & TYPE_UNSIGNED) != 0) {
                        mir_stream_puts("\tld h,0\n", out);
                    } else {
                        mir_emit_signed_byte_extend(out);
                    }
                }
                if (!mir_emit_hl_to_home(out, insn->dst))
                    goto done;
                if (preserve_hl)
                    mir_stream_puts("\tpop hl\n", out);
                if (preserve_hl_de)
                    mir_stream_puts("\tpop hl\n\tpop de\n", out);
            }
            break;
        case MIR_ADDRESS:
            {
                if (mir_regional_rematerialization_kind(insn->dst) ==
                    MIR_REGIONAL_REMAT_ADDRESS)
                    break;
                /* Item 16 (mir-migration-plan-to-100pct.md, re-adopting
                 * Item 14 now that Item 15's memset fastcall removes the
                 * MIR_CALL cost gap that caused Item 14's regression):
                 * compute the address directly into the destination's own
                 * home color wherever possible, so this never has to
                 * route through HL/DE as scratch and risk clobbering
                 * another still-live homed value (the bug Item 14's first
                 * attempt hit). Only the non-zero-offset ix-relative case
                 * still needs HL/DE scratch, handled conservatively by
                 * mir_emit_ix_offset_address_to_home. */
                int memory_type, memory_storage, memory_offset;
                struct Sym *global;
                if (!mir_scalar_memory_location(insn, &memory_type,
                                                &memory_storage,
                                                &memory_offset))
                    goto done;
                memory_offset = mir_homed_frame_offset(
                    memory_storage, memory_offset, uses_iy);
                /* See dcc_mir_spilled_cfg.c's mir_emit_named_address_root_to_hl
                 * for why global must not be looked up (and trusted) before
                 * memory_storage confirms this instruction is actually
                 * global/extern/a function - a local whose name collides
                 * with an unrelated library function must keep its own
                 * ix-relative address. */
                if (memory_storage == SC_GLOBAL ||
                    memory_storage == SC_EXTERN ||
                    memory_storage == SC_FUNC) {
                    global = find_global(insn->name);
                    const char *assembly_name = asm_name_for(
                        global != NULL ? sym_asm_name(global)
                                       : mir_declared_link_name(insn->name));
                    if ((memory_storage == SC_EXTERN ||
                         (global != NULL && global->storage == SC_FUNC &&
                          global->needs_extrn)) &&
                        mir_extrn_should_emit(global))
                        mir_stream_printf(out, "\textrn %s\n", assembly_name);
                    if (!mir_emit_label_address_to_home(out, insn->dst,
                                                        assembly_name))
                        goto done;
                } else {
                    if (!mir_emit_ix_offset_address_to_home(out, insn->dst,
                                                            memory_offset))
                        goto done;
                }
            }
            break;
        case MIR_STRING_ADDRESS:
            {
                char label[32];
                if (mir_homed_string_call_argument(insn->dst))
                    break;
                sprintf(label, "S%ld", insn->immediate);
                if (!mir_emit_label_address_to_home(out, insn->dst, label))
                    goto done;
            }
            break;
        case MIR_MEMBER_ADDRESS:
            if (mir_homed_paired_byte_value(insn->dst))
                break;
            if (mir_value_only_used_by_absolute_access(
                    insn->dst,
                    mir_homed_constant_absolute_access_supported, 0))
                break;
            if (!mir_emit_pointer_offset_address_to_home(
                    out, insn->dst, insn->src1, insn->immediate))
                goto done;
            break;
        case MIR_INDEX_ADDRESS:
            {
                const struct MirInsn *index_definition =
                    mir_definition(insn->src2);
                long byte_offset;
                if (mir_value_only_used_by_absolute_access(
                        insn->dst,
                        mir_homed_constant_absolute_access_supported, 0))
                    break;
                if (index_definition != NULL &&
                    index_definition->opcode == MIR_CONST) {
                    byte_offset =
                        index_definition->immediate * insn->immediate;
                    if (!mir_emit_pointer_offset_address_to_home(
                            out, insn->dst, insn->src1, byte_offset))
                        goto done;
                } else {
                    int instruction = (int)(insn - mir.insns);
                    int dst_color = mir.allocation_colors[insn->dst];
                    int preserve_hl_de =
                        mir_home_color_live_across(
                            instruction, MIR_COLOR_HL_DE);
                    int preserve_hl =
                        !preserve_hl_de &&
                        dst_color != MIR_COLOR_HL &&
                        mir_home_color_live_across(
                            instruction, MIR_COLOR_HL);
                    int preserve_de =
                        !preserve_hl_de &&
                        dst_color != MIR_COLOR_DE &&
                        mir_home_color_live_across(
                            instruction, MIR_COLOR_DE);
                    if (preserve_hl_de)
                        mir_stream_puts("\tpush de\n\tpush hl\n", out);
                    if (preserve_hl) mir_stream_puts("\tpush hl\n", out);
                    if (preserve_de) mir_stream_puts("\tpush de\n", out);
                    if (!mir_emit_home_push(out, insn->src1))
                        goto done;
                    {
                        const struct MirInsn *index =
                            mir_definition(insn->src2);
                        if (index != NULL && type_size(index->type) == 4) {
                            if (!mir_emit_wide_home_to_hl_de(
                                    out, insn->src2))
                                goto done;
                        } else if (!mir_emit_home_to_hl(out, insn->src2)) {
                            goto done;
                        }
                    }
                    if (insn->immediate != 1)
                        mir_emit_mul_hl_const(
                            out, (unsigned long)insn->immediate & 0xffffUL);
                    mir_stream_puts("\tpop de\n\tadd hl,de\n", out);
                    if (dst_color != MIR_COLOR_HL &&
                        !mir_emit_hl_to_home(out, insn->dst))
                        goto done;
                    if (preserve_de) mir_stream_puts("\tpop de\n", out);
                    if (preserve_hl) mir_stream_puts("\tpop hl\n", out);
                    if (preserve_hl_de)
                        mir_stream_puts("\tpop hl\n\tpop de\n", out);
                }
            }
            break;
        case MIR_LOAD_INDIRECT:
            {
                int instruction;
                int preserve_hl_de;
                int preserve_hl;
                /* An expression-statement's assignment value (e.g. the
                 * discarded result of `c->field = v;` used as a
                 * statement) still lowers to a MIR_LOAD_INDIRECT of the
                 * just-stored location with no real consumer. Skipping
                 * dead scalar loads elsewhere in this file already
                 * assumes such a value never needs a register - but here
                 * it can still be assigned one (e.g. reusing a live
                 * pointer parameter's own HL home with zero visible
                 * uses), and the emission below unconditionally computes
                 * into HL regardless, clobbering that other value's home
                 * a later instruction still depends on (see a
                 * back-to-back bitfield store through the same pointer:
                 * the second field's address reuses the first
                 * memberaddr's zero-offset HL binding, which this dead
                 * load would otherwise silently overwrite). A volatile
                 * access must still happen for its observable read. */
                if (!mir_value_has_use(insn->dst) &&
                    (insn->memory_flags & 1) == 0)
                    break;
                if (mir_homed_paired_byte_value(insn->dst))
                    break;
                if ((insn->memory_size == 1 || insn->memory_size == 2) &&
                    mir_homed_constant_absolute_access_supported(insn)) {
                    if (!mir_emit_homed_constant_absolute_load(out, insn))
                        goto done;
                    break;
                }
                if (insn->memory_size == 4) {
                    if (mir_homed_wide_increment_component(
                            insn->dst))
                        break;
                    if (!mir_emit_homed_wide_indirect_load(out, insn))
                        goto done;
                    break;
                }
                instruction = (int)(insn - mir.insns);
                preserve_hl_de =
                    mir_home_color_live_across(
                        instruction, MIR_COLOR_HL_DE);
                preserve_hl =
                    !preserve_hl_de &&
                    mir.allocation_colors[insn->dst] != MIR_COLOR_HL &&
                    mir_home_color_live_across(instruction, MIR_COLOR_HL);
                if (preserve_hl_de)
                    mir_stream_puts("\tpush de\n\tpush hl\n", out);
                if (preserve_hl)
                    mir_stream_puts("\tpush hl\n", out);
                if (!mir_emit_home_to_hl(out, insn->src1))
                    goto done;
                if (insn->memory_size == 1) {
                    mir_stream_puts("\tld l,(hl)\n", out);
                    if (type_is_bool(insn->type)) {
                        int end_label = new_label();
                        mir_stream_puts("\tld a,l\n\tor a\n\tld hl,0\n", out);
                        mir_stream_printf(out, "\tjp z, L%d\n\tinc hl\nL%d:\n",
                                end_label, end_label);
                    } else if ((insn->type & TYPE_UNSIGNED) != 0) {
                        mir_stream_puts("\tld h,0\n", out);
                    } else {
                        mir_emit_signed_byte_extend(out);
                    }
                } else {
                    mir_stream_puts("\tld a,(hl)\n\tinc hl\n"
                          "\tld h,(hl)\n\tld l,a\n", out);
                }
                if (insn->bit_width > 0)
                    mir_emit_bitfield_extract(out, insn);
                if (mir.allocation_colors[insn->dst] != MIR_COLOR_HL &&
                    !mir_emit_hl_to_home(out, insn->dst))
                    goto done;
                if (preserve_hl) mir_stream_puts("\tpop hl\n", out);
                if (preserve_hl_de) mir_stream_puts("\tpop hl\n\tpop de\n", out);
            }
            break;
        case MIR_STORE_INDIRECT:
            {
                int instruction;
                int preserve_hl_de;
                int preserve_hl;
                int preserve_de;
                const struct MirInsn *stored =
                    mir_definition(insn->src2);
                if ((insn->memory_size == 1 || insn->memory_size == 2) &&
                    mir_homed_constant_absolute_access_supported(insn)) {
                    if (!mir_emit_homed_constant_absolute_store(out, insn))
                        goto done;
                    break;
                }
                if (insn->bit_width == 0 && stored != NULL &&
                    stored->opcode == MIR_CONST &&
                    (insn->memory_size == 1 ||
                     (insn->memory_size == 2 &&
                      (stored->immediate & 0xffffL) == 0))) {
                    instruction = (int)(insn - mir.insns);
                    preserve_hl_de = mir_home_color_live_across(
                        instruction, MIR_COLOR_HL_DE);
                    preserve_hl = !preserve_hl_de &&
                        mir_home_color_live_across(
                            instruction, MIR_COLOR_HL);
                    if (preserve_hl_de)
                        mir_stream_puts("\tpush de\n\tpush hl\n", out);
                    if (preserve_hl)
                        mir_stream_puts("\tpush hl\n", out);
                    if (!mir_emit_home_to_hl(out, insn->src1))
                        goto done;
                    if (insn->memory_size == 1)
                        mir_stream_printf(out, "\tld (hl),%ld\n",
                            stored->immediate & 255L);
                    else
                        mir_stream_puts(
                            "\tld (hl),0\n\tinc hl\n\tld (hl),0\n", out);
                    if (preserve_hl)
                        mir_stream_puts("\tpop hl\n", out);
                    if (preserve_hl_de)
                        mir_stream_puts("\tpop hl\n\tpop de\n", out);
                    break;
                }
                if (mir_homed_wide_indirect_increment(
                        (int)(insn - mir.insns))) {
                    if (!mir_emit_homed_wide_indirect_increment(
                            out, insn))
                        goto done;
                    break;
                }
                if (insn->memory_size == 4) {
                    if (!mir_emit_homed_wide_indirect_store(out, insn))
                        goto done;
                    break;
                }
                if (insn->bit_width > 0) {
                    int shift;
                    int instruction = (int)(insn - mir.insns);
                    int preserve_hl_de = mir_home_color_live_across(
                        instruction, MIR_COLOR_HL_DE);
                    int preserve_bc_iy = mir_home_color_live_across(
                        instruction, MIR_COLOR_BC_IY);
                    int preserve_hl = !preserve_hl_de &&
                        mir_home_color_live_across(
                            instruction, MIR_COLOR_HL);
                    int preserve_de = !preserve_hl_de &&
                        mir_home_color_live_across(
                            instruction, MIR_COLOR_DE);
                    int preserve_bc = !preserve_bc_iy &&
                        mir_home_color_live_across(
                            instruction, MIR_COLOR_BC);
                    int src1_needs_stash =
                        mir.allocation_colors[insn->src1] == MIR_COLOR_HL;
                    if (preserve_hl_de)
                        mir_stream_puts("\tpush de\n\tpush hl\n", out);
                    if (preserve_bc_iy)
                        mir_stream_puts("\tpush iy\n\tpush bc\n", out);
                    if (preserve_hl) mir_stream_puts("\tpush hl\n", out);
                    if (preserve_de) mir_stream_puts("\tpush de\n", out);
                    if (preserve_bc) mir_stream_puts("\tpush bc\n", out);
                    if (src1_needs_stash) {
                        if (!mir_emit_home_to_hl(out, insn->src1))
                            goto done;
                        if (mir.allocation_colors[insn->src2] ==
                                MIR_COLOR_HL ||
                            mir.allocation_colors[insn->src2] ==
                                MIR_COLOR_HL_DE ||
                            mir_regional_rematerialization_kind(
                                insn->src2) ==
                                MIR_REGIONAL_REMAT_ADDRESS)
                            goto done;
                        mir_stream_puts("\tex de,hl\n", out);
                    }
                    {
                        const struct MirInsn *stored =
                            mir_definition(insn->src2);

                        if (stored != NULL && stored->opcode == MIR_CONST) {
                            /* Constant field value: insert it at compile
                             * time. Loading HL leaves a stashed src1 in DE
                             * untouched. */
                            mir_stream_printf(out, "\tld hl,%u\n",
                                    mir_bitfield_insert_constant(
                                        insn, stored->immediate));
                        } else {
                            if (!(src1_needs_stash &&
                                  mir.allocation_colors[insn->src2] ==
                                      MIR_COLOR_DE) &&
                                !mir_emit_home_to_hl(out, insn->src2))
                                goto done;
                            mir_emit_hl_and_const(
                                out, insn->bit_width >= 16
                                    ? 0xffffU : (1U << insn->bit_width) - 1U);
                            for (shift = 0; shift < insn->bit_shift; ++shift)
                                mir_stream_puts("\tadd hl,hl\n", out);
                            mir_emit_hl_and_const(out, insn->bit_mask);
                        }
                    }
                    mir_stream_puts("\tpush hl\n", out);
                    if (src1_needs_stash)
                        mir_stream_puts("\tex de,hl\n", out);
                    else if (!mir_emit_home_to_hl(out, insn->src1))
                        goto done;
                    mir_stream_puts("\tpush hl\n\tld a,(hl)\n\tinc hl\n"
                          "\tld h,(hl)\n\tld l,a\n", out);
                    mir_emit_hl_and_const(
                        out, (~insn->bit_mask) & 0xffffU);
                    mir_stream_puts("\tpop bc\n\tpop de\n"
                          "\tld a,l\n\tor e\n\tld l,a\n"
                          "\tld a,h\n\tor d\n\tld h,a\n"
                          "\tex de,hl\n\tld h,b\n\tld l,c\n"
                          "\tld (hl),e\n\tinc hl\n\tld (hl),d\n", out);
                    if (preserve_bc) mir_stream_puts("\tpop bc\n", out);
                    if (preserve_de) mir_stream_puts("\tpop de\n", out);
                    if (preserve_hl) mir_stream_puts("\tpop hl\n", out);
                    if (preserve_bc_iy)
                        mir_stream_puts("\tpop bc\n\tpop iy\n", out);
                    if (preserve_hl_de)
                        mir_stream_puts("\tpop hl\n\tpop de\n", out);
                    break;
                }
                /* Item 23: preserve any OTHER value still live in hl/de
                 * across this instruction (src1/src2's own colors are
                 * naturally excluded by mir_home_color_live_across, since
                 * their own consumption here doesn't count as a "later"
                 * use - see that helper's comment) - both registers are
                 * used unconditionally as scratch below regardless of
                 * src1/src2's actual home colors, mirroring the
                 * spilled-scalar-cfg selector's own two-hl-loads-then-ex
                 * dance for combining an address and a value that may
                 * both be homed anywhere. */
                instruction = (int)(insn - mir.insns);
                preserve_hl_de = mir_home_color_live_across(
                    instruction, MIR_COLOR_HL_DE);
                preserve_hl = !preserve_hl_de &&
                    mir_home_color_live_across(instruction, MIR_COLOR_HL);
                preserve_de = !preserve_hl_de &&
                    mir_home_color_live_across(instruction, MIR_COLOR_DE);
                if (preserve_hl_de)
                    mir_stream_puts("\tpush de\n\tpush hl\n", out);
                if (preserve_hl) mir_stream_puts("\tpush hl\n", out);
                if (preserve_de) mir_stream_puts("\tpush de\n", out);
                if (mir.allocation_colors[insn->src2] == MIR_COLOR_HL) {
                    /* Loading the address into HL first would destroy a
                     * value already homed there. Preserve the value before
                     * materializing the address, then arrange address/value
                     * in HL/DE without rereading either home. */
                    mir_stream_puts("\tpush hl\n", out);
                    if (!mir_emit_home_to_hl(out, insn->src1))
                        goto done;
                    mir_stream_puts("\tex de,hl\n\tpop hl\n\tex de,hl\n", out);
                } else {
                    if (!mir_emit_home_to_hl(out, insn->src1))
                        goto done;
                    mir_stream_puts("\tpush hl\n", out);
                    if (!mir_emit_home_to_hl(out, insn->src2))
                        goto done;
                    mir_stream_puts("\tex de,hl\n\tpop hl\n", out);
                }
                mir_stream_puts("\tld (hl),e\n", out);
                if (insn->memory_size != 1)
                    mir_stream_puts("\tinc hl\n\tld (hl),d\n", out);
                if (preserve_de) mir_stream_puts("\tpop de\n", out);
                if (preserve_hl) mir_stream_puts("\tpop hl\n", out);
                if (preserve_hl_de) mir_stream_puts("\tpop hl\n\tpop de\n", out);
            }
            break;
        case MIR_COPY_AGGREGATE:
            {
                /* Item 24: struct/union assignment by value between two
                 * already-homed pointer addresses. Both hl and bc are
                 * used unconditionally as scratch below regardless of
                 * src1/src2's actual home colors, so protect any OTHER
                 * value still live there across this instruction the
                 * same way Item 23 protects hl/de for MIR_STORE_INDIRECT.
                 *
                 * mir-text-size Item T6: src2 (source) lands in HL
                 * directly from mir_emit_home_to_hl - exactly what
                 * `ldir` needs - so pop the saved destination straight
                 * into DE and copy with `ldir` instead of the old
                 * unrolled byte-by-byte loop (same fix shape as
                 * mir_try_emit_spilled_scalar_cfg's own
                 * MIR_COPY_AGGREGATE case, Item T5/T6). */
                int instruction = (int)(insn - mir.insns);
                 int preserve_hl_de = mir_home_color_live_across(
                     instruction, MIR_COLOR_HL_DE);
                 int preserve_bc_iy = mir_home_color_live_across(
                     instruction, MIR_COLOR_BC_IY);
                 int preserve_hl = !preserve_hl_de &&
                     mir_home_color_live_across(instruction, MIR_COLOR_HL);
                 int preserve_de = !preserve_hl_de &&
                     mir_home_color_live_across(instruction, MIR_COLOR_DE);
                 int preserve_bc = !preserve_bc_iy &&
                     mir_home_color_live_across(instruction, MIR_COLOR_BC);
                 if (preserve_hl_de)
                     mir_stream_puts("\tpush de\n\tpush hl\n", out);
                 if (preserve_bc_iy)
                     mir_stream_puts("\tpush iy\n\tpush bc\n", out);
                 if (preserve_hl) mir_stream_puts("\tpush hl\n", out);
                 if (preserve_de) mir_stream_puts("\tpush de\n", out);
                 if (preserve_bc) mir_stream_puts("\tpush bc\n", out);
                if (mir.allocation_colors[insn->src2] == MIR_COLOR_HL &&
                    !mir_is_lazy_parameter(insn->src2) &&
                    mir_regional_rematerialization_kind(insn->src2) ==
                        MIR_REGIONAL_REMAT_NONE) {
                    /* The source address already sits in HL, where the
                     * destination is about to be materialized. Save it
                     * first, as MIR_STORE_INDIRECT does for its value. */
                    mir_stream_puts("\tpush hl\n", out);
                    if (!mir_emit_home_to_hl(out, insn->src1))
                        goto done;
                    mir_stream_puts("\tex de,hl\n\tpop hl\n", out);
                } else {
                    if (!mir_emit_home_to_hl(out, insn->src1))
                        goto done;
                    mir_stream_puts("\tpush hl\n", out);
                    if (!mir_emit_home_to_hl(out, insn->src2))
                        goto done;
                    mir_stream_puts("\tpop de\n", out);
                }
                if (insn->memory_size > 0)
                    mir_stream_printf(out, "\tld bc,%d\n\tldir\n", insn->memory_size);
                if (preserve_bc) mir_stream_puts("\tpop bc\n", out);
                if (preserve_de) mir_stream_puts("\tpop de\n", out);
                if (preserve_hl) mir_stream_puts("\tpop hl\n", out);
                if (preserve_bc_iy)
                    mir_stream_puts("\tpop bc\n\tpop iy\n", out);
                if (preserve_hl_de)
                    mir_stream_puts("\tpop hl\n\tpop de\n", out);
            }
            break;
        case MIR_LABEL:
            if (insn->label < 0 || insn->label >= mir.next_label)
                goto done;
            /* Item T61 (mir-text-size-plan.md): skip printing a label
             * nothing ever jumps to - see mir_label_is_jump_target's
             * comment in dcc_mir.c for why this is always safe. */
            if (mir_label_is_jump_target(insn->label))
                mir_stream_printf(out, "L%d:\n", labels[insn->label]);
            break;
        case MIR_PARAM:
            if (!mir_homed_param_is_loaded(insn))
                break;
            if(mir_emit_homed_parameter_byte_partition(out,insn->dst)) break;
            object = &mir.objects[insn->object];
            if (type_size(object->type) == 4) {
                int offset = object->offset + (uses_iy ? 2 : 0);
                if (mir.allocation_colors[insn->dst] == MIR_COLOR_HL_DE)
                    mir_stream_printf(out,
                            "\tld l,(ix%+d)\n\tld h,(ix%+d)\n"
                            "\tld e,(ix%+d)\n\tld d,(ix%+d)\n",
                            offset, offset + 1, offset + 2, offset + 3);
                else if (mir.allocation_colors[insn->dst] ==
                         MIR_COLOR_BC_IY) {
                    mir_stream_puts("\tpush hl\n", out);
                    mir_stream_printf(out,
                            "\tld c,(ix%+d)\n\tld b,(ix%+d)\n"
                            "\tld l,(ix%+d)\n\tld h,(ix%+d)\n",
                            offset, offset + 1, offset + 2, offset + 3);
                    mir_stream_puts("\tpush hl\n\tpop iy\n\tpop hl\n", out);
                } else {
                    goto done;
                }
            } else if (!(type_size(object->type) == 1
                  ? (frameless
                     ? mir_emit_stack_byte_param_to_home(
                           out, insn->dst, object->offset, object->type)
                     : mir_emit_byte_param_to_home(
                           out, insn->dst,
                           object->offset + (uses_iy ? 2 : 0), object->type))
                  : (frameless
                     ? mir_emit_stack_word_param_to_home(
                           out, insn->dst, object->offset)
                     : mir_emit_word_param_to_home(
                           out, insn->dst,
                           object->offset + (uses_iy ? 2 : 0)))))
                goto done;
            break;
        case MIR_CONST:
            /* mir-text-size Item T19: skip materializing a constant whose
             * sole use is the dead index-address shape described above
             * mir_index_only_constant's definition. Mirrors MIR_UNARY's
             * own dead-result skip just below (Item T12) and
             * dcc_mir_spilled_cfg.c's identical MIR_CONST check (Item
             * T18). */
            if (            mir_index_only_constant(insn->dst) ||
            mir_homed_binary_only_constant(insn->dst) ||
            mir_homed_immediate_compare_component(insn->dst) ||
            mir_homed_direct_binary_only_constant(insn->dst) ||
            mir_homed_wide_binary_only_constant(insn->dst) ||
            mir_homed_wide_increment_component(insn->dst) ||
            mir_value_only_used_by_dead_stores(insn->dst))
                break;
            /* Item 20d: dst may be wide (long) only if mir_probe_wide_
             * colors_for_homed accepted this function - dispatch on the
             * value's own type rather than a separate has_wide flag so
             * this stays correct even if more wide-eligible opcodes are
             * added above later. */
            if (mir_homed_wide_type_supported(insn->type)) {
                if (!mir_emit_wide_constant_to_home(out, insn->dst,
                                                    insn->immediate))
                    goto done;
            } else if (!mir_emit_constant_to_home(out, insn->dst,
                                                  insn->immediate)) {
                goto done;
            }
            break;
        case MIR_FLOAT_CONST:
            if (!mir_emit_wide_constant_to_home(out, insn->dst,
                                                insn->immediate))
                goto done;
            break;
        case MIR_UNARY:
            /* mir-text-size Item T12: same dead-result skip as the
             * spilled-scalar-cfg selector's MIR_UNARY case - see
             * dcc_mir_spilled_cfg.c for the full rationale. Also skip a
             * result whose only use is a store this selector has already
             * proven dead (mir_value_only_used_by_dead_stores), mirroring
             * dcc_mir_spilled_cfg.c's MIR_CONST/MIR_BINARY checks below. */
            if (!mir_value_has_use(insn->dst) ||
                mir_value_only_used_by_dead_stores(insn->dst))
                break;
            if (mir_homed_paired_byte_value(insn->dst))
                break;
            {
                int consumer =
                    mir_homed_deferred_wide_rhs_consumer(i);

                if (consumer >= 0) {
                    if (!mir_emit_homed_deferred_wide_rhs(
                            out, insn, &mir.insns[consumer]))
                        goto done;
                    deferred_wide_left =
                        mir.insns[consumer].src1;
                    deferred_wide_rhs = insn->dst;
                    break;
                }
            }
            if (mir_direct_branch_for_unary_not(i) >= 0)
                break;
            if (!mir_emit_homed_unary_instruction(out, insn)) {
                goto done;
            }
            break;
        case MIR_BINARY:
            /* Same dead-result skip as MIR_CONST/MIR_UNARY just above:
             * a binary result whose only use is a store this selector has
             * already proven dead never needs to be materialised. Without
             * this, a homed-scalar-cfg candidate whose final update to a
             * register-homed local/parameter is provably dead (e.g. an
             * incremented/decremented parameter never read again, such as
             * tests/tmirfast.c's inc_dead/dec_dead) still paid the full
             * register-shuffle cost of computing and discarding that
             * update, exactly the gap dcc_mir_spilled_cfg.c's identical
             * mir_value_only_used_by_dead_stores check already closes for
             * the spilled-scalar-cfg selector. */
            if (mir_homed_wide_increment_component(insn->dst) ||
                mir_value_only_used_by_dead_stores(insn->dst))
                break;
            {
                int operation;
                int stored_directly = 0;
                long count;
                if (type_size(insn->secondary_offset) == 4) {
                    if (deferred_wide_left == insn->src1 &&
                        deferred_wide_rhs == insn->src2) {
                        if (!mir_emit_wide_operation(out, insn) ||
                            !(type_size(insn->type) <= 2
                                  ? mir_emit_hl_to_home(
                                        out, insn->dst)
                                  : mir_emit_hl_de_to_wide_home(
                                        out, insn->dst)))
                            goto done;
                        deferred_wide_left = -1;
                        deferred_wide_rhs = -1;
                        break;
                    }
                    if (!(type_size(insn->type) <= 2
                          ? mir_emit_homed_wide_comparison_instruction(
                                out, insn)
                          : mir_emit_homed_wide_binary_instruction(
                                out, insn, &stored_directly)))
                        goto done;
                    if (stored_directly)
                        deferred_wide_store = insn->dst;
                    break;
                }
                if (type_size(insn->secondary_offset) <= 2 &&
                    mir_direct_branch_for_comparison(i) >= 0)
                    break;
                if (mir_homed_constant_binary(insn, &operation, &count)) {
                    if (!mir_emit_homed_constant_binary_instruction(
                            out, insn, operation, count))
                        goto done;
                    break;
                }
            }
            if (!mir_emit_homed_binary_instruction(out, insn, 1))
                goto done;
            break;
        case MIR_JUMP:
            target = mir_find_label(insn->label);
            if (target < 0 || !mir_emit_homed_phi_copies(out, i, target))
                goto done;
            /* mir-text-size Item T8: same fallthrough-jump elision as the
             * spilled-scalar-cfg selector - see dcc_mir_spilled_cfg.c's
             * MIR_JUMP case for the full rationale. Item T62: same
             * unreachable-jump elision too. */
            if (!mir_target_is_noop_fallthrough(i, target) &&
                mir_insn_is_reachable(i))
                mir_stream_printf(out, "\tjp L%d\n", labels[insn->label]);
            break;
        case MIR_BRANCH_FALSE:
            target = mir_find_label(insn->label);
            if (target < 0)
                goto done;
            {
                const struct MirInsn *condition = mir_definition(insn->src1);
                if (condition != NULL && condition->opcode == MIR_CONST &&
                    !type_is_float(condition->type) && !type_ptr_depth(condition->type) &&
                    type_size(condition->type) <= 2) {
                    int truth = ast_const_apply_int_cast(
                        condition->immediate, condition->type) != 0;
                    int edge = truth ? i + 1 : target;
                    if (edge < mir.count && !mir_emit_homed_phi_copies(out, i, edge))
                        goto done;
                    if (!truth &&
                        !mir_target_is_noop_fallthrough(i, target))
                        mir_stream_printf(out, "\tjp L%d\n", labels[insn->label]);
                    break;
                }
            }
            {
                int compare_index = mir_compare_definition_for_branch(i);
                if (compare_index >= 0 &&
                    type_size(mir.insns[compare_index].secondary_offset) > 2)
                    compare_index = -1;
                if (compare_index >= 0) {
                    int false_has_phi = mir_edge_phi_names_predecessor(i, target);
                    int true_has_phi = i + 1 < mir.count &&
                        mir_edge_phi_names_predecessor(i, i + 1);
                    if (!false_has_phi) {
                        if (!mir_emit_homed_compare_false(
                                out, &mir.insns[compare_index],
                                labels[insn->label]))
                            goto done;
                        if (true_has_phi &&
                            !mir_emit_homed_phi_copies(out, i, i + 1))
                            goto done;
                    } else {
                        int false_stub = new_label();
                        int continue_label = new_label();
                        if (!mir_emit_homed_compare_false(
                                out, &mir.insns[compare_index], false_stub))
                            goto done;
                        if (true_has_phi &&
                            !mir_emit_homed_phi_copies(out, i, i + 1))
                            goto done;
                        mir_stream_printf(out, "\tjp L%d\nL%d:\n",
                                continue_label, false_stub);
                        if (!mir_emit_homed_phi_copies(out, i, target))
                            goto done;
                        mir_stream_printf(out, "\tjp L%d\nL%d:\n",
                                labels[insn->label], continue_label);
                    }
                    break;
                }
            }
            {
                int not_index = mir_unary_not_definition_for_branch(i);
                if (not_index >= 0) {
                    int false_has_phi =
                        mir_edge_phi_names_predecessor(i, target);
                    int true_has_phi = i + 1 < mir.count &&
                        mir_edge_phi_names_predecessor(i, i + 1);
                    int false_label = false_has_phi
                        ? new_label() : labels[insn->label];
                    int continue_label = false_has_phi ? new_label() : -1;

                    mir_homed_cfg_used_unary_not_branch = 1;
                    if (!mir_emit_homed_truth_jump(
                            out, mir.insns[not_index].src1, i, false_label))
                        goto done;
                    if (true_has_phi &&
                        !mir_emit_homed_phi_copies(out, i, i + 1))
                        goto done;
                    if (false_has_phi) {
                        mir_stream_printf(out, "\tjp L%d\nL%d:\n",
                                continue_label, false_label);
                        if (!mir_emit_homed_phi_copies(out, i, target))
                            goto done;
                        mir_stream_printf(out, "\tjp L%d\nL%d:\n",
                                labels[insn->label], continue_label);
                    }
                    break;
                }
            }
            if (mir_regional_home_plan_is_active() &&
                !mir_edge_phi_names_predecessor(i, target)) {
                if (!mir_emit_homed_condition_jump(
                        out, insn->src1, i,
                        labels[insn->label], 0))
                    goto done;
                if (i + 1 < mir.count &&
                    !mir_emit_homed_phi_copies(out, i, i + 1))
                    goto done;
                break;
            }
            true_label = new_label();
            if (!mir_emit_homed_truth_jump(
                    out, insn->src1, i, true_label))
                goto done;
            if (!mir_emit_homed_phi_copies(out, i, target))
                goto done;
            mir_stream_printf(out, "\tjp L%d\nL%d:\n", labels[insn->label], true_label);
            if (i + 1 < mir.count &&
                !mir_emit_homed_phi_copies(out, i, i + 1))
                goto done;
            break;
        case MIR_ARG:
            break;
        case MIR_CALL:
            {
                struct Sym *callee = find_global(insn->name);
                const char *assembly_name = insn->base_name[0] != 0
                    ? insn->base_name
                    : asm_name_for(sym_asm_name(callee));
                int call_arg_count = 0;
                int argument_bytes = 0;
                int argument;
                int scan;
                int preserve_bc_iy;
                int preserve_bc;
                int preserve_de;
                int dest_value, fill_value, count_value;
                int s_value, c_value;
                int s1_value, s2_value, n_value;
                int fn_value, dearg_value;
                int fastcall_values[3];
                const char *rtl_name;
                struct MirPairedByteCall paired_byte_call;
                if (mir_homed_paired_byte_call(
                        i, &paired_byte_call)) {
                    if (!mir_emit_homed_paired_byte_call(
                            out, i, assembly_name, callee))
                        goto done;
                    break;
                }
                if (mir_call_is_memset_fastcall(i, &dest_value, &fill_value,
                                                &count_value)) {
                    if (!mir_emit_home_push(out, dest_value) ||
                        !mir_emit_home_push(out, fill_value) ||
                        !mir_emit_home_push(out, count_value))
                        goto done;
                    mir_stream_puts("\tpop bc\n\tpop de\n\tpop hl\n", out);
                    mir_emit_runtime_call(out, "__msf");
                    if (type_ptr_depth(insn->type) > 0 ||
                        (insn->type & 15) != TYPE_VOID) {
                        if (!mir_emit_hl_to_home(out, insn->dst))
                            goto done;
                    }
                    break;
                }
                if (mir_call_is_strlen_fastcall(i, &s_value)) {
                    if (!mir_emit_home_to_hl(out, s_value))
                        goto done;
                    mir_emit_runtime_call(out, "__slf");
                    if (!mir_emit_hl_to_home(out, insn->dst))
                        goto done;
                    break;
                }
                if (mir_call_is_heap_fastcall(i, &rtl_name, &s_value)) {
                    if (!mir_emit_home_to_hl(out, s_value))
                        goto done;
                    mir_emit_runtime_call(out, rtl_name);
                    if (type_ptr_depth(insn->type) > 0 ||
                        (insn->type & 15) != TYPE_VOID) {
                        if (!mir_emit_hl_to_home(out, insn->dst))
                            goto done;
                    }
                    break;
                }
                if (mir_call_is_strchr_fastcall(i, &s_value, &c_value)) {
                    if (!mir_emit_home_push(out, s_value) ||
                        !mir_emit_home_push(out, c_value))
                        goto done;
                    mir_stream_puts("\tpop hl\n\tld a,l\n\tpop hl\n", out);
                    mir_emit_runtime_call(out, "__chf");
                    if (!mir_emit_hl_to_home(out, insn->dst))
                        goto done;
                    break;
                }
                if (mir_call_is_strrchr_fastcall(i, &s_value, &c_value)) {
                    if (!mir_emit_home_push(out, s_value) ||
                        !mir_emit_home_push(out, c_value))
                        goto done;
                    mir_stream_puts("\tpop hl\n\tld a,l\n\tpop hl\n", out);
                    mir_emit_runtime_call(out, "__rcf");
                    if (!mir_emit_hl_to_home(out, insn->dst))
                        goto done;
                    break;
                }
                if (mir_call_is_memchr_fastcall(i, &s_value, &c_value,
                                               &n_value)) {
                    if (!mir_emit_home_push(out, s_value) ||
                        !mir_emit_home_push(out, c_value) ||
                        !mir_emit_home_push(out, n_value))
                        goto done;
                    mir_stream_puts("\tpop bc\n\tpop de\n\tpop hl\n", out);
                    mir_emit_runtime_call(out, "__mhf");
                    if (!mir_emit_hl_to_home(out, insn->dst))
                        goto done;
                    break;
                }
                if (mir_call_is_memcmp_fastcall(i, &s1_value, &s2_value,
                                               &n_value)) {
                    if (!mir_emit_home_push(out, s1_value) ||
                        !mir_emit_home_push(out, s2_value) ||
                        !mir_emit_home_push(out, n_value))
                        goto done;
                    mir_stream_puts("\tpop bc\n\tpop hl\n\tpop de\n", out);
                    mir_emit_runtime_call(out, "__cmpf");
                    if (!mir_emit_hl_to_home(out, insn->dst))
                        goto done;
                    break;
                }
                if (mir_call_is_strncmp_fastcall(i, &s1_value, &s2_value,
                                                &n_value)) {
                    if (!mir_emit_home_push(out, s1_value) ||
                        !mir_emit_home_push(out, s2_value) ||
                        !mir_emit_home_push(out, n_value))
                        goto done;
                    mir_stream_puts("\tpop bc\n\tpop hl\n\tpop de\n", out);
                    mir_emit_runtime_call(out, "__ncf");
                    if (!mir_emit_hl_to_home(out, insn->dst))
                        goto done;
                    break;
                }
                if (mir_call_is_memcpy_fastcall(i, &dest_value, &fill_value,
                                               &n_value)) {
                    if (!mir_emit_home_push(out, dest_value) ||
                        !mir_emit_home_push(out, fill_value) ||
                        !mir_emit_home_push(out, n_value))
                        goto done;
                    mir_stream_puts("\tpop bc\n\tpop hl\n\tpop de\n", out);
                    mir_emit_runtime_call(out, "__mcf");
                    {
                        int target = mir_memcpy_end_pointer_target(i);

                        if (target >= 0) {
                            mir_stream_puts("\tex de,hl\n", out);
                            if (!mir_emit_hl_to_home(
                                    out, mir.insns[target].dst))
                                goto done;
                            i = target;
                            break;
                        }
                    }
                    if (!mir_emit_hl_to_home(out, insn->dst))
                        goto done;
                    break;
                }
                if (mir_call_is_de_hl_fastcall(i, &rtl_name, &s1_value,
                                              &s2_value)) {
                    if (!mir_emit_home_push(out, s1_value) ||
                        !mir_emit_home_push(out, s2_value))
                        goto done;
                    mir_stream_puts("\tpop hl\n\tpop de\n", out);
                    mir_emit_runtime_call(out, rtl_name);
                    if (!mir_emit_hl_to_home(out, insn->dst))
                        goto done;
                    break;
                }
                if (mir_call_is_bdos_family_fastcall(i, &rtl_name, &fn_value,
                                                    &dearg_value)) {
                    if (!mir_emit_home_push(out, fn_value) ||
                        !mir_emit_home_push(out, dearg_value))
                        goto done;
                    mir_stream_puts("\tpop de\n\tpop hl\n\tld c,l\n", out);
                    mir_emit_runtime_call(out, rtl_name);
                    if (type_ptr_depth(insn->type) > 0 ||
                        (insn->type & 15) != TYPE_VOID) {
                        if (!mir_emit_hl_to_home(out, insn->dst))
                            goto done;
                    }
                    break;
                }
                if (mir_call_is_user_fastcall(i, callee, fastcall_values)) {
                    if (callee->proto_nargs == 1) {
                        /* No stack round-trip needed for the single-argument
                         * case - same direct load strlen's fastcall above
                         * uses. This is the shape get_mem()-style hot leaf
                         * calls take, so it's worth not paying for a
                         * push+pop that a 2-or-3-argument call can't avoid
                         * (those still need the stack to get later arguments
                         * out of HL and into DE/BC). */
                        if (!mir_emit_home_to_hl(out, fastcall_values[0]))
                            goto done;
                    } else {
                        /* Push every argument (in declaration order, so
                         * arg0 ends up deepest) then pop them back in
                         * reverse into BC, DE, HL - same push-all/pop-all-
                         * reversed shape as memset's fastcall above, just
                         * generalized to any argument count up to 3 instead
                         * of a fixed 3, and to the target's own mangled name
                         * instead of a fixed DCCRTL runtime entry point. */
                        for (scan = 0; scan < callee->proto_nargs; ++scan)
                            if (!mir_emit_home_push(out, fastcall_values[scan]))
                                goto done;
                        if (callee->proto_nargs >= 3)
                            mir_stream_puts("\tpop bc\n", out);
                        if (callee->proto_nargs >= 2)
                            mir_stream_puts("\tpop de\n", out);
                        if (callee->proto_nargs >= 1)
                            mir_stream_puts("\tpop hl\n", out);
                    }
                    if (callee->needs_extrn &&
                        mir_extrn_should_emit_name(assembly_name))
                        mir_stream_printf(out, "\textrn %s\n", assembly_name);
                    mir_stream_printf(out, "\tcall %s\n", assembly_name);
                    if (type_ptr_depth(insn->type) > 0 ||
                        (insn->type & 15) != TYPE_VOID) {
                        if (!mir_emit_hl_to_home(out, insn->dst))
                            goto done;
                    }
                    break;
                }

                for (scan = 0; scan < i; ++scan)
                    if (mir.insns[scan].opcode == MIR_ARG &&
                        mir.insns[scan].secondary_offset ==
                            insn->secondary_offset) {
                        int index = (int)mir.insns[scan].immediate;
                        if (index != call_arg_count)
                            goto done;
                        ++call_arg_count;
                    }
                argument = call_arg_count - 1;
                /* IY alone is callee-saved. A wide BC:IY home also
                 * contains caller-saved BC, so preserve the pair if one
                 * remains live across this call. */
                preserve_bc_iy = mir_home_color_live_across(
                    i, MIR_COLOR_BC_IY);
                preserve_bc = mir_home_color_live_across(
                    i, MIR_COLOR_BC);
                preserve_de = mir_home_color_live_across(
                    i, MIR_COLOR_DE);
                if (preserve_bc_iy)
                    mir_stream_puts("\tpush iy\n\tpush bc\n", out);
                if (preserve_bc)
                    mir_stream_puts("\tpush bc\n", out);
                if (preserve_de)
                    mir_stream_puts("\tpush de\n", out);
                for (scan = i - 1; scan >= 0; --scan) {
                    const struct MirInsn *arg = &mir.insns[scan];
                    int size;
                    if (arg->opcode != MIR_ARG ||
                        arg->secondary_offset != insn->secondary_offset)
                        continue;
                    if (arg->immediate != argument--)
                        goto done;
                    size = type_size(arg->type);
                    if (size == 4) {
                        if (!mir_emit_wide_home_to_stack(out, arg->src1))
                            goto done;
                        argument_bytes += 4;
                    } else {
                        if (!mir_emit_home_push(out, arg->src1))
                            goto done;
                        argument_bytes += 2;
                    }
                }
                if (argument != -1)
                    goto done;
                /* Enable the runtime's %x/%o conversions as the spilled
                 * emitter does. Every argument is already on the stack, and
                 * the enablers change only HL. */
                if ((insn->memory_flags & MIR_CALL_FLAG_FORMAT_HEX) != 0)
                    mir_emit_runtime_call(out, "__pfehx");
                if ((insn->memory_flags & MIR_CALL_FLAG_FORMAT_OCTAL) != 0)
                    mir_emit_runtime_call(out, "__pfeoc");
                if (callee->needs_extrn &&
                    mir_extrn_should_emit_name(assembly_name))
                    mir_stream_printf(out, "\textrn %s\n", assembly_name);
                mir_stream_printf(out, "\tcall %s\n", assembly_name);
                for (argument = 0; argument < argument_bytes / 2; ++argument)
                    mir_stream_puts("\tpop bc\n", out);
                if (preserve_de)
                    mir_stream_puts("\tpop de\n", out);
                if (preserve_bc)
                    mir_stream_puts("\tpop bc\n", out);
                if (preserve_bc_iy)
                    mir_stream_puts("\tpop bc\n\tpop iy\n", out);
                if (type_ptr_depth(insn->type) > 0 ||
                    (insn->type & 15) != TYPE_VOID) {
                    if (mir_homed_wide_type_supported(insn->type)) {
                        if (!mir_emit_hl_de_to_wide_home(out, insn->dst))
                            goto done;
                    } else if (!mir_emit_hl_to_home(out, insn->dst)) {
                        goto done;
                    }
                }
            }
            break;
        case MIR_RETURN:
            /* void: nothing to load into HL (MIR_RETURN's src1 is not a
             * real value for "return;") - mirrors MIR_CALL's own
             * void-result skip above. Item 20d: a wide (long) return
             * loads HL:DE instead of just HL, matching the calling
             * convention mir_emit_virtual_load_wide already establishes
             * for the spilled-scalar-cfg selector. */
            if (type_ptr_depth(mir.return_type) > 0 ||
                (mir.return_type & 15) != TYPE_VOID) {
                if (mir_homed_wide_type_supported(mir.return_type)) {
                    if (!mir_emit_wide_home_to_hl_de(out, insn->src1))
                        goto done;
                } else if (!mir_emit_home_to_hl(out, insn->src1)) {
                    goto done;
                }
            }
            /* mir-text-size Item T14: only share the epilogue when it is
             * more than a bare `ret` (frameless emits just that, 1 byte -
             * smaller than a `jp` to a shared copy, so sharing would
             * regress it); otherwise mirror dcc_mir_spilled_cfg.c's
             * shared-epilogue optimization for the real ix/iy-restoring
             * epilogue. Only take the "early return" path when the
             * shared label is guaranteed a definition: either this
             * function's last MIR instruction is itself a MIR_RETURN
             * (the owner, further down in program order, always defines
             * it), or the function is void (the fall-off-the-end tail
             * below defines it in that case). A non-void function whose
             * last instruction isn't a MIR_RETURN has nowhere to home
             * the label, so fall back to the original always-inline
             * behavior for that (believed unreachable in practice for
             * this acyclic selector, but not proven, so guarded here). */
            if (frameless) {
                mir_stream_puts("\tret\n", out);
            } else if (return_count > 1 &&
                       (last_insn_is_return ||
                        (mir.return_type & 15) == TYPE_VOID) &&
                       !(last_insn_is_return && i == mir.count - 1)) {
                if (shared_epilogue_label < 0)
                    shared_epilogue_label = new_label();
                mir_stream_printf(out, "\tjp L%d\n", shared_epilogue_label);
            } else {
                if (shared_epilogue_label >= 0)
                    mir_stream_printf(out, "L%d:\n", shared_epilogue_label);
                mir_emit_home_epilogue(out, uses_iy);
            }
            break;
        default:
            goto done;
        }
        if (mir_instruction_has_phi_fallthrough(i, 1) &&
            !mir_emit_homed_phi_copies(out, i, i + 1))
            goto done;
        mir_regional_after_instruction(i);
    }
    /* A void function that falls off the end (no MIR_RETURN reached as
     * the final instruction - either return_count==0 entirely, or the
     * last statement was an early "return;" followed by more code with
     * no trailing return) still needs the epilogue emitted once at the
     * true end of the body, mirroring what every MIR_RETURN case above
     * already does inline. */
    if ((mir.return_type & 15) == TYPE_VOID &&
        (mir.count == 0 || mir.insns[mir.count - 1].opcode != MIR_RETURN)) {
        if (frameless) {
            mir_stream_puts("\tret\n", out);
        } else {
            if (shared_epilogue_label >= 0)
                mir_stream_printf(out, "L%d:\n", shared_epilogue_label);
            mir_emit_home_epilogue(out, uses_iy);
        }
    }
    mir_emit_debug_events(out, mir.count);
    mir_homed_cfg_frameless = frameless;
    accepted = 1;
done:
    mir_homed_parameter_partition_scope(0);
    mir_emit_instruction_index = -1;
    if (!accepted && wide_saved_colors != NULL) {
        memcpy(mir.allocation_colors, wide_saved_colors,
               (size_t)mir.next_value * sizeof(*wide_saved_colors));
        memcpy(mir.allocation_spills, wide_saved_spills,
               (size_t)mir.next_value * sizeof(*wide_saved_spills));
        mir.allocation_spill_count = wide_saved_spill_count;
    }
    free(wide_saved_colors);
    free(wide_saved_spills);
    if (!accepted && mir_select_report_enabled())
        fprintf(stderr,
                "; MIR home-cfg reject function=%s insn=%d opcode=%s "
                "generated-bytes=%ld generated-insns=%d\n",
                mir.name, i,
                i >= 0 && i < mir.count
                    ? mir_opcode_name(mir.insns[i].opcode) : "preflight",
                mir_stream_size(out), mir_stream_instruction_count(out));
    free(labels);
    return accepted;
}
