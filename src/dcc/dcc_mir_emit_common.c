/**
 * @file dcc_mir_emit_common.c
 * @brief Provides scalar Z80 emission shared by multiple MIR candidates.
 *
 * @par Role
 * Implements home/register moves, prologues and epilogues, address
 * resolution, casts, arithmetic, comparisons, PHI copies, and other reusable
 * scalar operations. It also owns the straight-line scalar DAG candidates.
 * Also holds declaration-independent type identities for exact-schedule
 * fingerprints and a handful of exact-schedule proof helpers (and their plan
 * types) that are used by more than one dcc_mir_machine_*.c family, moved
 * here from dcc_mir_machine_emit.c during the family split so they have one
 * shared, non-static home instead of being duplicated per family.
 *
 * @par Key entry points
 * mir_try_emit_scalar_dag(), mir_try_emit_homed_scalar_dag(), and the
 * mir_emit_ and mir_machine_ helpers declared in dcc_mir_internal.h and
 * dcc_mir_machine_internal.h.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "dcc.h"
#include "dcc_ast.h"
#include "dcc_mir.h"
#include "dcc_mir_internal.h"
#include "dcc_mir_machine_internal.h"

static int mir_homed_parameter_has_byte_partition(int value);
static int mir_emit_homed_immediate_value(MirStream *out,const struct MirInsn *insn);
static int mir_emit_homed_immediate_flags(MirStream *out,const struct MirInsn *compare);

/* Enum tag paired with the plan structs above (moved verbatim
 * from dcc_mir_machine_emit.c). */

enum MirMachineFormKind {
    MIR_MACHINE_FORM_INTEGER = 1,
    MIR_MACHINE_FORM_POINTER = 2
};

int mir_shape_type(int type, struct MirShapeTypes *types)
{
    int id;

    if (!(type & TYPE_STRUCT))
        return type;
    id = type_struct_id(type);
    if (id <= 0 || id > nstruct_defs)
        return type;
    if (types->ids[id] == 0)
        types->ids[id] = ++types->count;
    /* Preserve aggregate identity relationships, not the ordinal assigned
     * while parsing unrelated declarations (including library headers). */
    return (type & ((1 << STRUCT_SHIFT) - 1)) |
           (types->ids[id] << STRUCT_SHIFT);
}

/* Shared plan-descriptor types used by the exact-schedule
 * helpers above; moved here verbatim from dcc_mir_machine_emit.c
 * during the family split (used by multiple sibling files). */

struct MirStateMember {
    struct Sym *root;
    int root_offset;
    int member_offset;
};

struct MirMachineForm {
    int kind;
    long value;
    int storage;
    int offset;
    int pointer_terms;
    char name[64];
};

/* HL op= mask, one byte at a time. Bytes the mask leaves unchanged emit
 * nothing and bytes it forces to a constant become a plain load. Callers
 * use only HL afterwards: A and the flags are not part of the result. */
static void mir_emit_hl_byte_op_const(MirStream *out, const char *op,
                                      unsigned int mask)
{
    static const char regs[2] = { 'l', 'h' };
    int byte;

    for (byte = 0; byte < 2; ++byte) {
        unsigned int part = (mask >> (8 * byte)) & 0xffU;
        char r = regs[byte];

        if (op[0] == 'a' ? part == 0xffU : part == 0)
            continue;
        if (op[0] == 'a' && part == 0)
            mir_stream_printf(out, "\tld %c,0\n", r);
        else if (op[0] == 'o' && part == 0xffU)
            mir_stream_printf(out, "\tld %c,255\n", r);
        else
            mir_stream_printf(out, "\tld a,%c\n\t%s %u\n\tld %c,a\n",
                              r, op, part, r);
    }
}

void mir_emit_hl_and_const(MirStream *out, unsigned int mask)
{
    mir_emit_hl_byte_op_const(out, "and", mask);
}

void mir_emit_hl_or_const(MirStream *out, unsigned int mask)
{
    mir_emit_hl_byte_op_const(out, "or", mask);
}

/* The value a bit-field store writes into its word when the stored value is
 * the constant `value`: truncated to the field width, shifted into place and
 * confined to the field mask. */
unsigned int mir_bitfield_insert_constant(const struct MirInsn *insn,
                                          long value)
{
    unsigned int width_mask = insn->bit_width >= 16
        ? 0xffffU : (1U << insn->bit_width) - 1U;
    unsigned int bits = (unsigned int)value & width_mask;

    return (bits << insn->bit_shift) & insn->bit_mask & 0xffffU;
}

void mir_emit_bitfield_extract(MirStream *out, const struct MirInsn *insn)
{
    int shift;
    int sign_label;
    unsigned int value_mask;

    for (shift = 0; shift < insn->bit_shift; ++shift)
        mir_stream_puts("\tsrl h\n\trr l\n", out);
    value_mask = insn->bit_width >= 16
        ? 0xffffU : (1U << insn->bit_width) - 1U;
    mir_emit_hl_and_const(out, value_mask);
    if ((insn->type & TYPE_UNSIGNED) == 0 && !type_is_bool(insn->type) &&
        insn->bit_width > 0 &&
        insn->bit_width < 16) {
        sign_label = new_label();
        if (insn->bit_width <= 8)
            mir_stream_printf(out, "\tbit %d,l\n", insn->bit_width - 1);
        else
            mir_stream_printf(out, "\tbit %d,h\n", insn->bit_width - 9);
        mir_stream_printf(out, "\tjp z, L%d\n", sign_label);
        mir_emit_hl_or_const(out, (~value_mask) & 0xffffU);
        mir_stream_printf(out, "L%d:\n", sign_label);
    }
}

/* Centralized resolver for MIR address values rooted in a named scalar
 * location. Walks one value-definition chain of MEMBER_ADDRESS and fixed-
 * stride constant INDEX_ADDRESS steps back to its MIR_ADDRESS root, recording
 * the root symbol, total byte offset, whether any INDEX_ADDRESS occurred, and
 * the first (outermost) member name. Dynamic/non-constant index expressions
 * remain unresolved: callers that need an exact byte offset (absolute
 * addressing, isolated global-field loads) must decline those. */
int mir_resolve_named_address(
    int value, struct MirResolvedNamedAddress *out)
{
    const struct MirInsn *definition;
    int memory_type;
    int memory_storage;
    int memory_offset;
    long member_offset = 0;

    memset(out, 0, sizeof(*out));
    out->storage = -1;
    definition = mir_definition(value);
    while (definition != NULL) {
        if (definition->opcode == MIR_MEMBER_ADDRESS) {
            if (out->member_depth == 0 && definition->name[0] != 0) {
                strncpy(out->leaf_member_name, definition->name,
                        sizeof(out->leaf_member_name) - 1);
                out->leaf_member_name[
                    sizeof(out->leaf_member_name) - 1] = 0;
            }
            ++out->member_depth;
            member_offset += definition->immediate;
            definition = mir_definition(definition->src1);
            continue;
        }
        if (definition->opcode == MIR_INDEX_ADDRESS) {
            const struct MirInsn *index = mir_definition(definition->src2);
            out->has_index = 1;
            if (definition->base_name[0] != 0 || index == NULL ||
                index->opcode != MIR_CONST)
                return 0;
            member_offset += index->immediate * definition->immediate;
            definition = mir_definition(definition->src1);
            continue;
        }
        break;
    }
    if (definition == NULL || definition->opcode != MIR_ADDRESS ||
        !mir_scalar_memory_location(definition, &memory_type,
                                    &memory_storage, &memory_offset))
        return 0;

    out->root = definition;
    out->storage = memory_storage;
    out->offset = member_offset + memory_offset;
    strncpy(out->base_name, definition->name, sizeof(out->base_name) - 1);
    out->base_name[sizeof(out->base_name) - 1] = 0;
    return 1;
}

/* Resolve the narrow absolute-addressing shape already optimized by the
 * legacy AST backend: a global/extern object's address followed by constant
 * member offsets and/or fixed-stride constant indexes. Genuine external
 * references with a nonzero addend are excluded because Link-80 mis-relocates
 * EXTRN+offset. */
static int mir_resolve_constant_absolute_address(
    int value, const struct MirInsn **base_out, int *storage_out,
    long *offset_out)
{
    struct MirResolvedNamedAddress resolved;
    struct Sym *global;

    if (!mir_resolve_named_address(value, &resolved) ||
        (resolved.storage != SC_GLOBAL && resolved.storage != SC_EXTERN))
        return 0;

    global = find_global(resolved.base_name);
    if (resolved.storage == SC_EXTERN && resolved.offset != 0 &&
        (global == NULL || (global->needs_extrn && !global->is_defined)))
        return 0;

    *base_out = resolved.root;
    *storage_out = resolved.storage;
    *offset_out = resolved.offset;
    return 1;
}

int mir_constant_absolute_access_supported(const struct MirInsn *insn)
{
    const struct MirInsn *base;
    int storage;
    long offset;

    return insn != NULL &&
        (insn->opcode == MIR_LOAD_INDIRECT ||
         insn->opcode == MIR_STORE_INDIRECT) &&
        insn->bit_width == 0 &&
        (insn->memory_size == 1 || insn->memory_size == 2) &&
        mir_resolve_constant_absolute_address(
            insn->src1, &base, &storage, &offset);
}

/* T383 (mir-text-size-plan.md): true only when this value's own chain of
 * constant MEMBER_ADDRESS/INDEX_ADDRESS steps rooted at a global/extern
 * resolves to one compile-time absolute address, exposed for
 * mir_value_only_used_by_absolute_access's recursive base-liveness check
 * below and for direct emission-time materialization
 * (mir_emit_constant_absolute_address_value in dcc_mir_spilled_cfg.c). */
int mir_value_is_constant_absolute_address(int value)
{
    const struct MirInsn *base;
    int storage;
    long offset;

    return mir_resolve_constant_absolute_address(
        value, &base, &storage, &offset);
}

/* True only when every use of an address value is another constant member
 * step or a supported direct absolute load/store. This lets slot preparation
 * and emission remove the complete dead address chain, not just optimize the
 * final dereference while retaining its frame traffic.
 *
 * The spilled emitter rematerializes constant address consumers independently
 * of their bases. The homed emitter instead computes those addresses from
 * their homes, so it may retire a base only when all further uses qualify. */
int mir_value_only_used_by_absolute_access(
    int value, int (*access_supported)(const struct MirInsn *),
    int rematerializes_constant_addresses)
{
    int instruction;
    int found_use = 0;

    for (instruction = mir_next_use(value, -1); instruction >= 0;
         instruction = mir_next_use(value, instruction)) {
        const struct MirInsn *insn = &mir.insns[instruction];

        if (insn->src2 == value || mir_call_uses_value(insn, value))
            return 0;
        if (insn->src1 != value)
            continue;
        found_use = 1;
        if ((insn->opcode == MIR_MEMBER_ADDRESS ||
             insn->opcode == MIR_INDEX_ADDRESS) &&
            ((rematerializes_constant_addresses &&
              mir_value_is_constant_absolute_address(insn->dst)) ||
             mir_value_only_used_by_absolute_access(
                 insn->dst, access_supported,
                 rematerializes_constant_addresses)))
            continue;
        if (access_supported(insn))
            continue;
        return 0;
    }
    return found_use;
}

int mir_value_only_used_by_constant_absolute_address(int value)
{
    return mir_value_only_used_by_absolute_access(
        value, mir_constant_absolute_access_supported, 1);
}

int mir_prepare_constant_absolute_operand(
    MirStream *out, int value, char *operand, size_t operand_size)
{
    const struct MirInsn *base;
    struct Sym *global;
    const char *assembly_name;
    int storage;
    long offset;
    int written;

    if (!mir_resolve_constant_absolute_address(
            value, &base, &storage, &offset))
        return 0;
    global = find_global(base->name);
    assembly_name = asm_name_for(
        global != NULL ? sym_asm_name(global)
                       : mir_declared_link_name(base->name));
    if (storage == SC_EXTERN && mir_extrn_should_emit(global))
        mir_stream_printf(out, "\textrn %s\n", assembly_name);
    written = offset == 0
        ? snprintf(operand, operand_size, "%s", assembly_name)
        : snprintf(operand, operand_size, "%s%+ld", assembly_name, offset);
    return written >= 0 && (size_t)written < operand_size;
}

void mir_emit_prologue(MirStream *out)
{
    mir_stream_puts("\tpush ix\n\tld ix,0\n\tadd ix,sp\n", out);
    if (opt_stack_check)
        mir_emit_runtime_call(out, "__stchk");
}

void mir_emit_iy_prologue(MirStream *out)
{
    mir_stream_puts("\tpush iy\n", out);
    mir_emit_prologue(out);
}

int mir_emit_load_param(MirStream *out, const struct MirInsn *param)
{
    const struct MirObject *object;

    if (param == NULL || param->opcode != MIR_PARAM || param->object < 0 ||
        param->object >= mir.object_count)
        return 0;
    object = &mir.objects[param->object];
    if (object->storage != SC_PARAM || type_size(object->type) != 2)
        return 0;
    mir_stream_printf(out, "\tld l,(ix%+d)\n", object->offset);
    mir_stream_printf(out, "\tld h,(ix%+d)\n", object->offset + 1);
    return 1;
}

int mir_emit_load_param_de(MirStream *out, const struct MirInsn *param)
{
    const struct MirObject *object;

    if (param == NULL || param->opcode != MIR_PARAM || param->object < 0 ||
        param->object >= mir.object_count)
        return 0;
    object = &mir.objects[param->object];
    if (object->storage != SC_PARAM || type_size(object->type) != 2)
        return 0;
    mir_stream_printf(out, "\tld e,(ix%+d)\n", object->offset);
    mir_stream_printf(out, "\tld d,(ix%+d)\n", object->offset + 1);
    return 1;
}

/* Item T57 (mir-text-size-plan.md): wide (4-byte, `long`) counterpart of
 * mir_emit_load_param/_de for mir_try_emit_comparison_branch - that
 * selector's whole-function shape only ever needs a parameter's value
 * loaded straight from its own fixed ix-relative home (no slot, no
 * general value-forwarding machinery), exactly like the narrow case,
 * just twice as wide. Mirrors mir_param_value_is_direct's wide-load
 * ascending offset convention (offset/offset+1 = low word into HL,
 * offset+2/offset+3 = high word into DE) rather than the descending
 * backend-slot convention used elsewhere. Returns 0 (declining to
 * emit anything) when the fixed ix-relative offset does not fit in a
 * single signed byte, so the caller can fall back cleanly instead of
 * emitting a wrong or oversized load. */
int mir_emit_load_param_wide(MirStream *out, const struct MirInsn *param)
{
    const struct MirObject *object;

    if (param == NULL || param->opcode != MIR_PARAM || param->object < 0 ||
        param->object >= mir.object_count)
        return 0;
    object = &mir.objects[param->object];
    if (object->storage != SC_PARAM || type_size(object->type) != 4)
        return 0;
    if (object->offset < -128 || object->offset + 3 > 127)
        return 0;
    mir_stream_printf(out, "\tld l,(ix%+d)\n\tld h,(ix%+d)\n",
            object->offset, object->offset + 1);
    mir_stream_printf(out, "\tld e,(ix%+d)\n\tld d,(ix%+d)\n",
            object->offset + 2, object->offset + 3);
    return 1;
}

/* Recognize VALUE as one parameter plus a constant. PARAM is NULL for a pure
 * constant. This is intentionally not a general expression selector; it is a
 * proof that promoted local temporaries can disappear end-to-end before the
 * backend grows arbitrary register/stack expression handling. */
int mir_affine_value(int value, const struct MirInsn **parameter,
                            long *constant, int depth)
{
    const struct MirInsn *definition;
    const struct MirInsn *left_parameter;
    const struct MirInsn *right_parameter;
    long left_constant;
    long right_constant;

    if (depth > 64)
        return 0;
    definition = mir_definition(value);
    if (definition == NULL)
        return 0;
    if (definition->opcode == MIR_PARAM) {
        *parameter = definition;
        *constant = 0;
        return 1;
    }
    if (definition->opcode == MIR_CONST) {
        *parameter = NULL;
        *constant = definition->immediate;
        return 1;
    }
    if (definition->opcode != MIR_BINARY ||
        (definition->immediate != '+' && definition->immediate != '-'))
        return 0;
    if (!mir_affine_value(definition->src1, &left_parameter, &left_constant,
                          depth + 1) ||
        !mir_affine_value(definition->src2, &right_parameter, &right_constant,
                          depth + 1))
        return 0;
    if (definition->immediate == '+') {
        if (left_parameter != NULL && right_parameter != NULL)
            return 0;
        *parameter = left_parameter != NULL ? left_parameter : right_parameter;
        *constant = left_constant + right_constant;
        return 1;
    }
    /* PARAM-or-constant minus a parameter needs coefficient -1, outside the
     * first affine subset. */
    if (right_parameter != NULL)
        return 0;
    *parameter = left_parameter;
    *constant = left_constant - right_constant;
    return 1;
}

/* mir-text-size Item T21 (mir-text-size-plan.md): a signed 1-byte load's
 * sign extension into H was previously always done with a conditional
 * branch (`ld h,0 / bit 7,l / jp z,LN / dec h / LN:`, 8 bytes across a
 * taken/not-taken split), duplicated identically across five call sites
 * in dcc_mir_spilled_cfg.c and dcc_mir_emit_common.c. Legacy's own backend
 * instead uses the standard branchless Z80 idiom for this: `rlca` rotates
 * bit 7 into the carry flag (leaving L's own bits unmodified, since the
 * rotated copy lives in A, not L), then `sbc a,a` turns that carry into a
 * full 0x00/0xFF byte (A = A-A-carry = -carry) with no branch at all -
 * both smaller (4 bytes) and free of a taken-or-not-taken execution-path
 * split. Found via tests/tatof.c's chk_end(), which newly crossed the
 * text-size threshold as a side effect of Item T20's call-argument
 * rematerialization work and briefly regressed nopeep cycles by a few
 * dozen until this shared helper replaced the branchy sequence at every
 * call site. */
void mir_emit_signed_byte_extend(MirStream *out)
{
    mir_stream_puts("\tld a,l\n\trlca\n\tsbc a,a\n\tld h,a\n", out);
}

/* A sole, adjacent branch consumer (optionally through !) needs only a
 * bool byte or long integer's truth value. Defer the load across only the optional pure !.
 * Keep volatile/bitfield accesses and full-debug emission on their existing
 * paths; value consumers still receive canonical 0/1 representations. */
int mir_bool_branch_load_supported(int instruction)
{
    const struct MirInsn *load;
    const struct MirInsn *branch;
    int value;
    int type, storage, offset;

    if (opt_debug || instruction < 0 || instruction + 1 >= mir.count)
        return 0;
    load = &mir.insns[instruction];
    branch = &mir.insns[instruction + 1];
    value = load->dst;
    if (branch->opcode == MIR_UNARY && branch->immediate == '!' &&
        branch->src1 == value && mir_value_use_count(branch->dst) == 1 &&
        instruction + 2 < mir.count) {
        value = branch->dst;
        branch = &mir.insns[instruction + 2];
    }
    if (load->opcode != MIR_LOAD ||
        (!type_is_bool(load->type) && !type_is_long(load->type)) ||
        load->memory_flags != 0 || load->bit_width != 0 ||
        mir_value_use_count(load->dst) != 1 ||
        branch->opcode != MIR_BRANCH_FALSE || branch->src1 != value ||
        !mir_scalar_memory_location(load, &type, &storage, &offset) ||
        (!type_is_bool(type) && !type_is_long(type)))
        return 0;
    /* Parameter offsets can include a selector-specific saved-IY bias. */
    return storage == SC_GLOBAL || storage == SC_EXTERN ||
        (storage == SC_LOCAL && offset >= -128 &&
         offset + type_size(type) - 1 <= 127);
}

void mir_emit_truth_branch_load(MirStream *out, int instruction, int preserve_hl)
{
    const struct MirInsn *load = &mir.insns[instruction];
    int type, storage, offset;
    int byte;

    if (!mir_scalar_memory_location(load, &type, &storage, &offset))
        fatal("missing bool branch load location");
    if (storage == SC_GLOBAL || storage == SC_EXTERN) {
        struct Sym *global = find_global(load->name);
        const char *name = asm_name_for(global != NULL
            ? sym_asm_name(global) : mir_declared_link_name(load->name));

        if ((storage == SC_EXTERN || (global != NULL && global->needs_extrn)) &&
            mir_extrn_should_emit(global))
            mir_stream_printf(out, "\textrn %s\n", name);
        if (type_size(type) == 4) {
            /* Keep the original helper's A/flags-only clobber contract for
             * homed candidates; POP does not disturb the accumulated Z flag. */
            if (preserve_hl)
                mir_stream_puts("\tpush hl\n", out);
            mir_stream_printf(out, "\tld hl,%s\n\tld a,(hl)\n", name);
            for (byte = 1; byte < 4; ++byte)
                mir_stream_puts("\tinc hl\n\tor (hl)\n", out);
            if (preserve_hl)
                mir_stream_puts("\tpop hl\n", out);
            return;
        }
        mir_stream_printf(out, "\tld a,(%s)\n", name);
    } else {
        mir_stream_printf(out, "\tld a,(ix%+d)\n", offset);
        for (byte = 1; byte < type_size(type); ++byte)
            mir_stream_printf(out, "\tor (ix%+d)\n", offset + byte);
    }
    mir_stream_puts("\tor a\n", out);
}

void mir_emit_bool_branch_load(MirStream *out, int instruction)
{
    mir_emit_truth_branch_load(out, instruction, 1);
}

/* Test a scalar already loaded into HL. Byte arithmetic can leave carry or
 * sign debris in H; a truth test must use the stored byte value without
 * inserting a conversion into the MIR increment/store pattern. */
void mir_emit_scalar_truth_test(MirStream *out, int value)
{
    const struct MirInsn *definition = mir_definition(value);

    /* Keep the established word-test pattern for canonical byte values:
     * the peephole optimizer folds their sign extension and test together. */
    if (definition != NULL && type_size(definition->type) == 1 &&
        !mir_value_is_normalized_byte(value, definition->type, 0))
        mir_stream_puts("\tld a,l\n\tor a\n", out);
    else
        mir_stream_puts("\tld a,h\n\tor l\n", out);
}

static int mir_byte_arithmetic_result_needs_normalization(
    const struct MirInsn *insn)
{
    int i;

    if (type_size(insn->type) != 1 ||
        (insn->immediate != '+' && insn->immediate != '-') ||
        insn->narrowed_for_counter_update)
        return 0;
    for (i = mir_next_use(insn->dst, -1); i >= 0;
         i = mir_next_use(insn->dst, i)) {
        const struct MirInsn *use = &mir.insns[i];
        if (use->opcode == MIR_BRANCH_FALSE ||
            (use->opcode == MIR_STORE && type_size(use->type) == 1) ||
            (use->opcode == MIR_STORE_INDIRECT &&
             use->src1 != insn->dst && type_size(use->type) == 1))
            continue;
        /* A real integer conversion establishes the byte representation
         * itself. Same-type casts may be elided; bool/float conversions
         * require a canonical input before testing or converting it. */
        if (use->opcode == MIR_UNARY && use->immediate == 0 &&
            use->type != 0 && use->type != insn->type &&
            !type_is_bool(use->type) && !type_is_float(use->type))
            continue;
        return 1;
    }
    return 0;
}

int mir_binary_is_byte_unit_update(const struct MirInsn *insn)
{
    const struct MirInsn *right;
    int instruction;

    if (insn == NULL || type_size(insn->type) != 1 ||
        (insn->immediate != '+' && insn->immediate != '-'))
        return 0;
    /* The low-byte update is destructive. Keep the generic path when a
     * postfix expression still needs the original value afterward. */
    instruction = (int)(insn - mir.insns);
    if (mir_value_live_out_of_instruction(insn->src1, instruction))
        return 0;
    right = mir_definition(insn->src2);
    return right != NULL && right->opcode == MIR_CONST &&
           (right->immediate & 0xffffL) == 1 &&
           mir_byte_arithmetic_result_needs_normalization(insn);
}

/* Preserve increment/store fusion and avoid extending a byte whose only
 * consumers already discard the high byte. Other uses (including PHIs and
 * register homes) need the canonical value before it is forwarded. A direct
 * inc/dec of L preserves an already-normalized unsigned high byte, so that
 * case needs no repair either. */
void mir_emit_byte_arithmetic_result(MirStream *out,
                                     const struct MirInsn *insn,
                                     int high_byte_preserved)
{
    if (!mir_byte_arithmetic_result_needs_normalization(insn))
        return;
    if (high_byte_preserved && (insn->type & TYPE_UNSIGNED) != 0 &&
        mir_value_is_normalized_byte(insn->src1, insn->type, 0))
        return;
    mir_emit_cast(out, TYPE_INT, insn->type);
}

/* Compare a captured word in HL with an immediate without destroying DE
 * or flipping HL's sign bit. The result is a normalized int in HL. */
int mir_emit_scalar_immediate_compare(MirStream *out, int op, int type, long value)
{
    unsigned long bound = (unsigned long)value & 65535UL;
    int unsign = mir_type_uses_unsigned_comparison(type), done, different;
    if (opt_debug || type_size(type)!=2 || type_is_float(type) || !is_cmp_op(op)) return 0;
    if (op=='>' || op==TOK_LE) {
        if (bound==(unsign?65535UL:32767UL)) {
            mir_stream_printf(out,"\tld hl,%d\n",op==TOK_LE); return 1;
        }
        bound=(bound+1)&65535UL; op=op=='>'?TOK_GE:'<';
    }
    if (unsign && (op=='<' || op==TOK_GE) && bound==0) {
        mir_stream_printf(out,"\tld hl,%d\n",op==TOK_GE); return 1;
    }
    if (unsign && bound==1 && (op=='<' || op==TOK_GE)) {
        op=op=='<'?TOK_EQ:TOK_NE; bound=0;
    }
    if (op==TOK_EQ || op==TOK_NE) {
        if (bound==0) mir_stream_puts("\tld a,h\n\tor l\n",out);
        else {
            different=new_label();
            mir_stream_printf(out,"\tld a,h\n\tcp %lu\n\tjr nz,L%d\n\tld a,l\n\tcp %lu\nL%d:\n",bound>>8,different,bound&255UL,different);
        }
        done=new_label();
        mir_stream_printf(out,"\tld hl,0\n\tjr %s,L%d\n\tinc l\nL%d:\n",op==TOK_EQ?"nz":"z",done,done);
    } else {
        if (!unsign && bound==0) mir_stream_puts("\tld a,h\n\trlca\n",out);
        else if ((bound&255UL)==0) {
            mir_stream_puts("\tld a,h\n",out);
            if (!unsign) mir_stream_puts("\txor 128\n",out);
            mir_stream_printf(out,"\tcp %lu\n",(bound>>8)^(unsign?0UL:128UL));
        } else {
            mir_stream_printf(out,"\tld a,l\n\tsub %lu\n\tld a,h\n",bound&255UL);
            if (!unsign) mir_stream_puts("\trla\n\tccf\n\trra\n",out);
            mir_stream_printf(out,"\tsbc a,%lu\n",(bound>>8)^(unsign?0UL:128UL));
        }
        if(op==TOK_GE) mir_stream_puts("\tccf\n",out);
        mir_stream_puts("\tld hl,0\n\trl l\n",out);
    }
    return 1;
}

