/**
 * @file dcc_mir_machine_attention.c
 * @brief Emits exact Z80 schedules for attention-model kernels.
 *
 * @par Role
 * Matches complete MIR shapes for matrix products, vector maxima, fixed and
 * variable softmax, and the multi-stage backward pass, then emits their
 * specialized schedules.
 *
 * @par Key entry point
 * mir_try_emit_attention_kernels().
 */

#include "dcc_mir_machine_internal.h"

enum MirMatrixProductKind {
    MIR_MATRIX_PRODUCT_TRANSPOSED = 1,
    MIR_MATRIX_PRODUCT_OUTER = 2,
    MIR_MATRIX_PRODUCT_ADD = 3,
    MIR_MATRIX_PRODUCT_STORE = 4
};

struct MirMatrixProductSchedule {
    int kind;
    struct Sym *clear_function;
    struct Sym *convert_function;
    struct Sym *clamp_function;
    int matrix_stack_offset;
    int source_stack_offset;
    int vector_stack_offset;
    int rows_stack_offset;
    int columns_stack_offset;
};

struct MirSoftmaxSchedule {
    struct Sym *maximum_function;
    struct Sym *clamp_function;
    struct Sym *table;
    int table_offset;
    int vector_stack_offset;
    int length_stack_offset;
};

struct MirVectorMaximumSchedule {
    int vector_stack_offset;
    int length_stack_offset;
    int index_stack_offset;
};

struct MirFixedSoftmaxSchedule {
    struct Sym *clamp_function;
    struct Sym *table;
    int table_offset;
    int vector_stack_offset;
    int length;
};

enum MirSoftmaxLocalKind {
    MIR_SOFTMAX_LOCAL_WORD,
    MIR_SOFTMAX_LOCAL_COUNT,
    MIR_SOFTMAX_LOCAL_POINTER,
    MIR_SOFTMAX_LOCAL_LONG
};

struct MirBackwardLocation {
    struct Sym *root;
    int offset;
};

enum MirBackwardLocationKind {
    MIR_BACKWARD_ATTENTION_OUTPUT_GRADIENTS,
    MIR_BACKWARD_LOGIT_GRADIENTS,
    MIR_BACKWARD_LOGITS,
    MIR_BACKWARD_TARGETS,
    MIR_BACKWARD_OUTPUT_WEIGHT_GRADIENTS,
    MIR_BACKWARD_ATTENTION_OUTPUT,
    MIR_BACKWARD_OUTPUT_WEIGHTS,
    MIR_BACKWARD_VALUE_STATE_GRADIENTS,
    MIR_BACKWARD_ATTENTION_SCORE_GRADIENTS,
    MIR_BACKWARD_ATTENTION_WORKSPACE,
    MIR_BACKWARD_QUERY_STATE_GRADIENTS,
    MIR_BACKWARD_GRADIENT_COLUMN,
    MIR_BACKWARD_KEY_STATE_GRADIENTS,
    MIR_BACKWARD_EMBEDDING_GRADIENTS,
    MIR_BACKWARD_QUERY_WEIGHTS,
    MIR_BACKWARD_QUERY_WEIGHT_GRADIENTS,
    MIR_BACKWARD_EMBEDDINGS,
    MIR_BACKWARD_KEY_WEIGHTS,
    MIR_BACKWARD_KEY_WEIGHT_GRADIENTS,
    MIR_BACKWARD_VALUE_WEIGHTS,
    MIR_BACKWARD_VALUE_WEIGHT_GRADIENTS,
    MIR_BACKWARD_TOKENS,
    MIR_BACKWARD_TOKEN_GRADIENTS,
    MIR_BACKWARD_POSITION_GRADIENTS,
    MIR_BACKWARD_LOCATION_COUNT
};

enum MirBackwardFunctionKind {
    MIR_BACKWARD_CLEAR_FUNCTION,
    MIR_BACKWARD_COPY_FUNCTION,
    MIR_BACKWARD_SOFTMAX_FUNCTION,
    MIR_BACKWARD_CLAMP_FUNCTION,
    MIR_BACKWARD_OUTER_PRODUCT_FUNCTION,
    MIR_BACKWARD_MATRIX_MULTIPLY_FUNCTION,
    MIR_BACKWARD_DOT_PRODUCT_FUNCTION,
    MIR_BACKWARD_SCALED_ADD_FUNCTION,
    MIR_BACKWARD_Q16_FUNCTION,
    MIR_BACKWARD_SHIFT_FUNCTION,
    MIR_BACKWARD_TRANSPOSE_FUNCTION,
    MIR_BACKWARD_MATRIX_ADD_FUNCTION,
    MIR_BACKWARD_FUNCTION_COUNT
};

struct MirBackwardPassSchedule {
    struct MirBackwardLocation locations[MIR_BACKWARD_LOCATION_COUNT];
    struct Sym *functions[MIR_BACKWARD_FUNCTION_COUNT];
};

static int mir_attention_call_arguments(
    const struct MirInsn *call, int count, int *arguments)
{
    int found = 0;
    int instruction;
    int argument;

    if (count < 0 || count > 5)
        return 0;
    for (argument = 0; argument < count; ++argument)
        arguments[argument] = -1;
    for (instruction = 0; instruction < mir.count; ++instruction) {
        const struct MirInsn *arg = &mir.insns[instruction];
        int index;

        if (arg->opcode != MIR_ARG ||
            arg->secondary_offset != call->secondary_offset)
            continue;
        index = (int)arg->immediate;
        if (index < 0 || index >= count ||
            arguments[index] >= 0)
            return 0;
        arguments[index] = arg->src1;
        ++found;
    }
    return found == count;
}

static int mir_match_matrix_product_word_type(int type)
{
    return type_ptr_depth(type) == 0 &&
           !type_is_float(type) &&
           (type & 15) == TYPE_INT &&
           (type & TYPE_UNSIGNED) == 0 &&
           type_size(type) == 2;
}

static int mir_match_matrix_product_long_type(int type)
{
    return type_ptr_depth(type) == 0 &&
           !type_is_float(type) &&
           (type & 15) == TYPE_LONG &&
           (type & TYPE_UNSIGNED) == 0 &&
           type_size(type) == 4;
}

static int mir_match_matrix_product_pointer_type(int type)
{
    return type_ptr_depth(type) == 1 &&
           !type_is_float(type) &&
           (type & 15) == TYPE_INT &&
           (type & TYPE_UNSIGNED) == 0 &&
           type_size(type) == 2;
}

static int mir_match_matrix_product_count_type(int type)
{
    return type_ptr_depth(type) == 0 &&
           !type_is_float(type) &&
           (type & 15) == TYPE_CHAR &&
           (type & TYPE_UNSIGNED) != 0 &&
           type_size(type) == 1;
}

static int mir_matrix_product_clean_auxiliary_metadata(
    const struct MirInsn *insn)
{
    return insn->memory_flags == 0 &&
           insn->pointee_volatile_mask == 0 &&
           !insn->has_pointer_qualifiers &&
           insn->bit_width == 0 &&
           insn->bit_shift == 0 &&
           insn->bit_mask == 0 &&
           insn->divmod_cast_types == 0;
}

static int mir_match_matrix_product_parameter(
    int instruction, int expected_offset, int is_pointer,
    int *stack_offset)
{
    const struct MirInsn *parameter = &mir.insns[instruction];
    int declared;

    if (mir.declared_count < 0 || mir.declared_count > mir.declared_capacity ||
        memchr(parameter->name, 0, sizeof(parameter->name)) == NULL)
        return 0;
    for (declared = 0; declared < mir.declared_count; ++declared)
        if (memchr(mir.declared_names[declared], 0,
                   sizeof(mir.declared_names[declared])) == NULL)
            return 0;
    if (parameter->opcode != MIR_PARAM ||
        (is_pointer
             ? !mir_match_matrix_product_pointer_type(parameter->type)
             : !mir_match_matrix_product_count_type(parameter->type)) ||
        parameter->src1 != -1 || parameter->src2 != -1 ||
        parameter->immediate != 0 || parameter->memory_size != 0 ||
        !mir_matrix_product_clean_auxiliary_metadata(parameter) ||
        !mir_machine_named_nonvolatile(parameter) ||
        !mir_machine_parameter_value_offset(
            parameter->dst, stack_offset) ||
        *stack_offset != expected_offset)
        return 0;
    return !is_pointer ||
           !mir_machine_pointee_is_volatile(parameter);
}

static int mir_match_matrix_product_call(
    const struct MirInsn *call, int argument,
    struct Sym **function_out)
{
    struct Sym *function;
    int actual;
    int instruction;
    const struct MirInsn *argument_insn = NULL;

    if (!mir_attention_call_arguments(call, 1, &actual) ||
        actual != argument ||
        !mir_match_matrix_product_word_type(call->type) ||
        call->src1 != -1 || call->src2 != -1 ||
        call->immediate != 0 || call->memory_size != 0 ||
        call->secondary_offset <= 0 ||
        (call->memory_flags &
         ~MIR_CALL_FLAG_INLINE_SUBSTITUTABLE) != 0 ||
        call->pointee_volatile_mask != 0 ||
        call->has_pointer_qualifiers ||
        call->bit_width != 0 || call->bit_shift != 0 ||
        call->bit_mask != 0 || call->divmod_cast_types != 0)
        return 0;
    for (instruction = 0; instruction < mir.count; ++instruction)
        if (mir.insns[instruction].opcode == MIR_ARG &&
            mir.insns[instruction].secondary_offset ==
                call->secondary_offset) {
            argument_insn = &mir.insns[instruction];
            break;
        }
    if (argument_insn == NULL ||
        argument_insn->src1 != argument ||
        argument_insn->src2 != -1 ||
        argument_insn->immediate != 0 ||
        argument_insn->memory_size != 0 ||
        !mir_match_matrix_product_long_type(argument_insn->type) ||
        !mir_matrix_product_clean_auxiliary_metadata(argument_insn))
        return 0;
    function = find_global(call->name);
    if (function == NULL || !function->is_defined ||
        function->storage != SC_FUNC ||
        function->is_funcptr || function->is_noreturn ||
        !function->has_proto || function->proto_variadic ||
        function->proto_nargs != 1 ||
        function->type != call->type ||
        !mir_match_matrix_product_long_type(
            function->proto_types[0]) ||
        (call->base_name[0] != 0 &&
         strcmp(call->base_name,
                asm_name_for(sym_asm_name(function)))))
        return 0;
    *function_out = function;
    return 1;
}

static int mir_match_matrix_product_add_metadata(void)
{
    static const int count_constants[] = {7, 26, 61, 136};
    static const int word_constants[] = {73};
    static const int long_constants[] = {
        23, 70, 82, 86, 92, 97, 105
    };
    static const int pointer_constants[] = {45, 119};
    static const int comparison_results[] = {20, 41, 71, 83, 93};
    static const int word_phis[] = {110, 113, 116};
    int instruction;
    int item;

    if (mir.next_value != 99 || mir.next_label != 20 ||
        mir.next_call_id != 2 || mir.next_inline_temp_id != 3 ||
        mir.local_bytes != 38 || mir.object_count != 6 ||
        mir.declared_count != 24 || mir.alias_count != 0 ||
        mir.has_runtime_stride_param || mir.is_variadic_function ||
        mir.has_indirect_incdec || mir.has_pointer_difference ||
        mir.has_narrowed_for_counter || mir.has_compound_literal ||
        mir.opaque_count != 0)
        return 0;

    for (instruction = 0; instruction < mir.count; ++instruction) {
        const struct MirInsn *insn = &mir.insns[instruction];
        const struct MirInsn *source;
        int memory_type;
        int memory_storage;
        int memory_offset;

        if (insn->opcode == MIR_LOAD || insn->opcode == MIR_STORE) {
            if (!mir_scalar_memory_location(
                    insn, &memory_type, &memory_storage,
                    &memory_offset) ||
                insn->type != memory_type ||
                !mir_machine_named_nonvolatile(insn) ||
                !mir_matrix_product_clean_auxiliary_metadata(insn))
                return 0;
            if (insn->opcode == MIR_LOAD) {
                if (insn->memory_size != 0)
                    return 0;
            } else {
                source = mir_definition(insn->src1);
                if (source == NULL ||
                    (source->type != memory_type &&
                     !(instruction == 117 &&
                       source == &mir.insns[116] &&
                       source->type == 0)) ||
                    insn->memory_size != type_size(memory_type))
                    return 0;
            }
        }
    }

    for (item = 0;
         item < (int)(sizeof(count_constants) /
                      sizeof(count_constants[0]));
         ++item)
        if (!mir_match_matrix_product_count_type(
                mir.insns[count_constants[item]].type))
            return 0;
    for (item = 0;
         item < (int)(sizeof(word_constants) /
                      sizeof(word_constants[0]));
         ++item)
        if (!mir_match_matrix_product_word_type(
                mir.insns[word_constants[item]].type))
            return 0;
    for (item = 0;
         item < (int)(sizeof(long_constants) /
                      sizeof(long_constants[0]));
         ++item)
        if (!mir_match_matrix_product_long_type(
                mir.insns[long_constants[item]].type))
            return 0;
    for (item = 0;
         item < (int)(sizeof(pointer_constants) /
                      sizeof(pointer_constants[0]));
         ++item)
        if (!mir_match_matrix_product_pointer_type(
                mir.insns[pointer_constants[item]].type))
            return 0;
    for (item = 0;
         item < (int)(sizeof(comparison_results) /
                      sizeof(comparison_results[0]));
         ++item)
        if (!mir_match_matrix_product_word_type(
                mir.insns[comparison_results[item]].type))
            return 0;
    for (item = 0;
         item < (int)(sizeof(word_phis) / sizeof(word_phis[0]));
         ++item)
        if (mir.insns[word_phis[item]].type != 0)
            return 0;

    if (!mir_match_matrix_product_pointer_type(mir.insns[52].type) ||
        !mir_matrix_product_clean_auxiliary_metadata(&mir.insns[52]) ||
        mir.insns[48].immediate != 0 ||
        !mir_matrix_product_clean_auxiliary_metadata(&mir.insns[48]) ||
        mir.insns[53].immediate != 0 ||
        !mir_matrix_product_clean_auxiliary_metadata(&mir.insns[53]) ||
        mir.insns[125].immediate != 0 ||
        !mir_matrix_product_clean_auxiliary_metadata(&mir.insns[125]) ||
        !mir_match_matrix_product_word_type(mir.insns[132].type) ||
        mir.insns[132].immediate != 0 ||
        !mir_matrix_product_clean_auxiliary_metadata(&mir.insns[132]))
        return 0;
    return 1;
}

static int mir_matrix_product_store_cfg_valid(void)
{
    int instruction;

    for (instruction = 0; instruction < mir.count; ++instruction) {
        const struct MirInsn *insn = &mir.insns[instruction];
        int expected[2];
        int expected_count = 0;
        int label_instruction = -1;
        int label_matches = 0;
        int candidate;
        int successor;

        if (insn->opcode == MIR_JUMP ||
            insn->opcode == MIR_BRANCH_FALSE) {
            if (insn->label < 0 || insn->label >= mir.next_label)
                return 0;
            for (candidate = 0; candidate < mir.count; ++candidate)
                if (mir.insns[candidate].opcode == MIR_LABEL &&
                    mir.insns[candidate].label == insn->label) {
                    label_instruction = candidate;
                    ++label_matches;
                }
            if (label_matches != 1)
                return 0;
            expected[expected_count++] = label_instruction;
        }
        if (insn->opcode == MIR_BRANCH_FALSE) {
            if (instruction + 1 >= mir.count)
                return 0;
            expected[expected_count++] = instruction + 1;
        } else if (insn->opcode != MIR_JUMP &&
                   instruction + 1 < mir.count) {
            expected[expected_count++] = instruction + 1;
        }
        if (insn->successor_count != expected_count)
            return 0;
        for (successor = 0; successor < expected_count; ++successor)
            if (insn->successors[successor] != expected[successor])
                return 0;
    }
    for (instruction = 0; instruction < mir.count; ++instruction) {
        int other;

        if (mir.insns[instruction].opcode != MIR_LABEL)
            continue;
        if (mir.insns[instruction].label < 0 ||
            mir.insns[instruction].label >= mir.next_label)
            return 0;
        for (other = instruction + 1; other < mir.count; ++other)
            if (mir.insns[other].opcode == MIR_LABEL &&
                mir.insns[other].label ==
                    mir.insns[instruction].label)
                return 0;
    }
    return mir.insns[mir.count - 1].opcode == MIR_LABEL &&
        mir.insns[mir.count - 1].successor_count == 0;
}

static int mir_match_matrix_product_store_metadata(void)
{
    static const int count_types[] = {
        7, 8, 15, 26, 27, 37, 51, 60, 61, 62, 63, 125, 126, 127
    };
    static const int word_types[] = {
        18, 19, 20, 39, 40, 41, 48, 53, 75, 77, 87, 97,
        104, 111, 121
    };
    static const int long_types[] = {
        23, 24, 43, 49, 54, 55, 56, 58, 70, 74, 81, 86,
        90, 94, 96, 99, 100, 101, 102, 103, 108, 109, 110
    };
    static const int pointer_types[] = {
        10, 12, 29, 31, 44, 45, 46, 47, 52, 66, 67, 68, 69
    };
    static const int zero_types[] = {114, 117, 120};
    static const int word_binary_types[] = {20, 41};
    static const int long_comparison_types[] = {75, 87, 97};
    static const int long_binary_types[] = {55, 56, 102, 110};
    static const int pointer_binary_types[] = {46, 68};
    static const int count_binary_types[] = {62, 126};
    int declared;
    int instruction;
    int item;

    if (mir.next_value != 91 || mir.next_label != 20 ||
        mir.next_call_id != 1 || mir.next_inline_temp_id != 1 ||
        mir.local_bytes != 38 || mir.object_count != 6 ||
        mir.declared_count < 0 || mir.declared_count > mir.declared_capacity ||
        mir.alias_count != 0 ||
        mir.has_runtime_stride_param || mir.is_variadic_function ||
        mir.has_indirect_incdec || mir.has_pointer_difference ||
        mir.has_narrowed_for_counter || mir.has_compound_literal ||
        mir.opaque_count != 0 ||
        memchr(mir.name, 0, sizeof(mir.name)) == NULL)
        return 0;
    for (declared = 0; declared < mir.declared_count; ++declared)
        if (memchr(mir.declared_names[declared], 0,
                   sizeof(mir.declared_names[declared])) == NULL)
            return 0;
    if (!mir_matrix_product_store_cfg_valid())
        return 0;

    for (instruction = 0; instruction < mir.count; ++instruction) {
        const struct MirInsn *insn = &mir.insns[instruction];
        const struct MirInsn *source;
        int expected_flags = 0;
        int memory_type;
        int memory_storage;
        int memory_offset;

        if (instruction == 7 || instruction == 23 ||
            instruction == 26 || instruction == 57)
            expected_flags = 512;
        else if (instruction == 74 || instruction == 86)
            expected_flags = MIR_MEMORY_FLAG_DEFERRED_WIDE_CONST;
        if (insn->memory_flags != expected_flags ||
            insn->pointee_volatile_mask != 0 ||
            insn->has_pointer_qualifiers ||
            insn->bit_width != 0 || insn->bit_shift != 0 ||
            insn->bit_mask != 0 || insn->divmod_cast_types != 0)
            return 0;
        if (insn->opcode != MIR_LOAD && insn->opcode != MIR_STORE)
            continue;
        if (!mir_scalar_memory_location(
                insn, &memory_type, &memory_storage,
                &memory_offset) ||
            insn->type != memory_type ||
            !mir_machine_named_nonvolatile(insn))
            return 0;
        if (insn->opcode == MIR_LOAD) {
            if (insn->memory_size != 0)
                return 0;
        } else {
            source = mir_definition(insn->src1);
            if (source == NULL || source->type != memory_type ||
                insn->memory_size != type_size(memory_type))
                return 0;
        }
    }

    for (item = 0;
         item < (int)(sizeof(count_types) / sizeof(count_types[0]));
         ++item)
        if (!mir_match_matrix_product_count_type(
                mir.insns[count_types[item]].type))
            return 0;
    for (item = 0;
         item < (int)(sizeof(word_types) / sizeof(word_types[0]));
         ++item)
        if (!mir_match_matrix_product_word_type(
                mir.insns[word_types[item]].type))
            return 0;
    for (item = 0;
         item < (int)(sizeof(long_types) / sizeof(long_types[0]));
         ++item)
        if (!mir_match_matrix_product_long_type(
                mir.insns[long_types[item]].type))
            return 0;
    for (item = 0;
         item < (int)(sizeof(pointer_types) /
                      sizeof(pointer_types[0]));
         ++item)
        if (!mir_match_matrix_product_pointer_type(
                mir.insns[pointer_types[item]].type))
            return 0;
    for (item = 0;
         item < (int)(sizeof(zero_types) / sizeof(zero_types[0]));
         ++item)
        if (mir.insns[zero_types[item]].type != 0)
            return 0;

    for (item = 0;
         item < (int)(sizeof(word_binary_types) /
                      sizeof(word_binary_types[0]));
         ++item)
        if (!mir_match_matrix_product_word_type(
                mir.insns[word_binary_types[item]].secondary_offset))
            return 0;
    for (item = 0;
         item < (int)(sizeof(long_comparison_types) /
                      sizeof(long_comparison_types[0]));
         ++item)
        if (!mir_match_matrix_product_long_type(
                mir.insns[
                    long_comparison_types[item]].secondary_offset))
            return 0;
    for (item = 0;
         item < (int)(sizeof(long_binary_types) /
                      sizeof(long_binary_types[0]));
         ++item)
        if (!mir_match_matrix_product_long_type(
                mir.insns[long_binary_types[item]].secondary_offset))
            return 0;
    for (item = 0;
         item < (int)(sizeof(pointer_binary_types) /
                      sizeof(pointer_binary_types[0]));
         ++item)
        if (!mir_match_matrix_product_pointer_type(
                mir.insns[
                    pointer_binary_types[item]].secondary_offset))
            return 0;
    for (item = 0;
         item < (int)(sizeof(count_binary_types) /
                      sizeof(count_binary_types[0]));
         ++item)
        if (!mir_match_matrix_product_count_type(
                mir.insns[count_binary_types[item]].secondary_offset))
            return 0;
    return 1;
}

static int mir_match_matrix_product_clear(
    struct MirMatrixProductSchedule *plan)
{
    const struct MirInsn *call = &mir.insns[18];
    struct Sym *function;
    static const int argument_instructions[] = {8, 10, 17};
    int arguments[3];
    int argument;

    if (!mir_attention_call_arguments(call, 3, arguments) ||
        arguments[0] != mir.insns[6].dst ||
        arguments[1] != mir.insns[9].dst ||
        arguments[2] != mir.insns[15].dst ||
        !mir_machine_same_location(
            &mir.insns[3], &mir.insns[6]) ||
        !mir_machine_constant_equals(mir.insns[9].dst, 0) ||
        !mir_machine_constant_equals(mir.insns[12].dst, 2) ||
        mir.insns[14].opcode != MIR_UNARY ||
        mir.insns[14].immediate != 0 ||
        mir.insns[14].src1 != mir.insns[5].dst ||
        !mir_match_matrix_product_word_type(mir.insns[14].type) ||
        mir.insns[15].opcode != MIR_BINARY ||
        mir.insns[15].immediate != '*' ||
        mir.insns[15].src1 != mir.insns[14].dst ||
        mir.insns[15].src2 != mir.insns[12].dst ||
        !mir_match_matrix_product_word_type(
            mir.insns[15].secondary_offset) ||
        type_ptr_depth(call->type) == 0 ||
        type_size(call->type) != 2 ||
        call->src1 != -1 || call->src2 != -1 ||
        call->immediate != 0 || call->memory_size != 0 ||
        (call->memory_flags &
         (MIR_CALL_FLAG_VARIADIC |
          MIR_CALL_FLAG_FORMAT_RUNTIME |
          MIR_CALL_FLAG_INLINE_SUBSTITUTABLE)) != 0 ||
        call->pointee_volatile_mask != 0 ||
        call->has_pointer_qualifiers ||
        call->bit_width != 0 || call->bit_shift != 0 ||
        call->bit_mask != 0 || call->divmod_cast_types != 0)
        return 0;
    for (argument = 0; argument < 3; ++argument) {
        const struct MirInsn *arg =
            &mir.insns[argument_instructions[argument]];

        if (arg->src1 != arguments[argument] ||
            arg->src2 != -1 ||
            arg->immediate != argument ||
            arg->memory_size != 0 ||
            !mir_matrix_product_clean_auxiliary_metadata(arg))
            return 0;
    }
    function = find_global(call->name);
    if (function == NULL || function->storage != SC_FUNC ||
        function->is_funcptr || function->is_noreturn ||
        !function->has_proto || function->proto_variadic ||
        function->proto_nargs != 3 ||
        function->type != call->type ||
        type_ptr_depth(function->proto_types[0]) == 0 ||
        type_size(function->proto_types[0]) != 2 ||
        type_ptr_depth(function->proto_types[1]) != 0 ||
        type_size(function->proto_types[1]) != 2 ||
        type_ptr_depth(function->proto_types[2]) != 0 ||
        type_size(function->proto_types[2]) != 2 ||
        strcmp(asm_name_for(sym_asm_name(function)), "__mset") ||
        (call->base_name[0] != 0 &&
         strcmp(call->base_name,
                asm_name_for(sym_asm_name(function)))))
        return 0;
    plan->clear_function = function;
    return 1;
}