void mir_emit_scalar_compare(MirStream *out, int operation, int is_unsigned)
{
    int true_label = new_label();
    int end_label = new_label();

    if (operation == '>' || operation == TOK_LE) {
        mir_stream_puts("\tex de,hl\n", out);
        operation = operation == '>' ? '<' : TOK_GE;
    }
    if (!is_unsigned && operation != TOK_EQ && operation != TOK_NE)
        mir_stream_puts("\tld a,h\n\txor 128\n\tld h,a\n"
              "\tld a,d\n\txor 128\n\tld d,a\n", out);
    mir_stream_puts("\tor a\n\tsbc hl,de\n\tld hl,0\n", out);
    if (operation == TOK_EQ)
        mir_stream_printf(out, "\tjp z, L%d\n", true_label);
    else if (operation == TOK_NE)
        mir_stream_printf(out, "\tjp nz, L%d\n", true_label);
    else if (operation == '<')
        mir_stream_printf(out, "\tjp c, L%d\n", true_label);
    else
        mir_stream_printf(out, "\tjp nc, L%d\n", true_label);
    mir_stream_printf(out, "\tjp L%d\nL%d:\n\tinc l\nL%d:\n",
            end_label, true_label, end_label);
}

int mir_type_uses_unsigned_comparison(int type)
{
    return (type & TYPE_UNSIGNED) != 0 || type_ptr_depth(type) > 0;
}

void mir_emit_scalar_compare_biased_right(MirStream *out, int operation)
{
    int true_label = new_label();
    int end_label = new_label();

    mir_stream_puts("\tld a,h\n\txor 128\n\tld h,a\n"
          "\tsbc hl,de\n\tld hl,0\n", out);
    if (operation == '<')
        mir_stream_printf(out, "\tjp c, L%d\n", true_label);
    else
        mir_stream_printf(out, "\tjp nc, L%d\n", true_label);
    mir_stream_printf(out, "\tjp L%d\nL%d:\n\tinc l\nL%d:\n",
            end_label, true_label, end_label);
}

/* Counts are proven to be in [0,15] by the caller. Once eight bits have
 * shifted out, only one original byte contributes to the result. */
void mir_emit_scalar_shift_by_constant(MirStream *out, int operation,
                                       int is_unsigned, long count)
{
    long i;

    if (count == 0)
        return;
    if (count >= 8) {
        if (operation == TOK_SHL) {
            if (count == 8)
                mir_stream_puts("\tld h,l\n\tld l,0\n", out);
            else {
                mir_stream_puts("\tld a,l\n", out);
                for (i = 8; i < count; ++i)
                    mir_stream_puts("\tadd a,a\n", out);
                mir_stream_puts("\tld h,a\n\tld l,0\n", out);
            }
        } else if (count == 15 && !is_unsigned) {
            mir_stream_puts("\tld a,h\n\trlca\n\tsbc a,a\n\tld l,a\n\tld h,a\n", out);
        } else if (count >= 12 && is_unsigned) {
            mir_stream_puts("\tld a,h\n", out);
            for (i = count; i < 16; ++i)
                mir_stream_puts("\trlca\n", out);
            mir_stream_printf(out, "\tand %u\n\tld l,a\n\tld h,0\n",
                    0xffU >> (count - 8));
        } else {
            mir_stream_puts("\tld l,h\n", out);
            if (is_unsigned)
                mir_stream_puts("\tld h,0\n", out);
            for (i = 8; i < count; ++i)
                mir_stream_puts(is_unsigned ? "\tsrl l\n" : "\tsra l\n", out);
            if (!is_unsigned)
                mir_emit_signed_byte_extend(out);
        }
        return;
    }
    for (i = 0; i < count; ++i) {
        if (operation == TOK_SHL)
            mir_stream_puts("\tadd hl,hl\n", out);
        else if (is_unsigned)
            mir_stream_puts("\tsrl h\n\trr l\n", out);
        else
            mir_stream_puts("\tsra h\n\trr l\n", out);
    }
}

int mir_emit_scalar_bit_window(MirStream *out, const struct MirInsn *insn,
                               long count)
{
    int demand;
    long i;

    if (opt_debug || insn->opcode != MIR_BINARY ||
        insn->immediate != TOK_SHR || count < 1 || count > 7 ||
        type_size(insn->type) != 2 || type_is_float(insn->type) ||
        type_ptr_depth(insn->type) != 0 ||
        type_size(insn->secondary_offset) != 2 ||
        type_is_float(insn->secondary_offset) ||
        type_ptr_depth(insn->secondary_offset) != 0)
        return 0;
    demand = count < 4 ? 0 : mir_value_low_bit_demand(insn->dst);
    if (demand <= 0 || demand > 8) {
        if (!mir_value_has_unsigned_byte_range(insn->src1, 0))
            return 0;
        /* The high byte is 0 and stays 0. */
        for (i = 0; i < count; ++i)
            mir_stream_puts("\tsrl l\n", out);
        return 1;
    }
    /* The low byte of x >> n is the high byte of x << (8 - n).
     * Higher result bits are unobserved, including signed fill bits. */
    for (i = count; i < 8; ++i)
        mir_stream_puts("\tadd hl,hl\n", out);
    mir_stream_puts("\tld l,h\n\tld h,0\n", out);
    return 1;
}

void mir_emit_scalar_shift(MirStream *out, const struct MirInsn *insn)
{
    const struct MirInsn *count_definition = mir_definition(insn->src2);
    int operation = (int)insn->immediate;
    int is_unsigned = (insn->secondary_offset & TYPE_UNSIGNED) != 0;
    int loop_label;
    int end_label;

    if (count_definition != NULL && count_definition->opcode == MIR_CONST) {
        long count = count_definition->immediate & 0xffffL;
        if (count < 16) {
            if (mir_emit_scalar_bit_window(out, insn, count))
                return;
            mir_emit_scalar_shift_by_constant(out, operation, is_unsigned,
                                              count);
            return;
        }
    }
    loop_label = new_label();
    end_label = new_label();
    mir_stream_puts("\tld b,e\n\tld a,b\n\tor a\n", out);
    mir_stream_printf(out, "\tjp z, L%d\nL%d:\n", end_label, loop_label);
    if (operation == TOK_SHL)
        mir_stream_puts("\tadd hl,hl\n", out);
    else if (is_unsigned)
        mir_stream_puts("\tsrl h\n\trr l\n", out);
    else
        mir_stream_puts("\tsra h\n\trr l\n", out);
    mir_stream_printf(out, "\tdjnz L%d\nL%d:\n", loop_label, end_label);
}

static int mir_scalar_dag_type_is_emittable(int type)
{
    int width = type_size(type);

    return width >= 1 && width <= 2 &&
           type_ptr_depth(type) == 0 &&
           !type_is_float(type) && !type_is_struct_object(type);
}

static int mir_scalar_parameter_is_emittable(
    const struct MirInsn *definition)
{
    const struct MirObject *object;
    long offset;
    int width;

    if (definition->object < 0 || definition->object >= mir.object_count)
        return 0;
    object = &mir.objects[definition->object];
    if (object->storage != SC_PARAM ||
        object->type != definition->type ||
        !mir_scalar_dag_type_is_emittable(object->type))
        return 0;
    offset = object->offset;
    width = type_size(object->type);
    return offset >= -128 && offset + width - 1 <= 127;
}

static int mir_scalar_value_is_emittable(int value, int depth)
{
    const struct MirInsn *definition;

    if (depth > 256)
        return 0;
    definition = mir_definition(value);
    if (definition == NULL ||
        !mir_scalar_dag_type_is_emittable(definition->type))
        return 0;
    switch (definition->opcode) {
    case MIR_PARAM:
        return mir_scalar_parameter_is_emittable(definition);
    case MIR_CONST:
        return 1;
    case MIR_UNARY:
        if (definition->immediate != 0 && definition->immediate != '+' &&
            definition->immediate != '-' && definition->immediate != '~' &&
            definition->immediate != '!')
            return 0;
        return mir_scalar_value_is_emittable(
            definition->src1, depth + 1);
    case MIR_BINARY:
        switch ((int)definition->immediate) {
        case '+': case '-': case '&': case '|': case '^': case '*':
        case '/': case '%':
        case TOK_EQ: case TOK_NE: case '<': case '>': case TOK_LE: case TOK_GE:
        case TOK_SHL: case TOK_SHR:
            break;
        default:
            return 0;
        }
        if (!mir_scalar_dag_type_is_emittable(
                definition->secondary_offset))
            return 0;
        return mir_scalar_value_is_emittable(
                   definition->src1, depth + 1) &&
               mir_scalar_value_is_emittable(
                   definition->src2, depth + 1);
    default:
        return 0;
    }
}

static int mir_emit_scalar_value(MirStream *out, int value, int depth)
{
    const struct MirInsn *definition;
    const struct MirObject *object;
    int false_label;
    int end_label;

    if (depth > 256)
        return 0;
    definition = mir_definition(value);
    if (definition == NULL || type_size(definition->type) > 2)
        return 0;
    switch (definition->opcode) {
    case MIR_PARAM:
        if (!mir_scalar_parameter_is_emittable(definition))
            return 0;
        object = &mir.objects[definition->object];
        if (type_size(object->type) == 1) {
            mir_stream_printf(out, "\tld l,(ix%+d)\n", object->offset);
            if (type_is_bool(object->type)) {
                end_label = new_label();
                mir_stream_puts("\tld a,l\n\tor a\n\tld hl,0\n", out);
                mir_stream_printf(out, "\tjp z, L%d\n\tinc hl\nL%d:\n",
                        end_label, end_label);
            } else if ((object->type & TYPE_UNSIGNED) != 0)
                mir_stream_puts("\tld h,0\n", out);
            else
                mir_emit_signed_byte_extend(out);
        } else {
            mir_stream_printf(out, "\tld l,(ix%+d)\n", object->offset);
            mir_stream_printf(out, "\tld h,(ix%+d)\n", object->offset + 1);
        }
        return 1;
    case MIR_CONST:
        mir_stream_printf(out, "\tld hl,%ld\n", definition->immediate & 0xffffL);
        return 1;
    case MIR_UNARY:
        if (!mir_emit_scalar_value(out, definition->src1, depth + 1))
            return 0;
        if (definition->immediate == 0) {
            const struct MirInsn *source =
                mir_definition(definition->src1);

            if (mir_byte_cast_needs_no_extension(definition))
                return 1;
            return source != NULL &&
                   mir_emit_cast(out, source->type, definition->type);
        }
        if (definition->immediate == '+')
            return 1;
        if (definition->immediate == '-') {
            mir_stream_puts("\txor a\n\tsub l\n\tld l,a\n\tsbc a,a\n\tsub h\n\tld h,a\n", out);
            return 1;
        }
        if (definition->immediate == '~') {
            mir_stream_puts("\tld a,l\n\tcpl\n\tld l,a\n\tld a,h\n\tcpl\n\tld h,a\n", out);
            return 1;
        }
        if (definition->immediate == '!') {
            false_label = new_label();
            end_label = new_label();
            mir_stream_puts("\tld a,h\n\tor l\n\tld hl,0\n", out);
            mir_stream_printf(out, "\tjp nz, L%d\n\tinc hl\nL%d:\n", false_label,
                    false_label);
            (void)end_label;
            return 1;
        }
        return 0;
    case MIR_BINARY:
        if (!mir_emit_scalar_value(out, definition->src1, depth + 1))
            return 0;
        mir_stream_puts("\tpush hl\n", out);
        if (!mir_emit_scalar_value(out, definition->src2, depth + 1))
            return 0;
        mir_stream_puts("\tex de,hl\n\tpop hl\n", out);
        switch ((int)definition->immediate) {
        case '+': mir_stream_puts("\tadd hl,de\n", out); return 1;
        case '-': mir_stream_puts("\tor a\n\tsbc hl,de\n", out); return 1;
        case '&':
            {
                /* Item T48 (mir-text-size-plan.md): `int_expr &
                 * <compile-time constant>` mirrors legacy's
                 * emit_and_hl_const via the shared
                 * mir_emit_word_and_constant helper (Item T47) - a byte
                 * that is all-ones in the mask is left untouched, an
                 * all-zero byte collapses to a single immediate load,
                 * only a genuinely mixed byte needs a real `and`. The
                 * shared prologue above still unconditionally evaluates
                 * src2 (the constant) and pushes/pops it through DE -
                 * that redundant materialization is the same
                 * deliberately deferred residual already documented for
                 * the spilled-cfg selector's Items T44-T47, left as-is
                 * here for the same reason (blast radius). */
                const struct MirInsn *right_definition =
                    mir_definition(definition->src2);
                if (right_definition != NULL &&
                    right_definition->opcode == MIR_CONST) {
                    mir_emit_word_and_constant(
                        out, 'h', 'l',
                        (unsigned int)(right_definition->immediate & 0xffffL));
                    return 1;
                }
            }
            mir_stream_puts("\tld a,h\n\tand d\n\tld h,a\n\tld a,l\n\tand e\n\tld l,a\n", out);
            return 1;
        case '|':
            mir_stream_puts("\tld a,h\n\tor d\n\tld h,a\n\tld a,l\n\tor e\n\tld l,a\n", out);
            return 1;
        case '^':
            mir_stream_puts("\tld a,h\n\txor d\n\tld h,a\n\tld a,l\n\txor e\n\tld l,a\n", out);
            return 1;
        case '*':
            mir_emit_runtime_call(out, "__mulu");
            return 1;
        case '/':
            {
                /* Unsigned division by a compile-time power of two uses a
                 * logical shift instead of __divu. Signed division is
                 * intentionally left alone: a plain
                 * right-shift is not equivalent to signed division's
                 * round-toward-zero for negative dividends. */
                const struct MirInsn *right_definition =
                    mir_definition(definition->src2);
                if ((definition->type & TYPE_UNSIGNED) != 0 &&
                    right_definition != NULL &&
                    right_definition->opcode == MIR_CONST) {
                    int shift = mir_ulong_log2_pow2(
                        (unsigned long)right_definition->immediate & 0xffffUL);
                    if (shift >= 0) {
                        mir_emit_scalar_shift_by_constant(out, TOK_SHR, 1,
                                                          shift);
                        return 1;
                    }
                }
            }
            mir_emit_runtime_call(
                out, (definition->type & TYPE_UNSIGNED) != 0 ? "__divu" : "__divs");
            return 1;
        case '%':
            {
                /* Item T49: unsigned `int_expr % <compile-time power-of-2
                 * constant>` mirrors legacy's fast path in the same
                 * function - `emit_and_hl_const(divisor - 1)` instead of
                 * a __modu runtime call, reusing Item T47/T48's
                 * mir_emit_word_and_constant helper. */
                const struct MirInsn *right_definition =
                    mir_definition(definition->src2);
                if ((definition->type & TYPE_UNSIGNED) != 0 &&
                    right_definition != NULL &&
                    right_definition->opcode == MIR_CONST) {
                    unsigned long divisor =
                        (unsigned long)right_definition->immediate & 0xffffUL;
                    if (mir_ulong_log2_pow2(divisor) >= 0) {
                        mir_emit_word_and_constant(
                            out, 'h', 'l',
                            (unsigned int)((divisor - 1) & 0xffffUL));
                        return 1;
                    }
                }
            }
            mir_emit_runtime_call(
                out, (definition->type & TYPE_UNSIGNED) != 0 ? "__modu" : "__mods");
            return 1;
        case TOK_EQ: case TOK_NE: case '<': case '>': case TOK_LE: case TOK_GE:
            mir_emit_scalar_compare(out, (int)definition->immediate,
                                    (definition->secondary_offset &
                                     TYPE_UNSIGNED) != 0);
            return 1;
        case TOK_SHL: case TOK_SHR:
            {
                mir_emit_scalar_shift(out, definition);
            }
            return 1;
        default:
            return 0;
        }
    default:
        return 0;
    }
}

/* A byte return observes only the low eight bits of these pure integer DAGs.
 * Read parameter byte slices directly instead of constructing unused words.
 * No loads, stores, calls, control flow, bool conversions, or pointers are
 * admitted, so evaluation can neither duplicate nor drop observable effects. */
static int mir_byte_dag_parameter(int value, int byte, int depth)
{
    const struct MirInsn *d = mir_definition(value);
    const struct MirInsn *constant;
    const struct MirObject *object;
    int source_size;

    if (depth > 32 || d == NULL || byte < 0 ||
        type_ptr_depth(d->type) != 0 || type_is_bool(d->type) ||
        type_is_float(d->type) || type_is_struct_object(d->type))
        return -1;
    if (d->opcode == MIR_PARAM && d->object >= 0 &&
        d->object < mir.object_count && byte < type_size(d->type)) {
        object = &mir.objects[d->object];
        if (object->storage == SC_PARAM && object->type == d->type &&
            object->offset >= 4 && object->offset + byte < 128)
            return object->offset - 2 + byte;
    }
    if (d->opcode == MIR_UNARY &&
        (d->immediate == 0 || d->immediate == '+')) {
        const struct MirInsn *source = mir_definition(d->src1);
        if (source == NULL)
            return -1;
        source_size = type_size(source->type);
        if (byte < source_size && byte < type_size(d->type))
            return mir_byte_dag_parameter(d->src1, byte, depth + 1);
    }
    if (d->opcode == MIR_BINARY && d->immediate == '&') {
        constant = mir_definition(d->src2);
        if (constant != NULL && constant->opcode == MIR_CONST &&
            (((unsigned long)constant->immediate >> (8 * byte)) & 255UL) == 255UL)
            return mir_byte_dag_parameter(d->src1, byte, depth + 1);
    }
    if (d->opcode == MIR_BINARY && d->immediate == TOK_SHR &&
        type_size(d->secondary_offset) == 2 && byte == 0) {
        constant = mir_definition(d->src2);
        if (constant != NULL && constant->opcode == MIR_CONST &&
            constant->immediate == 8)
            return mir_byte_dag_parameter(d->src1, 1, depth + 1);
    }
    return -1;
}

/* A-only operations preserve the address of the last parameter byte read.
 * Recover that address only through constant RHS arithmetic; other DAG
 * shapes retain the ordinary SP-relative reload. */
static int mir_byte_dag_last_parameter(int value,int depth)
{
    const struct MirInsn *d=mir_definition(value),*right;
    int offset=mir_byte_dag_parameter(value,0,0);
    if(offset>=0)return offset;
    if(depth>32 || d==NULL)return -1;
    if(d->opcode==MIR_UNARY && (d->immediate==0 || d->immediate=='+'))
        return mir_byte_dag_last_parameter(d->src1,depth+1);
    if(d->opcode!=MIR_BINARY)return -1;
    right=mir_definition(d->src2);
    if(right!=NULL && right->opcode==MIR_CONST &&
       (d->immediate=='+' || d->immediate=='-' || d->immediate=='*' ||
        d->immediate=='&' || d->immediate=='|' || d->immediate=='^'))
        return mir_byte_dag_last_parameter(d->src1,depth+1);
    if(d->immediate=='*') {
        const struct MirInsn *left=mir_definition(d->src1);
        if(left!=NULL && left->opcode==MIR_CONST)
            return mir_byte_dag_last_parameter(d->src2,depth+1);
    }
    return -1;
}

/* out == NULL performs bounded validation before any text is emitted. */
static int mir_emit_byte_dag(MirStream *out, int value, int stack_bytes,
                             int depth, int *budget)
{
    const struct MirInsn *d = mir_definition(value);
    const struct MirInsn *right;
    const char *op;
    int offset;
    int left_value,right_value;
    int left_offset;
    unsigned int immediate;

    if (--*budget < 0 || depth > 32 || d == NULL ||
        type_size(d->type) > 2 || type_ptr_depth(d->type) != 0 ||
        type_is_bool(d->type) || type_is_float(d->type) ||
        type_is_struct_object(d->type))
        return 0;
    offset = mir_byte_dag_parameter(value, 0, 0);
    if (offset >= 0) {
        if (out != NULL)
            mir_stream_printf(out, "\tld hl,%d\n\tadd hl,sp\n\tld a,(hl)\n",
                              offset + stack_bytes);
        return 1;
    }
    if (d->opcode == MIR_CONST) {
        if (out != NULL)
            mir_stream_printf(out, "\tld a,%lu\n", (unsigned long)d->immediate & 255UL);
        return 1;
    }
    if (d->opcode == MIR_UNARY &&
        (d->immediate == 0 || d->immediate == '+'))
        return mir_emit_byte_dag(out, d->src1, stack_bytes, depth + 1, budget);
    if (d->opcode != MIR_BINARY ||
        (d->immediate != '&' && d->immediate != '|' && d->immediate != '^' &&
         d->immediate != '+' && d->immediate != '-' && d->immediate != '*'))
        return 0;
    left_value=d->src1;right_value=d->src2;
    right=mir_definition(right_value);
    if(d->immediate=='*' && (right==NULL || right->opcode!=MIR_CONST)) {
        right=mir_definition(left_value);
        if(right==NULL || right->opcode!=MIR_CONST)return 0;
        left_value=d->src2;right_value=d->src1;
    }
    op = d->immediate == '&' ? "and" : d->immediate == '|' ? "or" :
         d->immediate=='^'?"xor":d->immediate=='+'?"add a,":"sub";
    if (!mir_emit_byte_dag(out, left_value, stack_bytes, depth + 1, budget))
        return 0;
    if(d->immediate=='*') {
        unsigned multiplier=(unsigned)((unsigned long)right->immediate&255UL);
        int bit=7;
        if(out!=NULL) {
            if(multiplier==0)mir_stream_puts("\txor a\n",out);
            else {
                while(!(multiplier&(1U<<bit)))--bit;
                if(multiplier&(multiplier-1))mir_stream_puts("\tld c,a\n",out);
                while(bit-->0) {
                    mir_stream_puts("\tadd a,a\n",out);
                    if(multiplier&(1U<<bit))mir_stream_puts("\tadd a,c\n",out);
                }
            }
        }
        return 1;
    }
    if (right != NULL && right->opcode == MIR_CONST) {
        immediate = (unsigned int)((unsigned long)right->immediate & 255UL);
        if (out != NULL &&
            !((d->immediate == '&' && immediate == 255) ||
              (d->immediate != '&' && immediate == 0)))
            mir_stream_printf(out, "\t%s %u\n", op, immediate);
        return 1;
    }
    offset = mir_byte_dag_parameter(right_value, 0, 0);
    if (offset >= 0) {
        left_offset = mir_byte_dag_last_parameter(left_value, 0);
        if (out != NULL) {
            if (left_offset >= 0 && offset == left_offset + 1)
                mir_stream_puts("\tinc hl\n", out);
            else if (left_offset >= 0 && offset == left_offset - 1)
                mir_stream_puts("\tdec hl\n", out);
            else if (left_offset < 0 || offset != left_offset)
                mir_stream_printf(out, "\tld hl,%d\n\tadd hl,sp\n", offset + stack_bytes);
            mir_stream_printf(out, "\t%s (hl)\n", op);
        }
        return 1;
    }
    if (out != NULL)
        mir_stream_puts("\tpush af\n", out);
    if (!mir_emit_byte_dag(out, right_value, stack_bytes + 2, depth + 1, budget))
        return 0;
    if (out != NULL) {
        mir_stream_puts("\tld c,a\n\tpop af\n", out);
        mir_stream_printf(out, "\t%s c\n", op);
    }
    return 1;
}

int mir_try_emit_byte_return_dag(MirStream *out)
{
    const struct MirInsn *result = NULL;
    int i;
    int budget = 64;
    int bitwise = 0;

    if (type_size(mir.return_type) != 1 || type_ptr_depth(mir.return_type) != 0 ||
        type_is_bool(mir.return_type) || mir.is_variadic_function ||
        mir_cfg_block_count() != 1)
        return 0;
    for (i = 0; i < mir.count; ++i) {
        const struct MirInsn *d = &mir.insns[i];
        if (d->memory_flags & MIR_MEMORY_FLAG_VOLATILE)
            return 0;
        if (d->opcode == MIR_BINARY &&
            (d->immediate == '&' || d->immediate == '|' || d->immediate == '^' ||
             d->immediate == '+' || d->immediate == '-' || d->immediate == '*'))
            bitwise = 1;
        if (d->opcode == MIR_RETURN) {
            if (result != NULL)
                return 0;
            result = d;
        } else if (d->opcode != MIR_NOP && d->opcode != MIR_LABEL &&
                   d->opcode != MIR_PARAM && d->opcode != MIR_CONST &&
                   d->opcode != MIR_UNARY && d->opcode != MIR_BINARY)
            return 0;
    }
    /* Existing leaf loaders are better for constants and simple byte casts. */
    if (result == NULL || !bitwise ||
        mir_byte_dag_parameter(result->src1, 0, 0) >= 0 ||
        !mir_emit_byte_dag(NULL, result->src1, 0, 0, &budget))
        return 0;
    if (opt_stack_check)
        mir_emit_runtime_call(out, "__stchk");
    budget = 64;
    mir_emit_byte_dag(out, result->src1, 0, 0, &budget);
    mir_stream_puts("\tld l,a\n", out);
    if ((mir.return_type & TYPE_UNSIGNED) != 0)
        mir_stream_puts("\tld h,0\n", out);
    else
        mir_emit_signed_byte_extend(out);
    mir_stream_puts("\tret\n", out);
    return 1;
}

int mir_try_emit_scalar_dag(MirStream *out)
{
    const struct MirInsn *return_insn = NULL;
    int i;

    if ((mir.return_type & 15) != TYPE_INT ||
        !mir_scalar_dag_type_is_emittable(mir.return_type))
        return 0;
    for (i = 0; i < mir.count; ++i) {
        const struct MirInsn *insn = &mir.insns[i];
        if (insn->opcode == MIR_RETURN) {
            if (return_insn != NULL)
                return 0;
            return_insn = insn;
        } else if (insn->opcode != MIR_NOP && insn->opcode != MIR_LABEL &&
                   insn->opcode != MIR_PARAM && insn->opcode != MIR_CONST &&
                   insn->opcode != MIR_UNARY && insn->opcode != MIR_BINARY &&
                   !(insn->opcode == MIR_STORE && insn->object >= 0)) {
            return 0;
        }
    }
    if (return_insn == NULL || return_insn->src1 < 0)
        return 0;
    /* Reject the whole DAG before prologue text or labels become observable. */
    if (!mir_scalar_value_is_emittable(return_insn->src1, 0))
        return 0;
    mir_emit_prologue(out);
    if (!mir_emit_scalar_value(out, return_insn->src1, 0))
        return 0;
    mir_stream_puts("\tld sp,ix\n\tpop ix\n\tret\n", out);
    return 1;
}