static int mir_match_matrix_product_schedule_kind(
    struct MirMatrixProductSchedule *plan, int kind)
{
    static const int transposed_opcodes[101] = {
        MIR_LABEL, MIR_PARAM, MIR_PARAM, MIR_PARAM, MIR_PARAM,
        MIR_PARAM, MIR_LOAD, MIR_NOP, MIR_ARG, MIR_CONST, MIR_ARG,
        MIR_NOP, MIR_CONST, MIR_NOP, MIR_UNARY, MIR_BINARY, MIR_NOP,
        MIR_ARG, MIR_CALL, MIR_NOP, MIR_CONST, MIR_STORE, MIR_LABEL,
        MIR_LOAD, MIR_LOAD, MIR_NOP, MIR_NOP, MIR_PHI, MIR_NOP,
        MIR_NOP, MIR_UNARY, MIR_UNARY, MIR_BINARY, MIR_BRANCH_FALSE,
        MIR_LOAD, MIR_CONST, MIR_BINARY, MIR_STORE, MIR_LOAD_INDIRECT,
        MIR_NOP, MIR_STORE, MIR_NOP, MIR_CONST, MIR_STORE, MIR_LABEL,
        MIR_LOAD, MIR_LOAD, MIR_NOP, MIR_NOP, MIR_NOP, MIR_NOP,
        MIR_NOP, MIR_LOAD, MIR_NOP, MIR_UNARY, MIR_UNARY, MIR_BINARY,
        MIR_BRANCH_FALSE, MIR_LOAD, MIR_CONST, MIR_BINARY, MIR_STORE,
        MIR_LOAD_INDIRECT, MIR_STORE, MIR_LOAD, MIR_UNARY, MIR_NOP,
        MIR_UNARY, MIR_BINARY, MIR_ARG, MIR_CALL, MIR_STORE, MIR_LOAD,
        MIR_LOAD, MIR_INDEX_ADDRESS, MIR_STORE, MIR_LOAD, MIR_LOAD,
        MIR_LOAD_INDIRECT, MIR_UNARY, MIR_LOAD, MIR_UNARY, MIR_BINARY,
        MIR_ARG, MIR_CALL, MIR_STORE_INDIRECT, MIR_LABEL, MIR_LOAD,
        MIR_CONST, MIR_BINARY, MIR_STORE, MIR_JUMP, MIR_LABEL, MIR_NOP,
        MIR_LABEL, MIR_NOP, MIR_CONST, MIR_BINARY, MIR_STORE, MIR_JUMP,
        MIR_LABEL
    };
    static const int outer_opcodes[90] = {
        MIR_LABEL, MIR_PARAM, MIR_PARAM, MIR_PARAM, MIR_PARAM,
        MIR_PARAM, MIR_NOP, MIR_CONST, MIR_STORE, MIR_LABEL, MIR_LOAD,
        MIR_LOAD, MIR_NOP, MIR_NOP, MIR_NOP, MIR_PHI, MIR_NOP, MIR_NOP,
        MIR_UNARY, MIR_UNARY, MIR_BINARY, MIR_BRANCH_FALSE, MIR_LOAD,
        MIR_CONST, MIR_BINARY, MIR_STORE, MIR_LOAD_INDIRECT, MIR_NOP,
        MIR_STORE, MIR_NOP, MIR_CONST, MIR_STORE, MIR_LABEL, MIR_LOAD,
        MIR_LOAD, MIR_NOP, MIR_NOP, MIR_NOP, MIR_NOP, MIR_NOP, MIR_NOP,
        MIR_LOAD, MIR_NOP, MIR_UNARY, MIR_UNARY, MIR_BINARY,
        MIR_BRANCH_FALSE, MIR_NOP, MIR_LOAD, MIR_INDEX_ADDRESS,
        MIR_LOAD_INDIRECT, MIR_STORE, MIR_NOP, MIR_UNARY, MIR_LOAD,
        MIR_UNARY, MIR_BINARY, MIR_ARG, MIR_CALL, MIR_STORE, MIR_LOAD,
        MIR_CONST, MIR_BINARY, MIR_STORE, MIR_STORE, MIR_LOAD, MIR_LOAD,
        MIR_LOAD_INDIRECT, MIR_UNARY, MIR_LOAD, MIR_UNARY, MIR_BINARY,
        MIR_ARG, MIR_CALL, MIR_STORE_INDIRECT, MIR_LABEL, MIR_LOAD,
        MIR_CONST, MIR_BINARY, MIR_STORE, MIR_JUMP, MIR_LABEL, MIR_NOP,
        MIR_LABEL, MIR_NOP, MIR_CONST, MIR_BINARY, MIR_STORE, MIR_JUMP,
        MIR_LABEL
    };
    static const int transposed_pointer_types[] = {
        6, 23, 24, 34, 35, 36, 45, 46, 58, 59, 60, 72, 74, 76, 77
    };
    static const int outer_pointer_types[] = {
        10, 11, 22, 23, 24, 33, 34, 49, 60, 61, 62, 65, 66
    };
    static const int transposed_count_types[] = {
        20, 27, 42, 52, 73, 87, 88, 89, 96, 97
    };
    static const int outer_count_types[] = {
        7, 15, 30, 41, 48, 76, 77, 78, 85, 86
    };
    static const int transposed_word_types[] = {
        9, 12, 14, 15, 30, 31, 32, 38, 54, 55, 56, 62, 64,
        70, 78, 80, 84
    };
    static const int outer_word_types[] = {
        18, 19, 20, 26, 43, 44, 45, 50, 54, 58, 67, 69, 73
    };
    static const int transposed_long_types[] = {
        65, 67, 68, 69, 79, 81, 82, 83
    };
    static const int outer_long_types[] = {
        53, 55, 56, 57, 68, 70, 71, 72
    };
    const int *expected = kind == MIR_MATRIX_PRODUCT_TRANSPOSED
        ? transposed_opcodes : outer_opcodes;
    const int *pointer_types = kind == MIR_MATRIX_PRODUCT_TRANSPOSED
        ? transposed_pointer_types : outer_pointer_types;
    const int *count_types = kind == MIR_MATRIX_PRODUCT_TRANSPOSED
        ? transposed_count_types : outer_count_types;
    const int *word_types = kind == MIR_MATRIX_PRODUCT_TRANSPOSED
        ? transposed_word_types : outer_word_types;
    const int *long_types = kind == MIR_MATRIX_PRODUCT_TRANSPOSED
        ? transposed_long_types : outer_long_types;
    int count = kind == MIR_MATRIX_PRODUCT_TRANSPOSED ? 101 : 90;
    int pointer_type_count = kind == MIR_MATRIX_PRODUCT_TRANSPOSED
        ? (int)(sizeof(transposed_pointer_types) /
                sizeof(transposed_pointer_types[0]))
        : (int)(sizeof(outer_pointer_types) /
                sizeof(outer_pointer_types[0]));
    int count_type_count = kind == MIR_MATRIX_PRODUCT_TRANSPOSED
        ? (int)(sizeof(transposed_count_types) /
                sizeof(transposed_count_types[0]))
        : (int)(sizeof(outer_count_types) /
                sizeof(outer_count_types[0]));
    int word_type_count = kind == MIR_MATRIX_PRODUCT_TRANSPOSED
        ? (int)(sizeof(transposed_word_types) /
                sizeof(transposed_word_types[0]))
        : (int)(sizeof(outer_word_types) /
                sizeof(outer_word_types[0]));
    int long_type_count = kind == MIR_MATRIX_PRODUCT_TRANSPOSED
        ? (int)(sizeof(transposed_long_types) /
                sizeof(transposed_long_types[0]))
        : (int)(sizeof(outer_long_types) /
                sizeof(outer_long_types[0]));
    int outer_initial = kind == MIR_MATRIX_PRODUCT_TRANSPOSED ? 20 : 7;
    int outer_store = outer_initial + 1;
    int outer_label = kind == MIR_MATRIX_PRODUCT_TRANSPOSED ? 22 : 9;
    int matrix_load = outer_label + 1;
    int source_load = outer_label + 2;
    int outer_phi = kind == MIR_MATRIX_PRODUCT_TRANSPOSED ? 27 : 15;
    int outer_conversion = outer_phi + 3;
    int rows_conversion = outer_phi + 4;
    int outer_compare = outer_phi + 5;
    int outer_branch = outer_phi + 6;
    int source_reload = kind == MIR_MATRIX_PRODUCT_TRANSPOSED ? 34 : 22;
    int source_step = source_reload + 2;
    int source_store = source_reload + 3;
    int scalar_load = source_reload + 4;
    int scalar_store = source_reload + 6;
    int inner_initial = kind == MIR_MATRIX_PRODUCT_TRANSPOSED ? 42 : 30;
    int inner_store = inner_initial + 1;
    int inner_label = inner_initial + 2;
    int inner_phi_load = kind == MIR_MATRIX_PRODUCT_TRANSPOSED ? 52 : 41;
    int columns_conversion = inner_phi_load + 3;
    int inner_compare = inner_phi_load + 4;
    int inner_branch = inner_phi_load + 5;
    int convert_call = kind == MIR_MATRIX_PRODUCT_TRANSPOSED ? 70 : 58;
    int clamp_call = kind == MIR_MATRIX_PRODUCT_TRANSPOSED ? 84 : 73;
    int inner_continue = kind == MIR_MATRIX_PRODUCT_TRANSPOSED ? 86 : 75;
    int inner_increment = inner_continue + 3;
    int inner_loop_store = inner_continue + 4;
    int inner_jump = inner_continue + 5;
    int inner_done = inner_continue + 6;
    int outer_continue = inner_continue + 8;
    int outer_increment = outer_continue + 3;
    int outer_loop_store = outer_continue + 4;
    int outer_jump = outer_continue + 5;
    int outer_done = outer_continue + 6;
    int instruction;
    int item;

    memset(plan, 0, sizeof(*plan));
    if ((kind != MIR_MATRIX_PRODUCT_TRANSPOSED &&
         kind != MIR_MATRIX_PRODUCT_OUTER) ||
        mir.count != count || mir_cfg_block_count() != 7 ||
        mir.has_vla || (mir.return_type & 15) != TYPE_VOID ||
        mir.aggregate_temp_bytes != 0)
        return 0;
    for (instruction = 0; instruction < count; ++instruction)
        if (mir.insns[instruction].opcode != expected[instruction])
            return mir_machine_reject(
                "matrix-product-schedule", "opcodes");
    if (!mir_match_matrix_product_parameter(
            1, 2, 1, &plan->matrix_stack_offset) ||
        !mir_match_matrix_product_parameter(
            2, 4, 1, &plan->source_stack_offset) ||
        !mir_match_matrix_product_parameter(
            3, 6, 1, &plan->vector_stack_offset) ||
        !mir_match_matrix_product_parameter(
            4, 8, 0, &plan->rows_stack_offset) ||
        !mir_match_matrix_product_parameter(
            5, 10, 0, &plan->columns_stack_offset))
        return mir_machine_reject(
            "matrix-product-schedule", "parameters");
    plan->kind = kind;
    if (kind == MIR_MATRIX_PRODUCT_TRANSPOSED &&
        !mir_match_matrix_product_clear(plan))
        return mir_machine_reject(
            "matrix-product-schedule", "clear");

    for (instruction = 0; instruction < count; ++instruction) {
        const struct MirInsn *insn = &mir.insns[instruction];
        const struct MirInsn *source;
        int memory_type;
        int memory_storage;
        int memory_offset;

        if (insn->opcode == MIR_BINARY &&
            insn->secondary_offset != insn->type)
            return mir_machine_reject(
                "matrix-product-schedule", "binary-types");
        if (insn->opcode == MIR_LOAD ||
            insn->opcode == MIR_STORE) {
            if (!mir_scalar_memory_location(
                    insn, &memory_type, &memory_storage,
                    &memory_offset) ||
                insn->type != memory_type ||
                !mir_machine_named_nonvolatile(insn))
                return mir_machine_reject(
                    "matrix-product-schedule", "named-memory");
            if (insn->opcode == MIR_LOAD) {
                if (insn->memory_size != 0)
                    return mir_machine_reject(
                        "matrix-product-schedule", "named-memory");
            } else {
                source = mir_definition(insn->src1);
                if (source == NULL || source->type != memory_type ||
                    insn->memory_size != type_size(memory_type))
                    return mir_machine_reject(
                        "matrix-product-schedule", "named-memory");
            }
        } else if (insn->opcode == MIR_LOAD_INDIRECT) {
            if (!mir_match_matrix_product_word_type(insn->type) ||
                insn->memory_size != 2)
                return mir_machine_reject(
                    "matrix-product-schedule", "indirect-load");
        } else if (insn->opcode == MIR_INDEX_ADDRESS) {
            if (!mir_match_matrix_product_pointer_type(insn->type) ||
                insn->immediate != 2 || insn->memory_size != 2)
                return mir_machine_reject(
                    "matrix-product-schedule", "index-address");
        } else if (insn->opcode == MIR_STORE_INDIRECT) {
            const struct MirInsn *address =
                mir_definition(insn->src1);
            const struct MirInsn *value =
                mir_definition(insn->src2);

            if (address == NULL || value == NULL ||
                !mir_match_matrix_product_pointer_type(address->type) ||
                !mir_match_matrix_product_word_type(value->type) ||
                insn->memory_size != 2)
                return mir_machine_reject(
                    "matrix-product-schedule", "indirect-store");
        }
    }
    for (item = 0; item < pointer_type_count; ++item)
        if (!mir_match_matrix_product_pointer_type(
                mir.insns[pointer_types[item]].type))
            return mir_machine_reject(
                "matrix-product-schedule", "pointer-types");
    for (item = 0; item < count_type_count; ++item)
        if (!mir_match_matrix_product_count_type(
                mir.insns[count_types[item]].type))
            return mir_machine_reject(
                "matrix-product-schedule", "count-types");
    for (item = 0; item < word_type_count; ++item)
        if (!mir_match_matrix_product_word_type(
                mir.insns[word_types[item]].type))
            return mir_machine_reject(
                "matrix-product-schedule", "word-types");
    for (item = 0; item < long_type_count; ++item)
        if (!mir_match_matrix_product_long_type(
                mir.insns[long_types[item]].type))
            return mir_machine_reject(
                "matrix-product-schedule", "long-types");

    if (!mir_machine_constant_equals(
            mir.insns[outer_initial].dst, 0) ||
        !mir_machine_unobservable_local_store(
            &mir.insns[outer_store]) ||
        mir.insns[outer_store].src1 !=
            mir.insns[outer_initial].dst ||
        !mir_machine_same_location(
            &mir.insns[1], &mir.insns[matrix_load]) ||
        !mir_machine_same_location(
            &mir.insns[2], &mir.insns[source_load]) ||
        mir.insns[outer_phi].src1 !=
            mir.insns[outer_initial].dst ||
        mir.insns[outer_phi].src2 !=
            mir.insns[outer_increment].dst ||
        mir.insns[outer_phi].phi_pred1 != mir.insns[0].label ||
        mir.insns[outer_phi].phi_pred2 !=
            mir.insns[outer_continue].label ||
        mir.insns[outer_phi].object !=
            mir.insns[outer_store].object ||
        !mir_match_matrix_product_count_type(
            mir.insns[outer_phi].type) ||
        mir.insns[outer_conversion].opcode != MIR_UNARY ||
        mir.insns[outer_conversion].immediate != 0 ||
        mir.insns[outer_conversion].src1 !=
            mir.insns[outer_phi].dst ||
        !mir_match_matrix_product_word_type(
            mir.insns[outer_conversion].type) ||
        mir.insns[rows_conversion].opcode != MIR_UNARY ||
        mir.insns[rows_conversion].immediate != 0 ||
        mir.insns[rows_conversion].src1 != mir.insns[4].dst ||
        !mir_match_matrix_product_word_type(
            mir.insns[rows_conversion].type) ||
        mir.insns[outer_compare].immediate != '<' ||
        mir.insns[outer_compare].src1 !=
            mir.insns[outer_conversion].dst ||
        mir.insns[outer_compare].src2 !=
            mir.insns[rows_conversion].dst ||
        !mir_match_matrix_product_word_type(
            mir.insns[outer_compare].secondary_offset) ||
        mir.insns[outer_branch].src1 !=
            mir.insns[outer_compare].dst ||
        mir.insns[outer_branch].label !=
            mir.insns[outer_done].label)
        return mir_machine_reject(
            "matrix-product-schedule", "outer-loop");

    if (!mir_machine_same_location(
            &mir.insns[2], &mir.insns[source_reload]) ||
        !mir_machine_constant_equals(
            mir.insns[source_reload + 1].dst, 2) ||
        mir.insns[source_step].immediate != '+' ||
        mir.insns[source_step].src1 !=
            mir.insns[source_reload].dst ||
        mir.insns[source_step].src2 !=
            mir.insns[source_reload + 1].dst ||
        !mir_machine_same_location(
            &mir.insns[2], &mir.insns[source_store]) ||
        mir.insns[source_store].src1 !=
            mir.insns[source_step].dst ||
        mir.insns[scalar_load].opcode != MIR_LOAD_INDIRECT ||
        mir.insns[scalar_load].src1 !=
            mir.insns[source_reload].dst ||
        mir.insns[scalar_load].memory_size != 2 ||
        (mir.insns[scalar_load].memory_flags & (1 | 8)) != 0 ||
        !mir_match_matrix_product_word_type(
            mir.insns[scalar_load].type) ||
        !mir_machine_unobservable_local_store(
            &mir.insns[scalar_store]) ||
        mir.insns[scalar_store].src1 !=
            mir.insns[scalar_load].dst ||
        !mir_machine_constant_equals(
            mir.insns[inner_initial].dst, 0) ||
        !mir_machine_unobservable_local_store(
            &mir.insns[inner_store]) ||
        mir.insns[inner_store].src1 !=
            mir.insns[inner_initial].dst)
        return mir_machine_reject(
            "matrix-product-schedule", "source");

    if (mir.insns[inner_phi_load].opcode != MIR_LOAD ||
        !mir_machine_same_location(
            &mir.insns[inner_store],
            &mir.insns[inner_phi_load]) ||
        mir.insns[columns_conversion].opcode != MIR_UNARY ||
        mir.insns[columns_conversion].immediate != 0 ||
        mir.insns[columns_conversion].src1 != mir.insns[5].dst ||
        !mir_match_matrix_product_word_type(
            mir.insns[columns_conversion].type) ||
        mir.insns[inner_compare].immediate != '<' ||
        mir.insns[inner_compare].src1 !=
            mir.insns[inner_phi_load + 2].dst ||
        mir.insns[inner_compare].src2 !=
            mir.insns[columns_conversion].dst ||
        !mir_match_matrix_product_word_type(
            mir.insns[inner_compare].secondary_offset) ||
        mir.insns[inner_branch].src1 !=
            mir.insns[inner_compare].dst ||
        mir.insns[inner_branch].label !=
            mir.insns[inner_done].label)
        return mir_machine_reject(
            "matrix-product-schedule", "inner-loop");

    if (kind == MIR_MATRIX_PRODUCT_TRANSPOSED) {
        if (!mir_machine_same_location(
                &mir.insns[1], &mir.insns[58]) ||
            !mir_machine_constant_equals(mir.insns[59].dst, 2) ||
            mir.insns[60].immediate != '+' ||
            mir.insns[60].src1 != mir.insns[58].dst ||
            mir.insns[60].src2 != mir.insns[59].dst ||
            !mir_machine_same_location(
                &mir.insns[1], &mir.insns[61]) ||
            mir.insns[61].src1 != mir.insns[60].dst ||
            mir.insns[62].src1 != mir.insns[58].dst ||
            mir.insns[62].memory_size != 2 ||
            (mir.insns[62].memory_flags & (1 | 8)) != 0 ||
            !mir_machine_unobservable_local_store(
                &mir.insns[63]) ||
            mir.insns[63].src1 != mir.insns[62].dst ||
            !mir_machine_same_location(
                &mir.insns[63], &mir.insns[64]) ||
            mir.insns[65].src1 != mir.insns[64].dst ||
            !mir_match_matrix_product_long_type(
                mir.insns[65].type) ||
            mir.insns[67].src1 != mir.insns[scalar_load].dst ||
            !mir_match_matrix_product_long_type(
                mir.insns[67].type) ||
            mir.insns[68].immediate != '*' ||
            mir.insns[68].src1 != mir.insns[65].dst ||
            mir.insns[68].src2 != mir.insns[67].dst ||
            !mir_match_matrix_product_long_type(
                mir.insns[68].type) ||
            !mir_match_matrix_product_call(
                &mir.insns[convert_call],
                mir.insns[68].dst,
                &plan->convert_function) ||
            !mir_machine_same_location(
                &mir.insns[3], &mir.insns[72]) ||
            !mir_machine_same_location(
                &mir.insns[inner_store], &mir.insns[73]) ||
            mir.insns[74].src1 != mir.insns[72].dst ||
            mir.insns[74].src2 != mir.insns[73].dst ||
            mir.insns[74].immediate != 2 ||
            mir.insns[74].memory_size != 2 ||
            !mir_machine_unobservable_local_store(
                &mir.insns[75]) ||
            mir.insns[75].src1 != mir.insns[74].dst ||
            !mir_machine_same_location(
                &mir.insns[75], &mir.insns[76]) ||
            !mir_machine_same_location(
                &mir.insns[75], &mir.insns[77]) ||
            mir.insns[78].src1 != mir.insns[77].dst ||
            mir.insns[78].memory_size != 2 ||
            (mir.insns[78].memory_flags & (1 | 8)) != 0 ||
            mir.insns[79].src1 != mir.insns[78].dst ||
            !mir_match_matrix_product_long_type(
                mir.insns[79].type) ||
            !mir_machine_same_location(
                &mir.insns[convert_call + 1],
                &mir.insns[80]) ||
            mir.insns[81].src1 != mir.insns[80].dst ||
            !mir_match_matrix_product_long_type(
                mir.insns[81].type) ||
            mir.insns[82].immediate != '+' ||
            mir.insns[82].src1 != mir.insns[79].dst ||
            mir.insns[82].src2 != mir.insns[81].dst ||
            !mir_match_matrix_product_long_type(
                mir.insns[82].type) ||
            !mir_match_matrix_product_call(
                &mir.insns[clamp_call],
                mir.insns[82].dst,
                &plan->clamp_function) ||
            mir.insns[85].src1 != mir.insns[76].dst ||
            mir.insns[85].src2 != mir.insns[clamp_call].dst ||
            mir.insns[85].memory_size != 2 ||
            (mir.insns[85].memory_flags & (1 | 8)) != 0)
            return mir_machine_reject(
                "matrix-product-schedule", "transposed-body");
    } else {
        if (!mir_machine_same_location(
                &mir.insns[inner_store], &mir.insns[48]) ||
            mir.insns[49].src1 != mir.insns[3].dst ||
            mir.insns[49].src2 != mir.insns[48].dst ||
            mir.insns[49].immediate != 2 ||
            mir.insns[49].memory_size != 2 ||
            mir.insns[50].src1 != mir.insns[49].dst ||
            mir.insns[50].memory_size != 2 ||
            (mir.insns[50].memory_flags & (1 | 8)) != 0 ||
            !mir_machine_unobservable_local_store(
                &mir.insns[51]) ||
            mir.insns[51].src1 != mir.insns[50].dst ||
            mir.insns[53].src1 != mir.insns[scalar_load].dst ||
            !mir_match_matrix_product_long_type(
                mir.insns[53].type) ||
            !mir_machine_same_location(
                &mir.insns[51], &mir.insns[54]) ||
            mir.insns[55].src1 != mir.insns[54].dst ||
            !mir_match_matrix_product_long_type(
                mir.insns[55].type) ||
            mir.insns[56].immediate != '*' ||
            mir.insns[56].src1 != mir.insns[53].dst ||
            mir.insns[56].src2 != mir.insns[55].dst ||
            !mir_match_matrix_product_long_type(
                mir.insns[56].type) ||
            !mir_match_matrix_product_call(
                &mir.insns[convert_call],
                mir.insns[56].dst,
                &plan->convert_function) ||
            !mir_machine_same_location(
                &mir.insns[1], &mir.insns[60]) ||
            !mir_machine_constant_equals(mir.insns[61].dst, 2) ||
            mir.insns[62].immediate != '+' ||
            mir.insns[62].src1 != mir.insns[60].dst ||
            mir.insns[62].src2 != mir.insns[61].dst ||
            !mir_machine_same_location(
                &mir.insns[1], &mir.insns[63]) ||
            mir.insns[63].src1 != mir.insns[62].dst ||
            !mir_machine_unobservable_local_store(
                &mir.insns[64]) ||
            mir.insns[64].src1 != mir.insns[60].dst ||
            !mir_machine_same_location(
                &mir.insns[64], &mir.insns[65]) ||
            !mir_machine_same_location(
                &mir.insns[64], &mir.insns[66]) ||
            mir.insns[67].src1 != mir.insns[66].dst ||
            mir.insns[67].memory_size != 2 ||
            (mir.insns[67].memory_flags & (1 | 8)) != 0 ||
            mir.insns[68].src1 != mir.insns[67].dst ||
            !mir_match_matrix_product_long_type(
                mir.insns[68].type) ||
            !mir_machine_same_location(
                &mir.insns[convert_call + 1],
                &mir.insns[69]) ||
            mir.insns[70].src1 != mir.insns[69].dst ||
            !mir_match_matrix_product_long_type(
                mir.insns[70].type) ||
            mir.insns[71].immediate != '+' ||
            mir.insns[71].src1 != mir.insns[68].dst ||
            mir.insns[71].src2 != mir.insns[70].dst ||
            !mir_match_matrix_product_long_type(
                mir.insns[71].type) ||
            !mir_match_matrix_product_call(
                &mir.insns[clamp_call],
                mir.insns[71].dst,
                &plan->clamp_function) ||
            mir.insns[74].src1 != mir.insns[65].dst ||
            mir.insns[74].src2 != mir.insns[clamp_call].dst ||
            mir.insns[74].memory_size != 2 ||
            (mir.insns[74].memory_flags & (1 | 8)) != 0)
            return mir_machine_reject(
                "matrix-product-schedule", "outer-body");
    }

    if (!mir_machine_constant_equals(
            mir.insns[inner_increment - 1].dst, 1) ||
        mir.insns[inner_increment].immediate != '+' ||
        mir.insns[inner_increment].src1 !=
        mir.insns[inner_continue + 1].dst ||
        mir.insns[inner_increment].src2 !=
            mir.insns[inner_increment - 1].dst ||
        !mir_machine_same_location(
            &mir.insns[inner_store],
            &mir.insns[inner_loop_store]) ||
        mir.insns[inner_loop_store].src1 !=
            mir.insns[inner_increment].dst ||
        mir.insns[inner_jump].label !=
            mir.insns[inner_label].label ||
        !mir_machine_constant_equals(
            mir.insns[outer_increment - 1].dst, 1) ||
        mir.insns[outer_increment].immediate != '+' ||
        mir.insns[outer_increment].src1 !=
            mir.insns[outer_phi].dst ||
        mir.insns[outer_increment].src2 !=
            mir.insns[outer_increment - 1].dst ||
        !mir_machine_same_location(
            &mir.insns[outer_store],
            &mir.insns[outer_loop_store]) ||
        mir.insns[outer_loop_store].src1 !=
            mir.insns[outer_increment].dst ||
        mir.insns[outer_jump].label !=
            mir.insns[outer_label].label)
        return mir_machine_reject(
            "matrix-product-schedule", "increments");
    return 1;
}

static int mir_match_matrix_product_add_schedule(
    struct MirMatrixProductSchedule *plan)
{
    static const int expected_opcodes[141] = {
        MIR_LABEL, MIR_PARAM, MIR_PARAM, MIR_PARAM, MIR_PARAM,
        MIR_PARAM, MIR_NOP, MIR_CONST, MIR_STORE, MIR_LABEL,
        MIR_LOAD, MIR_NOP, MIR_LOAD, MIR_NOP, MIR_NOP, MIR_PHI,
        MIR_NOP, MIR_NOP, MIR_UNARY, MIR_UNARY, MIR_BINARY,
        MIR_BRANCH_FALSE, MIR_NOP, MIR_CONST, MIR_STORE, MIR_NOP,
        MIR_CONST, MIR_STORE, MIR_LABEL, MIR_LOAD, MIR_NOP, MIR_LOAD,
        MIR_NOP, MIR_NOP, MIR_NOP, MIR_NOP, MIR_NOP, MIR_LOAD,
        MIR_NOP, MIR_UNARY, MIR_UNARY, MIR_BINARY, MIR_BRANCH_FALSE,
        MIR_LOAD, MIR_LOAD, MIR_CONST, MIR_BINARY, MIR_STORE,
        MIR_LOAD_INDIRECT, MIR_UNARY, MIR_NOP, MIR_LOAD,
        MIR_INDEX_ADDRESS, MIR_LOAD_INDIRECT, MIR_UNARY, MIR_BINARY,
        MIR_BINARY, MIR_NOP, MIR_STORE, MIR_LABEL, MIR_LOAD, MIR_CONST,
        MIR_BINARY, MIR_STORE, MIR_JUMP, MIR_LABEL, MIR_LOAD, MIR_NOP,
        MIR_NOP, MIR_NOP, MIR_CONST, MIR_BINARY, MIR_BRANCH_FALSE,
        MIR_CONST, MIR_LABEL, MIR_JUMP, MIR_LABEL, MIR_LOAD, MIR_NOP,
        MIR_NOP, MIR_NOP, MIR_NOP, MIR_CONST, MIR_BINARY,
        MIR_BRANCH_FALSE, MIR_NOP, MIR_CONST, MIR_LABEL, MIR_JUMP,
        MIR_LABEL, MIR_LOAD, MIR_NOP, MIR_CONST, MIR_BINARY,
        MIR_BRANCH_FALSE, MIR_LOAD, MIR_UNARY, MIR_CONST, MIR_BINARY,
        MIR_UNARY, MIR_UNARY, MIR_LABEL, MIR_JUMP, MIR_LABEL, MIR_LOAD,
        MIR_CONST, MIR_BINARY, MIR_UNARY, MIR_LABEL, MIR_LABEL, MIR_PHI,
        MIR_LABEL, MIR_LABEL, MIR_PHI, MIR_LABEL, MIR_LABEL, MIR_PHI,
        MIR_STORE, MIR_LOAD, MIR_CONST, MIR_BINARY, MIR_STORE,
        MIR_STORE, MIR_LOAD, MIR_LOAD, MIR_LOAD_INDIRECT, MIR_UNARY,
        MIR_LOAD, MIR_UNARY, MIR_BINARY, MIR_ARG, MIR_CALL,
        MIR_STORE_INDIRECT, MIR_NOP, MIR_LABEL, MIR_NOP, MIR_CONST,
        MIR_BINARY, MIR_STORE, MIR_JUMP, MIR_LABEL
    };
    int instruction;

    memset(plan, 0, sizeof(*plan));
    if (mir.count != 141 || mir_cfg_block_count() != 19 ||
        mir.has_vla || (mir.return_type & 15) != TYPE_VOID ||
        mir.aggregate_temp_bytes != 0)
        return 0;
    for (instruction = 0; instruction < 141; ++instruction)
        if (mir.insns[instruction].opcode !=
            expected_opcodes[instruction])
            return mir_machine_reject(
                "matrix-product-add-schedule", "opcodes");
    if (!mir_match_matrix_product_add_metadata())
        return mir_machine_reject(
            "matrix-product-add-schedule", "metadata");
    if (!mir_match_matrix_product_parameter(
            1, 2, 1, &plan->matrix_stack_offset) ||
        !mir_match_matrix_product_parameter(
            2, 4, 1, &plan->source_stack_offset) ||
        !mir_match_matrix_product_parameter(
            3, 6, 1, &plan->vector_stack_offset) ||
        !mir_match_matrix_product_parameter(
            4, 8, 0, &plan->rows_stack_offset) ||
        !mir_match_matrix_product_parameter(
            5, 10, 0, &plan->columns_stack_offset))
        return mir_machine_reject(
            "matrix-product-add-schedule", "parameters");
    plan->kind = MIR_MATRIX_PRODUCT_ADD;