int mir_home_uses_iy(void)
{
    int segment;
    int value;

    for (value = 0; value < mir.next_value; ++value)
        if (!mir_homed_parameter_has_byte_partition(value) &&
            (mir.allocation_colors[value] == MIR_COLOR_IY ||
            mir.allocation_colors[value] == MIR_COLOR_BC_IY))
            return 1;
    if (mir_regional_home_plan_is_active())
        for (segment = 0;
             segment < mir.regional_segment_count;
             ++segment)
            if (mir.regional_segments[segment].color == MIR_COLOR_IY ||
                mir.regional_segments[segment].color == MIR_COLOR_BC_IY)
                return 1;
    return 0;
}

int mir_homed_string_call_argument(int value)
{
    const struct MirInsn *definition = mir_definition(value);
    int uses = 0;
    int instruction;

    /* Argument zero is pushed last, so loading its label into HL cannot
     * clobber another argument waiting in an HL home. Larger CFGs remain
     * excluded after their newly admitted candidates regressed full-mode
     * performance despite improving the assembly-text proxy. */
    if (definition == NULL || definition->opcode != MIR_STRING_ADDRESS ||
        mir_cfg_block_count() >= 4)
        return 0;
    for (instruction = 0; instruction < mir.count; ++instruction) {
        const struct MirInsn *insn = &mir.insns[instruction];
        if (insn->src1 != value && insn->src2 != value)
            continue;
        if (insn->opcode != MIR_ARG || insn->src1 != value ||
            insn->immediate != 0)
            return 0;
        ++uses;
    }
    return uses == 1;
}

static int mir_home_spill_width(int value)
{
    const struct MirInsn *definition = mir_definition(value);

    return definition != NULL && type_size(definition->type) == 4 ? 4 : 2;
}

static int mir_home_is_byte_object(int value)
{
    const struct MirInsn *definition = mir_definition(value);

    /* Pooled scalar spill slots stay word-sized. Only a regional named
     * object home may use its value's true byte width. */
    return definition != NULL &&
           type_size(definition->type) == 1 &&
           mir_regional_object_home_offset(value, NULL);
}

static int mir_home_spill_slot_width(int spill)
{
    int value;
    int width = 0;

    for (value = 0; value < mir.next_value; ++value)
        if (mir.allocation_spills[value] == spill &&
            mir_home_spill_width(value) > width)
            width = mir_home_spill_width(value);
    return width;
}

int mir_home_spill_bytes(void)
{
    int bytes = 0;
    int spill;

    for (spill = 0; spill < mir.allocation_spill_count; ++spill) {
        int width = mir_home_spill_slot_width(spill);
        if (width != 0)
            bytes += width;
    }
    return bytes;
}

int mir_home_spill_offset(int value, int *offset)
{
    int spill;
    int bytes;
    int current;

    if (value < 0 || value >= mir.next_value ||
        mir.allocation_spills == NULL)
        return 0;
    if (mir_regional_object_home_offset(value, offset))
        return 1;
    spill = mir.allocation_spills[value];
    if (spill < 0)
        return 0;
    bytes = mir_effective_local_bytes();
    for (current = 0; current <= spill; ++current) {
        int width = mir_home_spill_slot_width(current);
        if (width == 0)
            return 0;
        bytes += width;
    }
    if (offset != NULL)
        *offset = -bytes;
    return 1;
}

static void mir_emit_byte_extension(MirStream *out, int color, int type);

static int mir_emit_lazy_parameter_to_color(MirStream *out, int value, int color)
{
    int offset;
    int type;

    if (!mir_lazy_parameter_offset(value, &offset, &type))
        return 0;
    if (mir_home_uses_iy())
        offset += 2;
    if (color == MIR_COLOR_HL) {
        mir_stream_printf(out, "\tld l,(ix%+d)\n", offset);
        if (type_size(type) == 2)
            mir_stream_printf(out, "\tld h,(ix%+d)\n", offset + 1);
    } else if (color == MIR_COLOR_DE) {
        mir_stream_printf(out, "\tld e,(ix%+d)\n", offset);
        if (type_size(type) == 2)
            mir_stream_printf(out, "\tld d,(ix%+d)\n", offset + 1);
    } else {
        return 0;
    }
    if (type_size(type) == 1)
        mir_emit_byte_extension(out, color, type);
    return 1;
}

static int mir_emit_regional_parameter_to_color(
    MirStream *out, int value, int color)
{
    int offset;
    int type;

    if (!mir_regional_parameter_location(value, &offset, &type))
        return 0;
    if (mir_home_uses_iy())
        offset += 2;
    if (color == MIR_COLOR_HL) {
        mir_stream_printf(out, "\tld l,(ix%+d)\n", offset);
        if (type_size(type) == 2)
            mir_stream_printf(out, "\tld h,(ix%+d)\n", offset + 1);
    } else if (color == MIR_COLOR_DE) {
        mir_stream_printf(out, "\tld e,(ix%+d)\n", offset);
        if (type_size(type) == 2)
            mir_stream_printf(out, "\tld d,(ix%+d)\n", offset + 1);
    } else {
        return 0;
    }
    if (type_size(type) == 1)
        mir_emit_byte_extension(out, color, type);
    return 1;
}

static int mir_emit_regional_address_to_hl(MirStream *out, int value)
{
    const struct MirInsn *definition = mir_definition(value);
    struct Sym *global;
    int memory_type;
    int memory_storage;
    int memory_offset;

    if (mir_regional_rematerialization_kind(value) !=
            MIR_REGIONAL_REMAT_ADDRESS ||
        definition == NULL ||
        !mir_scalar_memory_location(
            definition, &memory_type, &memory_storage,
            &memory_offset))
        return 0;
    /* See dcc_mir_spilled_cfg.c's mir_emit_named_address_root_to_hl for why
     * global must only be trusted once memory_storage itself confirms this
     * instruction is global/extern/a function. */
    if (memory_storage == SC_GLOBAL ||
        memory_storage == SC_EXTERN ||
        memory_storage == SC_FUNC) {
        global = find_global(definition->name);
        const char *assembly_name = asm_name_for(
            global != NULL ? sym_asm_name(global)
                           : mir_declared_link_name(definition->name));
        if ((memory_storage == SC_EXTERN ||
             (global != NULL && global->storage == SC_FUNC &&
              global->needs_extrn)) &&
            mir_extrn_should_emit(global))
            mir_stream_printf(out, "\textrn %s\n", assembly_name);
        mir_stream_printf(out, "\tld hl,%s\n", assembly_name);
        return 1;
    }
    if (memory_storage == SC_PARAM && mir_home_uses_iy())
        memory_offset += 2;
    if (memory_offset != 0) {
        int preserve_de =
            mir_de_home_live_in(mir_emit_instruction_index);

        /* dccpeep recognizes an escaping frame address only as the
         * unbroken "push ix / pop hl / ld de,N / add hl,de"; anything
         * between them lets it delete stores to that frame as dead. */
        if (preserve_de)
            mir_stream_puts("\tpush de\n", out);
        mir_stream_printf(out,
            "\tpush ix\n\tpop hl\n\tld de,%d\n\tadd hl,de\n",
            memory_offset);
        if (preserve_de)
            mir_stream_puts("\tpop de\n", out);
    } else {
        mir_stream_puts("\tpush ix\n\tpop hl\n", out);
    }
    return 1;
}

static int mir_emit_lazy_wide_parameter_to_hl_de(MirStream *out, int value)
{
    int offset;
    int type;

    if (!mir_lazy_parameter_offset(value, &offset, &type) ||
        type_size(type) != 4)
        return 0;
    if (mir_home_uses_iy())
        offset += 2;
    mir_stream_printf(out,
            "\tld l,(ix%+d)\n\tld h,(ix%+d)\n"
            "\tld e,(ix%+d)\n\tld d,(ix%+d)\n",
            offset, offset + 1, offset + 2, offset + 3);
    return 1;
}

static int mir_emit_lazy_wide_parameter_to_stack(MirStream *out, int value)
{
    int offset;
    int type;

    if (!mir_lazy_parameter_offset(value, &offset, &type) ||
        type_size(type) != 4)
        return 0;
    if (mir_home_uses_iy())
        offset += 2;
    mir_stream_puts("\texx\n", out);
    mir_stream_printf(out,
            "\tld c,(ix%+d)\n\tld b,(ix%+d)\n\tpush bc\n"
            "\tld c,(ix%+d)\n\tld b,(ix%+d)\n\tpush bc\n",
            offset + 2, offset + 3, offset, offset + 1);
    mir_stream_puts("\texx\n", out);
    return 1;
}

int mir_emit_home_to_hl(MirStream *out, int value)
{
    int offset;

    if (mir_regional_rematerialization_kind(value) ==
        MIR_REGIONAL_REMAT_PARAMETER)
        return mir_emit_regional_parameter_to_color(
            out, value, MIR_COLOR_HL);
    if (mir_regional_rematerialization_kind(value) ==
        MIR_REGIONAL_REMAT_ADDRESS)
        return mir_emit_regional_address_to_hl(out, value);
    if (mir_is_lazy_parameter(value))
        return mir_emit_lazy_parameter_to_color(out, value, MIR_COLOR_HL);
    switch (mir.allocation_colors[value]) {
    case MIR_COLOR_HL: return 1;
    case MIR_COLOR_DE: mir_stream_puts("\tpush de\n\tpop hl\n", out); return 1;
    case MIR_COLOR_BC: mir_stream_puts("\tld h,b\n\tld l,c\n", out); return 1;
    case MIR_COLOR_IY: mir_stream_puts("\tpush iy\n\tpop hl\n", out); return 1;
    default:
        if (!mir_home_spill_offset(value, &offset))
            return 0;
        mir_stream_printf(out, "\tld l,(ix%+d)\n", offset);
        if (mir_home_is_byte_object(value))
            mir_emit_byte_extension(
                out, MIR_COLOR_HL, mir_definition(value)->type);
        else
            mir_stream_printf(out, "\tld h,(ix%+d)\n", offset + 1);
        return 1;
    }
}

static int mir_emit_home_to_de(MirStream *out, int value)
{
    int offset;

    if (mir_regional_rematerialization_kind(value) ==
        MIR_REGIONAL_REMAT_PARAMETER)
        return mir_emit_regional_parameter_to_color(
            out, value, MIR_COLOR_DE);
    if (mir_regional_rematerialization_kind(value) ==
            MIR_REGIONAL_REMAT_ADDRESS) {
        mir_stream_puts("\tpush hl\n", out);
        if (!mir_emit_regional_address_to_hl(out, value))
            return 0;
        mir_stream_puts("\tex de,hl\n\tpop hl\n", out);
        return 1;
    }
    if (mir_is_lazy_parameter(value))
        return mir_emit_lazy_parameter_to_color(out, value, MIR_COLOR_DE);
    switch (mir.allocation_colors[value]) {
    case MIR_COLOR_DE: return 1;
    case MIR_COLOR_BC: mir_stream_puts("\tld d,b\n\tld e,c\n", out); return 1;
    case MIR_COLOR_IY: mir_stream_puts("\tpush iy\n\tpop de\n", out); return 1;
    default:
        if (!mir_home_spill_offset(value, &offset))
            return 0;
        if (mir_home_is_byte_object(value)) {
            mir_stream_printf(out, "\tld e,(ix%+d)\n", offset);
            mir_emit_byte_extension(
                out, MIR_COLOR_DE, mir_definition(value)->type);
        } else {
            mir_stream_puts("\tpush hl\n", out);
            mir_stream_printf(out, "\tld l,(ix%+d)\n\tld h,(ix%+d)\n",
                    offset, offset + 1);
            mir_stream_puts("\tex de,hl\n\tpop hl\n", out);
        }
        return 1;
    }
}

int mir_emit_hl_to_home(MirStream *out, int value)
{
    int offset;

    switch (mir.allocation_colors[value]) {
    case MIR_COLOR_HL: return 1;
    case MIR_COLOR_DE: mir_stream_puts("\tex de,hl\n", out); return 1;
    case MIR_COLOR_BC: mir_stream_puts("\tld b,h\n\tld c,l\n", out); return 1;
    case MIR_COLOR_IY: mir_stream_puts("\tpush hl\n\tpop iy\n", out); return 1;
    default:
        if (!mir_home_spill_offset(value, &offset))
            return 0;
        mir_stream_printf(out, "\tld (ix%+d),l\n", offset);
        if (!mir_home_is_byte_object(value))
            mir_stream_printf(out, "\tld (ix%+d),h\n", offset + 1);
        return 1;
    }
}

/* Wide values use low-word:first ordering: HL:DE or BC:IY. Keep all pair
 * transfers here so constants, parameters, operations, and returns share
 * one representation and cannot drift independently. */
int mir_emit_wide_home_to_hl_de(MirStream *out, int value)
{
    int offset;

    if (mir_is_lazy_parameter(value))
        return mir_emit_lazy_wide_parameter_to_hl_de(out, value);
    switch (mir.allocation_colors[value]) {
    case MIR_COLOR_HL_DE: return 1;
    case MIR_COLOR_BC_IY:
        mir_stream_puts("\tld l,c\n\tld h,b\n\tpush iy\n\tpop de\n", out);
        return 1;
    default:
        if (!mir_home_spill_offset(value, &offset))
            return 0;
        mir_stream_printf(out,
                "\tld l,(ix%+d)\n\tld h,(ix%+d)\n"
                "\tld e,(ix%+d)\n\tld d,(ix%+d)\n",
                offset, offset + 1, offset + 2, offset + 3);
        return 1;
    }
}

int mir_emit_hl_de_to_wide_home(MirStream *out, int value)
{
    int offset;

    switch (mir.allocation_colors[value]) {
    case MIR_COLOR_HL_DE: return 1;
    case MIR_COLOR_BC_IY:
        mir_stream_puts("\tld c,l\n\tld b,h\n\tpush de\n\tpop iy\n", out);
        return 1;
    default:
        if (!mir_home_spill_offset(value, &offset))
            return 0;
        mir_stream_printf(out,
                "\tld (ix%+d),l\n\tld (ix%+d),h\n"
                "\tld (ix%+d),e\n\tld (ix%+d),d\n",
                offset, offset + 1, offset + 2, offset + 3);
        return 1;
    }
}

int mir_emit_wide_home_to_stack(MirStream *out, int value)
{
    int offset;

    if (mir_is_lazy_parameter(value))
        return mir_emit_lazy_wide_parameter_to_stack(out, value);
    switch (mir.allocation_colors[value]) {
    case MIR_COLOR_HL_DE:
        mir_stream_puts("\tpush de\n\tpush hl\n", out);
        return 1;
    case MIR_COLOR_BC_IY:
        mir_stream_puts("\tpush iy\n\tpush bc\n", out);
        return 1;
    default:
        if (!mir_home_spill_offset(value, &offset))
            return 0;
        mir_stream_puts("\texx\n", out);
        mir_stream_printf(out,
                "\tld l,(ix%+d)\n\tld h,(ix%+d)\n\tpush hl\n"
                "\tld l,(ix%+d)\n\tld h,(ix%+d)\n\tpush hl\n",
                offset + 2, offset + 3, offset, offset + 1);
        mir_stream_puts("\texx\n", out);
        return 1;
    }
}

/* Push a homed value's register pair verbatim. Used only for narrow
 * (<=2 byte) call arguments in mir_try_emit_homed_scalar_cfg: HL/DE/BC/IY
 * are all directly pushable, so no intermediate move is needed. */
int mir_emit_home_push(MirStream *out, int value)
{
    const struct MirInsn *definition = mir_definition(value);
    int offset;

    if (mir_homed_string_call_argument(value)) {
        mir_stream_printf(out, "\tld hl,S%ld\n\tpush hl\n", definition->immediate);
        return 1;
    }
    if (mir_regional_rematerialization_kind(value) ==
        MIR_REGIONAL_REMAT_PARAMETER) {
        mir_stream_puts("\tpush hl\n", out);
        if (!mir_emit_regional_parameter_to_color(
                out, value, MIR_COLOR_HL))
            return 0;
        mir_stream_puts("\tex (sp),hl\n", out);
        return 1;
    }
    if (mir_regional_rematerialization_kind(value) ==
        MIR_REGIONAL_REMAT_ADDRESS) {
        mir_stream_puts("\tpush hl\n", out);
        if (!mir_emit_regional_address_to_hl(out, value))
            return 0;
        mir_stream_puts("\tex (sp),hl\n", out);
        return 1;
    }
    if (mir_is_lazy_parameter(value)) {
        mir_stream_puts("\tpush hl\n", out);
        if (!mir_emit_lazy_parameter_to_color(out, value, MIR_COLOR_HL))
            return 0;
        mir_stream_puts("\tex (sp),hl\n", out);
        return 1;
    }
    switch (mir.allocation_colors[value]) {
    case MIR_COLOR_HL: mir_stream_puts("\tpush hl\n", out); return 1;
    case MIR_COLOR_DE: mir_stream_puts("\tpush de\n", out); return 1;
    case MIR_COLOR_BC: mir_stream_puts("\tpush bc\n", out); return 1;
    case MIR_COLOR_IY: mir_stream_puts("\tpush iy\n", out); return 1;
    default:
        if (!mir_home_spill_offset(value, &offset))
            return 0;
        mir_stream_puts("\tpush hl\n", out);
        mir_stream_printf(out, "\tld l,(ix%+d)\n", offset);
        if (mir_home_is_byte_object(value))
            mir_emit_byte_extension(
                out, MIR_COLOR_HL, mir_definition(value)->type);
        else
            mir_stream_printf(out, "\tld h,(ix%+d)\n", offset + 1);
        mir_stream_puts("\tex (sp),hl\n", out);
        return 1;
    }
}

/* Item 16 (mir-migration-plan-to-100pct.md): load a label's address
 * directly into a value's own home color. Z80's "ld <pair>,nn" immediate
 * form works identically for hl/de/bc/iy, so no HL/DE scratch is needed
 * at all for this case - unlike Item 14's original (reverted) attempt,
 * which always routed through HL first and could clobber another
 * still-live homed value. */
int mir_emit_label_address_to_home(MirStream *out, int value,
                                           const char *assembly_name)
{
    int offset;

    switch (mir.allocation_colors[value]) {
    case MIR_COLOR_HL: mir_stream_printf(out, "\tld hl,%s\n", assembly_name); return 1;
    case MIR_COLOR_DE: mir_stream_printf(out, "\tld de,%s\n", assembly_name); return 1;
    case MIR_COLOR_BC: mir_stream_printf(out, "\tld bc,%s\n", assembly_name); return 1;
    case MIR_COLOR_IY: mir_stream_printf(out, "\tld iy,%s\n", assembly_name); return 1;
    default:
        if (!mir_home_spill_offset(value, &offset))
            return 0;
        mir_stream_puts("\tpush hl\n", out);
        mir_stream_printf(out, "\tld hl,%s\n\tld (ix%+d),l\n\tld (ix%+d),h\n",
                assembly_name, offset, offset + 1);
        mir_stream_puts("\tpop hl\n", out);
        return 1;
    }
}

/* Item 16: compute the address of an ix-relative (local/param) scalar
 * directly into a value's own home color. The zero-offset case (the
 * object sits exactly at ix, e.g. a first local/param) is address==ix,
 * transferable to any register pair via push ix/pop <reg> with no
 * scratch at all. A non-zero offset needs an "add hl,de"-style
 * computation, which does require HL and DE as scratch - so that path
 * conservatively preserves whichever of HL/DE isn't the destination
 * color via push/pop, protecting any other still-live homed value
 * (the same defensive pattern used by Item 13's MIR_STORE widening). */
int mir_emit_ix_offset_address_to_home(MirStream *out, int value,
                                               int offset)
{
    int color = mir.allocation_colors[value];
    const struct MirInsn *definition = mir_definition(value);
    int instruction = definition != NULL
        ? (int)(definition - mir.insns) : -1;
    int spill_offset;
    if (offset == 0) {
        switch (color) {
        case MIR_COLOR_HL: mir_stream_puts("\tpush ix\n\tpop hl\n", out); return 1;
        case MIR_COLOR_DE: mir_stream_puts("\tpush ix\n\tpop de\n", out); return 1;
        case MIR_COLOR_BC: mir_stream_puts("\tpush ix\n\tpop bc\n", out); return 1;
        case MIR_COLOR_IY: mir_stream_puts("\tpush ix\n\tpop iy\n", out); return 1;
        default:
            if (!mir_home_spill_offset(value, &spill_offset))
                return 0;
            mir_stream_puts("\tpush hl\n\tpush ix\n\tpop hl\n", out);
            mir_stream_printf(out, "\tld (ix%+d),l\n\tld (ix%+d),h\n",
                    spill_offset, spill_offset + 1);
            mir_stream_puts("\tpop hl\n", out);
            return 1;
        }
    }
    if (color != MIR_COLOR_HL && color != MIR_COLOR_DE &&
        color != MIR_COLOR_BC && color != MIR_COLOR_IY &&
        !mir_home_spill_offset(value, NULL))
        return 0;
    {
        /* Keep the measured straight-line selection stable; CFG liveness
         * matters here when mutually exclusive paths share a color. */
        int use_cfg_liveness = mir_cfg_block_count() > 1;
        int preserve_hl_de = use_cfg_liveness &&
            mir_home_color_live_across(instruction, MIR_COLOR_HL_DE);
        int preserve_hl = !preserve_hl_de && color != MIR_COLOR_HL &&
            (!use_cfg_liveness ||
             mir_home_color_live_across(instruction, MIR_COLOR_HL));
        int preserve_de = !preserve_hl_de && color != MIR_COLOR_DE &&
            (!use_cfg_liveness ||
             mir_home_color_live_across(instruction, MIR_COLOR_DE));
        if (preserve_hl_de) mir_stream_puts("\tpush de\n\tpush hl\n", out);
        if (preserve_hl) mir_stream_puts("\tpush hl\n", out);
        if (preserve_de) mir_stream_puts("\tpush de\n", out);
        mir_stream_puts("\tpush ix\n\tpop hl\n", out);
        mir_stream_printf(out, "\tld de,%d\n\tadd hl,de\n", offset);
        if (color != MIR_COLOR_HL && !mir_emit_hl_to_home(out, value))
            return 0;
        if (preserve_de) mir_stream_puts("\tpop de\n", out);
        if (preserve_hl) mir_stream_puts("\tpop hl\n", out);
        if (preserve_hl_de) mir_stream_puts("\tpop hl\n\tpop de\n", out);
    }
    return 1;
}

/* Item 22 (mir-migration-plan-to-100pct.md): compute (base value +
 * constant byte offset) directly into a value's own home color, for
 * MIR_MEMBER_ADDRESS (a struct/union member's address, base=src1) and
 * MIR_INDEX_ADDRESS's constant-index case (base=src1, offset already
 * reduced to a byte count by the caller). Mirrors mir_emit_ix_offset_
 * address_to_home's proven push/pop discipline exactly, substituting
 * "load base value into hl" for that helper's "push ix/pop hl": preserve
 * hl/de around the computation whenever the destination isn't that color
 * (the register allocator guarantees dst's own color slot has nothing
 * else live there needing preservation), so this also correctly restores
 * base's own value afterward when base's home is hl or de and base still
 * has a use later in the function. */
static int mir_homed_values_share_home(int left, int right);

int mir_emit_pointer_offset_address_to_home(MirStream *out, int dst,
                                                    int base, long offset)
{
    int dst_color = mir.allocation_colors[dst];
    const struct MirInsn *definition = mir_definition(dst);
    int instruction = definition != NULL
        ? (int)(definition - mir.insns) : -1;
    int preserve_hl_de =
        mir_home_color_live_across(instruction, MIR_COLOR_HL_DE);
    int preserve_hl = !preserve_hl_de && dst_color != MIR_COLOR_HL &&
        mir_home_color_live_across(instruction, MIR_COLOR_HL);
    int preserve_de = !preserve_hl_de && offset != 0 &&
        dst_color != MIR_COLOR_DE &&
        mir_home_color_live_across(instruction, MIR_COLOR_DE);

    /* Two spilled values both have color -1 but live in different slots,
     * so compare homes rather than colors before eliding the copy. */
    if (offset == 0 && mir_homed_values_share_home(dst, base))
        return 1;
    if (preserve_hl_de) mir_stream_puts("\tpush de\n\tpush hl\n", out);
    if (preserve_hl) mir_stream_puts("\tpush hl\n", out);
    if (preserve_de) mir_stream_puts("\tpush de\n", out);
    if (!mir_emit_home_to_hl(out, base))
        return 0;
    if (offset != 0)
        mir_stream_printf(out, "\tld de,%ld\n\tadd hl,de\n", offset);
    if (dst_color != MIR_COLOR_HL && !mir_emit_hl_to_home(out, dst))
        return 0;
    if (preserve_de) mir_stream_puts("\tpop de\n", out);
    if (preserve_hl) mir_stream_puts("\tpop hl\n", out);
    if (preserve_hl_de) mir_stream_puts("\tpop hl\n\tpop de\n", out);
    return 1;
}

int mir_emit_constant_to_home(MirStream *out, int value, long immediate)
{
    int offset;

    switch (mir.allocation_colors[value]) {
    case MIR_COLOR_HL: mir_stream_printf(out, "\tld hl,%ld\n", immediate & 0xffffL); return 1;
    case MIR_COLOR_DE: mir_stream_printf(out, "\tld de,%ld\n", immediate & 0xffffL); return 1;
    case MIR_COLOR_BC: mir_stream_printf(out, "\tld bc,%ld\n", immediate & 0xffffL); return 1;
    case MIR_COLOR_IY: mir_stream_printf(out, "\tld iy,%ld\n", immediate & 0xffffL); return 1;
    default:
        if (!mir_home_spill_offset(value, &offset))
            return 0;
        mir_stream_puts("\tpush hl\n", out);
        mir_stream_printf(out,
                "\tld hl,%ld\n\tld (ix%+d),l\n",
                immediate & 0xffffL, offset);
        if (!mir_home_is_byte_object(value))
            mir_stream_printf(out, "\tld (ix%+d),h\n", offset + 1);
        mir_stream_puts("\tpop hl\n", out);
        return 1;
    }
}