    if (!mir_machine_constant_equals(mir.insns[7].dst, 0) ||
        !mir_machine_unobservable_local_store(&mir.insns[8]) ||
        mir.insns[8].src1 != mir.insns[7].dst ||
        !mir_machine_same_location(&mir.insns[1], &mir.insns[10]) ||
        !mir_machine_same_location(&mir.insns[3], &mir.insns[12]) ||
        mir.insns[15].src1 != mir.insns[7].dst ||
        mir.insns[15].src2 != mir.insns[137].dst ||
        mir.insns[15].phi_pred1 != mir.insns[0].label ||
        mir.insns[15].phi_pred2 != mir.insns[134].label ||
        mir.insns[15].object != mir.insns[8].object ||
        !mir_match_matrix_product_count_type(mir.insns[15].type) ||
        mir.insns[18].immediate != 0 ||
        mir.insns[18].src1 != mir.insns[15].dst ||
        !mir_match_matrix_product_word_type(mir.insns[18].type) ||
        mir.insns[19].immediate != 0 ||
        mir.insns[19].src1 != mir.insns[4].dst ||
        !mir_match_matrix_product_word_type(mir.insns[19].type) ||
        mir.insns[20].immediate != '<' ||
        mir.insns[20].src1 != mir.insns[18].dst ||
        mir.insns[20].src2 != mir.insns[19].dst ||
        !mir_match_matrix_product_word_type(
            mir.insns[20].secondary_offset) ||
        mir.insns[21].src1 != mir.insns[20].dst ||
        mir.insns[21].label != mir.insns[140].label)
        return mir_machine_reject(
            "matrix-product-add-schedule", "outer-loop");

    if (!mir_machine_constant_equals(mir.insns[23].dst, 0) ||
        !mir_match_matrix_product_long_type(mir.insns[23].type) ||
        !mir_machine_unobservable_local_store(&mir.insns[24]) ||
        mir.insns[24].src1 != mir.insns[23].dst ||
        !mir_machine_constant_equals(mir.insns[26].dst, 0) ||
        !mir_match_matrix_product_count_type(mir.insns[26].type) ||
        !mir_machine_unobservable_local_store(&mir.insns[27]) ||
        mir.insns[27].src1 != mir.insns[26].dst ||
        !mir_machine_same_location(&mir.insns[1], &mir.insns[29]) ||
        !mir_machine_same_location(&mir.insns[3], &mir.insns[31]) ||
        !mir_machine_same_location(&mir.insns[27], &mir.insns[37]) ||
        mir.insns[39].immediate != 0 ||
        mir.insns[39].src1 != mir.insns[37].dst ||
        !mir_match_matrix_product_word_type(mir.insns[39].type) ||
        mir.insns[40].immediate != 0 ||
        mir.insns[40].src1 != mir.insns[5].dst ||
        !mir_match_matrix_product_word_type(mir.insns[40].type) ||
        mir.insns[41].immediate != '<' ||
        mir.insns[41].src1 != mir.insns[39].dst ||
        mir.insns[41].src2 != mir.insns[40].dst ||
        !mir_match_matrix_product_word_type(
            mir.insns[41].secondary_offset) ||
        mir.insns[42].src1 != mir.insns[41].dst ||
        mir.insns[42].label != mir.insns[65].label)
        return mir_machine_reject(
            "matrix-product-add-schedule", "inner-loop");

    if (!mir_machine_same_location(&mir.insns[24], &mir.insns[43]) ||
        !mir_machine_same_location(&mir.insns[1], &mir.insns[44]) ||
        !mir_machine_constant_equals(mir.insns[45].dst, 2) ||
        mir.insns[46].immediate != '+' ||
        mir.insns[46].src1 != mir.insns[44].dst ||
        mir.insns[46].src2 != mir.insns[45].dst ||
        !mir_match_matrix_product_pointer_type(mir.insns[46].type) ||
        !mir_machine_same_location(&mir.insns[1], &mir.insns[47]) ||
        mir.insns[47].src1 != mir.insns[46].dst ||
        mir.insns[48].src1 != mir.insns[44].dst ||
        mir.insns[48].memory_size != 2 ||
        (mir.insns[48].memory_flags & (1 | 8)) != 0 ||
        !mir_match_matrix_product_word_type(mir.insns[48].type) ||
        mir.insns[49].immediate != 0 ||
        mir.insns[49].src1 != mir.insns[48].dst ||
        !mir_match_matrix_product_long_type(mir.insns[49].type) ||
        !mir_machine_same_location(&mir.insns[27], &mir.insns[51]) ||
        mir.insns[52].src1 != mir.insns[2].dst ||
        mir.insns[52].src2 != mir.insns[51].dst ||
        mir.insns[52].immediate != 2 ||
        mir.insns[52].memory_size != 2 ||
        mir.insns[53].src1 != mir.insns[52].dst ||
        mir.insns[53].memory_size != 2 ||
        (mir.insns[53].memory_flags & (1 | 8)) != 0 ||
        !mir_match_matrix_product_word_type(mir.insns[53].type) ||
        mir.insns[54].immediate != 0 ||
        mir.insns[54].src1 != mir.insns[53].dst ||
        !mir_match_matrix_product_long_type(mir.insns[54].type) ||
        mir.insns[55].immediate != '*' ||
        mir.insns[55].src1 != mir.insns[49].dst ||
        mir.insns[55].src2 != mir.insns[54].dst ||
        !mir_match_matrix_product_long_type(mir.insns[55].type) ||
        mir.insns[56].immediate != '+' ||
        mir.insns[56].src1 != mir.insns[43].dst ||
        mir.insns[56].src2 != mir.insns[55].dst ||
        !mir_match_matrix_product_long_type(mir.insns[56].type) ||
        !mir_machine_same_location(&mir.insns[24], &mir.insns[58]) ||
        mir.insns[58].src1 != mir.insns[56].dst)
        return mir_machine_reject(
            "matrix-product-add-schedule", "product");

    if (!mir_machine_same_location(&mir.insns[27], &mir.insns[60]) ||
        !mir_machine_constant_equals(mir.insns[61].dst, 1) ||
        mir.insns[62].immediate != '+' ||
        mir.insns[62].src1 != mir.insns[60].dst ||
        mir.insns[62].src2 != mir.insns[61].dst ||
        !mir_match_matrix_product_count_type(mir.insns[62].type) ||
        !mir_machine_same_location(&mir.insns[27], &mir.insns[63]) ||
        mir.insns[63].src1 != mir.insns[62].dst ||
        mir.insns[64].label != mir.insns[28].label)
        return mir_machine_reject(
            "matrix-product-add-schedule", "inner-increment");

    if (!mir_machine_same_location(&mir.insns[24], &mir.insns[66]) ||
        !mir_machine_constant_equals(mir.insns[70].dst, 8388352L) ||
        !mir_match_matrix_product_long_type(mir.insns[70].type) ||
        mir.insns[71].immediate != '>' ||
        mir.insns[71].src1 != mir.insns[66].dst ||
        mir.insns[71].src2 != mir.insns[70].dst ||
        !mir_match_matrix_product_long_type(
            mir.insns[71].secondary_offset) ||
        mir.insns[72].src1 != mir.insns[71].dst ||
        mir.insns[72].label != mir.insns[76].label ||
        !mir_machine_constant_equals(mir.insns[73].dst, 32767) ||
        mir.insns[75].label != mir.insns[115].label ||
        !mir_machine_same_location(&mir.insns[24], &mir.insns[77]) ||
        !mir_machine_constant_equals(mir.insns[82].dst, -8388608L) ||
        !mir_match_matrix_product_long_type(mir.insns[82].type) ||
        mir.insns[83].immediate != '<' ||
        mir.insns[83].src1 != mir.insns[77].dst ||
        mir.insns[83].src2 != mir.insns[82].dst ||
        !mir_match_matrix_product_long_type(
            mir.insns[83].secondary_offset) ||
        mir.insns[84].src1 != mir.insns[83].dst ||
        mir.insns[84].label != mir.insns[89].label ||
        !mir_machine_constant_equals(
            mir.insns[86].dst, 4294934528L) ||
        mir.insns[88].label != mir.insns[112].label)
        return mir_machine_reject(
            "matrix-product-add-schedule", "conversion-bounds");

    if (!mir_machine_same_location(&mir.insns[24], &mir.insns[90]) ||
        !mir_machine_constant_equals(mir.insns[92].dst, 0) ||
        mir.insns[93].immediate != '<' ||
        mir.insns[93].src1 != mir.insns[90].dst ||
        mir.insns[93].src2 != mir.insns[92].dst ||
        !mir_match_matrix_product_long_type(
            mir.insns[93].secondary_offset) ||
        mir.insns[94].src1 != mir.insns[93].dst ||
        mir.insns[94].label != mir.insns[103].label ||
        !mir_machine_same_location(&mir.insns[24], &mir.insns[95]) ||
        mir.insns[96].immediate != '-' ||
        mir.insns[96].src1 != mir.insns[95].dst ||
        !mir_match_matrix_product_long_type(mir.insns[96].type) ||
        !mir_machine_constant_equals(mir.insns[97].dst, 8) ||
        mir.insns[98].immediate != TOK_SHR ||
        mir.insns[98].src1 != mir.insns[96].dst ||
        mir.insns[98].src2 != mir.insns[97].dst ||
        !mir_match_matrix_product_long_type(mir.insns[98].type) ||
        mir.insns[99].immediate != '-' ||
        mir.insns[99].src1 != mir.insns[98].dst ||
        !mir_match_matrix_product_long_type(mir.insns[99].type) ||
        mir.insns[100].immediate != 0 ||
        mir.insns[100].src1 != mir.insns[99].dst ||
        !mir_match_matrix_product_word_type(mir.insns[100].type) ||
        mir.insns[102].label != mir.insns[109].label ||
        !mir_machine_same_location(&mir.insns[24], &mir.insns[104]) ||
        !mir_machine_constant_equals(mir.insns[105].dst, 8) ||
        mir.insns[106].immediate != TOK_SHR ||
        mir.insns[106].src1 != mir.insns[104].dst ||
        mir.insns[106].src2 != mir.insns[105].dst ||
        !mir_match_matrix_product_long_type(mir.insns[106].type) ||
        mir.insns[107].immediate != 0 ||
        mir.insns[107].src1 != mir.insns[106].dst ||
        !mir_match_matrix_product_word_type(mir.insns[107].type))
        return mir_machine_reject(
            "matrix-product-add-schedule", "conversion");

    if (mir.insns[110].src1 != mir.insns[100].dst ||
        mir.insns[110].src2 != mir.insns[107].dst ||
        mir.insns[110].phi_pred1 != mir.insns[101].label ||
        mir.insns[110].phi_pred2 != mir.insns[108].label ||
        mir.insns[113].src1 != mir.insns[86].dst ||
        mir.insns[113].src2 != mir.insns[110].dst ||
        mir.insns[113].phi_pred1 != mir.insns[87].label ||
        mir.insns[113].phi_pred2 != mir.insns[111].label ||
        mir.insns[116].src1 != mir.insns[73].dst ||
        mir.insns[116].src2 != mir.insns[113].dst ||
        mir.insns[116].phi_pred1 != mir.insns[74].label ||
        mir.insns[116].phi_pred2 != mir.insns[114].label ||
        !mir_machine_unobservable_local_store(&mir.insns[117]) ||
        mir.insns[117].src1 != mir.insns[116].dst)
        return mir_machine_reject(
            "matrix-product-add-schedule", "conversion-phis");

    if (!mir_machine_same_location(&mir.insns[3], &mir.insns[118]) ||
        !mir_machine_constant_equals(mir.insns[119].dst, 2) ||
        mir.insns[120].immediate != '+' ||
        mir.insns[120].src1 != mir.insns[118].dst ||
        mir.insns[120].src2 != mir.insns[119].dst ||
        !mir_match_matrix_product_pointer_type(mir.insns[120].type) ||
        !mir_machine_same_location(&mir.insns[3], &mir.insns[121]) ||
        mir.insns[121].src1 != mir.insns[120].dst ||
        !mir_machine_unobservable_local_store(&mir.insns[122]) ||
        mir.insns[122].src1 != mir.insns[118].dst ||
        !mir_machine_same_location(&mir.insns[122], &mir.insns[123]) ||
        !mir_machine_same_location(&mir.insns[122], &mir.insns[124]) ||
        mir.insns[125].src1 != mir.insns[124].dst ||
        mir.insns[125].memory_size != 2 ||
        (mir.insns[125].memory_flags & (1 | 8)) != 0 ||
        !mir_match_matrix_product_word_type(mir.insns[125].type) ||
        mir.insns[126].immediate != 0 ||
        mir.insns[126].src1 != mir.insns[125].dst ||
        !mir_match_matrix_product_long_type(mir.insns[126].type) ||
        !mir_machine_same_location(&mir.insns[117], &mir.insns[127]) ||
        mir.insns[128].immediate != 0 ||
        mir.insns[128].src1 != mir.insns[127].dst ||
        !mir_match_matrix_product_long_type(mir.insns[128].type) ||
        mir.insns[129].immediate != '+' ||
        mir.insns[129].src1 != mir.insns[126].dst ||
        mir.insns[129].src2 != mir.insns[128].dst ||
        !mir_match_matrix_product_long_type(mir.insns[129].type) ||
        !mir_match_matrix_product_call(
            &mir.insns[131], mir.insns[129].dst,
            &plan->clamp_function) ||
        mir.insns[132].src1 != mir.insns[123].dst ||
        mir.insns[132].src2 != mir.insns[131].dst ||
        mir.insns[132].memory_size != 2 ||
        (mir.insns[132].memory_flags & (1 | 8)) != 0)
        return mir_machine_reject(
            "matrix-product-add-schedule", "output");

    if (!mir_machine_constant_equals(mir.insns[136].dst, 1) ||
        mir.insns[137].immediate != '+' ||
        mir.insns[137].src1 != mir.insns[15].dst ||
        mir.insns[137].src2 != mir.insns[136].dst ||
        !mir_match_matrix_product_count_type(mir.insns[137].type) ||
        !mir_machine_same_location(&mir.insns[8], &mir.insns[138]) ||
        mir.insns[138].src1 != mir.insns[137].dst ||
        mir.insns[139].label != mir.insns[9].label)
        return mir_machine_reject(
            "matrix-product-add-schedule", "outer-increment");
    return 1;
}

static int mir_match_matrix_product_store_schedule(
    struct MirMatrixProductSchedule *plan)
{
    static const int expected_opcodes[130] = {
        MIR_LABEL, MIR_PARAM, MIR_PARAM, MIR_PARAM, MIR_PARAM,
        MIR_PARAM, MIR_NOP, MIR_CONST, MIR_STORE, MIR_LABEL,
        MIR_LOAD, MIR_NOP, MIR_LOAD, MIR_NOP, MIR_NOP, MIR_PHI,
        MIR_NOP, MIR_NOP, MIR_UNARY, MIR_UNARY, MIR_BINARY,
        MIR_BRANCH_FALSE, MIR_NOP, MIR_CONST, MIR_STORE, MIR_NOP,
        MIR_CONST, MIR_STORE, MIR_LABEL, MIR_LOAD, MIR_NOP, MIR_LOAD,
        MIR_NOP, MIR_NOP, MIR_NOP, MIR_NOP, MIR_NOP, MIR_LOAD,
        MIR_NOP, MIR_UNARY, MIR_UNARY, MIR_BINARY, MIR_BRANCH_FALSE,
        MIR_LOAD, MIR_LOAD, MIR_CONST, MIR_BINARY, MIR_STORE,
        MIR_LOAD_INDIRECT, MIR_UNARY, MIR_NOP, MIR_LOAD,
        MIR_INDEX_ADDRESS, MIR_LOAD_INDIRECT, MIR_UNARY, MIR_BINARY,
        MIR_BINARY, MIR_NOP, MIR_STORE, MIR_LABEL, MIR_LOAD, MIR_CONST,
        MIR_BINARY, MIR_STORE, MIR_JUMP, MIR_LABEL, MIR_LOAD, MIR_CONST,
        MIR_BINARY, MIR_STORE, MIR_LOAD, MIR_NOP, MIR_NOP, MIR_NOP,
        MIR_CONST, MIR_BINARY, MIR_BRANCH_FALSE, MIR_CONST, MIR_LABEL,
        MIR_JUMP, MIR_LABEL, MIR_LOAD, MIR_NOP, MIR_NOP, MIR_NOP,
        MIR_NOP, MIR_CONST, MIR_BINARY, MIR_BRANCH_FALSE, MIR_NOP,
        MIR_CONST, MIR_LABEL, MIR_JUMP, MIR_LABEL, MIR_LOAD, MIR_NOP,
        MIR_CONST, MIR_BINARY, MIR_BRANCH_FALSE, MIR_LOAD, MIR_UNARY,
        MIR_CONST, MIR_BINARY, MIR_UNARY, MIR_UNARY, MIR_LABEL,
        MIR_JUMP, MIR_LABEL, MIR_LOAD, MIR_CONST, MIR_BINARY, MIR_UNARY,
        MIR_LABEL, MIR_LABEL, MIR_PHI, MIR_LABEL, MIR_LABEL, MIR_PHI,
        MIR_LABEL, MIR_LABEL, MIR_PHI, MIR_STORE_INDIRECT, MIR_NOP,
        MIR_LABEL, MIR_NOP, MIR_CONST, MIR_BINARY, MIR_STORE, MIR_JUMP,
        MIR_LABEL
    };
    int instruction;

    memset(plan, 0, sizeof(*plan));
    if (mir.count != 130 ||
        mir_cfg_block_count() != 19 || mir.local_bytes != 38 ||
        mir.has_vla || mir.return_type != TYPE_VOID ||
        mir.aggregate_temp_bytes != 0)
        return 0;
    if (!mir_match_matrix_product_store_metadata())
        return mir_machine_reject(
            "matrix-product-store-schedule", "metadata");
    for (instruction = 0; instruction < mir.count; ++instruction)
        if (mir.insns[instruction].opcode !=
            expected_opcodes[instruction])
            return mir_machine_reject(
                "matrix-product-store-schedule", "opcodes");
    if (!mir_match_matrix_product_parameter(
            1, 2, 1, &plan->matrix_stack_offset) ||
        !mir_match_matrix_product_parameter(
            2, 4, 1, &plan->source_stack_offset) ||
        !mir_match_matrix_product_parameter(
            3, 6, 1, &plan->vector_stack_offset) ||
        !mir_match_matrix_product_parameter(
            4, 8, 0, &plan->rows_stack_offset) ||
        !mir_match_matrix_product_parameter(
            5, 10, 0, &plan->columns_stack_offset))
        return mir_machine_reject(
            "matrix-product-store-schedule", "parameters");
    if (!mir_machine_constant_equals(mir.insns[7].dst, 0) ||
        !mir_machine_unobservable_local_store(&mir.insns[8]) ||
        mir.insns[8].src1 != mir.insns[7].dst ||
        !mir_machine_same_location(&mir.insns[1], &mir.insns[10]) ||
        !mir_machine_same_location(&mir.insns[3], &mir.insns[12]) ||
        mir.insns[15].src1 != mir.insns[7].dst ||
        mir.insns[15].src2 != mir.insns[126].dst ||
        mir.insns[15].phi_pred1 != mir.insns[0].label ||
        mir.insns[15].phi_pred2 != mir.insns[123].label ||
        mir.insns[15].object != mir.insns[8].object ||
        !mir_match_matrix_product_count_type(mir.insns[15].type) ||
        mir.insns[18].src1 != mir.insns[15].dst ||
        mir.insns[18].immediate != 0 ||
        !mir_match_matrix_product_word_type(mir.insns[18].type) ||
        mir.insns[19].src1 != mir.insns[4].dst ||
        mir.insns[19].immediate != 0 ||
        !mir_match_matrix_product_word_type(mir.insns[19].type) ||
        mir.insns[20].src1 != mir.insns[18].dst ||
        mir.insns[20].src2 != mir.insns[19].dst ||
        mir.insns[20].immediate != '<' ||
        mir.insns[21].src1 != mir.insns[20].dst ||
        mir.insns[21].label != mir.insns[129].label)
        return mir_machine_reject(
            "matrix-product-store-schedule", "outer-loop");
    if (!mir_machine_constant_equals(mir.insns[23].dst, 0) ||
        !mir_match_matrix_product_long_type(mir.insns[23].type) ||
        !mir_machine_unobservable_local_store(&mir.insns[24]) ||
        mir.insns[24].src1 != mir.insns[23].dst ||
        !mir_machine_constant_equals(mir.insns[26].dst, 0) ||
        !mir_match_matrix_product_count_type(mir.insns[26].type) ||
        !mir_machine_unobservable_local_store(&mir.insns[27]) ||
        mir.insns[27].src1 != mir.insns[26].dst ||
        !mir_machine_same_location(&mir.insns[1], &mir.insns[29]) ||
        !mir_machine_same_location(&mir.insns[3], &mir.insns[31]) ||
        !mir_machine_same_location(&mir.insns[27], &mir.insns[37]) ||
        mir.insns[39].src1 != mir.insns[37].dst ||
        mir.insns[39].immediate != 0 ||
        !mir_match_matrix_product_word_type(mir.insns[39].type) ||
        mir.insns[40].src1 != mir.insns[5].dst ||
        mir.insns[40].immediate != 0 ||
        !mir_match_matrix_product_word_type(mir.insns[40].type) ||
        mir.insns[41].src1 != mir.insns[39].dst ||
        mir.insns[41].src2 != mir.insns[40].dst ||
        mir.insns[41].immediate != '<' ||
        mir.insns[42].src1 != mir.insns[41].dst ||
        mir.insns[42].label != mir.insns[65].label)
        return mir_machine_reject(
            "matrix-product-store-schedule", "inner-loop");
    if (!mir_machine_same_location(&mir.insns[24], &mir.insns[43]) ||
        !mir_machine_same_location(&mir.insns[1], &mir.insns[44]) ||
        !mir_machine_constant_equals(mir.insns[45].dst, 2) ||
        mir.insns[46].src1 != mir.insns[44].dst ||
        mir.insns[46].src2 != mir.insns[45].dst ||
        mir.insns[46].immediate != '+' ||
        !mir_match_matrix_product_pointer_type(mir.insns[46].type) ||
        !mir_machine_same_location(&mir.insns[1], &mir.insns[47]) ||
        mir.insns[47].src1 != mir.insns[46].dst ||
        mir.insns[48].src1 != mir.insns[44].dst ||
        mir.insns[48].memory_size != 2 ||
        !mir_match_matrix_product_word_type(mir.insns[48].type) ||
        mir.insns[49].src1 != mir.insns[48].dst ||
        mir.insns[49].immediate != 0 ||
        !mir_match_matrix_product_long_type(mir.insns[49].type) ||
        !mir_machine_same_location(&mir.insns[27], &mir.insns[51]) ||
        mir.insns[52].src1 != mir.insns[2].dst ||
        mir.insns[52].src2 != mir.insns[51].dst ||
        mir.insns[52].immediate != 2 ||
        mir.insns[52].memory_size != 2 ||
        mir.insns[53].src1 != mir.insns[52].dst ||
        mir.insns[53].memory_size != 2 ||
        !mir_match_matrix_product_word_type(mir.insns[53].type) ||
        mir.insns[54].src1 != mir.insns[53].dst ||
        mir.insns[54].immediate != 0 ||
        !mir_match_matrix_product_long_type(mir.insns[54].type) ||
        mir.insns[55].src1 != mir.insns[49].dst ||
        mir.insns[55].src2 != mir.insns[54].dst ||
        mir.insns[55].immediate != '*' ||
        !mir_match_matrix_product_long_type(mir.insns[55].type) ||
        mir.insns[56].src1 != mir.insns[43].dst ||
        mir.insns[56].src2 != mir.insns[55].dst ||
        mir.insns[56].immediate != '+' ||
        !mir_match_matrix_product_long_type(mir.insns[56].type) ||
        !mir_machine_same_location(&mir.insns[24], &mir.insns[58]) ||
        mir.insns[58].src1 != mir.insns[56].dst)
        return mir_machine_reject(
            "matrix-product-store-schedule", "product");
    if (!mir_machine_same_location(&mir.insns[27], &mir.insns[60]) ||
        !mir_machine_constant_equals(mir.insns[61].dst, 1) ||
        mir.insns[62].src1 != mir.insns[60].dst ||
        mir.insns[62].src2 != mir.insns[61].dst ||
        mir.insns[62].immediate != '+' ||
        !mir_match_matrix_product_count_type(mir.insns[62].type) ||
        !mir_machine_same_location(&mir.insns[27], &mir.insns[63]) ||
        mir.insns[63].src1 != mir.insns[62].dst ||
        mir.insns[64].label != mir.insns[28].label)
        return mir_machine_reject(
            "matrix-product-store-schedule", "inner-increment");
    if (!mir_machine_same_location(&mir.insns[3], &mir.insns[66]) ||
        !mir_machine_constant_equals(mir.insns[67].dst, 2) ||
        mir.insns[68].src1 != mir.insns[66].dst ||
        mir.insns[68].src2 != mir.insns[67].dst ||
        mir.insns[68].immediate != '+' ||
        !mir_match_matrix_product_pointer_type(mir.insns[68].type) ||
        !mir_machine_same_location(&mir.insns[3], &mir.insns[69]) ||
        mir.insns[69].src1 != mir.insns[68].dst ||
        !mir_machine_same_location(&mir.insns[24], &mir.insns[70]) ||
        !mir_machine_constant_equals(mir.insns[74].dst, 8388352L) ||
        mir.insns[75].src1 != mir.insns[70].dst ||
        mir.insns[75].src2 != mir.insns[74].dst ||
        mir.insns[75].immediate != '>' ||
        mir.insns[76].src1 != mir.insns[75].dst ||
        mir.insns[76].label != mir.insns[80].label ||
        !mir_machine_constant_equals(mir.insns[77].dst, 32767) ||
        mir.insns[79].label != mir.insns[119].label ||
        !mir_machine_same_location(&mir.insns[24], &mir.insns[81]) ||
        !mir_machine_constant_equals(mir.insns[86].dst, -8388608L) ||
        mir.insns[87].src1 != mir.insns[81].dst ||
        mir.insns[87].src2 != mir.insns[86].dst ||
        mir.insns[87].immediate != '<' ||
        mir.insns[88].src1 != mir.insns[87].dst ||
        mir.insns[88].label != mir.insns[93].label ||
        !mir_machine_constant_equals(
            mir.insns[90].dst, 4294934528L) ||
        mir.insns[92].label != mir.insns[116].label)
        return mir_machine_reject(
            "matrix-product-store-schedule", "conversion-bounds");
    if (!mir_machine_same_location(&mir.insns[24], &mir.insns[94]) ||
        !mir_machine_constant_equals(mir.insns[96].dst, 0) ||
        mir.insns[97].src1 != mir.insns[94].dst ||
        mir.insns[97].src2 != mir.insns[96].dst ||
        mir.insns[97].immediate != '<' ||
        mir.insns[98].src1 != mir.insns[97].dst ||
        mir.insns[98].label != mir.insns[107].label ||
        !mir_machine_same_location(&mir.insns[24], &mir.insns[99]) ||
        mir.insns[100].src1 != mir.insns[99].dst ||
        mir.insns[100].immediate != '-' ||
        !mir_machine_constant_equals(mir.insns[101].dst, 8) ||
        mir.insns[102].src1 != mir.insns[100].dst ||
        mir.insns[102].src2 != mir.insns[101].dst ||
        mir.insns[102].immediate != TOK_SHR ||
        mir.insns[103].src1 != mir.insns[102].dst ||
        mir.insns[103].immediate != '-' ||
        mir.insns[104].src1 != mir.insns[103].dst ||
        mir.insns[104].immediate != 0 ||
        mir.insns[106].label != mir.insns[113].label ||
        !mir_machine_same_location(&mir.insns[24], &mir.insns[108]) ||
        !mir_machine_constant_equals(mir.insns[109].dst, 8) ||
        mir.insns[110].src1 != mir.insns[108].dst ||
        mir.insns[110].src2 != mir.insns[109].dst ||
        mir.insns[110].immediate != TOK_SHR ||
        mir.insns[111].src1 != mir.insns[110].dst ||
        mir.insns[111].immediate != 0)
        return mir_machine_reject(
            "matrix-product-store-schedule", "conversion");
    if (mir.insns[114].src1 != mir.insns[104].dst ||
        mir.insns[114].src2 != mir.insns[111].dst ||
        mir.insns[114].phi_pred1 != mir.insns[105].label ||
        mir.insns[114].phi_pred2 != mir.insns[112].label ||
        mir.insns[117].src1 != mir.insns[90].dst ||
        mir.insns[117].src2 != mir.insns[114].dst ||
        mir.insns[117].phi_pred1 != mir.insns[91].label ||
        mir.insns[117].phi_pred2 != mir.insns[115].label ||
        mir.insns[120].src1 != mir.insns[77].dst ||
        mir.insns[120].src2 != mir.insns[117].dst ||
        mir.insns[120].phi_pred1 != mir.insns[78].label ||
        mir.insns[120].phi_pred2 != mir.insns[118].label ||
        mir.insns[121].src1 != mir.insns[66].dst ||
        mir.insns[121].src2 != mir.insns[120].dst ||
        mir.insns[121].memory_size != 2)
        return mir_machine_reject(
            "matrix-product-store-schedule", "output");
    if (!mir_machine_constant_equals(mir.insns[125].dst, 1) ||
        mir.insns[126].src1 != mir.insns[15].dst ||
        mir.insns[126].src2 != mir.insns[125].dst ||
        mir.insns[126].immediate != '+' ||
        !mir_match_matrix_product_count_type(mir.insns[126].type) ||
        !mir_machine_same_location(&mir.insns[8], &mir.insns[127]) ||
        mir.insns[127].src1 != mir.insns[126].dst ||
        mir.insns[128].label != mir.insns[9].label)
        return mir_machine_reject(
            "matrix-product-store-schedule", "outer-increment");
    plan->kind = MIR_MATRIX_PRODUCT_STORE;
    return 1;
}

static int mir_match_matrix_product_schedule(
    struct MirMatrixProductSchedule *plan)
{
    return mir_match_matrix_product_schedule_kind(
               plan, MIR_MATRIX_PRODUCT_TRANSPOSED) ||
           mir_match_matrix_product_schedule_kind(
               plan, MIR_MATRIX_PRODUCT_OUTER) ||
           mir_match_matrix_product_add_schedule(plan) ||
           mir_match_matrix_product_store_schedule(plan);
}

static int mir_match_vector_maximum_schedule(
    struct MirVectorMaximumSchedule *plan)
{
    static const unsigned char expected_opcodes[63] = {
        MIR_LABEL, MIR_PARAM, MIR_PARAM, MIR_PARAM, MIR_LOAD, MIR_LOAD_INDIRECT, MIR_NOP, MIR_STORE,
        MIR_NOP, MIR_CONST, MIR_STORE, MIR_NOP, MIR_CONST, MIR_STORE, MIR_LOAD, MIR_CONST,
        MIR_BINARY, MIR_STORE, MIR_LABEL, MIR_LOAD, MIR_NOP, MIR_LOAD, MIR_NOP, MIR_NOP,
        MIR_PHI, MIR_NOP, MIR_NOP, MIR_UNARY, MIR_UNARY, MIR_BINARY, MIR_BRANCH_FALSE, MIR_LOAD,
        MIR_LOAD_INDIRECT, MIR_LOAD, MIR_BINARY, MIR_BRANCH_FALSE, MIR_LOAD, MIR_LOAD_INDIRECT, MIR_NOP, MIR_STORE,
        MIR_NOP, MIR_NOP, MIR_STORE, MIR_NOP, MIR_LABEL, MIR_NOP, MIR_LABEL, MIR_NOP,
        MIR_CONST, MIR_BINARY, MIR_STORE, MIR_LOAD, MIR_CONST, MIR_BINARY, MIR_STORE, MIR_JUMP,
        MIR_LABEL, MIR_LOAD, MIR_LOAD, MIR_UNARY, MIR_STORE_INDIRECT, MIR_LOAD, MIR_RETURN
    };
    static const int edges[][2] = {
        {30, 56}, {35, 44}, {55, 18}
    };
    const struct MirInsn *vector = &mir.insns[1];
    const struct MirInsn *length = &mir.insns[2];
    const struct MirInsn *index = &mir.insns[3];
    int edge;
    int instruction;

    memset(plan, 0, sizeof(*plan));
    if (mir.count != 63 || mir_cfg_block_count() != 5 ||
        mir.local_bytes != 4 || mir.aggregate_temp_bytes != 0 ||
        mir.has_vla || !mir_has_cfg_backedge() ||
        !mir_match_matrix_product_word_type(mir.return_type))
        return 0;
    for (instruction = 0; instruction < mir.count; ++instruction) {
        const struct MirInsn *insn = &mir.insns[instruction];

        if (insn->opcode != expected_opcodes[instruction])
            return mir_machine_reject(
                "vector-maximum-schedule", "opcodes");
        if ((insn->opcode == MIR_LOAD_INDIRECT ||
             insn->opcode == MIR_STORE_INDIRECT) &&
            ((insn->memory_flags & (1 | 8)) != 0 ||
             insn->memory_size != 2))
            return mir_machine_reject(
                "vector-maximum-schedule", "volatile-memory");
    }
    for (edge = 0;
         edge < (int)(sizeof(edges) / sizeof(edges[0])); ++edge)
        if (mir.insns[edges[edge][0]].label !=
            mir.insns[edges[edge][1]].label)
            return mir_machine_reject(
                "vector-maximum-schedule", "control-flow");
    if (!mir_match_matrix_product_pointer_type(vector->type) ||
        !mir_match_matrix_product_count_type(length->type) ||
        !mir_match_matrix_product_pointer_type(index->type) ||
        mir_machine_pointee_is_volatile(vector) ||
        mir_machine_pointee_is_volatile(index) ||
        !mir_machine_parameter_value_offset(
            vector->dst, &plan->vector_stack_offset) ||
        !mir_machine_parameter_value_offset(
            length->dst, &plan->length_stack_offset) ||
        !mir_machine_parameter_value_offset(
            index->dst, &plan->index_stack_offset) ||
        !mir_machine_same_location(vector, &mir.insns[4]) ||
        !mir_machine_same_location(vector, &mir.insns[14]) ||
        !mir_machine_same_location(index, &mir.insns[21]) ||
        !mir_machine_same_location(index, &mir.insns[57]) ||
        !mir_machine_constant_equals(mir.insns[9].dst, 0) ||
        !mir_machine_constant_equals(mir.insns[12].dst, 1) ||
        !mir_machine_constant_equals(mir.insns[15].dst, 2) ||
        mir.insns[34].immediate != '>' ||
        !mir_machine_constant_equals(mir.insns[48].dst, 1) ||
        !mir_machine_constant_equals(mir.insns[52].dst, 2) ||
        mir.insns[60].src1 != mir.insns[57].dst ||
        mir.insns[60].src2 != mir.insns[59].dst ||
        mir.insns[62].src1 != mir.insns[61].dst)
        return mir_machine_reject(
            "vector-maximum-schedule", "semantics");
    return 1;
}

static void mir_emit_vector_maximum_schedule(
    MirStream *out, const struct MirVectorMaximumSchedule *plan)
{
    int loop = new_label();
    int greater = new_label();
    int not_greater = new_label();
    int advance = new_label();
    int done = new_label();

    mir_stream_puts(MIR_EXACT_KERNEL_MARKER "\n"
          "\tpush ix\n\tld ix,0\n\tadd ix,sp\n"
          "\tld hl,-3\n\tadd hl,sp\n\tld sp,hl\n",
          out);
    if (opt_stack_check)
        mir_emit_runtime_call(out, "__stchk");
    mir_stream_printf(out,
            "\tld l,(ix%+d)\n\tld h,(ix%+d)\n"
            "\tld e,(hl)\n\tinc hl\n\tld d,(hl)\n\tinc hl\n"
            "\txor a\n\tld (ix-3),a\n"
            "\tld a,(ix%+d)\n\tcp 2\n\tjp c,L%d\n"
            "\tdec a\n\tld (ix-1),a\n"
            "\tld a,1\n\tld (ix-2),a\n"
            "L%d:\n\tld c,(hl)\n\tinc hl\n\tld b,(hl)\n\tinc hl\n"
            "\tld a,b\n\txor 128\n\tld b,a\n"
            "\tld a,d\n\txor 128\n\tld d,a\n"
            "\tld a,d\n\tcp b\n\tjp c,L%d\n\tjp nz,L%d\n"
            "\tld a,e\n\tcp c\n\tjp c,L%d\n"
            "L%d:\n\tld a,b\n\txor 128\n\tld b,a\n"
            "\tld a,d\n\txor 128\n\tld d,a\n"
            "\tjp L%d\n"
            "L%d:\n\tld a,b\n\txor 128\n\tld b,a\n"
            "\tld a,d\n\txor 128\n\tld d,a\n"
            "\tld d,b\n\tld e,c\n\tld a,(ix-2)\n\tld (ix-3),a\n"
            "L%d:\n\tld a,(ix-2)\n\tinc a\n\tld (ix-2),a\n"
            "\tld a,(ix-1)\n\tdec a\n\tld (ix-1),a\n"
            "\tjp nz,L%d\n"
            "L%d:\n\tld l,(ix%+d)\n\tld h,(ix%+d)\n"
            "\tld a,(ix-3)\n\tld (hl),a\n\tinc hl\n\txor a\n\tld (hl),a\n"
            "\tex de,hl\n\tld sp,ix\n\tpop ix\n\tret\n",
            plan->vector_stack_offset + 2,
            plan->vector_stack_offset + 3,
            plan->length_stack_offset + 2, done,
            loop, greater, not_greater, greater,
            not_greater, advance, greater, advance,
            loop, done,
            plan->index_stack_offset + 2,
            plan->index_stack_offset + 3);
}

static int mir_match_softmax_call(
    const struct MirInsn *call, int argument_count,
    struct Sym **function_out)
{
    struct Sym *function;

    if (call == NULL || call->opcode != MIR_CALL ||
        !mir_match_matrix_product_word_type(call->type) ||
        (call->memory_flags &
         (MIR_CALL_FLAG_VARIADIC |
          MIR_CALL_FLAG_FORMAT_RUNTIME)) != 0)
        return 0;
    function = find_global(call->name);
    if (function == NULL || !function->is_defined ||
        function->storage != SC_FUNC || function->is_funcptr ||
        function->is_noreturn || function->is_fastcall ||
        !function->has_proto || call->type != function->type ||
        !mir_match_matrix_product_word_type(function->type) ||
        function->proto_variadic ||
        function->proto_nargs != argument_count ||
        (call->base_name[0] != 0 &&
         strcmp(call->base_name,
                asm_name_for(sym_asm_name(function)))))
        return 0;
    *function_out = function;
    return 1;
}

static int mir_match_softmax_local_store(
    const struct MirInsn *store, enum MirSoftmaxLocalKind kind)
{
    int memory_type;
    int memory_storage;
    int memory_offset;

    if (!mir_machine_unobservable_local_store(store) ||
        !mir_scalar_memory_location(
            store, &memory_type, &memory_storage, &memory_offset) ||
        memory_storage != SC_LOCAL ||
        store->memory_size != type_size(memory_type))
        return 0;
    if (kind == MIR_SOFTMAX_LOCAL_WORD)
        return mir_match_matrix_product_word_type(memory_type);
    if (kind == MIR_SOFTMAX_LOCAL_COUNT)
        return mir_match_matrix_product_count_type(memory_type);
    if (kind == MIR_SOFTMAX_LOCAL_LONG)
        return mir_match_matrix_product_long_type(memory_type);
    return mir_match_matrix_product_pointer_type(memory_type);
}

static int mir_match_softmax_value_type(
    int type, enum MirSoftmaxLocalKind kind)
{
    if (kind == MIR_SOFTMAX_LOCAL_WORD)
        return mir_match_matrix_product_word_type(type);
    if (kind == MIR_SOFTMAX_LOCAL_COUNT)
        return mir_match_matrix_product_count_type(type);
    if (kind == MIR_SOFTMAX_LOCAL_LONG)
        return mir_match_matrix_product_long_type(type);
    return mir_match_matrix_product_pointer_type(type);
}

static int mir_match_softmax_unary(
    const struct MirInsn *insn, int source,
    enum MirSoftmaxLocalKind result_kind)
{
    return insn->opcode == MIR_UNARY &&
           insn->immediate == 0 &&
           insn->src1 == source &&
           mir_match_softmax_value_type(insn->type, result_kind);
}

static int mir_match_softmax_binary(
    const struct MirInsn *insn, long operation, int left, int right,
    enum MirSoftmaxLocalKind result_kind,
    enum MirSoftmaxLocalKind operand_kind)
{
    return insn->opcode == MIR_BINARY &&
           insn->immediate == operation &&
           insn->src1 == left &&
           insn->src2 == right &&
           mir_match_softmax_value_type(insn->type, result_kind) &&
           mir_match_softmax_value_type(
               insn->secondary_offset, operand_kind);
}

static int mir_match_softmax_index_address(
    const struct MirInsn *insn, int base, int index)
{
    return insn->opcode == MIR_INDEX_ADDRESS &&
           insn->src1 == base &&
           insn->src2 == index &&
           insn->immediate == 2 &&
           insn->memory_size == 2 &&
           mir_match_matrix_product_pointer_type(insn->type);
}

static int mir_match_softmax_word_load(
    const struct MirInsn *insn, int address)
{
    return insn->opcode == MIR_LOAD_INDIRECT &&
           insn->src1 == address &&
           insn->memory_size == 2 &&
           (insn->memory_flags & (1 | 8)) == 0 &&
           mir_match_matrix_product_word_type(insn->type);
}

static int mir_match_softmax_branch(
    const struct MirInsn *insn, int condition, int target_instruction)
{
    return insn->opcode == MIR_BRANCH_FALSE &&
           insn->src1 == condition &&
           insn->label == mir.insns[target_instruction].label;
}

static int mir_match_softmax_argument(
    const struct MirInsn *call, const struct MirInsn *argument,
    int ordinal, int value, int type)
{
    return argument->opcode == MIR_ARG &&
           argument->src1 == value &&
           argument->type == type &&
           argument->immediate == ordinal &&
           argument->secondary_offset == call->secondary_offset;
}

static int mir_match_fixed_softmax_unique_definition(
    int value, const struct MirInsn *expected)
{
    int definitions = 0;
    int instruction;

    if (value < 0 || value >= mir.next_value ||
        mir_definition(value) != expected)
        return 0;
    for (instruction = 0; instruction < mir.count; ++instruction)
        if (mir.insns[instruction].dst == value)
            ++definitions;
    return definitions == 1;
}

static int mir_match_fixed_softmax_call(
    const struct MirInsn *call, const struct MirInsn *argument,
    const struct MirInsn *value_definition,
    struct Sym **function_out)
{
    const struct MirInsn *source;
    struct Sym *function;
    int call_index;
    int argument_index;
    int value;

    value = value_definition->dst;
    if (!mir_match_softmax_call(call, 1, &function) ||
        call->src1 != -1 || call->src2 != -1 ||
        call->immediate != 0 || call->memory_size != 0 ||
        call->secondary_offset <= 0 ||
        (call->memory_flags &
         ~MIR_CALL_FLAG_INLINE_SUBSTITUTABLE) != 0 ||
        call->pointee_volatile_mask != 0 ||
        call->has_pointer_qualifiers ||
        call->bit_width != 0 || call->bit_shift != 0 ||
        call->bit_mask != 0 || call->divmod_cast_types != 0 ||
        !mir_match_fixed_softmax_unique_definition(
            call->dst, call))
        return 0;
    call_index = (int)(call - mir.insns);
    argument_index = (int)(argument - mir.insns);
    source = mir_definition(argument->src1);
    if (argument_index < 0 || argument_index >= call_index ||
        source != value_definition || source >= argument ||
        !mir_match_fixed_softmax_unique_definition(
            value, value_definition) ||
        argument->dst >= 0 || argument->src2 >= 0 ||
        argument->memory_size != 0 ||
        argument->memory_flags != 0 ||
        argument->pointee_volatile_mask != 0 ||
        argument->has_pointer_qualifiers ||
        argument->bit_width != 0 || argument->bit_shift != 0 ||
        argument->bit_mask != 0 ||
        argument->divmod_cast_types != 0 ||
        !mir_match_softmax_argument(
            call, argument, 0, value,
            function->proto_types[0]))
        return 0;
    *function_out = function;
    return 1;
}

static int mir_match_fixed_softmax_schedule(
    struct MirFixedSoftmaxSchedule *plan)
{
    static const unsigned char expected_opcodes[154] = {
        MIR_LABEL, MIR_PARAM, MIR_LOAD, MIR_CONST, MIR_INDEX_ADDRESS, MIR_LOAD_INDIRECT, MIR_NOP, MIR_STORE,
        MIR_NOP, MIR_CONST, MIR_STORE, MIR_LABEL, MIR_LOAD, MIR_NOP, MIR_PHI, MIR_NOP,
        MIR_CONST, MIR_UNARY, MIR_BINARY, MIR_BRANCH_FALSE, MIR_LOAD, MIR_NOP, MIR_INDEX_ADDRESS, MIR_LOAD_INDIRECT,
        MIR_LOAD, MIR_BINARY, MIR_BRANCH_FALSE, MIR_LOAD, MIR_NOP, MIR_INDEX_ADDRESS, MIR_LOAD_INDIRECT, MIR_NOP,
        MIR_STORE, MIR_LABEL, MIR_LABEL, MIR_NOP, MIR_CONST, MIR_BINARY, MIR_STORE, MIR_JUMP,
        MIR_LABEL, MIR_CONST, MIR_NOP, MIR_STORE, MIR_NOP, MIR_CONST, MIR_STORE, MIR_LOAD,
        MIR_NOP, MIR_STORE, MIR_LABEL, MIR_LOAD, MIR_NOP, MIR_PHI, MIR_PHI, MIR_NOP,
        MIR_CONST, MIR_UNARY, MIR_BINARY, MIR_BRANCH_FALSE, MIR_LOAD, MIR_LOAD, MIR_LOAD_INDIRECT, MIR_BINARY,
        MIR_NOP, MIR_STORE, MIR_NOP, MIR_CONST, MIR_BINARY, MIR_BRANCH_FALSE, MIR_CONST, MIR_NOP,
        MIR_STORE, MIR_LABEL, MIR_LOAD, MIR_CONST, MIR_BINARY, MIR_NOP, MIR_STORE, MIR_NOP,
        MIR_CONST, MIR_BINARY, MIR_BRANCH_FALSE, MIR_CONST, MIR_NOP, MIR_STORE, MIR_LABEL, MIR_LOAD,
        MIR_ADDRESS, MIR_LOAD, MIR_INDEX_ADDRESS, MIR_LOAD_INDIRECT, MIR_STORE_INDIRECT, MIR_NOP, MIR_LOAD, MIR_LOAD_INDIRECT,
        MIR_BINARY, MIR_NOP, MIR_STORE, MIR_NOP, MIR_LABEL, MIR_NOP, MIR_CONST, MIR_BINARY,
        MIR_STORE, MIR_LOAD, MIR_CONST, MIR_BINARY, MIR_STORE, MIR_JUMP, MIR_LABEL, MIR_NOP,
        MIR_CONST, MIR_STORE, MIR_LOAD, MIR_NOP, MIR_STORE, MIR_LABEL, MIR_LOAD, MIR_NOP,
        MIR_PHI, MIR_NOP, MIR_NOP, MIR_NOP, MIR_NOP, MIR_CONST, MIR_UNARY, MIR_BINARY,
        MIR_BRANCH_FALSE, MIR_LOAD, MIR_LOAD, MIR_LOAD_INDIRECT, MIR_STORE, MIR_LOAD, MIR_UNARY, MIR_CONST,
        MIR_BINARY, MIR_NOP, MIR_UNARY, MIR_BINARY, MIR_ARG, MIR_CALL, MIR_STORE_INDIRECT, MIR_LABEL,
        MIR_NOP, MIR_CONST, MIR_BINARY, MIR_STORE, MIR_LOAD, MIR_CONST, MIR_BINARY, MIR_STORE,
        MIR_JUMP, MIR_LABEL
    };
    static const int edges[][2] = {
        {19, 40}, {26, 33}, {39, 11}, {59, 110},
        {69, 73}, {82, 86}, {109, 50}, {128, 153},
        {152, 117}
    };
    const struct MirInsn *vector = &mir.insns[1];
    long table_offset;
    int edge;
    int instruction;

    memset(plan, 0, sizeof(*plan));
    if (mir.count != 154 || mir_cfg_block_count() != 13 ||
        mir.local_bytes != 43 || mir.aggregate_temp_bytes != 0 ||
        mir.has_vla || !mir_has_cfg_backedge() ||
        (mir.return_type & 15) != TYPE_VOID)
        return 0;
    for (instruction = 0; instruction < mir.count; ++instruction) {
        const struct MirInsn *insn = &mir.insns[instruction];

        if (insn->opcode != expected_opcodes[instruction])
            return mir_machine_reject(
                "fixed-softmax-schedule", "opcodes");
        if ((insn->opcode == MIR_LOAD_INDIRECT ||
             insn->opcode == MIR_STORE_INDIRECT) &&
            ((insn->memory_flags & (1 | 8)) != 0 ||
             insn->memory_size != 2))
            return mir_machine_reject(
                "fixed-softmax-schedule", "volatile-memory");
    }
    for (edge = 0;
         edge < (int)(sizeof(edges) / sizeof(edges[0])); ++edge)
        if (mir.insns[edges[edge][0]].label !=
            mir.insns[edges[edge][1]].label)
            return mir_machine_reject(
                "fixed-softmax-schedule", "control-flow");
    if (!mir_match_matrix_product_pointer_type(vector->type) ||
        mir_machine_pointee_is_volatile(vector) ||
        !mir_machine_parameter_value_offset(
            vector->dst, &plan->vector_stack_offset) ||
        !mir_match_matrix_product_pointer_type(mir.insns[2].type) ||
        !mir_machine_same_location(vector, &mir.insns[2]) ||
        !mir_machine_constant_equals(mir.insns[3].dst, 0) ||
        !mir_match_matrix_product_word_type(mir.insns[3].type) ||
        !mir_match_softmax_index_address(
            &mir.insns[4], mir.insns[2].dst, mir.insns[3].dst) ||
        !mir_match_softmax_word_load(
            &mir.insns[5], mir.insns[4].dst) ||
        !mir_match_softmax_local_store(
            &mir.insns[7], MIR_SOFTMAX_LOCAL_WORD) ||
        mir.insns[7].src1 != mir.insns[5].dst ||
        !mir_machine_constant_equals(mir.insns[9].dst, 1) ||
        !mir_match_matrix_product_count_type(mir.insns[9].type) ||
        !mir_match_softmax_local_store(
            &mir.insns[10], MIR_SOFTMAX_LOCAL_COUNT) ||
        mir.insns[10].src1 != mir.insns[9].dst ||
        !mir_match_matrix_product_pointer_type(mir.insns[12].type) ||
        !mir_machine_same_location(vector, &mir.insns[12]))
        return mir_machine_reject(
            "fixed-softmax-schedule", "maximum-entry");

    if (mir.insns[14].src1 != mir.insns[9].dst ||
        mir.insns[14].src2 != mir.insns[37].dst ||
        mir.insns[14].phi_pred1 != mir.insns[0].label ||
        mir.insns[14].phi_pred2 != mir.insns[34].label ||
        mir.insns[14].object != mir.insns[10].object ||
        !mir_match_matrix_product_count_type(mir.insns[14].type) ||
        !mir_machine_constant_equals(mir.insns[16].dst, 8) ||
        !mir_match_matrix_product_word_type(mir.insns[16].type) ||
        !mir_match_softmax_unary(
            &mir.insns[17], mir.insns[14].dst,
            MIR_SOFTMAX_LOCAL_WORD) ||
        !mir_match_softmax_binary(
            &mir.insns[18], '<', mir.insns[17].dst,
            mir.insns[16].dst, MIR_SOFTMAX_LOCAL_WORD,
            MIR_SOFTMAX_LOCAL_WORD) ||
        !mir_match_softmax_branch(
            &mir.insns[19], mir.insns[18].dst, 40) ||
        !mir_match_matrix_product_pointer_type(mir.insns[20].type) ||
        !mir_machine_same_location(vector, &mir.insns[20]) ||
        !mir_match_softmax_index_address(
            &mir.insns[22], mir.insns[20].dst, mir.insns[14].dst) ||
        !mir_match_softmax_word_load(
            &mir.insns[23], mir.insns[22].dst) ||
        !mir_match_matrix_product_word_type(mir.insns[24].type) ||
        !mir_machine_same_location(&mir.insns[7], &mir.insns[24]) ||
        !mir_match_softmax_binary(
            &mir.insns[25], '>', mir.insns[23].dst,
            mir.insns[24].dst, MIR_SOFTMAX_LOCAL_WORD,
            MIR_SOFTMAX_LOCAL_WORD) ||
        !mir_match_softmax_branch(
            &mir.insns[26], mir.insns[25].dst, 33) ||
        !mir_match_matrix_product_pointer_type(mir.insns[27].type) ||
        !mir_machine_same_location(vector, &mir.insns[27]) ||
        !mir_match_softmax_index_address(
            &mir.insns[29], mir.insns[27].dst, mir.insns[14].dst) ||
        !mir_match_softmax_word_load(
            &mir.insns[30], mir.insns[29].dst) ||
        !mir_match_softmax_local_store(
            &mir.insns[32], MIR_SOFTMAX_LOCAL_WORD) ||
        !mir_machine_same_location(&mir.insns[7], &mir.insns[32]) ||
        mir.insns[32].src1 != mir.insns[30].dst ||
        !mir_machine_constant_equals(mir.insns[36].dst, 1) ||
        !mir_match_matrix_product_count_type(mir.insns[36].type) ||
        !mir_match_softmax_binary(
            &mir.insns[37], '+', mir.insns[14].dst,
            mir.insns[36].dst, MIR_SOFTMAX_LOCAL_COUNT,
            MIR_SOFTMAX_LOCAL_COUNT) ||
        !mir_match_softmax_local_store(
            &mir.insns[38], MIR_SOFTMAX_LOCAL_COUNT) ||
        !mir_machine_same_location(&mir.insns[10], &mir.insns[38]) ||
        mir.insns[38].src1 != mir.insns[37].dst)
        return mir_machine_reject(
            "fixed-softmax-schedule", "maximum-loop");

    if (!mir_machine_constant_equals(mir.insns[41].dst, 0) ||
        !mir_match_matrix_product_word_type(mir.insns[41].type) ||
        !mir_match_softmax_local_store(
            &mir.insns[43], MIR_SOFTMAX_LOCAL_WORD) ||
        mir.insns[43].src1 != mir.insns[41].dst ||
        !mir_machine_constant_equals(mir.insns[45].dst, 0) ||
        !mir_match_matrix_product_count_type(mir.insns[45].type) ||
        !mir_match_softmax_local_store(
            &mir.insns[46], MIR_SOFTMAX_LOCAL_COUNT) ||
        !mir_machine_same_location(&mir.insns[10], &mir.insns[46]) ||
        mir.insns[46].src1 != mir.insns[45].dst ||
        !mir_match_matrix_product_pointer_type(mir.insns[47].type) ||
        !mir_machine_same_location(vector, &mir.insns[47]) ||
        !mir_match_softmax_local_store(
            &mir.insns[49], MIR_SOFTMAX_LOCAL_POINTER) ||
        mir.insns[49].src1 != mir.insns[47].dst ||
        !mir_match_matrix_product_pointer_type(mir.insns[51].type) ||
        !mir_machine_same_location(vector, &mir.insns[51]))
        return mir_machine_reject(
            "fixed-softmax-schedule", "exponential-entry");

    if (mir.insns[53].src1 != mir.insns[45].dst ||
        mir.insns[53].src2 != mir.insns[103].dst ||
        mir.insns[53].phi_pred1 != mir.insns[40].label ||
        mir.insns[53].phi_pred2 != mir.insns[100].label ||
        mir.insns[53].object != mir.insns[46].object ||
        !mir_match_matrix_product_count_type(mir.insns[53].type) ||
        mir.insns[54].src1 != mir.insns[41].dst ||
        mir.insns[54].src2 != mir.insns[96].dst ||
        mir.insns[54].phi_pred1 != mir.insns[40].label ||
        mir.insns[54].phi_pred2 != mir.insns[100].label ||
        mir.insns[54].object != mir.insns[43].object ||
        !mir_match_matrix_product_word_type(mir.insns[54].type) ||
        !mir_machine_constant_equals(mir.insns[56].dst, 8) ||
        !mir_match_matrix_product_word_type(mir.insns[56].type) ||
        !mir_match_softmax_unary(
            &mir.insns[57], mir.insns[53].dst,
            MIR_SOFTMAX_LOCAL_WORD) ||
        !mir_match_softmax_binary(
            &mir.insns[58], '<', mir.insns[57].dst,
            mir.insns[56].dst, MIR_SOFTMAX_LOCAL_WORD,
            MIR_SOFTMAX_LOCAL_WORD) ||
        !mir_match_softmax_branch(
            &mir.insns[59], mir.insns[58].dst, 110) ||
        !mir_match_matrix_product_word_type(mir.insns[60].type) ||
        !mir_machine_same_location(&mir.insns[7], &mir.insns[60]) ||
        !mir_match_matrix_product_pointer_type(mir.insns[61].type) ||
        !mir_machine_same_location(&mir.insns[49], &mir.insns[61]) ||
        !mir_match_softmax_word_load(
            &mir.insns[62], mir.insns[61].dst) ||
        !mir_match_softmax_binary(
            &mir.insns[63], '-', mir.insns[60].dst,
            mir.insns[62].dst, MIR_SOFTMAX_LOCAL_WORD,
            MIR_SOFTMAX_LOCAL_WORD) ||
        !mir_match_softmax_local_store(
            &mir.insns[65], MIR_SOFTMAX_LOCAL_WORD) ||
        mir.insns[65].src1 != mir.insns[63].dst ||
        !mir_machine_constant_equals(mir.insns[67].dst, 0) ||
        !mir_match_matrix_product_word_type(mir.insns[67].type) ||
        !mir_match_softmax_binary(
            &mir.insns[68], '<', mir.insns[63].dst,
            mir.insns[67].dst, MIR_SOFTMAX_LOCAL_WORD,
            MIR_SOFTMAX_LOCAL_WORD) ||
        !mir_match_softmax_branch(
            &mir.insns[69], mir.insns[68].dst, 73) ||
        !mir_machine_constant_equals(mir.insns[70].dst, 0) ||
        !mir_match_matrix_product_word_type(mir.insns[70].type) ||
        !mir_match_softmax_local_store(
            &mir.insns[72], MIR_SOFTMAX_LOCAL_WORD) ||
        !mir_machine_same_location(&mir.insns[65], &mir.insns[72]) ||
        mir.insns[72].src1 != mir.insns[70].dst ||
        !mir_match_matrix_product_word_type(mir.insns[74].type) ||
        !mir_machine_same_location(&mir.insns[65], &mir.insns[74]) ||
        !mir_machine_constant_equals(mir.insns[75].dst, 3) ||
        !mir_match_matrix_product_word_type(mir.insns[75].type) ||
        !mir_match_softmax_binary(
            &mir.insns[76], TOK_SHR, mir.insns[74].dst,
            mir.insns[75].dst, MIR_SOFTMAX_LOCAL_WORD,
            MIR_SOFTMAX_LOCAL_WORD) ||
        !mir_match_softmax_local_store(
            &mir.insns[78], MIR_SOFTMAX_LOCAL_WORD) ||
        mir.insns[78].src1 != mir.insns[76].dst ||
        !mir_machine_constant_equals(mir.insns[80].dst, 255) ||
        !mir_match_matrix_product_word_type(mir.insns[80].type) ||
        !mir_match_softmax_binary(
            &mir.insns[81], '>', mir.insns[76].dst,
            mir.insns[80].dst, MIR_SOFTMAX_LOCAL_WORD,
            MIR_SOFTMAX_LOCAL_WORD) ||
        !mir_match_softmax_branch(
            &mir.insns[82], mir.insns[81].dst, 86) ||
        !mir_machine_constant_equals(mir.insns[83].dst, 255) ||
        !mir_match_matrix_product_word_type(mir.insns[83].type) ||
        !mir_match_softmax_local_store(
            &mir.insns[85], MIR_SOFTMAX_LOCAL_WORD) ||
        !mir_machine_same_location(&mir.insns[78], &mir.insns[85]) ||
        mir.insns[85].src1 != mir.insns[83].dst)
        return mir_machine_reject(
            "fixed-softmax-schedule", "exponential-index");