/* Materialize both words directly in the allocated pair home. */
int mir_emit_wide_constant_to_home(MirStream *out, int value, long immediate)
{
    long lo = immediate & 0xffffL;
    long hi = (immediate >> 16) & 0xffffL;
    const struct MirInsn *definition = mir_definition(value);
    int instruction = definition != NULL
        ? (int)(definition - mir.insns) : -1;
    int preserve_hl_de = instruction >= 0 &&
        mir_home_color_live_across(instruction, MIR_COLOR_HL_DE);
    int preserve_hl = instruction >= 0 &&
        mir_home_color_live_across(instruction, MIR_COLOR_HL);
    int preserve_de = instruction >= 0 &&
        mir_home_color_live_across(instruction, MIR_COLOR_DE);
    int offset;

    switch (mir.allocation_colors[value]) {
    case MIR_COLOR_HL_DE:
        mir_stream_printf(out, "\tld hl,%ld\n\tld de,%ld\n", lo, hi);
        return 1;
    case MIR_COLOR_BC_IY:
        mir_stream_printf(out, "\tld bc,%ld\n\tld iy,%ld\n", lo, hi);
        return 1;
    default:
        if (!mir_home_spill_offset(value, &offset))
            return 0;
        if (preserve_hl_de || preserve_de)
            mir_stream_puts("\tpush de\n", out);
        if (preserve_hl_de || preserve_hl)
            mir_stream_puts("\tpush hl\n", out);
        mir_stream_printf(out,
                "\tld hl,%ld\n\tld de,%ld\n"
                "\tld (ix%+d),l\n\tld (ix%+d),h\n"
                "\tld (ix%+d),e\n\tld (ix%+d),d\n",
                lo, hi, offset, offset + 1,
                offset + 2, offset + 3);
        if (preserve_hl_de || preserve_hl)
            mir_stream_puts("\tpop hl\n", out);
        if (preserve_hl_de || preserve_de)
            mir_stream_puts("\tpop de\n", out);
        return 1;
    }
}

int mir_emit_cast(MirStream *out, int source_type, int target_type)
{
    const char *helper;
    if (type_is_bool(target_type) && !type_is_bool(source_type)) {
        int nonzero_label = new_label();
        int end_label = new_label();
        if (type_size(source_type) > 2) {
            if (type_is_float(source_type))
                mir_stream_puts("\tld a,d\n\tand 127\n\tor e\n\tor h\n\tor l\n",
                      out);
            else
                mir_stream_puts("\tld a,d\n\tor e\n\tor h\n\tor l\n", out);
        } else {
            mir_stream_puts("\tld a,h\n\tor l\n", out);
        }
        mir_stream_puts("\tld hl,0\n", out);
        mir_stream_printf(out, "\tjp nz, L%d\n\tjp L%d\nL%d:\n\tinc hl\nL%d:\n",
                nonzero_label, end_label, nonzero_label, end_label);
        return 1;
    }
    /* An untyped value is an int (a nested-block local's update). */
    if (source_type == 0 && target_type != 0 && type_size(target_type) == 1)
        source_type = TYPE_INT;
    if (source_type == 0 || target_type == 0 || source_type == target_type)
        return 1;
    if (type_is_float(target_type) && !type_is_float(source_type)) {
        if (type_is_long(source_type))
            helper = (source_type & TYPE_UNSIGNED) != 0 ? "__fulf" : "__flf";
        else
            helper = ((source_type & TYPE_UNSIGNED) != 0 ||
                      type_ptr_depth(source_type) > 0) ? "__fuf" : "__fif";
        mir_emit_runtime_call(out, helper);
        return 1;
    }
    if (type_is_float(source_type) && !type_is_float(target_type)) {
        if (type_is_long(target_type))
            helper = (target_type & TYPE_UNSIGNED) != 0 ? "__fful" : "__ffl";
        else
            helper = ((target_type & TYPE_UNSIGNED) != 0 ||
                      type_ptr_depth(target_type) > 0) ? "__ffu" : "__ffi";
        mir_emit_runtime_call(out, helper);
        if (type_size(target_type) == 1) {
            if ((target_type & TYPE_UNSIGNED) != 0)
                mir_stream_puts("\tld h,0\n", out);
            else
                mir_stream_puts("\tld a,l\n\trlca\n\tsbc a,a\n\tld h,a\n", out);
        }
        return 1;
    }
    if (type_size(source_type) == 1 && type_size(target_type) == 4) {
        /* Extend directly from the byte in L.  Going through the generic
         * byte-to-word path first made signed conversions compute the same
         * sign byte twice (once for H, then again from H for DE). */
        if ((source_type & TYPE_UNSIGNED) != 0 || type_is_bool(source_type))
            mir_stream_puts("\tld h,0\n\tld de,0\n", out);
        else
            mir_stream_puts("\tld a,l\n\trlca\n\tsbc a,a\n"
                            "\tld h,a\n\tld d,a\n\tld e,a\n", out);
        return 1;
    }
    if (type_size(source_type) == 1 && type_size(target_type) >= 2) {
        if ((source_type & TYPE_UNSIGNED) != 0 || type_is_bool(source_type))
            mir_stream_puts("\tld h,0\n", out);
        else
            mir_stream_puts("\tld a,l\n\trlca\n\tsbc a,a\n\tld h,a\n", out);
    }
    if (type_size(target_type) == 4 && type_size(source_type) <= 2) {
        if ((source_type & TYPE_UNSIGNED) != 0 ||
            type_ptr_depth(source_type) > 0)
            mir_stream_puts("\tld de,0\n", out);
        else
            mir_stream_puts("\tld a,h\n\trlca\n\tsbc a,a\n\tld d,a\n\tld e,a\n", out);
        return 1;
    }
    if (type_size(target_type) == 1) {
        if ((target_type & TYPE_UNSIGNED) != 0)
            mir_stream_puts("\tld h,0\n", out);
        else
            mir_stream_puts("\tld a,l\n\trlca\n\tsbc a,a\n\tld h,a\n", out);
    }
    return 1;
}

int mir_emit_word_param_to_home(MirStream *out, int value, int offset)
{
    int spill_offset;

    switch (mir.allocation_colors[value]) {
    case MIR_COLOR_HL:
        mir_stream_printf(out, "\tld l,(ix%+d)\n\tld h,(ix%+d)\n", offset, offset + 1);
        return 1;
    case MIR_COLOR_DE:
        mir_stream_printf(out, "\tld e,(ix%+d)\n\tld d,(ix%+d)\n", offset, offset + 1);
        return 1;
    case MIR_COLOR_BC:
        mir_stream_printf(out, "\tld c,(ix%+d)\n\tld b,(ix%+d)\n", offset, offset + 1);
        return 1;
    case MIR_COLOR_IY:
        mir_stream_puts("\tpush hl\n", out);
        mir_stream_printf(out, "\tld l,(ix%+d)\n\tld h,(ix%+d)\n", offset, offset + 1);
        mir_stream_puts("\tpush hl\n\tpop iy\n\tpop hl\n", out);
        return 1;
    default:
        if (!mir_home_spill_offset(value, &spill_offset))
            return 0;
        mir_stream_puts("\tpush hl\n", out);
        mir_stream_printf(out,
                "\tld l,(ix%+d)\n\tld h,(ix%+d)\n"
                "\tld (ix%+d),l\n\tld (ix%+d),h\n",
                offset, offset + 1, spill_offset, spill_offset + 1);
        mir_stream_puts("\tpop hl\n", out);
        return 1;
    }
}

static void mir_emit_byte_extension(MirStream *out, int color, int type)
{
    int end_label;

    if (type_is_bool(type)) {
        end_label = new_label();
        switch (color) {
        case MIR_COLOR_HL:
            mir_stream_puts("\tld a,l\n\tor a\n\tld hl,0\n", out);
            mir_stream_printf(out, "\tjp z, L%d\n\tinc hl\nL%d:\n",
                    end_label, end_label);
            return;
        case MIR_COLOR_DE:
            mir_stream_puts("\tld a,e\n\tor a\n\tld de,0\n", out);
            mir_stream_printf(out, "\tjp z, L%d\n\tinc de\nL%d:\n",
                    end_label, end_label);
            return;
        case MIR_COLOR_BC:
            mir_stream_puts("\tld a,c\n\tor a\n\tld bc,0\n", out);
            mir_stream_printf(out, "\tjp z, L%d\n\tinc bc\nL%d:\n",
                    end_label, end_label);
            return;
        }
    }
    if ((type & TYPE_UNSIGNED) != 0) {
        if (color == MIR_COLOR_HL) mir_stream_puts("\tld h,0\n", out);
        else if (color == MIR_COLOR_DE) mir_stream_puts("\tld d,0\n", out);
        else mir_stream_puts("\tld b,0\n", out);
    } else if (color == MIR_COLOR_HL) {
        mir_emit_signed_byte_extend(out);
    } else if (color == MIR_COLOR_DE) {
        mir_stream_puts("\tld a,e\n\tadd a,a\n\tsbc a,a\n\tld d,a\n", out);
    } else {
        mir_stream_puts("\tld a,c\n\tadd a,a\n\tsbc a,a\n\tld b,a\n", out);
    }
}

int mir_emit_byte_param_to_home(MirStream *out, int value, int offset, int type)
{
    int spill_offset;

    switch (mir.allocation_colors[value]) {
    case MIR_COLOR_HL:
        mir_stream_printf(out, "\tld l,(ix%+d)\n", offset);
        mir_emit_byte_extension(out, MIR_COLOR_HL, type);
        return 1;
    case MIR_COLOR_DE:
        mir_stream_printf(out, "\tld e,(ix%+d)\n", offset);
        mir_emit_byte_extension(out, MIR_COLOR_DE, type);
        return 1;
    case MIR_COLOR_BC:
        mir_stream_printf(out, "\tld c,(ix%+d)\n", offset);
        mir_emit_byte_extension(out, MIR_COLOR_BC, type);
        return 1;
    case MIR_COLOR_IY:
        mir_stream_puts("\tpush hl\n", out);
        mir_stream_printf(out, "\tld l,(ix%+d)\n", offset);
        mir_emit_byte_extension(out, MIR_COLOR_HL, type);
        mir_stream_puts("\tpush hl\n\tpop iy\n\tpop hl\n", out);
        return 1;
    default:
        if (!mir_home_spill_offset(value, &spill_offset))
            return 0;
        mir_stream_puts("\tpush hl\n", out);
        mir_stream_printf(out, "\tld l,(ix%+d)\n", offset);
        mir_emit_byte_extension(out, MIR_COLOR_HL, type);
        mir_stream_printf(out, "\tld (ix%+d),l\n", spill_offset);
        if (!mir_home_is_byte_object(value))
            mir_stream_printf(out, "\tld (ix%+d),h\n",
                    spill_offset + 1);
        mir_stream_puts("\tpop hl\n", out);
        return 1;
    }
}

static int mir_emit_push_home(MirStream *out, int value)
{
    const struct MirInsn *definition = mir_definition(value);
    int offset;

    if (definition != NULL && type_size(definition->type) == 4)
        return mir_emit_wide_home_to_stack(out, value);
    if (mir_regional_rematerialization_kind(value) ==
        MIR_REGIONAL_REMAT_PARAMETER) {
        mir_stream_puts("\tpush hl\n", out);
        if (!mir_emit_regional_parameter_to_color(
                out, value, MIR_COLOR_HL))
            return 0;
        mir_stream_puts("\tex (sp),hl\n", out);
        return 1;
    }
    if (mir_regional_rematerialization_kind(value) ==
        MIR_REGIONAL_REMAT_ADDRESS) {
        mir_stream_puts("\tpush hl\n", out);
        if (!mir_emit_regional_address_to_hl(out, value))
            return 0;
        mir_stream_puts("\tex (sp),hl\n", out);
        return 1;
    }
    if (mir_is_lazy_parameter(value)) {
        mir_stream_puts("\tpush hl\n", out);
        if (!mir_emit_lazy_parameter_to_color(out, value, MIR_COLOR_HL))
            return 0;
        mir_stream_puts("\tex (sp),hl\n", out);
        return 1;
    }
    switch (mir.allocation_colors[value]) {
    case MIR_COLOR_HL: mir_stream_puts("\tpush hl\n", out); return 1;
    case MIR_COLOR_DE: mir_stream_puts("\tpush de\n", out); return 1;
    case MIR_COLOR_BC: mir_stream_puts("\tpush bc\n", out); return 1;
    case MIR_COLOR_IY: mir_stream_puts("\tpush iy\n", out); return 1;
    default:
        if (!mir_home_spill_offset(value, &offset))
            return 0;
        mir_stream_puts("\texx\n", out);
        mir_stream_printf(out, "\tld l,(ix%+d)\n", offset);
        if (mir_home_is_byte_object(value))
            mir_emit_byte_extension(
                out, MIR_COLOR_HL, mir_definition(value)->type);
        else
            mir_stream_printf(out, "\tld h,(ix%+d)\n", offset + 1);
        mir_stream_puts("\tpush hl\n", out);
        mir_stream_puts("\texx\n", out);
        return 1;
    }
}

static int mir_emit_pop_home(MirStream *out, int value)
{
    const struct MirInsn *definition = mir_definition(value);
    int offset;

    if (definition != NULL && type_size(definition->type) == 4) {
        switch (mir.allocation_colors[value]) {
        case MIR_COLOR_HL_DE:
            mir_stream_puts("\tpop hl\n\tpop de\n", out);
            return 1;
        case MIR_COLOR_BC_IY:
            mir_stream_puts("\tpop bc\n\tpop iy\n", out);
            return 1;
        default:
            if (!mir_home_spill_offset(value, &offset))
                return 0;
            mir_stream_puts("\texx\n", out);
            mir_stream_printf(out,
                    "\tpop hl\n\tld (ix%+d),l\n\tld (ix%+d),h\n"
                    "\tpop hl\n\tld (ix%+d),l\n\tld (ix%+d),h\n",
                    offset, offset + 1, offset + 2, offset + 3);
            mir_stream_puts("\texx\n", out);
            return 1;
        }
    }
    switch (mir.allocation_colors[value]) {
    case MIR_COLOR_HL: mir_stream_puts("\tpop hl\n", out); return 1;
    case MIR_COLOR_DE: mir_stream_puts("\tpop de\n", out); return 1;
    case MIR_COLOR_BC: mir_stream_puts("\tpop bc\n", out); return 1;
    case MIR_COLOR_IY: mir_stream_puts("\tpop iy\n", out); return 1;
    default:
        if (!mir_home_spill_offset(value, &offset))
            return 0;
        mir_stream_puts("\texx\n", out);
        mir_stream_printf(out, "\tpop hl\n\tld (ix%+d),l\n", offset);
        if (!mir_home_is_byte_object(value))
            mir_stream_printf(out, "\tld (ix%+d),h\n", offset + 1);
        mir_stream_puts("\texx\n", out);
        return 1;
    }
}

static int mir_homed_values_share_home(int left, int right)
{
    int left_offset;
    int right_offset;

    if (mir_regional_object_home_offset(left, &left_offset) &&
        mir_regional_object_home_offset(right, &right_offset) &&
        left_offset == right_offset &&
        type_size(mir_definition(left)->type) ==
            type_size(mir_definition(right)->type))
        return 1;
    if (mir.allocation_colors[left] >= 0 ||
        mir.allocation_colors[right] >= 0)
        return mir.allocation_colors[left] == mir.allocation_colors[right];
    if (!mir_home_spill_offset(left, &left_offset) ||
        !mir_home_spill_offset(right, &right_offset))
        return 0;
    return left_offset == right_offset &&
           mir_home_spill_width(left) ==
               mir_home_spill_width(right);
}

int mir_phi_slot_for_edge(const struct MirInsn *phi,
                          int predecessor_label, int edge_label,
                          int successor, int phi_instruction)
{
    int instruction;
    if (predecessor_label == phi->phi_pred1 || edge_label == phi->phi_pred1)
        return 0;
    if (predecessor_label == phi->phi_pred2 || edge_label == phi->phi_pred2)
        return 1;
    for (instruction = successor;
         instruction >= 0 && instruction < phi_instruction;
         ++instruction)
        if (mir.insns[instruction].opcode == MIR_LABEL) {
            if (mir.insns[instruction].label == phi->phi_pred1)
                return 0;
            if (mir.insns[instruction].label == phi->phi_pred2)
                return 1;
        }
    return -1;
}

int mir_phi_source_for_edge(const struct MirInsn *phi,
                            int predecessor_label, int edge_label,
                            int successor, int phi_instruction)
{
    int slot = mir_phi_slot_for_edge(
        phi, predecessor_label, edge_label, successor, phi_instruction);

    return slot == 0 ? phi->src1 : slot == 1 ? phi->src2 : -1;
}

/* The register pair a word is in on an edge, or -1 when it has to be loaded. */
static int mir_edge_copy_pair(int value)
{
    const struct MirInsn *definition = mir_definition(value);
    int color = mir.allocation_colors[value];

    if ((definition != NULL && type_size(definition->type) == 4) ||
        mir_regional_rematerialization_kind(value) != 0 ||
        mir_is_lazy_parameter(value) ||
        (color != MIR_COLOR_HL && color != MIR_COLOR_DE && color != MIR_COLOR_BC))
        return -1;
    return color;
}

/* Copies words between HL, DE and BC at once, without the stack. Returns 0,
 * with nothing emitted, for any other home or a cycle that needs a third pair. */
static int mir_emit_edge_pair_copies(MirStream *out, const int *sources,
                                     const int *destinations, int count)
{
    int from[3], to[3], order[3];
    int done = 0, emitted = 0;
    int i, j;

    if (count > 3)
        return 0;
    for (i = 0; i < count; ++i) {
        from[i] = mir_edge_copy_pair(sources[i]);
        to[i] = mir_edge_copy_pair(destinations[i]);
        if (from[i] < 0 || to[i] < 0)
            return 0;
    }
    /* A pair is written once no copy that is left still reads it. */
    while (emitted < count) {
        for (i = 0; i < count; ++i) {
            if (done & (1 << i))
                continue;
            for (j = 0; j < count; ++j)
                if (j != i && !(done & (1 << j)) && from[j] == to[i])
                    break;
            if (j == count)
                break;
        }
        if (i == count)
            break;
        done |= 1 << i;
        order[emitted++] = i;
    }
    if (emitted != count && count - emitted != 2)
        return 0;
    for (i = 0; i < count; ++i)
        if (!(done & (1 << i)) && (from[i] == MIR_COLOR_BC || to[i] == MIR_COLOR_BC))
            return 0;
    for (i = 0; i < emitted; ++i) {
        const char *source = from[order[i]] == MIR_COLOR_HL ? "hl" :
                             from[order[i]] == MIR_COLOR_DE ? "de" : "bc";
        const char *target = to[order[i]] == MIR_COLOR_HL ? "hl" :
                             to[order[i]] == MIR_COLOR_DE ? "de" : "bc";

        mir_stream_printf(out, "\tld %c,%c\n\tld %c,%c\n",
                          target[1], source[1], target[0], source[0]);
    }
    if (emitted != count)
        mir_stream_puts("\tex de,hl\n", out);
    return 1;
}

int mir_emit_homed_phi_copies(MirStream *out, int predecessor,
                                     int successor)
{
    int sources[256];
    int destinations[256];
    int count = 0;
    int predecessor_label = mir_block_label_before(predecessor);
    int edge_label = -1;
    int instruction = mir_next_phi_in_block(successor, successor);
    int i;

    if (predecessor >= 0 && predecessor < mir.count &&
        (mir.insns[predecessor].opcode == MIR_JUMP ||
         mir.insns[predecessor].opcode == MIR_BRANCH_FALSE) &&
        mir_find_label(mir.insns[predecessor].label) == successor)
        edge_label = mir.insns[predecessor].label;

    while (instruction >= 0) {
        const struct MirInsn *phi = &mir.insns[instruction];
        int source;
        if (!mir_value_has_use(phi->dst)) {
            instruction =
                mir_next_phi_in_block(successor, instruction + 1);
            continue;
        }
        source = mir_phi_source_for_edge(phi, predecessor_label, edge_label,
                                         successor, instruction);
        if (source < 0)
            return 0;
        if (!mir_homed_values_share_home(source, phi->dst)) {
            if (count >= 256)
                return 0;
            sources[count] = source;
            destinations[count] = phi->dst;
            ++count;
        }
        instruction =
            mir_next_phi_in_block(successor, instruction + 1);
    }
    if (count > 0 && mir_emit_edge_pair_copies(out, sources, destinations, count))
        return 1;
    for (i = 0; i < count; ++i)
        if (!mir_emit_push_home(out, sources[i]))
            return 0;
    for (i = count - 1; i >= 0; --i)
        if (!mir_emit_pop_home(out, destinations[i]))
            return 0;
    return 1;
}

int mir_edge_phi_names_predecessor(int predecessor, int successor)
{
    int instruction = mir_next_phi_in_block(successor, successor);
    int predecessor_label = mir_block_label_before(predecessor);

    /*
     * Consecutive labels before a phi are aliases for one entry position.
     * The phi can name a later alias (for example AST_COND's else-exit
     * immediately followed by its merge label), while the real fallthrough
     * edge arrives before the first label. Resolve the whole alias chain so
     * strict emission places the copy on that real edge instead of dropping
     * it together with the synthetic label-to-label edge.
     */
    while (instruction >= 0) {
        if (mir_phi_source_for_edge(
                &mir.insns[instruction], predecessor_label, -1,
                successor, instruction) >= 0)
            return 1;
        instruction =
            mir_next_phi_in_block(successor, instruction + 1);
    }
    return 0;
}

static int mir_phi_fallthrough_owned_by_entry_edge(int instruction,
                                                   int successor)
{
    int block_label = mir_block_label_before(instruction);
    int block_start;
    int phi_instruction;
    int predecessor;

    if (block_label < 0)
        return 0;
    block_start = mir_find_label(block_label);
    if (block_start < 0)
        return 0;
    phi_instruction = mir_first_phi_or_block_end(successor);
    if (phi_instruction < 0 || phi_instruction >= mir.count ||
        mir.insns[phi_instruction].opcode != MIR_PHI ||
        mir_first_phi_or_block_end(block_start) != phi_instruction)
        return 0;

    /*
     * A branch into a NOP/label-only arm already emits this downstream phi
     * copy on its explicit target edge. Emitting it again when that empty
     * arm falls into the merge overwrites the value chosen by the other arm.
     * A substantive arm does not satisfy the shared-phi test above, so its
     * real exit instruction remains responsible for the copy.
     */
    for (predecessor = 0; predecessor < mir.count; ++predecessor)
        if ((mir.insns[predecessor].opcode == MIR_JUMP ||
             mir.insns[predecessor].opcode == MIR_BRANCH_FALSE)) {
            int target = mir_find_label(mir.insns[predecessor].label);
            int cursor;

            if (target < 0 || target > block_start)
                continue;
            for (cursor = target; cursor <= block_start; ++cursor)
                if (mir.insns[cursor].opcode != MIR_LABEL &&
                    mir.insns[cursor].opcode != MIR_NOP)
                    break;
            if (cursor > block_start)
                return 1;
        }
    return 0;
}

int mir_instruction_has_phi_fallthrough(int instruction,
                                        int require_next_label)
{
    int opcode;

    if (instruction < 0 || instruction + 1 >= mir.count)
        return 0;
    opcode = mir.insns[instruction].opcode;
    if (opcode == MIR_JUMP ||
        opcode == MIR_BRANCH_FALSE || opcode == MIR_RETURN)
        return 0;
    if (require_next_label &&
        mir.insns[instruction + 1].opcode != MIR_LABEL)
        return 0;
    return !mir_phi_fallthrough_owned_by_entry_edge(
               instruction, instruction + 1) &&
           mir_edge_phi_names_predecessor(instruction, instruction + 1);
}

int mir_direct_branch_for_comparison(int instruction)
{
    const struct MirInsn *compare;
    int use_count = 0;
    int branch = -1;
    int i;

    if (instruction < 0 || instruction >= mir.count)
        return -1;
    compare = &mir.insns[instruction];
    if (compare->opcode != MIR_BINARY ||
        (compare->immediate != TOK_EQ && compare->immediate != TOK_NE &&
         compare->immediate != '<' && compare->immediate != '>' &&
         compare->immediate != TOK_LE && compare->immediate != TOK_GE))
        return -1;
    for (i = 0; i < mir.count; ++i) {
        if (mir.insns[i].src1 == compare->dst ||
            mir.insns[i].src2 == compare->dst) {
            ++use_count;
            if (mir.insns[i].opcode == MIR_BRANCH_FALSE &&
                mir.insns[i].src1 == compare->dst)
                branch = i;
        }
    }
    return use_count == 1 ? branch : -1;
}

int mir_compare_definition_for_branch(int instruction)
{
    const struct MirInsn *definition;
    int index;
    if (instruction < 0 || instruction >= mir.count ||
        mir.insns[instruction].opcode != MIR_BRANCH_FALSE)
        return -1;
    definition = mir_definition(mir.insns[instruction].src1);
    if (definition == NULL)
        return -1;
    index = (int)(definition - mir.insns);
    return mir_direct_branch_for_comparison(index) == instruction ? index : -1;
}

int mir_direct_branch_for_unary_not(int instruction)
{
    const struct MirInsn *unary;
    int use_count = 0;
    int branch = -1;
    int i;

    if (instruction < 0 || instruction >= mir.count)
        return -1;
    unary = &mir.insns[instruction];
    if (unary->opcode != MIR_UNARY || unary->immediate != '!')
        return -1;
    for (i = 0; i < mir.count; ++i) {
        if (mir.insns[i].src1 == unary->dst ||
            mir.insns[i].src2 == unary->dst) {
            ++use_count;
            if (mir.insns[i].opcode == MIR_BRANCH_FALSE &&
                mir.insns[i].src1 == unary->dst)
                branch = i;
        }
    }
    return use_count == 1 ? branch : -1;
}

int mir_unary_not_definition_for_branch(int instruction)
{
    const struct MirInsn *definition;
    int index;

    if (instruction < 0 || instruction >= mir.count ||
        mir.insns[instruction].opcode != MIR_BRANCH_FALSE)
        return -1;
    definition = mir_definition(mir.insns[instruction].src1);
    if (definition == NULL)
        return -1;
    index = (int)(definition - mir.insns);
    return mir_direct_branch_for_unary_not(index) == instruction ? index : -1;
}