    if (!mir_machine_global_address_offset(
            mir.insns[88].dst, &plan->table,
            &table_offset, 0) ||
        table_offset < 0 || table_offset > 32767 ||
        plan->table == NULL || !plan->table->is_defined ||
        plan->table->storage != SC_GLOBAL ||
        !plan->table->is_array || plan->table->is_vla ||
        plan->table->is_volatile ||
        plan->table->pointee_is_volatile ||
        !mir_match_matrix_product_word_type(plan->table->type) ||
        plan->table->elem_size != 2 ||
        plan->table->dim_count != 1 ||
        plan->table->array_len < 256 ||
        table_offset % plan->table->elem_size != 0 ||
        table_offset >
            (long)plan->table->array_len * plan->table->elem_size -
                256L * plan->table->elem_size ||
        !mir_match_matrix_product_pointer_type(mir.insns[87].type) ||
        !mir_machine_same_location(&mir.insns[49], &mir.insns[87]) ||
        !mir_match_matrix_product_pointer_type(mir.insns[88].type) ||
        !mir_match_matrix_product_word_type(mir.insns[89].type) ||
        !mir_machine_same_location(&mir.insns[78], &mir.insns[89]) ||
        !mir_match_softmax_index_address(
            &mir.insns[90], mir.insns[88].dst, mir.insns[89].dst) ||
        !mir_match_softmax_word_load(
            &mir.insns[91], mir.insns[90].dst) ||
        mir.insns[92].src1 != mir.insns[87].dst ||
        mir.insns[92].src2 != mir.insns[91].dst ||
        mir.insns[92].memory_size != type_size(vector->type) ||
        (mir.insns[92].memory_flags & (1 | 8)) != 0 ||
        !mir_match_matrix_product_pointer_type(mir.insns[94].type) ||
        !mir_machine_same_location(&mir.insns[49], &mir.insns[94]) ||
        !mir_match_softmax_word_load(
            &mir.insns[95], mir.insns[94].dst) ||
        !mir_match_softmax_binary(
            &mir.insns[96], '+', mir.insns[54].dst,
            mir.insns[95].dst, MIR_SOFTMAX_LOCAL_WORD,
            MIR_SOFTMAX_LOCAL_WORD) ||
        !mir_match_softmax_local_store(
            &mir.insns[98], MIR_SOFTMAX_LOCAL_WORD) ||
        !mir_machine_same_location(&mir.insns[43], &mir.insns[98]) ||
        mir.insns[98].src1 != mir.insns[96].dst ||
        !mir_machine_constant_equals(mir.insns[102].dst, 1) ||
        !mir_match_matrix_product_count_type(mir.insns[102].type) ||
        !mir_match_softmax_binary(
            &mir.insns[103], '+', mir.insns[53].dst,
            mir.insns[102].dst, MIR_SOFTMAX_LOCAL_COUNT,
            MIR_SOFTMAX_LOCAL_COUNT) ||
        !mir_match_softmax_local_store(
            &mir.insns[104], MIR_SOFTMAX_LOCAL_COUNT) ||
        !mir_machine_same_location(&mir.insns[46], &mir.insns[104]) ||
        mir.insns[104].src1 != mir.insns[103].dst ||
        !mir_match_matrix_product_pointer_type(mir.insns[105].type) ||
        !mir_machine_same_location(&mir.insns[49], &mir.insns[105]) ||
        !mir_machine_constant_equals(mir.insns[106].dst, 2) ||
        !mir_match_matrix_product_pointer_type(mir.insns[106].type) ||
        !mir_match_softmax_binary(
            &mir.insns[107], '+', mir.insns[105].dst,
            mir.insns[106].dst, MIR_SOFTMAX_LOCAL_POINTER,
            MIR_SOFTMAX_LOCAL_POINTER) ||
        !mir_match_softmax_local_store(
            &mir.insns[108], MIR_SOFTMAX_LOCAL_POINTER) ||
        !mir_machine_same_location(&mir.insns[49], &mir.insns[108]) ||
        mir.insns[108].src1 != mir.insns[107].dst)
        return mir_machine_reject(
            "fixed-softmax-schedule", "table-and-sum");
    plan->table_offset = (int)table_offset;

    if (!mir_machine_constant_equals(mir.insns[112].dst, 0) ||
        !mir_match_matrix_product_count_type(mir.insns[112].type) ||
        !mir_match_softmax_local_store(
            &mir.insns[113], MIR_SOFTMAX_LOCAL_COUNT) ||
        !mir_machine_same_location(&mir.insns[10], &mir.insns[113]) ||
        mir.insns[113].src1 != mir.insns[112].dst ||
        !mir_match_matrix_product_pointer_type(mir.insns[114].type) ||
        !mir_machine_same_location(vector, &mir.insns[114]) ||
        !mir_match_softmax_local_store(
            &mir.insns[116], MIR_SOFTMAX_LOCAL_POINTER) ||
        !mir_machine_same_location(&mir.insns[49], &mir.insns[116]) ||
        mir.insns[116].src1 != mir.insns[114].dst ||
        mir.insns[120].src1 != mir.insns[112].dst ||
        mir.insns[120].src2 != mir.insns[146].dst ||
        mir.insns[120].phi_pred1 != mir.insns[110].label ||
        mir.insns[120].phi_pred2 != mir.insns[143].label ||
        mir.insns[120].object != mir.insns[113].object ||
        !mir_match_matrix_product_count_type(mir.insns[120].type) ||
        !mir_machine_constant_equals(mir.insns[125].dst, 8) ||
        !mir_match_matrix_product_word_type(mir.insns[125].type) ||
        !mir_match_softmax_unary(
            &mir.insns[126], mir.insns[120].dst,
            MIR_SOFTMAX_LOCAL_WORD) ||
        !mir_match_softmax_binary(
            &mir.insns[127], '<', mir.insns[126].dst,
            mir.insns[125].dst, MIR_SOFTMAX_LOCAL_WORD,
            MIR_SOFTMAX_LOCAL_WORD) ||
        !mir_match_softmax_branch(
            &mir.insns[128], mir.insns[127].dst, 153))
        return mir_machine_reject(
            "fixed-softmax-schedule", "normalization-loop");

    if (!mir_match_matrix_product_pointer_type(mir.insns[129].type) ||
        !mir_machine_same_location(&mir.insns[116], &mir.insns[129]) ||
        !mir_match_matrix_product_pointer_type(mir.insns[130].type) ||
        !mir_machine_same_location(&mir.insns[116], &mir.insns[130]) ||
        !mir_match_softmax_word_load(
            &mir.insns[131], mir.insns[130].dst) ||
        !mir_match_softmax_local_store(
            &mir.insns[132], MIR_SOFTMAX_LOCAL_WORD) ||
        mir.insns[132].src1 != mir.insns[131].dst ||
        !mir_match_matrix_product_word_type(mir.insns[133].type) ||
        !mir_machine_same_location(&mir.insns[132], &mir.insns[133]) ||
        !mir_match_softmax_unary(
            &mir.insns[134], mir.insns[133].dst,
            MIR_SOFTMAX_LOCAL_LONG) ||
        !mir_machine_constant_equals(mir.insns[135].dst, 256) ||
        !mir_match_matrix_product_long_type(mir.insns[135].type) ||
        !mir_match_softmax_binary(
            &mir.insns[136], '*', mir.insns[134].dst,
            mir.insns[135].dst, MIR_SOFTMAX_LOCAL_LONG,
            MIR_SOFTMAX_LOCAL_LONG) ||
        !mir_match_softmax_unary(
            &mir.insns[138], mir.insns[54].dst,
            MIR_SOFTMAX_LOCAL_LONG) ||
        !mir_match_softmax_binary(
            &mir.insns[139], '/', mir.insns[136].dst,
            mir.insns[138].dst, MIR_SOFTMAX_LOCAL_LONG,
            MIR_SOFTMAX_LOCAL_LONG) ||
        !mir_match_fixed_softmax_call(
            &mir.insns[141], &mir.insns[140],
            &mir.insns[139], &plan->clamp_function) ||
        !mir_match_matrix_product_long_type(
            plan->clamp_function->proto_types[0]) ||
        mir.insns[142].src1 != mir.insns[129].dst ||
        mir.insns[142].src2 != mir.insns[141].dst ||
        mir.insns[142].memory_size != type_size(vector->type) ||
        (mir.insns[142].memory_flags & (1 | 8)) != 0)
        return mir_machine_reject(
            "fixed-softmax-schedule", "normalization");

    if (!mir_machine_constant_equals(mir.insns[145].dst, 1) ||
        !mir_match_matrix_product_count_type(mir.insns[145].type) ||
        !mir_match_softmax_binary(
            &mir.insns[146], '+', mir.insns[120].dst,
            mir.insns[145].dst, MIR_SOFTMAX_LOCAL_COUNT,
            MIR_SOFTMAX_LOCAL_COUNT) ||
        !mir_match_softmax_local_store(
            &mir.insns[147], MIR_SOFTMAX_LOCAL_COUNT) ||
        !mir_machine_same_location(&mir.insns[113], &mir.insns[147]) ||
        mir.insns[147].src1 != mir.insns[146].dst ||
        !mir_match_matrix_product_pointer_type(mir.insns[148].type) ||
        !mir_machine_same_location(&mir.insns[116], &mir.insns[148]) ||
        !mir_machine_constant_equals(mir.insns[149].dst, 2) ||
        !mir_match_matrix_product_pointer_type(mir.insns[149].type) ||
        !mir_match_softmax_binary(
            &mir.insns[150], '+', mir.insns[148].dst,
            mir.insns[149].dst, MIR_SOFTMAX_LOCAL_POINTER,
            MIR_SOFTMAX_LOCAL_POINTER) ||
        !mir_match_softmax_local_store(
            &mir.insns[151], MIR_SOFTMAX_LOCAL_POINTER) ||
        !mir_machine_same_location(&mir.insns[116], &mir.insns[151]) ||
        mir.insns[151].src1 != mir.insns[150].dst)
        return mir_machine_reject(
            "fixed-softmax-schedule", "normalization-increment");
    plan->length = 8;
    return 1;
}

static int mir_match_softmax_schedule(
    struct MirSoftmaxSchedule *plan)
{
    static const int expected_opcodes[132] = {
        MIR_LABEL, MIR_PARAM, MIR_PARAM, MIR_LOAD, MIR_ARG, MIR_NOP,
        MIR_ARG, MIR_ADDRESS, MIR_NOP, MIR_ARG, MIR_CALL, MIR_NOP,
        MIR_STORE, MIR_CONST, MIR_NOP, MIR_STORE, MIR_NOP, MIR_CONST,
        MIR_STORE, MIR_LOAD, MIR_NOP, MIR_STORE, MIR_LABEL, MIR_LOAD,
        MIR_NOP, MIR_LOAD, MIR_NOP, MIR_PHI, MIR_PHI, MIR_NOP,
        MIR_NOP, MIR_UNARY, MIR_UNARY, MIR_BINARY, MIR_BRANCH_FALSE,
        MIR_NOP, MIR_LOAD, MIR_LOAD_INDIRECT, MIR_BINARY, MIR_NOP,
        MIR_STORE, MIR_NOP, MIR_CONST, MIR_BINARY, MIR_BRANCH_FALSE,
        MIR_CONST, MIR_NOP, MIR_STORE, MIR_LABEL, MIR_LOAD, MIR_CONST,
        MIR_BINARY, MIR_NOP, MIR_STORE, MIR_NOP, MIR_CONST,
        MIR_BINARY, MIR_BRANCH_FALSE, MIR_CONST, MIR_NOP, MIR_STORE,
        MIR_LABEL, MIR_LOAD, MIR_ADDRESS, MIR_LOAD, MIR_INDEX_ADDRESS,
        MIR_LOAD_INDIRECT, MIR_STORE_INDIRECT, MIR_NOP, MIR_LOAD,
        MIR_LOAD_INDIRECT, MIR_BINARY, MIR_NOP, MIR_STORE, MIR_NOP,
        MIR_LABEL, MIR_NOP, MIR_CONST, MIR_BINARY, MIR_STORE, MIR_LOAD,
        MIR_CONST, MIR_BINARY, MIR_STORE, MIR_JUMP, MIR_LABEL, MIR_NOP,
        MIR_CONST, MIR_STORE, MIR_LOAD, MIR_NOP, MIR_STORE, MIR_LABEL,
        MIR_LOAD, MIR_NOP, MIR_LOAD, MIR_NOP, MIR_NOP, MIR_PHI,
        MIR_NOP, MIR_NOP, MIR_NOP, MIR_NOP, MIR_UNARY, MIR_UNARY,
        MIR_BINARY, MIR_BRANCH_FALSE, MIR_LOAD, MIR_LOAD,
        MIR_LOAD_INDIRECT, MIR_STORE, MIR_LOAD, MIR_UNARY, MIR_CONST,
        MIR_BINARY, MIR_NOP, MIR_UNARY, MIR_BINARY, MIR_ARG, MIR_CALL,
        MIR_STORE_INDIRECT, MIR_LABEL, MIR_NOP, MIR_CONST, MIR_BINARY,
        MIR_STORE, MIR_LOAD, MIR_CONST, MIR_BINARY, MIR_STORE, MIR_JUMP,
        MIR_LABEL
    };
    const struct MirInsn *sum_phi = &mir.insns[27];
    const struct MirInsn *first_index_phi = &mir.insns[28];
    const struct MirInsn *second_index_phi = &mir.insns[98];
    int maximum_arguments[3];
    int clamp_argument;
    int dummy_type;
    int dummy_storage;
    int dummy_offset;
    long table_offset;
    int instruction;

    memset(plan, 0, sizeof(*plan));
    if (mir.count != 132 || mir_cfg_block_count() != 9 ||
        mir.has_vla || (mir.return_type & 15) != TYPE_VOID ||
        mir.aggregate_temp_bytes != 0)
        return 0;
    for (instruction = 0; instruction < mir.count; ++instruction)
        if (mir.insns[instruction].opcode !=
            expected_opcodes[instruction])
            return mir_machine_reject(
                "softmax-schedule", "opcodes");

    if (!mir_match_matrix_product_parameter(
            1, 2, 1, &plan->vector_stack_offset) ||
        !mir_match_matrix_product_parameter(
            2, 4, 0, &plan->length_stack_offset) ||
        !mir_match_matrix_product_pointer_type(mir.insns[3].type) ||
        !mir_machine_same_location(
            &mir.insns[1], &mir.insns[3]) ||
        !mir_attention_call_arguments(
            &mir.insns[10], 3, maximum_arguments) ||
        maximum_arguments[0] != mir.insns[3].dst ||
        maximum_arguments[1] != mir.insns[2].dst ||
        maximum_arguments[2] != mir.insns[7].dst ||
        !mir_scalar_memory_location(
            &mir.insns[7], &dummy_type, &dummy_storage,
            &dummy_offset) ||
        dummy_storage != SC_LOCAL || dummy_offset >= 0 ||
        !mir_match_matrix_product_word_type(dummy_type) ||
        !mir_match_matrix_product_pointer_type(mir.insns[7].type) ||
        mir.insns[10].src1 >= 0 ||
        !mir_match_softmax_call(
            &mir.insns[10], 3, &plan->maximum_function) ||
        !mir_match_matrix_product_pointer_type(
            plan->maximum_function->proto_types[0]) ||
        !mir_match_matrix_product_count_type(
            plan->maximum_function->proto_types[1]) ||
        !mir_match_matrix_product_pointer_type(
            plan->maximum_function->proto_types[2]) ||
        !mir_match_softmax_argument(
            &mir.insns[10], &mir.insns[4], 0,
            mir.insns[3].dst,
            plan->maximum_function->proto_types[0]) ||
        !mir_match_softmax_argument(
            &mir.insns[10], &mir.insns[6], 1,
            mir.insns[2].dst,
            plan->maximum_function->proto_types[1]) ||
        !mir_match_softmax_argument(
            &mir.insns[10], &mir.insns[9], 2,
            mir.insns[7].dst,
            plan->maximum_function->proto_types[2]) ||
        !mir_match_softmax_local_store(
            &mir.insns[12], MIR_SOFTMAX_LOCAL_WORD) ||
        mir.insns[12].src1 != mir.insns[10].dst ||
        !mir_machine_constant_equals(mir.insns[13].dst, 0) ||
        !mir_match_matrix_product_word_type(mir.insns[13].type) ||
        !mir_match_softmax_local_store(
            &mir.insns[15], MIR_SOFTMAX_LOCAL_WORD) ||
        mir.insns[15].src1 != mir.insns[13].dst ||
        mir_machine_same_location(
            &mir.insns[7], &mir.insns[12]) ||
        mir_machine_same_location(
            &mir.insns[7], &mir.insns[15]) ||
        mir_machine_same_location(
            &mir.insns[12], &mir.insns[15]))
        return mir_machine_reject(
            "softmax-schedule", "entry");

    if (!mir_machine_constant_equals(mir.insns[17].dst, 0) ||
        !mir_match_matrix_product_count_type(mir.insns[17].type) ||
        !mir_match_softmax_local_store(
            &mir.insns[18], MIR_SOFTMAX_LOCAL_COUNT) ||
        mir.insns[18].src1 != mir.insns[17].dst ||
        !mir_match_matrix_product_pointer_type(mir.insns[19].type) ||
        !mir_machine_same_location(
            &mir.insns[1], &mir.insns[19]) ||
        !mir_match_softmax_local_store(
            &mir.insns[21], MIR_SOFTMAX_LOCAL_POINTER) ||
        mir.insns[21].src1 != mir.insns[19].dst ||
        sum_phi->src1 != mir.insns[13].dst ||
        sum_phi->src2 != mir.insns[71].dst ||
        sum_phi->phi_pred1 != mir.insns[0].label ||
        sum_phi->phi_pred2 != mir.insns[75].label ||
        sum_phi->object != mir.insns[15].object ||
        !mir_match_matrix_product_word_type(sum_phi->type) ||
        first_index_phi->src1 != mir.insns[17].dst ||
        first_index_phi->src2 != mir.insns[78].dst ||
        first_index_phi->phi_pred1 != mir.insns[0].label ||
        first_index_phi->phi_pred2 != mir.insns[75].label ||
        first_index_phi->object != mir.insns[18].object ||
        !mir_match_matrix_product_count_type(first_index_phi->type) ||
        mir.insns[31].opcode != MIR_UNARY ||
        mir.insns[31].immediate != 0 ||
        mir.insns[31].src1 != first_index_phi->dst ||
        !mir_match_matrix_product_word_type(mir.insns[31].type) ||
        mir.insns[32].opcode != MIR_UNARY ||
        mir.insns[32].immediate != 0 ||
        mir.insns[32].src1 != mir.insns[2].dst ||
        !mir_match_matrix_product_word_type(mir.insns[32].type) ||
        mir.insns[33].immediate != '<' ||
        mir.insns[33].src1 != mir.insns[31].dst ||
        mir.insns[33].src2 != mir.insns[32].dst ||
        !mir_match_matrix_product_word_type(mir.insns[33].type) ||
        !mir_match_matrix_product_word_type(
            mir.insns[33].secondary_offset) ||
        mir.insns[34].src1 != mir.insns[33].dst ||
        mir.insns[34].label != mir.insns[85].label)
        return mir_machine_reject(
            "softmax-schedule", "first-loop");

    if (!mir_machine_same_location(
            &mir.insns[21], &mir.insns[36]) ||
        !mir_match_matrix_product_pointer_type(mir.insns[36].type) ||
        mir.insns[37].src1 != mir.insns[36].dst ||
        mir.insns[37].memory_size != 2 ||
        (mir.insns[37].memory_flags & (1 | 8)) != 0 ||
        !mir_match_matrix_product_word_type(mir.insns[37].type) ||
        mir.insns[38].immediate != '-' ||
        mir.insns[38].src1 != mir.insns[10].dst ||
        mir.insns[38].src2 != mir.insns[37].dst ||
        !mir_match_matrix_product_word_type(mir.insns[38].type) ||
        !mir_match_matrix_product_word_type(
            mir.insns[38].secondary_offset) ||
        !mir_match_softmax_local_store(
            &mir.insns[40], MIR_SOFTMAX_LOCAL_WORD) ||
        mir.insns[40].src1 != mir.insns[38].dst ||
        !mir_machine_constant_equals(mir.insns[42].dst, 0) ||
        !mir_match_matrix_product_word_type(mir.insns[42].type) ||
        mir.insns[43].immediate != '<' ||
        mir.insns[43].src1 != mir.insns[38].dst ||
        mir.insns[43].src2 != mir.insns[42].dst ||
        !mir_match_matrix_product_word_type(mir.insns[43].type) ||
        !mir_match_matrix_product_word_type(
            mir.insns[43].secondary_offset) ||
        mir.insns[44].src1 != mir.insns[43].dst ||
        mir.insns[44].label != mir.insns[48].label ||
        !mir_machine_constant_equals(mir.insns[45].dst, 0) ||
        !mir_match_matrix_product_word_type(mir.insns[45].type) ||
        !mir_match_softmax_local_store(
            &mir.insns[47], MIR_SOFTMAX_LOCAL_WORD) ||
        !mir_machine_same_location(
            &mir.insns[40], &mir.insns[47]) ||
        mir.insns[47].src1 != mir.insns[45].dst ||
        !mir_match_matrix_product_word_type(mir.insns[49].type) ||
        !mir_machine_same_location(
            &mir.insns[40], &mir.insns[49]) ||
        !mir_machine_constant_equals(mir.insns[50].dst, 3) ||
        !mir_match_matrix_product_word_type(mir.insns[50].type) ||
        mir.insns[51].immediate != TOK_SHR ||
        mir.insns[51].src1 != mir.insns[49].dst ||
        mir.insns[51].src2 != mir.insns[50].dst ||
        !mir_match_matrix_product_word_type(mir.insns[51].type) ||
        !mir_match_matrix_product_word_type(
            mir.insns[51].secondary_offset) ||
        !mir_match_softmax_local_store(
            &mir.insns[53], MIR_SOFTMAX_LOCAL_WORD) ||
        mir.insns[53].src1 != mir.insns[51].dst ||
        !mir_machine_constant_equals(mir.insns[55].dst, 255) ||
        !mir_match_matrix_product_word_type(mir.insns[55].type) ||
        mir.insns[56].immediate != '>' ||
        mir.insns[56].src1 != mir.insns[51].dst ||
        mir.insns[56].src2 != mir.insns[55].dst ||
        !mir_match_matrix_product_word_type(mir.insns[56].type) ||
        !mir_match_matrix_product_word_type(
            mir.insns[56].secondary_offset) ||
        mir.insns[57].src1 != mir.insns[56].dst ||
        mir.insns[57].label != mir.insns[61].label ||
        !mir_machine_constant_equals(mir.insns[58].dst, 255) ||
        !mir_match_matrix_product_word_type(mir.insns[58].type) ||
        !mir_match_softmax_local_store(
            &mir.insns[60], MIR_SOFTMAX_LOCAL_WORD) ||
        !mir_machine_same_location(
            &mir.insns[53], &mir.insns[60]) ||
        mir.insns[60].src1 != mir.insns[58].dst)
        return mir_machine_reject(
            "softmax-schedule", "exponential-index");

    if (!mir_machine_same_location(
            &mir.insns[21], &mir.insns[62]) ||
        !mir_match_matrix_product_pointer_type(mir.insns[62].type) ||
        !mir_machine_global_address_offset(
            mir.insns[63].dst, &plan->table,
            &table_offset, 0) ||
        table_offset < 0 || table_offset > 32767 ||
        plan->table == NULL || !plan->table->is_defined ||
        plan->table->storage != SC_GLOBAL ||
        !plan->table->is_array || plan->table->is_vla ||
        plan->table->is_volatile ||
        plan->table->pointee_is_volatile ||
        !mir_match_matrix_product_word_type(plan->table->type) ||
        plan->table->elem_size != 2 ||
        plan->table->dim_count != 1 ||
        plan->table->array_len < 256 ||
        table_offset % plan->table->elem_size != 0 ||
        table_offset >
            (long)plan->table->array_len * plan->table->elem_size -
                256L * plan->table->elem_size ||
        !mir_match_matrix_product_pointer_type(mir.insns[63].type) ||
        !mir_match_matrix_product_word_type(mir.insns[64].type) ||
        !mir_machine_same_location(
            &mir.insns[53], &mir.insns[64]) ||
        mir.insns[65].src1 != mir.insns[63].dst ||
        mir.insns[65].src2 != mir.insns[64].dst ||
        mir.insns[65].immediate != plan->table->elem_size ||
        mir.insns[65].memory_size != plan->table->elem_size ||
        !mir_match_matrix_product_pointer_type(mir.insns[65].type) ||
        mir.insns[66].src1 != mir.insns[65].dst ||
        mir.insns[66].memory_size != plan->table->elem_size ||
        (mir.insns[66].memory_flags & (1 | 8)) != 0 ||
        !mir_match_matrix_product_word_type(mir.insns[66].type) ||
        mir.insns[67].src1 != mir.insns[62].dst ||
        mir.insns[67].src2 != mir.insns[66].dst ||
        mir.insns[67].memory_size != type_size(mir.insns[1].type) ||
        (mir.insns[67].memory_flags & (1 | 8)) != 0 ||
        !mir_match_matrix_product_pointer_type(mir.insns[69].type) ||
        !mir_machine_same_location(
            &mir.insns[21], &mir.insns[69]) ||
        mir.insns[70].src1 != mir.insns[69].dst ||
        mir.insns[70].memory_size != 2 ||
        (mir.insns[70].memory_flags & (1 | 8)) != 0 ||
        !mir_match_matrix_product_word_type(mir.insns[70].type) ||
        mir.insns[71].immediate != '+' ||
        mir.insns[71].src1 != sum_phi->dst ||
        mir.insns[71].src2 != mir.insns[70].dst ||
        !mir_match_matrix_product_word_type(mir.insns[71].type) ||
        !mir_match_matrix_product_word_type(
            mir.insns[71].secondary_offset) ||
        !mir_match_softmax_local_store(
            &mir.insns[73], MIR_SOFTMAX_LOCAL_WORD) ||
        !mir_machine_same_location(
            &mir.insns[15], &mir.insns[73]) ||
        mir.insns[73].src1 != mir.insns[71].dst)
        return mir_machine_reject(
            "softmax-schedule", "table-and-sum");
    plan->table_offset = (int)table_offset;