int mir_emit_stack_word_param_to_home(MirStream *out, int value, int offset)
{
    const struct MirInsn *definition = mir_definition(value);
    int instruction = definition != NULL ? (int)(definition - mir.insns) : -1;
    /* Keep scalar parameter output stable; pointer arithmetic is the
     * measured case where avoiding this save clears the rollout cost gate. */
    int preserve_hl =
        instruction < 0 || type_ptr_depth(definition->type) == 0 ||
        mir_home_color_live_across(instruction, MIR_COLOR_HL);
    int stack_offset = offset - 2;
    switch (mir.allocation_colors[value]) {
    case MIR_COLOR_HL:
        mir_stream_printf(out, "\tld hl,%d\n\tadd hl,sp\n", stack_offset);
        mir_stream_puts("\tld a,(hl)\n\tinc hl\n\tld h,(hl)\n\tld l,a\n", out);
        return 1;
    case MIR_COLOR_DE:
        if (preserve_hl)
            mir_stream_puts("\tpush hl\n", out);
        mir_stream_printf(out, "\tld hl,%d\n\tadd hl,sp\n",
                stack_offset + (preserve_hl ? 2 : 0));
        mir_stream_puts("\tld e,(hl)\n\tinc hl\n\tld d,(hl)\n", out);
        if (preserve_hl)
            mir_stream_puts("\tpop hl\n", out);
        return 1;
    case MIR_COLOR_BC:
        if (preserve_hl)
            mir_stream_puts("\tpush hl\n", out);
        mir_stream_printf(out, "\tld hl,%d\n\tadd hl,sp\n",
                stack_offset + (preserve_hl ? 2 : 0));
        mir_stream_puts("\tld c,(hl)\n\tinc hl\n\tld b,(hl)\n", out);
        if (preserve_hl)
            mir_stream_puts("\tpop hl\n", out);
        return 1;
    default:
        return 0;
    }
}

int mir_emit_stack_byte_param_to_home(MirStream *out, int value, int offset,
                                      int type)
{
    int stack_offset = offset - 2;

    switch (mir.allocation_colors[value]) {
    case MIR_COLOR_HL:
        mir_stream_printf(out, "\tld hl,%d\n\tadd hl,sp\n\tld l,(hl)\n",
                stack_offset);
        mir_emit_byte_extension(out, MIR_COLOR_HL, type);
        return 1;
    case MIR_COLOR_DE:
        mir_stream_puts("\tpush hl\n", out);
        mir_stream_printf(out, "\tld hl,%d\n\tadd hl,sp\n\tld e,(hl)\n",
                stack_offset + 2);
        mir_emit_byte_extension(out, MIR_COLOR_DE, type);
        mir_stream_puts("\tpop hl\n", out);
        return 1;
    case MIR_COLOR_BC:
        mir_stream_puts("\tpush hl\n", out);
        mir_stream_printf(out, "\tld hl,%d\n\tadd hl,sp\n\tld c,(hl)\n",
                stack_offset + 2);
        mir_emit_byte_extension(out, MIR_COLOR_BC, type);
        mir_stream_puts("\tpop hl\n", out);
        return 1;
    default:
        return 0;
    }
}

void mir_emit_home_prologue(MirStream *out, int uses_iy)
{
    int frame_bytes = mir_effective_local_bytes() +
        mir_home_spill_bytes();

    if (uses_iy) {
        if (mir_iy_home_live_across_caller_clobber())
            /* MIR's IY home is callee-saved, but dccpeep's file-wide IY
             * borrowing is not. Publish the same ownership protocol as the
             * legacy allocator so no optimized callee can clobber a value
             * retained across its call. */
            mir_stream_printf(out,
                    ";@dcc.reg claim=iy scope=function sym=%s kind=mir val=0\n",
                    mir.name);
        mir_stream_puts("\tpush iy\n", out);
    }
    if (frame_bytes == 0) {
        mir_emit_prologue(out);
        return;
    }
    mir_stream_puts("\tpush ix\n\tld ix,0\n\tadd ix,sp\n", out);
    mir_stream_printf(out, "\tld hl,-%d\n\tadd hl,sp\n\tld sp,hl\n", frame_bytes);
    if (opt_stack_check)
        mir_emit_runtime_call(out, "__stchk");
}

void mir_emit_home_epilogue(MirStream *out, int uses_iy)
{
    mir_stream_puts("\tld sp,ix\n\tpop ix\n", out);
    if (uses_iy)
        mir_stream_puts("\tpop iy\n", out);
    mir_stream_puts("\tret\n", out);
}

int mir_value_needs_only_byte(int value)
{
    const struct MirInsn *insn = mir_definition(value);
    int demand;

    if (opt_debug || insn == NULL || type_size(insn->type) > 2 ||
        type_is_bool(insn->type) || type_is_float(insn->type) ||
        type_ptr_depth(insn->type) != 0)
        return 0;
    demand = mir_value_low_bit_demand(value);
    return demand > 0 && demand <= 8;
}

int mir_byte_cast_needs_no_extension(const struct MirInsn *insn)
{
    const struct MirInsn *source = mir_definition(insn->src1);

    if (insn->opcode != MIR_UNARY || insn->immediate != 0 ||
        source == NULL || type_is_float(source->type) ||
        type_ptr_depth(source->type) != 0 || type_is_bool(source->type))
        return 0;
    return mir_value_needs_only_byte(insn->dst);
}

int mir_value_is_normalized_byte(int value, int type, int depth)
{
    const struct MirInsn *definition;
    unsigned long bits;

    if (depth > 16)
        return 0;
    definition = mir_definition(value);
    if (definition == NULL)
        return 0;
    if (definition->opcode == MIR_CONST) {
        bits = (unsigned long)definition->immediate & 0xffffUL;
        if ((type & TYPE_UNSIGNED) != 0)
            return (bits & 0xff00UL) == 0;
        return (bits & 0xff80UL) == 0 ||
               (bits & 0xff80UL) == 0xff80UL;
    }
    if (definition->opcode == MIR_BINARY &&
        definition->immediate == MIR_OP_BYTE_FOLD16 &&
        definition->type == (TYPE_CHAR | TYPE_UNSIGNED) &&
        (type & TYPE_UNSIGNED) != 0 && !type_is_bool(type))
        return 1; /* The fused emitter explicitly clears H. */
    /* Byte loads and explicit narrowing casts already establish the C value
     * in HL.  Byte arithmetic is deliberately excluded: its high byte can
     * retain carry/sign debris and must be normalized before promotion. */
    if ((definition->opcode == MIR_LOAD ||
         definition->opcode == MIR_LOAD_INDIRECT ||
         definition->opcode == MIR_PARAM ||
         definition->opcode == MIR_CALL) &&
        type_size(definition->type) == 1 &&
        (((definition->type & TYPE_UNSIGNED) != 0 ||
          type_is_bool(definition->type)) ==
         (((type & TYPE_UNSIGNED) != 0) || type_is_bool(type))))
        return 1;
    if (definition->opcode == MIR_UNARY && definition->immediate == 0 &&
        type_size(definition->type) == 1 &&
        (((definition->type & TYPE_UNSIGNED) != 0 ||
          type_is_bool(definition->type)) ==
         (((type & TYPE_UNSIGNED) != 0) || type_is_bool(type))))
        return 1;
    if (definition->opcode == MIR_PHI)
        return mir_value_is_normalized_byte(
                   definition->src1, type, depth + 1) &&
               mir_value_is_normalized_byte(
                   definition->src2, type, depth + 1);
    return 0;
}

int mir_float_identity_unary(const struct MirInsn *insn)
{
    const struct MirInsn *source;

    if (insn == NULL || insn->opcode != MIR_UNARY ||
        (insn->immediate != 0 && insn->immediate != '+'))
        return 0;
    source = mir_definition(insn->src1);
    return source != NULL && type_is_float(source->type) &&
           type_is_float(insn->type) && type_size(source->type) == 4 &&
           type_size(insn->type) == 4;
}

/* Direct homed operands: a value whose home is HL, DE, or BC can be read
 * and written in place, without routing it through the HL/DE accumulator.
 * Candidates are still scored on the accumulator forms; the selector turns
 * the direct forms on only to re-emit an already selected homed candidate,
 * so they improve its code without moving any selection decision. */
static int mir_homed_direct_forms;
static int mir_homed_partition_scope_active;
void mir_homed_parameter_partition_scope(int active)
{
    mir_homed_partition_scope_active=active;
}

void mir_begin_homed_direct_forms(void)
{
    mir_homed_direct_forms = 1;
}

void mir_end_homed_direct_forms(void)
{
    mir_homed_direct_forms = 0;
}

static int mir_homed_direct_color(int value)
{
    int color;

    if (!mir_homed_direct_forms ||
        value < 0 || value >= mir.next_value ||
        mir_regional_rematerialization_kind(value) !=
            MIR_REGIONAL_REMAT_NONE ||
        mir_is_lazy_parameter(value))
        return -1;
    color = mir.allocation_colors[value];
    return color == MIR_COLOR_HL || color == MIR_COLOR_DE ||
           color == MIR_COLOR_BC ? color : -1;
}

static const char *mir_homed_direct_pair(int color)
{
    return color == MIR_COLOR_HL ? "hl" : color == MIR_COLOR_DE ? "de" : "bc";
}

static void mir_emit_homed_direct_copy(MirStream *out, int dst_color,
                                       int src_color)
{
    const char *dst = mir_homed_direct_pair(dst_color);
    const char *src = mir_homed_direct_pair(src_color);

    if (dst_color != src_color)
        mir_stream_printf(out, "\tld %c,%c\n\tld %c,%c\n",
                          dst[0], src[0], dst[1], src[1]);
}

int mir_emit_homed_unary_instruction(MirStream *out,
                                            const struct MirInsn *insn)
{
    const struct MirInsn *source = mir_definition(insn->src1);
    int source_type = source != NULL ? source->type : 0;
    int source_wide = type_size(source_type) == 4;
    int target_wide = type_size(insn->type) == 4;
    int instruction = (int)(insn - mir.insns);
    /* Preserve any HL-homed value that is live on both sides of this
     * instruction, including a still-live src1 whose own load is a no-op.
     * Use retained CFG liveness rather than a textual future-use scan so
     * mutually exclusive branch values do not manufacture saves. */
    int preserve_hl_de =
        !source_wide && !target_wide &&
        mir_home_color_live_across(instruction, MIR_COLOR_HL_DE);
    int preserve_hl = !preserve_hl_de &&
                      mir.allocation_colors[insn->dst] != MIR_COLOR_HL &&
                      mir_home_color_live_across(
                          instruction, MIR_COLOR_HL);
    enum {
        MIR_NARROW_CAST_NONE,
        MIR_NARROW_CAST_BOOL,
        MIR_NARROW_CAST_EXTEND_TARGET,
        MIR_NARROW_CAST_EXTEND_SOURCE
    } narrow_cast = MIR_NARROW_CAST_NONE;
    int label;

    if (source_wide || target_wide) {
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

        if ((type_is_float(source_type) || type_is_float(insn->type)) &&
            !mir_float_identity_unary(insn) &&
            insn->immediate != 0)
            return 0;
        if (preserve_hl_de) mir_stream_puts("\tpush de\n\tpush hl\n", out);
        if (preserve_bc_iy) mir_stream_puts("\tpush iy\n\tpush bc\n", out);
        if (preserve_hl) mir_stream_puts("\tpush hl\n", out);
        if (preserve_de) mir_stream_puts("\tpush de\n", out);
        if (preserve_bc) mir_stream_puts("\tpush bc\n", out);
        if (source_wide) {
            if (!mir_emit_wide_home_to_hl_de(out, insn->src1))
                return 0;
        } else if (!mir_emit_home_to_hl(out, insn->src1)) {
            return 0;
        }
        if (mir_float_identity_unary(insn)) {
            /* The value already has the target representation. */
        } else if (insn->immediate == 0) {
            int cast_source_type = source_type;

            /* A normalized byte already has its correct H byte.  For a
             * wide destination only extend that word into DE; repeating the
             * byte normalization costs an instruction and can duplicate a
             * signed extension sequence. */
            if (type_size(source_type) == 1 &&
                type_size(insn->type) >= 2 &&
                mir_value_is_normalized_byte(
                    insn->src1, source_type, 0)) {
                if (type_size(insn->type) == 2)
                    cast_source_type = insn->type;
                else
                    cast_source_type =
                        ((source_type & TYPE_UNSIGNED) != 0 ||
                         type_is_bool(source_type))
                            ? (TYPE_INT | TYPE_UNSIGNED) : TYPE_INT;
            }
            if (!mir_byte_cast_needs_no_extension(insn) &&
                !mir_emit_cast(out, cast_source_type, insn->type))
                return 0;
        } else if (insn->immediate == '+') {
            if (!source_wide || !target_wide)
                return 0;
        } else if (insn->immediate == '-' && source_wide && target_wide) {
            int carry_label = new_label();
            mir_stream_puts("\tld a,l\n\tcpl\n\tld l,a\n"
                  "\tld a,h\n\tcpl\n\tld h,a\n"
                  "\tld a,e\n\tcpl\n\tld e,a\n"
                  "\tld a,d\n\tcpl\n\tld d,a\n"
                  "\tinc hl\n\tld a,h\n\tor l\n", out);
            mir_stream_printf(out, "\tjp nz, L%d\n\tinc de\nL%d:\n",
                    carry_label, carry_label);
        } else if (insn->immediate == '~' && source_wide && target_wide) {
            mir_stream_puts("\tld a,l\n\tcpl\n\tld l,a\n"
                  "\tld a,h\n\tcpl\n\tld h,a\n"
                  "\tld a,e\n\tcpl\n\tld e,a\n"
                  "\tld a,d\n\tcpl\n\tld d,a\n", out);
        } else if (insn->immediate == '!' && source_wide && !target_wide) {
            label = new_label();
            mir_stream_puts("\tld a,d\n\tor e\n\tor h\n\tor l\n\tld hl,0\n", out);
            mir_stream_printf(out, "\tjp nz, L%d\n\tinc hl\nL%d:\n", label, label);
        } else {
            return 0;
        }
        if (!(target_wide
              ? mir_emit_hl_de_to_wide_home(out, insn->dst)
              : mir_emit_hl_to_home(out, insn->dst)))
            return 0;
        if (preserve_bc) mir_stream_puts("\tpop bc\n", out);
        if (preserve_de) mir_stream_puts("\tpop de\n", out);
        if (preserve_hl) mir_stream_puts("\tpop hl\n", out);
        if (preserve_bc_iy) mir_stream_puts("\tpop bc\n\tpop iy\n", out);
        if (preserve_hl_de) mir_stream_puts("\tpop hl\n\tpop de\n", out);
        return 1;
    }

    if (insn->immediate == 0) {
        /* Cast in the 16-bit home subset: usually a no-op, except a cast to
         * _Bool must normalize any nonzero value to exactly 1 (C requires
         * every _Bool object to hold only 0 or 1). Matches mir_emit_cast's
         * spilled-scalar-cfg handling of the same case (MIR_UNARY op=0
         * with a bool destination and non-bool source). */
        if (mir_byte_cast_needs_no_extension(insn)) {
            /* Only the low byte is observed. */
        } else if (type_is_bool(insn->type) &&
            !type_is_bool(source != NULL ? source->type : 0)) {
            narrow_cast = MIR_NARROW_CAST_BOOL;
        } else if (type_size(insn->type) == 1 &&
                   !mir_value_is_normalized_byte(insn->src1, insn->type, 0)) {
            narrow_cast = MIR_NARROW_CAST_EXTEND_TARGET;
        } else if (type_size(source_type) == 1 &&
                   type_size(insn->type) == 2 &&
                   !mir_value_is_normalized_byte(insn->src1, source_type, 0)) {
            narrow_cast = MIR_NARROW_CAST_EXTEND_SOURCE;
        }
    }
    /* A cast or unary plus that converts nothing is a move between homes:
     * copy the pair directly, or emit nothing when it is already there. */
    if ((insn->immediate == 0 || insn->immediate == '+') &&
        narrow_cast == MIR_NARROW_CAST_NONE &&
        mir_homed_direct_color(insn->src1) >= 0 &&
        mir_homed_direct_color(insn->dst) >= 0) {
        mir_emit_homed_direct_copy(out, mir_homed_direct_color(insn->dst),
                                   mir_homed_direct_color(insn->src1));
        return 1;
    }
    if (preserve_hl_de)
        mir_stream_puts("\tpush de\n\tpush hl\n", out);
    if (preserve_hl)
        mir_stream_puts("\tpush hl\n", out);
    if (!mir_emit_home_to_hl(out, insn->src1))
        return 0;
    if (insn->immediate == 0) {
        if (narrow_cast == MIR_NARROW_CAST_BOOL) {
            label = new_label();
            mir_stream_puts("\tld a,h\n\tor l\n\tld hl,0\n", out);
            mir_stream_printf(out, "\tjp z, L%d\n\tinc hl\nL%d:\n", label, label);
        } else if (narrow_cast == MIR_NARROW_CAST_EXTEND_TARGET) {
            mir_emit_byte_extension(out, MIR_COLOR_HL, insn->type);
        } else if (narrow_cast == MIR_NARROW_CAST_EXTEND_SOURCE) {
            mir_emit_byte_extension(out, MIR_COLOR_HL, source_type);
        }
    } else if (insn->immediate == '+') {
        /* Unary plus: no-op. */
    } else if (insn->immediate == '-') {
        mir_stream_puts("\txor a\n\tsub l\n\tld l,a\n\tsbc a,a\n\tsub h\n\tld h,a\n", out);
    } else if (insn->immediate == '~') {
        mir_stream_puts("\tld a,l\n\tcpl\n\tld l,a\n\tld a,h\n\tcpl\n\tld h,a\n", out);
    } else if (insn->immediate == '!') {
        label = new_label();
        mir_stream_puts("\tld a,h\n\tor l\n\tld hl,0\n", out);
        mir_stream_printf(out, "\tjp nz, L%d\n\tinc hl\nL%d:\n", label, label);
    } else {
        return 0;
    }
    if (!mir_emit_hl_to_home(out, insn->dst))
        return 0;
    if (preserve_hl)
        mir_stream_puts("\tpop hl\n", out);
    if (preserve_hl_de)
        mir_stream_puts("\tpop hl\n\tpop de\n", out);
    return 1;
}

/* Direct homed binaries: a 16-bit add, subtract, or bitwise operation whose
 * result and non-constant operands all live in HL, DE, or BC is emitted in
 * place. Only A, the flags, the destination pair, and an add constant's own
 * reserved home change, so nothing has to be saved, and a constant operand
 * is used as an immediate. */
struct MirHomedDirectBinary {
    int operation;
    int dst_color;
    int left_color;     /* -1: constant held in left_bits */
    int right_color;    /* -1: constant held in right_bits */
    int constant_color; /* own home of an unmaterialized add constant */
    unsigned int left_bits;
    unsigned int right_bits;
};

static int mir_homed_direct_constant(int value, unsigned int *bits)
{
    const struct MirInsn *definition = mir_definition(value);

    if (definition == NULL || definition->opcode != MIR_CONST ||
        type_size(definition->type) > 2)
        return 0;
    *bits = (unsigned int)(definition->immediate & 0xffffL);
    return 1;
}

/* Structural half of the plan: independent of whether a constant operand
 * is materialized, so the constant predicate below can rely on it. */
static int mir_homed_direct_binary_shape(const struct MirInsn *insn)
{
    unsigned int bits;
    int left_constant;
    int right_constant;

    if (insn == NULL || insn->opcode != MIR_BINARY ||
        (insn->immediate != '+' && insn->immediate != '-' &&
         insn->immediate != '&' && insn->immediate != '|' &&
         insn->immediate != '^') ||
        type_size(insn->type) != 2 || type_is_float(insn->type) ||
        type_size(insn->secondary_offset) > 2 ||
        type_is_float(insn->secondary_offset) ||
        mir_homed_direct_color(insn->dst) < 0)
        return 0;
    left_constant = mir_homed_direct_constant(insn->src1, &bits);
    right_constant = mir_homed_direct_constant(insn->src2, &bits);
    if (left_constant && right_constant)
        return 0;
    return (left_constant || mir_homed_direct_color(insn->src1) >= 0) &&
           (right_constant || mir_homed_direct_color(insn->src2) >= 0);
}

static int mir_homed_byte_unit_shape(const struct MirInsn *insn)
{
    return insn!=NULL && insn->opcode==MIR_BINARY &&
        mir_binary_is_byte_unit_update(insn) &&
        mir_homed_direct_color(insn->src1)>=0 &&
        mir_homed_direct_color(insn->dst)>=0;
}

static int mir_homed_byte_unit_preserves_zero_high(const struct MirInsn *insn)
{
    const struct MirInsn *phi=mir_definition(insn->src1);
    int entry;
    if (mir_value_is_normalized_byte(insn->src1,insn->type,0)) return 1;
    if (phi==NULL || phi->opcode!=MIR_PHI || phi->type!=insn->type)
        return 0;
    if (phi->src1==insn->dst) entry=phi->src2;
    else if (phi->src2==insn->dst) entry=phi->src1;
    else return 0;
    /* Induction: the entry has H=0, and this update changes only the low
     * byte. Register liveness protects the high byte around the loop. */
    return mir_value_is_normalized_byte(entry,insn->type,0);
}

static int mir_emit_homed_byte_unit(MirStream *out,const struct MirInsn *insn)
{
    int src,dst;
    const char *low,*high;
    if (!mir_homed_byte_unit_shape(insn)) return 0;
    src=mir_homed_direct_color(insn->src1); dst=mir_homed_direct_color(insn->dst);
    mir_emit_homed_direct_copy(out,dst,src);
    low=dst==MIR_COLOR_HL?"l":dst==MIR_COLOR_DE?"e":"c";
    high=dst==MIR_COLOR_HL?"h":dst==MIR_COLOR_DE?"d":"b";
    mir_stream_printf(out,"\t%s %s\n",insn->immediate=='+'?"inc":"dec",low);
    if ((insn->type&TYPE_UNSIGNED)!=0) {
        if (!mir_homed_byte_unit_preserves_zero_high(insn))
            mir_stream_printf(out,"\tld %s,0\n",high);
    } else mir_emit_byte_extension(out,dst,insn->type);
    return 1;
}

/* Whether adding or subtracting `bits` by inc or dec steps beats a register
 * add: only HL adds in one byte, the other pairs exchange with it first. */
static int mir_homed_direct_steps_beat_add(unsigned int bits, int dst_color)
{
    unsigned int steps = bits <= 3u ? bits : 0x10000u - bits;

    return steps == 1u || (steps <= 3u && dst_color != MIR_COLOR_HL);
}

/* Whether insn adds or subtracts the constant `value` by such steps. */
static int mir_homed_direct_steps_use(const struct MirInsn *insn, int value,
                                      unsigned int bits)
{
    return ((insn->immediate == '+' && insn->src1 != insn->src2) ||
            (insn->immediate == '-' && insn->src1 != value)) &&
           mir_homed_direct_steps_beat_add(bits,
                                           mir_homed_direct_color(insn->dst));
}

/* A constant whose every use is a direct binary is never read from its
 * home, so its MIR_CONST need not load one. The home stays reserved for the
 * constant's live range, which lets an add borrow it as the addend pair.
 * Regional plans rehome values between regions, so they keep the load. */
int mir_homed_direct_binary_only_constant(int value)
{
    unsigned int bits;
    int instruction;
    int steps_only;
    int unseen;

    if (mir_regional_home_plan_is_active() ||
        !mir_homed_direct_constant(value, &bits))
        return 0;
    /* Only inc and dec steps do without a home in HL, DE or BC. */
    steps_only = mir_homed_direct_color(value) < 0;
    if (steps_only && !mir_homed_direct_steps_beat_add(bits, -1))
        return 0;
    unseen = mir_value_use_count(value);
    if (unseen == 0)
        return 0;
    for (instruction = (int)(mir_definition(value) - mir.insns) + 1;
         instruction < mir.count && unseen > 0; ++instruction) {
        const struct MirInsn *insn = &mir.insns[instruction];

        if (insn->src1 != value && insn->src2 != value)
            continue;
        if (!mir_homed_byte_unit_shape(insn) &&
            (!mir_homed_direct_binary_shape(insn) ||
             (steps_only && !mir_homed_direct_steps_use(insn, value, bits))))
            return 0;
        unseen -= (insn->src1 == value) + (insn->src2 == value);
    }
    return unseen == 0;
}

static int mir_homed_direct_binary_plan(const struct MirInsn *insn,
                                        struct MirHomedDirectBinary *plan)
{
    int left_constant;
    int right_constant;
    int additive;

    if (!mir_homed_direct_binary_shape(insn))
        return 0;
    plan->operation = (int)insn->immediate;
    plan->dst_color = mir_homed_direct_color(insn->dst);
    plan->constant_color = -1;
    plan->left_bits = 0;
    plan->right_bits = 0;
    left_constant = mir_homed_direct_constant(insn->src1, &plan->left_bits);
    right_constant = mir_homed_direct_constant(insn->src2, &plan->right_bits);
    plan->left_color = left_constant ? -1 : mir_homed_direct_color(insn->src1);
    plan->right_color =
        right_constant ? -1 : mir_homed_direct_color(insn->src2);
    additive = plan->operation == '+' || plan->operation == '-';
    /* A materialized add constant is an ordinary register operand unless a few
     * steps are cheaper; an unmaterialized one is an immediate that may borrow
     * its own home. */
    if (left_constant && additive &&
        (plan->operation != '+' ||
         !mir_homed_direct_steps_beat_add(plan->left_bits, plan->dst_color))) {
        if (!mir_homed_direct_binary_only_constant(insn->src1)) {
            plan->left_color = mir_homed_direct_color(insn->src1);
            if (plan->left_color < 0)
                return 0;
        } else if (plan->operation == '+') {
            plan->constant_color = mir_homed_direct_color(insn->src1);
        }
    }
    if (right_constant && additive &&
        !mir_homed_direct_steps_beat_add(plan->right_bits, plan->dst_color)) {
        if (!mir_homed_direct_binary_only_constant(insn->src2)) {
            plan->right_color = mir_homed_direct_color(insn->src2);
            if (plan->right_color < 0)
                return 0;
        } else {
            plan->constant_color = mir_homed_direct_color(insn->src2);
        }
    }
    if (plan->operation != '-' && plan->left_color < 0) {
        /* Commutative: keep the constant on the right. */
        plan->left_color = plan->right_color;
        plan->right_color = -1;
        plan->right_bits = plan->left_bits;
        plan->left_bits = 0;
    }
    if (plan->operation == '-' && plan->right_color < 0) {
        plan->operation = '+';
        plan->right_bits = (0u - plan->right_bits) & 0xffffu;
    }
    return 1;
}

/* The pair that holds `color` while HL and DE are exchanged. */
static int mir_homed_direct_exchanged(int color)
{
    return color == MIR_COLOR_HL ? MIR_COLOR_DE :
           color == MIR_COLOR_DE ? MIR_COLOR_HL : color;
}

static void mir_emit_homed_direct_operand(MirStream *out, const char *prefix,
                                          int color, unsigned int bits,
                                          int high)
{
    if (color < 0)
        mir_stream_printf(out, "\t%s%u\n", prefix,
                          high ? (bits >> 8) & 0xffu : bits & 0xffu);
    else
        mir_stream_printf(out, "\t%s%c\n", prefix,
                          mir_homed_direct_pair(color)[high ? 0 : 1]);
}