    if (!mir_machine_constant_equals(mir.insns[77].dst, 1) ||
        !mir_match_matrix_product_count_type(mir.insns[77].type) ||
        mir.insns[78].immediate != '+' ||
        mir.insns[78].src1 != first_index_phi->dst ||
        mir.insns[78].src2 != mir.insns[77].dst ||
        !mir_match_matrix_product_count_type(mir.insns[78].type) ||
        !mir_match_matrix_product_count_type(
            mir.insns[78].secondary_offset) ||
        !mir_match_softmax_local_store(
            &mir.insns[79], MIR_SOFTMAX_LOCAL_COUNT) ||
        !mir_machine_same_location(
            &mir.insns[18], &mir.insns[79]) ||
        mir.insns[79].src1 != mir.insns[78].dst ||
        !mir_match_matrix_product_pointer_type(mir.insns[80].type) ||
        !mir_machine_same_location(
            &mir.insns[21], &mir.insns[80]) ||
        !mir_machine_constant_equals(mir.insns[81].dst, 2) ||
        !mir_match_matrix_product_pointer_type(mir.insns[81].type) ||
        mir.insns[82].immediate != '+' ||
        mir.insns[82].src1 != mir.insns[80].dst ||
        mir.insns[82].src2 != mir.insns[81].dst ||
        !mir_match_matrix_product_pointer_type(mir.insns[82].type) ||
        !mir_match_matrix_product_pointer_type(
            mir.insns[82].secondary_offset) ||
        !mir_match_softmax_local_store(
            &mir.insns[83], MIR_SOFTMAX_LOCAL_POINTER) ||
        !mir_machine_same_location(
            &mir.insns[21], &mir.insns[83]) ||
        mir.insns[83].src1 != mir.insns[82].dst ||
        mir.insns[84].label != mir.insns[22].label)
        return mir_machine_reject(
            "softmax-schedule", "first-increment");

    if (!mir_machine_constant_equals(mir.insns[87].dst, 0) ||
        !mir_match_matrix_product_count_type(mir.insns[87].type) ||
        !mir_match_softmax_local_store(
            &mir.insns[88], MIR_SOFTMAX_LOCAL_COUNT) ||
        !mir_machine_same_location(
            &mir.insns[18], &mir.insns[88]) ||
        mir.insns[88].src1 != mir.insns[87].dst ||
        !mir_match_matrix_product_pointer_type(mir.insns[89].type) ||
        !mir_machine_same_location(
            &mir.insns[1], &mir.insns[89]) ||
        !mir_match_softmax_local_store(
            &mir.insns[91], MIR_SOFTMAX_LOCAL_POINTER) ||
        !mir_machine_same_location(
            &mir.insns[21], &mir.insns[91]) ||
        mir.insns[91].src1 != mir.insns[89].dst ||
        second_index_phi->src1 != mir.insns[87].dst ||
        second_index_phi->src2 != mir.insns[124].dst ||
        second_index_phi->phi_pred1 != mir.insns[85].label ||
        second_index_phi->phi_pred2 != mir.insns[121].label ||
        second_index_phi->object != mir.insns[18].object ||
        !mir_match_matrix_product_count_type(second_index_phi->type) ||
        mir.insns[103].immediate != 0 ||
        mir.insns[103].src1 != second_index_phi->dst ||
        !mir_match_matrix_product_word_type(mir.insns[103].type) ||
        mir.insns[104].immediate != 0 ||
        mir.insns[104].src1 != mir.insns[2].dst ||
        !mir_match_matrix_product_word_type(mir.insns[104].type) ||
        mir.insns[105].immediate != '<' ||
        mir.insns[105].src1 != mir.insns[103].dst ||
        mir.insns[105].src2 != mir.insns[104].dst ||
        !mir_match_matrix_product_word_type(mir.insns[105].type) ||
        !mir_match_matrix_product_word_type(
            mir.insns[105].secondary_offset) ||
        mir.insns[106].src1 != mir.insns[105].dst ||
        mir.insns[106].label != mir.insns[131].label)
        return mir_machine_reject(
            "softmax-schedule", "second-loop");

    if (!mir_machine_same_location(
            &mir.insns[21], &mir.insns[107]) ||
        !mir_match_matrix_product_pointer_type(mir.insns[107].type) ||
        !mir_machine_same_location(
            &mir.insns[21], &mir.insns[108]) ||
        !mir_match_matrix_product_pointer_type(mir.insns[108].type) ||
        mir.insns[109].src1 != mir.insns[108].dst ||
        mir.insns[109].memory_size != 2 ||
        (mir.insns[109].memory_flags & (1 | 8)) != 0 ||
        !mir_match_matrix_product_word_type(mir.insns[109].type) ||
        !mir_match_softmax_local_store(
            &mir.insns[110], MIR_SOFTMAX_LOCAL_WORD) ||
        mir.insns[110].src1 != mir.insns[109].dst ||
        !mir_machine_same_location(
            &mir.insns[110], &mir.insns[111]) ||
        !mir_match_matrix_product_word_type(mir.insns[111].type) ||
        mir.insns[112].immediate != 0 ||
        mir.insns[112].src1 != mir.insns[111].dst ||
        !mir_match_matrix_product_long_type(mir.insns[112].type) ||
        !mir_machine_constant_equals(mir.insns[113].dst, 256) ||
        !mir_match_matrix_product_long_type(mir.insns[113].type) ||
        mir.insns[114].immediate != '*' ||
        mir.insns[114].src1 != mir.insns[112].dst ||
        mir.insns[114].src2 != mir.insns[113].dst ||
        !mir_match_matrix_product_long_type(mir.insns[114].type) ||
        !mir_match_matrix_product_long_type(
            mir.insns[114].secondary_offset) ||
        mir.insns[116].immediate != 0 ||
        mir.insns[116].src1 != sum_phi->dst ||
        !mir_match_matrix_product_long_type(mir.insns[116].type) ||
        mir.insns[117].immediate != '/' ||
        mir.insns[117].src1 != mir.insns[114].dst ||
        mir.insns[117].src2 != mir.insns[116].dst ||
        !mir_match_matrix_product_long_type(mir.insns[117].type) ||
        !mir_match_matrix_product_long_type(
            mir.insns[117].secondary_offset) ||
        !mir_attention_call_arguments(
            &mir.insns[119], 1, &clamp_argument) ||
        clamp_argument != mir.insns[117].dst ||
        mir.insns[119].src1 >= 0 ||
        !mir_match_softmax_call(
            &mir.insns[119], 1, &plan->clamp_function) ||
        !mir_match_matrix_product_long_type(
            plan->clamp_function->proto_types[0]) ||
        !mir_match_softmax_argument(
            &mir.insns[119], &mir.insns[118], 0,
            mir.insns[117].dst,
            plan->clamp_function->proto_types[0]) ||
        mir.insns[120].src1 != mir.insns[107].dst ||
        mir.insns[120].src2 != mir.insns[119].dst ||
        mir.insns[120].memory_size != type_size(mir.insns[1].type) ||
        (mir.insns[120].memory_flags & (1 | 8)) != 0)
        return mir_machine_reject(
            "softmax-schedule", "normalization");

    if (!mir_machine_constant_equals(mir.insns[123].dst, 1) ||
        !mir_match_matrix_product_count_type(mir.insns[123].type) ||
        mir.insns[124].immediate != '+' ||
        mir.insns[124].src1 != second_index_phi->dst ||
        mir.insns[124].src2 != mir.insns[123].dst ||
        !mir_match_matrix_product_count_type(mir.insns[124].type) ||
        !mir_match_matrix_product_count_type(
            mir.insns[124].secondary_offset) ||
        !mir_match_softmax_local_store(
            &mir.insns[125], MIR_SOFTMAX_LOCAL_COUNT) ||
        !mir_machine_same_location(
            &mir.insns[18], &mir.insns[125]) ||
        mir.insns[125].src1 != mir.insns[124].dst ||
        !mir_match_matrix_product_pointer_type(mir.insns[126].type) ||
        !mir_machine_same_location(
            &mir.insns[21], &mir.insns[126]) ||
        !mir_machine_constant_equals(mir.insns[127].dst, 2) ||
        !mir_match_matrix_product_pointer_type(mir.insns[127].type) ||
        mir.insns[128].immediate != '+' ||
        mir.insns[128].src1 != mir.insns[126].dst ||
        mir.insns[128].src2 != mir.insns[127].dst ||
        !mir_match_matrix_product_pointer_type(mir.insns[128].type) ||
        !mir_match_matrix_product_pointer_type(
            mir.insns[128].secondary_offset) ||
        !mir_match_softmax_local_store(
            &mir.insns[129], MIR_SOFTMAX_LOCAL_POINTER) ||
        !mir_machine_same_location(
            &mir.insns[21], &mir.insns[129]) ||
        mir.insns[129].src1 != mir.insns[128].dst ||
        mir.insns[130].label != mir.insns[92].label)
        return mir_machine_reject(
            "softmax-schedule", "second-increment");
    return 1;
}

static char mir_backward_opcode_code(int opcode)
{
    switch (opcode) {
    case MIR_LABEL: return 'L';
    case MIR_ADDRESS: return 'A';
    case MIR_NOP: return 'N';
    case MIR_ARG: return 'G';
    case MIR_CONST: return 'C';
    case MIR_BINARY: return 'B';
    case MIR_CALL: return 'K';
    case MIR_STORE: return 'S';
    case MIR_PHI: return 'P';
    case MIR_BRANCH_FALSE: return 'F';
    case MIR_INDEX_ADDRESS: return 'I';
    case MIR_LOAD_INDIRECT: return 'D';
    case MIR_STORE_INDIRECT: return 'T';
    case MIR_LOAD: return 'R';
    case MIR_UNARY: return 'U';
    case MIR_JUMP: return 'J';
    default: return 0;
    }
}

static int mir_backward_call_arguments(
    const struct MirInsn *call, int count, int arguments[5])
{
    return mir_attention_call_arguments(call, count, arguments);
}

static int mir_backward_pointer_abi(int type)
{
    return type_ptr_depth(type) == 1 &&
           type_size(type) == 2 && !type_is_float(type);
}

static int mir_backward_word_abi(int type)
{
    return type_ptr_depth(type) == 0 &&
           type_size(type) == 2 && !type_is_float(type);
}

static int mir_backward_count_abi(int type)
{
    return type_ptr_depth(type) == 0 &&
           type_size(type) == 1 && !type_is_float(type) &&
           (type & TYPE_UNSIGNED) != 0;
}

static int mir_backward_long_abi(int type)
{
    return type_ptr_depth(type) == 0 &&
           type_size(type) == 4 && !type_is_float(type) &&
           (type & TYPE_UNSIGNED) == 0;
}

static int mir_match_backward_function_abi(
    int kind, const struct Sym *function)
{
    const int *types = function->proto_types;

    switch (kind) {
    case MIR_BACKWARD_CLEAR_FUNCTION:
        return mir_backward_pointer_abi(types[0]) &&
               mir_backward_word_abi(types[1]) &&
               mir_backward_word_abi(types[2]);
    case MIR_BACKWARD_COPY_FUNCTION:
        return mir_backward_pointer_abi(types[0]) &&
               mir_backward_pointer_abi(types[1]) &&
               mir_backward_word_abi(types[2]);
    case MIR_BACKWARD_SOFTMAX_FUNCTION:
        return mir_backward_pointer_abi(types[0]) &&
               mir_backward_count_abi(types[1]);
    case MIR_BACKWARD_CLAMP_FUNCTION:
    case MIR_BACKWARD_Q16_FUNCTION:
        return mir_backward_long_abi(types[0]);
    case MIR_BACKWARD_OUTER_PRODUCT_FUNCTION:
    case MIR_BACKWARD_MATRIX_MULTIPLY_FUNCTION:
    case MIR_BACKWARD_TRANSPOSE_FUNCTION:
    case MIR_BACKWARD_MATRIX_ADD_FUNCTION:
        return mir_backward_pointer_abi(types[0]) &&
               mir_backward_pointer_abi(types[1]) &&
               mir_backward_pointer_abi(types[2]) &&
               mir_backward_count_abi(types[3]) &&
               mir_backward_count_abi(types[4]);
    case MIR_BACKWARD_DOT_PRODUCT_FUNCTION:
        return mir_backward_pointer_abi(types[0]) &&
               mir_backward_pointer_abi(types[1]) &&
               mir_backward_count_abi(types[2]);
    case MIR_BACKWARD_SCALED_ADD_FUNCTION:
        return mir_backward_word_abi(types[0]) &&
               mir_backward_pointer_abi(types[1]) &&
               mir_backward_pointer_abi(types[2]) &&
               mir_backward_count_abi(types[3]);
    case MIR_BACKWARD_SHIFT_FUNCTION:
        return mir_backward_word_abi(types[0]) &&
               mir_backward_word_abi(types[1]);
    default:
        return 0;
    }
}

static int mir_backward_semantic_instructions(
    const struct MirInsn **instructions, int capacity)
{
    int count = 0;
    int instruction;

    for (instruction = 0; instruction < mir.count; ++instruction) {
        const struct MirInsn *insn = &mir.insns[instruction];
        const struct MirInsn *next = instruction + 1 < mir.count
            ? &mir.insns[instruction + 1] : NULL;

        if ((insn->opcode == MIR_ADDRESS ||
             insn->opcode == MIR_MEMBER_ADDRESS) &&
            next != NULL && next->opcode == MIR_MEMBER_ADDRESS &&
            next->src1 == insn->dst &&
            mir_value_use_count(insn->dst) == 1)
            continue;
        if (count >= capacity)
            return -1;
        instructions[count++] = insn;
    }
    return count;
}

static int mir_match_backward_pass_schedule(
    struct MirBackwardPassSchedule *plan)
{
    static const char expected_opcodes[] =
        "LANGCGNNCCNBNGKCNSLPNCBFANGANCBINGCCNBNGKAGNCGKAANIDIAANIDIDCBTCNSLNNRCB"
        "FARIARIDUCBGKTLRCBSJLAGANCBIGAGNCGNCGKAGAGANCBIGNCGNCGKNLNCBSJLANGCGNNCC"
        "NBNGKCNSLPNNCBFCNSLNNNRCBFANCBRBIANNNNCRCBBIGANCBIGNCGKTANNNNCNCBBRBIDGA"
        "NCBIGARCBIGNCGKNLRCBSJLLNCBSJLCNSLPNNNCBFANNNNCNCBBIGANCBIGNCGKNSCNSLNNN"
        "NRCBFANCBRBIDSRUNUBGKNSANNNNCNCBBRBIDSRUNUBGKNSANCBRBINGCGKTNLRCBSJLNLNC"
        "BSJLCNSLPNNNNNCBFANNCIGANCBIGANCBIGNCGNCGKLNCBSJLCNSLNNPNNNCBFCNSLNNNNNR"
        "CBFARIARCBNBIDTLRCBSJLACIGAGANCBIGNCGNCGKNLNCBSJLANGANGNNCCNBNGKCNSLPNNN"
        "NNCBFNCBNSAGANIGANIGNCGNCGKAGANIGANIGNCGNCGKAGANIGANIGNCGNCGKAGANIGANIGN"
        "CGNCGKAGANIGANIGNCGNCGKAGANIGANIGNCGNCGKNLNCBSJLCNSLPNNNNNNCBFNCBNSANIDN"
        "SCNSLNNNNNNNRCBFANRBIDSANCBRBISRRDURUBGKTANRBIDSANCBRBISRRDURUBGKTNLRCBS"
        "JLNLNCBSJL";
    static const long expected_constants[101] = {
        0, 128, 2, 0, 8, 10, 10, 2, 10, 256, 0, 10,
        128, 1, 16, 16, 10, 16, 16, 10, 1, 0, 128, 2,
        0, 8, 0, 8, 8, 256, 16, 16, 16, 384, 8, 16,
        16, 16, 1, 1, 0, 8, 384, 8, 8, 8, 0, 8,
        8, 384, 8, 8, 2, 1, 1, 0, 8, 128, 8, 16,
        8, 16, 1, 0, 8, 0, 8, 8, 1, 0, 16, 8,
        16, 1, 128, 2, 0, 8, 16, 16, 16, 16, 16, 16,
        16, 16, 16, 16, 16, 16, 16, 1, 0, 8, 16, 0,
        16, 16, 16, 1, 1
    };
    static const unsigned char expected_constant_types[101] = {
        2, 2, 2, 2, 2, 2, 2, 2, 33, 2, 2, 2, 4, 2, 2, 33, 33, 2, 33, 33,
        2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 33, 2, 2, 2, 2, 33, 2, 2,
        2, 2, 2, 2, 2, 33, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2,
        33, 33, 2, 2, 2, 2, 2, 2, 2, 2, 2, 33, 33, 2, 2, 2, 2, 2, 2, 33,
        33, 33, 33, 33, 33, 33, 33, 33, 33, 33, 33, 2, 2, 2, 2, 2, 2, 2,
        2, 2, 2
    };
    static const unsigned char expected_binary_ops[70] = {
        42, 60, 42, 42, 45, 60, 42, 43, 42, 42, 43, 42, 60, 60, 42, 43,
        42, 43, 42, 42, 43, 43, 42, 42, 43, 43, 60, 42, 43, 42, 60, 42,
        43, 45, 42, 43, 43, 42, 42, 43, 43, 43, 60, 42, 42, 43, 60, 60,
        42, 43, 43, 42, 43, 42, 60, 42, 43, 60, 42, 60, 43, 42, 43, 43,
        43, 42, 43, 43, 43, 43
    };
    static const unsigned char expected_binary_types[70] = {
        2, 2, 2, 2, 2, 2, 4, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2,
        2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 4, 2, 2, 2, 4, 2, 2,
        2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2,
        2, 2, 2, 4, 2, 2, 2, 4, 2, 2
    };
    static const unsigned char expected_locations[61] = {
        0, 1, 2, 1, 1, 3, 1, 3, 1, 1, 4, 5, 1, 6, 1, 0, 7, 8, 9, 0,
        9, 0, 7, 9, 8, 8, 9, 8, 9, 8, 10, 11, 8, 9, 11, 12, 13, 0, 14, 10,
        13, 15, 16, 10, 17, 12, 13, 18, 16, 12, 19, 7, 13, 20, 16, 7, 21,
        13, 22, 13, 23
    };
    static const struct {
        int instruction;
        int function;
        int type;
        int count;
        int arguments[5];
    } expected_calls[24] = {
        {14, 0, 19, 3, {1, 4, 11, -1, -1}},
        {40, 1, 19, 3, {24, 31, 37, -1, -1}},
        {46, 2, 3, 2, {41, 44, -1, -1, -1}},
        {84, 3, 2, 1, {82, -1, -1, -1, -1}},
        {109, 4, 3, 5, {93, 99, 101, 104, 107}},
        {126, 5, 3, 5, {110, 112, 118, 121, 124}},
        {148, 0, 19, 3, {135, 138, 145, -1, -1}},
        {198, 6, 2, 3, {187, 193, 196, -1, -1}},
        {230, 7, 3, 4, {213, 219, 225, 228, -1}},
        {278, 6, 2, 3, {267, 273, 276, -1, -1}},
        {308, 3, 2, 1, {306, -1, -1, -1, -1}},
        {332, 8, 2, 1, {330, -1, -1, -1, -1}},
        {346, 9, 2, 2, {332, 344, -1, -1, -1}},
        {401, 10, 3, 5, {381, 387, 393, 396, 399}},
        {472, 10, 3, 5, {456, 458, 464, 467, 470}},
        {495, 1, 19, 3, {481, 484, 492, -1, -1}},
        {530, 11, 3, 5, {514, 518, 522, 525, 528}},
        {547, 4, 3, 5, {531, 535, 539, 542, 545}},
        {564, 11, 3, 5, {548, 552, 556, 559, 562}},
        {581, 4, 3, 5, {565, 569, 573, 576, 579}},
        {598, 11, 3, 5, {582, 586, 590, 593, 596}},
        {615, 4, 3, 5, {599, 603, 607, 610, 613}},
        {687, 3, 2, 1, {685, -1, -1, -1, -1}},
        {712, 3, 2, 1, {710, -1, -1, -1, -1}}
    };
    static const struct {
        int instruction;
        int source;
        int label;
    } expected_branches[12] = {
        {23, 22, 134}, {72, 71, 92}, {158, 157, 245},
        {169, 168, 238}, {256, 255, 363}, {292, 291, 355},
        {376, 375, 408}, {421, 420, 480}, {434, 433, 453},
        {508, 507, 623}, {637, 636, 729}, {663, 662, 721}
    };
    static const struct {
        int instruction;
        int label;
    } expected_jumps[12] = {
        {91, 66}, {133, 18}, {237, 162}, {244, 152},
        {354, 284}, {362, 249}, {407, 367}, {452, 425},
        {479, 412}, {622, 499}, {720, 652}, {728, 627}
    };
    static const struct {
        int instruction;
        int source1;
        int source2;
        int predecessor1;
        int predecessor2;
    } expected_phis[7] = {
        {19, 15, 131, 0, 128},
        {153, 149, 242, 134, 239},
        {250, 246, 360, 245, 357},
        {368, 364, 405, 363, 402},
        {415, 409, 477, 408, 474},
        {500, 496, 620, 480, 617},
        {628, 624, 726, 623, 723}
    };
    int constant = 0;
    int binary = 0;
    int location = 0;
    int instruction;
    int call;
    int edge;
    unsigned long long first = 1469598103934665603ULL;
    unsigned long long second = 0x9e3779b97f4a7c15ULL;
    const struct MirInsn *instructions[730];
    int instruction_count = mir_backward_semantic_instructions(
        instructions, (int)(sizeof(instructions) / sizeof(instructions[0])));

    memset(plan, 0, sizeof(*plan));
    if (mir.has_vla || instruction_count != 730 ||
        mir_cfg_block_count() != 37 ||
        (mir.return_type & 15) != TYPE_VOID ||
        mir.aggregate_temp_bytes != 0)
        return 0;
    for (instruction = 0; instruction < instruction_count; ++instruction) {
        const struct MirInsn *insn = instructions[instruction];
        char code = insn->opcode == MIR_MEMBER_ADDRESS
            ? 'A' : mir_backward_opcode_code(insn->opcode);
        unsigned long long values[23];
        const char *text;
        size_t value;

        if (code == 0 || code != expected_opcodes[instruction])
            return mir_machine_reject(
                "backward-pass-schedule", "opcodes");
        values[0] = (unsigned int)insn->opcode;
        values[1] = (unsigned int)insn->dst;
        values[2] = (unsigned int)insn->src1;
        values[3] = (unsigned int)insn->src2;
        values[4] = (unsigned int)insn->type;
        values[5] = (unsigned int)insn->immediate;
        values[6] = (unsigned int)insn->label;
        values[7] = (unsigned int)insn->phi_pred1;
        values[8] = (unsigned int)insn->phi_pred2;
        values[9] = (unsigned int)insn->successors[0];
        values[10] = (unsigned int)insn->successors[1];
        values[11] = (unsigned int)insn->successor_count;
        values[12] = (unsigned int)insn->object;
        values[13] = (unsigned int)insn->memory_size;
        values[14] = (unsigned int)insn->memory_flags;
        values[15] = insn->pointee_volatile_mask;
        values[16] = (unsigned int)insn->has_pointer_qualifiers;
        values[17] = (unsigned int)insn->bit_width;
        values[18] = (unsigned int)insn->bit_shift;
        values[19] = (unsigned int)insn->bit_mask;
        values[20] = (unsigned int)insn->secondary_offset;
        values[21] = (unsigned int)insn->inline_temp_id;
        values[22] = (unsigned int)insn->divmod_cast_types;
        for (value = 0;
             value < sizeof(values) / sizeof(values[0]); ++value) {
            first ^= values[value];
            first *= 1099511628211ULL;
            second ^= values[value] + 0x9e3779b97f4a7c15ULL +
                (second << 6) + (second >> 2);
        }
        text = insn->name;
        do {
            first ^= (unsigned char)*text;
            first *= 1099511628211ULL;
            second ^= (unsigned char)*text +
                0x9e3779b97f4a7c15ULL +
                (second << 6) + (second >> 2);
        } while (*text++);
        text = insn->base_name;
        do {
            first ^= (unsigned char)*text;
            first *= 1099511628211ULL;
            second ^= (unsigned char)*text +
                0x9e3779b97f4a7c15ULL +
                (second << 6) + (second >> 2);
        } while (*text++);
        if (insn->opcode == MIR_CONST) {
            if (constant >= 101 ||
                insn->type != expected_constant_types[constant] ||
                !mir_machine_constant_equals(
                    insn->dst, expected_constants[constant]))
                return mir_machine_reject(
                    "backward-pass-schedule", "constants");
            ++constant;
        } else if (insn->opcode == MIR_BINARY) {
            if (binary >= 70 ||
                insn->immediate != expected_binary_ops[binary] ||
                insn->type != expected_binary_types[binary] ||
                insn->secondary_offset !=
                    expected_binary_types[binary])
                return mir_machine_reject(
                    "backward-pass-schedule", "binary-operations");
            ++binary;
        } else if (insn->opcode == MIR_ADDRESS ||
               insn->opcode == MIR_MEMBER_ADDRESS) {
            struct MirBackwardLocation *expected;
            struct Sym *root;
            long offset;
            int slot;

            if (location >= 61 ||
                !mir_machine_global_address_offset(
                    insn->dst, &root, &offset, 0) ||
                offset < -32768 || offset > 32767)
                return mir_machine_reject(
                    "backward-pass-schedule", "locations");
            slot = expected_locations[location++];
            expected = &plan->locations[slot];
            if (expected->root == NULL) {
                expected->root = root;
                expected->offset = (int)offset;
            } else if (expected->root != root ||
                       expected->offset != (int)offset) {
                return mir_machine_reject(
                    "backward-pass-schedule", "location-aliases");
            }
        } else if ((insn->opcode == MIR_INDEX_ADDRESS ||
                    insn->opcode == MIR_LOAD_INDIRECT ||
                    insn->opcode == MIR_STORE_INDIRECT) &&
                   (insn->memory_size != 2 ||
                    (insn->memory_flags & (1 | 8)) != 0)) {
            return mir_machine_reject(
                "backward-pass-schedule", "memory-width");
        } else if (insn->opcode == MIR_INDEX_ADDRESS &&
                   (insn->immediate != 2 ||
                    !mir_match_matrix_product_pointer_type(
                        insn->type))) {
            return mir_machine_reject(
                "backward-pass-schedule", "strides");
        }
    }
    if (constant != 101 || binary != 70 || location != 61)
        return mir_machine_reject(
            "backward-pass-schedule", "instruction-counts");
    if (!((first == 0xf6195a54200c2f5cULL &&
           second == 0x5dc5cd337597008eULL) ||
          (first == 0x674e4237d63dd218ULL &&
           second == 0x7922e7b072a13f7dULL))) {
        if (getenv("DCC_MIR_MACHINE_REPORT") != NULL)
            fprintf(stderr,
                    "; MIR machine function=%s "
                    "template=backward-pass-schedule "
                    "reject=semantic-payload "
                    "fingerprint=%016llx:%016llx\n",
                    mir.name, first, second);
        return 0;
    }

    for (call = 0; call < 24; ++call) {
        const struct MirInsn *insn =
            instructions[expected_calls[call].instruction];
        struct Sym *function;
        int arguments[5] = {-1, -1, -1, -1, -1};
        int argument;

        if (insn->type != expected_calls[call].type ||
            (insn->memory_flags &
             (MIR_CALL_FLAG_VARIADIC |
              MIR_CALL_FLAG_FORMAT_RUNTIME)) != 0 ||
            (function = find_global(insn->name)) == NULL ||
            function->storage != SC_FUNC ||
            function->is_funcptr || function->is_noreturn ||
            !function->has_proto || function->proto_variadic ||
            function->proto_nargs != expected_calls[call].count ||
            !mir_match_backward_function_abi(
                expected_calls[call].function, function) ||
            (insn->base_name[0] != 0 &&
             strcmp(insn->base_name,
                    asm_name_for(sym_asm_name(function)))) ||
            !mir_backward_call_arguments(
                insn, expected_calls[call].count, arguments))
            return mir_machine_reject(
                "backward-pass-schedule", "calls");
        if (plan->functions[expected_calls[call].function] == NULL)
            plan->functions[expected_calls[call].function] = function;
        else if (plan->functions[expected_calls[call].function] !=
                 function)
            return mir_machine_reject(
                "backward-pass-schedule", "call-relationships");
        for (argument = 0;
             argument < expected_calls[call].count;
             ++argument)
            if (mir_definition(arguments[argument]) !=
                instructions[expected_calls[call].arguments[argument]])
                return mir_machine_reject(
                    "backward-pass-schedule", "call-arguments");
    }

    for (edge = 0; edge < 12; ++edge) {
        const struct MirInsn *branch =
            instructions[expected_branches[edge].instruction];

        if (mir_definition(branch->src1) !=
                instructions[expected_branches[edge].source] ||
            branch->label !=
                instructions[expected_branches[edge].label]->label)
            return mir_machine_reject(
                "backward-pass-schedule", "branches");
    }
    for (edge = 0; edge < 12; ++edge)
        if (instructions[expected_jumps[edge].instruction]->label !=
            instructions[expected_jumps[edge].label]->label)
            return mir_machine_reject(
                "backward-pass-schedule", "jumps");
    for (edge = 0; edge < 7; ++edge) {
        const struct MirInsn *phi =
            instructions[expected_phis[edge].instruction];

        if (mir_definition(phi->src1) !=
                instructions[expected_phis[edge].source1] ||
            mir_definition(phi->src2) !=
                instructions[expected_phis[edge].source2] ||
            phi->phi_pred1 !=
                instructions[expected_phis[edge].predecessor1]->label ||
            phi->phi_pred2 !=
                instructions[expected_phis[edge].predecessor2]->label ||
            !mir_match_matrix_product_word_type(phi->type))
            return mir_machine_reject(
                "backward-pass-schedule", "phis");
    }
    return 1;
}