/* One result byte of a bitwise operation with a constant right operand. */
static void mir_emit_homed_direct_mask_byte(
    MirStream *out, const struct MirHomedDirectBinary *plan, int high)
{
    unsigned int mask =
        high ? (plan->right_bits >> 8) & 0xffu : plan->right_bits & 0xffu;
    char dst = mir_homed_direct_pair(plan->dst_color)[high ? 0 : 1];
    char src = mir_homed_direct_pair(plan->left_color)[high ? 0 : 1];
    unsigned int identity = plan->operation == '&' ? 0xffu : 0u;
    const char *mnemonic = plan->operation == '&' ? "and" :
                           plan->operation == '|' ? "or" : "xor";

    if (mask == identity) {
        if (dst != src)
            mir_stream_printf(out, "\tld %c,%c\n", dst, src);
    } else if (plan->operation != '^' && mask == (identity ^ 0xffu)) {
        mir_stream_printf(out, "\tld %c,%u\n", dst, mask);
    } else if (plan->operation == '^' && mask == 0xffu) {
        mir_stream_printf(out, "\tld a,%c\n\tcpl\n\tld %c,a\n", src, dst);
    } else {
        mir_stream_printf(out, "\tld a,%c\n\t%s %u\n\tld %c,a\n",
                          src, mnemonic, mask, dst);
    }
}

static void mir_emit_homed_direct_bytewise(
    MirStream *out, const struct MirHomedDirectBinary *plan)
{
    const char *dst = mir_homed_direct_pair(plan->dst_color);
    const char *low = plan->operation == '+' ? "add a," :
                      plan->operation == '-' ? "sub " :
                      plan->operation == '&' ? "and " :
                      plan->operation == '|' ? "or " : "xor ";
    const char *high = plan->operation == '+' ? "adc a," :
                       plan->operation == '-' ? "sbc a," : low;

    mir_emit_homed_direct_operand(out, "ld a,", plan->left_color,
                                  plan->left_bits, 0);
    mir_emit_homed_direct_operand(out, low, plan->right_color,
                                  plan->right_bits, 0);
    mir_stream_printf(out, "\tld %c,a\n", dst[1]);
    mir_emit_homed_direct_operand(out, "ld a,", plan->left_color,
                                  plan->left_bits, 1);
    mir_emit_homed_direct_operand(out, high, plan->right_color,
                                  plan->right_bits, 1);
    mir_stream_printf(out, "\tld %c,a\n", dst[0]);
}

/* `add hl,rr` with the destination pair exchanged into HL when it is DE.
 * `left` is already in the destination pair. */
static void mir_emit_homed_direct_add_pair(MirStream *out, int dst_color,
                                           int right_color)
{
    if (dst_color == MIR_COLOR_HL) {
        mir_stream_printf(out, "\tadd hl,%s\n",
                          mir_homed_direct_pair(right_color));
        return;
    }
    mir_stream_printf(out, "\tex de,hl\n\tadd hl,%s\n\tex de,hl\n",
                      mir_homed_direct_pair(
                          mir_homed_direct_exchanged(right_color)));
}

static int mir_emit_homed_direct_binary(MirStream *out,
                                        const struct MirInsn *insn)
{
    struct MirHomedDirectBinary plan;
    int in_place_pair;

    if (!mir_homed_direct_binary_plan(insn, &plan))
        return 0;
    if (plan.operation != '+') {
        if (plan.right_color < 0 && plan.operation != '-') {
            mir_emit_homed_direct_mask_byte(out, &plan, 0);
            mir_emit_homed_direct_mask_byte(out, &plan, 1);
        } else if (plan.operation == '-' &&
                   plan.dst_color == MIR_COLOR_HL &&
                   plan.left_color == MIR_COLOR_HL &&
                   plan.right_color != MIR_COLOR_HL) {
            mir_stream_printf(out, "\tor a\n\tsbc hl,%s\n",
                              mir_homed_direct_pair(plan.right_color));
        } else {
            mir_emit_homed_direct_bytewise(out, &plan);
        }
        return 1;
    }
    if (plan.right_color < 0) {
        unsigned int addend = plan.right_bits;
        unsigned int steps = addend <= 3u ? addend : 0x10000u - addend;
        const char *dst = mir_homed_direct_pair(plan.dst_color);

        if (steps <= 3u) {
            mir_emit_homed_direct_copy(out, plan.dst_color, plan.left_color);
            while (steps-- > 0)
                mir_stream_printf(out, "\t%s %s\n",
                                  addend <= 3u ? "inc" : "dec", dst);
            return 1;
        }
        /* Borrow the constant's own reserved home as the addend pair. */
        if (plan.constant_color >= 0 &&
            plan.constant_color != plan.left_color &&
            (plan.dst_color == MIR_COLOR_HL ||
             (plan.dst_color == MIR_COLOR_DE &&
              plan.left_color == MIR_COLOR_DE))) {
            if (plan.constant_color == MIR_COLOR_HL &&
                plan.dst_color == MIR_COLOR_HL) {
                mir_stream_printf(out, "\tld hl,%u\n\tadd hl,%s\n", addend,
                                  mir_homed_direct_pair(plan.left_color));
                return 1;
            }
            mir_emit_homed_direct_copy(out, plan.dst_color, plan.left_color);
            mir_stream_printf(out, "\tld %s,%u\n",
                              mir_homed_direct_pair(plan.constant_color),
                              addend);
            mir_emit_homed_direct_add_pair(out, plan.dst_color,
                                           plan.constant_color);
            return 1;
        }
        mir_emit_homed_direct_bytewise(out, &plan);
        return 1;
    }
    /* Register add: put an operand that already sits in the destination
     * pair on the left so the 16-bit add can run in place. */
    if (plan.right_color == plan.dst_color) {
        int color = plan.left_color;

        plan.left_color = plan.right_color;
        plan.right_color = color;
    }
    in_place_pair = plan.dst_color == MIR_COLOR_HL ||
                    (plan.dst_color == MIR_COLOR_DE &&
                     plan.left_color == MIR_COLOR_DE);
    if (!in_place_pair) {
        mir_emit_homed_direct_bytewise(out, &plan);
        return 1;
    }
    mir_emit_homed_direct_copy(out, plan.dst_color, plan.left_color);
    mir_emit_homed_direct_add_pair(out, plan.dst_color, plan.right_color);
    return 1;
}

int mir_emit_homed_binary_instruction(MirStream *out,
                                      const struct MirInsn *insn,
                                      int allow_comparison)
{
    int instruction = (int)(insn - mir.insns);
    int left = insn->src1;
    int right = insn->src2;
    int commutative = insn->immediate == '+' || insn->immediate == '&' ||
                      insn->immediate == '|' || insn->immediate == '^' ||
                      insn->immediate == TOK_EQ || insn->immediate == TOK_NE ||
                      insn->immediate == '*';
    const char *runtime_helper =
        insn->immediate == '*' ? "__mulu" :
        insn->immediate == '/' ?
            ((insn->type & TYPE_UNSIGNED) != 0 ? "__divu" : "__divs") :
        insn->immediate == '%' ?
            ((insn->type & TYPE_UNSIGNED) != 0 ? "__modu" : "__mods") : NULL;
    int preserve_hl_de;
    int preserve_hl;
    int preserve_de;
    const struct MirInsn *right_definition;
    int comparison_unsigned;
    int biased_right_constant;
    int byte_unit_update = mir_binary_is_byte_unit_update(insn);

    if (mir_emit_homed_byte_unit(out,insn))
        return 1;
    if (allow_comparison && mir_emit_homed_immediate_value(out,insn))
        return 1;
    if (mir_emit_homed_direct_binary(out, insn))
        return 1;
    if (mir.allocation_colors[right] == MIR_COLOR_HL) {
        int temporary;
        if (!commutative && runtime_helper == NULL)
            return 0;
        if (commutative) {
            /* The direct byte update is valid only while the original lhs
             * remains in HL. Swapping a constant RHS into HL requires the
             * ordinary 16-bit operation. */
            byte_unit_update = 0;
            temporary = left;
            left = right;
            right = temporary;
        }
    }
        preserve_hl_de =
            mir_home_color_live_across(instruction, MIR_COLOR_HL_DE);
        preserve_hl = !preserve_hl_de &&
            mir.allocation_colors[insn->dst] != MIR_COLOR_HL &&
            !(mir.allocation_colors[left] == MIR_COLOR_HL &&
              !mir_value_live_out_of_instruction(left, instruction));
        preserve_de = !preserve_hl_de &&
            mir.allocation_colors[insn->dst] != MIR_COLOR_DE &&
            !(mir.allocation_colors[right] == MIR_COLOR_DE &&
              !mir_value_live_out_of_instruction(right, instruction));
        right_definition = mir_definition(right);
        comparison_unsigned = mir_type_uses_unsigned_comparison(
            insn->secondary_offset);
        biased_right_constant = allow_comparison && !comparison_unsigned &&
                                (insn->immediate == '<' ||
                                 insn->immediate == TOK_GE) &&
                                right_definition != NULL &&
                                right_definition->opcode == MIR_CONST;
    if (preserve_hl_de)
        mir_stream_puts("\tpush de\n\tpush hl\n", out);
    if (preserve_hl)
        mir_stream_puts("\tpush hl\n", out);
    if (preserve_de)
        mir_stream_puts("\tpush de\n", out);
    if (runtime_helper != NULL &&
        mir.allocation_colors[right] == MIR_COLOR_HL &&
        !commutative) {
        if (!mir_emit_home_push(out, right) ||
            !mir_emit_home_to_hl(out, left))
            return 0;
        mir_stream_puts("\tpop de\n", out);
    } else if (!mir_emit_home_to_hl(out, left)) {
        return 0;
    } else if (biased_right_constant) {
        mir_stream_printf(out, "\tld de,%ld\n",
                (right_definition->immediate ^ 0x8000L) & 0xffffL);
    } else if (!mir_emit_home_to_de(out, right)) {
        return 0;
    }
    if (byte_unit_update)
        mir_stream_puts(insn->immediate == '+'
            ? "\tinc l ;@dcc.mir byte-unit-update\n"
            : "\tdec l ;@dcc.mir byte-unit-update\n", out);
    else if (runtime_helper != NULL)
        mir_emit_runtime_call(out, runtime_helper);
    else if (insn->immediate == '+')
        mir_stream_puts("\tadd hl,de\n", out);
    else if (insn->immediate == '-')
        mir_stream_puts("\tor a\n\tsbc hl,de\n", out);
    else if (insn->immediate == '&') {
        /* Item T48 (mir-text-size-plan.md): same byte-skip mask
         * optimization as the other three scalar/wide '&' call sites
         * (mir_emit_scalar_value above, and the two dcc_mir_spilled_cfg.c
         * sites) - this is the homed-scalar-cfg selector's own copy,
         * needed because it is tried before spilled-scalar-cfg and
         * so intercepts small straight-line functions like `x & 0xFF`
         * first. DE already holds right's materialized value from the
         * unconditional mir_emit_home_to_de call above (that redundant
         * load is the same deliberately deferred residual already
         * documented at the other call sites) - only the actual AND
         * instruction sequence is improved here. */
        if (right_definition != NULL && right_definition->opcode == MIR_CONST)
            mir_emit_word_and_constant(
                out, 'h', 'l',
                (unsigned int)(right_definition->immediate & 0xffffL));
        else
            mir_stream_puts("\tld a,h\n\tand d\n\tld h,a\n\tld a,l\n\tand e\n\tld l,a\n", out);
    }
    else if (insn->immediate == '|')
        mir_stream_puts("\tld a,h\n\tor d\n\tld h,a\n\tld a,l\n\tor e\n\tld l,a\n", out);
    else if (insn->immediate == '^')
        mir_stream_puts("\tld a,h\n\txor d\n\tld h,a\n\tld a,l\n\txor e\n\tld l,a\n", out);
    else if (allow_comparison &&
             (insn->immediate == TOK_EQ || insn->immediate == TOK_NE ||
              insn->immediate == '<' || insn->immediate == '>' ||
              insn->immediate == TOK_LE || insn->immediate == TOK_GE)) {
        if (biased_right_constant)
            mir_emit_scalar_compare_biased_right(
                out, (int)insn->immediate);
        else
            mir_emit_scalar_compare(out, (int)insn->immediate,
                                    comparison_unsigned);
    } else {
        return 0;
    }
    mir_emit_byte_arithmetic_result(out, insn, byte_unit_update);
    if (!mir_emit_hl_to_home(out, insn->dst))
        return 0;
    if (preserve_de)
        mir_stream_puts("\tpop de\n", out);
    if (preserve_hl)
        mir_stream_puts("\tpop hl\n", out);
    if (preserve_hl_de)
        mir_stream_puts("\tpop hl\n\tpop de\n", out);
    return 1;
}

int mir_emit_homed_constant_binary_instruction(MirStream *out,
                                                const struct MirInsn *insn,
                                                int operation, long value)
{
    int instruction = (int)(insn - mir.insns);
    unsigned long multiplier = (unsigned long)value & 0xffffUL;
    int uses_de = operation == '*' && multiplier != 0 &&
                  (multiplier & (multiplier - 1)) != 0;
    int preserve_hl_de =
        mir_home_color_live_across(instruction, MIR_COLOR_HL_DE);
    int preserve_hl =
        !preserve_hl_de &&
        mir.allocation_colors[insn->dst] != MIR_COLOR_HL &&
        mir_home_color_live_across(instruction, MIR_COLOR_HL);
    int preserve_de =
        !preserve_hl_de &&
        uses_de && mir.allocation_colors[insn->dst] != MIR_COLOR_DE &&
        mir_home_color_live_across(instruction, MIR_COLOR_DE);

    if (preserve_hl_de)
        mir_stream_puts("\tpush de\n\tpush hl\n", out);
    if (preserve_hl)
        mir_stream_puts("\tpush hl\n", out);
    if (preserve_de)
        mir_stream_puts("\tpush de\n", out);
    if (!mir_emit_home_to_hl(out, insn->src1))
        return 0;
    if (operation == '*')
        mir_emit_mul_hl_const(out, multiplier);
    else if (!mir_emit_scalar_bit_window(out, insn, value))
        mir_emit_scalar_shift_by_constant(
            out, operation,
            (insn->secondary_offset & TYPE_UNSIGNED) != 0, value);
    if (!mir_emit_hl_to_home(out, insn->dst))
        return 0;
    if (preserve_de)
        mir_stream_puts("\tpop de\n", out);
    if (preserve_hl)
        mir_stream_puts("\tpop hl\n", out);
    if (preserve_hl_de)
        mir_stream_puts("\tpop hl\n\tpop de\n", out);
    return 1;
}

/* Count comparisons that require the general two-operand path rather than
 * the direct zero-test form. The selector uses this structural signal when
 * arbitrating homed and spilled candidates. */
static int mir_compare_is_general_form(int compare_index)
{
    const struct MirInsn *compare = &mir.insns[compare_index];
    const struct MirInsn *right_definition = mir_definition(compare->src2);
    if (right_definition != NULL && right_definition->opcode == MIR_CONST &&
        right_definition->immediate == 0 &&
        mir.allocation_colors[compare->src1] == MIR_COLOR_HL)
        return 0;
    return 1;
}

static int mir_homed_scalar_dag_home_is_emittable(int value)
{
    return value >= 0 && value < mir.next_value &&
           mir.allocation_colors[value] >= MIR_COLOR_HL &&
           mir.allocation_colors[value] <= MIR_COLOR_IY;
}

static int mir_homed_scalar_dag_promoted_type(int type)
{
    if (type_size(type) == 1)
        return TYPE_INT;
    return TYPE_INT | (type & TYPE_UNSIGNED);
}

static int mir_homed_scalar_dag_identity_conversion(int source_type,
                                                    int target_type)
{
    if (!mir_scalar_dag_type_is_emittable(source_type) ||
        !mir_scalar_dag_type_is_emittable(target_type))
        return 0;
    if (type_is_bool(target_type))
        return type_is_bool(source_type);
    if (type_size(target_type) == 2)
        return 1;
    return source_type == target_type;
}

static int mir_homed_scalar_dag_constant_is_normalized(
    int type, long value)
{
    unsigned long mask = type_size(type) == 1 ? 0xffUL : 0xffffUL;
    unsigned long bits = (unsigned long)value & mask;

    if (type_is_bool(type))
        return value == 0 || value == 1;
    if ((type & TYPE_UNSIGNED) == 0 &&
        (bits & (type_size(type) == 1 ? 0x80UL : 0x8000UL)) != 0)
        bits |= ~mask;
    return (long)bits == value;
}

static int mir_homed_scalar_dag_name_is_terminated(const char name[64])
{
    return memchr(name, 0, 64) != NULL;
}

static int mir_homed_scalar_dag_parameter_is_volatile(
    const struct MirObject *object)
{
    int declared;

    for (declared = 0; declared < mir.declared_count; ++declared)
        if (mir_homed_scalar_dag_name_is_terminated(
                mir.declared_names[declared]) &&
            !strcmp(mir.declared_names[declared], object->name) &&
            mir.declared_is_volatile[declared])
            return 1;
    return 0;
}

static int mir_homed_scalar_dag_preflight(int *uses_iy_out,
                                          int *frameless_out)
{
    /* The only production caller caps general-rollout graphs at 64 MIR
     * instructions before reaching this dedicated emitter. */
    enum { MIR_HOMED_SCALAR_DAG_MAX_VALUES = 64 };
    int definitions[MIR_HOMED_SCALAR_DAG_MAX_VALUES];
    int last_uses[MIR_HOMED_SCALAR_DAG_MAX_VALUES];
    int owners[4] = {-1, -1, -1, -1};
    int parameter_count = 0;
    int operation_count = 0;
    int label_count = 0;
    int return_value = -1;
    int terminated = 0;
    int saw_body = 0;
    long long local_bytes;
    int effective_local_bytes;
    int uses_iy = 0;
    int frameless;
    int i;

    if (mir.insns == NULL || mir.count <= 0 ||
        mir.count > mir.capacity ||
        mir.count > MIR_HOMED_SCALAR_DAG_MAX_VALUES ||
        mir.next_value <= 0 || mir.next_value > mir.count ||
        mir.next_value > mir.allocation_capacity ||
        mir.next_value > MIR_HOMED_SCALAR_DAG_MAX_VALUES ||
        mir.next_label != 1 ||
        mir.object_count < 0 ||
        mir.object_count > (int)(sizeof(mir.objects) / sizeof(mir.objects[0])) ||
        mir.declared_count < 0 || mir.declared_count > mir.declared_capacity ||
        mir.allocation_spill_count != 0 ||
        mir.allocation_colors == NULL ||
        mir.aggregate_temp_bytes != 0)
        return 0;
    local_bytes = (long long)mir.local_bytes - mir.dead_local_suffix_bytes;
    if (local_bytes < 0 || local_bytes > MIR_MAX_FRAME_BYTES ||
        (mir.return_type & 15) != TYPE_INT ||
        type_ptr_depth(mir.return_type) != 0 ||
        !mir_scalar_dag_type_is_emittable(mir.return_type))
        return 0;
    effective_local_bytes = (int)local_bytes;
    for (i = 0; i < mir.declared_count; ++i)
        if (!mir_homed_scalar_dag_name_is_terminated(
                mir.declared_names[i]))
            return 0;
    for (i = 0; i < mir.next_value; ++i) {
        definitions[i] = -1;
        last_uses[i] = -1;
    }
    for (i = 0; i < mir.count; ++i) {
        const struct MirInsn *insn = &mir.insns[i];
        const struct MirInsn *source;
        const struct MirObject *object;
        int common_type;
        int declared;

        if ((insn->opcode == MIR_RETURN
                 ? insn->successor_count != 0
                 : (insn->successor_count != 1 ||
                    insn->successors[0] != i + 1)) ||
            (terminated && insn->opcode != MIR_NOP))
            return 0;
        if (insn->dst >= 0 &&
            (insn->dst >= mir.next_value ||
             definitions[insn->dst] >= 0 ||
             type_ptr_depth(insn->type) != 0 ||
             !mir_scalar_dag_type_is_emittable(insn->type)))
            return 0;
        switch (insn->opcode) {
        case MIR_NOP:
            if (insn->dst >= 0)
                return 0;
            break;
        case MIR_LABEL:
            if (insn->dst >= 0 || label_count != 0 || insn->label != 0 ||
                saw_body)
                return 0;
            ++label_count;
            break;
        case MIR_PARAM:
            if (insn->dst < 0 ||
                insn->object < 0 || insn->object >= mir.object_count)
                return 0;
            object = &mir.objects[insn->object];
            if (object->storage != SC_PARAM ||
                object->type != insn->type ||
                object->entry_value != insn->dst ||
                object->name[0] == 0 ||
                !mir_homed_scalar_dag_name_is_terminated(object->name) ||
                !mir_homed_scalar_dag_name_is_terminated(insn->name) ||
                strcmp(object->name, insn->name) != 0 ||
                type_ptr_depth(object->type) != 0 ||
                !mir_scalar_dag_type_is_emittable(object->type) ||
                object->offset < 2 || object->offset > 32767 ||
                mir_homed_scalar_dag_parameter_is_volatile(object))
                return 0;
            for (declared = 0; declared < mir.declared_count; ++declared)
                if (!strcmp(mir.declared_names[declared], object->name) &&
                    (mir.declared_storage[declared] != SC_PARAM ||
                     mir.declared_types[declared] != object->type))
                    return 0;
            ++parameter_count;
            saw_body = 1;
            break;
        case MIR_CONST:
            if (insn->dst < 0 ||
                !mir_homed_scalar_dag_constant_is_normalized(
                    insn->type, insn->immediate))
                return 0;
            saw_body = 1;
            break;
        case MIR_UNARY:
            if (insn->dst < 0 || insn->src1 < 0 ||
                insn->src1 >= mir.next_value ||
                definitions[insn->src1] < 0)
                return 0;
            source = &mir.insns[definitions[insn->src1]];
            if (insn->immediate == 0) {
                if (!mir_homed_scalar_dag_identity_conversion(
                        source->type, insn->type))
                    return 0;
            } else if (insn->immediate == '+' ||
                       insn->immediate == '-' ||
                       insn->immediate == '~') {
                if (insn->type !=
                    mir_homed_scalar_dag_promoted_type(source->type))
                    return 0;
            } else if (insn->immediate == '!') {
                if (insn->type != TYPE_INT)
                    return 0;
            } else {
                return 0;
            }
            last_uses[insn->src1] = i;
            ++operation_count;
            saw_body = 1;
            break;
        case MIR_BINARY:
            if (insn->dst < 0 ||
                insn->src1 < 0 || insn->src1 >= mir.next_value ||
                insn->src2 < 0 || insn->src2 >= mir.next_value ||
                definitions[insn->src1] < 0 ||
                definitions[insn->src2] < 0)
                return 0;
            if (insn->immediate != '+' && insn->immediate != '-' &&
                insn->immediate != '&' && insn->immediate != '|' &&
                insn->immediate != '^')
                return 0;
            common_type =
                mir_homed_scalar_dag_promoted_type(
                    mir.insns[definitions[insn->src1]].type);
            if ((mir_homed_scalar_dag_promoted_type(
                    mir.insns[definitions[insn->src2]].type) &
                 TYPE_UNSIGNED) != 0)
                common_type |= TYPE_UNSIGNED;
            if (insn->secondary_offset != common_type ||
                insn->type != common_type ||
                mir.allocation_colors[insn->src2] == MIR_COLOR_HL)
                return 0;
            last_uses[insn->src1] = i;
            last_uses[insn->src2] = i;
            ++operation_count;
            saw_body = 1;
            break;
        case MIR_RETURN:
            if (insn->dst >= 0 || return_value >= 0 ||
                insn->src1 < 0 || insn->src1 >= mir.next_value ||
                definitions[insn->src1] < 0 ||
                !mir_homed_scalar_dag_identity_conversion(
                    mir.insns[definitions[insn->src1]].type,
                    mir.return_type))
                return 0;
            return_value = insn->src1;
            last_uses[insn->src1] = i;
            terminated = 1;
            saw_body = 1;
            break;
        default:
            return 0;
        }
        if (insn->dst >= 0) {
            if (!mir_homed_scalar_dag_home_is_emittable(insn->dst))
                return 0;
            definitions[insn->dst] = i;
            if (last_uses[insn->dst] < i)
                last_uses[insn->dst] = i;
            if (mir.allocation_colors[insn->dst] == MIR_COLOR_IY)
                uses_iy = 1;
        }
    }
    if (label_count != 1 || return_value < 0 ||
        (parameter_count == 0 && operation_count == 0))
        return 0;

    for (i = 0; i < mir.count; ++i) {
        const struct MirInsn *insn = &mir.insns[i];
        int color;

        for (color = 0; color < 4; ++color)
            if (owners[color] >= 0 &&
                last_uses[owners[color]] < i)
                owners[color] = -1;
        /* DE-to-HL is a push/pop copy, and binary emission separately saves
         * DE before loading a distinct right operand. Only a live HL source
         * is destructively consumed by these direct operations. */
        if ((insn->opcode == MIR_UNARY ||
             insn->opcode == MIR_BINARY) &&
            last_uses[insn->src1] > i &&
            mir.allocation_colors[insn->src1] == MIR_COLOR_HL)
            return 0;
        if (insn->dst >= 0) {
            color = mir.allocation_colors[insn->dst] - MIR_COLOR_HL;
            if (owners[color] >= 0 &&
                last_uses[owners[color]] > i)
                return 0;
        }
        for (color = 0; color < 4; ++color)
            if (owners[color] >= 0 &&
                last_uses[owners[color]] <= i)
                owners[color] = -1;
        if (insn->dst >= 0 && last_uses[insn->dst] > i) {
            color = mir.allocation_colors[insn->dst] - MIR_COLOR_HL;
            owners[color] = insn->dst;
        }
    }

    frameless = !uses_iy && effective_local_bytes == 0;
    if (frameless) {
        for (i = 0; i < mir.count; ++i)
            if (mir.insns[i].opcode == MIR_PARAM &&
                type_size(mir.objects[mir.insns[i].object].type) != 2)
                frameless = 0;
    }
    if (!frameless) {
        for (i = 0; i < mir.count; ++i)
            if (mir.insns[i].opcode == MIR_PARAM) {
                const struct MirObject *object =
                    &mir.objects[mir.insns[i].object];
                long parameter_offset =
                    (long)object->offset + (uses_iy ? 2L : 0L);
                int width = type_size(object->type);

                if (parameter_offset < -128 ||
                    parameter_offset + width - 1 > 127)
                    return 0;
            }
    }
    *uses_iy_out = uses_iy;
    *frameless_out = frameless;
    return 1;
}


int mir_general_comparison_count(void)
{
    int count = 0;
    int instruction;
    for (instruction = 0; instruction < mir.count; ++instruction) {
        int compare_index;
        if (mir.insns[instruction].opcode != MIR_BRANCH_FALSE)
            continue;
        compare_index = mir_compare_definition_for_branch(instruction);
        if (compare_index >= 0 && mir_compare_is_general_form(compare_index))
            ++count;
    }

    return count;
}

int mir_target_is_noop_fallthrough(int instruction, int target)
{
    int scan;

    if (target <= instruction)
        return 0;
    for (scan = instruction + 1; scan < target; ++scan)
        if (mir.insns[scan].opcode != MIR_NOP &&
            mir.insns[scan].opcode != MIR_LABEL)
            return 0;
    return 1;
}

static int mir_homed_immediate_compare_load_offset(
    const struct MirInsn *compare, int *offset)
{
    const struct MirInsn *load=mir_definition(compare->src1);
    int type,storage,i;
    if (opt_debug || mir_regional_home_plan_is_active() || load==NULL ||
        load->opcode!=MIR_LOAD || load->memory_flags!=0 || load->bit_width!=0 ||
        load->memory_size!=2 || mir_value_use_count(load->dst)!=1 ||
        !mir_scalar_memory_location(load,&type,&storage,offset) ||
        storage!=SC_LOCAL || type_size(type)!=2 ||
        *offset < -128 || *offset+1>127)
        return 0;
    for (i=(int)(load-mir.insns)+1; i<(int)(compare-mir.insns); ++i)
        if (mir.insns[i].opcode!=MIR_NOP && mir.insns[i].opcode!=MIR_CONST)
            return 0;
    return 1;
}

/* All allowed predicates are constant on 255..65535. The caller's private
 * argument copy can therefore be saturated once, retaining every observable
 * comparison while subsequent tests read just its low byte. */
static int mir_homed_parameter_has_byte_partition(int value)
{
    const struct MirInsn *p=mir_definition(value);
    int i,comparisons=0;
    if(!mir_homed_direct_forms || !mir_homed_partition_scope_active ||
       type_size(mir.return_type)==4 || opt_debug || opt_debug_lines ||
       mir_regional_home_plan_is_active() ||
       (mir_home_spill_bytes()==0 && mir_effective_local_bytes()==0) ||
       p==NULL || p->opcode!=MIR_PARAM || p->type!=(TYPE_INT|TYPE_UNSIGNED) ||
       p->memory_flags || p->object<0 || mir_object_address_taken(p->object)) return 0;
    for(i=0;i<mir.count;++i) {
        const struct MirInsn *d=&mir.insns[i],*constant;
        long maximum;
        if(d->opcode==MIR_STORE && (d->object==p->object || !strcmp(d->name,p->name))) return 0;
        if(mir_call_uses_value(d,value)) return 0;
        if(d->src1!=value && d->src2!=value) continue;
        if(d->opcode!=MIR_BINARY || d->src1!=value || !is_cmp_op((int)d->immediate) ||
           d->secondary_offset!=(TYPE_INT|TYPE_UNSIGNED)) return 0;
        constant=mir_definition(d->src2);
        maximum=(d->immediate=='<' || d->immediate==TOK_GE)?255:254;
        if(constant==NULL || constant->opcode!=MIR_CONST || constant->immediate<0 ||
           constant->immediate>maximum) return 0;
        ++comparisons;
    }
    return comparisons>=3;
}

int mir_emit_homed_parameter_byte_partition(MirStream *out,int value)
{
    const struct MirInsn *p;
    int offset,ready;
    if(!mir_homed_parameter_has_byte_partition(value)) return 0;
    p=mir_definition(value);
    offset=mir.objects[p->object].offset+(mir_home_uses_iy()?2:0);
    if(offset< -128 || offset+1>127) return 0;
    ready=new_label();
    mir_stream_printf(out,"\tld a,(ix%+d)\n\tor a\n\tjp z,L%d\n"
                         "\tld (ix%+d),255\nL%d:\n\tld (ix%+d),0\n",
                      offset+1,ready,offset,ready,offset+1);
    return 1;
}

/* Abstract ranges describe C values, not incidental high-byte contents in
 * the accumulator. Comparisons between two 0..255 values need only lows. */
int mir_value_has_unsigned_byte_range(int value,int depth)
{
    const struct MirInsn *d=mir_definition(value),*constant;
    if(d==NULL || depth>12) return 0;
    if(mir_homed_parameter_has_byte_partition(value)) return 1;
    if(d->type==(TYPE_CHAR|TYPE_UNSIGNED)) return 1;
    if(type_size(d->type)!=2 || type_is_float(d->type) || type_ptr_depth(d->type)!=0) return 0;
    if(d->opcode==MIR_CONST) return d->immediate>=0 && d->immediate<=255;
    if(d->opcode==MIR_UNARY) {
        if(d->immediate=='!') return 1;
        if(d->immediate==0) return mir_value_has_unsigned_byte_range(d->src1,depth+1);
        return 0;
    }
    if(d->opcode==MIR_BINARY) {
        if(is_cmp_op((int)d->immediate) || d->immediate==MIR_OP_BYTE_FOLD16) return 1;
        constant=mir_definition(d->src2);
        if(d->immediate=='&' && constant!=NULL && constant->opcode==MIR_CONST &&
           constant->immediate>=0 && constant->immediate<=255) return 1;
        if((d->immediate=='&' || d->immediate=='|' || d->immediate=='^') &&
           mir_value_has_unsigned_byte_range(d->src1,depth+1) &&
           mir_value_has_unsigned_byte_range(d->src2,depth+1)) return 1;
        if(d->immediate==TOK_SHR && d->secondary_offset==(TYPE_INT|TYPE_UNSIGNED) &&
           constant!=NULL && constant->opcode==MIR_CONST &&
           constant->immediate>=8 && constant->immediate<16) return 1;
    }
    return 0;
}

static int mir_value_has_signed_byte_range(int value,int depth)
{
    const struct MirInsn *d=mir_definition(value);
    if(d==NULL || depth>12) return 0;
    if(d->type==TYPE_CHAR) return 1;
    if(type_size(d->type)!=2 || type_is_float(d->type) || type_ptr_depth(d->type)!=0) return 0;
    if(d->opcode==MIR_CONST) return d->immediate>=-128 && d->immediate<=127;
    return d->opcode==MIR_UNARY && d->immediate==0 &&
           mir_value_has_signed_byte_range(d->src1,depth+1);
}

/* Two sign-extended bytes are equal exactly when their low bytes are. The
 * ordered comparisons still need the sign, so only ==/!= qualify. */
int mir_compare_is_signed_byte_equality(const struct MirInsn *compare)
{
    return (compare->immediate==TOK_EQ || compare->immediate==TOK_NE) &&
           type_size(compare->secondary_offset)==2 &&
           !type_is_float(compare->secondary_offset) &&
           type_ptr_depth(compare->secondary_offset)==0 &&
           mir_value_has_signed_byte_range(compare->src1,0) &&
           mir_value_has_signed_byte_range(compare->src2,0);
}

static int mir_homed_readonly_parameter_offset(int value,int *offset)
{
    const struct MirInsn *p=mir_definition(value);
    int i;
    if((!mir_home_uses_iy() && mir_effective_local_bytes()==0 && mir_home_spill_bytes()==0) ||
       p==NULL || p->opcode!=MIR_PARAM || p->memory_flags!=0 || p->object<0 ||
       p->object>=mir.object_count || mir.objects[p->object].storage!=SC_PARAM ||
       type_size(p->type)!=2 || mir_object_address_taken(p->object)) return 0;
    for(i=0;i<mir.count;++i)
        if(mir.insns[i].opcode==MIR_STORE && (mir.insns[i].object==p->object ||
            !strcmp(mir.insns[i].name,p->name))) return 0;
    *offset=mir.objects[p->object].offset+(mir_home_uses_iy()?2:0);
    return *offset>= -128 && *offset+1<=127;
}

/* Read only A/flags while comparing a word home with an immediate. RLA,
 * CCF, RRA toggles the high sign bit while preserving the low-byte borrow. */
static int mir_emit_homed_immediate_flags(MirStream *out,
    const struct MirInsn *compare)
{
    const struct MirInsn *right=mir_definition(compare->src2);
    const struct MirInsn *left=mir_definition(compare->src1);
    const char *lo=NULL,*hi=NULL;
    char low[32],high[32];
    long bound;
    int offset,parameter_offset,operation=(int)compare->immediate;
    int direct_parameter=mir_homed_readonly_parameter_offset(compare->src1,&parameter_offset);
    int reverse;
    int partitioned=mir_homed_parameter_has_byte_partition(compare->src1);
    int unsign=mir_type_uses_unsigned_comparison(compare->secondary_offset);
    if (!mir_homed_direct_forms || type_size(mir.return_type)==4 ||
        right==NULL || right->opcode!=MIR_CONST || left==NULL ||
        type_size(left->type)!=2 || type_is_float(left->type) ||
        (type_ptr_depth(left->type)>0 && operation!=TOK_EQ && operation!=TOK_NE) ||
        type_size(compare->secondary_offset)!=2 ||
        mir_regional_rematerialization_kind(compare->src1)!=MIR_REGIONAL_REMAT_NONE ||
        (mir_is_lazy_parameter(compare->src1) && !direct_parameter)) return 0;
    bound=right->immediate & 65535L;
    /* Nonzero equality already has compact pair/subtract candidates. */
    if ((operation==TOK_EQ || operation==TOK_NE) && bound!=0 && !partitioned) return 0;
    /* The established zero/sign tests already beat a subtract sequence. */
    if (bound==0 && operation!=TOK_EQ && operation!=TOK_NE && !partitioned) return 0;
    reverse=!partitioned && unsign && (operation=='>' || operation==TOK_LE) && (bound&255)==0;
    if (reverse) operation=operation=='>'?'<':TOK_GE;
    else if (operation=='>' || operation==TOK_LE) {
        if (bound==(unsign?65535L:32767L)) return 0;
        bound=(bound+1)&65535L;
        operation=operation=='>'?TOK_GE:'<';
    }
    if (operation!='<' && operation!=TOK_GE && operation!=TOK_EQ && operation!=TOK_NE) return 0;
    /* A byte value needs only its low byte, signed or not. */
    if ((operation=='<' || operation==TOK_GE) && bound>0 && bound<=255 && !reverse &&
        mir_value_has_unsigned_byte_range(compare->src1,0)) partitioned=1;
    if (direct_parameter || mir_homed_immediate_compare_load_offset(compare,&offset)) {
        if(direct_parameter) offset=parameter_offset;
        snprintf(low,sizeof(low),"(ix%+d)",offset);
        snprintf(high,sizeof(high),"(ix%+d)",offset+1);
        lo=low; hi=high;
    } else switch(mir.allocation_colors[compare->src1]) {
    case MIR_COLOR_HL: lo="l";hi="h";break;
    case MIR_COLOR_DE: lo="e";hi="d";break;
    case MIR_COLOR_BC: lo="c";hi="b";break;
    default:
        if (mir_home_is_byte_object(compare->src1) ||
            !mir_home_spill_offset(compare->src1,&offset) ||
            offset < -128 || offset+1>127) return 0;
        snprintf(low,sizeof(low),"(ix%+d)",offset);
        snprintf(high,sizeof(high),"(ix%+d)",offset+1);
        lo=low;hi=high;
    }
    if (out==NULL) return operation;
    if(partitioned) {
        mir_stream_printf(out,"\tld a,%s\n\tcp %ld\n",lo,bound&255L);
    } else if (operation==TOK_EQ || operation==TOK_NE) {
        mir_stream_printf(out,"\tld a,%s\n\tor %s\n",hi,lo);
    } else if (reverse) {
        mir_stream_puts("\txor a\n",out);
        mir_stream_printf(out,"\tsub %s\n\tld a,%ld\n\tsbc a,%s\n",lo,bound>>8,hi);
    } else if ((bound&255)==0) {
        mir_stream_printf(out,"\tld a,%s\n",hi);
        if (!unsign) mir_stream_puts("\txor 128\n",out);
        mir_stream_printf(out,"\tcp %ld\n",(bound>>8)^(unsign?0:128));
    } else {
        mir_stream_printf(out,"\tld a,%s\n\tsub %ld\n\tld a,%s\n",lo,bound&255,hi);
        if (!unsign) mir_stream_puts("\trla\n\tccf\n\trra\n",out);
        mir_stream_printf(out,"\tsbc a,%ld\n",(bound>>8)^(unsign?0:128));
    }
    return operation;
}

static int mir_emit_homed_immediate_value(MirStream *out,const struct MirInsn *insn)
{
    int operation=mir_emit_homed_immediate_flags(NULL,insn),done;
    if (!operation || type_size(insn->type)!=2 ||
        (mir.allocation_colors[insn->dst]>MIR_COLOR_IY)) return 0;
    /* Validate spill materialization before emitting a partial candidate. */
    if (mir.allocation_colors[insn->dst]<0) {
        int offset;
        if (!mir_home_spill_offset(insn->dst,&offset)) return 0;
    }
    mir_emit_homed_immediate_flags(out,insn);
    if ((operation=='<' || operation==TOK_GE) &&
        mir.allocation_colors[insn->dst]>=MIR_COLOR_HL &&
        mir.allocation_colors[insn->dst]<=MIR_COLOR_BC) {
        int color=mir.allocation_colors[insn->dst];
        if (operation==TOK_GE) mir_stream_puts("\tccf\n",out);
        mir_stream_printf(out,"\tld %s,0\n\trl %s\n",
            color==MIR_COLOR_HL?"hl":color==MIR_COLOR_DE?"de":"bc",
            color==MIR_COLOR_HL?"l":color==MIR_COLOR_DE?"e":"c");
        return 1;
    }
    done=new_label();
    if (!mir_emit_constant_to_home(out,insn->dst,0)) return 0;
    mir_stream_printf(out,"\tjp %s, L%d\n",operation==TOK_EQ?"nz":operation==TOK_NE?"z":operation=='<'?"nc":"c",done);
    if (!mir_emit_constant_to_home(out,insn->dst,1)) return 0;
    mir_stream_printf(out,"L%d:\n",done);
    return 1;
}

static int mir_emit_homed_byte_compare(MirStream *out,const struct MirInsn *c,int target);

/* Whether c is a byte equality that only a branch reads, so that a constant
 * operand is an immediate and needs no register. */
static int mir_homed_byte_compare_branches(const struct MirInsn *c)
{
    int branch=mir_next_use(c->dst,-1);
    return (c->immediate==TOK_EQ || c->immediate==TOK_NE) && branch>=0 && mir_next_use(c->dst,branch)<0 &&
        mir.insns[branch].opcode==MIR_BRANCH_FALSE &&
        mir_compare_definition_for_branch(branch)==(int)(c-mir.insns) &&
        mir_emit_homed_byte_compare(NULL,c,0);
}

int mir_homed_immediate_compare_component(int value)
{
    const struct MirInsn *d=mir_definition(value);
    int i,uses=0,offset;
    if (d==NULL || (d->opcode!=MIR_CONST && d->opcode!=MIR_LOAD))
        return 0;
    for (i=mir_next_use(value,-1); i>=0; i=mir_next_use(value,i)) {
        const struct MirInsn *c=&mir.insns[i];
        if (c->opcode!=MIR_BINARY || (!mir_emit_homed_immediate_flags(NULL,c) &&
            (d->opcode!=MIR_CONST || !mir_homed_byte_compare_branches(c))))
            return 0;
        if (d->opcode==MIR_CONST ? c->src2!=value :
            (c->src1!=value || !mir_homed_immediate_compare_load_offset(c,&offset)))
            return 0;
        ++uses;
    }
    return uses>0;
}

static int mir_emit_homed_byte_compare(MirStream *out,const struct MirInsn *c,int target)
{
    int values[2],i,offset,op=(int)c->immediate;
    char operands[2][32];
    const struct MirInsn *bound=mir_definition(c->src2);
    /* A byte below a constant is as cheap in every form, so the plain homed
     * code competes with the spilled code on equal terms. */
    int constant=(op=='<' || op==TOK_GE) && bound!=NULL &&
        bound->opcode==MIR_CONST && bound->immediate>0 &&
        !type_is_float(c->secondary_offset) && !type_ptr_depth(c->secondary_offset);
    if((!mir_homed_direct_forms && !constant) || type_size(c->secondary_offset)!=2 ||
       (!mir_compare_is_signed_byte_equality(c) &&
        (!mir_value_has_unsigned_byte_range(c->src1,0) ||
         !mir_value_has_unsigned_byte_range(c->src2,0))))
        return 0;
    values[0]=c->src1;values[1]=c->src2;
    for(i=0;i<2;++i) {
        int color=mir.allocation_colors[values[i]];
        const struct MirInsn *d=mir_definition(values[i]);
        if(d!=NULL && d->opcode==MIR_CONST) {
            snprintf(operands[i],sizeof(operands[i]),"%ld",d->immediate&255L);
            continue;
        }
        if(mir_is_lazy_parameter(values[i])) return 0;
        if(color==MIR_COLOR_HL) strcpy(operands[i],"l");
        else if(color==MIR_COLOR_DE) strcpy(operands[i],"e");
        else if(color==MIR_COLOR_BC) strcpy(operands[i],"c");
        else {
            if(color==MIR_COLOR_IY || !mir_home_spill_offset(values[i],&offset) ||
               offset< -128 || offset>127) return 0;
            snprintf(operands[i],sizeof(operands[i]),"(ix%+d)",offset);
        }
    }
    if(out==NULL) return 1;
    if(op=='>' || op==TOK_LE) {
        mir_stream_printf(out,"\tld a,%s\n\tcp %s\n",operands[1],operands[0]);
        op=op=='>'?'<':TOK_GE;
    } else mir_stream_printf(out,"\tld a,%s\n\tcp %s\n",operands[0],operands[1]);
    mir_stream_printf(out,"\tjp %s,L%d\n",op==TOK_EQ?"nz":op==TOK_NE?"z":op=='<'?"nc":"c",target);
    return 1;
}

int mir_emit_homed_compare_false(MirStream *out,
                                        const struct MirInsn *compare,
                                        int false_label)
{    int left = compare->src1;    int right = compare->src2;
    int instruction = (int)(compare - mir.insns);
    int operation = (int)compare->immediate;
    const struct MirInsn *right_definition;
    int preserve_hl_de;
    int preserve_hl;
    int preserve_de;
    int is_unsigned;
    int biased_right_constant;

    {
        int direct=mir_emit_homed_immediate_flags(out,compare);
        if (direct) {
            mir_stream_printf(out,"\tjp %s, L%d\n",direct==TOK_EQ?"nz":direct==TOK_NE?"z":direct=='<'?"nc":"c",false_label);
            return 1;
        }
    }
    if(mir_emit_homed_byte_compare(out,compare,false_label)) return 1;
    right_definition = mir_definition(right);
    if (right_definition != NULL && right_definition->opcode == MIR_CONST &&
        right_definition->immediate == 0 &&
        mir.allocation_colors[left] == MIR_COLOR_HL) {
        is_unsigned = mir_type_uses_unsigned_comparison(
            compare->secondary_offset);
        if (operation == '>') {
            if (is_unsigned) {
                mir_stream_puts("\tld a,h\n\tor l\n", out);
                mir_stream_printf(out, "\tjp z, L%d\n", false_label);
            } else {
                mir_stream_puts("\tld a,h\n\tor a\n", out);
                mir_stream_printf(out, "\tjp m, L%d\n", false_label);
                mir_stream_puts("\tor l\n", out);
                mir_stream_printf(out, "\tjp z, L%d\n", false_label);
            }
            return 1;
        }
        if (operation == TOK_GE) {
            if (!is_unsigned) {
                mir_stream_puts("\tbit 7,h\n", out);
                mir_stream_printf(out, "\tjp nz, L%d\n", false_label);
            }
            return 1;
        }
        if (operation == '<') {
            if (is_unsigned) {
                mir_stream_printf(out, "\tjp L%d\n", false_label);
            } else {
                mir_stream_puts("\tbit 7,h\n", out);
                mir_stream_printf(out, "\tjp z, L%d\n", false_label);
            }
            return 1;
        }
        if (operation == TOK_EQ || operation == TOK_NE) {
            mir_stream_puts("\tld a,h\n\tor l\n", out);
            mir_stream_printf(out, operation == TOK_EQ ? "\tjp nz, L%d\n"
                                             : "\tjp z, L%d\n",
                    false_label);
            return 1;
        }
    }

    if (operation == '>' || operation == TOK_LE) {
        int temporary = left;
        left = right;
        right = temporary;
        operation = operation == '>' ? '<' : TOK_GE;
    }
    right_definition = mir_definition(right);
    /* Use the common operand type recorded after integer promotions and
     * usual arithmetic conversions.  Same-width casts do not create a new
     * machine value, so the source definitions can retain the opposite
     * signedness from the comparison required by C. */
    is_unsigned = mir_type_uses_unsigned_comparison(
        compare->secondary_offset);
    biased_right_constant =
        !is_unsigned &&
        (operation == '<' || operation == TOK_GE) &&
        right_definition != NULL &&
        right_definition->opcode == MIR_CONST;

    /* Preserve only values that actually span this comparison. The operands
     * themselves may be clobbered when this is their final use. */
    preserve_hl_de =
        mir_home_color_live_across(instruction, MIR_COLOR_HL_DE);
    preserve_hl = !preserve_hl_de &&
        mir_home_color_live_across(instruction, MIR_COLOR_HL);
    preserve_de = !preserve_hl_de &&
        mir_home_color_live_across(instruction, MIR_COLOR_DE);
    if (preserve_hl_de)
        mir_stream_puts("\tpush de\n\tpush hl\n", out);
    if (preserve_hl)
        mir_stream_puts("\tpush hl\n", out);
    if (preserve_de)
        mir_stream_puts("\tpush de\n", out);
    if (biased_right_constant) {
        if (!mir_emit_home_to_hl(out, left))
            return 0;
        mir_stream_printf(out, "\tld de,%ld\n",
                (right_definition->immediate ^ 0x8000L) & 0xffffL);
        mir_stream_puts("\tld a,h\n\txor 128\n\tld h,a\n", out);
    } else {
        if (!mir_emit_push_home(out, right) ||
            !mir_emit_home_to_hl(out, left))
            return 0;
        mir_stream_puts("\tpop de\n", out);
    }
    if (!biased_right_constant &&
        !is_unsigned && operation != TOK_EQ && operation != TOK_NE)
        mir_stream_puts("\tld a,h\n\txor 128\n\tld h,a\n"
              "\tld a,d\n\txor 128\n\tld d,a\n", out);
    mir_stream_puts("\tor a\n\tsbc hl,de\n", out);
    if (preserve_de)
        mir_stream_puts("\tpop de\n", out);
    if (preserve_hl)
        mir_stream_puts("\tpop hl\n", out);
    if (preserve_hl_de)
        mir_stream_puts("\tpop hl\n\tpop de\n", out);
    if (operation == TOK_EQ)
        mir_stream_printf(out, "\tjp nz, L%d\n", false_label);
    else if (operation == TOK_NE)
        mir_stream_printf(out, "\tjp z, L%d\n", false_label);
    else if (operation == '<')
        mir_stream_printf(out, "\tjp nc, L%d\n", false_label);
    else
        mir_stream_printf(out, "\tjp c, L%d\n", false_label);
    return 1;
}

int mir_try_emit_homed_scalar_dag(MirStream *out)
{
    int uses_iy;
    int frameless;
    int i;

    /* Prove every later helper call before stack-check text, extern state, or
     * generated labels become observable to a declined direct attempt. */
    if (!mir_homed_scalar_dag_preflight(&uses_iy, &frameless))
        return 0;
    if (frameless) {
        if (opt_stack_check)
            mir_emit_runtime_call(out, "__stchk");
    } else {
        mir_emit_home_prologue(out, uses_iy);
    }
    for (i = 0; i < mir.count; ++i) {
        const struct MirInsn *insn = &mir.insns[i];
        const struct MirObject *object;
        int parameter_offset;
        int true_label;

        switch (insn->opcode) {
        case MIR_NOP: case MIR_LABEL:
            break;
        case MIR_PARAM:
            if (insn->object < 0 || insn->object >= mir.object_count)
                return 0;
            object = &mir.objects[insn->object];
            parameter_offset = object->offset + (uses_iy ? 2 : 0);
            if (type_size(object->type) == 1) {
                int preserve_hl = mir.allocation_colors[insn->dst] != MIR_COLOR_HL;
                if (preserve_hl)
                    mir_stream_puts("\tpush hl\n", out);
                mir_stream_printf(out, "\tld l,(ix%+d)\n", parameter_offset);
                if (type_is_bool(object->type)) {
                    true_label = new_label();
                    mir_stream_puts("\tld a,l\n\tor a\n\tld hl,0\n", out);
                    mir_stream_printf(out, "\tjp z, L%d\n\tinc hl\nL%d:\n",
                            true_label, true_label);
                } else if ((object->type & TYPE_UNSIGNED) != 0) {
                    mir_stream_puts("\tld h,0\n", out);
                } else {
                    mir_emit_signed_byte_extend(out);
                }
                if (!mir_emit_hl_to_home(out, insn->dst))
                    return 0;
                if (preserve_hl)
                    mir_stream_puts("\tpop hl\n", out);
                break;
            } else {
                if (!(frameless
                    ? mir_emit_stack_word_param_to_home(
                        out, insn->dst, object->offset)
                    : mir_emit_word_param_to_home(
                        out, insn->dst, parameter_offset)))
                    return 0;
                break;
            }
            break;
        case MIR_CONST:
            if (!mir_emit_constant_to_home(out, insn->dst, insn->immediate))
                return 0;
            break;
        case MIR_UNARY:
            {
            int preserve_hl = mir.allocation_colors[insn->src1] != MIR_COLOR_HL &&
                              mir.allocation_colors[insn->dst] != MIR_COLOR_HL;
            if (preserve_hl)
                mir_stream_puts("\tpush hl\n", out);
            if (!mir_emit_home_to_hl(out, insn->src1))
                return 0;
            if (insn->immediate == '-')
                mir_stream_puts("\txor a\n\tsub l\n\tld l,a\n\tsbc a,a\n\tsub h\n\tld h,a\n", out);
            else if (insn->immediate == '~')
                mir_stream_puts("\tld a,l\n\tcpl\n\tld l,a\n\tld a,h\n\tcpl\n\tld h,a\n", out);
            else if (insn->immediate == '!') {
                true_label = new_label();
                mir_stream_puts("\tld a,h\n\tor l\n\tld hl,0\n", out);
                mir_stream_printf(out, "\tjp nz, L%d\n\tinc hl\nL%d:\n",
                        true_label, true_label);
            }
            if (!mir_emit_hl_to_home(out, insn->dst))
                return 0;
            if (preserve_hl)
                mir_stream_puts("\tpop hl\n", out);
            break;
            }
        case MIR_BINARY:
            {
            int preserve_hl = mir.allocation_colors[insn->src1] != MIR_COLOR_HL &&
                              mir.allocation_colors[insn->dst] != MIR_COLOR_HL;
            int preserve_de = mir.allocation_colors[insn->src2] != MIR_COLOR_DE &&
                              mir.allocation_colors[insn->dst] != MIR_COLOR_DE;
            if (preserve_hl)
                mir_stream_puts("\tpush hl\n", out);
            if (preserve_de)
                mir_stream_puts("\tpush de\n", out);
            if (!mir_emit_home_to_hl(out, insn->src1) ||
                !mir_emit_home_to_de(out, insn->src2))
                return 0;
            if (insn->immediate == '+')
                mir_stream_puts("\tadd hl,de\n", out);
            else if (insn->immediate == '-')
                mir_stream_puts("\tor a\n\tsbc hl,de\n", out);
            else if (insn->immediate == '&')
                mir_stream_puts("\tld a,h\n\tand d\n\tld h,a\n\tld a,l\n\tand e\n\tld l,a\n", out);
            else if (insn->immediate == '|')
                mir_stream_puts("\tld a,h\n\tor d\n\tld h,a\n\tld a,l\n\tor e\n\tld l,a\n", out);
            else if (insn->immediate == '^')
                mir_stream_puts("\tld a,h\n\txor d\n\tld h,a\n\tld a,l\n\txor e\n\tld l,a\n", out);
            if (!mir_emit_hl_to_home(out, insn->dst))
                return 0;
            if (preserve_de)
                mir_stream_puts("\tpop de\n", out);
            if (preserve_hl)
                mir_stream_puts("\tpop hl\n", out);
            break;
            }
        case MIR_RETURN:
            if (!mir_emit_home_to_hl(out, insn->src1))
                return 0;
            if (frameless)
                mir_stream_puts("\tret\n", out);
            else
                mir_emit_home_epilogue(out, uses_iy);
            break;
        default:
            return 0;
        }
    }
    return 1;
}