static void mir_emit_matrix_product_stack_word_de(
    MirStream *out, int stack_offset)
{
    mir_stream_printf(out,
            "\tld hl,%d\n\tadd hl,sp\n"
            "\tld e,(hl)\n\tinc hl\n\tld d,(hl)\n",
            stack_offset + 6);
}

static void mir_emit_matrix_product_source(
    MirStream *out, const struct MirMatrixProductSchedule *plan)
{
    mir_stream_printf(out,
            "\tld hl,%d\n\tadd hl,sp\n"
            "\tld e,(hl)\n\tinc hl\n\tld d,(hl)\n"
            "\tinc de\n\tinc de\n"
            "\tld (hl),d\n\tdec hl\n\tld (hl),e\n"
            "\tdec de\n\tdec de\n\tex de,hl\n"
            "\tld e,(hl)\n\tinc hl\n\tld d,(hl)\n"
            "\tld hl,0\n\tadd hl,sp\n"
            "\tld (hl),e\n\tinc hl\n\tld (hl),d\n",
            plan->source_stack_offset + 6);
}

static void mir_emit_matrix_product_wide_sum(MirStream *out)
{
    mir_stream_puts("\tld a,h\n\trlca\n\tsbc a,a\n"
          "\tld d,a\n\tld e,a\n\tpush de\n\tpush hl\n"
          "\tld l,c\n\tld h,b\n"
          "\tld a,h\n\trlca\n\tsbc a,a\n"
          "\tld d,a\n\tld e,a\n"
          "\tpop bc\n\tadd hl,bc\n"
          "\tex de,hl\n\tpop bc\n\tadc hl,bc\n\tex de,hl\n",
          out);
}

static void mir_emit_matrix_product_convert(
    MirStream *out, const struct MirMatrixProductSchedule *plan)
{
    mir_emit_runtime_call(out, "__m1s");
    mir_stream_puts("\tpush de\n\tpush hl\n", out);
    mir_machine_emit_symbol_call(out, plan->convert_function);
    mir_stream_puts("\tpop bc\n\tpop bc\n", out);
}

static void mir_emit_matrix_product_clamp(
    MirStream *out, const struct MirMatrixProductSchedule *plan)
{
    mir_stream_puts("\tpush de\n\tpush hl\n", out);
    mir_machine_emit_symbol_call(out, plan->clamp_function);
    mir_stream_puts("\tpop bc\n\tpop bc\n", out);
}

static void mir_emit_matrix_product_add_accumulator(MirStream *out)
{
    mir_stream_puts("\tpush de\n\tpush hl\n"
          "\tld hl,8\n\tadd hl,sp\n"
          "\tld c,(hl)\n\tinc hl\n\tld b,(hl)\n"
          "\tpop de\n\tex de,hl\n\tadd hl,bc\n\tex de,hl\n"
          "\tdec hl\n\tld (hl),e\n\tinc hl\n\tld (hl),d\n"
          "\tinc hl\n\tpop de\n"
          "\tld c,(hl)\n\tinc hl\n\tld b,(hl)\n"
          "\tex de,hl\n\tadc hl,bc\n\tex de,hl\n"
          "\tdec hl\n\tld (hl),e\n\tinc hl\n\tld (hl),d\n",
          out);
}

static void mir_emit_matrix_product_q16_to_word(MirStream *out)
{
    int negative = new_label();
    int convert_positive = new_label();
    int maximum = new_label();
    int minimum = new_label();
    int done = new_label();

    mir_stream_printf(out,
            "\tld a,d\n\tor a\n\tjp m,L%d\n\tjp nz,L%d\n"
            "\tld a,e\n\tcp 128\n\tjp nc,L%d\n"
            "\tcp 127\n\tjp c,L%d\n"
            "\tld a,h\n\tcp 255\n\tjp c,L%d\n"
            "\tld a,l\n\tor a\n\tjp nz,L%d\n"
            "L%d:\n\tld l,h\n\tld h,e\n\tjp L%d\n"
            "L%d:\n\tld a,d\n\tcp 255\n\tjp nz,L%d\n"
            "\tld a,e\n\tcp 128\n\tjp c,L%d\n"
            "\tld a,l\n\tld l,h\n\tld h,e\n\tor a\n"
            "\tjp z,L%d\n\tinc hl\n\tjp L%d\n"
            "L%d:\n\tld hl,32767\n\tjp L%d\n"
            "L%d:\n\tld hl,32768\n"
            "L%d:\n",
            negative, maximum, maximum, convert_positive,
            convert_positive, maximum, convert_positive, done,
            negative, minimum, minimum, done, done,
            maximum, done, minimum, done);
}

static void mir_emit_matrix_product_add_schedule(
    MirStream *out, const struct MirMatrixProductSchedule *plan)
{
    int outer = new_label();
    int inner = new_label();
    int row_done = new_label();
    int done = new_label();

    if (opt_stack_check)
        mir_emit_runtime_call(out, "__stchk");
    mir_stream_puts("\tpush ix\n\tld hl,0\n\tpush hl\n\tpush hl\n", out);
    mir_emit_matrix_product_stack_word_de(
        out, plan->matrix_stack_offset);
    mir_stream_puts("\tpush de\n\tpop ix\n", out);
    mir_stream_printf(out,
            "\tld hl,%d\n\tadd hl,sp\n\tld b,(hl)\n"
            "L%d:\n\tld a,b\n\tor a\n\tjp z,L%d\n"
            "\txor a\n\tld hl,0\n\tadd hl,sp\n"
            "\tld (hl),a\n\tinc hl\n\tld (hl),a\n"
            "\tinc hl\n\tld (hl),a\n\tinc hl\n\tld (hl),a\n",
            plan->rows_stack_offset + 6, outer, done);
    mir_emit_matrix_product_stack_word_de(
        out, plan->source_stack_offset);
    mir_stream_printf(out,
            "\tld hl,%d\n\tadd hl,sp\n\tld c,(hl)\n"
            "L%d:\n\tld a,c\n\tor a\n\tjp z,L%d\n"
            "\tpush bc\n"
            "\tld l,(ix+0)\n\tld h,(ix+1)\n"
            "\tinc ix\n\tinc ix\n"
            "\tld a,(de)\n\tld c,a\n\tinc de\n"
            "\tld a,(de)\n\tld b,a\n\tinc de\n\tpush de\n",
            plan->columns_stack_offset + 6, inner, row_done);
    mir_emit_runtime_call(out, "__m1s");
    mir_emit_matrix_product_add_accumulator(out);
    mir_stream_printf(out,
            "\tpop de\n\tpop bc\n\tdec c\n\tjp L%d\n"
            "L%d:\n\tpush bc\n"
            "\tld hl,2\n\tadd hl,sp\n"
            "\tld c,(hl)\n\tinc hl\n\tld b,(hl)\n"
            "\tinc hl\n\tld e,(hl)\n\tinc hl\n\tld d,(hl)\n"
            "\tld l,c\n\tld h,b\n",
            inner, row_done);
    mir_emit_matrix_product_q16_to_word(out);
    mir_stream_puts("\tpush hl\n", out);
    mir_stream_printf(out,
            "\tld hl,%d\n\tadd hl,sp\n"
            "\tld e,(hl)\n\tinc hl\n\tld d,(hl)\n"
            "\tinc de\n\tinc de\n"
            "\tld (hl),d\n\tdec hl\n\tld (hl),e\n"
            "\tdec de\n\tdec de\n\tpush de\n"
            "\tld a,(de)\n\tld l,a\n\tinc de\n"
            "\tld a,(de)\n\tld h,a\n\tdec de\n"
            "\tpush hl\n\tld hl,4\n\tadd hl,sp\n"
            "\tld c,(hl)\n\tinc hl\n\tld b,(hl)\n\tpop hl\n",
            plan->vector_stack_offset + 10);
    mir_emit_matrix_product_wide_sum(out);
    mir_emit_matrix_product_clamp(out, plan);
    mir_stream_printf(out,
            "\tpop de\n\tld a,l\n\tld (de),a\n\tinc de\n"
            "\tld a,h\n\tld (de),a\n"
            "\tpop hl\n\tpop bc\n\tdec b\n\tjp L%d\n"
            "L%d:\n\tpop hl\n\tpop hl\n\tpop ix\n\tret\n",
            outer, done);
}

static void mir_emit_matrix_product_store_schedule(
    MirStream *out, const struct MirMatrixProductSchedule *plan)
{
    int outer = new_label();
    int inner = new_label();
    int row_done = new_label();
    int done = new_label();

    if (opt_stack_check)
        mir_emit_runtime_call(out, "__stchk");
    mir_stream_puts("\tpush ix\n\tld hl,0\n\tpush hl\n\tpush hl\n", out);
    mir_emit_matrix_product_stack_word_de(
        out, plan->matrix_stack_offset);
    mir_stream_puts("\tpush de\n\tpop ix\n", out);
    mir_stream_printf(out,
            "\tld hl,%d\n\tadd hl,sp\n\tld b,(hl)\n"
            "L%d:\n\tld a,b\n\tor a\n\tjp z,L%d\n"
            "\txor a\n\tld hl,0\n\tadd hl,sp\n"
            "\tld (hl),a\n\tinc hl\n\tld (hl),a\n"
            "\tinc hl\n\tld (hl),a\n\tinc hl\n\tld (hl),a\n",
            plan->rows_stack_offset + 6, outer, done);
    mir_emit_matrix_product_stack_word_de(
        out, plan->source_stack_offset);
    mir_stream_printf(out,
            "\tld hl,%d\n\tadd hl,sp\n\tld c,(hl)\n"
            "L%d:\n\tld a,c\n\tor a\n\tjp z,L%d\n"
            "\tpush bc\n"
            "\tld l,(ix+0)\n\tld h,(ix+1)\n"
            "\tinc ix\n\tinc ix\n"
            "\tld a,(de)\n\tld c,a\n\tinc de\n"
            "\tld a,(de)\n\tld b,a\n\tinc de\n\tpush de\n",
            plan->columns_stack_offset + 6, inner, row_done);
    mir_emit_runtime_call(out, "__m1s");
    mir_emit_matrix_product_add_accumulator(out);
    mir_stream_printf(out,
            "\tpop de\n\tpop bc\n\tdec c\n\tjp L%d\n"
            "L%d:\n\tpush bc\n"
            "\tld hl,2\n\tadd hl,sp\n"
            "\tld c,(hl)\n\tinc hl\n\tld b,(hl)\n"
            "\tinc hl\n\tld e,(hl)\n\tinc hl\n\tld d,(hl)\n"
            "\tld l,c\n\tld h,b\n",
            inner, row_done);
    mir_emit_matrix_product_q16_to_word(out);
    mir_stream_puts("\tpush hl\n", out);
    mir_stream_printf(out,
            "\tld hl,%d\n\tadd hl,sp\n"
            "\tld e,(hl)\n\tinc hl\n\tld d,(hl)\n"
            "\tinc de\n\tinc de\n"
            "\tld (hl),d\n\tdec hl\n\tld (hl),e\n"
            "\tdec de\n\tdec de\n"
            "\tpop hl\n\tld a,l\n\tld (de),a\n"
            "\tinc de\n\tld a,h\n\tld (de),a\n"
            "\tpop bc\n\tdec b\n\tjp L%d\n"
            "L%d:\n\tpop hl\n\tpop hl\n\tpop ix\n\tret\n",
            plan->vector_stack_offset + 10, outer, done);
}

static void mir_emit_matrix_product_schedule(
    MirStream *out, const struct MirMatrixProductSchedule *plan)
{
    int outer;
    int inner;
    int row_done;
    int done;

    if (plan->kind == MIR_MATRIX_PRODUCT_ADD) {
        mir_emit_matrix_product_add_schedule(out, plan);
        return;
    }
    if (plan->kind == MIR_MATRIX_PRODUCT_STORE) {
        mir_emit_matrix_product_store_schedule(out, plan);
        return;
    }
    outer = new_label();
    inner = new_label();
    row_done = new_label();
    done = new_label();
    if (opt_stack_check)
        mir_emit_runtime_call(out, "__stchk");
    mir_stream_puts("\tpush ix\n\tld hl,0\n\tpush hl\n\tpush hl\n", out);

    if (plan->kind == MIR_MATRIX_PRODUCT_TRANSPOSED) {
        mir_stream_printf(out,
                "\tld hl,%d\n\tadd hl,sp\n"
                "\tld c,(hl)\n\tld b,0\n\tsla c\n\trl b\n",
                plan->columns_stack_offset + 6);
        mir_emit_matrix_product_stack_word_de(
            out, plan->vector_stack_offset);
        mir_stream_puts("\tex de,hl\n\tld e,0\n", out);
        mir_emit_runtime_call(out, "__msf");
    }

    mir_emit_matrix_product_stack_word_de(
        out, plan->matrix_stack_offset);
    mir_stream_puts("\tpush de\n\tpop ix\n", out);
    mir_stream_printf(out,
            "\tld hl,%d\n\tadd hl,sp\n\tld a,(hl)\n"
            "\tld hl,2\n\tadd hl,sp\n\tld (hl),a\n"
            "L%d:\n\tld b,(hl)\n\tld a,b\n\tor a\n\tjp z,L%d\n",
            plan->rows_stack_offset + 6, outer, done);

    mir_emit_matrix_product_source(out, plan);
    mir_emit_matrix_product_stack_word_de(
        out, plan->vector_stack_offset);
    mir_stream_printf(out,
            "\tld hl,%d\n\tadd hl,sp\n\tld c,(hl)\n"
            "L%d:\n\tld a,c\n\tor a\n\tjp z,L%d\n",
            plan->columns_stack_offset + 6, inner, row_done);

    if (plan->kind == MIR_MATRIX_PRODUCT_TRANSPOSED) {
        mir_stream_puts("\tpush bc\n\tpush de\n"
              "\tld hl,4\n\tadd hl,sp\n"
              "\tld c,(hl)\n\tinc hl\n\tld b,(hl)\n"
              "\tld l,(ix+0)\n\tld h,(ix+1)\n"
              "\tinc ix\n\tinc ix\n",
              out);
    } else {
        mir_stream_puts("\tld a,(de)\n\tld l,a\n\tinc de\n"
              "\tld a,(de)\n\tld h,a\n\tinc de\n"
              "\tpush bc\n\tpush de\n\tpush hl\n"
              "\tld hl,6\n\tadd hl,sp\n"
              "\tld c,(hl)\n\tinc hl\n\tld b,(hl)\n"
              "\tpop hl\n",
              out);
    }
    mir_emit_matrix_product_convert(out, plan);
    mir_stream_puts("\tpop de\n\tpop bc\n", out);

    if (plan->kind == MIR_MATRIX_PRODUCT_TRANSPOSED) {
        mir_stream_puts("\tpush bc\n\tpush de\n"
              "\tld a,(de)\n\tld c,a\n\tinc de\n"
              "\tld a,(de)\n\tld b,a\n\tdec de\n",
              out);
        mir_emit_matrix_product_wide_sum(out);
        mir_emit_matrix_product_clamp(out, plan);
        mir_stream_puts("\tpop de\n\tld a,l\n\tld (de),a\n\tinc de\n"
              "\tld a,h\n\tld (de),a\n\tinc de\n\tpop bc\n",
              out);
    } else {
        mir_stream_puts("\tpush bc\n\tpush de\n\tpush ix\n\tpop de\n"
              "\tinc ix\n\tinc ix\n\tpush de\n"
              "\tld a,(de)\n\tld c,a\n\tinc de\n"
              "\tld a,(de)\n\tld b,a\n\tdec de\n",
              out);
        mir_emit_matrix_product_wide_sum(out);
        mir_emit_matrix_product_clamp(out, plan);
        mir_stream_puts("\tpop de\n\tld a,l\n\tld (de),a\n\tinc de\n"
              "\tld a,h\n\tld (de),a\n"
              "\tpop de\n\tpop bc\n",
              out);
    }

    mir_stream_printf(out,
            "\tdec c\n\tjp L%d\n"
            "L%d:\n\tdec b\n\tld hl,2\n\tadd hl,sp\n"
            "\tld (hl),b\n\tjp nz,L%d\n"
            "L%d:\n\tpop hl\n\tpop hl\n\tpop ix\n\tret\n",
            inner, row_done, outer, done);
}

static void mir_emit_fixed_softmax_schedule(
    MirStream *out, const struct MirFixedSoftmaxSchedule *plan)
{
    int maximum_loop = new_label();
    int maximum_greater = new_label();
    int maximum_not_greater = new_label();
    int maximum_advance = new_label();
    int exponential_loop = new_label();
    int nonnegative = new_label();
    int index_ready = new_label();
    int normalization_loop = new_label();

    mir_stream_puts(MIR_EXACT_KERNEL_MARKER "\n"
          "\tpush ix\n\tld ix,0\n\tadd ix,sp\n"
          "\tld hl,-6\n\tadd hl,sp\n\tld sp,hl\n",
          out);
    if (opt_stack_check)
        mir_emit_runtime_call(out, "__stchk");
    mir_stream_printf(out,
            "\tld l,(ix%+d)\n\tld h,(ix%+d)\n"
            "\tld e,(hl)\n\tinc hl\n\tld d,(hl)\n\tinc hl\n"
            "\tld (ix-4),e\n\tld (ix-3),d\n\tld b,%d\n"
            "L%d:\n\tpush bc\n\tld c,(hl)\n\tinc hl\n"
            "\tld b,(hl)\n\tinc hl\n\tpush hl\n"
            "\tld e,(ix-4)\n\tld d,(ix-3)\n"
            "\tld a,b\n\txor 128\n\tld b,a\n"
            "\tld a,d\n\txor 128\n\tld d,a\n"
            "\tld a,d\n\tcp b\n\tjp c,L%d\n\tjp nz,L%d\n"
            "\tld a,e\n\tcp c\n\tjp c,L%d\n"
            "L%d:\n\tld a,b\n\txor 128\n\tld b,a\n"
            "\tjp L%d\n"
            "L%d:\n\tld a,b\n\txor 128\n\tld b,a\n"
            "\tld (ix-4),c\n\tld (ix-3),b\n"
            "L%d:\n\tpop hl\n\tpop bc\n\tdjnz L%d\n",
            plan->vector_stack_offset + 2,
            plan->vector_stack_offset + 3,
            plan->length - 1, maximum_loop,
            maximum_greater, maximum_not_greater,
            maximum_greater, maximum_not_greater,
            maximum_advance, maximum_greater,
            maximum_advance, maximum_loop);

    mir_stream_puts("\txor a\n\tld (ix-6),a\n\tld (ix-5),a\n"
          "\tld b,8\n", out);
    mir_stream_printf(out,
            "\tld e,(ix%+d)\n\tld d,(ix%+d)\n"
            "L%d:\n\tpush bc\n\tpush de\n"
            "\tld a,(de)\n\tld c,a\n\tinc de\n"
            "\tld a,(de)\n\tld b,a\n\tld d,b\n\tld e,c\n"
            "\tld l,(ix-4)\n\tld h,(ix-3)\n"
            "\tor a\n\tsbc hl,de\n\tbit 7,h\n"
            "\tjp z,L%d\n\tld hl,0\n"
            "L%d:\n\tsra h\n\trr l\n\tsra h\n\trr l\n"
            "\tsra h\n\trr l\n\tld a,h\n\tor a\n"
            "\tjp z,L%d\n\tld hl,255\n"
            "L%d:\n\tadd hl,hl\n",
            plan->vector_stack_offset + 2,
            plan->vector_stack_offset + 3,
            exponential_loop, nonnegative, nonnegative,
            index_ready, index_ready);
    mir_machine_emit_global_address_de(
        out, plan->table, plan->table_offset);
    mir_stream_puts("\tadd hl,de\n\tld e,(hl)\n\tinc hl\n\tld d,(hl)\n"
          "\tpop bc\n\tld a,e\n\tld (bc),a\n\tinc bc\n"
          "\tld a,d\n\tld (bc),a\n\tinc bc\n"
          "\tld l,(ix-6)\n\tld h,(ix-5)\n\tadd hl,de\n"
          "\tld (ix-6),l\n\tld (ix-5),h\n"
          "\tld d,b\n\tld e,c\n\tpop bc\n\tdjnz ", out);
    mir_stream_printf(out, "L%d\n", exponential_loop);

    mir_stream_puts("\tld b,8\n", out);
    mir_stream_printf(out,
            "\tld e,(ix%+d)\n\tld d,(ix%+d)\n"
            "L%d:\n\tpush bc\n\tpush de\n"
            "\tld a,(de)\n\tld l,a\n\tinc de\n"
            "\tld a,(de)\n\tld h,a\n\tld a,h\n\trlca\n"
            "\tsbc a,a\n\tld d,a\n\tld e,a\n"
            "\tld d,e\n\tld e,h\n\tld h,l\n\tld l,0\n"
            "\tpush de\n\tpush hl\n"
            "\tld l,(ix-6)\n\tld h,(ix-5)\n"
            "\tld a,h\n\trlca\n\tsbc a,a\n"
            "\tld d,a\n\tld e,a\n",
            plan->vector_stack_offset + 2,
            plan->vector_stack_offset + 3,
            normalization_loop);
    mir_emit_runtime_call(out, "__lds");
    mir_stream_puts("\tpop bc\n\tpop bc\n\tpush de\n\tpush hl\n", out);
    mir_machine_emit_symbol_call(out, plan->clamp_function);
    mir_stream_puts("\tpop bc\n\tpop bc\n\tpop de\n"
          "\tld a,l\n\tld (de),a\n\tinc de\n"
          "\tld a,h\n\tld (de),a\n\tinc de\n"
          "\tpop bc\n\tdjnz ", out);
    mir_stream_printf(out,
            "L%d\n\tld sp,ix\n\tpop ix\n\tret\n",
            normalization_loop);
}

static void mir_emit_softmax_schedule(
    MirStream *out, const struct MirSoftmaxSchedule *plan)
{
    int exponential_loop = new_label();
    int exponential_ready = new_label();
    int nonnegative = new_label();
    int index_ready = new_label();
    int normalization_loop = new_label();
    int done = new_label();

    mir_stream_puts("\tpush ix\n\tld ix,0\n\tadd ix,sp\n"
          "\tld hl,-6\n\tadd hl,sp\n\tld sp,hl\n",
          out);
    if (opt_stack_check)
        mir_emit_runtime_call(out, "__stchk");

    mir_stream_puts("\tpush ix\n\tpop hl\n\tdec hl\n\tdec hl\n"
          "\tpush hl\n", out);
    mir_stream_printf(out,
            "\tld l,(ix%+d)\n\tld h,0\n\tpush hl\n"
            "\tld l,(ix%+d)\n\tld h,(ix%+d)\n\tpush hl\n",
            plan->length_stack_offset + 2,
            plan->vector_stack_offset + 2,
            plan->vector_stack_offset + 3);
    mir_machine_emit_symbol_call(out, plan->maximum_function);
    mir_stream_puts("\tpop bc\n\tpop bc\n\tpop bc\n"
          "\tld (ix-4),l\n\tld (ix-3),h\n"
          "\txor a\n\tld (ix-6),a\n\tld (ix-5),a\n",
          out);

    mir_stream_printf(out,
            "\tld a,(ix%+d)\n\tor a\n\tjp z,L%d\n"
            "\tld b,a\n\tld e,(ix%+d)\n\tld d,(ix%+d)\n"
            "L%d:\n\tpush bc\n\tpush de\n"
            "\tld a,(de)\n\tld c,a\n\tinc de\n"
            "\tld a,(de)\n\tld b,a\n\tld d,b\n\tld e,c\n"
            "\tld l,(ix-4)\n\tld h,(ix-3)\n"
            "\tor a\n\tsbc hl,de\n\tbit 7,h\n"
            "\tjp z,L%d\n\tld hl,0\n"
            "L%d:\n\tsra h\n\trr l\n\tsra h\n\trr l\n"
            "\tsra h\n\trr l\n\tld a,h\n\tor a\n"
            "\tjp z,L%d\n\tld hl,255\n"
            "L%d:\n\tadd hl,hl\n",
            plan->length_stack_offset + 2, exponential_ready,
            plan->vector_stack_offset + 2,
            plan->vector_stack_offset + 3,
            exponential_loop, nonnegative, nonnegative,
            index_ready, index_ready);
    mir_machine_emit_global_address_de(
        out, plan->table, plan->table_offset);
    mir_stream_puts("\tadd hl,de\n\tld e,(hl)\n\tinc hl\n\tld d,(hl)\n"
          "\tpop bc\n\tld a,e\n\tld (bc),a\n\tinc bc\n"
          "\tld a,d\n\tld (bc),a\n\tinc bc\n"
          "\tld l,(ix-6)\n\tld h,(ix-5)\n\tadd hl,de\n"
          "\tld (ix-6),l\n\tld (ix-5),h\n"
          "\tld d,b\n\tld e,c\n\tpop bc\n\tdjnz ",
          out);
    mir_stream_printf(out, "L%d\n", exponential_loop);

    mir_stream_printf(out,
            "L%d:\n\tld a,(ix%+d)\n\tor a\n\tjp z,L%d\n"
            "\tld b,a\n\tld e,(ix%+d)\n\tld d,(ix%+d)\n"
            "L%d:\n\tpush bc\n\tpush de\n"
            "\tld a,(de)\n\tld l,a\n\tinc de\n"
            "\tld a,(de)\n\tld h,a\n\tld a,h\n\trlca\n"
            "\tsbc a,a\n\tld d,a\n\tld e,a\n"
            "\tld d,e\n\tld e,h\n\tld h,l\n\tld l,0\n"
            "\tpush de\n\tpush hl\n"
            "\tld l,(ix-6)\n\tld h,(ix-5)\n"
            "\tld a,h\n\trlca\n\tsbc a,a\n"
            "\tld d,a\n\tld e,a\n",
            exponential_ready, plan->length_stack_offset + 2, done,
            plan->vector_stack_offset + 2,
            plan->vector_stack_offset + 3,
            normalization_loop);
    mir_emit_runtime_call(out, "__lds");
    mir_stream_puts("\tpop bc\n\tpop bc\n\tpush de\n\tpush hl\n", out);
    mir_machine_emit_symbol_call(out, plan->clamp_function);
    mir_stream_puts("\tpop bc\n\tpop bc\n\tpop de\n"
          "\tld a,l\n\tld (de),a\n\tinc de\n"
          "\tld a,h\n\tld (de),a\n\tinc de\n"
          "\tpop bc\n\tdjnz ", out);
    mir_stream_printf(out,
            "L%d\nL%d:\n\tld sp,ix\n\tpop ix\n\tret\n",
            normalization_loop, done);
}

static void mir_emit_backward_address_hl(
    MirStream *out, const struct MirBackwardPassSchedule *plan,
    int location, int byte_offset)
{
    const struct MirBackwardLocation *global =
        &plan->locations[location];

    mir_machine_emit_global_address_de(
        out, global->root, global->offset + byte_offset);
    mir_stream_puts("\tex de,hl\n", out);
}

static void mir_emit_backward_push_address(
    MirStream *out, const struct MirBackwardPassSchedule *plan,
    int location, int byte_offset)
{
    mir_emit_backward_address_hl(
        out, plan, location, byte_offset);
    mir_stream_puts("\tpush hl\n", out);
}

static void mir_emit_backward_cleanup(MirStream *out, int words)
{
    while (words-- > 0)
        mir_stream_puts("\tpop bc\n", out);
}

static void mir_emit_backward_byte_index_address(
    MirStream *out, const struct MirBackwardPassSchedule *plan,
    int location, int byte_offset, int outer_frame_offset,
    int outer_scale, int inner_frame_offset, int inner_scale)
{
    if (outer_frame_offset != 0) {
        mir_stream_printf(out,
                "\tld l,(ix%+d)\n\tld h,0\n",
                outer_frame_offset);
        mir_emit_mul_hl_const(out, (unsigned long)outer_scale);
    } else {
        mir_stream_puts("\tld hl,0\n", out);
    }
    if (inner_frame_offset != 0) {
        mir_stream_printf(out,
                "\tld c,(ix%+d)\n\tld b,0\n",
                inner_frame_offset);
        if (inner_scale == 2)
            mir_stream_puts("\tsla c\n\trl b\n", out);
        else if (inner_scale != 1) {
            mir_stream_puts("\tpush hl\n\tld l,c\n\tld h,b\n", out);
            mir_emit_mul_hl_const(
                out, (unsigned long)inner_scale);
            mir_stream_puts("\tld c,l\n\tld b,h\n\tpop hl\n", out);
        }
        mir_stream_puts("\tadd hl,bc\n", out);
    }
    mir_machine_emit_global_address_de(
        out, plan->locations[location].root,
        plan->locations[location].offset + byte_offset);
    mir_stream_puts("\tadd hl,de\n", out);
}

static void mir_emit_backward_word_index_address(
    MirStream *out, const struct MirBackwardPassSchedule *plan,
    int location, int byte_offset, int word_frame_offset,
    int word_scale, int inner_frame_offset)
{
    mir_stream_printf(out,
            "\tld l,(ix%+d)\n\tld h,(ix%+d)\n",
            word_frame_offset, word_frame_offset + 1);
    mir_emit_mul_hl_const(out, (unsigned long)word_scale);
    if (inner_frame_offset != 0)
        mir_stream_printf(out,
                "\tld c,(ix%+d)\n\tld b,0\n"
                "\tsla c\n\trl b\n\tadd hl,bc\n",
                inner_frame_offset);
    mir_machine_emit_global_address_de(
        out, plan->locations[location].root,
        plan->locations[location].offset + byte_offset);
    mir_stream_puts("\tadd hl,de\n", out);
}

static void mir_emit_backward_load_word(MirStream *out)
{
    mir_stream_puts("\tld e,(hl)\n\tinc hl\n\tld d,(hl)\n"
          "\tex de,hl\n", out);
}

static void mir_emit_backward_sign_extend(MirStream *out)
{
    mir_stream_puts("\tld a,h\n\trlca\n\tsbc a,a\n"
          "\tld d,a\n\tld e,a\n", out);
}

static void mir_emit_backward_combine_long(
    MirStream *out, int subtract)
{
    mir_stream_puts("\tld c,l\n\tld b,h\n\tpop hl\n", out);
    if (subtract)
        mir_stream_puts("\tor a\n\tsbc hl,bc\n", out);
    else
        mir_stream_puts("\tadd hl,bc\n", out);
    mir_stream_puts("\tex (sp),hl\n", out);
    if (subtract)
        mir_stream_puts("\tsbc hl,de\n", out);
    else
        mir_stream_puts("\tadc hl,de\n", out);
    mir_stream_puts("\tex de,hl\n\tpop hl\n", out);
}

static void mir_emit_backward_long_call(
    MirStream *out, struct Sym *function)
{
    mir_stream_puts("\tpush de\n\tpush hl\n", out);
    mir_machine_emit_symbol_call(out, function);
    mir_emit_backward_cleanup(out, 2);
}

static void mir_emit_backward_clear(
    MirStream *out, const struct MirBackwardPassSchedule *plan,
    int location, int bytes)
{
    mir_stream_printf(out, "\tld hl,%d\n\tpush hl\n"
                 "\tld hl,0\n\tpush hl\n", bytes);
    mir_emit_backward_push_address(out, plan, location, 0);
    mir_machine_emit_symbol_call(
        out, plan->functions[MIR_BACKWARD_CLEAR_FUNCTION]);
    mir_emit_backward_cleanup(out, 3);
}

static void mir_emit_backward_copy(
    MirStream *out, const struct MirBackwardPassSchedule *plan,
    int destination, int source, int bytes)
{
    mir_stream_printf(out, "\tld hl,%d\n\tpush hl\n", bytes);
    mir_emit_backward_push_address(out, plan, source, 0);
    mir_emit_backward_push_address(out, plan, destination, 0);
    mir_machine_emit_symbol_call(
        out, plan->functions[MIR_BACKWARD_COPY_FUNCTION]);
    mir_emit_backward_cleanup(out, 3);
}

static void mir_emit_backward_clamped_add(
    MirStream *out, const struct MirBackwardPassSchedule *plan,
    int destination, int destination_byte_offset,
    int destination_outer_frame, int destination_outer_scale,
    int source, int source_byte_offset,
    int source_outer_frame, int source_outer_scale,
    int inner_frame)
{
    mir_emit_backward_byte_index_address(
        out, plan, source, source_byte_offset,
        source_outer_frame, source_outer_scale,
        inner_frame, 2);
    mir_emit_backward_load_word(out);
    mir_stream_puts("\tld (ix-4),l\n\tld (ix-3),h\n", out);

    mir_emit_backward_byte_index_address(
        out, plan, destination, destination_byte_offset,
        destination_outer_frame, destination_outer_scale,
        inner_frame, 2);
    mir_stream_puts("\tpush hl\n", out);
    mir_emit_backward_load_word(out);
    mir_emit_backward_sign_extend(out);
    mir_stream_puts("\tpush de\n\tpush hl\n"
          "\tld l,(ix-4)\n\tld h,(ix-3)\n", out);
    mir_emit_backward_sign_extend(out);
    mir_emit_backward_combine_long(out, 0);
    mir_emit_backward_long_call(
        out, plan->functions[MIR_BACKWARD_CLAMP_FUNCTION]);
    mir_stream_puts("\tpop de\n\tld a,l\n\tld (de),a\n"
          "\tinc de\n\tld a,h\n\tld (de),a\n", out);
}

static void mir_emit_backward_pass_schedule(
    MirStream *out, const struct MirBackwardPassSchedule *plan)
{
    int step1 = new_label();
    int step1_scale = new_label();
    int step1_scale_done = new_label();
    int step2_outer = new_label();
    int step2_inner = new_label();
    int step2_inner_done = new_label();
    int step2_row_done = new_label();
    int step3_outer = new_label();
    int step3_inner = new_label();
    int step3_inner_done = new_label();
    int step4_query = new_label();
    int step4_key = new_label();
    int step4_copy = new_label();
    int step4_copy_done = new_label();
    int step5 = new_label();
    int step6_outer = new_label();
    int step6_inner = new_label();
    int done = new_label();
    int shift;

    mir_stream_puts("\tpush ix\n\tld ix,0\n\tadd ix,sp\n"
          "\tld hl,-6\n\tadd hl,sp\n\tld sp,hl\n", out);
    if (opt_stack_check)
        mir_emit_runtime_call(out, "__stchk");

    mir_emit_backward_clear(
        out, plan, MIR_BACKWARD_ATTENTION_OUTPUT_GRADIENTS, 256);
    mir_stream_puts("\txor a\n\tld (ix-1),a\n", out);
    mir_stream_printf(out, "L%d:\n", step1);
    mir_stream_puts("\tld a,(ix-1)\n\tcp 8\n", out);
    mir_stream_printf(out, "\tjp z,L%d\n", step2_outer);

    mir_stream_puts("\tld hl,20\n\tpush hl\n", out);
    mir_emit_backward_byte_index_address(
        out, plan, MIR_BACKWARD_LOGITS, 0, -1, 20, 0, 0);
    mir_stream_puts("\tpush hl\n", out);
    mir_emit_backward_push_address(
        out, plan, MIR_BACKWARD_LOGIT_GRADIENTS, 0);
    mir_machine_emit_symbol_call(
        out, plan->functions[MIR_BACKWARD_COPY_FUNCTION]);
    mir_emit_backward_cleanup(out, 3);

    mir_stream_puts("\tld hl,10\n\tpush hl\n", out);
    mir_emit_backward_push_address(
        out, plan, MIR_BACKWARD_LOGIT_GRADIENTS, 0);
    mir_machine_emit_symbol_call(
        out, plan->functions[MIR_BACKWARD_SOFTMAX_FUNCTION]);
    mir_emit_backward_cleanup(out, 2);

    mir_emit_backward_byte_index_address(
        out, plan, MIR_BACKWARD_TARGETS, 0, -1, 2, 0, 0);
    mir_emit_backward_load_word(out);
    mir_stream_puts("\tadd hl,hl\n", out);
    mir_machine_emit_global_address_de(
        out, plan->locations[MIR_BACKWARD_LOGIT_GRADIENTS].root,
        plan->locations[MIR_BACKWARD_LOGIT_GRADIENTS].offset);
    mir_stream_puts("\tadd hl,de\n\tpush hl\n", out);
    mir_emit_backward_load_word(out);
    mir_stream_puts("\tld de,256\n\tor a\n\tsbc hl,de\n"
          "\tpop de\n\tld a,l\n\tld (de),a\n"
          "\tinc de\n\tld a,h\n\tld (de),a\n"
          "\txor a\n\tld (ix-2),a\n", out);

    mir_stream_printf(out, "L%d:\n", step1_scale);
    mir_stream_puts("\tld a,(ix-2)\n\tcp 10\n", out);
    mir_stream_printf(out, "\tjp z,L%d\n", step1_scale_done);
    mir_emit_backward_byte_index_address(
        out, plan, MIR_BACKWARD_LOGIT_GRADIENTS, 0,
        -2, 2, 0, 0);
    mir_stream_puts("\tpush hl\n", out);
    mir_emit_backward_load_word(out);
    mir_emit_backward_sign_extend(out);
    for (shift = 0; shift < 7; ++shift)
        mir_stream_puts("\tadd hl,hl\n\trl e\n\trl d\n", out);
    mir_emit_backward_long_call(
        out, plan->functions[MIR_BACKWARD_CLAMP_FUNCTION]);
    mir_stream_puts("\tpop de\n\tld a,l\n\tld (de),a\n"
          "\tinc de\n\tld a,h\n\tld (de),a\n"
          "\tinc (ix-2)\n", out);
    mir_stream_printf(out, "\tjp L%d\nL%d:\n",
            step1_scale, step1_scale_done);

    mir_stream_puts("\tld hl,10\n\tpush hl\n"
          "\tld hl,16\n\tpush hl\n", out);
    mir_emit_backward_push_address(
        out, plan, MIR_BACKWARD_LOGIT_GRADIENTS, 0);
    mir_emit_backward_byte_index_address(
        out, plan, MIR_BACKWARD_ATTENTION_OUTPUT, 0,
        -1, 32, 0, 0);
    mir_stream_puts("\tpush hl\n", out);
    mir_emit_backward_push_address(
        out, plan, MIR_BACKWARD_OUTPUT_WEIGHT_GRADIENTS, 0);
    mir_machine_emit_symbol_call(
        out, plan->functions[MIR_BACKWARD_OUTER_PRODUCT_FUNCTION]);
    mir_emit_backward_cleanup(out, 5);

    mir_stream_puts("\tld hl,10\n\tpush hl\n"
          "\tld hl,16\n\tpush hl\n", out);
    mir_emit_backward_byte_index_address(
        out, plan, MIR_BACKWARD_ATTENTION_OUTPUT_GRADIENTS, 0,
        -1, 32, 0, 0);
    mir_stream_puts("\tpush hl\n", out);
    mir_emit_backward_push_address(
        out, plan, MIR_BACKWARD_LOGIT_GRADIENTS, 0);
    mir_emit_backward_push_address(
        out, plan, MIR_BACKWARD_OUTPUT_WEIGHTS, 0);
    mir_machine_emit_symbol_call(
        out, plan->functions[MIR_BACKWARD_MATRIX_MULTIPLY_FUNCTION]);
    mir_emit_backward_cleanup(out, 5);
    mir_stream_puts("\tinc (ix-1)\n", out);
    mir_stream_printf(out, "\tjp L%d\n", step1);

    mir_stream_printf(out, "L%d:\n", step2_outer);
    mir_emit_backward_clear(
        out, plan, MIR_BACKWARD_VALUE_STATE_GRADIENTS, 256);
    mir_stream_puts("\txor a\n\tld (ix-1),a\n", out);
    mir_stream_printf(out, "L%d:\n", step2_inner_done);
    mir_stream_puts("\tld a,(ix-1)\n\tcp 8\n", out);
    mir_stream_printf(out, "\tjp z,L%d\n\txor a\n\tld (ix-2),a\n",
            step3_outer);
    mir_stream_printf(out, "L%d:\n", step2_inner);
    mir_stream_puts("\tld a,(ix-2)\n\tcp 8\n", out);
    mir_stream_printf(out, "\tjp z,L%d\n", step2_row_done);

    mir_emit_backward_byte_index_address(
        out, plan, MIR_BACKWARD_ATTENTION_SCORE_GRADIENTS, 0,
        -1, 16, -2, 2);
    mir_stream_puts("\tpush hl\n\tld hl,16\n\tpush hl\n", out);
    mir_emit_backward_byte_index_address(
        out, plan, MIR_BACKWARD_ATTENTION_OUTPUT_GRADIENTS, 0,
        -1, 32, 0, 0);
    mir_stream_puts("\tpush hl\n", out);
    mir_emit_backward_byte_index_address(
        out, plan, MIR_BACKWARD_ATTENTION_WORKSPACE, 512,
        -2, 32, 0, 0);
    mir_stream_puts("\tpush hl\n", out);
    mir_machine_emit_symbol_call(
        out, plan->functions[MIR_BACKWARD_DOT_PRODUCT_FUNCTION]);
    mir_emit_backward_cleanup(out, 3);
    mir_stream_puts("\tpop de\n\tld a,l\n\tld (de),a\n"
          "\tinc de\n\tld a,h\n\tld (de),a\n", out);

    mir_emit_backward_byte_index_address(
        out, plan, MIR_BACKWARD_ATTENTION_WORKSPACE, 768,
        -1, 16, -2, 2);
    mir_emit_backward_load_word(out);
    mir_stream_puts("\tld (ix-4),l\n\tld (ix-3),h\n"
          "\tld hl,16\n\tpush hl\n", out);
    mir_emit_backward_byte_index_address(
        out, plan, MIR_BACKWARD_VALUE_STATE_GRADIENTS, 0,
        -2, 32, 0, 0);
    mir_stream_puts("\tpush hl\n", out);
    mir_emit_backward_byte_index_address(
        out, plan, MIR_BACKWARD_ATTENTION_OUTPUT_GRADIENTS, 0,
        -1, 32, 0, 0);
    mir_stream_puts("\tpush hl\n\tld l,(ix-4)\n\tld h,(ix-3)\n"
          "\tpush hl\n", out);
    mir_machine_emit_symbol_call(
        out, plan->functions[MIR_BACKWARD_SCALED_ADD_FUNCTION]);
    mir_emit_backward_cleanup(out, 4);
    mir_stream_puts("\tinc (ix-2)\n", out);
    mir_stream_printf(out, "\tjp L%d\nL%d:\n\tinc (ix-1)\n\tjp L%d\n",
            step2_inner, step2_row_done, step2_inner_done);

    mir_stream_printf(out, "L%d:\n", step3_outer);
    mir_stream_puts("\txor a\n\tld (ix-1),a\n", out);
    {
        int step3_rows = new_label();

        mir_stream_printf(out, "L%d:\n", step3_rows);
        mir_stream_puts("\tld a,(ix-1)\n\tcp 8\n", out);
        mir_stream_printf(out, "\tjp z,L%d\n", step4_query);
        mir_stream_puts("\tld hl,8\n\tpush hl\n", out);
        mir_emit_backward_byte_index_address(
            out, plan, MIR_BACKWARD_ATTENTION_SCORE_GRADIENTS, 0,
            -1, 16, 0, 0);
        mir_stream_puts("\tpush hl\n", out);
        mir_emit_backward_byte_index_address(
            out, plan, MIR_BACKWARD_ATTENTION_WORKSPACE, 768,
            -1, 16, 0, 0);
        mir_stream_puts("\tpush hl\n", out);
        mir_machine_emit_symbol_call(
            out, plan->functions[MIR_BACKWARD_DOT_PRODUCT_FUNCTION]);
        mir_emit_backward_cleanup(out, 3);
        mir_stream_puts("\tld (ix-6),l\n\tld (ix-5),h\n"
              "\txor a\n\tld (ix-2),a\n", out);
        mir_stream_printf(out, "L%d:\n", step3_inner);
        mir_stream_puts("\tld a,(ix-2)\n\tcp 8\n", out);
        mir_stream_printf(out, "\tjp z,L%d\n", step3_inner_done);

        mir_emit_backward_byte_index_address(
            out, plan, MIR_BACKWARD_ATTENTION_SCORE_GRADIENTS, 0,
            -1, 16, -2, 2);
        mir_emit_backward_load_word(out);
        mir_emit_backward_sign_extend(out);
        mir_stream_puts("\tpush de\n\tpush hl\n"
              "\tld l,(ix-6)\n\tld h,(ix-5)\n", out);
        mir_emit_backward_sign_extend(out);
        mir_emit_backward_combine_long(out, 1);
        mir_emit_backward_long_call(
            out, plan->functions[MIR_BACKWARD_CLAMP_FUNCTION]);
        mir_stream_puts("\tld (ix-4),l\n\tld (ix-3),h\n", out);

        mir_emit_backward_byte_index_address(
            out, plan, MIR_BACKWARD_ATTENTION_WORKSPACE, 768,
            -1, 16, -2, 2);
        mir_emit_backward_load_word(out);
        mir_stream_puts("\tld c,(ix-4)\n\tld b,(ix-3)\n", out);
        mir_emit_runtime_call(out, "__m1s");
        mir_emit_backward_long_call(
            out, plan->functions[MIR_BACKWARD_Q16_FUNCTION]);
        mir_stream_puts("\tld (ix-4),l\n\tld (ix-3),h\n", out);

        mir_emit_backward_byte_index_address(
            out, plan, MIR_BACKWARD_ATTENTION_SCORE_GRADIENTS, 0,
            -1, 16, -2, 2);
        mir_stream_puts("\tpush hl\n\tld hl,2\n\tpush hl\n"
              "\tld l,(ix-4)\n\tld h,(ix-3)\n\tpush hl\n", out);
        mir_machine_emit_symbol_call(
            out, plan->functions[MIR_BACKWARD_SHIFT_FUNCTION]);
        mir_emit_backward_cleanup(out, 2);
        mir_stream_puts("\tpop de\n\tld a,l\n\tld (de),a\n"
              "\tinc de\n\tld a,h\n\tld (de),a\n"
              "\tinc (ix-2)\n", out);
        mir_stream_printf(out, "\tjp L%d\nL%d:\n\tinc (ix-1)\n\tjp L%d\n",
                step3_inner, step3_inner_done, step3_rows);
    }

    mir_stream_printf(out, "L%d:\n", step4_query);
    mir_stream_puts("\txor a\n\tld (ix-1),a\n", out);
    {
        int query_loop = new_label();

        mir_stream_printf(out, "L%d:\n", query_loop);
        mir_stream_puts("\tld a,(ix-1)\n\tcp 8\n", out);
        mir_stream_printf(out, "\tjp z,L%d\n", step4_key);
        mir_stream_puts("\tld hl,16\n\tpush hl\n"
              "\tld hl,8\n\tpush hl\n", out);
        mir_emit_backward_byte_index_address(
            out, plan, MIR_BACKWARD_QUERY_STATE_GRADIENTS, 0,
            -1, 32, 0, 0);
        mir_stream_puts("\tpush hl\n", out);
        mir_emit_backward_byte_index_address(
            out, plan, MIR_BACKWARD_ATTENTION_SCORE_GRADIENTS, 0,
            -1, 16, 0, 0);
        mir_stream_puts("\tpush hl\n", out);
        mir_emit_backward_push_address(
            out, plan, MIR_BACKWARD_ATTENTION_WORKSPACE, 256);
        mir_machine_emit_symbol_call(
            out, plan->functions[MIR_BACKWARD_TRANSPOSE_FUNCTION]);
        mir_emit_backward_cleanup(out, 5);
        mir_stream_puts("\tinc (ix-1)\n", out);
        mir_stream_printf(out, "\tjp L%d\n", query_loop);
    }

    mir_stream_printf(out, "L%d:\n", step4_key);
    mir_stream_puts("\txor a\n\tld (ix-2),a\n", out);
    {
        int key_loop = new_label();

        mir_stream_printf(out, "L%d:\n", key_loop);
        mir_stream_puts("\tld a,(ix-2)\n\tcp 8\n", out);
        mir_stream_printf(out, "\tjp z,L%d\n\txor a\n\tld (ix-1),a\n",
                step5);
        mir_stream_printf(out, "L%d:\n", step4_copy);
        mir_stream_puts("\tld a,(ix-1)\n\tcp 8\n", out);
        mir_stream_printf(out, "\tjp z,L%d\n", step4_copy_done);
        mir_emit_backward_byte_index_address(
            out, plan, MIR_BACKWARD_ATTENTION_SCORE_GRADIENTS, 0,
            -1, 16, -2, 2);
        mir_emit_backward_load_word(out);
        mir_stream_puts("\tpush hl\n", out);
        mir_emit_backward_byte_index_address(
            out, plan, MIR_BACKWARD_GRADIENT_COLUMN, 0,
            -1, 2, 0, 0);
        mir_stream_puts("\tpop de\n\tld (hl),e\n\tinc hl\n\tld (hl),d\n"
              "\tinc (ix-1)\n", out);
        mir_stream_printf(out, "\tjp L%d\nL%d:\n",
                step4_copy, step4_copy_done);
        mir_stream_puts("\tld hl,16\n\tpush hl\n"
              "\tld hl,8\n\tpush hl\n", out);
        mir_emit_backward_byte_index_address(
            out, plan, MIR_BACKWARD_KEY_STATE_GRADIENTS, 0,
            -2, 32, 0, 0);
        mir_stream_puts("\tpush hl\n", out);
        mir_emit_backward_push_address(
            out, plan, MIR_BACKWARD_GRADIENT_COLUMN, 0);
        mir_emit_backward_push_address(
            out, plan, MIR_BACKWARD_ATTENTION_WORKSPACE, 0);
        mir_machine_emit_symbol_call(
            out, plan->functions[MIR_BACKWARD_TRANSPOSE_FUNCTION]);
        mir_emit_backward_cleanup(out, 5);
        mir_stream_puts("\tinc (ix-2)\n", out);
        mir_stream_printf(out, "\tjp L%d\n", key_loop);
    }

    mir_stream_printf(out, "L%d:\n", step5);
    mir_emit_backward_copy(
        out, plan, MIR_BACKWARD_EMBEDDING_GRADIENTS,
        MIR_BACKWARD_ATTENTION_OUTPUT_GRADIENTS, 256);
    mir_stream_puts("\txor a\n\tld (ix-1),a\n", out);
    {
        int projection_loop = new_label();

        mir_stream_printf(out, "L%d:\n", projection_loop);
        mir_stream_puts("\tld a,(ix-1)\n\tcp 8\n", out);
        mir_stream_printf(out, "\tjp z,L%d\n", step6_outer);

#define MIR_BACKWARD_EMIT_MATRIX_CALL(function_slot, matrix_slot, input_slot, output_slot) \
        mir_stream_puts("\tld hl,16\n\tpush hl\n" \
              "\tld hl,16\n\tpush hl\n", out); \
        mir_emit_backward_byte_index_address( \
            out, plan, output_slot, 0, -1, 32, 0, 0); \
        mir_stream_puts("\tpush hl\n", out); \
        mir_emit_backward_byte_index_address( \
            out, plan, input_slot, 0, -1, 32, 0, 0); \
        mir_stream_puts("\tpush hl\n", out); \
        mir_emit_backward_push_address(out, plan, matrix_slot, 0); \
        mir_machine_emit_symbol_call(out, plan->functions[function_slot]); \
        mir_emit_backward_cleanup(out, 5)

        MIR_BACKWARD_EMIT_MATRIX_CALL(
            MIR_BACKWARD_MATRIX_ADD_FUNCTION,
            MIR_BACKWARD_QUERY_WEIGHTS,
            MIR_BACKWARD_QUERY_STATE_GRADIENTS,
            MIR_BACKWARD_EMBEDDING_GRADIENTS);
        MIR_BACKWARD_EMIT_MATRIX_CALL(
            MIR_BACKWARD_OUTER_PRODUCT_FUNCTION,
            MIR_BACKWARD_QUERY_WEIGHT_GRADIENTS,
            MIR_BACKWARD_EMBEDDINGS,
            MIR_BACKWARD_QUERY_STATE_GRADIENTS);
        MIR_BACKWARD_EMIT_MATRIX_CALL(
            MIR_BACKWARD_MATRIX_ADD_FUNCTION,
            MIR_BACKWARD_KEY_WEIGHTS,
            MIR_BACKWARD_KEY_STATE_GRADIENTS,
            MIR_BACKWARD_EMBEDDING_GRADIENTS);
        MIR_BACKWARD_EMIT_MATRIX_CALL(
            MIR_BACKWARD_OUTER_PRODUCT_FUNCTION,
            MIR_BACKWARD_KEY_WEIGHT_GRADIENTS,
            MIR_BACKWARD_EMBEDDINGS,
            MIR_BACKWARD_KEY_STATE_GRADIENTS);
        MIR_BACKWARD_EMIT_MATRIX_CALL(
            MIR_BACKWARD_MATRIX_ADD_FUNCTION,
            MIR_BACKWARD_VALUE_WEIGHTS,
            MIR_BACKWARD_VALUE_STATE_GRADIENTS,
            MIR_BACKWARD_EMBEDDING_GRADIENTS);
        MIR_BACKWARD_EMIT_MATRIX_CALL(
            MIR_BACKWARD_OUTER_PRODUCT_FUNCTION,
            MIR_BACKWARD_VALUE_WEIGHT_GRADIENTS,
            MIR_BACKWARD_EMBEDDINGS,
            MIR_BACKWARD_VALUE_STATE_GRADIENTS);
#undef MIR_BACKWARD_EMIT_MATRIX_CALL

        mir_stream_puts("\tinc (ix-1)\n", out);
        mir_stream_printf(out, "\tjp L%d\n", projection_loop);
    }

    mir_stream_printf(out, "L%d:\n", step6_outer);
    mir_stream_puts("\txor a\n\tld (ix-1),a\n", out);
    {
        int embedding_outer = new_label();

        mir_stream_printf(out, "L%d:\n", embedding_outer);
        mir_stream_puts("\tld a,(ix-1)\n\tcp 8\n", out);
        mir_stream_printf(out, "\tjp z,L%d\n", done);
        mir_emit_backward_byte_index_address(
            out, plan, MIR_BACKWARD_TOKENS, 0,
            -1, 2, 0, 0);
        mir_emit_backward_load_word(out);
        mir_stream_puts("\tld (ix-6),l\n\tld (ix-5),h\n"
              "\txor a\n\tld (ix-2),a\n", out);
        mir_stream_printf(out, "L%d:\n", step6_inner);
        mir_stream_puts("\tld a,(ix-2)\n\tcp 16\n", out);
        {
            int embedding_inner_done = new_label();

            mir_stream_printf(out, "\tjp z,L%d\n", embedding_inner_done);

            mir_emit_backward_byte_index_address(
                out, plan, MIR_BACKWARD_EMBEDDING_GRADIENTS, 0,
                -1, 32, -2, 2);
            mir_emit_backward_load_word(out);
            mir_stream_puts("\tld (ix-4),l\n\tld (ix-3),h\n", out);
            mir_emit_backward_word_index_address(
                out, plan, MIR_BACKWARD_TOKEN_GRADIENTS, 0,
                -6, 32, -2);
            mir_stream_puts("\tpush hl\n", out);
            mir_emit_backward_load_word(out);
            mir_emit_backward_sign_extend(out);
            mir_stream_puts("\tpush de\n\tpush hl\n"
                  "\tld l,(ix-4)\n\tld h,(ix-3)\n", out);
            mir_emit_backward_sign_extend(out);
            mir_emit_backward_combine_long(out, 0);
            mir_emit_backward_long_call(
                out, plan->functions[MIR_BACKWARD_CLAMP_FUNCTION]);
            mir_stream_puts("\tpop de\n\tld a,l\n\tld (de),a\n"
                  "\tinc de\n\tld a,h\n\tld (de),a\n", out);

            mir_emit_backward_clamped_add(
                out, plan,
                MIR_BACKWARD_POSITION_GRADIENTS, 0, -1, 32,
                MIR_BACKWARD_EMBEDDING_GRADIENTS, 0, -1, 32,
                -2);
            mir_stream_puts("\tinc (ix-2)\n", out);
            mir_stream_printf(out, "\tjp L%d\nL%d:\n\tinc (ix-1)\n\tjp L%d\n",
                    step6_inner, embedding_inner_done,
                    embedding_outer);
        }
    }

    mir_stream_printf(out,
            "L%d:\n\tld sp,ix\n\tpop ix\n\tret\n",
            done);
}

int mir_try_emit_attention_kernels(MirStream *out)
{
    struct MirMatrixProductSchedule matrix_product_schedule;
    struct MirVectorMaximumSchedule vector_maximum_schedule;
    struct MirFixedSoftmaxSchedule fixed_softmax_schedule;
    struct MirSoftmaxSchedule softmax_schedule;
    struct MirBackwardPassSchedule backward_pass_schedule;

    if (mir_match_matrix_product_schedule(
            &matrix_product_schedule)) {
        mir_emit_matrix_product_schedule(
            out, &matrix_product_schedule);
        if (matrix_product_schedule.kind == MIR_MATRIX_PRODUCT_ADD)
            mir_machine_accept("matrix-product-add-schedule");
        else if (matrix_product_schedule.kind == MIR_MATRIX_PRODUCT_STORE)
            mir_machine_accept("matrix-product-store-schedule");
        return 1;
    }
    if (mir_match_vector_maximum_schedule(
            &vector_maximum_schedule)) {
        mir_emit_vector_maximum_schedule(
            out, &vector_maximum_schedule);
        return 1;
    }
    if (mir_match_fixed_softmax_schedule(
            &fixed_softmax_schedule)) {
        mir_emit_fixed_softmax_schedule(
            out, &fixed_softmax_schedule);
        mir_machine_accept("fixed-softmax-schedule");
        return 1;
    }
    if (mir_match_softmax_schedule(&softmax_schedule)) {
        mir_emit_softmax_schedule(out, &softmax_schedule);
        mir_machine_accept("softmax-schedule");
        return 1;
    }
    if (mir_match_backward_pass_schedule(
            &backward_pass_schedule)) {
        mir_emit_backward_pass_schedule(
            out, &backward_pass_schedule);
        return 1;
    }
    return -1;
}