int mir_machine_convert_integer(
    long value, int type, long *result)
{
    int width = type_size(type);
    unsigned long bits;
    unsigned long mask;
    unsigned long sign;

    if (type_ptr_depth(type) != 0 || type_is_float(type) ||
        (type & 15) == TYPE_BOOL ||
        (width != 1 && width != 2 && width != 4))
        return 0;
    mask = width == 1 ? 0xffUL :
           width == 2 ? 0xffffUL : 0xffffffffUL;
    sign = width == 1 ? 0x80UL :
           width == 2 ? 0x8000UL : 0x80000000UL;
    bits = (unsigned long)value & mask;
    if ((type & TYPE_UNSIGNED) == 0 && (bits & sign) != 0)
        bits |= ~mask;
    *result = (long)bits;
    return 1;
}


const struct MirInsn *mir_machine_resolve_local_alias(int value)
{
    const struct MirInsn *definition = mir_definition(value);
    int definition_index;
    int instruction;
    const struct MirInsn *stored = NULL;

    if (definition == NULL || definition->opcode != MIR_LOAD)
        return definition;
    definition_index = (int)(definition - mir.insns);
    for (instruction = 0; instruction < definition_index; ++instruction) {
        const struct MirInsn *candidate = &mir.insns[instruction];

        if (candidate->opcode == MIR_ADDRESS &&
            !strcmp(candidate->name, definition->name))
            return NULL;
        if (candidate->opcode == MIR_STORE &&
            mir_machine_same_location(candidate, definition))
            stored = candidate;
    }
    return stored != NULL ? mir_definition(stored->src1) : NULL;
}

/* Private copy of mir_machine_fold_integer_binary (small helper
 * duplicated per family file rather than shared, matching
 * existing convention; needed here too for mir_machine_pointer_form). */
static int mir_machine_fold_integer_binary(
    int operation, long left, long right, int type, long *result)
{
    int width = type_size(type);
    int is_unsigned = (type & TYPE_UNSIGNED) != 0;
    unsigned long long mask;
    unsigned long long sign;
    unsigned long long modulus;
    unsigned long long lhs;
    unsigned long long rhs;
    unsigned long long bits;

    if (width != 1 && width != 2 && width != 4)
        return 0;
    mask = width == 1 ? 0xffULL :
           width == 2 ? 0xffffULL : 0xffffffffULL;
    sign = width == 1 ? 0x80ULL :
           width == 2 ? 0x8000ULL : 0x80000000ULL;
    modulus = mask + 1ULL;
    lhs = (unsigned long long)(unsigned long)left & mask;
    rhs = (unsigned long long)(unsigned long)right & mask;
    if (operation == '&') {
        bits = lhs & rhs;
        goto convert_result;
    }
    if (operation == '|') {
        bits = lhs | rhs;
        goto convert_result;
    }
    if (operation == '^') {
        bits = lhs ^ rhs;
        goto convert_result;
    }
    if (is_unsigned) {
        switch (operation) {
        case '+': bits = lhs + rhs; break;
        case '-': bits = lhs - rhs; break;
        case '*': bits = lhs * rhs; break;
        case '/':
            if (rhs == 0)
                return 0;
            bits = lhs / rhs;
            break;
        case '%':
            if (rhs == 0)
                return 0;
            bits = lhs % rhs;
            break;
        default:
            return 0;
        }
    } else {
        long long signed_lhs = (lhs & sign) != 0
            ? (long long)(lhs - modulus) : (long long)lhs;
        long long signed_rhs = (rhs & sign) != 0
            ? (long long)(rhs - modulus) : (long long)rhs;
        long long signed_value;

        switch (operation) {
        case '+': signed_value = signed_lhs + signed_rhs; break;
        case '-': signed_value = signed_lhs - signed_rhs; break;
        case '*': signed_value = signed_lhs * signed_rhs; break;
        case '/':
            if (signed_rhs == 0)
                return 0;
            if (signed_lhs == -(long long)sign && signed_rhs == -1)
                return 0;
            signed_value = signed_lhs / signed_rhs;
            break;
        case '%':
            if (signed_rhs == 0)
                return 0;
            if (signed_lhs == -(long long)sign && signed_rhs == -1)
                return 0;
            signed_value = signed_lhs % signed_rhs;
            break;
        default:
            return 0;
        }
        bits = (unsigned long long)signed_value;
    }
convert_result:
    bits &= mask;
    if (is_unsigned)
        *result = (long)(unsigned long)bits;
    else if ((bits & sign) != 0)
        *result = (long)((long long)bits - (long long)modulus);
    else
        *result = (long)bits;
    return 1;
}

int mir_machine_pointer_form(
    int value, int before, struct MirMachineForm *form, int depth)
{
    const struct MirInsn *definition;
    int definition_index;

    if (depth > 32)
        return 0;
    definition = mir_definition(value);
    if (definition == NULL)
        return 0;
    definition_index = (int)(definition - mir.insns);
    if (definition_index >= before)
        return 0;
    if (definition->opcode == MIR_CONST) {
        long converted;

        if (!mir_machine_convert_integer(
                definition->immediate, definition->type,
                &converted))
            return 0;
        form->kind = MIR_MACHINE_FORM_INTEGER;
        form->value = converted;
        form->storage = 0;
        form->offset = 0;
        form->pointer_terms = 0;
        form->name[0] = 0;
        return 1;
    }
    if (definition->opcode == MIR_ADDRESS) {
        int memory_type;
        int memory_storage;
        int memory_offset;

        if (!mir_scalar_memory_location(
                definition, &memory_type, &memory_storage,
                &memory_offset) ||
            (memory_storage != SC_LOCAL &&
             memory_storage != SC_GLOBAL) ||
            mir_declared_is_vla_object(definition->name))
            return 0;
        form->kind = MIR_MACHINE_FORM_POINTER;
        form->value = 0;
        form->storage = memory_storage;
        form->offset = memory_offset;
        form->pointer_terms = 1;
        snprintf(form->name, sizeof(form->name), "%s",
                 definition->name);
        return 1;
    }
    if (definition->opcode == MIR_LOAD) {
        const struct MirInsn *stored =
            mir_machine_resolve_local_alias(value);

        if (stored == NULL &&
            getenv("DCC_MIR_POINTER_REPORT") != NULL)
            fprintf(stderr,
                    "; MIR pointer function=%s value=%d reject=alias\n",
                    mir.name, value);
        return stored != NULL &&
               mir_machine_pointer_form(
                   stored->dst, definition_index,
                   form, depth + 1);
    }
    if (definition->opcode == MIR_UNARY &&
        definition->immediate == 0) {
        struct MirMachineForm source;
        const struct MirInsn *source_definition =
            mir_definition(definition->src1);

        if (!mir_machine_pointer_form(
                definition->src1, definition_index,
                &source, depth + 1))
            return 0;
        if (source.kind == MIR_MACHINE_FORM_POINTER) {
            if (source_definition == NULL ||
                type_ptr_depth(source_definition->type) == 0 ||
                type_ptr_depth(definition->type) !=
                    type_ptr_depth(source_definition->type) ||
                type_size(definition->type) != 2 ||
                type_size(source_definition->type) != 2)
                return 0;
            *form = source;
            return 1;
        }
        *form = source;
        return mir_machine_convert_integer(
            source.value, definition->type, &form->value);
    }
    if (definition->opcode == MIR_INDEX_ADDRESS) {
        struct MirMachineForm base;
        struct MirMachineForm index;
        long scaled;

        if (definition->immediate <= 0 ||
            !mir_machine_pointer_form(
                definition->src1, definition_index,
                &base, depth + 1) ||
            !mir_machine_pointer_form(
                definition->src2, definition_index,
                &index, depth + 1) ||
            base.kind != MIR_MACHINE_FORM_POINTER ||
            index.kind != MIR_MACHINE_FORM_INTEGER ||
            !mir_machine_fold_integer_binary(
                '*', index.value, definition->immediate,
                TYPE_INT, &scaled))
            return 0;
        *form = base;
        form->value += scaled;
        form->pointer_terms += index.pointer_terms;
        return 1;
    }
    if (definition->opcode == MIR_BINARY &&
        (definition->immediate == '+' ||
         definition->immediate == '-' ||
         definition->immediate == '*' ||
         definition->immediate == '/')) {
        struct MirMachineForm left;
        struct MirMachineForm right;

        if (!mir_machine_pointer_form(
                definition->src1, definition_index,
                &left, depth + 1) ||
            !mir_machine_pointer_form(
                definition->src2, definition_index,
                &right, depth + 1)) {
            if (getenv("DCC_MIR_POINTER_REPORT") != NULL)
                fprintf(stderr,
                        "; MIR pointer function=%s value=%d "
                        "op=%ld reject=operand\n",
                        mir.name, value, definition->immediate);
            return 0;
        }
        if (left.kind == MIR_MACHINE_FORM_INTEGER &&
            right.kind == MIR_MACHINE_FORM_INTEGER) {
            long result;

            if (!mir_machine_fold_integer_binary(
                    (int)definition->immediate,
                    left.value, right.value,
                    definition->type, &result))
                return 0;
            form->kind = MIR_MACHINE_FORM_INTEGER;
            form->value = result;
            form->storage = 0;
            form->offset = 0;
            form->pointer_terms =
                left.pointer_terms + right.pointer_terms;
            form->name[0] = 0;
            return 1;
        }
        if (definition->immediate == '+' &&
            left.kind == MIR_MACHINE_FORM_INTEGER &&
            right.kind == MIR_MACHINE_FORM_POINTER) {
            *form = right;
            form->value += left.value;
            form->pointer_terms += left.pointer_terms;
            return 1;
        }
        if ((definition->immediate == '+' ||
             definition->immediate == '-') &&
            left.kind == MIR_MACHINE_FORM_POINTER &&
            right.kind == MIR_MACHINE_FORM_INTEGER) {
            *form = left;
            form->value += definition->immediate == '+'
                ? right.value : -right.value;
            form->pointer_terms += right.pointer_terms;
            return 1;
        }
        if (definition->immediate == '-' &&
            left.kind == MIR_MACHINE_FORM_POINTER &&
            right.kind == MIR_MACHINE_FORM_POINTER &&
            left.storage == right.storage &&
            left.offset == right.offset &&
            !strcmp(left.name, right.name)) {
            form->kind = MIR_MACHINE_FORM_INTEGER;
            form->value = left.value - right.value;
            form->storage = 0;
            form->offset = 0;
            form->pointer_terms =
                left.pointer_terms + right.pointer_terms;
            form->name[0] = 0;
            return 1;
        }
    }
    if (getenv("DCC_MIR_POINTER_REPORT") != NULL)
        fprintf(stderr,
                "; MIR pointer function=%s value=%d opcode=%d "
                "reject=form\n",
                mir.name, value, definition->opcode);
    return 0;
}

int mir_machine_parameter_offset(
    int value, int *stack_offset)
{
    const struct MirInsn *parameter = mir_definition(value);
    int memory_type;
    int memory_storage;
    int memory_offset;

    if (parameter == NULL || parameter->opcode != MIR_PARAM ||
        !mir_scalar_memory_location(
            parameter, &memory_type, &memory_storage,
            &memory_offset) ||
        memory_storage != SC_PARAM || type_size(memory_type) != 2)
        return 0;
    *stack_offset = memory_offset - 2;
    return *stack_offset >= 0;
}

int mir_machine_parameter_address(
    int value, int *stack_offset, long *offset, int depth)
{
    const struct MirInsn *definition;

    if (depth > 32)
        return 0;
    definition = mir_definition(value);
    if (definition == NULL)
        return 0;
    if (definition->opcode == MIR_LOAD) {
        int memory_type, memory_storage, memory_offset;

        if (!mir_scalar_memory_location(
                definition, &memory_type, &memory_storage,
                &memory_offset))
            return 0;
        if (memory_storage == SC_PARAM &&
            type_ptr_depth(memory_type) > 0 &&
            type_size(memory_type) == 2) {
            *stack_offset = memory_offset - 2;
            *offset = 0;
            return *stack_offset >= 0;
        }
        definition = mir_machine_resolve_local_alias(value);
        if (definition == NULL)
            return 0;
        value = definition->dst;
    }
    if (definition->opcode == MIR_PARAM) {
        if (!mir_machine_parameter_offset(value, stack_offset))
            return 0;
        *offset = 0;
        return 1;
    }
    if (definition->opcode == MIR_UNARY &&
        definition->immediate == 0)
        return mir_machine_parameter_address(
            definition->src1, stack_offset, offset, depth + 1);
    if (definition->opcode == MIR_INDEX_ADDRESS) {
        const struct MirInsn *constant = mir_definition(definition->src2);
        long base_offset;

        if (constant == NULL || constant->opcode != MIR_CONST ||
            definition->immediate <= 0 ||
            !mir_machine_parameter_address(
                definition->src1, stack_offset,
                &base_offset, depth + 1))
            return 0;
        *offset = base_offset +
            constant->immediate * definition->immediate;
        return *offset >= -32768 && *offset <= 32767;
    }
    if (definition->opcode == MIR_MEMBER_ADDRESS) {
        long base_offset;

        if (!mir_machine_parameter_address(
                definition->src1, stack_offset,
                &base_offset, depth + 1))
            return 0;
        *offset = base_offset + definition->immediate;
        return *offset >= -32768 && *offset <= 32767;
    }
    return 0;
}




int mir_machine_four_call_arguments(
    const struct MirInsn *call, int arguments[4])
{
    int count = 0;
    int instruction;
    int argument;

    for (argument = 0; argument < 4; ++argument)
        arguments[argument] = -1;
    for (instruction = 0; instruction < mir.count; ++instruction) {
        const struct MirInsn *arg = &mir.insns[instruction];
        int index;

        if (arg->opcode != MIR_ARG ||
            arg->secondary_offset != call->secondary_offset)
            continue;
        index = (int)arg->immediate;
        if (index < 0 || index >= 4 || arguments[index] >= 0)
            return 0;
        arguments[index] = arg->src1;
        ++count;
    }
    return count == 4;
}

int mir_machine_five_call_arguments(
    const struct MirInsn *call, int arguments[5])
{
    int count = 0;
    int instruction;
    int argument;

    for (argument = 0; argument < 5; ++argument)
        arguments[argument] = -1;
    for (instruction = 0; instruction < mir.count; ++instruction) {
        const struct MirInsn *arg = &mir.insns[instruction];
        int index;

        if (arg->opcode != MIR_ARG ||
            arg->secondary_offset != call->secondary_offset)
            continue;
        index = (int)arg->immediate;
        if (index < 0 || index >= 5 || arguments[index] >= 0)
            return 0;
        arguments[index] = arg->src1;
        ++count;
    }
    return count == 5;
}

int mir_machine_six_call_arguments(
    const struct MirInsn *call, int arguments[6])
{
    int count = 0;
    int instruction;
    int argument;

    for (argument = 0; argument < 6; ++argument)
        arguments[argument] = -1;
    for (instruction = 0; instruction < mir.count; ++instruction) {
        const struct MirInsn *arg = &mir.insns[instruction];
        int index;

        if (arg->opcode != MIR_ARG ||
            arg->secondary_offset != call->secondary_offset)
            continue;
        index = (int)arg->immediate;
        if (index < 0 || index >= 6 || arguments[index] >= 0)
            return 0;
        arguments[index] = arg->src1;
        ++count;
    }
    return count == 6;
}

int mir_machine_ten_call_arguments(
    const struct MirInsn *call, int arguments[10])
{
    int count = 0;
    int instruction;
    int argument;

    for (argument = 0; argument < 10; ++argument)
        arguments[argument] = -1;
    for (instruction = 0; instruction < mir.count; ++instruction) {
        const struct MirInsn *arg = &mir.insns[instruction];
        int index;

        if (arg->opcode != MIR_ARG ||
            arg->secondary_offset != call->secondary_offset)
            continue;
        index = (int)arg->immediate;
        if (index < 0 || index >= 10 || arguments[index] >= 0)
            return 0;
        arguments[index] = arg->src1;
        ++count;
    }
    return count == 10;
}


int mir_machine_phi_merge(
    int phi_index, int true_value_index, int false_value_index,
    int true_label_index, int false_label_index)
{
    const struct MirInsn *phi = &mir.insns[phi_index];

    return phi->opcode == MIR_PHI &&
           phi->src1 == mir.insns[true_value_index].dst &&
           phi->src2 == mir.insns[false_value_index].dst &&
           phi->phi_pred1 == mir.insns[true_label_index].label &&
           phi->phi_pred2 == mir.insns[false_label_index].label;
}

int mir_machine_boolean_merge(
    int phi_index, int true_value_index, int false_value_index,
    int true_label_index, int false_label_index)
{
    return mir_machine_phi_merge(
               phi_index, true_value_index, false_value_index,
               true_label_index, false_label_index) &&
           mir_machine_constant_equals(
               mir.insns[true_value_index].dst, 1) &&
           mir_machine_constant_equals(
               mir.insns[false_value_index].dst, 0);
}

int mir_machine_transparent_pointer_unary(
    const struct MirInsn *unary)
{
    const struct MirInsn *source;

    if (unary == NULL || unary->opcode != MIR_UNARY ||
        unary->immediate != 0 ||
        type_ptr_depth(unary->type) == 0 ||
        type_size(unary->type) != 2)
        return 0;
    source = mir_definition(unary->src1);
    return source != NULL &&
           type_ptr_depth(source->type) ==
               type_ptr_depth(unary->type) &&
           type_size(source->type) == 2;
}



int mir_machine_name_nonvolatile(const char *name)
{
    int declared;
    struct Sym *global;

    if (name == NULL || name[0] == '\0')
        return 0;
    for (declared = 0; declared < mir.declared_count; ++declared)
        if (!strcmp(mir.declared_names[declared], name))
            return !mir.declared_is_volatile[declared];
    global = find_global(name);
    return global != NULL && !global->is_volatile;
}

int mir_machine_wide_parameter_offset(
    int value, int *stack_offset)
{
    const struct MirInsn *parameter = mir_definition(value);
    int memory_type;
    int memory_storage;
    int memory_offset;

    if (parameter == NULL || parameter->opcode != MIR_PARAM ||
        type_size(parameter->type) != 4 ||
        type_is_float(parameter->type) ||
        !mir_scalar_memory_location(
            parameter, &memory_type, &memory_storage,
            &memory_offset) ||
        memory_storage != SC_PARAM ||
        type_size(memory_type) != 4 ||
        type_is_float(memory_type))
        return 0;
    *stack_offset = memory_offset - 2;
    return *stack_offset >= 0;
}


void mir_machine_emit_global_byte_a(
    MirStream *out, struct Sym *symbol, int offset, int is_store)
{
    const char *name = asm_name_for(sym_asm_name(symbol));

    if ((symbol->storage == SC_EXTERN || symbol->needs_extrn) &&
        mir_extrn_should_emit(symbol))
        mir_stream_printf(out, "\textrn %s\n", name);
    if (offset == 0)
        mir_stream_printf(out, is_store ? "\tld (%s),a\n" : "\tld a,(%s)\n",
                name);
    else
        mir_stream_printf(out, is_store
                    ? "\tld (%s%+d),a\n"
                    : "\tld a,(%s%+d)\n",
                name, offset);
}

void mir_emit_wide_parameter(
    MirStream *out, int stack_offset)
{
    mir_stream_printf(out,
            "\tld hl,%d\n\tadd hl,sp\n"
            "\tld c,(hl)\n\tinc hl\n\tld b,(hl)\n"
            "\tinc hl\n\tld e,(hl)\n\tinc hl\n\tld d,(hl)\n"
            "\tld l,c\n\tld h,b\n",
            stack_offset);
}

void mir_emit_byte_parameter_word(
    MirStream *out, int stack_offset, int is_unsigned)
{
    mir_stream_printf(out,
            "\tld hl,%d\n\tadd hl,sp\n\tld a,(hl)\n\tld l,a\n",
            stack_offset);
    if (is_unsigned)
        mir_stream_puts("\tld h,0\n", out);
    else
        mir_stream_puts("\trlca\n\tsbc a,a\n\tld h,a\n", out);
}

void mir_emit_fixed_point_constant(
    MirStream *out, unsigned long value)
{
    mir_stream_printf(out,
            "\tld hl,%lu\n\tpush hl\n"
            "\tld hl,%lu\n\tpush hl\n",
            (value >> 16) & 0xffffUL,
            value & 0xffffUL);
}

void mir_emit_local_address(MirStream *out, int offset)
{
    mir_stream_puts("\tpush ix\n\tpop hl\n", out);
    mir_machine_emit_hl_offset(out, offset, 0);
}

void mir_emit_local_wide_argument(MirStream *out, int offset)
{
    mir_stream_printf(out,
            "\tld l,(ix%+d)\n\tld h,(ix%+d)\n\tpush hl\n"
            "\tld l,(ix%+d)\n\tld h,(ix%+d)\n\tpush hl\n",
            offset + 2, offset + 3, offset, offset + 1);
}

/* The symbol of a "call NAME" line, or of "extrn NAME" when `extrn` is set. */
static int mir_kernel_line_symbol(const char *line, int extrn, char *name)
{
    char operation[8];

    return sscanf(line, " %7s %63s", operation, name) == 2 &&
           (!strcmp(operation, "call") ||
            (extrn && !strcmp(operation, "extrn")));
}

/* Give an accepted exact kernel the printf conversions its MIR calls need.
 * Many kernels call plain printf whatever the format needs. Every way to add
 * a conversion only installs a hook that stays installed, so when the text
 * has fewer supporting calls than the MIR has calls that need them:
 *   - %x and %o: call the installer at entry. It changes only HL, which holds
 *     nothing there, as arguments are on the stack.
 *   - float and long: call the variant that supports all the calls. */
void mir_complete_kernel_prints(MirStream *out)
{
    static const int flags[2] = {
        MIR_CALL_FLAG_FORMAT_HEX, MIR_CALL_FLAG_FORMAT_OCTAL
    };
    static const char *const installers[2] = { "__pfehx", "__pfeoc" };
    const char *needed[ASM_PF_VARIANT_COUNT];
    int missing[ASM_PF_VARIANT_COUNT];
    int install[2] = { 0, 0 };
    int needed_count = 0;
    int incomplete = 0;
    char line[512];
    char name[64];
    MirStream *kernel;
    int i;
    int k;

    for (i = 0; i < mir.count; ++i) {
        const struct MirInsn *call = &mir.insns[i];
        const char *variant;

        if (call->opcode != MIR_CALL)
            continue;
        for (k = 0; k < 2; ++k)
            install[k] += (call->memory_flags & flags[k]) != 0;
        variant = mir_call_print_variant(call);
        if (variant == NULL)
            continue;
        for (k = 0; k < needed_count; ++k)
            if (!strcmp(needed[k], variant))
                break;
        if (k == needed_count) {
            needed[needed_count] = variant;
            missing[needed_count++] = 0;
        }
        ++missing[k];
    }
    if (install[0] + install[1] + needed_count == 0)
        return;
    mir_stream_rewind(out);
    while (mir_stream_gets(line, sizeof(line), out) != NULL) {
        if (!mir_kernel_line_symbol(line, 0, name))
            continue;
        for (k = 0; k < 2; ++k)
            install[k] -= !strcmp(name, installers[k]);
        for (k = 0; k < needed_count; ++k)
            missing[k] -= asm_pf_call_supports(name, needed[k]);
    }
    for (k = 0; k < needed_count; ++k)
        incomplete |= missing[k] > 0;
    if (install[0] <= 0 && install[1] <= 0 && !incomplete)
        return;

    kernel = mir_stream_open();
    if (kernel == NULL)
        fatal("cannot create MIR kernel stream");
    for (k = 0; k < 2; ++k)
        if (install[k] > 0)
            mir_stream_printf(kernel, "\textrn %s\n\tcall %s\n",
                              installers[k], installers[k]);
    mir_stream_rewind(out);
    while (mir_stream_gets(line, sizeof(line), out) != NULL) {
        const char *variant = name;

        if (incomplete && mir_kernel_line_symbol(line, 1, name))
            for (k = 0; k < needed_count; ++k)
                variant = asm_pf_call_join(variant, needed[k]);
        if (variant != name)
            mir_stream_printf(kernel, "\t%s %s\n",
                              strstr(line, "extrn") ? "extrn" : "call",
                              variant);
        else
            mir_stream_puts(line, kernel);
    }
    mir_stream_rewind(out);
    mir_stream_copy(kernel, out);
    mir_stream_truncate(out);
    mir_stream_close(kernel);
}
