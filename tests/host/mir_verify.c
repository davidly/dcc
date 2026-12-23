#define main dcc_driver_main
#include "../../src/dcc/dcc.c"
#undef main
#include "dcc_mir_internal.h"
#include "dcc_ast_internal.h"
#include "dcc_mir_machine_internal.h"
#include <limits.h>
#ifdef _WIN32
#include <io.h>
#define mir_verify_dup _dup
#define mir_verify_dup2 _dup2
#define mir_verify_close _close
#define mir_verify_fileno _fileno
#else
#include <sys/resource.h>
#include <unistd.h>
#define mir_verify_dup dup
#define mir_verify_dup2 dup2
#define mir_verify_close close
#define mir_verify_fileno fileno
#endif

static int failures;

#ifndef _WIN32
/* verify_large_expression_preflight lowers 4096-deep expression chains, and
 * lowering and constant folding recurse once per node. Sanitizer builds have
 * large frames (about 2.5 KB per fold level on aarch64 Clang ASan -O0), so
 * the default 8 MB stack overflows. The main thread's stack size is fixed at
 * exec, so raise the soft limit and re-exec once. */
static void mir_verify_ensure_stack(char **argv)
{
    static const char marker[] = "DCC_MIR_VERIFY_STACK_RAISED";
    rlim_t wanted = (rlim_t)64 * 1024 * 1024;
    struct rlimit limit;

    if (getenv(marker) != NULL || getrlimit(RLIMIT_STACK, &limit) != 0 ||
        limit.rlim_cur == RLIM_INFINITY || limit.rlim_cur >= wanted)
        return;
    if (limit.rlim_max != RLIM_INFINITY && limit.rlim_max < wanted)
        wanted = limit.rlim_max;
    if (wanted <= limit.rlim_cur)
        return;
    limit.rlim_cur = wanted;
    if (setrlimit(RLIMIT_STACK, &limit) != 0 || setenv(marker, "1", 1) != 0)
        return;
    fflush(NULL);
    execv(argv[0], argv);
    /* Keep running with the original stack if re-exec is unavailable. */
}
#endif

static void set_test_environment(const char *name, const char *value)
{
#ifdef _WIN32
    if (_putenv_s(name, value) != 0)
        fatal("cannot set test environment");
#else
    if (setenv(name, value, 1) != 0)
        fatal("cannot set test environment");
#endif
}

static void clear_test_environment(const char *name)
{
#ifdef _WIN32
    if (_putenv_s(name, "") != 0)
        fatal("cannot clear test environment");
#else
    if (unsetenv(name) != 0)
        fatal("cannot clear test environment");
#endif
}

static void clear_liveness(void)
{
    free(mir.live_in);
    free(mir.live_out);
    mir.live_in = NULL;
    mir.live_out = NULL;
}

static void scan_global_write_info_for_source(const char *text)
{
    char *saved_src = src;
    long saved_src_len = src_len;
    size_t len = strlen(text);

    src = (char *)xmalloc(len + 1);
    memcpy(src, text, len + 1);
    src_len = (long)len;
    g_src_generation++;
    reset_preproc_scan_state();
    scan_global_write_info();
    free(src);
    src = saved_src;
    src_len = saved_src_len;
    g_src_generation++;
    reset_preproc_scan_state();
}

static void setup(int count, int values, int labels)
{
    int instruction;

    mir_begin_function("verify_test", "_verify_test", EMIT_SINK_FINAL, 0, 0, 0);
    if (count > mir.capacity) {
        struct MirInsn *insns = realloc(
            mir.insns, (size_t)count * sizeof(*insns));
        if (insns == NULL)
            fatal("out of memory setting up MIR test");
        mir.insns = insns;
        mir.capacity = count;
    }
    mir.count = count;
    mir.next_value = values;
    mir.next_label = labels;
    for (instruction = 0; instruction < count; ++instruction) {
        struct MirInsn *insn = &mir.insns[instruction];
        memset(insn, 0, sizeof(*insn));
        insn->opcode = MIR_NOP;
        insn->src1 = -1;
        insn->src2 = -1;
        insn->dst = -1;
        insn->object = -1;
        insn->label = -1;
        insn->phi_pred1 = -1;
        insn->phi_pred2 = -1;
        insn->type = TYPE_INT;
    }
    mir.insns[0].opcode = MIR_LABEL;
    mir.insns[0].label = 0;
    mir.insns[1].opcode = MIR_CONST;
    mir.insns[1].dst = 0;
    mir.insns[count - 1].opcode = MIR_RETURN;
    mir.insns[count - 1].src1 = 0;
}

static void prepare_test_cfg_metadata(void)
{
    int instruction;

    for (instruction = 0; instruction < mir.count; ++instruction) {
        struct MirInsn *insn = &mir.insns[instruction];
        int target;

        insn->successor_count = 0;
        if (insn->opcode == MIR_JUMP ||
            insn->opcode == MIR_BRANCH_FALSE) {
            target = mir_find_label(insn->label);
            if (target >= 0)
                insn->successors[insn->successor_count++] = target;
        }
        if (insn->opcode == MIR_BRANCH_FALSE &&
            instruction + 1 < mir.count)
            insn->successors[insn->successor_count++] = instruction + 1;
        else if (insn->opcode != MIR_JUMP &&
                 insn->opcode != MIR_RETURN &&
                 instruction + 1 < mir.count)
            insn->successors[insn->successor_count++] = instruction + 1;
    }
}

static void expect_verification(const char *name, int valid)
{
    if (mir_verify_and_dump() != valid) {
        fprintf(stderr, "FAIL %s\n", name);
        ++failures;
    }
    clear_liveness();
}

static void memory_proof_instruction(
    int index, enum MirOpcode opcode, int dst, int src1, int src2,
    int type, long immediate)
{
    struct MirInsn *insn = &mir.insns[index];

    insn->opcode = opcode;
    insn->dst = dst;
    insn->src1 = src1;
    insn->src2 = src2;
    insn->type = type;
    insn->immediate = immediate;
}

static void memory_proof_result(const char *name, int ok)
{
    if (!ok) {
        fprintf(stderr, "FAIL memory rewrite %s\n", name);
        ++failures;
    }
    fprintf(stderr, "; MIR memory-proof case=%s outcome=%s\n",
            name, ok ? "passed" : "failed");
    clear_liveness();
}

static int memory_proof_verify(void)
{
    int value;

    prepare_test_cfg_metadata();
    if (!mir_verify_dominance())
        return 0;
    mir_invalidate_use_cache();
    for (value = 0; value < mir.next_value; ++value)
        (void)mir_definition(value);
    return mir_verify_and_dump();
}

static int memory_proof_idempotent(void)
{
    struct MirInsn saved[512];
    int count = mir.count;

    if (count > (int)(sizeof(saved) / sizeof(saved[0])))
        return 0;
    memcpy(saved, mir.insns, (size_t)count * sizeof(saved[0]));
    if (!mir_verify_and_dump() || mir.count != count)
        return 0;
    return !memcmp(saved, mir.insns, (size_t)count * sizeof(saved[0]));
}

static void setup_dominated_memory_proof(void)
{
    int load;
    int pointer_type = type_add_ptr(TYPE_CHAR | TYPE_UNSIGNED);

    setup(44, 40, 4);
    memory_proof_instruction(2, MIR_ADDRESS, 1, -1, -1, pointer_type, 0);
    strcpy(mir.insns[2].name, "memory_proof_bytes");
    for (load = 0; load < 4; ++load) {
        int index = 12 + 7 * load;
        int value = 2 + 4 * load;

        memory_proof_instruction(index, MIR_CONST, value, -1, -1, TYPE_INT, 1);
        memory_proof_instruction(index + 1, MIR_BINARY, value + 1,
                                 0, value, TYPE_INT, '+');
        memory_proof_instruction(index + 2, MIR_INDEX_ADDRESS, value + 2,
                                 1, value + 1, pointer_type, 1);
        memory_proof_instruction(index + 3, MIR_LOAD_INDIRECT, value + 3,
                                 value + 2, -1, TYPE_CHAR | TYPE_UNSIGNED, 0);
        mir.insns[index + 3].memory_size = 1;
    }
    memory_proof_instruction(40, MIR_BINARY, 18, 5, 13, TYPE_INT, '+');
    memory_proof_instruction(41, MIR_BINARY, 19, 18, 17, TYPE_INT, '+');
    mir.insns[43].src1 = 19;
}

static void memory_proof_barrier(int index, enum MirOpcode opcode)
{
    memory_proof_instruction(index, opcode, -1, 1, 0, TYPE_VOID, 0);
    mir.insns[index].memory_size = 1;
    strcpy(mir.insns[index].name, "memory_proof_effect");
    if (opcode == MIR_CALL || opcode == MIR_CALL_AGGREGATE) {
        mir.insns[index].src1 = -1;
        mir.insns[index].src2 = -1;
        mir.next_call_id = 1;
    }
}

static void verify_dominated_memory_rewrites(void)
{
    static const char *names[] = {
        "dom-positive", "dom-two-loads", "dom-one-address", "dom-shared-address",
        "dom-safe-join", "dom-bypass", "dom-path-store", "dom-path-call",
        "dom-backedge-write", "dom-store", "dom-storeind", "dom-copy",
        "dom-call", "dom-callagg", "dom-vlasave", "dom-vlaalloc",
        "dom-vlarestore", "dom-vastart", "dom-vaend", "dom-vaarg", "dom-opaque",
        "dom-type", "dom-width", "dom-bitfield", "dom-explicit-volatile",
        "dom-inherited-volatile", "dom-deep-volatile", "dom-phi-volatile",
        "dom-qualifier-removal", "dom-base", "dom-index", "dom-offset",
        "dom-stride", "dom-address-metadata", "dom-shared-live-tree",
        "dom-depth-bound"
    };
    static const enum MirOpcode barriers[] = {
        MIR_STORE, MIR_STORE_INDIRECT, MIR_COPY_AGGREGATE,
        MIR_CALL, MIR_CALL_AGGREGATE, MIR_VLA_SAVE, MIR_VLA_ALLOC,
        MIR_VLA_RESTORE, MIR_VA_START, MIR_VA_END, MIR_VA_ARG, MIR_OPAQUE
    };
    int test;

    for (test = 0; test < (int)(sizeof(names) / sizeof(names[0])); ++test) {
        int retained = 1;
        int ok;
        int load;
        struct MirInsn original_loads[4];
        int pointer_type = type_add_ptr(TYPE_CHAR | TYPE_UNSIGNED);

        setup_dominated_memory_proof();
        strcpy(mir.name, names[test]);
        if (test == 1) {
            mir.insns[29].opcode = MIR_NOP;
            mir.insns[29].dst = -1;
            mir.insns[36].opcode = MIR_NOP;
            mir.insns[36].dst = -1;
            mir.insns[40].src2 = 9;
            mir.insns[41].src2 = 9;
            retained = 3;
        } else if (test == 2) {
            for (load = 0; load < 4; ++load) {
                mir.insns[13 + 7 * load].opcode = MIR_UNARY;
                mir.insns[13 + 7 * load].src1 = 2 + 4 * load;
                mir.insns[13 + 7 * load].src2 = -1;
                mir.insns[13 + 7 * load].immediate = 0;
            }
            retained = 15;
        } else if (test == 3)
            mir.insns[36].src1 = 4;
        else if (test == 4 || test == 5) {
            memory_proof_instruction(test == 5 ? 3 : 16,
                                     MIR_BRANCH_FALSE, -1, 0, -1, TYPE_INT, 0);
            mir.insns[test == 5 ? 3 : 16].label = test == 5 ? 1 : 2;
            memory_proof_instruction(test == 5 ? 18 : 25,
                                     MIR_LABEL, -1, -1, -1, TYPE_INT, 0);
            mir.insns[test == 5 ? 18 : 25].label = test == 5 ? 1 : 2;
            if (test == 5) {
                mir.insns[40].src1 = 9;
                retained = 3;
            }
        } else if (test == 6 || test == 7) {
            memory_proof_instruction(30, MIR_BRANCH_FALSE, -1, 0, -1, TYPE_INT, 0);
            mir.insns[30].label = 1;
            memory_proof_barrier(31, test == 6 ? MIR_STORE_INDIRECT : MIR_CALL);
            mir.insns[32].opcode = MIR_LABEL;
            mir.insns[32].label = 1;
            retained = 9;
        } else if (test == 8) {
            memory_proof_instruction(18, MIR_LABEL, -1, -1, -1, TYPE_INT, 0);
            mir.insns[18].label = 1;
            memory_proof_barrier(30, MIR_STORE_INDIRECT);
            memory_proof_instruction(31, MIR_BRANCH_FALSE, -1, 0, -1, TYPE_INT, 0);
            mir.insns[31].label = 1;
            retained = 15;
        } else if (test >= 9 && test <= 20) {
            memory_proof_barrier(16, barriers[test - 9]);
            retained = 3;
        } else if (test >= 21 && test <= 24) {
            retained = 9;
            if (test == 21)
                mir.insns[36].type = TYPE_CHAR;
            else if (test == 22)
                mir.insns[36].memory_size = 2;
            else if (test == 23) {
                mir.insns[36].bit_width = 1;
                mir.insns[36].bit_mask = 1;
            } else
                mir.insns[36].memory_flags = MIR_MEMORY_FLAG_VOLATILE;
        } else if (test == 25 || test == 26) {
            if (test == 25) {
                mir.insns[35].has_pointer_qualifiers = 1;
                mir.insns[35].pointee_volatile_mask = 1;
                retained = 9;
            } else {
                mir.insns[2].has_pointer_qualifiers = 1;
                mir.insns[2].pointee_volatile_mask = 2;
                mir.insns[2].dst = 30;
                mir.insns[2].type = type_add_ptr(pointer_type);
                memory_proof_instruction(10, MIR_LOAD_INDIRECT, 1, 30, -1,
                                         pointer_type, 0);
                mir.insns[10].memory_size = 2;
                retained = 15;
            }
        } else if (test == 27) {
            mir.insns[2].dst = 30;
            memory_proof_instruction(3, MIR_ADDRESS, 31, -1, -1, pointer_type, 0);
            mir.insns[3].has_pointer_qualifiers = 1;
            mir.insns[3].pointee_volatile_mask = 1;
            strcpy(mir.insns[3].name, "memory_proof_observed");
            memory_proof_instruction(4, MIR_BRANCH_FALSE, -1, 0, -1, TYPE_INT, 0);
            mir.insns[4].label = 2;
            mir.insns[5].opcode = MIR_LABEL;
            mir.insns[5].label = 1;
            mir.insns[6].opcode = MIR_JUMP;
            mir.insns[6].label = 3;
            mir.insns[7].opcode = MIR_LABEL;
            mir.insns[7].label = 2;
            mir.insns[8].opcode = MIR_LABEL;
            mir.insns[8].label = 3;
            memory_proof_instruction(9, MIR_PHI, 1, 30, 31, pointer_type, 0);
            mir.insns[9].phi_pred1 = 1;
            mir.insns[9].phi_pred2 = 2;
            retained = 15;
        } else if (test == 28) {
            mir.insns[2].has_pointer_qualifiers = 1;
            mir.insns[2].pointee_volatile_mask = 1;
            mir.insns[2].dst = 30;
            memory_proof_instruction(10, MIR_UNARY, 1, 30, -1, pointer_type, 0);
            mir.insns[10].has_pointer_qualifiers = 1;
            mir.insns[10].pointee_volatile_mask = 0;
        } else if (test >= 29 && test <= 33) {
            retained = 9;
            if (test == 29) {
                memory_proof_instruction(3, MIR_ADDRESS, 30, -1, -1, pointer_type, 0);
                strcpy(mir.insns[3].name, "different_memory_proof_bytes");
                mir.insns[35].src1 = 30;
            } else if (test == 30)
                mir.insns[33].immediate = 2;
            else if (test == 31)
                mir.insns[35].secondary_offset = 1;
            else if (test == 32)
                mir.insns[35].immediate = 2;
            else
                mir.insns[35].memory_size = 2;
        } else if (test == 34) {
            memory_proof_instruction(42, MIR_UNARY, 20, 8, -1, pointer_type, 0);
        } else if (test == 35) {
            int chain;
            struct MirInsn groups[28];
            struct MirInsn sums[2];
            struct MirInsn *insns;

            memcpy(groups, &mir.insns[12], sizeof(groups));
            memcpy(sums, &mir.insns[40], sizeof(sums));
            insns = realloc(mir.insns, 180 * sizeof(*insns));
            if (insns == NULL)
                fatal("out of memory setting up bounded address proof");
            mir.insns = insns;
            mir.capacity = 180;
            mir.count = 180;
            mir.next_value = 180;
            for (chain = 3; chain < 180; ++chain) {
                memset(&mir.insns[chain], 0, sizeof(mir.insns[chain]));
                mir.insns[chain].opcode = MIR_NOP;
                mir.insns[chain].dst = mir.insns[chain].src1 =
                    mir.insns[chain].src2 = mir.insns[chain].object = -1;
            }
            for (chain = 0; chain < 66; ++chain) {
                memory_proof_instruction(3 + chain, MIR_UNARY,
                                         40 + chain, chain ? 39 + chain : 1,
                                         -1, pointer_type, 0);
                memory_proof_instruction(69 + chain, MIR_UNARY,
                                         106 + chain, chain ? 105 + chain : 1,
                                         -1, pointer_type, 0);
            }
            memcpy(&mir.insns[140], groups, sizeof(groups));
            for (load = 0; load < 4; ++load) {
                struct MirInsn *address = &mir.insns[142 + 7 * load];
                address->src1 = load == 3 ? 171 : 105;
                address->has_pointer_qualifiers = 1;
                address->pointee_volatile_mask = 0;
            }
            memcpy(&mir.insns[168], sums, sizeof(sums));
            memory_proof_instruction(179, MIR_RETURN, -1, 19, -1, TYPE_INT, 0);
            retained = 9;
        }
        for (load = 0; load < 4; ++load)
            original_loads[load] = mir.insns[
                (test == 35 ? 143 : 15) + 7 * load];
        ok = memory_proof_verify();
        for (load = 0; load < 4; ++load) {
            int index = (test == 35 ? 143 : 15) + 7 * load;
            int live = (retained >> load) & 1;
            const struct MirInsn *original = &original_loads[load];
            const struct MirInsn *current = &mir.insns[index];

            if (current->opcode != (live ? MIR_LOAD_INDIRECT : MIR_NOP))
                ok = 0;
            if (live && (mir_definition(5 + 4 * load) != current ||
                         current->src1 != original->src1 ||
                         current->type != original->type ||
                         current->memory_size != original->memory_size ||
                         current->memory_flags != original->memory_flags ||
                         current->bit_width != original->bit_width ||
                         current->bit_mask != original->bit_mask ||
                         current->bit_shift != original->bit_shift))
                ok = 0;
            if (!live && (mir_definition(5 + 4 * load) != NULL ||
                          mir_value_use_count(5 + 4 * load) != 0))
                ok = 0;
        }
        if (test == 34 && (mir.insns[21].opcode != MIR_INDEX_ADDRESS ||
                          mir.insns[42].src1 != 8))
            ok = 0;
        if (test != 1 && test != 5 && test != 35 &&
            mir.insns[40].src1 != 5)
            ok = 0;
        ok = memory_proof_idempotent() && ok;
        memory_proof_result(names[test], ok);
    }
}

static void setup_endian_memory_proof(void)
{
    int pointer_type = type_add_ptr(TYPE_CHAR | TYPE_UNSIGNED);
    int unsigned_int = TYPE_INT | TYPE_UNSIGNED;

    setup(25, 40, 4);
    memory_proof_instruction(2, MIR_ADDRESS, 1, -1, -1, pointer_type, 0);
    strcpy(mir.insns[2].name, "memory_proof_bytes");
    memory_proof_instruction(3, MIR_CONST, 2, -1, -1, TYPE_INT, 0);
    memory_proof_instruction(4, MIR_INDEX_ADDRESS, 3, 1, 2, pointer_type, 1);
    memory_proof_instruction(5, MIR_LOAD_INDIRECT, 4, 3, -1,
                             TYPE_CHAR | TYPE_UNSIGNED, 0);
    mir.insns[5].memory_size = 1;
    memory_proof_instruction(7, MIR_UNARY, 6, 4, -1, unsigned_int, 0);
    memory_proof_instruction(10, MIR_CONST, 7, -1, -1, TYPE_INT, 1);
    memory_proof_instruction(11, MIR_INDEX_ADDRESS, 8, 1, 7, pointer_type, 1);
    memory_proof_instruction(12, MIR_LOAD_INDIRECT, 9, 8, -1,
                             TYPE_CHAR | TYPE_UNSIGNED, 0);
    mir.insns[12].memory_size = 1;
    memory_proof_instruction(14, MIR_UNARY, 11, 9, -1, unsigned_int, 0);
    memory_proof_instruction(15, MIR_CONST, 12, -1, -1, TYPE_INT, 8);
    memory_proof_instruction(16, MIR_BINARY, 13, 11, 12, unsigned_int, TOK_SHL);
    memory_proof_instruction(17, MIR_BINARY, 14, 6, 13, unsigned_int, '|');
    mir.insns[24].src1 = 14;
}

static void setup_endian_store_proof(void)
{
    int byte = TYPE_CHAR | TYPE_UNSIGNED;
    int word = TYPE_INT | TYPE_UNSIGNED;
    int pointer = type_add_ptr(TYPE_CHAR);

    setup(24, 40, 4);
    memory_proof_instruction(2, MIR_ADDRESS, 1, -1, -1, pointer, 0);
    strcpy(mir.insns[2].name, "memory_proof_bytes");
    memory_proof_instruction(3, MIR_CONST, 2, -1, -1, TYPE_INT, 0);
    memory_proof_instruction(4, MIR_INDEX_ADDRESS, 3, 1, 2, pointer, 1);
    memory_proof_instruction(5, MIR_CONST, 4, -1, -1, word, 42369);
    memory_proof_instruction(6, MIR_UNARY, 5, 4, -1, byte, 0);
    memory_proof_instruction(7, MIR_UNARY, 6, 5, -1, TYPE_CHAR, 0);
    memory_proof_instruction(8, MIR_STORE_INDIRECT, -1, 3, 6, TYPE_CHAR, 0);
    mir.insns[8].memory_size = 1;
    memory_proof_instruction(10, MIR_CONST, 7, -1, -1, TYPE_INT, 1);
    memory_proof_instruction(11, MIR_INDEX_ADDRESS, 8, 1, 7, pointer, 1);
    memory_proof_instruction(12, MIR_CONST, 9, -1, -1, TYPE_INT, 8);
    memory_proof_instruction(13, MIR_BINARY, 10, 4, 9, word, TOK_SHR);
    mir.insns[13].secondary_offset = word;
    memory_proof_instruction(14, MIR_UNARY, 11, 10, -1, byte, 0);
    memory_proof_instruction(15, MIR_UNARY, 12, 11, -1, TYPE_CHAR, 0);
    memory_proof_instruction(16, MIR_STORE_INDIRECT, -1, 8, 12, TYPE_CHAR, 0);
    mir.insns[16].memory_size = 1;
}

static void verify_word_value_proofs(void)
{
    int variant;

    for (variant = 0; variant < 23; ++variant) {
        int pair_expected = variant == 0 || variant >= 15;
        int early_expected = variant == 0 || variant == 22;
        int i;

        setup(10, 7, 2);
        mir.object_count = 2;
        memset(mir.objects, 0, 2 * sizeof(mir.objects[0]));
        for (i = 0; i < 2; ++i) {
            mir.objects[i].type = TYPE_INT;
            mir.objects[i].storage = i == 0 ? SC_PARAM : SC_LOCAL;
            mir.objects[i].offset = i == 0 ? 6 : -2;
            mir.objects[i].entry_value = -1;
            strcpy(mir.objects[i].name, i == 0 ? "proof_word" : "proof_other");
        }
        mir.insns[1].immediate = 10;
        for (i = 2; i <= 5; i += 3) {
            mir.insns[i].opcode = MIR_LOAD;
            mir.insns[i].dst = i == 2 ? 1 : 3;
            mir.insns[i].object = 0;
            mir.insns[i].memory_size = 2;
            strcpy(mir.insns[i].name, "proof_word");
        }
        mir.insns[3].opcode = mir.insns[7].opcode = MIR_BINARY;
        mir.insns[3].dst = 2;
        mir.insns[3].src1 = 1;
        mir.insns[3].src2 = 0;
        mir.insns[3].secondary_offset = TYPE_INT;
        mir.insns[3].immediate = '%';
        mir.insns[4].opcode = MIR_STORE;
        mir.insns[4].src1 = 2;
        mir.insns[4].object = 1;
        mir.insns[4].memory_size = 2;
        strcpy(mir.insns[4].name, "proof_other");
        mir.insns[6].opcode = MIR_CONST;
        mir.insns[6].dst = 4;
        mir.insns[6].immediate = 10;
        mir.insns[7].dst = 5;
        mir.insns[7].src1 = 3;
        mir.insns[7].src2 = 4;
        mir.insns[7].secondary_offset = TYPE_INT;
        mir.insns[7].immediate = '/';
        mir.insns[8].opcode = MIR_STORE;
        mir.insns[8].src1 = 5;
        mir.insns[8].object = 0;
        mir.insns[8].memory_size = 2;
        strcpy(mir.insns[8].name, "proof_word");
        switch (variant) {
        case 1: mir.insns[6].immediate = 11; break;
        case 2: mir.insns[5].memory_flags = MIR_MEMORY_FLAG_VOLATILE; break;
        case 3: mir.insns[4].opcode = MIR_ADDRESS; mir.insns[4].object = 0; break;
        case 4: mir.objects[0].storage = SC_GLOBAL; break;
        case 5: mir.insns[4].object = 0; break;
        case 6: mir.insns[4].opcode = MIR_LABEL; break;
        case 7: mir.insns[4].opcode = MIR_CALL; break;
        case 8: mir.insns[4].opcode = MIR_OPAQUE; break;
        case 9: mir.insns[4].opcode = MIR_VLA_SAVE; break;
        case 10: mir.insns[7].secondary_offset |= TYPE_UNSIGNED; break;
        case 11: mir.insns[5].type = TYPE_LONG; break;
        case 12: mir.insns[5].immediate = 2; break;
        case 13: mir.insns[4].opcode = MIR_VA_ARG; break;
        case 14: mir.insns[4].opcode = MIR_BRANCH_FALSE; break;
        case 15: mir.insns[9].src1 = 3; break;
        case 16:
            mir.insns[4] = mir.insns[2];
            mir.insns[4].dst = 6;
            mir.insns[9].src1 = 6;
            break;
        case 17: mir.insns[8].memory_flags = MIR_MEMORY_FLAG_VOLATILE; break;
        case 18: mir.insns[8].memory_size = 1; break;
        case 19: mir.insns[8].bit_width = 3; break;
        case 20: mir.insns[8].object = 1; strcpy(mir.insns[8].name, "proof_other"); break;
        case 21: mir.objects[0].storage = SC_EXTERN; pair_expected = 0; break;
        case 22:
            mir.insns[4].opcode = MIR_STORE_INDIRECT;
            mir.insns[4].src1 = 0;
            mir.insns[4].src2 = 2;
            mir.insns[4].object = -1;
            mir.insns[4].name[0] = 0;
            break;
        }
        mir_invalidate_use_cache();
        if ((mir_canonicalize_divmod_operands() != 0) != pair_expected ||
            (mir_divmod_early_store(7) == 8) != early_expected ||
            mir_canonicalize_divmod_operands() != 0 ||
            mir.insns[7].src1 != 3 || mir.insns[7].src2 != 4) {
            fprintf(stderr, "FAIL word value proof variant %d\n", variant);
            ++failures;
        }
    }
}

static void verify_endian_store_rewrites(void)
{
    static const char *names[] = {
        "est-positive", "est-signed", "est-mask", "est-shared-shift",
        "est-shared-address", "est-nonadjacent", "est-base", "est-stride",
        "est-shift-seven", "est-shift-nine", "est-source", "est-bool",
        "est-low-volatile", "est-high-volatile", "est-inherited-volatile",
        "est-bitfield", "est-width", "est-load-observer", "est-indirect-observer",
        "est-label", "est-branch", "est-store", "est-storeind", "est-copy",
        "est-call", "est-callagg", "est-vlasave", "est-vlaalloc",
        "est-vlarestore", "est-vastart", "est-vaend", "est-vaarg", "est-opaque"
    };
    static const enum MirOpcode barriers[] = {
        MIR_STORE, MIR_STORE_INDIRECT, MIR_COPY_AGGREGATE, MIR_CALL,
        MIR_CALL_AGGREGATE, MIR_VLA_SAVE, MIR_VLA_ALLOC, MIR_VLA_RESTORE,
        MIR_VA_START, MIR_VA_END, MIR_VA_ARG, MIR_OPAQUE
    };
    int test;

    for (test = 0; test < (int)(sizeof(names) / sizeof(names[0])); ++test) {
        int accepted = test <= 4;
        int changed;
        int ok;
        struct MirInsn first;
        struct MirInsn second;

        setup_endian_store_proof();
        strcpy(mir.name, names[test]);
        if (test == 1) {
            mir.insns[5].type = TYPE_INT;
            mir.insns[13].type = TYPE_INT;
            mir.insns[13].secondary_offset = TYPE_INT;
        } else if (test == 2) {
            memory_proof_instruction(6, MIR_CONST, 30, -1, -1, TYPE_INT, 255);
            memory_proof_instruction(7, MIR_BINARY, 6, 4, 30, TYPE_INT, '&');
            mir.insns[7].secondary_offset = TYPE_INT;
            memory_proof_instruction(14, MIR_BINARY, 11, 10, 30, TYPE_INT, '&');
            mir.insns[14].secondary_offset = TYPE_INT;
        } else if (test == 3)
            mir.insns[23].src1 = 10;
        else if (test == 4) {
            memory_proof_instruction(20, MIR_STORE_INDIRECT, -1, 8, 0, TYPE_CHAR, 0);
            mir.insns[20].memory_size = 1;
        } else if (test == 5)
            mir.insns[10].immediate = 2;
        else if (test == 6) {
            memory_proof_instruction(9, MIR_ADDRESS, 31, -1, -1,
                                     type_add_ptr(TYPE_CHAR), 0);
            strcpy(mir.insns[9].name, "different_memory_proof_bytes");
            mir.insns[11].src1 = 31;
        } else if (test == 7)
            mir.insns[11].immediate = 2;
        else if (test == 8 || test == 9)
            mir.insns[12].immediate = test == 8 ? 7 : 9;
        else if (test == 10)
            mir.insns[13].src1 = 0;
        else if (test == 11)
            mir.insns[7].type = TYPE_BOOL;
        else if (test == 12 || test == 13)
            mir.insns[test == 12 ? 8 : 16].memory_flags = MIR_MEMORY_FLAG_VOLATILE;
        else if (test == 14) {
            mir.insns[2].has_pointer_qualifiers = 1;
            mir.insns[2].pointee_volatile_mask = 1;
        } else if (test == 15) {
            mir.insns[8].bit_width = 1;
            mir.insns[8].bit_mask = 1;
        } else if (test == 16)
            mir.insns[16].memory_size = 2;
        else if (test == 17) {
            memory_proof_instruction(9, MIR_LOAD, 31, -1, -1, TYPE_INT, 0);
            strcpy(mir.insns[9].name, "memory_proof_observed");
        } else if (test == 18) {
            memory_proof_instruction(9, MIR_LOAD_INDIRECT, 31, 1, -1, TYPE_CHAR, 0);
            mir.insns[9].memory_size = 1;
        } else if (test == 19 || test == 20) {
            memory_proof_instruction(10, MIR_LABEL, -1, -1, -1, TYPE_INT, 0);
            mir.insns[10].label = 1;
            memory_proof_instruction(11, MIR_CONST, 7, -1, -1, TYPE_INT, 1);
            memory_proof_instruction(12, MIR_INDEX_ADDRESS, 8, 1, 7,
                                     type_add_ptr(TYPE_CHAR), 1);
            memory_proof_instruction(13, MIR_CONST, 9, -1, -1, TYPE_INT, 8);
            memory_proof_instruction(14, MIR_BINARY, 10, 4, 9, TYPE_INT, TOK_SHR);
            mir.insns[14].secondary_offset = TYPE_INT;
            mir.insns[15].src1 = 10;
            if (test == 20) {
                memory_proof_instruction(9, MIR_BRANCH_FALSE, -1, 0, -1, TYPE_INT, 0);
                mir.insns[9].label = 1;
            }
        } else if (test >= 21)
            memory_proof_barrier(9, barriers[test - 21]);
        ok = !accepted || memory_proof_verify();
        first = mir.insns[8];
        second = mir.insns[16];
        mir_invalidate_use_cache();
        changed = mir_combine_little_endian_byte_stores();
        ok = changed == accepted && ok;
        if (accepted) {
            ok = ok && mir.insns[8].opcode == MIR_NOP &&
                mir.insns[16].opcode == MIR_STORE_INDIRECT &&
                mir.insns[16].src1 == 3 && mir.insns[16].src2 == 4 &&
                mir.insns[16].memory_size == 2 &&
                mir_definition(6) == NULL && mir_value_use_count(6) == 0;
            if (test == 3)
                ok = ok && mir_definition(10) == &mir.insns[13];
            if (test == 4)
                ok = ok && mir_definition(8) == &mir.insns[11];
        } else
            ok = ok && !memcmp(&first, &mir.insns[8], sizeof(first)) &&
                !memcmp(&second, &mir.insns[16], sizeof(second));
        ok = mir_combine_little_endian_byte_stores() == 0 && ok;
        if (accepted)
            ok = memory_proof_verify() && ok;
        memory_proof_result(names[test], ok);
    }
}

static void verify_endian_memory_rewrites(void)
{
    static const char *names[] = {
        "end-positive", "end-explicit-byte-cast", "end-nonadjacent", "end-base",
        "end-stride", "end-shift-seven", "end-shift-nine", "end-shift-nonconstant",
        "end-not-shift", "end-shift-width", "end-shift-signed",
        "end-low-extra-use", "end-conversion-extra-use", "end-high-shared",
        "end-shift-shared", "end-address-shared", "end-low-signed",
        "end-high-signed", "end-wide-load", "end-bitfield",
        "end-explicit-volatile", "end-inherited-volatile", "end-cast-signed",
        "end-cast-width", "end-inner-not-byte", "end-inner-signed",
        "end-inner-operation", "end-inner-not-load", "end-store", "end-call",
        "end-label", "end-branch", "end-reversed", "end-or-signed", "end-or-width"
    };
    int test;

    for (test = 0; test < (int)(sizeof(names) / sizeof(names[0])); ++test) {
        int variant;
        int variants = test == 8 || test == 18 || test == 23 || test == 27 ? 2 : 1;
        int ok = 1;

        for (variant = 0; variant < variants; ++variant) {
            int accepted = test <= 1 || (test >= 13 && test <= 15);
            int pointer_type = type_add_ptr(TYPE_CHAR | TYPE_UNSIGNED);
            int unsigned_int = TYPE_INT | TYPE_UNSIGNED;
            int verified;
            struct MirInsn original_low;
            struct MirInsn original_high;

            setup_endian_memory_proof();
            strcpy(mir.name, names[test]);
            if (test == 1 || (test >= 24 && test <= 27)) {
                memory_proof_instruction(6, MIR_UNARY, 5, 4, -1,
                                         TYPE_CHAR | TYPE_UNSIGNED, 0);
                mir.insns[7].src1 = 5;
                if (test == 1) {
                    mir.insns[5].type = TYPE_CHAR;
                    mir.insns[12].type = TYPE_CHAR;
                    memory_proof_instruction(13, MIR_UNARY, 10, 9, -1,
                                             TYPE_CHAR | TYPE_UNSIGNED, 0);
                    mir.insns[14].src1 = 10;
                } else if (test == 24)
                    mir.insns[6].type = unsigned_int;
                else if (test == 25)
                    mir.insns[6].type = TYPE_CHAR;
                else if (test == 26)
                    mir.insns[6].immediate = '-';
                else {
                    mir.insns[6].src1 = 2;
                    if (variant == 1)
                        mir.insns[7].src1 = 2;
                }
            } else if (test == 2)
                mir.insns[10].immediate = 2;
            else if (test == 3) {
                memory_proof_instruction(9, MIR_ADDRESS, 30, -1, -1, pointer_type, 0);
                strcpy(mir.insns[9].name, "different_memory_proof_bytes");
                mir.insns[11].src1 = 30;
            } else if (test == 4)
                mir.insns[11].immediate = 2;
            else if (test == 5 || test == 6)
                mir.insns[15].immediate = test == 5 ? 7 : 9;
            else if (test == 7) {
                mir.insns[15].opcode = MIR_UNARY;
                mir.insns[15].src1 = 0;
                mir.insns[15].immediate = 0;
            } else if (test == 8) {
                mir.insns[16].immediate = '+';
                if (variant == 1) {
                    mir.insns[16].opcode = MIR_UNARY;
                    mir.insns[16].src2 = -1;
                }
            } else if (test == 9)
                mir.insns[16].type = TYPE_LONG | TYPE_UNSIGNED;
            else if (test == 10)
                mir.insns[16].type = TYPE_INT;
            else if (test >= 11 && test <= 15) {
                int sources[] = {4, 6, 9, 13, 8};

                memory_proof_instruction(20, MIR_UNARY, 15, sources[test - 11],
                                         -1, test == 15 ? pointer_type : unsigned_int, 0);
            } else if (test == 16 || test == 17)
                mir.insns[test == 16 ? 5 : 12].type = TYPE_CHAR;
            else if (test == 18) {
                if (variant == 0)
                    mir.insns[5].memory_size = 2;
                else
                    mir.insns[5].type = unsigned_int;
            } else if (test == 19) {
                mir.insns[5].bit_width = 1;
                mir.insns[5].bit_mask = 1;
            } else if (test == 20)
                mir.insns[5].memory_flags = MIR_MEMORY_FLAG_VOLATILE;
            else if (test == 21) {
                mir.insns[2].has_pointer_qualifiers = 1;
                mir.insns[2].pointee_volatile_mask = 1;
            } else if (test == 22)
                mir.insns[7].type = TYPE_INT;
            else if (test == 23) {
                if (variant == 0)
                    mir.insns[7].type = TYPE_LONG | TYPE_UNSIGNED;
                else
                    mir.insns[7].immediate = '-';
            } else if (test == 28 || test == 29)
                memory_proof_barrier(8, test == 28 ? MIR_STORE_INDIRECT : MIR_CALL);
            else if (test == 30 || test == 31) {
                mir.insns[9].opcode = MIR_LABEL;
                mir.insns[9].label = 1;
                if (test == 31) {
                    memory_proof_instruction(8, MIR_BRANCH_FALSE, -1, 0, -1, TYPE_INT, 0);
                    mir.insns[8].label = 1;
                }
            } else if (test == 32) {
                mir.insns[3].immediate = 1;
                mir.insns[10].immediate = 0;
            } else if (test == 33)
                mir.insns[17].type = TYPE_INT;
            else if (test == 34)
                mir.insns[17].type = TYPE_LONG | TYPE_UNSIGNED;
            original_low = mir.insns[5];
            original_high = mir.insns[12];
            verified = memory_proof_verify();
            ok = verified && ok;
            if (accepted) {
                if (mir.insns[5].opcode != MIR_LOAD_INDIRECT ||
                    mir.insns[5].type != unsigned_int ||
                    mir.insns[5].memory_size != 2 ||
                    mir.insns[5].memory_flags != 0 ||
                    mir.insns[17].opcode != MIR_NOP ||
                    mir.insns[24].src1 != 4 ||
                    mir_definition(14) != NULL ||
                    mir_definition(6) != NULL ||
                    mir_value_use_count(14) != 0 ||
                    mir_value_use_count(6) != 0 ||
                    mir.insns[4].opcode != MIR_INDEX_ADDRESS ||
                    mir.insns[5].src1 != original_low.src1)
                    ok = 0;
                if (mir.insns[12].opcode !=
                    (test == 13 || test == 14 ? MIR_LOAD_INDIRECT : MIR_NOP))
                    ok = 0;
                if (mir.insns[16].opcode != (test == 14 ? MIR_BINARY : MIR_NOP))
                    ok = 0;
                if (test == 13 || test == 14) {
                    if (mir_definition(9) != &mir.insns[12] ||
                        mir.insns[12].type != original_high.type ||
                        mir.insns[12].memory_size != original_high.memory_size ||
                        mir.insns[12].memory_flags != original_high.memory_flags)
                        ok = 0;
                } else if (mir_definition(9) != NULL || mir_value_use_count(9) != 0)
                    ok = 0;
                if (test == 15 && (mir.insns[11].opcode != MIR_INDEX_ADDRESS ||
                                   mir.insns[20].src1 != 8))
                    ok = 0;
                if (test == 13 && mir.insns[20].src1 != 9)
                    ok = 0;
                if (test == 14 && mir.insns[20].src1 != 13)
                    ok = 0;
            } else if (mir.insns[5].opcode != MIR_LOAD_INDIRECT ||
                       mir.insns[12].opcode != MIR_LOAD_INDIRECT ||
                       mir.insns[17].opcode != MIR_BINARY ||
                       mir.insns[24].src1 != 14 ||
                       mir.insns[5].type != original_low.type ||
                       mir.insns[5].memory_size != original_low.memory_size ||
                       mir.insns[5].memory_flags != original_low.memory_flags ||
                       mir.insns[12].type != original_high.type ||
                       mir.insns[12].memory_size != original_high.memory_size ||
                       mir.insns[12].memory_flags != original_high.memory_flags)
                ok = 0;
            ok = memory_proof_idempotent() && ok;
        }
        memory_proof_result(names[test], ok);
    }
}

static void verify_preprocessor_characters(void)
{
    static const struct {
        const char *name;
        const char *literal;
        int value;
    } cases[] = {
        { "plain", "'A'", 65 }, { "newline", "'\\n'", 10 },
        { "return", "'\\r'", 13 }, { "tab", "'\\t'", 9 },
        { "alarm", "'\\a'", 7 }, { "backspace", "'\\b'", 8 },
        { "formfeed", "'\\f'", 12 }, { "vertical-tab", "'\\v'", 11 },
        { "backslash", "'\\\\'", 92 }, { "quote", "'\\''", 39 },
        { "double-quote", "'\\\"'", 34 }, { "question", "'\\?'", 63 },
        { "nul", "'\\0'", 0 }, { "octal-one", "'\\7'", 7 },
        { "octal-two", "'\\77'", 63 }, { "octal-three", "'\\101'", 65 },
        { "octal-byte", "'\\377'", 255 }, { "hex-digit", "'\\x7'", 7 },
        { "hex-upper", "'\\x4A'", 74 }, { "hex-lower", "'\\x4a'", 74 },
        { "hex-letter", "'\\xa'", 10 }, { "hex-byte", "'\\xff'", 255 }
    };
    size_t test;

    for (test = 0; test < sizeof(cases) / sizeof(cases[0]); ++test) {
        char expression[128];
        long value = -1;
        int ok;

        snprintf(expression, sizeof(expression), "%s == %d && %s != %d",
                 cases[test].literal, cases[test].value,
                 cases[test].literal, cases[test].value + 1);
        ok = pp_eval_simple_expr(expression) &&
             parse_charlit_string_value(cases[test].literal, &value) &&
             value == cases[test].value;
        snprintf(expression, sizeof(expression), "%s == %d",
                 cases[test].literal, cases[test].value + 1);
        if (pp_eval_simple_expr(expression))
            ok = 0;
        if (!ok) {
            fprintf(stderr, "FAIL preprocessor character %s\n", cases[test].name);
            ++failures;
        }
    }
}

static void verify_frontend_token_paths(void)
{
    LexState saved_lex = lex_save();
    DeclState saved_decl = g_decl;
    char *saved_src = src;
    long saved_len = src_len;
    int saved_active = pp_active;
    int saved_sp = if_sp;
    int saved_long = g_tok_long_suffix;
    int saved_unsigned = g_tok_unsigned_suffix;
    int saved_defs = ndefs;
    struct Def *saved_macros = xmalloc(sizeof(defs));
    int saved_stack[4][MAX_IFSTACK];
    int *metadata[] = {
        &g_typedef_array_len, &g_typedef_array_dim_count, &g_typedef_base_type,
        &g_typedef_is_func, &g_typedef_has_proto, &g_typedef_funcptr_return_type,
        &g_typedef_proto_nargs, &g_typedef_proto_variadic,
        &g_funcptr_decl_array_len, &g_funcptr_is_funcret_decl,
        &g_funcptr_has_proto, &g_funcptr_return_type,
        &g_funcptr_proto_nargs, &g_funcptr_proto_variadic,
        &g_proto_has, &g_proto_nargs, &g_proto_variadic
    };
    int saved_metadata[sizeof(metadata) / sizeof(metadata[0])];
    int saved_dims[MAX_ARRAY_DIMS];
    int saved_prototypes[3][MAX_PROTO_PARAMS];
    struct Sym *saved_typedef_result = g_typedef_funcptr_result_prototype;
    struct Sym *saved_funcptr_result = g_funcptr_result_prototype;
    const char *tokens[] = { "outer", "inner", "after", "defined", "absent" };
    int depths[] = { 1, 2, 0, 1, 1 };
    const char *suffixes[] = {
        "int f(int (*callback)(int), long) tail",
        "int f(int (*callback)(int)"
    };
    int index;
    int ok = 1;

    for (index = 0; index < (int)(sizeof(metadata) / sizeof(metadata[0])); ++index)
        saved_metadata[index] = *metadata[index];
    memcpy(saved_dims, g_typedef_array_dims, sizeof(saved_dims));
    memcpy(saved_prototypes[0], g_typedef_proto_types, sizeof(g_typedef_proto_types));
    memcpy(saved_prototypes[1], g_funcptr_proto_types, sizeof(g_funcptr_proto_types));
    memcpy(saved_prototypes[2], g_proto_types, sizeof(g_proto_types));
    memcpy(saved_macros, defs, sizeof(defs));
    memcpy(saved_stack[0], if_parent_active, sizeof(if_parent_active));
    memcpy(saved_stack[1], if_this_active, sizeof(if_this_active));
    memcpy(saved_stack[2], if_seen_else, sizeof(if_seen_else));
    memcpy(saved_stack[3], if_branch_taken, sizeof(if_branch_taken));
    add_define("VERIFY_CONDITIONAL", "1");
    src = "#if 1\nouter\n#if 0\nskipped\n#else\ninner\n#endif\n"
          "#elif 1\nskipped_again\n#else\nskipped_else\n#endif\nafter\n"
          "#ifdef VERIFY_CONDITIONAL\ndefined\n#endif\n"
          "#ifndef VERIFY_ABSENT\nabsent\n#endif\n";
    src_len = (long)strlen(src);
    memset(&g_lex, 0, sizeof(g_lex));
    g_lex.line_no = 1;
    if_sp = 0;
    pp_active = 1;
    for (index = 0; index < 5; ++index) {
        next_token();
        if (g_lex.tok.kind != TOK_ID ||
            strcmp(g_lex.tok.text, tokens[index]) ||
            if_sp != depths[index] || !pp_active)
            ok = 0;
    }
    next_token();
    if (g_lex.tok.kind != TOK_EOF || if_sp != 0 || !pp_active)
        ok = 0;
    for (index = 0; index < 2; ++index) {
        int type = 0;
        int size = 0;

        src = (char *)suffixes[index];
        src_len = (long)strlen(src);
        memset(&g_lex, 0, sizeof(g_lex));
        g_lex.line_no = 1;
        next_token();
        /* Concrete-name compatibility parsing, not sizeof(function type). */
        if (!parse_type_name_decl(&type, &size) ||
            type != TYPE_INT || size != 2 ||
            (index == 0 && (g_lex.tok.kind != TOK_ID ||
                           strcmp(g_lex.tok.text, "tail"))) ||
            (index == 1 && (g_lex.tok.kind != TOK_EOF ||
                           g_lex.posi != src_len)))
            ok = 0;
    }
    if (!ok) {
        fprintf(stderr, "FAIL lexer conditional and type-name suffix paths\n");
        ++failures;
    }
    memcpy(defs, saved_macros, sizeof(defs));
    free(saved_macros);
    ndefs = saved_defs;
    memcpy(if_parent_active, saved_stack[0], sizeof(if_parent_active));
    memcpy(if_this_active, saved_stack[1], sizeof(if_this_active));
    memcpy(if_seen_else, saved_stack[2], sizeof(if_seen_else));
    memcpy(if_branch_taken, saved_stack[3], sizeof(if_branch_taken));
    if_sp = saved_sp;
    pp_active = saved_active;
    src = saved_src;
    src_len = saved_len;
    lex_restore(&saved_lex);
    g_decl = saved_decl;
    g_tok_long_suffix = saved_long;
    g_tok_unsigned_suffix = saved_unsigned;
    for (index = 0; index < (int)(sizeof(metadata) / sizeof(metadata[0])); ++index)
        *metadata[index] = saved_metadata[index];
    memcpy(g_typedef_array_dims, saved_dims, sizeof(saved_dims));
    memcpy(g_typedef_proto_types, saved_prototypes[0], sizeof(g_typedef_proto_types));
    memcpy(g_funcptr_proto_types, saved_prototypes[1], sizeof(g_funcptr_proto_types));
    memcpy(g_proto_types, saved_prototypes[2], sizeof(g_proto_types));
    g_typedef_funcptr_result_prototype = saved_typedef_result;
    g_funcptr_result_prototype = saved_funcptr_result;
}

static void verify_global_pointer_write_ownership(void)
{
    struct AstNode nodes[9];
    struct AstNode *statements[1];
    const struct AstNode *member;
    struct Sym *global;
    struct FieldDef *field;
    int saved_globals = nglobals;
    int saved_structs = nstruct_defs;
    int saved_fields = nfield_defs;
    char saved_function[sizeof(g_current_compiling_func)];
    const char *names[] = {
        "verify_hoist_external", "verify_hoist_self",
        "verify_hoist_unwritten", "verify_hoist_twice"
    };
    const char *sources[] = {
        "void writer() { verify_hoist_external = 0; }\n",
        "void reader() { verify_hoist_self = 0; }\n",
        "",
        "void writer() { verify_hoist_twice = 0; verify_hoist_twice = 0; }\n"
    };
    int sid = add_struct_def("verify_hoist_record", 1, 0);
    int index;
    int ok = 1;

    memcpy(saved_function, g_current_compiling_func, sizeof(saved_function));
    if (nfield_defs >= MAX_FIELDS)
        fatal("field capacity in global ownership test");
    field = &field_defs[nfield_defs++];
    memset(field, 0, sizeof(*field));
    strcpy(field->name, "bytes");
    field->parent_struct_id = sid;
    field->type = TYPE_CHAR | TYPE_PTR;
    memset(nodes, 0, sizeof(nodes));
    nodes[0].kind = AST_FOR;
    nodes[0].d = &nodes[1];
    nodes[1].kind = AST_COMPOUND;
    nodes[1].list = statements;
    nodes[1].list_len = 1;
    nodes[1].list_cap = 1;
    statements[0] = &nodes[2];
    nodes[2].kind = AST_EXPR_STMT;
    nodes[2].a = &nodes[3];
    nodes[3].kind = AST_ASSIGN;
    nodes[3].op = '=';
    nodes[3].type = TYPE_CHAR | TYPE_PTR;
    nodes[3].a = &nodes[4];
    nodes[3].b = &nodes[5];
    nodes[4].kind = AST_IDENT;
    nodes[4].sval = "cursor";
    nodes[4].type = TYPE_CHAR | TYPE_PTR;
    nodes[5].kind = AST_UNARY;
    nodes[5].op = '&';
    nodes[5].type = TYPE_CHAR | TYPE_PTR;
    nodes[5].a = &nodes[6];
    nodes[6].kind = AST_INDEX;
    nodes[6].a = &nodes[7];
    nodes[6].b = &nodes[8];
    nodes[6].type = TYPE_CHAR;
    nodes[7].kind = AST_MEMBER;
    nodes[7].op = TOK_ARROW;
    nodes[7].sval = field->name;
    nodes[7].type = TYPE_CHAR | TYPE_PTR;
    nodes[8].kind = AST_IDENT;
    nodes[8].sval = "index";
    nodes[8].type = TYPE_INT;
    {
        struct AstNode base;
        memset(&base, 0, sizeof(base));
        base.kind = AST_IDENT;
        nodes[7].a = &base;
        strcpy(g_current_compiling_func, "reader");
        for (index = 0; index < 4; ++index) {
            int type = 0;
            int accepted;

            global = add_global(names[index],
                                type_add_ptr(make_struct_type(sid)), SC_GLOBAL);
            global->is_static = 1;
            base.sval = global->name;
            base.type = global->type;
            scan_global_write_info_for_source(sources[index]);
            member = NULL;
            accepted = ast_for_hoist_global_member_value_supported(
                &nodes[0], &member, &type);
            if (global_text_write_count(global->name) !=
                    (index == 2 ? 0 : index == 3 ? 2 : 1) ||
                accepted != (index == 0) ||
                (accepted && (member != &nodes[7] ||
                              type != (TYPE_CHAR | TYPE_PTR))))
                ok = 0;
        }
    }
    if (!ok) {
        fprintf(stderr, "FAIL global pointer single-write ownership\n");
        ++failures;
    }
    memcpy(g_current_compiling_func, saved_function, sizeof(saved_function));
    nglobals = saved_globals;
    nstruct_defs = saved_structs;
    nfield_defs = saved_fields;
}

static void setup_phi_indirect_call(
    int left_has_proto, int left_nargs,
    int right_has_proto, int right_nargs, int argument_type)
{
    struct Sym left;
    struct Sym right;

    memset(&left, 0, sizeof(left));
    strcpy(left.name, "phi_callback_left");
    left.type = TYPE_INT | TYPE_PTR;
    left.storage = SC_LOCAL;
    left.offset = -2;
    left.is_funcptr = 1;
    left.funcptr_return_type = TYPE_INT;
    left.has_proto = left_has_proto;
    left.proto_nargs = left_nargs;
    left.proto_types[0] = TYPE_LONG;
    memset(&right, 0, sizeof(right));
    strcpy(right.name, "phi_callback_right");
    right.type = TYPE_INT | TYPE_PTR;
    right.storage = SC_LOCAL;
    right.offset = -4;
    right.is_funcptr = 1;
    right.funcptr_return_type = TYPE_INT;
    right.has_proto = right_has_proto;
    right.proto_nargs = right_nargs;
    right.proto_types[0] = TYPE_LONG;
    right.proto_types[1] = TYPE_LONG;

    setup(14, 6, 4);
    mir_note_declared_symbol(&left);
    mir_note_declared_symbol(&right);
    mir.next_call_id = 1;
    mir.insns[2].opcode = MIR_BRANCH_FALSE;
    mir.insns[2].src1 = 0;
    mir.insns[2].label = 1;
    mir.insns[3].opcode = MIR_LABEL;
    mir.insns[3].label = 2;
    mir.insns[4].opcode = MIR_LOAD;
    mir.insns[4].dst = 1;
    mir.insns[4].type = left.type;
    strcpy(mir.insns[4].name, left.name);
    mir.insns[5].opcode = MIR_JUMP;
    mir.insns[5].label = 3;
    mir.insns[6].opcode = MIR_LABEL;
    mir.insns[6].label = 1;
    mir.insns[7].opcode = MIR_LOAD;
    mir.insns[7].dst = 2;
    mir.insns[7].type = right.type;
    strcpy(mir.insns[7].name, right.name);
    mir.insns[8].opcode = MIR_LABEL;
    mir.insns[8].label = 3;
    mir.insns[9].opcode = MIR_PHI;
    mir.insns[9].dst = 3;
    mir.insns[9].src1 = 1;
    mir.insns[9].src2 = 2;
    mir.insns[9].type = left.type;
    mir.insns[9].phi_pred1 = 2;
    mir.insns[9].phi_pred2 = 1;
    mir.insns[10].opcode = MIR_CONST;
    mir.insns[10].dst = 4;
    mir.insns[10].type = argument_type;
    mir.insns[11].opcode = MIR_ARG;
    mir.insns[11].src1 = 4;
    mir.insns[11].type = argument_type;
    mir.insns[11].secondary_offset = 0;
    mir.insns[12].opcode = MIR_CALL;
    mir.insns[12].dst = 5;
    mir.insns[12].src1 = 3;
    mir.insns[12].type = TYPE_INT;
    mir.insns[12].secondary_offset = 0;
    strcpy(mir.insns[12].name, "<indirect>");
    mir.insns[13].src1 = 5;
}

static void setup_recorded_indirect_call(
    const struct Sym *prototype, int argument_type)
{
    setup(6, 3, 1);
    mir.next_call_id = 1;
    mir_record_call_signature(0, prototype);
    mir.insns[2].opcode = MIR_UNARY;
    mir.insns[2].dst = 1;
    mir.insns[2].src1 = 0;
    mir.insns[2].type = TYPE_INT | TYPE_PTR;
    mir.insns[3].opcode = MIR_ARG;
    mir.insns[3].src1 = 0;
    mir.insns[3].type = argument_type;
    mir.insns[3].secondary_offset = 0;
    mir.insns[4].opcode = MIR_CALL;
    mir.insns[4].dst = 2;
    mir.insns[4].src1 = 1;
    mir.insns[4].type = TYPE_INT;
    mir.insns[4].secondary_offset = 0;
    strcpy(mir.insns[4].name, "<indirect>");
    mir.insns[5].src1 = 2;
}

static int ast_assignment_probe(
    struct AstNode *assign, struct AstNode *lhs,
    struct AstNode *rhs, int op)
{
    memset(assign, 0, sizeof(*assign));
    assign->kind = AST_ASSIGN;
    assign->op = op;
    assign->a = lhs;
    assign->b = rhs;
    assign->type = lhs->type;
    ast_support_cache_begin();
    return ast_expr_supported(assign);
}

static int expect_ast_assignment_support(
    const char *name, struct AstNode *assign, struct AstNode *lhs,
    struct AstNode *rhs, int op, int expected)
{
    int actual = ast_assignment_probe(assign, lhs, rhs, op);
    if (actual == expected)
        return 1;
    fprintf(stderr, "FAIL AST assignment support %s: got %d expected %d\n",
            name, actual, expected);
    return 0;
}

static void check_ast_binary_fold(
    const char *name, int op,
    int left_type, long left_value,
    int right_type, long right_value,
    int expected_ok, long expected_value)
{
    struct AstNode left;
    struct AstNode right;
    struct AstNode binary;
    long value = 0x13579bdfL;
    int ok;

    memset(&left, 0, sizeof(left));
    memset(&right, 0, sizeof(right));
    memset(&binary, 0, sizeof(binary));
    left.kind = AST_INT_LIT;
    left.type = left_type;
    left.ival = left_value;
    right.kind = AST_INT_LIT;
    right.type = right_type;
    right.ival = right_value;
    binary.kind = AST_BINARY;
    binary.op = op;
    binary.a = &left;
    binary.b = &right;

    ok = ast_const_scalar_fold(&binary, &value);
    if (ok != expected_ok ||
        (expected_ok ? value != expected_value : value != 0x13579bdfL)) {
        fprintf(stderr, "FAIL %s: ok=%d value=%ld\n", name, ok, value);
        ++failures;
    }
}

static void check_ast_bool_cast_fold(const char *name, long input)
{
    struct AstNode value;
    struct AstNode cast;
    struct AstNode zero;
    struct AstNode binary;
    volatile long runtime_input = input;
    long expected_value = (_Bool)runtime_input;
    long folded = 0x13579bdfL;
    int ok;

    memset(&value, 0, sizeof(value));
    memset(&cast, 0, sizeof(cast));
    memset(&zero, 0, sizeof(zero));
    memset(&binary, 0, sizeof(binary));
    value.kind = AST_INT_LIT;
    value.type = TYPE_INT;
    value.ival = input;
    cast.kind = AST_CAST;
    cast.type = TYPE_BOOL;
    cast.a = &value;
    zero.kind = AST_INT_LIT;
    zero.type = TYPE_INT;
    binary.kind = AST_BINARY;
    binary.op = '+';
    binary.a = &cast;
    binary.b = &zero;

    ok = ast_const_scalar_fold(&binary, &folded);
    if (!ok || folded != expected_value) {
        fprintf(stderr, "FAIL %s: ok=%d value=%ld\n", name, ok, folded);
        ++failures;
    }
}

static void verify_ast_binary_folds(void)
{
    int int_pointer = type_add_ptr(TYPE_INT);
    int struct_type = TYPE_STRUCT | (1 << STRUCT_SHIFT);

    check_ast_binary_fold("signed int arithmetic shift", TOK_SHR,
                          TYPE_INT, -32768L, TYPE_INT, 15L, 1, -1L);
    check_ast_binary_fold("unsigned int logical shift", TOK_SHR,
                          TYPE_INT | TYPE_UNSIGNED, 0x8000L,
                          TYPE_INT, 15L, 1, 1L);
    check_ast_binary_fold("signed long arithmetic shift", TOK_SHR,
                          TYPE_LONG, (-2147483647L - 1L),
                          TYPE_INT, 31L, 1, -1L);
    check_ast_binary_fold("unsigned wrap", '+',
                          TYPE_INT | TYPE_UNSIGNED, 65535L,
                          TYPE_INT, 1L, 1, 0L);
    check_ast_binary_fold("usual arithmetic conversion", TOK_EQ,
                          TYPE_INT, -1L, TYPE_INT | TYPE_UNSIGNED,
                          65535L, 1, 1L);

    check_ast_binary_fold("negative shift count", TOK_SHL,
                          TYPE_INT, 1L, TYPE_INT, -1L, 0, 0L);
    check_ast_binary_fold("int-width shift count", TOK_SHL,
                          TYPE_INT, 1L, TYPE_INT, 16L, 0, 0L);
    check_ast_binary_fold("long-width shift count", TOK_SHR,
                          TYPE_LONG, 1L, TYPE_INT, 32L, 0, 0L);
    check_ast_binary_fold("division by zero", '/',
                          TYPE_INT, 7L, TYPE_INT, 0L, 0, 0L);
    check_ast_binary_fold("signed division overflow", '/',
                          TYPE_INT, -32768L, TYPE_INT, -1L, 0, 0L);

    check_ast_binary_fold("float left shift operand", TOK_SHL,
                          TYPE_FLOAT, 1L, TYPE_INT, 1L, 0, 0L);
    check_ast_binary_fold("float right shift operand", TOK_SHL,
                          TYPE_INT, 1L, TYPE_FLOAT, 1L, 0, 0L);
    check_ast_binary_fold("pointer arithmetic operand", '+',
                          int_pointer, 1L, TYPE_INT, 1L, 0, 0L);
    check_ast_binary_fold("pointer shift count", TOK_SHL,
                          TYPE_INT, 1L, int_pointer, 1L, 0, 0L);
    check_ast_binary_fold("void arithmetic operand", '+',
                          TYPE_VOID, 1L, TYPE_INT, 1L, 0, 0L);
    check_ast_binary_fold("struct arithmetic operand", '+',
                          struct_type, 1L, TYPE_INT, 1L, 0, 0L);

    check_ast_bool_cast_fold("positive bool cast", 2L);
    check_ast_bool_cast_fold("negative bool cast", -7L);
    check_ast_bool_cast_fold("zero bool cast", 0L);
}

static void verify_ast_assignment_support(void)
{
    static const int compound_ops[] = {
        TOK_ADDEQ, TOK_SUBEQ, TOK_MULEQ, TOK_DIVEQ, TOK_MODEQ,
        TOK_ANDEQ, TOK_OREQ, TOK_XOREQ, TOK_SHLEQ, TOK_SHREQ
    };
    struct AstNode assign;
    struct AstNode lhs;
    struct AstNode integer;
    struct AstNode wide;
    struct AstNode real;
    struct AstNode invalid_lvalue;
    struct AstNode unsupported_rhs;
    struct AstNode index;
    struct AstNode inner_index;
    struct AstNode dereference;
    struct AstNode address;
    struct AstNode member;
    struct AstNode owner;
    struct AstNode owner_pointer;
    struct AstNode pointer_rhs;
    struct Sym *symbol;
    int saved_dead = expr_result_dead;
    int item;
    int ok = 1;

    memset(&lhs, 0, sizeof(lhs));
    memset(&integer, 0, sizeof(integer));
    memset(&wide, 0, sizeof(wide));
    memset(&real, 0, sizeof(real));
    memset(&invalid_lvalue, 0, sizeof(invalid_lvalue));
    memset(&unsupported_rhs, 0, sizeof(unsupported_rhs));
    memset(&index, 0, sizeof(index));
    memset(&inner_index, 0, sizeof(inner_index));
    memset(&dereference, 0, sizeof(dereference));
    memset(&address, 0, sizeof(address));
    memset(&member, 0, sizeof(member));
    memset(&owner, 0, sizeof(owner));
    memset(&owner_pointer, 0, sizeof(owner_pointer));
    memset(&pointer_rhs, 0, sizeof(pointer_rhs));
    lhs.kind = AST_IDENT;
    integer.kind = AST_INT_LIT;
    integer.type = TYPE_INT;
    integer.ival = 3;
    wide.kind = AST_INT_LIT;
    wide.type = TYPE_LONG;
    wide.ival = 5;
    real.kind = AST_FLOAT_LIT;
    real.type = TYPE_FLOAT;
    expr_result_dead = 1;

    lhs.type = TYPE_INT;
    lhs.sval = "__missing_assignment_symbol";
    ok = ok && !ast_assignment_probe(
        &assign, &lhs, &integer, '=');
    ok = ok && !ast_assignment_probe(
        &assign, &lhs, &integer, '?');

    invalid_lvalue.kind = AST_INT_LIT;
    invalid_lvalue.type = TYPE_INT;
    ok = ok && !ast_assignment_probe(
        &assign, &invalid_lvalue, &integer, '=');
    dereference.kind = AST_UNARY;
    dereference.op = '*';
    dereference.a = &invalid_lvalue;
    dereference.type = TYPE_INT;
    ok = ok && !ast_assignment_probe(
        &assign, &dereference, &integer, '=');
    index.kind = AST_INDEX;
    index.a = &invalid_lvalue;
    index.b = &integer;
    index.type = TYPE_INT;
    ok = ok && !ast_assignment_probe(
        &assign, &index, &integer, '=');

    symbol = add_global(
        "verify_assignment_word", TYPE_INT, SC_GLOBAL);
    lhs.sval = symbol->name;
    lhs.sym = symbol;
    ok = ok && ast_assignment_probe(
        &assign, &lhs, &integer, '=');
    unsupported_rhs.kind = AST_BREAK;
    unsupported_rhs.type = TYPE_INT;
    ok = ok && !ast_assignment_probe(
        &assign, &lhs, &unsupported_rhs, '=');
    for (item = 0;
         item < (int)(sizeof(compound_ops) / sizeof(compound_ops[0]));
         ++item)
        ok = ok && ast_assignment_probe(
            &assign, &lhs, &integer, compound_ops[item]);

    symbol = add_global(
        "verify_assignment_long", TYPE_LONG, SC_GLOBAL);
    lhs.type = TYPE_LONG;
    lhs.sval = symbol->name;
    lhs.sym = symbol;
    ok = ok && ast_assignment_probe(&assign, &lhs, &wide, '=') &&
         ast_assignment_probe(&assign, &lhs, &integer, '=') &&
         ast_assignment_probe(&assign, &lhs, &real, '=') &&
         ast_assignment_probe(&assign, &lhs, &wide, TOK_ADDEQ) &&
         ast_assignment_probe(&assign, &lhs, &integer, TOK_SHLEQ);

    for (item = 0;
         item < (int)(sizeof(compound_ops) / sizeof(compound_ops[0]));
         ++item)
        ok = expect_ast_assignment_support(
            "integer compound float operand", &assign, &lhs, &real,
            compound_ops[item], item < 4) && ok;

    symbol = add_global(
        "verify_assignment_float", TYPE_FLOAT, SC_GLOBAL);
    lhs.type = TYPE_FLOAT;
    lhs.sval = symbol->name;
    lhs.sym = symbol;
    ok = ok && ast_assignment_probe(&assign, &lhs, &real, '=') &&
         ast_assignment_probe(&assign, &lhs, &integer, '=') &&
         ast_assignment_probe(&assign, &lhs, &wide, '=') &&
         ast_assignment_probe(&assign, &lhs, &real, TOK_MULEQ) &&
         !ast_assignment_probe(&assign, &lhs, &real, TOK_MODEQ);

    symbol = add_global(
        "verify_assignment_array", TYPE_INT, SC_GLOBAL);
    symbol->is_array = 1;
    symbol->array_len = 2;
    symbol->elem_size = 2;
    lhs.type = TYPE_INT;
    lhs.sval = symbol->name;
    lhs.sym = symbol;
    ok = ok && !ast_assignment_probe(
        &assign, &lhs, &integer, '=');
    symbol->is_array = 0;
    symbol->is_const_value = 1;
    ok = ok && !ast_assignment_probe(
        &assign, &lhs, &integer, '=');

    symbol = add_global(
        "verify_assignment_pointer", type_add_ptr(TYPE_INT), SC_GLOBAL);
    lhs.type = symbol->type;
    lhs.sval = symbol->name;
    lhs.sym = symbol;
    integer.ival = 0;
    ok = ok && ast_assignment_probe(
        &assign, &lhs, &integer, '=');
    integer.ival = 3;
    ok = ok && !ast_assignment_probe(
        &assign, &lhs, &integer, '=');

    symbol = add_global(
        "verify_assignment_pointer_rhs", type_add_ptr(TYPE_INT), SC_GLOBAL);
    pointer_rhs.kind = AST_IDENT;
    pointer_rhs.type = symbol->type;
    pointer_rhs.sval = symbol->name;
    pointer_rhs.sym = symbol;

    symbol = add_global(
        "verify_assignment_pointer_array", type_add_ptr(TYPE_INT), SC_GLOBAL);
    symbol->is_array = 1;
    symbol->dim_count = 1;
    symbol->dims[0] = 2;
    symbol->array_len = 2;
    symbol->elem_size = 2;
    lhs.type = symbol->type;
    lhs.sval = symbol->name;
    lhs.sym = symbol;
    index.kind = AST_INDEX;
    index.a = &lhs;
    index.b = &integer;
    index.type = symbol->type;
    integer.ival = 0;
    ok = ok && ast_assignment_probe(
        &assign, &index, &integer, '=');
    ok = expect_ast_assignment_support(
        "pointer array +=", &assign, &index, &integer, TOK_ADDEQ, 1) && ok;
    ok = expect_ast_assignment_support(
        "pointer array -=", &assign, &index, &integer, TOK_SUBEQ, 1) && ok;
    ok = expect_ast_assignment_support(
        "pointer array invalid operator", &assign, &index, &integer,
        TOK_MULEQ, 0) && ok;
    ok = expect_ast_assignment_support(
        "pointer array invalid pointer rhs", &assign, &index, &pointer_rhs,
        TOK_ADDEQ, 0) && ok;
    expr_result_dead = 0;
    ok = expect_ast_assignment_support(
        "pointer array live result", &assign, &index, &integer,
        TOK_ADDEQ, 0) && ok;
    expr_result_dead = 1;
    integer.ival = 3;
    ok = ok && !ast_assignment_probe(
        &assign, &index, &integer, '=');

    symbol = add_global(
        "verify_assignment_pointer_row", type_add_ptr(TYPE_INT), SC_GLOBAL);
    symbol->dim_count = 1;
    symbol->dims[0] = 4;
    lhs.type = symbol->type;
    lhs.sval = symbol->name;
    lhs.sym = symbol;
    dereference.kind = AST_UNARY;
    dereference.op = '*';
    dereference.a = &lhs;
    dereference.type = TYPE_INT;
    index.a = &dereference;
    index.type = TYPE_INT;
    ok = ok && ast_assignment_probe(
        &assign, &index, &integer, '=');

    symbol = add_global(
        "verify_assignment_pointer_pointer_row",
        type_add_ptr(type_add_ptr(TYPE_INT)), SC_GLOBAL);
    symbol->dim_count = 1;
    symbol->dims[0] = 4;
    lhs.type = symbol->type;
    lhs.sval = symbol->name;
    lhs.sym = symbol;
    dereference.a = &lhs;
    dereference.type = type_add_ptr(TYPE_INT);
    index.a = &dereference;
    index.type = type_add_ptr(TYPE_INT);
    integer.ival = 0;
    ok = ok && ast_assignment_probe(
        &assign, &index, &integer, '=');
    ok = expect_ast_assignment_support(
        "dereferenced pointer row +=", &assign, &index, &integer,
        TOK_ADDEQ, 1) && ok;
    ok = expect_ast_assignment_support(
        "dereferenced pointer row -=", &assign, &index, &integer,
        TOK_SUBEQ, 1) && ok;
    integer.ival = 3;
    ok = ok && !ast_assignment_probe(
        &assign, &index, &integer, '=');

    symbol = add_global(
        "verify_assignment_pointer_expr_base", TYPE_INT, SC_GLOBAL);
    lhs.type = symbol->type;
    lhs.sval = symbol->name;
    lhs.sym = symbol;
    address.kind = AST_UNARY;
    address.op = '&';
    address.a = &lhs;
    address.type = type_add_ptr(TYPE_INT);
    index.a = &address;
    index.type = TYPE_INT;
    ok = ok && ast_assignment_probe(
        &assign, &index, &integer, '=');
    ok = expect_ast_assignment_support(
        "address expression integer compound", &assign, &index, &integer,
        TOK_ADDEQ, 1) && ok;

    symbol = add_global(
        "verify_assignment_pointer_expr_pointer",
        type_add_ptr(TYPE_INT), SC_GLOBAL);
    lhs.type = symbol->type;
    lhs.sval = symbol->name;
    lhs.sym = symbol;
    address.a = &lhs;
    address.type = type_add_ptr(symbol->type);
    index.a = &address;
    index.type = symbol->type;
    integer.ival = 0;
    ok = ok && ast_assignment_probe(
        &assign, &index, &integer, '=');
    ok = expect_ast_assignment_support(
        "pointer expression index +=", &assign, &index, &integer,
        TOK_ADDEQ, 1) && ok;
    ok = expect_ast_assignment_support(
        "pointer expression index -=", &assign, &index, &integer,
        TOK_SUBEQ, 1) && ok;
    integer.ival = 3;
    ok = ok && !ast_assignment_probe(
        &assign, &index, &integer, '=');

    symbol = add_global(
        "verify_assignment_nd_pointer", type_add_ptr(TYPE_INT), SC_GLOBAL);
    symbol->is_array = 1;
    symbol->dim_count = 2;
    symbol->dims[0] = 2;
    symbol->dims[1] = 2;
    symbol->array_len = 2;
    symbol->elem_size = 4;
    lhs.type = symbol->type;
    lhs.sval = symbol->name;
    lhs.sym = symbol;
    inner_index.kind = AST_INDEX;
    inner_index.a = &lhs;
    inner_index.b = &integer;
    inner_index.type = symbol->type;
    index.a = &inner_index;
    index.type = symbol->type;
    integer.ival = 0;
    ok = ok && ast_assignment_probe(
        &assign, &index, &integer, '=');
    ok = expect_ast_assignment_support(
        "multidimensional pointer index +=", &assign, &index, &integer,
        TOK_ADDEQ, 1) && ok;
    ok = expect_ast_assignment_support(
        "multidimensional pointer index -=", &assign, &index, &integer,
        TOK_SUBEQ, 1) && ok;
    integer.ival = 3;
    ok = ok && !ast_assignment_probe(
        &assign, &index, &integer, '=');
    expr_result_dead = 0;
    ok = expect_ast_assignment_support(
        "multidimensional pointer index live result", &assign, &index,
        &integer, TOK_ADDEQ, 0) && ok;
    expr_result_dead = 1;

    symbol = add_global(
        "verify_assignment_dereferenced_pointer",
        type_add_ptr(type_add_ptr(TYPE_INT)), SC_GLOBAL);
    lhs.type = symbol->type;
    lhs.sval = symbol->name;
    lhs.sym = symbol;
    dereference.a = &lhs;
    dereference.type = type_add_ptr(TYPE_INT);
    integer.ival = 1;
    ok = expect_ast_assignment_support(
        "dereferenced pointer +=", &assign, &dereference, &integer,
        TOK_ADDEQ, 1) && ok;
    ok = expect_ast_assignment_support(
        "dereferenced pointer -=", &assign, &dereference, &integer,
        TOK_SUBEQ, 1) && ok;
    ok = expect_ast_assignment_support(
        "dereferenced pointer invalid operator", &assign, &dereference,
        &integer, TOK_SHLEQ, 0) && ok;
    ok = expect_ast_assignment_support(
        "dereferenced pointer invalid pointer rhs", &assign, &dereference,
        &pointer_rhs, TOK_SUBEQ, 0) && ok;
    expr_result_dead = 0;
    ok = expect_ast_assignment_support(
        "dereferenced pointer live result", &assign, &dereference, &integer,
        TOK_SUBEQ, 0) && ok;
    expr_result_dead = 1;

    symbol = add_global(
        "verify_assignment_nd_long", TYPE_LONG, SC_GLOBAL);
    symbol->is_array = 1;
    symbol->dim_count = 2;
    symbol->dims[0] = 2;
    symbol->dims[1] = 2;
    symbol->array_len = 2;
    symbol->elem_size = 8;
    lhs.type = symbol->type;
    lhs.sval = symbol->name;
    lhs.sym = symbol;
    inner_index.a = &lhs;
    inner_index.type = symbol->type;
    index.type = symbol->type;
    ok = ok && ast_assignment_probe(
        &assign, &index, &wide, '=') &&
         ast_assignment_probe(
             &assign, &index, &integer, TOK_SHLEQ);

    symbol = add_global(
        "verify_assignment_nd_float", TYPE_FLOAT, SC_GLOBAL);
    symbol->is_array = 1;
    symbol->dim_count = 2;
    symbol->dims[0] = 2;
    symbol->dims[1] = 2;
    symbol->array_len = 2;
    symbol->elem_size = 8;
    lhs.type = symbol->type;
    lhs.sval = symbol->name;
    lhs.sym = symbol;
    inner_index.a = &lhs;
    inner_index.type = symbol->type;
    index.type = symbol->type;
    ok = ok && ast_assignment_probe(
        &assign, &index, &real, '=') &&
         ast_assignment_probe(
             &assign, &index, &real, TOK_MULEQ);

    if (nfield_defs + 2 < MAX_FIELDS) {
        struct FieldDef *pointer_field;
        struct FieldDef *bitfield;
        struct FieldDef *bool_field;
        int sid = add_struct_def("verify_assignment_record", 1, 0);

        pointer_field = &field_defs[nfield_defs++];
        memset(pointer_field, 0, sizeof(*pointer_field));
        strcpy(pointer_field->name, "pointer");
        pointer_field->parent_struct_id = sid;
        pointer_field->type = type_add_ptr(TYPE_INT);
        symbol = add_global(
            "verify_assignment_record_value", make_struct_type(sid), SC_GLOBAL);
        owner.kind = AST_IDENT;
        owner.type = symbol->type;
        owner.sval = symbol->name;
        owner.sym = symbol;
        symbol = add_global(
            "verify_assignment_record_pointer",
            type_add_ptr(make_struct_type(sid)), SC_GLOBAL);
        owner_pointer.kind = AST_IDENT;
        owner_pointer.type = symbol->type;
        owner_pointer.sval = symbol->name;
        owner_pointer.sym = symbol;
        member.kind = AST_MEMBER;
        member.op = '.';
        member.a = &owner;
        member.sval = pointer_field->name;
        member.type = pointer_field->type;
        /* Direct struct-member pointer compounds (`box.pointer += 1`,
         * `boxp->pointer -= 1`) are classified independently of the
         * member-array indexing cases below. */
        integer.ival = 1;
        ok = expect_ast_assignment_support(
            "member pointer +=", &assign, &member, &integer,
            TOK_ADDEQ, 1) && ok;
        member.op = TOK_ARROW;
        member.a = &owner_pointer;
        ok = expect_ast_assignment_support(
            "arrow member pointer -=", &assign, &member, &integer,
            TOK_SUBEQ, 1) && ok;
        integer.ival = 0;
        ok = expect_ast_assignment_support(
            "arrow member pointer invalid rhs", &assign, &member, &pointer_rhs,
            TOK_ADDEQ, 0) && ok;
        member.op = '.';
        member.a = &owner;
        index.a = &member;
        index.type = TYPE_INT;
        ok = ok && ast_assignment_probe(
            &assign, &index, &integer, '=');

        bitfield = &field_defs[nfield_defs++];
        memset(bitfield, 0, sizeof(*bitfield));
        strcpy(bitfield->name, "flags");
        bitfield->parent_struct_id = sid;
        bitfield->type = TYPE_INT | TYPE_UNSIGNED;
        bitfield->bit_width = 5;
        bitfield->bit_mask = 0x1f;
        member.sval = bitfield->name;
        member.type = bitfield->type;
        /* Bitfield stores convert assignments and narrow wide compounds
         * through the masked store tail. */
        ok = expect_ast_assignment_support(
            "bitfield float assignment", &assign, &member, &real,
            '=', 1) && ok;
        integer.ival = 1;
        ok = expect_ast_assignment_support(
            "bitfield shift assignment", &assign, &member, &integer,
            TOK_SHLEQ, 1) && ok;

        for (item = 0;
             item < (int)(sizeof(compound_ops) / sizeof(compound_ops[0]));
             ++item)
            ok = expect_ast_assignment_support(
                "bitfield compound wide operand", &assign, &member, &wide,
                compound_ops[item], 1) && ok;

        bool_field = &field_defs[nfield_defs++];
        memset(bool_field, 0, sizeof(*bool_field));
        strcpy(bool_field->name, "ready");
        bool_field->parent_struct_id = sid;
        bool_field->type = TYPE_BOOL;
        member.sval = bool_field->name;
        member.type = bool_field->type;
        ok = expect_ast_assignment_support(
            "bool member float assignment", &assign, &member, &real,
            '=', 1) && ok;
        ok = expect_ast_assignment_support(
            "bool member compound conversion", &assign, &member, &integer,
            TOK_ADDEQ, 1) && ok;

        member.sval = pointer_field->name;
        pointer_field->type = type_add_ptr(pointer_field->type);
        member.type = pointer_field->type;
        index.type = type_decay_ptr(pointer_field->type);
        integer.ival = 0;
        ok = ok && ast_assignment_probe(
            &assign, &index, &integer, '=');
        ok = expect_ast_assignment_support(
            "member pointer index +=", &assign, &index, &integer,
            TOK_ADDEQ, 1) && ok;
        ok = expect_ast_assignment_support(
            "member pointer index -=", &assign, &index, &integer,
            TOK_SUBEQ, 1) && ok;
        ok = expect_ast_assignment_support(
            "member pointer index invalid rhs", &assign, &index, &pointer_rhs,
            TOK_ADDEQ, 0) && ok;
        integer.ival = 3;
    } else {
        ok = 0;
    }

    symbol = add_global(
        "verify_assignment_pointer_ident_compound",
        type_add_ptr(TYPE_INT), SC_GLOBAL);
    lhs.type = symbol->type;
    lhs.sval = symbol->name;
    lhs.sym = symbol;
    /* Pointer identifiers allow dead-result `+=`/`-=` through the general
     * compound tail, but not when the assignment's result is live. */
    integer.ival = 1;
    ok = expect_ast_assignment_support(
        "pointer ident +=", &assign, &lhs, &integer, TOK_ADDEQ, 1) && ok;
    expr_result_dead = 0;
    ok = expect_ast_assignment_support(
        "pointer ident live result", &assign, &lhs, &integer, TOK_ADDEQ, 0)
         && ok;
    expr_result_dead = 1;

    symbol = add_global(
        "verify_assignment_long_pointer_value",
        type_add_ptr(TYPE_LONG), SC_GLOBAL);
    lhs.type = symbol->type;
    lhs.sval = symbol->name;
    lhs.sym = symbol;
    dereference.a = &lhs;
    dereference.type = TYPE_LONG;
    /* Dereferenced long lvalues accept the wide shift compound path. */
    ok = expect_ast_assignment_support(
        "dereferenced long shift assignment", &assign, &dereference, &integer,
        TOK_SHREQ, 1) && ok;

    symbol = add_global(
        "verify_assignment_float_pointer_value",
        type_add_ptr(TYPE_FLOAT), SC_GLOBAL);
    lhs.type = symbol->type;
    lhs.sval = symbol->name;
    lhs.sym = symbol;
    dereference.a = &lhs;
    dereference.type = TYPE_FLOAT;
    /* Dereferenced float lvalues admit arithmetic compounds but still reject
     * unsupported operators like `%=`. */
    ok = expect_ast_assignment_support(
        "dereferenced float compound", &assign, &dereference, &wide,
        TOK_ADDEQ, 1) && ok;
    ok = expect_ast_assignment_support(
        "dereferenced float modulus rejection", &assign, &dereference, &real,
        TOK_MODEQ, 0) && ok;

    expr_result_dead = saved_dead;
    if (!ok) {
        fprintf(stderr, "FAIL AST assignment support matrix\n");
        ++failures;
    }
}

static void verify_call_lowering_preflight(void)
{
    struct AstNode call;
    struct AstNode callee;
    struct AstNode argument;
    struct AstNode indirect_callee[2];
    struct AstNode *arguments[1];
    struct Sym *indirect_symbol;
    int call_id;
    int case_index;
    int instruction;
    int value;

    memset(&call, 0, sizeof(call));
    memset(&callee, 0, sizeof(callee));
    memset(&argument, 0, sizeof(argument));
    memset(indirect_callee, 0, sizeof(indirect_callee));
    call.kind = AST_CALL;
    call.type = TYPE_INT;
    callee.kind = AST_IDENT;
    callee.type = TYPE_INT;
    callee.sval = "verify_missing_callee";
    argument.kind = AST_INT_LIT;
    argument.type = TYPE_INT;
    for (case_index = 0; case_index < 5; ++case_index) {
        callee.sval = case_index == 3 ? NULL : "verify_missing_callee";
        call.a = case_index == 0 ? NULL : &callee;
        call.list_len =
            case_index == 1 || case_index == 2 || case_index == 4 ? 1 : 0;
        call.list_cap = case_index == 1 || case_index == 2 ? 1 : 0;
        arguments[0] = case_index == 4 ? &argument : NULL;
        call.list = case_index == 2 || case_index == 4 ? arguments : NULL;
        mir_begin_function(
            "verify_malformed_call", "_verify_malformed_call",
            EMIT_SINK_FINAL, 0, 0, 0);
        instruction = mir.count;
        value = mir.next_value;
        call_id = mir.next_call_id;
        mir_capture_discarded_expr(&call);
        if (mir.count != instruction + 1 || mir.next_value != value + 1 ||
            mir.next_call_id != call_id ||
            mir.insns[instruction].opcode != MIR_OPAQUE ||
            mir.insns[instruction].dst != value ||
            mir.insns[instruction].type != TYPE_INT ||
            mir.insns[instruction].immediate != AST_CALL) {
            fprintf(stderr,
                    "FAIL malformed call lowering transaction case %d\n",
                    case_index);
            ++failures;
        }
    }

    indirect_callee[0].kind = AST_UNARY;
    indirect_callee[0].op = '*';
    indirect_callee[0].type = type_add_ptr(TYPE_INT);
    indirect_callee[1].kind = AST_UNARY;
    indirect_callee[1].op = '*';
    indirect_callee[1].type = type_add_ptr(TYPE_INT);
    indirect_callee[1].a = &indirect_callee[0];
    call.list_len = 0;
    call.list_cap = 0;
    call.list = NULL;
    for (case_index = 0; case_index < 2; ++case_index) {
        call.a = &indirect_callee[case_index];
        mir_begin_function(
            "verify_malformed_indirect_call",
            "_verify_malformed_indirect_call", EMIT_SINK_FINAL, 0, 0, 0);
        instruction = mir.count;
        value = mir.next_value;
        call_id = mir.next_call_id;
        mir_capture_discarded_expr(&call);
        if (mir.count != instruction + 1 || mir.next_value != value + 1 ||
            mir.next_call_id != call_id ||
            mir.insns[instruction].opcode != MIR_OPAQUE ||
            mir.insns[instruction].dst != value ||
            mir.insns[instruction].type != TYPE_INT ||
            mir.insns[instruction].immediate != AST_CALL) {
            fprintf(stderr,
                    "FAIL malformed indirect call transaction depth %d\n",
                    case_index + 1);
            ++failures;
        }
    }

    indirect_symbol = add_global(
        "verify_indirect_callee", type_add_ptr(TYPE_INT), SC_GLOBAL);
    indirect_symbol->is_funcptr = 1;
    callee.type = indirect_symbol->type;
    callee.sval = indirect_symbol->name;
    callee.sym = indirect_symbol;
    indirect_callee[0].a = &callee;
    for (case_index = 0; case_index < 2; ++case_index) {
        call.a = &indirect_callee[case_index];
        mir_begin_function(
            "verify_valid_indirect_call",
            "_verify_valid_indirect_call", EMIT_SINK_FINAL, 0, 0, 0);
        instruction = mir.count;
        value = mir.next_value;
        call_id = mir.next_call_id;
        mir_capture_discarded_expr(&call);
        if (mir.count != instruction + 2 || mir.next_value != value + 2 ||
            mir.next_call_id != call_id + 1 ||
            mir.insns[instruction].opcode != MIR_LOAD ||
            mir.insns[instruction].dst != value ||
            mir.insns[instruction + 1].opcode != MIR_CALL ||
            mir.insns[instruction + 1].dst != value + 1 ||
            mir.insns[instruction + 1].src1 != value ||
            mir.insns[instruction + 1].secondary_offset != call_id ||
            strcmp(mir.insns[instruction + 1].name, "<indirect>") != 0) {
            fprintf(stderr,
                    "FAIL valid indirect call transaction depth %d\n",
                    case_index + 1);
            ++failures;
        }
    }

    callee.sval = "verify_implicit_call";
    callee.sym = NULL;
    callee.type = TYPE_INT;
    call.a = &callee;
    call.list_len = 0;
    call.list_cap = 0;
    call.list = NULL;
    mir_begin_function(
        "verify_valid_call", "_verify_valid_call",
        EMIT_SINK_FINAL, 0, 0, 0);
    instruction = mir.count;
    value = mir.next_value;
    call_id = mir.next_call_id;
    mir_capture_discarded_expr(&call);
    if (mir.count != instruction + 1 || mir.next_value != value + 1 ||
        mir.next_call_id != call_id + 1 ||
        mir.insns[instruction].opcode != MIR_CALL ||
        mir.insns[instruction].dst != value ||
        mir.insns[instruction].secondary_offset != call_id ||
        strcmp(mir.insns[instruction].name, callee.sval) != 0) {
        fprintf(stderr, "FAIL valid call lowering control\n");
        ++failures;
    }
}

static int expect_malformed_expr_transaction(
    const char *name, const struct AstNode *expr)
{
    int aggregate_temp_bytes;
    int call_id;
    int has_indirect_incdec;
    int inline_temp_id;
    int instruction;
    int label;
    int value;

    mir_begin_function(name, name, EMIT_SINK_FINAL, 0, 0, 0);
    instruction = mir.count;
    value = mir.next_value;
    label = mir.next_label;
    call_id = mir.next_call_id;
    inline_temp_id = mir.next_inline_temp_id;
    aggregate_temp_bytes = mir.aggregate_temp_bytes;
    has_indirect_incdec = mir.has_indirect_incdec;
    mir_capture_discarded_expr(expr);
    if (mir.count != instruction + 1 || mir.next_value != value + 1 ||
        mir.next_label != label || mir.next_call_id != call_id ||
        mir.next_inline_temp_id != inline_temp_id ||
        mir.aggregate_temp_bytes != aggregate_temp_bytes ||
        mir.has_indirect_incdec != has_indirect_incdec ||
        mir.insns[instruction].opcode != MIR_OPAQUE ||
        mir.insns[instruction].dst != value ||
        mir.insns[instruction].type != expr->type ||
        mir.insns[instruction].immediate != expr->kind) {
        fprintf(stderr, "FAIL malformed expression transaction %s\n", name);
        return 0;
    }
    return 1;
}

static int expect_valid_expr_lowering(
    const char *name, const struct AstNode *expr, int expected_instructions,
    int expected_values, int expected_calls)
{
    int first_instruction;
    int instruction;
    int label;
    int call_id;
    int value;

    mir_begin_function(name, name, EMIT_SINK_FINAL, 0, 0, 0);
    first_instruction = mir.count;
    label = mir.next_label;
    call_id = mir.next_call_id;
    value = mir.next_value;
    mir_capture_discarded_expr(expr);
    if (mir.count != first_instruction + expected_instructions ||
        mir.next_value != value + expected_values ||
        mir.next_label != label ||
        mir.next_call_id != call_id + expected_calls) {
        fprintf(stderr,
                "FAIL valid expression lowering %s"
                " count=%d/%d values=%d/%d labels=%d/%d calls=%d/%d\n",
                name, mir.count - first_instruction, expected_instructions,
                mir.next_value - value, expected_values,
                mir.next_label, label,
                mir.next_call_id - call_id, expected_calls);
        return 0;
    }
    for (instruction = first_instruction; instruction < mir.count;
         ++instruction)
        if (mir.insns[instruction].opcode == MIR_OPAQUE) {
            fprintf(stderr, "FAIL unexpected opaque expression %s\n", name);
            return 0;
        }
    return 1;
}

static void verify_large_expression_preflight(void)
{
    struct AstNode argument;
    struct AstNode call;
    struct AstNode callee;
    struct AstNode *chain;
    struct AstNode **arguments;
    int argument_count;
    int depth;
    int index;
    int ok = 1;
    static const int depths[] = {256, 257, 4096};

    chain = (struct AstNode *)xmalloc(4097 * sizeof(*chain));
    memset(chain, 0, 4097 * sizeof(*chain));
    chain[4096].kind = AST_INT_LIT;
    chain[4096].type = TYPE_INT;
    chain[4096].ival = 1;
    for (index = 4095; index >= 0; --index) {
        chain[index].kind = AST_UNARY;
        chain[index].type = TYPE_INT;
        chain[index].op = '!';
        chain[index].a = &chain[index + 1];
    }
    for (index = 0; index < 3; ++index) {
        depth = depths[index];
        ok = expect_valid_expr_lowering(
            depth == 256 ? "verify_unary_depth_256" :
            depth == 257 ? "verify_unary_depth_257" :
                           "verify_unary_depth_4096",
            &chain[4096 - depth], depth + 1, depth + 1, 0) && ok;
    }
    free(chain);

    memset(&argument, 0, sizeof(argument));
    memset(&call, 0, sizeof(call));
    memset(&callee, 0, sizeof(callee));
    argument.kind = AST_INT_LIT;
    argument.type = TYPE_INT;
    argument.ival = 1;
    callee.kind = AST_IDENT;
    callee.type = TYPE_INT;
    callee.sval = "verify_large_variadic_call";
    call.kind = AST_CALL;
    call.type = TYPE_INT;
    call.a = &callee;
    arguments = (struct AstNode **)xmalloc(4097 * sizeof(*arguments));
    for (index = 0; index < 4097; ++index)
        arguments[index] = &argument;
    call.list = arguments;
    for (argument_count = 4096; argument_count <= 4097; ++argument_count) {
        call.list_len = argument_count;
        call.list_cap = argument_count;
        ok = expect_valid_expr_lowering(
            argument_count == 4096 ? "verify_call_arguments_4096" :
                                     "verify_call_arguments_4097",
            &call, argument_count * 2 + 1, argument_count + 1, 1) && ok;
    }
    free(arguments);

    if (!ok)
        ++failures;
}

static int check_opaque_call_transaction(
    const char *name, int instruction, int value, int label, int call_id,
    int inline_temp_id, int aggregate_temp_bytes, int root_kind,
    int has_return)
{
    int expected_count = instruction + 1 + has_return;

    if (mir.count != expected_count || mir.next_value != value + 1 ||
        mir.next_label != label || mir.next_call_id != call_id ||
        mir.next_inline_temp_id != inline_temp_id ||
        mir.aggregate_temp_bytes != aggregate_temp_bytes ||
        mir.insns[instruction].opcode != MIR_OPAQUE ||
        mir.insns[instruction].dst != value ||
        mir.insns[instruction].immediate != root_kind ||
        (has_return &&
         (mir.insns[instruction + 1].opcode != MIR_RETURN ||
          mir.insns[instruction + 1].src1 != value))) {
        fprintf(stderr, "FAIL call fast-path transaction %s\n", name);
        return 0;
    }
    return 1;
}

static void verify_call_fast_path_preflight(void)
{
    struct AstNode aggregate_call;
    struct AstNode aggregate_callee;
    struct AstNode assignment;
    struct AstNode inline_argument;
    struct AstNode inline_body_call;
    struct AstNode inline_body_callee;
    struct AstNode inline_call;
    struct AstNode inline_callee;
    struct AstNode lhs;
    struct AstNode return_stmt;
    struct AstNode *inline_arguments[1];
    struct Sym *aggregate_function;
    struct Sym *inline_function;
    struct Sym *target;
    int aggregate_temp_bytes;
    int call_id;
    int inline_temp_id;
    int instruction;
    int label;
    int struct_type = TYPE_STRUCT | (3 << STRUCT_SHIFT);
    int value;
    int ok = 1;

    memset(&aggregate_call, 0, sizeof(aggregate_call));
    memset(&aggregate_callee, 0, sizeof(aggregate_callee));
    memset(&assignment, 0, sizeof(assignment));
    memset(&inline_argument, 0, sizeof(inline_argument));
    memset(&inline_body_call, 0, sizeof(inline_body_call));
    memset(&inline_body_callee, 0, sizeof(inline_body_callee));
    memset(&inline_call, 0, sizeof(inline_call));
    memset(&inline_callee, 0, sizeof(inline_callee));
    memset(&lhs, 0, sizeof(lhs));
    memset(&return_stmt, 0, sizeof(return_stmt));

    aggregate_function = add_global(
        "verify_aggregate_preflight", struct_type, SC_FUNC);
    aggregate_callee.kind = AST_IDENT;
    aggregate_callee.type = struct_type;
    aggregate_callee.sval = aggregate_function->name;
    aggregate_callee.sym = aggregate_function;
    aggregate_call.kind = AST_CALL;
    aggregate_call.type = struct_type;
    aggregate_call.a = &aggregate_callee;
    aggregate_call.list_len = 1;
    aggregate_call.list_cap = 1;
    aggregate_call.list = NULL;
    target = add_global("verify_aggregate_target", struct_type, SC_GLOBAL);

    mir_begin_function(
        "verify_aggregate_initializer_preflight",
        "_verify_aggregate_initializer_preflight",
        EMIT_SINK_FINAL, 0, 0, 0);
    instruction = mir.count;
    value = mir.next_value;
    label = mir.next_label;
    call_id = mir.next_call_id;
    inline_temp_id = mir.next_inline_temp_id;
    aggregate_temp_bytes = mir.aggregate_temp_bytes;
    mir_capture_struct_initializer(target, &aggregate_call);
    ok = check_opaque_call_transaction(
        "aggregate initializer", instruction, value, label, call_id,
        inline_temp_id, aggregate_temp_bytes, AST_CALL, 0) && ok;

    return_stmt.kind = AST_RETURN;
    return_stmt.a = &aggregate_call;
    mir_begin_function(
        "verify_aggregate_return_preflight",
        "_verify_aggregate_return_preflight",
        EMIT_SINK_FINAL, 0, 0, 0);
    mir.return_type = struct_type;
    instruction = mir.count;
    value = mir.next_value;
    label = mir.next_label;
    call_id = mir.next_call_id;
    inline_temp_id = mir.next_inline_temp_id;
    aggregate_temp_bytes = mir.aggregate_temp_bytes;
    mir_capture_stmt(&return_stmt);
    ok = check_opaque_call_transaction(
        "aggregate return", instruction, value, label, call_id,
        inline_temp_id, aggregate_temp_bytes, AST_CALL, 1) && ok;

    lhs.kind = AST_IDENT;
    lhs.type = struct_type;
    lhs.sval = target->name;
    lhs.sym = target;
    assignment.kind = AST_ASSIGN;
    assignment.type = struct_type;
    assignment.op = '=';
    assignment.a = &lhs;
    assignment.b = &aggregate_call;
    ok = expect_malformed_expr_transaction(
        "verify_aggregate_assignment_preflight", &assignment) && ok;

    inline_body_callee.kind = AST_IDENT;
    inline_body_callee.type = TYPE_VOID;
    inline_body_callee.sval = "verify_inline_nested_call";
    inline_body_call.kind = AST_CALL;
    inline_body_call.type = TYPE_VOID;
    inline_body_call.a = &inline_body_callee;
    inline_function = add_global(
        "verify_inline_stmt_preflight", TYPE_VOID, SC_FUNC);
    inline_function->is_static = 1;
    inline_function->is_inline = 1;
    inline_function->has_proto = 1;
    inline_function->proto_nargs = 1;
    inline_function->proto_types[0] = TYPE_INT;
    inline_function->inline_stmt_expr = &inline_body_call;
    inline_callee.kind = AST_IDENT;
    inline_callee.type = TYPE_VOID;
    inline_callee.sval = inline_function->name;
    inline_callee.sym = inline_function;
    inline_call.kind = AST_CALL;
    inline_call.type = TYPE_VOID;
    inline_call.a = &inline_callee;
    inline_call.list_len = 1;
    inline_call.list_cap = 1;
    inline_call.list = NULL;
    return_stmt.kind = AST_EXPR_STMT;
    return_stmt.a = &inline_call;

    mir_begin_function(
        "verify_inline_list_preflight", "_verify_inline_list_preflight",
        EMIT_SINK_FINAL, 0, 0, 0);
    instruction = mir.count;
    value = mir.next_value;
    label = mir.next_label;
    call_id = mir.next_call_id;
    inline_temp_id = mir.next_inline_temp_id;
    aggregate_temp_bytes = mir.aggregate_temp_bytes;
    mir_capture_stmt(&return_stmt);
    ok = check_opaque_call_transaction(
        "inline corrupt list", instruction, value, label, call_id,
        inline_temp_id, aggregate_temp_bytes, AST_CALL, 0) && ok;

    inline_argument.kind = AST_UNARY;
    inline_argument.type = TYPE_INT;
    inline_argument.op = '-';
    inline_argument.a = &inline_argument;
    inline_arguments[0] = &inline_argument;
    inline_call.list = inline_arguments;
    mir_begin_function(
        "verify_inline_cycle_preflight", "_verify_inline_cycle_preflight",
        EMIT_SINK_FINAL, 0, 0, 0);
    instruction = mir.count;
    value = mir.next_value;
    label = mir.next_label;
    call_id = mir.next_call_id;
    inline_temp_id = mir.next_inline_temp_id;
    aggregate_temp_bytes = mir.aggregate_temp_bytes;
    mir_capture_stmt(&return_stmt);
    ok = check_opaque_call_transaction(
        "inline cyclic argument", instruction, value, label, call_id,
        inline_temp_id, aggregate_temp_bytes, AST_CALL, 0) && ok;

    if (!ok)
        ++failures;
}

static void verify_expression_lowering_preflight(void)
{
    struct AstNode argument;
    struct AstNode address;
    struct AstNode assign;
    struct AstNode base;
    struct AstNode binary;
    struct AstNode call;
    struct AstNode cast;
    struct AstNode callee;
    struct AstNode compound_literal;
    struct AstNode conditional;
    struct AstNode index;
    struct AstNode indirect_cycle[2];
    struct AstNode logical;
    struct AstNode member;
    struct AstNode operand;
    struct AstNode postfix;
    struct AstNode rhs;
    struct AstNode sizeof_expr;
    struct AstNode unary;
    struct AstNode *arguments[1];
    struct Sym *symbol;
    struct Sym *register_symbol;
    int errors_before;
    int ok = 1;

    memset(&argument, 0, sizeof(argument));
    memset(&address, 0, sizeof(address));
    memset(&assign, 0, sizeof(assign));
    memset(&base, 0, sizeof(base));
    memset(&binary, 0, sizeof(binary));
    memset(&call, 0, sizeof(call));
    memset(&cast, 0, sizeof(cast));
    memset(&callee, 0, sizeof(callee));
    memset(&compound_literal, 0, sizeof(compound_literal));
    memset(&conditional, 0, sizeof(conditional));
    memset(&index, 0, sizeof(index));
    memset(indirect_cycle, 0, sizeof(indirect_cycle));
    memset(&logical, 0, sizeof(logical));
    memset(&member, 0, sizeof(member));
    memset(&operand, 0, sizeof(operand));
    memset(&postfix, 0, sizeof(postfix));
    memset(&rhs, 0, sizeof(rhs));
    memset(&sizeof_expr, 0, sizeof(sizeof_expr));
    memset(&unary, 0, sizeof(unary));

    symbol = add_global("verify_expr_operand", TYPE_INT, SC_GLOBAL);
    operand.kind = AST_IDENT;
    operand.type = TYPE_INT;
    operand.sval = symbol->name;
    operand.sym = symbol;
    rhs.kind = AST_INT_LIT;
    rhs.type = TYPE_INT;
    rhs.ival = 1;

    unary.kind = AST_UNARY;
    unary.type = TYPE_INT;
    unary.op = '-';
    ok = expect_malformed_expr_transaction(
        "verify_missing_unary_operand", &unary) && ok;
    unary.a = &unary;
    ok = expect_malformed_expr_transaction(
        "verify_cyclic_unary_operand", &unary) && ok;
    unary.a = NULL;

    binary.kind = AST_BINARY;
    binary.type = TYPE_INT;
    binary.op = '?';
    binary.a = &operand;
    binary.b = &rhs;
    ok = expect_malformed_expr_transaction(
        "verify_invalid_binary_operator", &binary) && ok;

    postfix.kind = AST_POSTFIX;
    postfix.type = TYPE_INT;
    postfix.op = '?';
    postfix.a = &operand;
    ok = expect_malformed_expr_transaction(
        "verify_invalid_postfix_operator", &postfix) && ok;

    base = operand;
    member.kind = AST_MEMBER;
    member.type = TYPE_INT;
    member.op = '?';
    member.a = &base;
    member.sval = "missing";
    ok = expect_malformed_expr_transaction(
        "verify_invalid_member_operator", &member) && ok;

    assign.kind = AST_ASSIGN;
    assign.type = TYPE_INT;
    assign.op = '?';
    assign.a = &member;
    assign.b = &rhs;
    ok = expect_malformed_expr_transaction(
        "verify_invalid_assignment_operator", &assign) && ok;

    index.kind = AST_INDEX;
    index.type = TYPE_INT;
    index.a = &operand;
    ok = expect_malformed_expr_transaction(
        "verify_missing_index_operand", &index) && ok;

    logical.kind = AST_LOGAND;
    logical.type = TYPE_INT;
    logical.a = &operand;
    ok = expect_malformed_expr_transaction(
        "verify_missing_logical_operand", &logical) && ok;

    conditional.kind = AST_COND;
    conditional.type = TYPE_INT;
    conditional.a = &operand;
    conditional.b = &rhs;
    ok = expect_malformed_expr_transaction(
        "verify_missing_conditional_operand", &conditional) && ok;

    cast.kind = AST_CAST;
    cast.type = TYPE_INT;
    ok = expect_malformed_expr_transaction(
        "verify_missing_cast_operand", &cast) && ok;

    compound_literal.kind = AST_COMPOUND_LITERAL;
    compound_literal.type = TYPE_INT;
    ok = expect_malformed_expr_transaction(
        "verify_missing_compound_object", &compound_literal) && ok;

    callee.kind = AST_IDENT;
    callee.type = TYPE_INT;
    callee.sval = "verify_malformed_argument";
    argument.kind = AST_UNARY;
    argument.type = TYPE_INT;
    argument.op = '-';
    arguments[0] = &argument;
    call.kind = AST_CALL;
    call.type = TYPE_INT;
    call.a = &callee;
    call.list = arguments;
    call.list_len = 1;
    call.list_cap = 1;
    ok = expect_malformed_expr_transaction(
        "verify_malformed_call_argument", &call) && ok;

    register_symbol = add_global(
        "verify_register_argument", TYPE_INT, SC_GLOBAL);
    register_symbol->is_register = 1;
    operand.sval = register_symbol->name;
    operand.sym = register_symbol;
    address.kind = AST_UNARY;
    address.type = type_add_ptr(TYPE_INT);
    address.op = '&';
    address.a = &operand;
    arguments[0] = &address;
    errors_before = g_diag_error_count;
    ok = expect_malformed_expr_transaction(
        "verify_register_address_argument", &call) && ok;
    if (g_diag_error_count != errors_before + 1) {
        fprintf(stderr, "FAIL register address diagnostic count\n");
        ok = 0;
    }
    g_diag_error_count = errors_before;

    call.list = NULL;
    sizeof_expr.kind = AST_SIZEOF_EXPR;
    sizeof_expr.type = TYPE_INT;
    sizeof_expr.a = &call;
    ok = expect_malformed_expr_transaction(
        "verify_malformed_sizeof_operand", &sizeof_expr) && ok;

    indirect_cycle[0].kind = AST_UNARY;
    indirect_cycle[0].type = type_add_ptr(TYPE_INT);
    indirect_cycle[0].op = '*';
    indirect_cycle[0].a = &indirect_cycle[1];
    indirect_cycle[1].kind = AST_UNARY;
    indirect_cycle[1].type = type_add_ptr(TYPE_INT);
    indirect_cycle[1].op = '*';
    indirect_cycle[1].a = &indirect_cycle[0];
    call.a = &indirect_cycle[0];
    call.list_len = 0;
    call.list_cap = 0;
    call.list = NULL;
    ok = expect_malformed_expr_transaction(
        "verify_cyclic_indirect_callee", &call) && ok;

    rhs.list_len = 1;
    rhs.list_cap = 1;
    rhs.list = NULL;
    ok = expect_malformed_expr_transaction(
        "verify_noncall_null_list", &rhs) && ok;
    rhs.list_len = 0;
    ok = expect_malformed_expr_transaction(
        "verify_noncall_capacity_without_list", &rhs) && ok;
    rhs.list_cap = 0;
    rhs.list = arguments;
    ok = expect_malformed_expr_transaction(
        "verify_noncall_list_without_capacity", &rhs) && ok;
    rhs.list = NULL;

    call.a = &callee;
    call.list_cap = 1;
    ok = expect_malformed_expr_transaction(
        "verify_call_capacity_without_list", &call) && ok;
    call.list_cap = 0;
    call.list = arguments;
    ok = expect_malformed_expr_transaction(
        "verify_call_list_without_capacity", &call) && ok;

    if (!ok)
        ++failures;
}

static void diamond(void);

static void verify_diamond_edge_liveness(void)
{
    diamond();
    if (!mir_verify_and_dump()) {
        fprintf(stderr, "FAIL diamond edge liveness verification\n");
        ++failures;
        clear_liveness();
        return;
    }
    /* Instruction 5 ends the left edge, 7 the right; v1/v2 are their PHI
     * inputs. */
    if (!MIR_LIVE_TEST(mir.live_out, 5, 1) ||
        MIR_LIVE_TEST(mir.live_out, 5, 2) ||
        MIR_LIVE_TEST(mir.live_out, 7, 1) ||
        !MIR_LIVE_TEST(mir.live_out, 7, 2)) {
        fprintf(stderr, "FAIL PHI values must be live only on their own edges\n");
        ++failures;
    }
    clear_liveness();
}

static void verify_immediate_phi_consumer_forwarding(void)
{
    setup(12, 5, 4);
    mir.insns[2].opcode = MIR_CONST;
    mir.insns[2].dst = 2;
    mir.insns[3].opcode = MIR_BRANCH_FALSE;
    mir.insns[3].src1 = 0;
    mir.insns[3].label = 2;
    mir.insns[4].opcode = MIR_LABEL;
    mir.insns[4].label = 1;
    mir.insns[5].opcode = MIR_CONST;
    mir.insns[5].dst = 1;
    mir.insns[6].opcode = MIR_JUMP;
    mir.insns[6].label = 3;
    mir.insns[7].opcode = MIR_LABEL;
    mir.insns[7].label = 2;
    mir.insns[8].opcode = MIR_LABEL;
    mir.insns[8].label = 3;
    mir.insns[9].opcode = MIR_PHI;
    mir.insns[9].dst = 3;
    mir.insns[9].src1 = 1;
    mir.insns[9].src2 = 2;
    mir.insns[9].phi_pred1 = 1;
    mir.insns[9].phi_pred2 = 2;
    mir.insns[10].opcode = MIR_UNARY;
    mir.insns[10].dst = 4;
    mir.insns[10].src1 = 3;
    mir.insns[10].immediate = '-';
    mir.insns[11].src1 = 4;
    if (!mir_verify_and_dump()) {
        fprintf(stderr, "FAIL immediate PHI consumer control\n");
        ++failures;
        clear_liveness();
        return;
    }
    mir_reset_phi_return_forwarding_count();
    mir_forward_immediate_phi_returns();
    if (mir_phi_return_forwarding_count_value() != 1 ||
        mir.insns[6].opcode != MIR_UNARY ||
        mir.insns[6].src1 != 1 ||
        mir.insns[7].opcode != MIR_RETURN ||
        mir.insns[7].src1 != mir.insns[6].dst ||
        mir.insns[9].opcode != MIR_UNARY ||
        mir.insns[9].src1 != 2 ||
        mir.insns[10].opcode != MIR_RETURN ||
        mir.insns[10].src1 != mir.insns[9].dst ||
        !mir_verify_and_dump()) {
        fprintf(stderr, "FAIL immediate PHI consumer forwarding\n");
        ++failures;
    }
    clear_liveness();
}

static void verify_call_argument_liveness(void)
{
    setup(6, 3, 1);
    mir.next_call_id = 1;
    mir.insns[2].opcode = MIR_ARG;
    mir.insns[2].src1 = 0;
    mir.insns[3].opcode = MIR_CALL;
    mir.insns[3].dst = 1;
    mir.insns[4].opcode = MIR_CONST;
    mir.insns[4].dst = 2;
    mir.insns[5].src1 = 2;
    if (!mir_verify_and_dump()) {
        fprintf(stderr, "FAIL call argument liveness verification\n");
        ++failures;
        clear_liveness();
        return;
    }
    if (!MIR_LIVE_TEST(mir.live_in, 3, 0) ||
        MIR_LIVE_TEST(mir.live_out, 3, 0)) {
        fprintf(stderr, "FAIL argument must remain live through its matching call\n");
        ++failures;
    }
    clear_liveness();
}

static void verify_bitset_word_boundaries(void)
{
    static const int sizes[] = { 1, 2, 63, 64, 65, 127, 128, 129 };
    int sample;

    for (sample = 0; sample < (int)(sizeof(sizes) / sizeof(sizes[0])); ++sample) {
        int values = sizes[sample];
        size_t words = ((size_t)values + 63) / 64;
        int highest = values - 1;
        int instruction;
        int ok;

        setup(4, values, 1);
        mir.insns[1].opcode = MIR_NOP;
        mir.insns[1].dst = -1;
        mir.insns[2].opcode = MIR_CONST;
        mir.insns[2].dst = highest;
        mir.insns[2].immediate = 37;
        mir.insns[3].src1 = highest;
        ok = memory_proof_verify();
        if (ok) {
            for (instruction = 0; instruction < mir.count; ++instruction) {
                size_t word;
                for (word = 0; word < words; ++word) {
                    unsigned long long live =
                        word == (size_t)highest / 64 ? 1ULL << (highest % 64) : 0;
                    if (mir.live_in[(size_t)instruction * words + word] !=
                            (instruction == 3 ? live : 0) ||
                        mir.live_out[(size_t)instruction * words + word] !=
                            (instruction == 2 ? live : 0))
                        ok = 0;
                }
            }
        }
        if (!ok) {
            fprintf(stderr, "FAIL MIR bitset word boundary values=%d\n", values);
            ++failures;
        }
        fprintf(stderr, "; MIR bitset-proof values=%d outcome=%s\n",
                values, ok ? "passed" : "failed");
        clear_liveness();
    }
}

static void verify_mir_stream_io(void)
{
    static const char input[] = "abcdef";
    char output[8];
    MirStream *stream = mir_stream_open();
    MirStream *copy = mir_stream_open();
    MirStream *empty = mir_stream_open();
    FILE *file = tmpfile();
    unsigned long hash;

    if (stream == NULL || copy == NULL || empty == NULL || file == NULL) {
        fprintf(stderr, "FAIL MIR stream allocation\n");
        ++failures;
        mir_stream_close(stream);
        mir_stream_close(copy);
        mir_stream_close(empty);
        if (file != NULL)
            fclose(file);
        return;
    }
    memset(output, 0, sizeof(output));
    if (mir_stream_write(input, 0, 3, stream) != 0 ||
        mir_stream_write(input, 2, 0, stream) != 0 ||
        mir_stream_write(input, 2, 3, stream) != 3 ||
        mir_stream_tell(stream) != 6 ||
        mir_stream_seek(stream, -2, SEEK_END) != 0 ||
        mir_stream_tell(stream) != 4 ||
        mir_stream_seek(stream, -2, SEEK_CUR) != 0 ||
        mir_stream_tell(stream) != 2 ||
        mir_stream_seek(stream, 0, SEEK_SET) != 0 ||
        mir_stream_read(output, 0, 4, stream) != 0 ||
        mir_stream_read(output, 2, 0, stream) != 0 ||
        mir_stream_read(output, 2, 2, stream) != 2 ||
        mir_stream_read(output + 4, 2, 2, stream) != 1 ||
        memcmp(output, input, 6) != 0 ||
        mir_stream_read(output, 1, 1, stream) != 0 ||
        mir_stream_seek(stream, -1, SEEK_SET) == 0 ||
        mir_stream_seek(stream, 0, 12345) == 0) {
        fprintf(stderr, "FAIL MIR stream block I/O contract\n");
        ++failures;
    }
    mir_stream_rewind(stream);
    mir_stream_puts("prefix:", copy);
    mir_stream_copy(stream, copy);
    mir_stream_rewind(copy);
    memset(output, 0, sizeof(output));
    if (mir_stream_read(output, 1, 7, copy) != 7 ||
        memcmp(output, "prefix:", 7) != 0 ||
        mir_stream_getc(copy) != 'a') {
        fprintf(stderr, "FAIL MIR stream copy contract\n");
        ++failures;
    }
    hash = mir_stream_copy_to_file(stream, file);
    rewind(file);
    memset(output, 0, sizeof(output));
    if (hash == 2166136261UL ||
        fread(output, 1, 6, file) != 6 ||
        memcmp(output, input, 6) != 0 ||
        mir_stream_copy_to_file(empty, file) != 2166136261UL) {
        fprintf(stderr, "FAIL MIR stream file transfer contract\n");
        ++failures;
    }
    fclose(file);
    mir_stream_close(empty);
    mir_stream_close(copy);
    mir_stream_close(stream);
    mir_stream_close(NULL);
}

static int mir_stream_seek_rejected_without_moving(
    MirStream *stream, long offset, int whence)
{
    long position = mir_stream_tell(stream);
    int result = mir_stream_seek(stream, offset, whence);
    long after = mir_stream_tell(stream);

    if (after != position)
        mir_stream_seek(stream, position, SEEK_SET);
    return result != 0 && after == position;
}

static void verify_mir_stream_seek_transaction(void)
{
    MirStream *control = mir_stream_open();
    MirStream *retry = mir_stream_open();
    char control_text[4];
    char retry_text[4];
    size_t control_bytes;
    size_t retry_bytes;
    int ok = 1;

    if (control == NULL || retry == NULL) {
        fprintf(stderr, "FAIL MIR stream seek transaction allocation\n");
        ++failures;
        mir_stream_close(control);
        mir_stream_close(retry);
        return;
    }
    mir_stream_puts("abc", control);
    mir_stream_puts("abc", retry);
    ok = ok && mir_stream_seek(control, 1, SEEK_SET) == 0;
    ok = ok && mir_stream_seek(retry, 1, SEEK_SET) == 0;
    ok = ok && mir_stream_seek_rejected_without_moving(
        retry, 4, SEEK_SET);
    ok = ok && mir_stream_seek_rejected_without_moving(
        retry, 3, SEEK_CUR);
    ok = ok && mir_stream_seek_rejected_without_moving(
        retry, 1, SEEK_END);
    ok = ok && mir_stream_seek_rejected_without_moving(
        retry, LONG_MAX, SEEK_CUR);
    ok = ok && mir_stream_seek_rejected_without_moving(
        retry, LONG_MIN, SEEK_END);
    ok = ok && mir_stream_seek(control, 1, SEEK_CUR) == 0;
    ok = ok && mir_stream_seek(retry, 1, SEEK_CUR) == 0;
    ok = ok && mir_stream_putc('Z', control) == 'Z';
    ok = ok && mir_stream_putc('Z', retry) == 'Z';
    ok = ok && mir_stream_tell(control) == 3;
    ok = ok && mir_stream_tell(retry) == 3;
    mir_stream_rewind(control);
    mir_stream_rewind(retry);
    control_bytes = mir_stream_read(
        control_text, 1, sizeof(control_text), control);
    retry_bytes = mir_stream_read(
        retry_text, 1, sizeof(retry_text), retry);
    ok = ok && control_bytes == 3 && retry_bytes == 3;
    ok = ok && memcmp(control_text, "abZ", 3) == 0;
    ok = ok && memcmp(control_text, retry_text, 3) == 0;
    if (!ok) {
        fprintf(stderr, "FAIL MIR stream rejected seek transaction\n");
        ++failures;
    }
    mir_stream_close(control);
    mir_stream_close(retry);
}

static void verify_ast_kind_names(void)
{
    static const char *names[] = {
        "none", "int", "float", "str", "ident", "call", "index", "member",
        "unary", "postfix", "binary", "logand", "logor", "assign", "cond",
        "cast", "compound-literal", "comma", "sizeof-expr", "sizeof-type",
        "expr-stmt", "compound", "decl", "if", "while", "do-while", "for",
        "switch", "case", "default", "return", "break", "continue", "goto",
        "label", "empty"
    };
    static const char *va_names[] = {
        "va-start", "va-arg", "va-end", "va-copy"
    };
    int kind;

    if ((int)(sizeof(names) / sizeof(names[0])) != AST_EMPTY + 1) {
        fprintf(stderr, "FAIL AST kind name inventory\n");
        ++failures;
        return;
    }
    for (kind = AST_NONE; kind <= AST_EMPTY; ++kind)
        if (strcmp(ast_kind_name(kind), names[kind]) != 0) {
            fprintf(stderr, "FAIL AST kind name %d\n", kind);
            ++failures;
        }
    for (kind = AST_VA_START; kind <= AST_VA_COPY; ++kind)
        if (strcmp(ast_kind_name(kind), va_names[kind - AST_VA_START]) != 0) {
            fprintf(stderr, "FAIL AST va kind name %d\n", kind);
            ++failures;
        }
    if (AST_VA_COPY != AST_LAST_KIND) {
        fprintf(stderr, "FAIL AST last kind\n");
        ++failures;
    }
    if (strcmp(ast_kind_name(-1), "?") != 0 ||
        strcmp(ast_kind_name(AST_DIVMOD_CALL), "?") != 0) {
        fprintf(stderr, "FAIL synthetic AST kind names\n");
        ++failures;
    }
}

static void verify_simple_mir_feature_queries(void)
{
    const struct MirInsn *parameter = (const struct MirInsn *)1;
    long constant = -1;
    int ok = 1;

    setup(3, 1, 1);
    if (!mir_verify_and_dump()) {
        fprintf(stderr, "FAIL simple MIR feature query verification\n");
        ++failures;
        clear_liveness();
        return;
    }
    mir_reset_phi_return_forwarding_count();
    mir_reset_boolean_phi_branch_simplification_count();
    ok = ok && mir_affine_value(0, &parameter, &constant, 0) &&
         parameter == NULL && constant == 0;
    ok = ok && mir_first_nonlabel_successor(0) == 1;
    ok = ok && mir_boolean_phi_branch_candidate_count() == 0;
    ok = ok && mir_phi_return_forwarding_count_value() == 0;
    ok = ok && mir_extended_integer_constant_conversion_folds() == 0;
    ok = ok && mir_repeated_named_pointer_load_count() == 0;
    ok = ok && mir_value_number_global_field_loads() == 0;
    ok = ok && mir_global_field_value_numbering_count() == 0;
    ok = ok && mir_eliminate_common_block_expressions() == 0;
    ok = ok && mir_common_block_expression_elimination_count() == 0;
    ok = ok && mir_eliminate_common_region_expressions() == 0;
    ok = ok && mir_lazy_byte_parameter_count() == 0;
    ok = ok && mir_homed_rematerializable_wide_candidate_count() == 0;
    mir_begin_strict_phi_fallthrough();
    ok = ok && !mir_strict_phi_fallthrough_was_used();
    mir_end_strict_phi_fallthrough();
    ok = ok && !mir_strict_phi_fallthrough_was_used();
    mir_begin_block_cse_address_rematerialization();
    ok = ok && mir_address_rematerialization_candidate_count() == 0;
    mir_end_block_cse_address_rematerialization();
    ok = ok && mir_begin_rematerialized_home_allocation();
    ok = ok && mir_rematerialized_home_allocation_is_active();
    ok = ok && !mir_begin_rematerialized_home_allocation();
    mir_end_rematerialized_home_allocation();
    ok = ok && !mir_rematerialized_home_allocation_is_active();
    mir_end_rematerialized_home_allocation();
    if (!ok) {
        fprintf(stderr, "FAIL simple MIR feature query contract\n");
        ++failures;
    }
    clear_liveness();
}

static void verify_parameter_emitters(void)
{
    struct MirInsn parameter;
    MirStream *stream;
    char output[512];
    size_t length;
    int ok = 1;

    memset(&parameter, 0, sizeof(parameter));
    parameter.opcode = MIR_PARAM;
    parameter.object = 0;
    mir.object_count = 1;
    memset(&mir.objects[0], 0, sizeof(mir.objects[0]));
    mir.objects[0].storage = SC_PARAM;
    mir.objects[0].type = TYPE_INT;
    mir.objects[0].offset = 4;
    stream = mir_stream_open();
    if (stream == NULL) {
        fprintf(stderr, "FAIL MIR parameter emitter stream allocation\n");
        ++failures;
        return;
    }
    ok = ok && !mir_emit_load_param(stream, NULL);
    ok = ok && mir_emit_load_param(stream, &parameter);
    ok = ok && mir_emit_load_param_de(stream, &parameter);
    mir_emit_iy_prologue(stream);
    mir.objects[0].type = TYPE_LONG;
    mir.objects[0].offset = 6;
    ok = ok && mir_emit_load_param_wide(stream, &parameter);
    mir.objects[0].offset = 126;
    ok = ok && !mir_emit_load_param_wide(stream, &parameter);
    mir_stream_rewind(stream);
    memset(output, 0, sizeof(output));
    length = mir_stream_read(output, 1, sizeof(output) - 1, stream);
    ok = ok && length > 0;
    ok = ok && strstr(output, "\tld l,(ix+4)\n\tld h,(ix+5)\n") != NULL;
    ok = ok && strstr(output, "\tld e,(ix+4)\n\tld d,(ix+5)\n") != NULL;
    ok = ok && strstr(output, "\tpush iy\n\tpush ix\n") != NULL;
    ok = ok && strstr(output,
        "\tld l,(ix+6)\n\tld h,(ix+7)\n"
        "\tld e,(ix+8)\n\tld d,(ix+9)\n") != NULL;
    if (!ok) {
        fprintf(stderr, "FAIL MIR parameter emitter contract\n");
        ++failures;
    }
    mir_stream_close(stream);
}

static void verify_member_metadata_and_address(void)
{
    struct AstNode ident;
    struct AstNode member;
    struct FieldDef *field;
    struct Sym *global;
    struct Sym *unsafe_global;
    struct Sym *callee;
    struct MirResolvedNamedAddress resolved;
    int sid = add_struct_def("verify_record_type", 1, 0);
    int ok = 1;

    if (nfield_defs >= MAX_FIELDS) {
        fprintf(stderr, "FAIL field table capacity in member metadata test\n");
        ++failures;
        return;
    }
    field = &field_defs[nfield_defs++];
    memset(field, 0, sizeof(*field));
    strcpy(field->name, "value");
    field->parent_struct_id = sid;
    field->type = TYPE_INT;
    field->offset = 2;
    global = add_global(
        "verify_record_value", make_struct_type(sid), SC_GLOBAL);
    global->is_static = 1;
    memset(&ident, 0, sizeof(ident));
    memset(&member, 0, sizeof(member));
    ident.kind = AST_IDENT;
    ident.sval = global->name;
    member.kind = AST_MEMBER;
    member.a = &ident;
    member.sval = field->name;
    ok = ok && ast_member_field_value_type(&member) == TYPE_INT;
    field->is_array = 1;
    field->elem_type = TYPE_CHAR;
    ok = ok && ast_member_field_value_type(&member) == TYPE_CHAR;
    field->is_array = 0;

    setup(4, 2, 1);
    mir.insns[1].opcode = MIR_ADDRESS;
    mir.insns[1].type = type_add_ptr(global->type);
    strcpy(mir.insns[1].name, global->name);
    mir.insns[2].opcode = MIR_MEMBER_ADDRESS;
    mir.insns[2].dst = 1;
    mir.insns[2].src1 = 0;
    mir.insns[2].type = TYPE_INT | TYPE_PTR;
    mir.insns[2].immediate = field->offset;
    strcpy(mir.insns[2].name, field->name);
    mir.insns[3].src1 = 1;
    ok = ok && mir_resolve_isolated_global_field_address(1, &resolved);
    ok = ok && resolved.root == &mir.insns[1];
    ok = ok && resolved.storage == SC_GLOBAL && resolved.offset == 2;
    ok = ok && resolved.member_depth == 1 && !resolved.has_index;
    ok = ok && strcmp(resolved.base_name, global->name) == 0;
    ok = ok && strcmp(resolved.leaf_member_name, field->name) == 0;
    mir.insns[2].opcode = MIR_INDEX_ADDRESS;
    ok = ok && !mir_resolve_isolated_global_field_address(1, &resolved);
    if (!ok) {
        fprintf(stderr, "FAIL member metadata and isolated address contract\n");
        ++failures;
    }

    setup(7, 5, 1);
    mir.insns[1].opcode = MIR_ADDRESS;
    mir.insns[1].type = type_add_ptr(global->type);
    strcpy(mir.insns[1].name, global->name);
    mir.insns[2].opcode = MIR_MEMBER_ADDRESS;
    mir.insns[2].dst = 1;
    mir.insns[2].src1 = 0;
    mir.insns[2].type = TYPE_INT | TYPE_PTR;
    mir.insns[2].immediate = field->offset;
    strcpy(mir.insns[2].name, field->name);
    mir.insns[3].opcode = MIR_LOAD_INDIRECT;
    mir.insns[3].dst = 2;
    mir.insns[3].src1 = 1;
    mir.insns[3].memory_size = 2;
    mir.insns[4].opcode = MIR_LOAD_INDIRECT;
    mir.insns[4].dst = 3;
    mir.insns[4].src1 = 1;
    mir.insns[4].memory_size = 2;
    mir.insns[5].opcode = MIR_BINARY;
    mir.insns[5].dst = 4;
    mir.insns[5].src1 = 2;
    mir.insns[5].src2 = 3;
    mir.insns[5].immediate = '+';
    mir.insns[5].secondary_offset = TYPE_INT;
    mir.insns[6].src1 = 4;
    if (!mir_verify_and_dump() ||
        mir_definition(3) != &mir.insns[4] ||
        mir_value_number_global_field_loads() != 1 ||
        mir_global_field_value_numbering_count() != 1 ||
        mir.insns[4].opcode != MIR_NOP ||
        mir.insns[5].src1 != 2 || mir.insns[5].src2 != 2) {
        fprintf(stderr, "FAIL isolated global field value numbering\n");
        ++failures;
    } else if (mir_definition(3) != NULL) {
        fprintf(stderr,
                "FAIL global field value-numbering cache invalidation\n");
        ++failures;
    } else if (!mir_verify_and_dump()) {
        fprintf(stderr, "FAIL isolated global field value numbering\n");
        ++failures;
    }
    clear_liveness();

    callee = add_global("verify_field_barrier_call", TYPE_VOID, SC_FUNC);
    callee->has_proto = 1;
    callee->proto_nargs = 0;
    setup(10, 6, 1);
    mir.next_call_id = 1;
    mir.insns[1].opcode = MIR_ADDRESS;
    mir.insns[1].type = type_add_ptr(global->type);
    strcpy(mir.insns[1].name, global->name);
    mir.insns[2].opcode = MIR_MEMBER_ADDRESS;
    mir.insns[2].dst = 1;
    mir.insns[2].src1 = 0;
    mir.insns[2].type = TYPE_INT | TYPE_PTR;
    mir.insns[2].immediate = field->offset;
    strcpy(mir.insns[2].name, field->name);
    mir.insns[3].opcode = MIR_LOAD_INDIRECT;
    mir.insns[3].dst = 2;
    mir.insns[3].src1 = 1;
    mir.insns[3].memory_size = 2;
    mir.insns[4].opcode = MIR_CALL;
    mir.insns[4].dst = -1;
    mir.insns[4].type = TYPE_VOID;
    mir.insns[4].secondary_offset = 0;
    strcpy(mir.insns[4].name, callee->name);
    mir.insns[5].opcode = MIR_CONST;
    mir.insns[5].dst = 3;
    mir.insns[5].immediate = 7;
    mir.insns[6].opcode = MIR_STORE_INDIRECT;
    mir.insns[6].src1 = 1;
    mir.insns[6].src2 = 3;
    mir.insns[6].memory_size = 2;
    mir.insns[7].opcode = MIR_LOAD_INDIRECT;
    mir.insns[7].dst = 4;
    mir.insns[7].src1 = 1;
    mir.insns[7].memory_size = 2;
    mir.insns[8].opcode = MIR_BINARY;
    mir.insns[8].dst = 5;
    mir.insns[8].src1 = 2;
    mir.insns[8].src2 = 4;
    mir.insns[8].immediate = '+';
    mir.insns[8].secondary_offset = TYPE_INT;
    mir.insns[9].src1 = 5;
    if (!mir_verify_and_dump() ||
        mir_value_number_global_field_loads() != 0 ||
        mir_global_field_value_numbering_count() != 0 ||
        mir.insns[7].opcode != MIR_LOAD_INDIRECT ||
        mir.insns[8].src1 != 2 || mir.insns[8].src2 != 4 ||
        !mir_verify_and_dump()) {
        fprintf(stderr, "FAIL isolated global field store barrier\n");
        ++failures;
    }
    clear_liveness();

    unsafe_global = add_global(
        "verify_record_call_unsafe", make_struct_type(sid), SC_GLOBAL);
    unsafe_global->is_static = 1;
    scan_global_write_info_for_source(
        "int verify_scan_left(void) {\n"
        "    verify_record_call_unsafe.value = 1;\n"
        "    return 0;\n"
        "}\n"
        "int verify_scan_right(void) {\n"
        "    verify_record_call_unsafe.value = 2;\n"
        "    return 0;\n"
        "}\n");
    setup(8, 5, 1);
    mir.next_call_id = 1;
    mir.insns[1].opcode = MIR_ADDRESS;
    mir.insns[1].type = type_add_ptr(unsafe_global->type);
    strcpy(mir.insns[1].name, unsafe_global->name);
    mir.insns[2].opcode = MIR_MEMBER_ADDRESS;
    mir.insns[2].dst = 1;
    mir.insns[2].src1 = 0;
    mir.insns[2].type = TYPE_INT | TYPE_PTR;
    mir.insns[2].immediate = field->offset;
    strcpy(mir.insns[2].name, field->name);
    mir.insns[3].opcode = MIR_LOAD_INDIRECT;
    mir.insns[3].dst = 2;
    mir.insns[3].src1 = 1;
    mir.insns[3].memory_size = 2;
    mir.insns[4].opcode = MIR_CALL;
    mir.insns[4].dst = -1;
    mir.insns[4].type = TYPE_VOID;
    mir.insns[4].secondary_offset = 0;
    strcpy(mir.insns[4].name, callee->name);
    mir.insns[5].opcode = MIR_LOAD_INDIRECT;
    mir.insns[5].dst = 3;
    mir.insns[5].src1 = 1;
    mir.insns[5].memory_size = 2;
    mir.insns[6].opcode = MIR_BINARY;
    mir.insns[6].dst = 4;
    mir.insns[6].src1 = 2;
    mir.insns[6].src2 = 3;
    mir.insns[6].immediate = '+';
    mir.insns[6].secondary_offset = TYPE_INT;
    mir.insns[7].src1 = 4;
    if (global_text_field_write_count(unsafe_global->name, field->name) != 2 ||
        !mir_verify_and_dump() ||
        mir_value_number_global_field_loads() != 0 ||
        mir_global_field_value_numbering_count() != 0 ||
        mir.insns[5].opcode != MIR_LOAD_INDIRECT ||
        mir.insns[6].src1 != 2 || mir.insns[6].src2 != 3 ||
        !mir_verify_and_dump()) {
        fprintf(stderr, "FAIL isolated global field unsafe-call barrier\n");
        ++failures;
    }
    clear_liveness();

    {
        const char *writes[] = {
            "int writer() { verify_record_call_external.value = 1; return 0; }\n",
            "int reader() { verify_record_call_self.value = 1; return 0; }\n",
            "",
            ("int writer() { verify_record_call_twice.value = 1;"
             " verify_record_call_twice.value = 2; return 0; }\n")
        };
        const char *names[] = {
            "verify_record_call_external", "verify_record_call_self",
            "verify_record_call_unwritten", "verify_record_call_twice"
        };
        char saved_function[sizeof(g_current_compiling_func)];
        int index;

        memcpy(saved_function, g_current_compiling_func, sizeof(saved_function));
        strcpy(g_current_compiling_func, "reader");
        for (index = 0; index < 4; ++index) {
            int expected = index == 0 || index == 2;
            int verified;
            int replaced;

            unsafe_global = add_global(names[index], make_struct_type(sid),
                                       SC_GLOBAL);
            unsafe_global->is_static = 1;
            scan_global_write_info_for_source(writes[index]);
            setup(8, 5, 1);
            mir.next_call_id = 1;
            mir.insns[1].opcode = MIR_ADDRESS;
            mir.insns[1].type = type_add_ptr(unsafe_global->type);
            strcpy(mir.insns[1].name, unsafe_global->name);
            mir.insns[2].opcode = MIR_MEMBER_ADDRESS;
            mir.insns[2].dst = 1;
            mir.insns[2].src1 = 0;
            mir.insns[2].type = TYPE_INT | TYPE_PTR;
            mir.insns[2].immediate = field->offset;
            strcpy(mir.insns[2].name, field->name);
            mir.insns[3].opcode = MIR_LOAD_INDIRECT;
            mir.insns[3].dst = 2;
            mir.insns[3].src1 = 1;
            mir.insns[3].memory_size = 2;
            mir.insns[4].opcode = MIR_CALL;
            mir.insns[4].type = TYPE_VOID;
            strcpy(mir.insns[4].name, callee->name);
            mir.insns[5].opcode = MIR_LOAD_INDIRECT;
            mir.insns[5].dst = 3;
            mir.insns[5].src1 = 1;
            mir.insns[5].memory_size = 2;
            mir.insns[6].opcode = MIR_BINARY;
            mir.insns[6].dst = 4;
            mir.insns[6].src1 = 2;
            mir.insns[6].src2 = 3;
            mir.insns[6].immediate = '+';
            mir.insns[6].secondary_offset = TYPE_INT;
            mir.insns[7].src1 = 4;
            verified = mir_verify_and_dump();
            replaced = mir_value_number_global_field_loads();
            if (global_text_field_write_count(unsafe_global->name, field->name) !=
                    (index == 2 ? 0 : index == 3 ? 2 : 1) ||
                !verified || replaced != expected ||
                mir.insns[5].opcode !=
                    (expected ? MIR_NOP : MIR_LOAD_INDIRECT) ||
                mir.insns[6].src2 != (expected ? 2 : 3) ||
                !mir_verify_and_dump()) {
                fprintf(stderr, "FAIL global field single-write ownership %d "
                        "verified=%d replaced=%d opcode=%d src2=%d writes=%d\n",
                        index, verified, replaced, mir.insns[5].opcode,
                        mir.insns[6].src2,
                        global_text_field_write_count(unsafe_global->name,
                                                      field->name));
                ++failures;
            }
            clear_liveness();
        }
        memcpy(g_current_compiling_func, saved_function, sizeof(saved_function));
    }

    setup(7, 5, 1);
    mir.insns[1].opcode = MIR_ADDRESS;
    mir.insns[1].type = type_add_ptr(global->type);
    strcpy(mir.insns[1].name, global->name);
    mir.insns[2].opcode = MIR_MEMBER_ADDRESS;
    mir.insns[2].dst = 1;
    mir.insns[2].src1 = 0;
    mir.insns[2].type = TYPE_INT | TYPE_PTR;
    mir.insns[2].immediate = field->offset;
    strcpy(mir.insns[2].name, field->name);
    mir.insns[3].opcode = MIR_LOAD_INDIRECT;
    mir.insns[3].dst = 2;
    mir.insns[3].src1 = 1;
    mir.insns[3].memory_size = 2;
    mir.insns[4].opcode = MIR_LOAD_INDIRECT;
    mir.insns[4].dst = 3;
    mir.insns[4].src1 = 1;
    mir.insns[4].memory_size = 2;
    mir.insns[5].opcode = MIR_BINARY;
    mir.insns[5].dst = 4;
    mir.insns[5].src1 = 2;
    mir.insns[5].src2 = 3;
    mir.insns[5].immediate = '+';
    mir.insns[5].secondary_offset = TYPE_INT;
    mir.insns[6].src1 = 4;
    if (!mir_verify_and_dump() ||
        mir_eliminate_common_block_expressions() != 1 ||
        mir.insns[4].opcode != MIR_NOP ||
        mir.insns[5].src1 != 2 || mir.insns[5].src2 != 2 ||
        !mir_verify_and_dump()) {
        fprintf(stderr, "FAIL isolated field block CSE\n");
        ++failures;
    }
    clear_liveness();
}

static void setup_deferred_function_pointer_call(int malformed)
{
    struct Sym callback;
    struct Sym later;

    setup(9, 2, 1);
    mir.next_call_id = 1;
    memset(&callback, 0, sizeof(callback));
    strcpy(callback.name, "verify_deferred_callback");
    callback.type = TYPE_INT | TYPE_PTR;
    callback.storage = SC_LOCAL;
    callback.offset = -2;
    callback.is_funcptr = 1;
    callback.has_proto = 1;
    callback.proto_nargs = 1;
    callback.proto_types[0] = TYPE_LONG;
    callback.funcptr_return_type = TYPE_INT;
    mir_note_declared_symbol(&callback);
    memset(&later, 0, sizeof(later));
    strcpy(later.name, "verify_later_declaration");
    later.type = TYPE_INT;
    later.storage = SC_LOCAL;
    later.offset = -4;
    mir_note_declared_symbol(&later);

    mir_reserve_declaration(1);

    mir.declaration_count = 2;
    mir.declaration_placeholders[0] = 2;
    mir.declaration_scope_ends[0] = 8;
    mir.declaration_scope_labels[0] = -1;
    mir.declaration_placeholders[1] = 6;
    mir.declaration_scope_ends[1] = 8;
    mir.declaration_scope_labels[1] = -1;
    mir.insns[2].opcode = MIR_DECL_PLACEHOLDER;
    mir.insns[3].opcode = MIR_ARG;
    mir.insns[3].src1 = 0;
    mir.insns[3].type = TYPE_INT;
    mir.insns[3].secondary_offset = 0;
    mir.insns[5].opcode = MIR_CALL;
    mir.insns[5].dst = 1;
    mir.insns[5].type = TYPE_INT;
    mir.insns[5].secondary_offset = 0;
    if (malformed)
        strcpy(mir.insns[5].name, "<indirect>");
    else
        strcpy(mir.insns[5].name, callback.name);
    mir.insns[6].opcode = MIR_DECL_PLACEHOLDER;
    mir.insns[8].src1 = 1;

    mir.debug_events = (struct MirDebugEvent *)calloc(
        1, sizeof(*mir.debug_events));
    if (mir.debug_events == NULL)
        fatal("cannot allocate deferred metadata debug event");
    mir.debug_events[0].text = (char *)malloc(20);
    if (mir.debug_events[0].text == NULL)
        fatal("cannot allocate deferred metadata debug text");
    strcpy(mir.debug_events[0].text, ";@dcc-line \"x\" 1\n");
    mir.debug_events[0].point = 5;
    mir.debug_event_count = 1;
    mir.debug_event_capacity = 1;
}

static void add_deferred_debug_event(int point, const char *text)
{
    struct MirDebugEvent *events;
    size_t length = strlen(text) + 1;

    events = (struct MirDebugEvent *)realloc(
        mir.debug_events,
        (size_t)(mir.debug_event_count + 1) * sizeof(*mir.debug_events));
    if (events == NULL)
        fatal("cannot grow deferred metadata debug events");
    mir.debug_events = events;
    mir.debug_event_capacity = mir.debug_event_count + 1;
    mir.debug_events[mir.debug_event_count].text = (char *)malloc(length);
    if (mir.debug_events[mir.debug_event_count].text == NULL)
        fatal("cannot allocate deferred metadata debug text");
    memcpy(mir.debug_events[mir.debug_event_count].text, text, length);
    mir.debug_events[mir.debug_event_count].point = point;
    ++mir.debug_event_count;
}

static void verify_cached_mir_metadata_queries(void)
{
    int ok;
    setup(8, 1, 1);
    if (!mir_verify_and_dump()) {
        fprintf(stderr, "FAIL metadata query fixture verification\n");
        ++failures;
        return;
    }
    mir.object_count = 2;
    mir.insns[2].opcode = MIR_LOAD;
    mir.insns[2].object = 1;
    mir.insns[3].opcode = MIR_PHI;
    mir.insns[4].opcode = MIR_COMPOUND_ADDRESS;
    strcpy(mir.insns[4].name, "query_compound");
    mir.insns[4].immediate = -4;
    mir.insns[5].opcode = MIR_COMPOUND_ADDRESS;
    strcpy(mir.insns[5].name, "query_compound");
    mir.insns[5].immediate = -8;
    mir_invalidate_use_cache();
    ok = mir_object_is_fully_promoted(0) &&
         !mir_object_is_fully_promoted(1) &&
         !mir_object_is_fully_promoted(-1) &&
         !mir_object_is_fully_promoted(2) &&
         mir_has_phi_instruction() &&
         mir_find_compound_address("query_compound") == &mir.insns[4] &&
         mir_find_compound_address("missing") == NULL &&
         mir_find_compound_address("") == NULL;
    mir.insns[2].opcode = MIR_NOP;
    mir.insns[3].opcode = MIR_NOP;
    mir.insns[4].opcode = MIR_NOP;
    mir_invalidate_use_cache();
    ok = ok && mir_object_is_fully_promoted(1) &&
         !mir_has_phi_instruction() &&
         mir_find_compound_address("query_compound") == &mir.insns[5];
    strcpy(mir.insns[5].name, "renamed_compound");
    mir_invalidate_use_cache();
    ok = ok && mir_find_compound_address("query_compound") == NULL &&
         mir_find_compound_address("renamed_compound") == &mir.insns[5];
    if (!ok) {
        fprintf(stderr, "FAIL cached MIR metadata queries/invalidation\n");
        ++failures;
    }
    clear_liveness();
}

static void verify_indexed_debug_events(void)
{
    int saved_debug = opt_debug;
    int saved_lines = opt_debug_lines;
    MirStream *output;
    char text[128];
    size_t length;
    int ok;

    opt_debug = 1;
    opt_debug_lines = 0;
    setup(6, 1, 1);
    /* Declaration splicing can leave capture order different from points. */
    add_deferred_debug_event(3, "third\n");
    add_deferred_debug_event(1, "first\n");
    add_deferred_debug_event(1, "second\n");
    add_deferred_debug_event(6, "end\n");
    output = mir_stream_open();
    if (output == NULL)
        fatal("cannot create indexed debug test stream");
    mir_emit_debug_events(output, 1);
    mir_emit_debug_events(output, 3);
    mir_emit_debug_events(output, 6);
    mir_stream_rewind(output);
    length = mir_stream_read(text, 1, sizeof(text) - 1, output);
    text[length] = 0;
    ok = !strcmp(text, "first\nsecond\nthird\nend\n");
    mir_stream_close(output);
    /* Capturing another event must invalidate an already built index. */
    ok = mir_capture_debug_location("late.c", 42) && ok;
    output = mir_stream_open();
    if (output == NULL)
        fatal("cannot create indexed debug test stream");
    mir_emit_debug_events(output, 6);
    mir_stream_rewind(output);
    length = mir_stream_read(text, 1, sizeof(text) - 1, output);
    text[length] = 0;
    ok = ok && !strcmp(text, "end\n;@dcc-line \"late.c\" 42\n");
    mir_stream_close(output);
    mir_clear_debug_events();
    ok = ok && mir.debug_event_heads == NULL && mir.debug_event_next == NULL;
    if (!ok) {
        fprintf(stderr, "FAIL indexed debug event ordering/invalidation\n");
        ++failures;
    }
    opt_debug = saved_debug;
    opt_debug_lines = saved_lines;
}

static void check_deferred_function_pointer_result(const char *name)
{
    int ok = 1;
    int verified;

    ok = ok && mir.count == 11 && mir.next_value == 4;
    ok = ok && mir.declaration_placeholders[0] == 2;
    ok = ok && mir.declaration_placeholders[1] == 8;
    ok = ok && mir.declaration_scope_ends[0] == 10;
    ok = ok && mir.declaration_scope_ends[1] == 10;
    ok = ok && mir.debug_event_count == 1;
    ok = ok && mir.debug_events[0].point == 7;
    ok = ok && mir.insns[3].opcode == MIR_CONST;
    ok = ok && mir.insns[3].src1 == -1 && mir.insns[3].type == TYPE_LONG;
    ok = ok && mir.insns[4].opcode == MIR_ARG;
    ok = ok && mir.insns[4].src1 == mir.insns[3].dst;
    ok = ok && mir.insns[6].opcode == MIR_LOAD;
    ok = ok && mir.insns[6].type == (TYPE_INT | TYPE_PTR);
    ok = ok && !strcmp(mir.insns[6].name, "verify_deferred_callback");
    ok = ok && mir.insns[7].opcode == MIR_CALL;
    ok = ok && mir.insns[7].src1 == mir.insns[6].dst;
    ok = ok && mir.insns[7].type == TYPE_INT;
    ok = ok && !strcmp(mir.insns[7].name, "<indirect>");
    verified = mir_verify_and_dump();
    ok = ok && verified;
    if (!ok) {
        fprintf(stderr, "FAIL %s\n", name);
        ++failures;
    }
    clear_liveness();
}

static void verify_deferred_function_pointer_metadata(void)
{
    setup_deferred_function_pointer_call(0);
    if (!mir_verify_and_dump()) {
        fprintf(stderr, "FAIL deferred function-pointer verification control\n");
        ++failures;
    }
    clear_liveness();
    mir_resolve_deferred_metadata();
    check_deferred_function_pointer_result(
        "deferred function-pointer metadata insertion");
    mir_resolve_deferred_metadata();
    check_deferred_function_pointer_result(
        "deferred function-pointer metadata repeat");

    setup_deferred_function_pointer_call(1);
    expect_verification("malformed deferred function-pointer call", 0);
    mir_resolve_deferred_metadata();
    if (mir.count != 9 || mir.next_value != 2 ||
        mir.declaration_placeholders[0] != 2 ||
        mir.declaration_placeholders[1] != 6 ||
        mir.declaration_scope_ends[0] != 8 ||
        mir.declaration_scope_ends[1] != 8 ||
        mir.debug_events[0].point != 5) {
        fprintf(stderr, "FAIL malformed deferred metadata changed MIR state\n");
        ++failures;
    }
    strcpy(mir.insns[5].name, "verify_deferred_callback");
    mir_resolve_deferred_metadata();
    check_deferred_function_pointer_result(
        "deferred metadata retry after malformed call");
}

static void setup_deferred_direct_call_conversion(struct Sym *callee)
{
    struct Sym local;

    setup(6, 2, 1);
    mir.next_call_id = 1;
    mir.local_bytes = 4;
    memset(&local, 0, sizeof(local));
    strcpy(local.name, "verify_deferred_wide");
    local.type = TYPE_LONG;
    local.storage = SC_LOCAL;
    local.offset = -4;
    local.size = 4;
    mir_note_declared_symbol(&local);
    mir.object_count = 1;
    strcpy(mir.objects[0].name, local.name);
    mir.objects[0].type = local.type;
    mir.objects[0].storage = local.storage;
    mir.objects[0].offset = local.offset;

    mir.insns[1].opcode = MIR_LOAD;
    mir.insns[1].dst = 0;
    mir.insns[1].type = TYPE_INT;
    mir.insns[1].object = 0;
    strcpy(mir.insns[1].name, local.name);
    mir.insns[2].opcode = MIR_ARG;
    mir.insns[2].src1 = 0;
    mir.insns[2].type = TYPE_INT;
    mir.insns[3].opcode = MIR_CALL;
    mir.insns[3].dst = 1;
    mir.insns[3].type = TYPE_INT;
    strcpy(mir.insns[3].name, callee->name);
    mir.insns[5].src1 = 1;
    add_deferred_debug_event(3, ";@dcc-line \"x\" 1\n");
}

static void verify_deferred_direct_call_conversion(void)
{
    struct MirInsn argument;
    struct MirInsn call;
    struct Sym *callee;
    int saved_debug = opt_debug;
    int ok = 1;

    opt_debug = 1;
    callee = add_global("verify_deferred_direct_call", TYPE_INT, SC_FUNC);
    callee->has_proto = 1;
    callee->proto_nargs = 1;
    callee->proto_types[0] = TYPE_INT;
    setup_deferred_direct_call_conversion(callee);

    mir_resolve_deferred_metadata();
    ok = ok && mir.count == 7 && mir.next_value == 3;
    ok = ok && mir.insns[1].opcode == MIR_LOAD;
    ok = ok && mir.insns[1].type == TYPE_LONG;
    ok = ok && mir.insns[2].opcode == MIR_UNARY;
    ok = ok && mir.insns[2].src1 == 0;
    ok = ok && mir.insns[2].dst == 2;
    ok = ok && mir.insns[2].type == TYPE_INT;
    ok = ok && mir.insns[3].opcode == MIR_ARG;
    ok = ok && mir.insns[3].src1 == 2;
    ok = ok && mir.insns[3].type == TYPE_INT;
    ok = ok && mir.insns[4].opcode == MIR_CALL;
    ok = ok && mir.insns[4].secondary_offset == 0;
    ok = ok && mir.insns[6].opcode == MIR_RETURN;
    ok = ok && mir.insns[6].src1 == 1;
    ok = ok && mir.debug_events[0].point == 4;
    mir_resolve_deferred_metadata();
    ok = ok && mir.count == 7 && mir.next_value == 3;
    ok = ok && mir_verify_and_dump();
    if (!ok) {
        fprintf(stderr, "FAIL deferred direct-call conversion repair\n");
        ++failures;
    }
    clear_liveness();

    setup_deferred_direct_call_conversion(callee);
    argument = mir.insns[2];
    mir.insns[2].opcode = MIR_NOP;
    mir.insns[2].src1 = -1;
    mir.insns[4] = argument;
    mir_resolve_deferred_metadata();
    ok = mir.count == 6 && mir.next_value == 2;
    ok = ok && mir.insns[3].opcode == MIR_CALL;
    ok = ok && mir.insns[4].opcode == MIR_ARG;
    ok = ok && mir.debug_events[0].point == 3;
    mir.insns[2] = argument;
    mir.insns[4].opcode = MIR_NOP;
    mir.insns[4].src1 = -1;
    mir_resolve_deferred_metadata();
    ok = ok && mir.count == 7 && mir.next_value == 3;
    ok = ok && mir.insns[2].opcode == MIR_UNARY;
    ok = ok && mir.insns[3].opcode == MIR_ARG;
    ok = ok && mir.insns[4].opcode == MIR_CALL;
    ok = ok && mir.debug_events[0].point == 4;
    if (!ok) {
        fprintf(stderr,
                "FAIL malformed deferred direct-call transaction\n");
        ++failures;
    }

    setup_deferred_direct_call_conversion(callee);
    mir.insns[4] = mir.insns[3];
    mir.insns[3] = mir.insns[2];
    mir_resolve_deferred_metadata();
    ok = mir.count == 6 && mir.next_value == 2;
    ok = ok && mir.insns[2].opcode == MIR_ARG;
    ok = ok && mir.insns[3].opcode == MIR_ARG;
    ok = ok && mir.insns[4].opcode == MIR_CALL;
    ok = ok && mir.debug_events[0].point == 3;
    mir.insns[3].opcode = MIR_NOP;
    mir.insns[3].src1 = -1;
    mir_resolve_deferred_metadata();
    ok = ok && mir.count == 7 && mir.next_value == 3;
    ok = ok && mir.insns[2].opcode == MIR_UNARY;
    ok = ok && mir.insns[3].opcode == MIR_ARG;
    ok = ok && mir.insns[5].opcode == MIR_CALL;
    ok = ok && mir.debug_events[0].point == 4;
    if (!ok) {
        fprintf(stderr,
                "FAIL duplicate deferred direct-call transaction\n");
        ++failures;
    }

    setup_deferred_direct_call_conversion(callee);
    mir.insns[2].immediate = 1;
    mir_resolve_deferred_metadata();
    ok = mir.count == 6 && mir.next_value == 2;
    ok = ok && mir.insns[2].opcode == MIR_ARG;
    ok = ok && mir.debug_events[0].point == 3;
    mir.insns[2].immediate = 0;
    mir_resolve_deferred_metadata();
    ok = ok && mir.count == 7 && mir.next_value == 3;
    ok = ok && mir.insns[2].opcode == MIR_UNARY;
    ok = ok && mir.insns[3].opcode == MIR_ARG;
    ok = ok && mir.insns[4].opcode == MIR_CALL;
    ok = ok && mir.debug_events[0].point == 4;
    if (!ok) {
        fprintf(stderr,
                "FAIL sparse deferred direct-call transaction\n");
        ++failures;
    }

    setup_deferred_direct_call_conversion(callee);
    mir.insns[4] = mir.insns[3];
    mir_resolve_deferred_metadata();
    ok = mir.count == 6 && mir.next_value == 2;
    ok = ok && mir.insns[3].opcode == MIR_CALL;
    ok = ok && mir.insns[4].opcode == MIR_CALL;
    ok = ok && mir.debug_events[0].point == 3;
    mir.insns[4].opcode = MIR_NOP;
    mir.insns[4].dst = -1;
    mir_resolve_deferred_metadata();
    ok = ok && mir.count == 7 && mir.next_value == 3;
    ok = ok && mir.insns[2].opcode == MIR_UNARY;
    ok = ok && mir.insns[3].opcode == MIR_ARG;
    ok = ok && mir.insns[4].opcode == MIR_CALL;
    ok = ok && mir.debug_events[0].point == 4;
    if (!ok) {
        fprintf(stderr,
                "FAIL repeated-ID deferred direct-call transaction\n");
        ++failures;
    }

    setup_deferred_direct_call_conversion(callee);
    mir.insns[2].immediate = -1;
    mir_resolve_deferred_metadata();
    ok = mir.count == 6 && mir.next_value == 2;
    ok = ok && mir.insns[2].opcode == MIR_ARG;
    ok = ok && mir.debug_events[0].point == 3;
    mir.insns[2].immediate = 0;
    mir_resolve_deferred_metadata();
    ok = ok && mir.count == 7 && mir.next_value == 3;
    ok = ok && mir.insns[2].opcode == MIR_UNARY;
    ok = ok && mir.insns[3].opcode == MIR_ARG;
    ok = ok && mir.insns[4].opcode == MIR_CALL;
    if (!ok) {
        fprintf(stderr,
                "FAIL negative-position deferred direct-call transaction\n");
        ++failures;
    }

    setup_deferred_direct_call_conversion(callee);
    callee->proto_nargs = 2;
    callee->proto_types[1] = TYPE_LONG;
    mir_resolve_deferred_metadata();
    ok = mir.count == 6 && mir.next_value == 2;
    ok = ok && mir.insns[2].opcode == MIR_ARG;
    ok = ok && mir.debug_events[0].point == 3;
    callee->proto_nargs = 1;
    mir_resolve_deferred_metadata();
    ok = ok && mir.count == 7 && mir.next_value == 3;
    ok = ok && mir.insns[2].opcode == MIR_UNARY;
    ok = ok && mir.insns[3].opcode == MIR_ARG;
    ok = ok && mir.insns[4].opcode == MIR_CALL;
    if (!ok) {
        fprintf(stderr,
                "FAIL short fixed deferred direct-call transaction\n");
        ++failures;
    }

    setup_deferred_direct_call_conversion(callee);
    argument = mir.insns[2];
    call = mir.insns[3];
    mir.insns[3] = argument;
    mir.insns[3].immediate = 1;
    mir.insns[4] = call;
    mir_resolve_deferred_metadata();
    ok = mir.count == 6 && mir.next_value == 2;
    ok = ok && mir.insns[2].opcode == MIR_ARG;
    ok = ok && mir.insns[3].opcode == MIR_ARG;
    ok = ok && mir.insns[4].opcode == MIR_CALL;
    ok = ok && mir.debug_events[0].point == 3;
    callee->proto_variadic = 1;
    mir_resolve_deferred_metadata();
    ok = ok && mir.count == 7 && mir.next_value == 3;
    ok = ok && mir.insns[2].opcode == MIR_UNARY;
    ok = ok && mir.insns[3].opcode == MIR_ARG;
    ok = ok && mir.insns[3].type == TYPE_INT;
    ok = ok && mir.insns[4].opcode == MIR_ARG;
    ok = ok && mir.insns[4].type == TYPE_LONG;
    ok = ok && mir.insns[5].opcode == MIR_CALL;
    ok = ok && mir.debug_events[0].point == 4;
    if (!ok) {
        fprintf(stderr,
                "FAIL fixed/variadic deferred direct-call transaction\n");
        ++failures;
    }
    callee->proto_variadic = 0;

    setup_deferred_direct_call_conversion(callee);
    mir.insns[3].src1 = 0;
    mir_resolve_deferred_metadata();
    ok = mir.count == 6 && mir.next_value == 2;
    ok = ok && mir.insns[2].opcode == MIR_ARG;
    mir.insns[3].src1 = -1;
    mir.insns[3].src2 = 0;
    mir_resolve_deferred_metadata();
    ok = ok && mir.count == 6 && mir.next_value == 2;
    ok = ok && mir.insns[2].opcode == MIR_ARG;
    mir.insns[3].src2 = -1;
    mir_resolve_deferred_metadata();
    ok = ok && mir.count == 7 && mir.next_value == 3;
    ok = ok && mir.insns[2].opcode == MIR_UNARY;
    ok = ok && mir.insns[3].opcode == MIR_ARG;
    ok = ok && mir.insns[4].opcode == MIR_CALL;
    if (!ok) {
        fprintf(stderr,
                "FAIL sourced deferred direct-call transaction\n");
        ++failures;
    }

    setup_deferred_direct_call_conversion(callee);
    callee->storage = SC_GLOBAL;
    mir_resolve_deferred_metadata();
    ok = mir.count == 6 && mir.next_value == 2;
    ok = ok && mir.insns[2].opcode == MIR_ARG;
    callee->storage = SC_FUNC;
    mir_resolve_deferred_metadata();
    ok = ok && mir.count == 7 && mir.next_value == 3;
    ok = ok && mir.insns[2].opcode == MIR_UNARY;
    ok = ok && mir.insns[3].opcode == MIR_ARG;
    ok = ok && mir.insns[4].opcode == MIR_CALL;
    if (!ok) {
        fprintf(stderr,
                "FAIL non-function deferred direct-call transaction\n");
        ++failures;
    }

    opt_debug = 0;
    setup_deferred_direct_call_conversion(callee);
    mir_resolve_deferred_metadata();
    ok = mir.count == 6 && mir.next_value == 2;
    ok = ok && mir.insns[1].type == TYPE_LONG;
    ok = ok && mir.insns[2].opcode == MIR_ARG;
    ok = ok && mir.insns[2].src1 == 0;
    ok = ok && mir.insns[2].type == TYPE_INT;
    ok = ok && mir.insns[3].opcode == MIR_CALL;
    ok = ok && mir.debug_events[0].point == 3;
    if (!ok) {
        fprintf(stderr, "FAIL release deferred direct-call gating\n");
        ++failures;
    }

    opt_debug = 1;
    setup_deferred_direct_call_conversion(callee);
    mir.insns[2].secondary_offset = -1;
    mir.insns[3].secondary_offset = -1;
    mir_resolve_deferred_metadata();
    ok = mir.count == 6 && mir.next_value == 2;
    ok = ok && mir.insns[2].opcode == MIR_ARG;
    ok = ok && mir.debug_events[0].point == 3;
    mir.insns[2].secondary_offset = 0;
    mir.insns[3].secondary_offset = 0;
    mir_resolve_deferred_metadata();
    ok = ok && mir.count == 7 && mir.next_value == 3;
    ok = ok && mir.insns[2].opcode == MIR_UNARY;
    ok = ok && mir.insns[3].opcode == MIR_ARG;
    ok = ok && mir.insns[4].opcode == MIR_CALL;
    if (!ok) {
        fprintf(stderr,
                "FAIL negative-ID deferred direct-call transaction\n");
        ++failures;
    }

    setup_deferred_direct_call_conversion(callee);
    callee->proto_nargs = -1;
    mir_resolve_deferred_metadata();
    ok = mir.count == 6 && mir.next_value == 2;
    ok = ok && mir.insns[2].opcode == MIR_ARG;
    callee->proto_nargs = MAX_PROTO_PARAMS + 1;
    mir_resolve_deferred_metadata();
    ok = ok && mir.count == 6 && mir.next_value == 2;
    ok = ok && mir.insns[2].opcode == MIR_ARG;
    callee->proto_nargs = 1;
    mir_resolve_deferred_metadata();
    ok = ok && mir.count == 7 && mir.next_value == 3;
    ok = ok && mir.insns[2].opcode == MIR_UNARY;
    ok = ok && mir.insns[3].opcode == MIR_ARG;
    ok = ok && mir.insns[4].opcode == MIR_CALL;
    if (!ok) {
        fprintf(stderr,
                "FAIL prototype-bound deferred direct-call transaction\n");
        ++failures;
    }

    setup_deferred_direct_call_conversion(callee);
    callee->has_proto = 0;
    callee->proto_nargs = 0;
    mir_resolve_deferred_metadata();
    ok = mir.count == 6 && mir.next_value == 2;
    ok = ok && mir.insns[1].type == TYPE_LONG;
    ok = ok && mir.insns[2].opcode == MIR_ARG;
    ok = ok && mir.insns[2].src1 == 0;
    ok = ok && mir.insns[2].type == TYPE_LONG;
    ok = ok && mir.insns[3].opcode == MIR_CALL;
    if (!ok) {
        fprintf(stderr,
                "FAIL unprototyped deferred direct-call preservation\n");
        ++failures;
    }
    callee->has_proto = 1;
    callee->proto_nargs = 1;

    setup_deferred_direct_call_conversion(callee);
    argument = mir.insns[2];
    call = mir.insns[3];
    mir.insns[2].immediate = 1;
    mir.insns[3] = argument;
    mir.insns[4] = call;
    callee->proto_nargs = 2;
    callee->proto_types[1] = TYPE_LONG;
    mir_resolve_deferred_metadata();
    ok = mir.count == 7 && mir.next_value == 3;
    ok = ok && mir.insns[2].opcode == MIR_ARG;
    ok = ok && mir.insns[2].immediate == 1;
    ok = ok && mir.insns[2].type == TYPE_LONG;
    ok = ok && mir.insns[3].opcode == MIR_UNARY;
    ok = ok && mir.insns[3].src1 == 0;
    ok = ok && mir.insns[3].type == TYPE_INT;
    ok = ok && mir.insns[4].opcode == MIR_ARG;
    ok = ok && mir.insns[4].immediate == 0;
    ok = ok && mir.insns[4].src1 == mir.insns[3].dst;
    ok = ok && mir.insns[4].type == TYPE_INT;
    ok = ok && mir.insns[5].opcode == MIR_CALL;
    ok = ok && mir_verify_and_dump();
    if (!ok) {
        fprintf(stderr,
                "FAIL reverse-order deferred direct-call repair\n");
        ++failures;
    }
    clear_liveness();
    callee->proto_nargs = 1;
    opt_debug = saved_debug;
}

static void setup_deferred_binary_conversion(struct Sym *local,
                                             int narrow_on_right)
{
    setup(5, 3, 1);
    memset(local, 0, sizeof(*local));
    strcpy(local->name, "verify_deferred_narrow");
    local->type = TYPE_INT;
    local->storage = SC_LOCAL;
    local->offset = -2;
    local->size = 2;
    mir_note_declared_symbol(local);
    mir.insns[1].opcode = narrow_on_right ? MIR_CONST : MIR_LOAD;
    mir.insns[1].dst = 0;
    mir.insns[1].type = TYPE_LONG;
    mir.insns[1].immediate = 32;
    if (!narrow_on_right)
        strcpy(mir.insns[1].name, local->name);
    mir.insns[2].opcode = narrow_on_right ? MIR_LOAD : MIR_CONST;
    mir.insns[2].dst = 1;
    mir.insns[2].type = TYPE_LONG;
    mir.insns[2].immediate = 32;
    if (narrow_on_right)
        strcpy(mir.insns[2].name, local->name);
    mir.insns[3].opcode = MIR_BINARY;
    mir.insns[3].dst = 2;
    mir.insns[3].src1 = 0;
    mir.insns[3].src2 = 1;
    mir.insns[3].type = TYPE_INT;
    mir.insns[3].secondary_offset = TYPE_LONG;
    mir.insns[3].immediate = '<';
    mir.insns[4].src1 = 2;
}

static void verify_deferred_binary_conversion(void)
{
    struct Sym local;
    int saved_debug = opt_debug;
    int ok = 1;

    opt_debug = 1;
    setup_deferred_binary_conversion(&local, 0);

    mir_resolve_deferred_metadata();
    ok = ok && mir.count == 6 && mir.next_value == 4;
    ok = ok && mir.insns[1].opcode == MIR_LOAD;
    ok = ok && mir.insns[1].type == TYPE_INT;
    ok = ok && mir.insns[3].opcode == MIR_UNARY;
    ok = ok && mir.insns[3].src1 == 0;
    ok = ok && mir.insns[3].dst == 3;
    ok = ok && mir.insns[3].type == TYPE_LONG;
    ok = ok && mir.insns[4].opcode == MIR_BINARY;
    ok = ok && mir.insns[4].src1 == 3;
    ok = ok && mir.insns[4].src2 == 1;
    ok = ok && mir.insns[5].opcode == MIR_RETURN;
    ok = ok && mir.insns[5].src1 == 2;
    mir_resolve_deferred_metadata();
    ok = ok && mir.count == 6 && mir.next_value == 4;
    ok = ok && mir_verify_and_dump();
    if (!ok) {
        fprintf(stderr, "FAIL deferred binary conversion repair\n");
        ++failures;
    }
    clear_liveness();

    setup_deferred_binary_conversion(&local, 1);
    mir_resolve_deferred_metadata();
    ok = mir.count == 6 && mir.next_value == 4;
    ok = ok && mir.insns[1].opcode == MIR_CONST;
    ok = ok && mir.insns[1].type == TYPE_LONG;
    ok = ok && mir.insns[2].opcode == MIR_LOAD;
    ok = ok && mir.insns[2].type == TYPE_INT;
    ok = ok && mir.insns[3].opcode == MIR_UNARY;
    ok = ok && mir.insns[3].src1 == 1;
    ok = ok && mir.insns[3].dst == 3;
    ok = ok && mir.insns[3].type == TYPE_LONG;
    ok = ok && mir.insns[4].opcode == MIR_BINARY;
    ok = ok && mir.insns[4].src1 == 0;
    ok = ok && mir.insns[4].src2 == 3;
    ok = ok && mir.insns[5].opcode == MIR_RETURN;
    ok = ok && mir.insns[5].src1 == 2;
    mir_resolve_deferred_metadata();
    ok = ok && mir.count == 6 && mir.next_value == 4;
    ok = ok && mir_verify_and_dump();
    if (!ok) {
        fprintf(stderr, "FAIL deferred right binary conversion repair\n");
        ++failures;
    }
    clear_liveness();

    opt_debug = 0;
    setup_deferred_binary_conversion(&local, 0);
    mir_resolve_deferred_metadata();
    ok = mir.count == 5 && mir.next_value == 3;
    ok = ok && mir.insns[1].opcode == MIR_LOAD;
    ok = ok && mir.insns[1].type == TYPE_INT;
    ok = ok && mir.insns[3].opcode == MIR_BINARY;
    ok = ok && mir.insns[3].src1 == 0;
    ok = ok && mir.insns[3].src2 == 1;
    if (!ok) {
        fprintf(stderr, "FAIL release deferred binary conversion gating\n");
        ++failures;
    }
    opt_debug = saved_debug;
}

/* Repair must not widen a shift to its count's width: a long count typed
 * after lowering leaves a word shift a word shift, and a byte shift an int
 * shift as a count narrowed at lowering does. */
static void setup_shift_with_late_long_count(int left_type)
{
    setup(5, 3, 1);
    mir.insns[1].opcode = MIR_CONST;
    mir.insns[1].dst = 0;
    mir.insns[1].type = left_type;
    mir.insns[1].immediate = 5;
    mir.insns[2].opcode = MIR_CONST;
    mir.insns[2].dst = 1;
    mir.insns[2].type = TYPE_LONG;
    mir.insns[2].immediate = 3;
    mir.insns[3].opcode = MIR_BINARY;
    mir.insns[3].dst = 2;
    mir.insns[3].src1 = 0;
    mir.insns[3].src2 = 1;
    mir.insns[3].type = left_type;
    mir.insns[3].secondary_offset = left_type;
    mir.insns[3].immediate = TOK_SHL;
    mir.insns[4].src1 = 2;
}

static void verify_shift_count_never_widens_result(void)
{
    static const int left_types[2] = { TYPE_INT | TYPE_UNSIGNED, TYPE_CHAR };
    static const int result_types[2] = { TYPE_INT | TYPE_UNSIGNED, TYPE_INT };
    int shape;

    for (shape = 0; shape < 2; ++shape) {
        int ok;

        setup_shift_with_late_long_count(left_types[shape]);
        mir_resolve_deferred_metadata();
        ok = mir.count == 5 && mir.insns[3].opcode == MIR_BINARY;
        ok = ok && mir.insns[3].type == result_types[shape];
        ok = ok && mir.insns[3].secondary_offset == result_types[shape];
        ok = ok && mir_verify_and_dump();
        if (!ok) {
            fprintf(stderr, "FAIL shift count widened shift result %d\n",
                    shape);
            ++failures;
        }
        clear_liveness();
    }
}

static void verify_deferred_metadata_coordinates(void)
{
    int ok = 1;

    setup_deferred_function_pointer_call(0);
    mir.debug_events[0].point = 3;
    add_deferred_debug_event(5, ";@dcc-line \"x\" 2\n");
    add_deferred_debug_event(9, ";@dcc-line \"x\" 3\n");
    add_deferred_debug_event(INT_MAX, ";@dcc-line \"x\" 4\n");
    mir_reserve_declaration(3);
    mir.declaration_count = 4;
    mir.declaration_placeholders[2] = 4;
    mir.declaration_scope_ends[2] = 5;
    mir.declaration_scope_labels[2] = -1;
    mir.declaration_placeholders[3] = INT_MAX;
    mir.declaration_scope_ends[3] = INT_MAX;
    mir.declaration_scope_labels[3] = -1;
    mir.insns[4].opcode = MIR_DECL_PLACEHOLDER;

    mir_resolve_deferred_metadata();
    ok = ok && mir.count == 11 && mir.next_value == 4;
    ok = ok && mir.declaration_placeholders[2] == 5;
    ok = ok && mir.declaration_scope_ends[2] == 6;
    ok = ok && mir.declaration_placeholders[3] == INT_MAX;
    ok = ok && mir.declaration_scope_ends[3] == INT_MAX;
    ok = ok && mir.debug_events[0].point == 4;
    ok = ok && mir.debug_events[1].point == 7;
    ok = ok && mir.debug_events[2].point == 11;
    ok = ok && mir.debug_events[3].point == INT_MAX;
    ok = ok && mir.insns[5].opcode == MIR_DECL_PLACEHOLDER;
    ok = ok && mir.insns[6].opcode == MIR_LOAD;
    if (!ok) {
        fprintf(stderr, "FAIL deferred metadata coordinate updates\n");
        ++failures;
    }
}

static void verify_deferred_subscript_probe_cleanup(void)
{
    setup(6, 3, 1);
    mir.insns[2].memory_flags = MIR_MEMORY_FLAG_SUBSCRIPT_VALUE;
    mir.insns[3].opcode = MIR_LOAD_INDIRECT;
    mir.insns[3].dst = 1;
    mir.insns[3].src1 = 0;
    mir.insns[3].type = TYPE_INT;
    mir.insns[3].memory_size = 2;
    mir.insns[3].memory_flags =
        MIR_MEMORY_FLAG_SUBSCRIPT_VALUE | MIR_MEMORY_FLAG_VOLATILE;
    mir.insns[4].opcode = MIR_CALL;
    mir.insns[4].dst = 2;
    mir.insns[4].memory_flags = MIR_CALL_FLAG_REVERSE_CONDITIONAL_ARGS;
    strcpy(mir.insns[4].name, "verify_subscript_cleanup");

    mir_resolve_deferred_metadata();
    if (mir.insns[2].opcode != MIR_NOP || mir.insns[2].memory_flags != 0 ||
        mir.insns[3].opcode != MIR_LOAD_INDIRECT ||
        mir.insns[3].src1 != 0 ||
        mir.insns[3].memory_flags != MIR_MEMORY_FLAG_VOLATILE ||
        mir.insns[4].memory_flags != MIR_CALL_FLAG_REVERSE_CONDITIONAL_ARGS) {
        fprintf(stderr, "FAIL deferred subscript probe cleanup\n");
        ++failures;
    }
}

static void verify_deferred_metadata_alias_bounds(void)
{
    int ok = 1;

    setup(6, 2, 1);
    mir.insns[1].opcode = MIR_LOAD;
    mir.insns[1].dst = 0;
    strcpy(mir.insns[1].name, "outer");
    mir.insns[2].opcode = MIR_DECL_PLACEHOLDER;
    mir.insns[3].opcode = MIR_LOAD;
    mir.insns[3].dst = 1;
    strcpy(mir.insns[3].name, "outer");
    mir.insns[4].opcode = MIR_LOAD;
    strcpy(mir.insns[4].name, "outer");
    mir_reserve_declaration(0);
    mir.declaration_count = 1;
    mir.declaration_placeholders[0] = 2;
    mir.declaration_scope_ends[0] = 4;
    mir.declaration_scope_labels[0] = -1;
    mir_reserve_alias(0);
    mir.alias_count = 1;
    strcpy(mir.alias_source_names[0], "outer");
    strcpy(mir.alias_internal_names[0], "outer#b0");
    mir.alias_declaration_indices[0] = 0;
    mir_resolve_deferred_metadata();
    ok = ok && !strcmp(mir.insns[1].name, "outer");
    ok = ok && !strcmp(mir.insns[3].name, "outer#b0");
    ok = ok && !strcmp(mir.insns[4].name, "outer");

    setup(6, 2, 1);
    mir.insns[1].opcode = MIR_LOAD;
    mir.insns[1].dst = 0;
    strcpy(mir.insns[1].name, "outer");
    mir.insns[3].opcode = MIR_LOAD;
    mir.insns[3].dst = 1;
    strcpy(mir.insns[3].name, "outer");
    mir_reserve_declaration(0);
    mir.declaration_count = 1;
    mir.declaration_placeholders[0] = -2;
    mir.declaration_scope_ends[0] = 4;
    mir.declaration_scope_labels[0] = -1;
    mir_reserve_alias(0);
    mir.alias_count = 1;
    strcpy(mir.alias_source_names[0], "outer");
    strcpy(mir.alias_internal_names[0], "outer#b0");
    mir.alias_declaration_indices[0] = 0;
    mir_resolve_deferred_metadata();
    ok = ok && !strcmp(mir.insns[1].name, "outer");
    ok = ok && !strcmp(mir.insns[3].name, "outer");

    mir.alias_declaration_indices[0] = mir.declaration_count;
    mir_resolve_deferred_metadata();
    ok = ok && !strcmp(mir.insns[1].name, "outer");
    ok = ok && !strcmp(mir.insns[3].name, "outer");

    setup(8, 2, 2);
    mir.object_count = 1;
    strcpy(mir.objects[0].name, "outer#b1#0");
    mir.objects[0].type = TYPE_INT;
    mir.insns[1].opcode = MIR_LOAD;
    mir.insns[1].dst = 0;
    strcpy(mir.insns[1].name, "outer");
    mir.insns[2].opcode = MIR_DECL_PLACEHOLDER;
    mir.insns[3].opcode = MIR_LOAD;
    mir.insns[3].dst = 1;
    strcpy(mir.insns[3].name, "outer");
    mir.insns[4].opcode = MIR_MEMBER_ADDRESS;
    strcpy(mir.insns[4].name, "field");
    strcpy(mir.insns[4].base_name, "outer");
    mir.insns[5].opcode = MIR_LABEL;
    mir.insns[5].label = 1;
    mir.insns[6].opcode = MIR_LOAD;
    strcpy(mir.insns[6].name, "outer");
    mir_reserve_declaration(0);
    mir.declaration_count = 1;
    mir.declaration_placeholders[0] = 2;
    mir.declaration_scope_ends[0] = 7;
    mir.declaration_scope_labels[0] = 1;
    mir_reserve_alias(0);
    mir.alias_count = 1;
    strcpy(mir.alias_source_names[0], "outer");
    strcpy(mir.alias_internal_names[0], "outer#b1#0");
    mir.alias_declaration_indices[0] = 0;
    mir_resolve_deferred_metadata();
    ok = ok && !strcmp(mir.insns[1].name, "outer");
    ok = ok && !strcmp(mir.insns[3].name, "outer#b1#0");
    ok = ok && mir.insns[3].object == 0;
    ok = ok && !strcmp(mir.insns[4].name, "field");
    ok = ok && !strcmp(mir.insns[4].base_name, "outer#b1#0");
    ok = ok && !strcmp(mir.insns[6].name, "outer");

    setup(7, 2, 2);
    mir.object_count = 1;
    strcpy(mir.objects[0].name, "outer#b1#0");
    mir.objects[0].type = TYPE_INT;
    mir.insns[2].opcode = MIR_DECL_PLACEHOLDER;
    mir.insns[3].opcode = MIR_LOAD;
    mir.insns[3].dst = 1;
    strcpy(mir.insns[3].name, "outer");
    mir.insns[4].opcode = MIR_LOAD;
    strcpy(mir.insns[4].name, "outer");
    mir_reserve_declaration(0);
    mir.declaration_count = 1;
    mir.declaration_placeholders[0] = 2;
    mir.declaration_scope_ends[0] = 6;
    mir.declaration_scope_labels[0] = 0;
    mir_reserve_alias(0);
    mir.alias_count = 1;
    strcpy(mir.alias_source_names[0], "outer");
    strcpy(mir.alias_internal_names[0], "outer#b1#0");
    mir.alias_declaration_indices[0] = 0;
    mir_resolve_deferred_metadata();
    ok = ok && !strcmp(mir.insns[3].name, "outer");
    ok = ok && !strcmp(mir.insns[4].name, "outer");
    if (!ok) {
        fprintf(stderr, "FAIL deferred metadata alias bounds\n");
        ++failures;
    }
}

static void verify_deferred_for_init_alias_window(void)
{
    int ok = 1;

    setup(10, 4, 3);
    mir.object_count = 1;
    strcpy(mir.objects[0].name, "counter#1#0");
    mir.objects[0].type = TYPE_INT;
    mir.insns[1].opcode = MIR_LABEL;
    mir.insns[1].label = 1;
    mir.insns[2].opcode = MIR_DECL_PLACEHOLDER;
    mir.insns[3].opcode = MIR_BRANCH_FALSE;
    mir.insns[3].src1 = 0;
    mir.insns[3].label = 1;
    mir.insns[4].opcode = MIR_LOAD;
    mir.insns[4].dst = 1;
    strcpy(mir.insns[4].name, "counter");
    mir.insns[5].opcode = MIR_BRANCH_FALSE;
    mir.insns[5].src1 = 0;
    mir.insns[5].label = 2;
    mir.insns[6].opcode = MIR_LOAD;
    mir.insns[6].dst = 2;
    strcpy(mir.insns[6].name, "counter");
    mir.insns[7].opcode = MIR_LABEL;
    mir.insns[7].label = 2;
    mir.insns[8].opcode = MIR_LOAD;
    mir.insns[8].dst = 3;
    strcpy(mir.insns[8].name, "counter");
    mir_reserve_declaration(0);
    mir.declaration_count = 1;
    mir.declaration_placeholders[0] = 2;
    mir.declaration_scope_ends[0] = 9;
    mir.declaration_scope_labels[0] = -1;
    mir_reserve_alias(0);
    mir.alias_count = 1;
    strcpy(mir.alias_source_names[0], "counter");
    strcpy(mir.alias_internal_names[0], "counter#1#0");
    mir.alias_declaration_indices[0] = 0;
    mir_resolve_deferred_metadata();
    ok = ok && !strcmp(mir.insns[4].name, "counter#1#0");
    ok = ok && mir.insns[4].object == 0;
    ok = ok && !strcmp(mir.insns[6].name, "counter#1#0");
    ok = ok && mir.insns[6].object == 0;
    ok = ok && !strcmp(mir.insns[8].name, "counter");
    if (!ok) {
        fprintf(stderr, "FAIL deferred for-init alias window\n");
        ++failures;
    }
}

static void verify_deferred_metadata_merge_demotion(void)
{
    struct Sym array;
    int ok = 1;

    setup(4, 3, 1);
    memset(&array, 0, sizeof(array));
    strcpy(array.name, "shadow_array");
    array.type = TYPE_INT;
    array.storage = SC_LOCAL;
    array.offset = -4;
    array.size = 4;
    array.is_array = 1;
    array.array_len = 2;
    array.dim_count = 1;
    array.dims[0] = 2;
    array.elem_size = 2;
    mir_note_declared_symbol(&array);
    mir.object_count = 1;
    strcpy(mir.objects[0].name, "live_shadow");
    mir.objects[0].type = TYPE_LONG;
    mir.objects[0].storage = SC_LOCAL;
    mir.objects[0].offset = -8;
    mir.insns[1].opcode = MIR_OBJECT_MERGE;
    mir.insns[1].dst = 1;
    mir.insns[1].type = TYPE_INT;
    strcpy(mir.insns[1].name, array.name);
    mir.insns[2].opcode = MIR_OBJECT_MERGE;
    mir.insns[2].dst = 2;
    mir.insns[2].type = TYPE_INT;
    mir.insns[2].object = 0;
    strcpy(mir.insns[2].name, "live_shadow");
    mir.insns[3].src1 = 1;
    mir_resolve_deferred_metadata();
    ok = ok && mir.insns[1].opcode == MIR_ADDRESS;
    ok = ok && mir.insns[1].type == type_add_ptr(TYPE_INT);
    ok = ok && mir.insns[1].object == -1;
    ok = ok && !strcmp(mir.insns[1].name, array.name);
    ok = ok && mir.insns[2].opcode == MIR_OBJECT_MERGE;
    ok = ok && mir.insns[2].type == TYPE_LONG;
    ok = ok && mir.insns[2].object == 0;
    if (!ok) {
        fprintf(stderr, "FAIL deferred metadata merge demotion\n");
        ++failures;
    }
}

static void verify_deferred_scoped_type_repair(void)
{
    struct Sym local;
    int ok = 1;

    setup(8, 5, 1);
    memset(&local, 0, sizeof(local));
    strcpy(local.name, "shadow");
    local.type = TYPE_LONG;
    local.storage = SC_LOCAL;
    local.offset = -4;
    local.size = 4;
    mir_note_declared_symbol(&local);
    mir.object_count = 1;
    strcpy(mir.objects[0].name, "shadow#b1#0");
    mir.objects[0].type = TYPE_LONG;
    mir.objects[0].storage = SC_LOCAL;
    mir.objects[0].offset = -4;
    mir.insns[2].opcode = MIR_DECL_PLACEHOLDER;
    mir.insns[3].opcode = MIR_LOAD;
    mir.insns[3].dst = 1;
    mir.insns[3].type = TYPE_INT;
    strcpy(mir.insns[3].name, "shadow");
    mir.insns[4].opcode = MIR_UNARY;
    mir.insns[4].dst = 2;
    mir.insns[4].src1 = 1;
    mir.insns[4].type = TYPE_INT;
    mir.insns[4].immediate = '+';
    mir.insns[5].opcode = MIR_PHI;
    mir.insns[5].dst = 3;
    mir.insns[5].src1 = 1;
    mir.insns[5].src2 = 1;
    mir.insns[5].type = TYPE_INT;
    mir.insns[6].opcode = MIR_UNARY;
    mir.insns[6].dst = 4;
    mir.insns[6].src1 = 1;
    mir.insns[6].type = TYPE_INT;
    mir.insns[6].immediate = '!';
    mir.insns[7].src1 = 4;
    mir_reserve_declaration(0);
    mir.declaration_count = 1;
    mir.declaration_placeholders[0] = 2;
    mir.declaration_scope_ends[0] = 7;
    mir.declaration_scope_labels[0] = -1;
    mir_reserve_alias(0);
    mir.alias_count = 1;
    strcpy(mir.alias_source_names[0], "shadow");
    strcpy(mir.alias_internal_names[0], "shadow#b1#0");
    mir.alias_declaration_indices[0] = 0;
    mir_resolve_deferred_metadata();
    ok = ok && !strcmp(mir.insns[3].name, "shadow#b1#0");
    ok = ok && mir.insns[3].object == 0;
    ok = ok && mir.insns[3].type == TYPE_LONG;
    ok = ok && mir.insns[4].type == TYPE_LONG;
    ok = ok && mir.insns[5].type == TYPE_LONG;
    ok = ok && mir.insns[6].type == TYPE_INT;
    if (!ok) {
        fprintf(stderr, "FAIL deferred scoped type repair\n");
        ++failures;
    }
}

static void verify_deferred_load_return_conversions(void)
{
    const int return_types[] = {
        TYPE_CHAR | TYPE_UNSIGNED, TYPE_LONG, TYPE_INT
    };
    int indirect;
    int target;
    int ok = 1;

    for (indirect = 0; indirect < 2; ++indirect) {
        for (target = 0; target < 3; ++target) {
            struct AstNode ident;
            struct AstNode dereference;
            struct AstNode statement;
            struct Sym local;
            const struct MirInsn *conversion;
            const struct MirInsn *source;
            int count;
            int values;

            setup(2, 1, 1);
            mir.count = 1;
            mir.next_value = 0;
            memset(&ident, 0, sizeof(ident));
            memset(&dereference, 0, sizeof(dereference));
            memset(&statement, 0, sizeof(statement));
            memset(&local, 0, sizeof(local));
            ident.kind = AST_IDENT;
            ident.sval = "verify_deferred_value";
            dereference.kind = AST_UNARY;
            dereference.op = '*';
            dereference.a = &ident;
            statement.kind = AST_RETURN;
            statement.a = indirect ? &dereference : &ident;
            mir.return_type = return_types[target];
            mir_capture_stmt(&statement);
            count = mir.count;
            values = mir.next_value;

            strcpy(local.name, ident.sval);
            local.type = indirect ? TYPE_INT | TYPE_PTR : TYPE_INT;
            local.storage = SC_LOCAL;
            local.offset = -2;
            local.size = 2;
            mir_note_declared_symbol(&local);
            mir_resolve_deferred_metadata();

            conversion = mir_definition(mir.insns[mir.count - 1].src1);
            if (return_types[target] == TYPE_INT) {
                ok = ok && conversion != NULL &&
                     conversion->opcode ==
                         (indirect ? MIR_LOAD_INDIRECT : MIR_LOAD) &&
                     mir.count == count && mir.next_value == values;
                continue;
            }
            source = conversion != NULL
                ? mir_definition(conversion->src1) : NULL;
            ok = ok && conversion != NULL &&
                 conversion->opcode == MIR_UNARY &&
                 conversion->immediate == 0 &&
                 conversion->type == return_types[target] &&
                 source != NULL && source->type == TYPE_INT;
        }
    }
    if (!ok) {
        fprintf(stderr, "FAIL deferred load return conversions\n");
        ++failures;
    }
}

static void verify_deferred_argument_expression_abi(void)
{
    struct Sym *callback = add_global(
        "verify_expression_callback", type_add_ptr(TYPE_INT), SC_GLOBAL);
    int case_index;
    int ok = 1;

    callback->is_funcptr = 1;
    callback->funcptr_return_type = TYPE_INT;
    callback->has_proto = 1;
    callback->proto_nargs = 1;
    for (case_index = 0; case_index < 2; ++case_index) {
        struct AstNode nodes[6];
        struct AstNode *arguments[1];
        struct Sym local;
        const struct MirInsn *source;
        int argument = -1;
        int instruction;
        int target_type = TYPE_INT | (case_index ? TYPE_UNSIGNED : 0);
        int source_type = TYPE_LONG | (case_index ? TYPE_UNSIGNED : 0);
        int case_ok;

        setup(2, 1, 1);
        mir.count = 1;
        mir.next_value = 0;
        mir.return_type = TYPE_INT;
        memset(nodes, 0, sizeof(nodes));
        memset(&local, 0, sizeof(local));
        callback->proto_types[0] = target_type;
        nodes[0].kind = AST_IDENT;
        nodes[0].sval = "verify_expression_value";
        nodes[1].kind = AST_INT_LIT;
        nodes[1].type = target_type;
        nodes[1].ival = 1;
        nodes[2].kind = AST_BINARY;
        nodes[2].op = case_index ? '+' : '^';
        nodes[2].type = target_type;
        nodes[2].operand_type = target_type;
        nodes[2].deferred_types = 1;
        nodes[2].a = &nodes[0];
        nodes[2].b = &nodes[1];
        nodes[3].kind = AST_IDENT;
        nodes[3].type = callback->type;
        nodes[3].sval = callback->name;
        nodes[3].sym = callback;
        nodes[4].kind = AST_CALL;
        nodes[4].type = TYPE_INT;
        nodes[4].a = &nodes[3];
        arguments[0] = &nodes[2];
        nodes[4].list = arguments;
        nodes[4].list_len = 1;
        nodes[4].list_cap = 1;
        mir_capture_discarded_expr(&nodes[4]);
        nodes[5].kind = AST_RETURN;
        nodes[5].a = &nodes[1];
        mir_capture_stmt(&nodes[5]);

        strcpy(local.name, nodes[0].sval);
        local.type = source_type;
        local.storage = SC_LOCAL;
        local.offset = -4;
        local.size = 4;
        mir_note_declared_symbol(&local);
        mir_resolve_deferred_metadata();
        for (instruction = 0; instruction < mir.count; ++instruction)
            if (mir.insns[instruction].opcode == MIR_ARG)
                argument = instruction;
        source = argument >= 0
            ? mir_definition(mir.insns[argument].src1) : NULL;
        case_ok = argument >= 0 &&
            mir.insns[argument].type == target_type &&
            source != NULL && source->opcode == MIR_BINARY &&
            source->type == source_type;
        if (case_ok) {
            case_ok = mir_materialize_folded_argument_conversions();
            for (instruction = 0; instruction < mir.count; ++instruction)
                if (mir.insns[instruction].opcode == MIR_ARG)
                    argument = instruction;
            source = mir_definition(mir.insns[argument].src1);
            case_ok = case_ok && source != NULL &&
                source->opcode == MIR_UNARY && source->immediate == 0 &&
                source->type == target_type;
        }
        ok = ok && case_ok;
    }
    if (!ok) {
        fprintf(stderr, "FAIL deferred argument expression ABI\n");
        ++failures;
    }
}

static void verify_deferred_metadata_call_ordering(void)
{
    struct MirInsn argument;
    int ok = 1;

    setup_deferred_function_pointer_call(0);
    argument = mir.insns[3];
    mir.insns[3].opcode = MIR_NOP;
    mir.insns[7] = argument;
    expect_verification("late deferred function-pointer argument", 0);
    mir_resolve_deferred_metadata();
    ok = ok && mir.count == 9 && mir.next_value == 2;
    ok = ok && mir.insns[5].opcode == MIR_CALL;
    ok = ok && !strcmp(mir.insns[5].name, "verify_deferred_callback");
    ok = ok && mir.insns[7].opcode == MIR_ARG;
    ok = ok && mir.debug_events[0].point == 5;

    setup_deferred_function_pointer_call(0);
    mir.insns[3].secondary_offset = mir.next_call_id;
    mir.insns[5].secondary_offset = mir.next_call_id;
    expect_verification("invalid deferred function-pointer call ID", 0);
    mir_resolve_deferred_metadata();
    ok = ok && mir.count == 9 && mir.next_value == 2;
    ok = ok && mir.insns[5].opcode == MIR_CALL;
    ok = ok && !strcmp(mir.insns[5].name, "verify_deferred_callback");
    ok = ok && mir.debug_events[0].point == 5;

    setup_deferred_function_pointer_call(0);
    mir.insns[5].src1 = 0;
    mir_resolve_deferred_metadata();
    ok = ok && mir.count == 9 && mir.next_value == 2;
    ok = ok && mir.insns[5].opcode == MIR_CALL;
    ok = ok && !strcmp(mir.insns[5].name, "verify_deferred_callback");
    ok = ok && mir.insns[5].src1 == 0;
    ok = ok && mir.debug_events[0].point == 5;
    if (!ok) {
        fprintf(stderr, "FAIL malformed deferred metadata call ordering\n");
        ++failures;
    }
}

static void verify_five_call_arguments(void)
{
    int arguments[5];
    int argument;
    int ok = 1;

    setup(9, 1, 1);
    mir.next_call_id = 1;
    for (argument = 0; argument < 5; ++argument) {
        struct MirInsn *insn = &mir.insns[argument + 2];
        insn->opcode = MIR_ARG;
        insn->src1 = 0;
        insn->immediate = argument;
    }
    mir.insns[7].opcode = MIR_CALL;
    ok = ok && mir_machine_five_call_arguments(&mir.insns[7], arguments);
    for (argument = 0; argument < 5; ++argument)
        ok = ok && arguments[argument] == 0;
    mir.insns[6].immediate = 3;
    ok = ok && !mir_machine_five_call_arguments(&mir.insns[7], arguments);
    if (!ok) {
        fprintf(stderr, "FAIL five-argument call recovery contract\n");
        ++failures;
    }
}

static void verify_spilled_feature_defaults(void)
{
    int ok = 1;

    setup(3, 1, 1);
    ok = ok && !mir_spilled_cfg_has_divmod_pair();
    ok = ok && !mir_spilled_cfg_divmod_has_dead_result();
    ok = ok && !mir_spilled_cfg_has_wide_mulmod_fusion();
    ok = ok && !mir_spilled_cfg_depends_on_dead_store_forwarding();
    ok = ok && !mir_spilled_cfg_depends_on_direct_byte_param();
    ok = ok && !mir_spilled_cfg_depends_on_constant_index_absolute();
    ok = ok && !mir_spilled_cfg_depends_on_constant_absolute();
    ok = ok && !mir_spilled_cfg_depends_on_dynamic_index_base_forwarding();
    ok = ok && !mir_spilled_cfg_depends_on_wide_constant_rematerialization();
    ok = ok && !mir_spilled_cfg_depends_on_indirect_incdec();
    ok = ok && !mir_spilled_cfg_depends_on_pointer_difference_shift();
    ok = ok && !mir_spilled_cfg_depends_on_wide_call_constant_comparison();
    ok = ok && !mir_spilled_cfg_depends_on_local_constant_byte_store();
    ok = ok &&
        !mir_spilled_cfg_depends_only_on_unsigned_wide_constant_relational();
    ok = ok && !mir_spilled_cfg_depends_on_unary_not_branch_fusion();
    ok = ok && !mir_spilled_cfg_depends_on_planned_stack_handoff();
    ok = ok && !mir_spilled_cfg_depends_on_planned_index_base_handoff();
    ok = ok && !mir_spilled_cfg_depends_on_stable_pointer_local_home();
    ok = ok && !mir_spilled_cfg_depends_on_stable_pointer_local_slot();
    ok = ok && !mir_spilled_cfg_depends_on_rhs_stack_forwarding();
    ok = ok && !mir_spilled_cfg_depends_on_binary_load_pair_forwarding();
    ok = ok && !mir_spilled_cfg_depends_on_dense_byte_switch();
    ok = ok && !mir_spilled_cfg_dense_byte_switch_case_count();
    ok = ok && mir_spilled_cfg_dense_byte_switch_width() == 1;
    ok = ok && !mir_spilled_cfg_dense_byte_switch_uses_direct_condition();
    ok = ok &&
        !mir_spilled_cfg_dense_byte_switch_uses_postincrement_index();
    ok = ok && !mir_spilled_cfg_inline_postincrement_uses();
    ok = ok && !mir_spilled_cfg_inline_indexed_stack_store_uses();
    ok = ok && !mir_spilled_cfg_inline_simple_indexed_store_uses();
    ok = ok && !mir_spilled_cfg_small_selfstore_add_uses();
    ok = ok && !mir_spilled_cfg_uses_exact_semantic_kernel();
    ok = ok &&
        !mir_spilled_cfg_depends_on_indirect_store_value_forwarding();
    ok = ok && !mir_spilled_cfg_indirect_store_value_forwarding_uses();
    ok = ok && !mir_spilled_cfg_depends_on_branch_condition_forwarding();
    ok = ok && !mir_spilled_cfg_branch_condition_forwarding_uses();
    ok = ok &&
        !mir_spilled_cfg_depends_on_indirect_store_address_forwarding();
    ok = ok && !mir_spilled_cfg_depends_on_promoted_local_slot_reuse();
    ok = ok && !mir_spilled_cfg_depends_on_wide_store_forwarding();
    ok = ok && !mir_spilled_cfg_indirect_store_address_forwarding_uses();
    ok = ok && !mir_wide_binary_rhs_forwarding_use_count();
    ok = ok && !mir_homed_cfg_depends_on_unary_not_branch();
    ok = ok && !mir_homed_cfg_was_frameless();
    if (!ok) {
        fprintf(stderr, "FAIL MIR candidate feature state leaked between attempts\n");
        ++failures;
    }
}

static int spilled_candidate_result(void)
{
    MirStream *stream;
    int result;

    mir_invalidate_use_cache();
    prepare_test_cfg_metadata();
    stream = mir_stream_open();
    if (stream == NULL) {
        fprintf(stderr, "FAIL spilled preflight stream allocation\n");
        ++failures;
        clear_liveness();
        return -1;
    }
    result = mir_try_emit_spilled_scalar_cfg(stream);
    mir_stream_close(stream);
    clear_liveness();
    return result;
}

static void expect_spilled_candidate(const char *name, int expected)
{
    int actual = spilled_candidate_result();

    if (actual != expected) {
        fprintf(stderr, "FAIL spilled preflight %s\n", name);
        ++failures;
    }
}

static void expect_spilled_candidate_transaction_rejection(
    const char *name,
    int expected_label)
{
    MirStream *stream;
    int result;

    mir_invalidate_use_cache();
    prepare_test_cfg_metadata();
    stream = mir_stream_open();
    if (stream == NULL) {
        fprintf(stderr, "FAIL spilled preflight %s stream allocation\n", name);
        ++failures;
        clear_liveness();
        return;
    }
    label_id = expected_label;
    mir_extrn_begin_attempt();
    result = mir_try_emit_spilled_scalar_cfg(stream);
    if (result != 0 ||
        mir_stream_tell(stream) != 0 ||
        mir_stream_size(stream) != 0 ||
        label_id != expected_label ||
        mir_spilled_cfg_emitted_frame_bytes() != 0) {
        fprintf(stderr, "FAIL spilled preflight %s transaction\n", name);
        ++failures;
    }
    mir_stream_close(stream);
    clear_liveness();
}

static int try_spilled_scalar_cfg_with_report(
    MirStream *stream,
    char *report,
    size_t report_size)
{
    FILE *capture;
    int saved_stderr;
    int result;
    size_t bytes;

    if (report == NULL || report_size < 2)
        fatal("invalid spilled report capture buffer");
    report[0] = '\0';
    capture = tmpfile();
    if (capture == NULL)
        fatal("cannot allocate spilled report capture");
    saved_stderr = mir_verify_dup(mir_verify_fileno(stderr));
    if (saved_stderr < 0) {
        fclose(capture);
        fatal("cannot duplicate stderr for spilled report capture");
    }
    fflush(stderr);
    if (mir_verify_dup2(mir_verify_fileno(capture),
                        mir_verify_fileno(stderr)) < 0) {
        mir_verify_close(saved_stderr);
        fclose(capture);
        fatal("cannot redirect stderr for spilled report capture");
    }
    set_test_environment("DCC_MIR_SELECT_REPORT", "1");
    mir_extrn_begin_attempt();
    result = mir_try_emit_spilled_scalar_cfg(stream);
    clear_test_environment("DCC_MIR_SELECT_REPORT");
    fflush(stderr);
    if (mir_verify_dup2(saved_stderr, mir_verify_fileno(stderr)) < 0)
        fatal("cannot restore stderr after spilled report capture");
    mir_verify_close(saved_stderr);
    if (fseek(capture, 0, SEEK_SET) != 0) {
        fclose(capture);
        fatal("cannot rewind spilled report capture");
    }
    bytes = fread(report, 1, report_size - 1, capture);
    report[bytes] = '\0';
    fclose(capture);
    return result;
}

static int spilled_report_mentions_reason(
    const char *report,
    const char *reason)
{
    char expected[128];

    snprintf(expected, sizeof(expected), "reason=%s", reason);
    return strstr(report, expected) != NULL;
}

static int try_homed_scalar_cfg_with_report(
    MirStream *stream,
    char *report,
    size_t report_size)
{
    FILE *capture;
    int saved_stderr;
    int result;
    size_t bytes;

    if (report == NULL || report_size < 2)
        fatal("invalid homed report capture buffer");
    report[0] = '\0';
    capture = tmpfile();
    if (capture == NULL)
        fatal("cannot allocate homed report capture");
    saved_stderr = mir_verify_dup(mir_verify_fileno(stderr));
    if (saved_stderr < 0) {
        fclose(capture);
        fatal("cannot duplicate stderr for homed report capture");
    }
    fflush(stderr);
    if (mir_verify_dup2(mir_verify_fileno(capture),
                        mir_verify_fileno(stderr)) < 0) {
        mir_verify_close(saved_stderr);
        fclose(capture);
        fatal("cannot redirect stderr for homed report capture");
    }
    set_test_environment("DCC_MIR_HOMED_REPORT", "1");
    mir_extrn_begin_attempt();
    result = mir_try_emit_homed_scalar_cfg(stream);
    clear_test_environment("DCC_MIR_HOMED_REPORT");
    fflush(stderr);
    if (mir_verify_dup2(saved_stderr, mir_verify_fileno(stderr)) < 0)
        fatal("cannot restore stderr after homed report capture");
    mir_verify_close(saved_stderr);
    if (fseek(capture, 0, SEEK_SET) != 0) {
        fclose(capture);
        fatal("cannot rewind homed report capture");
    }
    bytes = fread(report, 1, report_size - 1, capture);
    report[bytes] = '\0';
    fclose(capture);
    return result;
}

static int homed_report_mentions_reason(
    const char *report,
    const char *reason)
{
    char expected[128];

    snprintf(expected, sizeof(expected), "reject=%s", reason);
    return strstr(report, expected) != NULL;
}

static void verify_homed_parameter_preflight_transaction(void)
{
    MirStream *control;
    MirStream *retry;
    char control_text[2048];
    char retry_text[2048];
    size_t control_bytes;
    size_t retry_bytes;
    int first_label;
    int saved_color;
    int saved_spill;
    int saved_spill_count;
    int sid;
    int result;
    int mutation;
    int ok = 1;

    setup(5, 1, 2);
    mir.return_type = TYPE_INT;
    mir.object_count = 1;
    memset(&mir.objects[0], 0, sizeof(mir.objects[0]));
    mir.objects[0].storage = SC_PARAM;
    mir.objects[0].type = TYPE_INT;
    mir.objects[0].offset = 4;
    strcpy(mir.objects[0].name, "verify_homed_parameter");
    mir.insns[1].opcode = MIR_PARAM;
    mir.insns[1].object = 0;
    strcpy(mir.insns[1].name, mir.objects[0].name);
    mir.insns[2].opcode = MIR_JUMP;
    mir.insns[2].dst = -1;
    mir.insns[2].label = 1;
    mir.insns[3].opcode = MIR_LABEL;
    mir.insns[3].dst = -1;
    mir.insns[3].label = 1;
    if (!mir_verify_and_dump()) {
        fprintf(stderr, "FAIL homed parameter preflight verification control\n");
        ++failures;
        clear_liveness();
        return;
    }
    control = mir_stream_open();
    if (control == NULL) {
        fprintf(stderr, "FAIL homed parameter preflight stream allocation\n");
        ++failures;
        mir_stream_close(control);
        clear_liveness();
        return;
    }
    first_label = label_id;
    saved_color = mir.allocation_colors[0];
    saved_spill = mir.allocation_spills[0];
    saved_spill_count = mir.allocation_spill_count;
    mir_extrn_begin_attempt();
    result = mir_try_emit_homed_scalar_cfg(control);
    ok = ok && result == 1 && mir_stream_size(control) > 0;
    sid = add_struct_def("verify_homed_invalid_parameter", 1, 0);
    struct_defs[sid - 1].size = 6;
    mir_stream_rewind(control);
    control_bytes = mir_stream_read(
        control_text, 1, sizeof(control_text), control);
    ok = ok && control_bytes < sizeof(control_text);

    for (mutation = 0; mutation < 3; ++mutation) {
        retry = mir_stream_open();
        if (retry == NULL) {
            ok = 0;
            break;
        }
        label_id = first_label;
        mir.insns[1].object = 0;
        mir.objects[0].storage = SC_PARAM;
        mir.objects[0].type = TYPE_INT;
        if (mutation == 0)
            mir.objects[0].type = make_struct_type(sid);
        else if (mutation == 1)
            mir.insns[1].object = mir.object_count;
        else
            mir.objects[0].storage = SC_LOCAL;

        mir_extrn_begin_attempt();
        result = mir_try_emit_homed_scalar_cfg(retry);
        ok = ok && result == 0;
        ok = ok && mir_stream_tell(retry) == 0 &&
             mir_stream_size(retry) == 0;
        ok = ok && label_id == first_label;
        ok = ok && mir.allocation_colors[0] == saved_color;
        ok = ok && mir.allocation_spills[0] == saved_spill;
        ok = ok && mir.allocation_spill_count == saved_spill_count;

        mir.insns[1].object = 0;
        mir.objects[0].storage = SC_PARAM;
        mir.objects[0].type = TYPE_INT;
        mir_extrn_begin_attempt();
        result = mir_try_emit_homed_scalar_cfg(retry);
        ok = ok && result == 1;
        mir_stream_rewind(retry);
        retry_bytes = mir_stream_read(
            retry_text, 1, sizeof(retry_text), retry);
        ok = ok && retry_bytes < sizeof(retry_text);
        ok = ok && control_bytes == retry_bytes;
        ok = ok && memcmp(control_text, retry_text, control_bytes) == 0;
        mir_stream_close(retry);
    }
    if (!ok) {
        fprintf(stderr, "FAIL homed parameter preflight transaction\n");
        ++failures;
    }
    mir_stream_close(control);
    clear_liveness();
}

static void verify_homed_parameter_exact_rejections(void)
{
    struct ParameterMutation {
        const char *name;
        const char *reason;
        int storage;
        int type;
    };
    static const struct ParameterMutation mutations[] = {
        { "object storage", "parameter-object", SC_LOCAL, TYPE_INT },
        { "void object type", "parameter-type", SC_PARAM, TYPE_VOID }
    };
    struct MirInsn control_insns[5];
    struct MirObject control_object;
    MirStream *control;
    char control_text[2048];
    char retry_text[2048];
    char report[256];
    size_t control_bytes;
    size_t retry_bytes;
    int first_label;
    int saved_color;
    int saved_spill;
    int saved_spill_count;
    size_t mutation;
    int result;
    int ok = 1;

    setup(5, 1, 2);
    mir.return_type = TYPE_INT;
    mir.object_count = 1;
    memset(&mir.objects[0], 0, sizeof(mir.objects[0]));
    mir.objects[0].storage = SC_PARAM;
    mir.objects[0].type = TYPE_INT;
    mir.objects[0].offset = 4;
    strcpy(mir.objects[0].name, "verify_homed_parameter_exact");
    mir.insns[1].opcode = MIR_PARAM;
    mir.insns[1].object = 0;
    strcpy(mir.insns[1].name, mir.objects[0].name);
    mir.insns[2].opcode = MIR_JUMP;
    mir.insns[2].dst = -1;
    mir.insns[2].label = 1;
    mir.insns[3].opcode = MIR_LABEL;
    mir.insns[3].dst = -1;
    mir.insns[3].label = 1;
    if (!mir_verify_and_dump()) {
        fprintf(stderr, "FAIL homed parameter exact verification control\n");
        ++failures;
        clear_liveness();
        return;
    }
    control = mir_stream_open();
    if (control == NULL) {
        fprintf(stderr, "FAIL homed parameter exact stream allocation\n");
        ++failures;
        clear_liveness();
        return;
    }
    first_label = label_id;
    saved_color = mir.allocation_colors[0];
    saved_spill = mir.allocation_spills[0];
    saved_spill_count = mir.allocation_spill_count;
    memcpy(control_insns, mir.insns, sizeof(control_insns));
    control_object = mir.objects[0];
    mir_extrn_begin_attempt();
    result = mir_try_emit_homed_scalar_cfg(control);
    ok = ok && result == 1 && mir_stream_size(control) > 0;
    mir_stream_rewind(control);
    control_bytes = mir_stream_read(
        control_text, 1, sizeof(control_text), control);
    ok = ok && control_bytes < sizeof(control_text);

    for (mutation = 0;
         mutation < sizeof(mutations) / sizeof(mutations[0]);
         ++mutation) {
        MirStream *retry = mir_stream_open();
        long prefix_end;
        int mutation_ok = 1;

        if (retry == NULL) {
            ok = 0;
            break;
        }
        mir_stream_puts("; preserved prefix\n", retry);
        prefix_end = mir_stream_tell(retry);
        label_id = first_label;
        memcpy(mir.insns, control_insns, sizeof(control_insns));
        mir.objects[0] = control_object;
        mir.allocation_colors[0] = saved_color;
        mir.allocation_spills[0] = saved_spill;
        mir.allocation_spill_count = saved_spill_count;
        mir.objects[0].storage = mutations[mutation].storage;
        mir.objects[0].type = mutations[mutation].type;
        mir_invalidate_use_cache();
        result = try_homed_scalar_cfg_with_report(
            retry, report, sizeof(report));
        mutation_ok = mutation_ok && result == 0;
        mutation_ok = mutation_ok &&
            mir_stream_tell(retry) == prefix_end &&
            mir_stream_size(retry) == prefix_end;
        mutation_ok = mutation_ok && label_id == first_label;
        mutation_ok =
            mutation_ok && mir.allocation_colors[0] == saved_color;
        mutation_ok =
            mutation_ok && mir.allocation_spills[0] == saved_spill;
        mutation_ok =
            mutation_ok && mir.allocation_spill_count == saved_spill_count;
        mutation_ok = mutation_ok &&
            homed_report_mentions_reason(
                report, mutations[mutation].reason);

        memcpy(mir.insns, control_insns, sizeof(control_insns));
        mir.objects[0] = control_object;
        mir.allocation_colors[0] = saved_color;
        mir.allocation_spills[0] = saved_spill;
        mir.allocation_spill_count = saved_spill_count;
        mir_invalidate_use_cache();
        mir_extrn_begin_attempt();
        result = mir_try_emit_homed_scalar_cfg(retry);
        mutation_ok = mutation_ok && result == 1;
        mutation_ok = mutation_ok &&
            mir_stream_seek(retry, prefix_end, SEEK_SET) == 0;
        retry_bytes = mir_stream_read(
            retry_text, 1, sizeof(retry_text), retry);
        mutation_ok = mutation_ok && retry_bytes < sizeof(retry_text);
        mutation_ok = mutation_ok && control_bytes == retry_bytes;
        mutation_ok = mutation_ok &&
            memcmp(control_text, retry_text, control_bytes) == 0;
        if (!mutation_ok)
            fprintf(stderr,
                    "FAIL homed parameter exact %s rejection\n",
                    mutations[mutation].name);
        ok = ok && mutation_ok;
        mir_stream_close(retry);
    }
    if (!ok) {
        fprintf(stderr, "FAIL homed parameter exact rejections\n");
        ++failures;
    }
    mir_stream_close(control);
    clear_liveness();
}

static void verify_homed_value_operand_preflight_transaction(void)
{
    struct OperandMutation {
        int opcode;
        int field;
        int invalid_value;
    };
    static const struct OperandMutation mutations[] = {
        { MIR_PARAM, 0, -1 },
        { MIR_CONST, 0, -1 },
        { MIR_FLOAT_CONST, 0, -1 },
        { MIR_STRING_ADDRESS, 0, -1 },
        { MIR_ADDRESS, 0, -1 },
        { MIR_INDEX_ADDRESS, 0, -1 },
        { MIR_INDEX_ADDRESS, 1, -1 },
        { MIR_INDEX_ADDRESS, 2, -1 },
        { MIR_MEMBER_ADDRESS, 0, -1 },
        { MIR_MEMBER_ADDRESS, 1, -1 },
        { MIR_LOAD, 0, -1 },
        { MIR_LOAD_INDIRECT, 0, -1 },
        { MIR_LOAD_INDIRECT, 1, -1 },
        { MIR_STORE, 1, -1 },
        { MIR_STORE_INDIRECT, 1, -1 },
        { MIR_STORE_INDIRECT, 2, -1 },
        { MIR_COPY_AGGREGATE, 1, -1 },
        { MIR_COPY_AGGREGATE, 2, -1 },
        { MIR_UNARY, 0, -1 },
        { MIR_UNARY, 1, -1 },
        { MIR_BINARY, 0, -1 },
        { MIR_BINARY, 1, -1 },
        { MIR_BINARY, 2, -1 },
        { MIR_ARG, 1, -1 },
        { MIR_CALL, 0, -1 },
        { MIR_BRANCH_FALSE, 1, -1 },
        { MIR_PHI, 0, -1 },
        { MIR_PHI, 1, -1 },
        { MIR_PHI, 2, -1 },
        { MIR_RETURN, 1, -1 },
        { MIR_BINARY, 0, 3 },
        { MIR_BINARY, 1, 3 },
        { MIR_BINARY, 2, 3 },
        { MIR_BINARY, 1, -2 }
    };
    MirStream *control;
    char control_text[2048];
    char retry_text[2048];
    size_t control_bytes;
    size_t retry_bytes;
    int first_label;
    size_t mutation;
    int result;
    int ok = 1;

    setup(6, 3, 1);
    mir.insns[2].opcode = MIR_CONST;
    mir.insns[2].dst = 1;
    mir.insns[2].immediate = 3;
    mir.insns[3].opcode = MIR_BINARY;
    mir.insns[3].dst = 2;
    mir.insns[3].src1 = 0;
    mir.insns[3].src2 = 1;
    mir.insns[3].immediate = '+';
    mir.insns[3].secondary_offset = TYPE_INT;
    mir.insns[4].opcode = MIR_NOP;
    mir.insns[5].src1 = 2;
    if (!mir_verify_and_dump()) {
        fprintf(stderr, "FAIL homed value operand verification control\n");
        ++failures;
        clear_liveness();
        return;
    }
    control = mir_stream_open();
    if (control == NULL) {
        fprintf(stderr, "FAIL homed value operand stream allocation\n");
        ++failures;
        clear_liveness();
        return;
    }
    first_label = label_id;
    mir_extrn_begin_attempt();
    result = mir_try_emit_homed_scalar_cfg(control);
    ok = ok && result == 1 && mir_stream_size(control) > 0;
    mir_stream_rewind(control);
    control_bytes = mir_stream_read(
        control_text, 1, sizeof(control_text), control);
    ok = ok && control_bytes < sizeof(control_text);

    for (mutation = 0;
         mutation < sizeof(mutations) / sizeof(mutations[0]);
         ++mutation) {
        MirStream *retry = mir_stream_open();
        int *operand =
            mutations[mutation].field == 0 ? &mir.insns[3].dst :
            mutations[mutation].field == 1 ? &mir.insns[3].src1 :
                                             &mir.insns[3].src2;
        int original_opcode = mir.insns[3].opcode;
        int original = *operand;

        if (retry == NULL) {
            ok = 0;
            break;
        }
        label_id = first_label;
        mir.insns[3].opcode = mutations[mutation].opcode;
        *operand = mutations[mutation].invalid_value;
        mir_extrn_begin_attempt();
        result = mir_try_emit_homed_scalar_cfg(retry);
        ok = ok && result == 0;
        ok = ok && mir_stream_tell(retry) == 0 &&
             mir_stream_size(retry) == 0;
        ok = ok && label_id == first_label;

        mir.insns[3].opcode = original_opcode;
        *operand = original;
        mir_extrn_begin_attempt();
        result = mir_try_emit_homed_scalar_cfg(retry);
        ok = ok && result == 1;
        mir_stream_rewind(retry);
        retry_bytes = mir_stream_read(
            retry_text, 1, sizeof(retry_text), retry);
        ok = ok && retry_bytes < sizeof(retry_text);
        ok = ok && control_bytes == retry_bytes;
        ok = ok && memcmp(control_text, retry_text, control_bytes) == 0;
        mir_stream_close(retry);
    }
    if (!ok) {
        fprintf(stderr, "FAIL homed value operand preflight transaction\n");
        ++failures;
    }
    mir_stream_close(control);
    clear_liveness();
}

static void verify_homed_branch_target_preflight_transaction(void)
{
    struct TargetMutation {
        int opcode;
        int label;
        int duplicate_definition;
    };
    static const struct TargetMutation mutations[] = {
        { MIR_JUMP, -1, 0 },
        { MIR_JUMP, 2, 0 },
        { MIR_JUMP, 3, 0 },
        { MIR_BRANCH_FALSE, -1, 0 },
        { MIR_BRANCH_FALSE, 2, 0 },
        { MIR_BRANCH_FALSE, 3, 0 },
        { MIR_JUMP, 1, 1 },
        { MIR_BRANCH_FALSE, 1, 1 }
    };
    MirStream *control;
    char control_text[2048];
    char retry_text[2048];
    size_t control_bytes;
    size_t retry_bytes;
    int first_label;
    int saved_color;
    int saved_spill;
    int saved_spill_count;
    size_t mutation;
    int result;
    int ok = 1;

    setup(6, 1, 3);
    mir.insns[2].opcode = MIR_JUMP;
    mir.insns[2].label = 1;
    mir.insns[3].opcode = MIR_LABEL;
    mir.insns[3].label = 1;
    if (!mir_verify_and_dump()) {
        fprintf(stderr, "FAIL homed branch target verification control\n");
        ++failures;
        clear_liveness();
        return;
    }
    control = mir_stream_open();
    if (control == NULL) {
        fprintf(stderr, "FAIL homed branch target stream allocation\n");
        ++failures;
        clear_liveness();
        return;
    }
    first_label = label_id;
    saved_color = mir.allocation_colors[0];
    saved_spill = mir.allocation_spills[0];
    saved_spill_count = mir.allocation_spill_count;
    mir_extrn_begin_attempt();
    result = mir_try_emit_homed_scalar_cfg(control);
    ok = ok && result == 1 && mir_stream_size(control) > 0;
    mir_stream_rewind(control);
    control_bytes = mir_stream_read(
        control_text, 1, sizeof(control_text), control);
    ok = ok && control_bytes < sizeof(control_text);

    for (mutation = 0;
         mutation < sizeof(mutations) / sizeof(mutations[0]);
         ++mutation) {
        MirStream *retry = mir_stream_open();
        int mutation_ok = 1;

        if (retry == NULL) {
            ok = 0;
            break;
        }
        label_id = first_label;
        mir.insns[2].opcode = mutations[mutation].opcode;
        mir.insns[2].src1 =
            mutations[mutation].opcode == MIR_BRANCH_FALSE ? 0 : -1;
        mir.insns[2].label = mutations[mutation].label;
        if (mutations[mutation].duplicate_definition) {
            mir.insns[4].opcode = MIR_LABEL;
            mir.insns[4].label = 1;
        }
        mir_extrn_begin_attempt();
        result = mir_try_emit_homed_scalar_cfg(retry);
        mutation_ok = mutation_ok && result == 0;
        mutation_ok = mutation_ok && mir_stream_tell(retry) == 0 &&
                      mir_stream_size(retry) == 0;
        mutation_ok = mutation_ok && label_id == first_label;
        mutation_ok =
            mutation_ok && mir.allocation_colors[0] == saved_color;
        mutation_ok =
            mutation_ok && mir.allocation_spills[0] == saved_spill;
        mutation_ok =
            mutation_ok && mir.allocation_spill_count == saved_spill_count;

        mir.insns[2].opcode = MIR_JUMP;
        mir.insns[2].src1 = -1;
        mir.insns[2].label = 1;
        mir.insns[4].opcode = MIR_NOP;
        mir.insns[4].label = -1;
        mir_extrn_begin_attempt();
        result = mir_try_emit_homed_scalar_cfg(retry);
        mutation_ok = mutation_ok && result == 1;
        mir_stream_rewind(retry);
        retry_bytes = mir_stream_read(
            retry_text, 1, sizeof(retry_text), retry);
        mutation_ok = mutation_ok && retry_bytes < sizeof(retry_text);
        mutation_ok = mutation_ok && control_bytes == retry_bytes;
        mutation_ok = mutation_ok &&
            memcmp(control_text, retry_text, control_bytes) == 0;
        if (!mutation_ok)
            fprintf(stderr,
                    "FAIL homed branch target opcode=%s label=%d duplicate=%d\n",
                    mir_opcode_name(mutations[mutation].opcode),
                    mutations[mutation].label,
                    mutations[mutation].duplicate_definition);
        ok = ok && mutation_ok;
        mir_stream_close(retry);
    }
    if (!ok) {
        fprintf(stderr, "FAIL homed branch target preflight transaction\n");
        ++failures;
    }
    mir_stream_close(control);
    clear_liveness();
}

static void verify_homed_noncall_preflight_transaction(void)
{
    static const char *mutations[] = {
        "duplicate definition",
        "use before definition",
        "invalid unused label",
        "invalid object",
        "invalid home color",
        "invalid spill slot",
        "invalid value type",
        "binary operand width",
        "truncated allocation table",
        "invalid type flags"
    };
    struct Sym *global;
    struct MirInsn control_insns[8];
    MirStream *control;
    char control_text[2048];
    char retry_text[2048];
    size_t control_bytes;
    size_t retry_bytes;
    int saved_colors[4];
    int saved_spills[4];
    int saved_allocation_capacity;
    int saved_spill_count;
    int first_label;
    size_t mutation;
    int result;
    int ok = 1;

    global = add_global("verify_homed_noncall_object", TYPE_INT, SC_GLOBAL);
    setup(8, 4, 1);
    mir.insns[2].opcode = MIR_CONST;
    mir.insns[2].dst = 1;
    mir.insns[2].immediate = 5;
    mir.insns[3].opcode = MIR_BINARY;
    mir.insns[3].dst = 2;
    mir.insns[3].src1 = 0;
    mir.insns[3].src2 = 1;
    mir.insns[3].immediate = '+';
    mir.insns[3].secondary_offset = TYPE_INT;
    mir.insns[4].opcode = MIR_LOAD;
    mir.insns[4].dst = 3;
    strcpy(mir.insns[4].name, global->name);
    mir.insns[7].src1 = 2;
    if (!mir_verify_and_dump()) {
        fprintf(stderr, "FAIL homed noncall preflight verification control\n");
        ++failures;
        clear_liveness();
        return;
    }
    control = mir_stream_open();
    if (control == NULL) {
        fprintf(stderr, "FAIL homed noncall preflight stream allocation\n");
        ++failures;
        clear_liveness();
        return;
    }
    first_label = label_id;
    memcpy(control_insns, mir.insns, sizeof(control_insns));
    memcpy(saved_colors, mir.allocation_colors, sizeof(saved_colors));
    memcpy(saved_spills, mir.allocation_spills, sizeof(saved_spills));
    saved_allocation_capacity = mir.allocation_capacity;
    saved_spill_count = mir.allocation_spill_count;
    mir_extrn_begin_attempt();
    result = mir_try_emit_homed_scalar_cfg(control);
    ok = ok && result == 1 && mir_stream_size(control) > 0;
    mir_stream_rewind(control);
    control_bytes = mir_stream_read(
        control_text, 1, sizeof(control_text), control);
    ok = ok && control_bytes < sizeof(control_text);

    for (mutation = 0;
         mutation < sizeof(mutations) / sizeof(mutations[0]);
         ++mutation) {
        MirStream *retry = mir_stream_open();
        long prefix_end;
        int mutation_ok = 1;

        if (retry == NULL) {
            ok = 0;
            break;
        }
        mir_stream_puts("; preserved prefix\n", retry);
        prefix_end = mir_stream_tell(retry);
        label_id = first_label;
        memcpy(mir.insns, control_insns, sizeof(control_insns));
        memcpy(mir.allocation_colors, saved_colors, sizeof(saved_colors));
        memcpy(mir.allocation_spills, saved_spills, sizeof(saved_spills));
        mir.allocation_capacity = saved_allocation_capacity;
        mir.allocation_spill_count = saved_spill_count;
        if (mutation == 0) {
            mir.insns[6].opcode = MIR_CONST;
            mir.insns[6].dst = 2;
            mir.insns[6].immediate = 99;
        } else if (mutation == 1) {
            mir.insns[2].opcode = MIR_NOP;
            mir.insns[2].dst = -1;
            mir.insns[6] = control_insns[2];
        } else if (mutation == 2) {
            mir.insns[6].opcode = MIR_LABEL;
            mir.insns[6].label = mir.next_label;
        } else if (mutation == 3) {
            mir.insns[4].object = mir.object_count;
        } else if (mutation == 4) {
            mir.allocation_colors[0] = MIR_COLOR_COUNT;
        } else if (mutation == 5) {
            mir.allocation_colors[0] = -1;
            mir.allocation_spills[0] = 1;
            mir.allocation_spill_count = 1;
        } else if (mutation == 6) {
            mir.insns[1].type = 7;
        } else if (mutation == 7) {
            mir.insns[3].immediate = TOK_EQ;
            mir.insns[3].secondary_offset = TYPE_LONG;
        } else if (mutation == 8) {
            mir.allocation_capacity = mir.next_value - 1;
        } else {
            mir.insns[1].type = TYPE_INT | 0x4000;
        }

        mir_invalidate_use_cache();
        mir_extrn_begin_attempt();
        result = mir_try_emit_homed_scalar_cfg(retry);
        mutation_ok = mutation_ok && result == 0;
        mutation_ok = mutation_ok &&
            mir_stream_tell(retry) == prefix_end &&
            mir_stream_size(retry) == prefix_end;
        mutation_ok = mutation_ok && label_id == first_label;

        memcpy(mir.insns, control_insns, sizeof(control_insns));
        memcpy(mir.allocation_colors, saved_colors, sizeof(saved_colors));
        memcpy(mir.allocation_spills, saved_spills, sizeof(saved_spills));
        mir.allocation_capacity = saved_allocation_capacity;
        mir.allocation_spill_count = saved_spill_count;
        mir_invalidate_use_cache();
        mir_extrn_begin_attempt();
        result = mir_try_emit_homed_scalar_cfg(retry);
        mutation_ok = mutation_ok && result == 1;
        mutation_ok = mutation_ok &&
            mir_stream_seek(retry, prefix_end, SEEK_SET) == 0;
        retry_bytes = mir_stream_read(
            retry_text, 1, sizeof(retry_text), retry);
        mutation_ok = mutation_ok && retry_bytes < sizeof(retry_text);
        mutation_ok = mutation_ok && retry_bytes == control_bytes;
        mutation_ok = mutation_ok &&
            memcmp(retry_text, control_text, control_bytes) == 0;
        if (!mutation_ok)
            fprintf(stderr, "FAIL homed noncall %s transaction\n",
                    mutations[mutation]);
        ok = ok && mutation_ok;
        mir_stream_close(retry);
    }
    if (!ok) {
        fprintf(stderr, "FAIL homed noncall preflight transaction\n");
        ++failures;
    }
    mir_stream_close(control);
    clear_liveness();
}

static void verify_homed_dimension_preflight_transaction(void)
{
    static const char *dimensions[] = {
        "next label",
        "next value"
    };
    int invalid_dimensions[2];
    MirStream *control;
    char control_text[2048];
    char retry_text[2048];
    size_t control_bytes;
    size_t retry_bytes;
    int saved_color;
    int saved_spill;
    int saved_spill_count;
    int saved_next_label;
    int saved_next_value;
    int first_label;
    int dimension;
    int mutation;
    int result;
    int ok = 1;

    setup(3, 1, 1);
    if (!mir_verify_and_dump()) {
        fprintf(stderr, "FAIL homed dimension verification control\n");
        ++failures;
        clear_liveness();
        return;
    }
    control = mir_stream_open();
    if (control == NULL) {
        fprintf(stderr, "FAIL homed dimension stream allocation\n");
        ++failures;
        clear_liveness();
        return;
    }
    first_label = label_id;
    saved_color = mir.allocation_colors[0];
    saved_spill = mir.allocation_spills[0];
    saved_spill_count = mir.allocation_spill_count;
    saved_next_label = mir.next_label;
    saved_next_value = mir.next_value;
    invalid_dimensions[0] = mir.capacity + 1;
    invalid_dimensions[1] = INT_MAX;
    mir_extrn_begin_attempt();
    result = mir_try_emit_homed_scalar_cfg(control);
    ok = ok && result == 1 && mir_stream_size(control) > 0;
    mir_stream_rewind(control);
    control_bytes = mir_stream_read(
        control_text, 1, sizeof(control_text), control);
    ok = ok && control_bytes < sizeof(control_text);

    for (dimension = 0; dimension < 2; ++dimension) {
        for (mutation = 0; mutation < 2; ++mutation) {
            MirStream *retry = mir_stream_open();
            long prefix_end;
            int mutation_ok = 1;

            if (retry == NULL) {
                ok = 0;
                break;
            }
            mir_stream_puts("; preserved prefix\n", retry);
            prefix_end = mir_stream_tell(retry);
            label_id = first_label;
            if (dimension == 0)
                mir.next_label = invalid_dimensions[mutation];
            else
                mir.next_value = invalid_dimensions[mutation];
            mir_extrn_begin_attempt();
            result = mir_try_emit_homed_scalar_cfg(retry);
            mutation_ok = mutation_ok && result == 0;
            mutation_ok = mutation_ok &&
                mir_stream_tell(retry) == prefix_end &&
                mir_stream_size(retry) == prefix_end;
            mutation_ok = mutation_ok && label_id == first_label;
            mutation_ok = mutation_ok &&
                (dimension == 0
                    ? mir.next_label == invalid_dimensions[mutation] &&
                      mir.next_value == saved_next_value
                    : mir.next_label == saved_next_label &&
                      mir.next_value == invalid_dimensions[mutation]);
            mutation_ok = mutation_ok &&
                mir.allocation_colors[0] == saved_color &&
                mir.allocation_spills[0] == saved_spill &&
                mir.allocation_spill_count == saved_spill_count;

            mir.next_label = saved_next_label;
            mir.next_value = saved_next_value;
            mir_extrn_begin_attempt();
            result = mir_try_emit_homed_scalar_cfg(retry);
            mutation_ok = mutation_ok && result == 1;
            mutation_ok = mutation_ok &&
                mir.next_label == saved_next_label &&
                mir.next_value == saved_next_value;
            mutation_ok = mutation_ok &&
                mir_stream_seek(retry, prefix_end, SEEK_SET) == 0;
            retry_bytes = mir_stream_read(
                retry_text, 1, sizeof(retry_text), retry);
            mutation_ok = mutation_ok &&
                retry_bytes < sizeof(retry_text) &&
                retry_bytes == control_bytes;
            mutation_ok = mutation_ok &&
                memcmp(retry_text, control_text, control_bytes) == 0;
            if (!mutation_ok)
                fprintf(stderr,
                        "FAIL homed dimension %s %s transaction\n",
                        dimensions[dimension],
                        mutation == 0 ? "capacity+1" : "INT_MAX");
            ok = ok && mutation_ok;
            mir_stream_close(retry);
        }
    }
    if (!ok) {
        fprintf(stderr, "FAIL homed dimension preflight transaction\n");
        ++failures;
    }
    mir_stream_close(control);
    clear_liveness();
}

static void verify_homed_noncall_dominance_transaction(void)
{
    struct MirInsn control_insns[11];
    MirStream *control;
    MirStream *retry;
    char control_text[2048];
    char retry_text[2048];
    size_t control_bytes;
    size_t retry_bytes;
    int first_label;
    long prefix_end;
    int result;
    int ok = 1;

    setup(11, 3, 3);
    mir.insns[2].opcode = MIR_CONST;
    mir.insns[2].dst = 1;
    mir.insns[2].immediate = 9;
    mir.insns[3].opcode = MIR_BRANCH_FALSE;
    mir.insns[3].src1 = 0;
    mir.insns[3].label = 1;
    mir.insns[5].opcode = MIR_JUMP;
    mir.insns[5].label = 2;
    mir.insns[6].opcode = MIR_LABEL;
    mir.insns[6].label = 1;
    mir.insns[8].opcode = MIR_LABEL;
    mir.insns[8].label = 2;
    mir.insns[9].opcode = MIR_BINARY;
    mir.insns[9].dst = 2;
    mir.insns[9].src1 = 0;
    mir.insns[9].src2 = 1;
    mir.insns[9].immediate = '+';
    mir.insns[9].secondary_offset = TYPE_INT;
    mir.insns[10].src1 = 2;
    if (!mir_verify_and_dump()) {
        fprintf(stderr, "FAIL homed dominance verification control\n");
        ++failures;
        clear_liveness();
        return;
    }
    control = mir_stream_open();
    retry = mir_stream_open();
    if (control == NULL || retry == NULL) {
        fprintf(stderr, "FAIL homed dominance stream allocation\n");
        ++failures;
        mir_stream_close(retry);
        mir_stream_close(control);
        clear_liveness();
        return;
    }
    first_label = label_id;
    memcpy(control_insns, mir.insns, sizeof(control_insns));
    mir_extrn_begin_attempt();
    result = mir_try_emit_homed_scalar_cfg(control);
    ok = ok && result == 1 && mir_stream_size(control) > 0;
    mir_stream_rewind(control);
    control_bytes = mir_stream_read(
        control_text, 1, sizeof(control_text), control);
    ok = ok && control_bytes < sizeof(control_text);

    mir_stream_puts("; preserved prefix\n", retry);
    prefix_end = mir_stream_tell(retry);
    label_id = first_label;
    mir.insns[2].opcode = MIR_NOP;
    mir.insns[2].dst = -1;
    mir.insns[4] = control_insns[2];
    mir_invalidate_use_cache();
    mir_extrn_begin_attempt();
    result = mir_try_emit_homed_scalar_cfg(retry);
    ok = ok && result == 0;
    ok = ok && mir_stream_tell(retry) == prefix_end &&
         mir_stream_size(retry) == prefix_end;
    ok = ok && label_id == first_label;

    memcpy(mir.insns, control_insns, sizeof(control_insns));
    mir_invalidate_use_cache();
    mir_extrn_begin_attempt();
    result = mir_try_emit_homed_scalar_cfg(retry);
    ok = ok && result == 1;
    ok = ok && mir_stream_seek(retry, prefix_end, SEEK_SET) == 0;
    retry_bytes = mir_stream_read(
        retry_text, 1, sizeof(retry_text), retry);
    ok = ok && retry_bytes < sizeof(retry_text);
    ok = ok && retry_bytes == control_bytes;
    ok = ok && memcmp(retry_text, control_text, control_bytes) == 0;
    if (!ok) {
        fprintf(stderr, "FAIL homed noncall dominance transaction\n");
        ++failures;
    }
    mir_stream_close(retry);
    mir_stream_close(control);
    clear_liveness();
}

static void verify_homed_memory_preflight_transaction(void)
{
    static const char *rejections[] = {
        "bitfield extent",
        "bitfield mask",
        "wide address source",
        "wide narrow-store source"
    };
    static const char *compatible[] = {
        "integer address representation",
        "byte value representation",
        "implicit integer representation"
    };
    struct MirInsn control_insns[5];
    MirStream *control;
    char control_text[2048];
    char retry_text[2048];
    size_t control_bytes;
    size_t retry_bytes;
    int saved_colors[2];
    int saved_spills[2];
    int saved_spill_count;
    int first_label;
    size_t mutation;
    int result;
    int ok = 1;

    setup(5, 2, 1);
    mir.insns[1].type = TYPE_VOID | TYPE_PTR;
    mir.insns[1].immediate = 4096;
    mir.insns[2].opcode = MIR_CONST;
    mir.insns[2].dst = 1;
    mir.insns[2].immediate = 3;
    mir.insns[3].opcode = MIR_STORE_INDIRECT;
    mir.insns[3].src1 = 0;
    mir.insns[3].src2 = 1;
    mir.insns[3].memory_size = 2;
    mir.insns[3].bit_width = 3;
    mir.insns[3].bit_shift = 4;
    mir.insns[3].bit_mask = 0x70;
    mir.insns[4].src1 = 1;
    if (!mir_verify_and_dump()) {
        fprintf(stderr, "FAIL homed memory preflight verification control\n");
        ++failures;
        clear_liveness();
        return;
    }
    control = mir_stream_open();
    if (control == NULL) {
        fprintf(stderr, "FAIL homed memory preflight stream allocation\n");
        ++failures;
        clear_liveness();
        return;
    }
    first_label = label_id;
    memcpy(control_insns, mir.insns, sizeof(control_insns));
    memcpy(saved_colors, mir.allocation_colors, sizeof(saved_colors));
    memcpy(saved_spills, mir.allocation_spills, sizeof(saved_spills));
    saved_spill_count = mir.allocation_spill_count;
    mir_extrn_begin_attempt();
    result = mir_try_emit_homed_scalar_cfg(control);
    ok = ok && result == 1 && mir_stream_size(control) > 0;
    mir_stream_rewind(control);
    control_bytes = mir_stream_read(
        control_text, 1, sizeof(control_text), control);
    ok = ok && control_bytes < sizeof(control_text);

    for (mutation = 0;
         mutation < sizeof(rejections) / sizeof(rejections[0]);
         ++mutation) {
        MirStream *retry = mir_stream_open();
        long prefix_end;
        int mutation_ok = 1;

        if (retry == NULL) {
            ok = 0;
            break;
        }
        mir_stream_puts("; preserved prefix\n", retry);
        prefix_end = mir_stream_tell(retry);
        label_id = first_label;
        memcpy(mir.insns, control_insns, sizeof(control_insns));
        memcpy(mir.allocation_colors, saved_colors, sizeof(saved_colors));
        memcpy(mir.allocation_spills, saved_spills, sizeof(saved_spills));
        mir.allocation_spill_count = saved_spill_count;
        if (mutation == 0) {
            mir.insns[3].bit_shift = 15;
            mir.insns[3].bit_mask = 0x8000;
        } else if (mutation == 1) {
            mir.insns[3].bit_mask = 0x60;
        } else if (mutation == 2) {
            mir.insns[1].type = TYPE_LONG;
        } else {
            mir.insns[2].type = TYPE_LONG;
        }
        mir_invalidate_use_cache();
        mir_extrn_begin_attempt();
        result = mir_try_emit_homed_scalar_cfg(retry);
        mutation_ok = mutation_ok && result == 0;
        mutation_ok = mutation_ok &&
            mir_stream_tell(retry) == prefix_end &&
            mir_stream_size(retry) == prefix_end;
        mutation_ok = mutation_ok && label_id == first_label;

        memcpy(mir.insns, control_insns, sizeof(control_insns));
        memcpy(mir.allocation_colors, saved_colors, sizeof(saved_colors));
        memcpy(mir.allocation_spills, saved_spills, sizeof(saved_spills));
        mir.allocation_spill_count = saved_spill_count;
        mir_invalidate_use_cache();
        mir_extrn_begin_attempt();
        result = mir_try_emit_homed_scalar_cfg(retry);
        mutation_ok = mutation_ok && result == 1;
        mutation_ok = mutation_ok &&
            mir_stream_seek(retry, prefix_end, SEEK_SET) == 0;
        retry_bytes = mir_stream_read(
            retry_text, 1, sizeof(retry_text), retry);
        mutation_ok = mutation_ok && retry_bytes < sizeof(retry_text);
        mutation_ok = mutation_ok && retry_bytes == control_bytes;
        mutation_ok = mutation_ok &&
            memcmp(retry_text, control_text, control_bytes) == 0;
        if (!mutation_ok)
            fprintf(stderr, "FAIL homed memory %s transaction\n",
                    rejections[mutation]);
        ok = ok && mutation_ok;
        mir_stream_close(retry);
    }

    for (mutation = 0;
         mutation < sizeof(compatible) / sizeof(compatible[0]);
         ++mutation) {
        MirStream *retry = mir_stream_open();
        int mutation_ok = 1;

        if (retry == NULL) {
            ok = 0;
            break;
        }
        label_id = first_label;
        memcpy(mir.insns, control_insns, sizeof(control_insns));
        memcpy(mir.allocation_colors, saved_colors, sizeof(saved_colors));
        memcpy(mir.allocation_spills, saved_spills, sizeof(saved_spills));
        mir.allocation_spill_count = saved_spill_count;
        if (mutation == 0)
            mir.insns[1].type = TYPE_INT | TYPE_UNSIGNED;
        else if (mutation == 1)
            mir.insns[2].type = TYPE_CHAR | TYPE_UNSIGNED;
        else
            mir.insns[2].type = 0;
        mir_invalidate_use_cache();
        mir_extrn_begin_attempt();
        result = mir_try_emit_homed_scalar_cfg(retry);
        mutation_ok = mutation_ok && result == 1;
        mir_stream_rewind(retry);
        retry_bytes = mir_stream_read(
            retry_text, 1, sizeof(retry_text), retry);
        mutation_ok = mutation_ok && retry_bytes < sizeof(retry_text);
        mutation_ok = mutation_ok && retry_bytes == control_bytes;
        mutation_ok = mutation_ok &&
            memcmp(retry_text, control_text, control_bytes) == 0;
        if (!mutation_ok)
            fprintf(stderr, "FAIL homed compatible %s control\n",
                    compatible[mutation]);
        ok = ok && mutation_ok;
        mir_stream_close(retry);
    }
    if (!ok) {
        fprintf(stderr, "FAIL homed memory preflight transaction\n");
        ++failures;
    }
    mir_stream_close(control);
    clear_liveness();
}

static void verify_homed_indirect_load_exact_rejection(void)
{
    MirStream *control;
    MirStream *retry;
    char control_text[2048];
    char retry_text[2048];
    char report[256];
    size_t control_bytes;
    size_t retry_bytes;
    int first_label;
    int result;
    int ok = 1;

    setup(4, 2, 1);
    mir.insns[1].type = TYPE_VOID | TYPE_PTR;
    mir.insns[1].immediate = 4096;
    mir.insns[2].opcode = MIR_LOAD_INDIRECT;
    mir.insns[2].dst = 1;
    mir.insns[2].src1 = 0;
    mir.insns[2].type = TYPE_INT;
    mir.insns[2].memory_size = 2;
    mir.insns[3].src1 = 1;
    if (!mir_verify_and_dump()) {
        fprintf(stderr, "FAIL homed indirect load exact verification control\n");
        ++failures;
        clear_liveness();
        return;
    }
    control = mir_stream_open();
    retry = mir_stream_open();
    if (control == NULL || retry == NULL) {
        fprintf(stderr, "FAIL homed indirect load exact stream allocation\n");
        ++failures;
        mir_stream_close(retry);
        mir_stream_close(control);
        clear_liveness();
        return;
    }
    first_label = label_id;
    mir_extrn_begin_attempt();
    result = mir_try_emit_homed_scalar_cfg(control);
    ok = ok && result == 1 && mir_stream_size(control) > 0;
    mir_stream_rewind(control);
    control_bytes = mir_stream_read(
        control_text, 1, sizeof(control_text), control);
    ok = ok && control_bytes < sizeof(control_text);

    mir_stream_puts("; preserved prefix\n", retry);
    mir.insns[2].memory_size = 3;
    mir_invalidate_use_cache();
    label_id = first_label;
    result = try_homed_scalar_cfg_with_report(retry, report, sizeof(report));
    ok = ok && result == 0;
    ok = ok && mir_stream_tell(retry) == (long)strlen("; preserved prefix\n");
    ok = ok && mir_stream_size(retry) == (long)strlen("; preserved prefix\n");
    ok = ok && label_id == first_label;
    ok = ok && homed_report_mentions_reason(report, "indirect-load-type");

    mir.insns[2].memory_size = 2;
    mir_invalidate_use_cache();
    mir_extrn_begin_attempt();
    result = mir_try_emit_homed_scalar_cfg(retry);
    ok = ok && result == 1;
    ok = ok && mir_stream_seek(
        retry, (long)strlen("; preserved prefix\n"), SEEK_SET) == 0;
    retry_bytes = mir_stream_read(
        retry_text, 1, sizeof(retry_text), retry);
    ok = ok && retry_bytes < sizeof(retry_text);
    ok = ok && control_bytes == retry_bytes;
    ok = ok && memcmp(control_text, retry_text, control_bytes) == 0;
    if (!ok) {
        fprintf(stderr, "FAIL homed indirect load exact rejection\n");
        ++failures;
    }
    mir_stream_close(retry);
    mir_stream_close(control);
    clear_liveness();
}

static void verify_homed_aggregate_copy_exact_rejection(void)
{
    MirStream *control;
    MirStream *retry;
    char control_text[2048];
    char retry_text[2048];
    char report[256];
    size_t control_bytes;
    size_t retry_bytes;
    int first_label;
    int result;
    int ok = 1;

    setup(5, 2, 1);
    mir.return_type = TYPE_VOID | TYPE_PTR;
    mir.insns[1].type = TYPE_VOID | TYPE_PTR;
    mir.insns[1].immediate = 4096;
    mir.insns[2].opcode = MIR_CONST;
    mir.insns[2].dst = 1;
    mir.insns[2].type = TYPE_VOID | TYPE_PTR;
    mir.insns[2].immediate = 8192;
    mir.insns[3].opcode = MIR_COPY_AGGREGATE;
    mir.insns[3].src1 = 0;
    mir.insns[3].src2 = 1;
    mir.insns[3].memory_size = 4;
    mir.insns[4].src1 = 0;
    if (!mir_verify_and_dump()) {
        fprintf(stderr, "FAIL homed aggregate copy exact verification control\n");
        ++failures;
        clear_liveness();
        return;
    }
    control = mir_stream_open();
    retry = mir_stream_open();
    if (control == NULL || retry == NULL) {
        fprintf(stderr, "FAIL homed aggregate copy exact stream allocation\n");
        ++failures;
        mir_stream_close(retry);
        mir_stream_close(control);
        clear_liveness();
        return;
    }
    first_label = label_id;
    mir_extrn_begin_attempt();
    result = mir_try_emit_homed_scalar_cfg(control);
    ok = ok && result == 1 && mir_stream_size(control) > 0;
    mir_stream_rewind(control);
    control_bytes = mir_stream_read(
        control_text, 1, sizeof(control_text), control);
    ok = ok && control_bytes < sizeof(control_text);

    mir_stream_puts("; preserved prefix\n", retry);
    mir.insns[3].memory_size = 0;
    mir_invalidate_use_cache();
    label_id = first_label;
    result = try_homed_scalar_cfg_with_report(retry, report, sizeof(report));
    ok = ok && result == 0;
    ok = ok && mir_stream_tell(retry) == (long)strlen("; preserved prefix\n");
    ok = ok && mir_stream_size(retry) == (long)strlen("; preserved prefix\n");
    ok = ok && label_id == first_label;
    ok = ok && homed_report_mentions_reason(report, "aggregate-copy-size");

    mir.insns[3].memory_size = 4;
    mir_invalidate_use_cache();
    mir_extrn_begin_attempt();
    result = mir_try_emit_homed_scalar_cfg(retry);
    ok = ok && result == 1;
    ok = ok && mir_stream_seek(
        retry, (long)strlen("; preserved prefix\n"), SEEK_SET) == 0;
    retry_bytes = mir_stream_read(
        retry_text, 1, sizeof(retry_text), retry);
    ok = ok && retry_bytes < sizeof(retry_text);
    ok = ok && control_bytes == retry_bytes;
    ok = ok && memcmp(control_text, retry_text, control_bytes) == 0;
    if (!ok) {
        fprintf(stderr, "FAIL homed aggregate copy exact rejection\n");
        ++failures;
    }
    mir_stream_close(retry);
    mir_stream_close(control);
    clear_liveness();
}

static void verify_homed_phi_preflight_transaction(void)
{
    static const char *mutations[] = {
        "unknown predecessor",
        "non-dominating source"
    };
    struct MirInsn control_insns[11];
    MirStream *control;
    char control_text[2048];
    char retry_text[2048];
    size_t control_bytes;
    size_t retry_bytes;
    int first_label;
    size_t mutation;
    int result;
    int ok = 1;

    setup(11, 4, 4);
    mir.insns[2].opcode = MIR_BRANCH_FALSE;
    mir.insns[2].src1 = 0;
    mir.insns[2].label = 2;
    mir.insns[3].opcode = MIR_LABEL;
    mir.insns[3].label = 1;
    mir.insns[4].opcode = MIR_CONST;
    mir.insns[4].dst = 1;
    mir.insns[4].immediate = 10;
    mir.insns[5].opcode = MIR_JUMP;
    mir.insns[5].label = 3;
    mir.insns[6].opcode = MIR_LABEL;
    mir.insns[6].label = 2;
    mir.insns[7].opcode = MIR_CONST;
    mir.insns[7].dst = 2;
    mir.insns[7].immediate = 20;
    mir.insns[8].opcode = MIR_LABEL;
    mir.insns[8].label = 3;
    mir.insns[9].opcode = MIR_PHI;
    mir.insns[9].dst = 3;
    mir.insns[9].src1 = 1;
    mir.insns[9].phi_pred1 = 1;
    mir.insns[9].src2 = 2;
    mir.insns[9].phi_pred2 = 2;
    mir.insns[10].src1 = 3;
    if (!mir_verify_and_dump()) {
        fprintf(stderr, "FAIL homed PHI preflight verification control\n");
        ++failures;
        clear_liveness();
        return;
    }
    control = mir_stream_open();
    if (control == NULL) {
        fprintf(stderr, "FAIL homed PHI preflight stream allocation\n");
        ++failures;
        clear_liveness();
        return;
    }
    first_label = label_id;
    memcpy(control_insns, mir.insns, sizeof(control_insns));
    mir_extrn_begin_attempt();
    result = mir_try_emit_homed_scalar_cfg(control);
    ok = ok && result == 1 && mir_stream_size(control) > 0;
    mir_stream_rewind(control);
    control_bytes = mir_stream_read(
        control_text, 1, sizeof(control_text), control);
    ok = ok && control_bytes < sizeof(control_text);

    for (mutation = 0;
         mutation < sizeof(mutations) / sizeof(mutations[0]);
         ++mutation) {
        MirStream *retry = mir_stream_open();
        long prefix_end;
        int mutation_ok = 1;

        if (retry == NULL) {
            ok = 0;
            break;
        }
        mir_stream_puts("; preserved prefix\n", retry);
        prefix_end = mir_stream_tell(retry);
        label_id = first_label;
        memcpy(mir.insns, control_insns, sizeof(control_insns));
        if (mutation == 0)
            mir.insns[9].phi_pred1 = 0;
        else
            mir.insns[9].src1 = 2;
        mir_invalidate_use_cache();
        mir_extrn_begin_attempt();
        result = mir_try_emit_homed_scalar_cfg(retry);
        mutation_ok = mutation_ok && result == 0;
        mutation_ok = mutation_ok &&
            mir_stream_tell(retry) == prefix_end &&
            mir_stream_size(retry) == prefix_end;
        mutation_ok = mutation_ok && label_id == first_label;

        memcpy(mir.insns, control_insns, sizeof(control_insns));
        mir_invalidate_use_cache();
        mir_extrn_begin_attempt();
        result = mir_try_emit_homed_scalar_cfg(retry);
        mutation_ok = mutation_ok && result == 1;
        mutation_ok = mutation_ok &&
            mir_stream_seek(retry, prefix_end, SEEK_SET) == 0;
        retry_bytes = mir_stream_read(
            retry_text, 1, sizeof(retry_text), retry);
        mutation_ok = mutation_ok && retry_bytes < sizeof(retry_text);
        mutation_ok = mutation_ok && retry_bytes == control_bytes;
        mutation_ok = mutation_ok &&
            memcmp(retry_text, control_text, control_bytes) == 0;
        if (!mutation_ok)
            fprintf(stderr, "FAIL homed PHI %s transaction\n",
                    mutations[mutation]);
        ok = ok && mutation_ok;
        mir_stream_close(retry);
    }
    if (!ok) {
        fprintf(stderr, "FAIL homed PHI preflight transaction\n");
        ++failures;
    }
    mir_stream_close(control);
    clear_liveness();
}

static void verify_homed_call_preflight_transaction(void)
{
    static const char *mutations[] = {
        "call return type",
        "callee storage",
        "argument ABI type",
        "argument value type",
        "argument position",
        "call ID",
        "missing argument",
        "duplicate argument",
        "late argument",
        "orphan argument",
        "direct call source",
        "direct call second source",
        "undefined argument value",
        "later argument definition",
        "reversed arguments",
        "missing call result",
        "call result collision",
        "later call result redefinition"
    };
    struct Sym *callee;
    struct MirInsn control_insns[9];
    MirStream *control;
    char control_text[2048];
    char retry_text[2048];
    size_t control_bytes;
    size_t retry_bytes;
    int first_label;
    int saved_colors[4];
    int saved_spills[4];
    int saved_spill_count;
    size_t mutation;
    int result;
    int ok = 1;

    callee = add_global("verify_homed_call_target", TYPE_INT, SC_FUNC);
    callee->has_proto = 1;
    callee->proto_nargs = 2;
    callee->proto_types[0] = TYPE_INT | TYPE_UNSIGNED;
    callee->proto_types[1] = TYPE_VOID | TYPE_PTR;
    setup(9, 4, 1);
    mir.next_call_id = 1;
    mir.insns[1].type = TYPE_INT;
    mir.insns[2].opcode = MIR_CONST;
    mir.insns[2].dst = 1;
    mir.insns[2].type = TYPE_CHAR | TYPE_UNSIGNED | TYPE_PTR;
    mir.insns[2].immediate = 1;
    mir.insns[3].opcode = MIR_ARG;
    mir.insns[3].src1 = 0;
    mir.insns[3].type = TYPE_INT | TYPE_UNSIGNED;
    mir.insns[3].immediate = 0;
    mir.insns[3].secondary_offset = 0;
    mir.insns[4].opcode = MIR_ARG;
    mir.insns[4].src1 = 1;
    mir.insns[4].type = TYPE_VOID | TYPE_PTR;
    mir.insns[4].immediate = 1;
    mir.insns[4].secondary_offset = 0;
    mir.insns[6].opcode = MIR_CALL;
    mir.insns[6].dst = 2;
    mir.insns[6].type = TYPE_INT;
    mir.insns[6].secondary_offset = 0;
    strcpy(mir.insns[6].name, callee->name);
    mir.insns[8].src1 = 2;
    if (!mir_verify_and_dump()) {
        fprintf(stderr, "FAIL homed call preflight verification control\n");
        ++failures;
        clear_liveness();
        return;
    }
    control = mir_stream_open();
    if (control == NULL) {
        fprintf(stderr, "FAIL homed call preflight stream allocation\n");
        ++failures;
        clear_liveness();
        return;
    }
    first_label = label_id;
    memcpy(saved_colors, mir.allocation_colors, sizeof(saved_colors));
    memcpy(saved_spills, mir.allocation_spills, sizeof(saved_spills));
    saved_spill_count = mir.allocation_spill_count;
    memcpy(control_insns, mir.insns, sizeof(control_insns));
    mir_extrn_begin_attempt();
    result = mir_try_emit_homed_scalar_cfg(control);
    ok = ok && result == 1 && mir_stream_size(control) > 0;
    mir_stream_rewind(control);
    control_bytes = mir_stream_read(
        control_text, 1, sizeof(control_text), control);
    ok = ok && control_bytes < sizeof(control_text);

    for (mutation = 0;
         mutation < sizeof(mutations) / sizeof(mutations[0]);
         ++mutation) {
        MirStream *retry = mir_stream_open();
        long prefix_end;
        int mutation_ok = 1;

        if (retry == NULL) {
            ok = 0;
            break;
        }
        mir_stream_puts("; preserved prefix\n", retry);
        prefix_end = mir_stream_tell(retry);
        label_id = first_label;
        memcpy(mir.insns, control_insns, sizeof(control_insns));
        mir.next_call_id = 1;
        callee->storage = SC_FUNC;
        if (mutation == 0)
            mir.insns[6].type = TYPE_CHAR;
        else if (mutation == 1)
            callee->storage = SC_GLOBAL;
        else if (mutation == 2) {
            mir.insns[1].type = TYPE_CHAR;
            mir.insns[3].type = TYPE_CHAR;
        } else if (mutation == 3)
            mir.insns[1].type = TYPE_CHAR;
        else if (mutation == 4)
            mir.insns[4].immediate = 2;
        else if (mutation == 5)
            mir.insns[6].secondary_offset = 1;
        else if (mutation == 6)
            mir.insns[4].opcode = MIR_NOP;
        else if (mutation == 7)
            mir.insns[4].immediate = 0;
        else if (mutation == 8) {
            mir.insns[4].opcode = MIR_NOP;
            mir.insns[7] = control_insns[4];
        } else if (mutation == 9) {
            mir.insns[4].secondary_offset = 1;
            mir.next_call_id = 2;
        } else if (mutation == 10) {
            mir.insns[6].src1 = 0;
        } else if (mutation == 11) {
            mir.insns[6].src2 = 0;
        } else if (mutation == 12) {
            mir.insns[4].src1 = 3;
        } else if (mutation == 13) {
            mir.insns[4].src1 = 3;
            mir.insns[5].opcode = MIR_CONST;
            mir.insns[5].dst = 3;
        } else if (mutation == 14) {
            mir.insns[3].immediate = 1;
            mir.insns[4].immediate = 0;
        } else if (mutation == 15) {
            mir.insns[6].dst = -1;
        } else if (mutation == 16) {
            mir.insns[6].dst = 1;
        } else {
            mir.insns[7].opcode = MIR_CONST;
            mir.insns[7].dst = 2;
            mir.insns[7].immediate = 99;
        }

        mir_invalidate_use_cache();
        mir_extrn_begin_attempt();
        result = mir_try_emit_homed_scalar_cfg(retry);
        mutation_ok = mutation_ok && result == 0;
        mutation_ok = mutation_ok &&
            mir_stream_tell(retry) == prefix_end &&
            mir_stream_size(retry) == prefix_end;
        mutation_ok = mutation_ok && label_id == first_label;
        mutation_ok = mutation_ok &&
            memcmp(mir.allocation_colors, saved_colors,
                   sizeof(saved_colors)) == 0;
        mutation_ok = mutation_ok &&
            memcmp(mir.allocation_spills, saved_spills,
                   sizeof(saved_spills)) == 0;
        mutation_ok =
            mutation_ok && mir.allocation_spill_count == saved_spill_count;

        memcpy(mir.insns, control_insns, sizeof(control_insns));
        mir.next_call_id = 1;
        callee->storage = SC_FUNC;
        mir_invalidate_use_cache();
        mir_extrn_begin_attempt();
        result = mir_try_emit_homed_scalar_cfg(retry);
        mutation_ok = mutation_ok && result == 1;
        mutation_ok = mutation_ok &&
            mir_stream_seek(retry, prefix_end, SEEK_SET) == 0;
        retry_bytes = mir_stream_read(
            retry_text, 1, sizeof(retry_text), retry);
        mutation_ok = mutation_ok && retry_bytes < sizeof(retry_text);
        mutation_ok = mutation_ok && control_bytes == retry_bytes;
        mutation_ok = mutation_ok &&
            memcmp(control_text, retry_text, control_bytes) == 0;
        if (!mutation_ok)
            fprintf(stderr, "FAIL homed call preflight %s transaction\n",
                    mutations[mutation]);
        ok = ok && mutation_ok;
        mir_stream_close(retry);
    }
    if (!ok) {
        fprintf(stderr, "FAIL homed call preflight transaction\n");
        ++failures;
    }
    mir_stream_close(control);
    clear_liveness();
}

static void verify_homed_call_dominance_preflight_transaction(void)
{
    static const char *mutations[] = {
        "argument bypass",
        "argument source bypass"
    };
    struct Sym *callee;
    struct MirInsn control_insns[10];
    MirStream *control;
    char control_text[2048];
    char retry_text[2048];
    size_t control_bytes;
    size_t retry_bytes;
    int saved_colors[3];
    int saved_spills[3];
    int saved_spill_count;
    int first_label;
    size_t mutation;
    int result;
    int ok = 1;

    callee = add_global("verify_homed_dominance_target", TYPE_INT, SC_FUNC);
    callee->has_proto = 1;
    callee->proto_nargs = 1;
    callee->proto_types[0] = TYPE_INT;
    setup(10, 3, 3);
    mir.next_call_id = 1;
    mir.insns[2].opcode = MIR_CONST;
    mir.insns[2].dst = 1;
    mir.insns[2].immediate = 7;
    mir.insns[3].opcode = MIR_BRANCH_FALSE;
    mir.insns[3].src1 = 0;
    mir.insns[3].label = 1;
    mir.insns[5].opcode = MIR_LABEL;
    mir.insns[5].label = 1;
    mir.insns[6].opcode = MIR_ARG;
    mir.insns[6].src1 = 1;
    mir.insns[6].immediate = 0;
    mir.insns[6].secondary_offset = 0;
    mir.insns[7].opcode = MIR_LABEL;
    mir.insns[7].label = 2;
    mir.insns[8].opcode = MIR_CALL;
    mir.insns[8].dst = 2;
    mir.insns[8].secondary_offset = 0;
    strcpy(mir.insns[8].name, callee->name);
    mir.insns[9].src1 = 2;
    if (!mir_verify_and_dump()) {
        fprintf(stderr, "FAIL homed call dominance verification control\n");
        ++failures;
        clear_liveness();
        return;
    }
    control = mir_stream_open();
    if (control == NULL) {
        fprintf(stderr, "FAIL homed call dominance stream allocation\n");
        ++failures;
        clear_liveness();
        return;
    }
    first_label = label_id;
    memcpy(saved_colors, mir.allocation_colors, sizeof(saved_colors));
    memcpy(saved_spills, mir.allocation_spills, sizeof(saved_spills));
    saved_spill_count = mir.allocation_spill_count;
    memcpy(control_insns, mir.insns, sizeof(control_insns));
    mir_extrn_begin_attempt();
    result = mir_try_emit_homed_scalar_cfg(control);
    ok = ok && result == 1 && mir_stream_size(control) > 0;
    mir_stream_rewind(control);
    control_bytes = mir_stream_read(
        control_text, 1, sizeof(control_text), control);
    ok = ok && control_bytes < sizeof(control_text);

    for (mutation = 0;
         mutation < sizeof(mutations) / sizeof(mutations[0]);
         ++mutation) {
        MirStream *retry = mir_stream_open();
        long prefix_end;
        int mutation_ok = 1;

        if (retry == NULL) {
            ok = 0;
            break;
        }
        mir_stream_puts("; preserved prefix\n", retry);
        prefix_end = mir_stream_tell(retry);
        label_id = first_label;
        memcpy(mir.insns, control_insns, sizeof(control_insns));
        if (mutation == 0) {
            mir.insns[3].label = 2;
        } else {
            mir.insns[2].opcode = MIR_BRANCH_FALSE;
            mir.insns[2].dst = -1;
            mir.insns[2].src1 = 0;
            mir.insns[2].label = 1;
            mir.insns[3].opcode = MIR_CONST;
            mir.insns[3].dst = 1;
            mir.insns[3].src1 = -1;
            mir.insns[3].label = -1;
            mir.insns[3].immediate = 7;
        }
        mir_invalidate_use_cache();
        mir_extrn_begin_attempt();
        result = mir_try_emit_homed_scalar_cfg(retry);
        mutation_ok = mutation_ok && result == 0;
        mutation_ok = mutation_ok &&
            mir_stream_tell(retry) == prefix_end &&
            mir_stream_size(retry) == prefix_end;
        mutation_ok = mutation_ok && label_id == first_label;
        mutation_ok = mutation_ok &&
            memcmp(mir.allocation_colors, saved_colors,
                   sizeof(saved_colors)) == 0;
        mutation_ok = mutation_ok &&
            memcmp(mir.allocation_spills, saved_spills,
                   sizeof(saved_spills)) == 0;
        mutation_ok =
            mutation_ok && mir.allocation_spill_count == saved_spill_count;

        memcpy(mir.insns, control_insns, sizeof(control_insns));
        mir_invalidate_use_cache();
        mir_extrn_begin_attempt();
        result = mir_try_emit_homed_scalar_cfg(retry);
        mutation_ok = mutation_ok && result == 1;
        mutation_ok = mutation_ok &&
            mir_stream_seek(retry, prefix_end, SEEK_SET) == 0;
        retry_bytes = mir_stream_read(
            retry_text, 1, sizeof(retry_text), retry);
        mutation_ok = mutation_ok && retry_bytes < sizeof(retry_text);
        mutation_ok = mutation_ok && retry_bytes == control_bytes;
        mutation_ok = mutation_ok &&
            memcmp(retry_text, control_text, control_bytes) == 0;
        if (!mutation_ok)
            fprintf(stderr,
                    "FAIL homed call dominance %s transaction\n",
                    mutations[mutation]);
        ok = ok && mutation_ok;
        mir_stream_close(retry);
    }
    if (!ok) {
        fprintf(stderr, "FAIL homed call dominance transaction\n");
        ++failures;
    }
    mir_stream_close(control);
    clear_liveness();
}

static void verify_homed_unused_value_operands(void)
{
    struct Sym *callee;
    MirStream *stream;
    int result;
    int ok = 1;

    callee = add_global("verify_homed_void_call", TYPE_VOID, SC_FUNC);
    callee->has_proto = 1;
    callee->proto_nargs = 0;
    setup(3, 1, 1);
    mir.return_type = TYPE_VOID;
    mir.next_call_id = 1;
    mir.insns[1].opcode = MIR_CALL;
    mir.insns[1].dst = 0;
    mir.insns[1].type = TYPE_VOID;
    mir.insns[1].secondary_offset = 0;
    strcpy(mir.insns[1].name, callee->name);
    mir.insns[2].src1 = -1;
    if (!mir_verify_and_dump()) {
        fprintf(stderr, "FAIL homed unused operand verification control\n");
        ++failures;
        clear_liveness();
        return;
    }
    stream = mir_stream_open();
    if (stream == NULL) {
        fprintf(stderr, "FAIL homed unused operand stream allocation\n");
        ++failures;
        clear_liveness();
        return;
    }
    mir_extrn_begin_attempt();
    result = mir_try_emit_homed_scalar_cfg(stream);
    ok = ok && result == 1 && mir_stream_size(stream) > 0;
    if (!ok) {
        fprintf(stderr, "FAIL homed legitimate unused value operands\n");
        ++failures;
    }
    mir_stream_close(stream);
    clear_liveness();
}

static void verify_spilled_preflight_rejection(void)
{
    int sid;

    setup(3, 1, 1);
    set_test_environment("DCC_MIR_EXACT_SHAPE_REPORT", "1");
    set_test_environment("DCC_MIR_SLOT_ACCESS_REPORT", "1");
    expect_spilled_candidate("valid control", 1);
    clear_test_environment("DCC_MIR_SLOT_ACCESS_REPORT");
    clear_test_environment("DCC_MIR_EXACT_SHAPE_REPORT");

    setup(3, 1, 1);
    mir.local_bytes = 30001;
    expect_spilled_candidate("oversized frame rejection", 0);

    setup(3, 1, 1);
    mir.aggregate_temp_bytes = INT_MAX;
    expect_spilled_candidate("overflowing aggregate frame rejection", 0);

    setup(3, 1, 1);
    mir.dead_local_suffix_bytes = INT_MIN;
    expect_spilled_candidate("overflowing effective frame rejection", 0);

    sid = add_struct_def("verify_spilled_invalid_return", 1, 0);
    struct_defs[sid - 1].size = 0;
    setup(3, 1, 1);
    mir.return_type = make_struct_type(sid);
    expect_spilled_candidate("invalid return rejection", 0);

    sid = add_struct_def("verify_spilled_wide_value", 1, 0);
    struct_defs[sid - 1].size = 6;
    setup(3, 1, 1);
    mir.insns[1].type = make_struct_type(sid);
    expect_spilled_candidate("wide value rejection", 0);

    setup(3, 1, 1);
    mir.insns[1].opcode = MIR_OPAQUE;
    expect_spilled_candidate("opcode rejection", 0);

    setup(3, 1, 1);
    mir.insns[1].opcode = MIR_LOAD;
    set_test_environment("DCC_MIR_SELECT_REPORT", "1");
    expect_spilled_candidate("memory location rejection", 0);
    clear_test_environment("DCC_MIR_SELECT_REPORT");

    setup(3, 1, 1);
    mir.insns[1].opcode = MIR_LOAD_INDIRECT;
    mir.insns[1].src1 = 0;
    mir.insns[1].memory_size = 3;
    expect_spilled_candidate("indirect width rejection", 0);

    setup(3, 1, 1);
    mir.insns[1].opcode = MIR_STORE_INDIRECT;
    mir.insns[1].src1 = 0;
    expect_spilled_candidate("missing indirect width rejection", 0);

    setup(3, 1, 1);
    mir.insns[1].opcode = MIR_LOAD_INDIRECT;
    mir.insns[1].src1 = 0;
    mir.insns[1].memory_size = 4;
    mir.insns[1].bit_width = 1;
    expect_spilled_candidate("bitfield indirect width rejection", 0);

    setup(3, 1, 1);
    mir.insns[1].opcode = MIR_CALL;
    mir.insns[1].dst = -1;
    strcpy(mir.insns[1].name, "<indirect>");
    mir.next_value = 0;
    expect_spilled_candidate("call ABI rejection", 0);

    setup(3, 1, 1);
    mir.insns[1].opcode = MIR_CALL;
    mir.insns[1].dst = -1;
    mir.insns[1].type = make_struct_type(sid);
    strcpy(mir.insns[1].name, "verify_wide_call");
    mir.next_value = 0;
    expect_spilled_candidate("wide call ABI rejection", 0);

    sid = add_struct_def("verify_spilled_indirect_aggregate", 1, 0);
    struct_defs[sid - 1].size = 2;
    setup(4, 2, 1);
    mir.local_bytes = 2;
    mir.next_call_id = 1;
    mir.insns[1].type = type_add_ptr(make_struct_type(sid));
    mir.insns[2].opcode = MIR_CALL_AGGREGATE;
    mir.insns[2].dst = 1;
    mir.insns[2].src1 = 0;
    mir.insns[2].type = type_add_ptr(make_struct_type(sid));
    mir.insns[2].immediate = -2;
    mir.insns[2].memory_size = 2;
    mir.insns[2].secondary_offset = 0;
    strcpy(mir.insns[2].name, "<indirect>");
    mir.insns[3].src1 = 1;
    if (!mir_verify_and_dump()) {
        fprintf(stderr, "FAIL indirect aggregate call verification control\n");
        ++failures;
    }
    expect_spilled_candidate("indirect aggregate call acceptance", 1);

    setup(3, 1, 1);
    mir.insns[1].opcode = MIR_CALL_AGGREGATE;
    mir.insns[1].dst = -1;
    strcpy(mir.insns[1].name, "verify_aggregate_call");
    mir.next_value = 0;
    expect_spilled_candidate("aggregate call size rejection", 0);

    setup(3, 1, 1);
    mir.insns[1].opcode = MIR_VA_ARG;
    mir.insns[1].immediate = -129;
    mir.insns[1].secondary_offset = 2;
    expect_spilled_candidate("negative va_arg offset rejection", 0);

    setup(3, 1, 1);
    mir.insns[1].opcode = MIR_VA_ARG;
    mir.insns[1].immediate = 128;
    mir.insns[1].secondary_offset = 2;
    expect_spilled_candidate("va_arg offset rejection", 0);

    setup(3, 1, 1);
    mir.insns[1].opcode = MIR_VA_ARG;
    mir.insns[1].secondary_offset = 3;
    expect_spilled_candidate("va_arg width rejection", 0);
}

static void verify_spilled_indirect_width_exact_rejection(void)
{
    MirStream *control;
    MirStream *retry;
    char control_text[2048];
    char retry_text[2048];
    char report[256];
    size_t control_bytes;
    size_t retry_bytes;
    int first_label;
    int result;
    long prefix_end;
    int ok = 1;

    setup(4, 2, 1);
    mir.insns[1].type = TYPE_VOID | TYPE_PTR;
    mir.insns[1].immediate = 4096;
    mir.insns[2].opcode = MIR_LOAD_INDIRECT;
    mir.insns[2].dst = 1;
    mir.insns[2].src1 = 0;
    mir.insns[2].type = TYPE_INT;
    mir.insns[2].memory_size = 2;
    mir.insns[3].src1 = 1;
    if (!mir_verify_and_dump()) {
        fprintf(stderr,
                "FAIL spilled indirect width exact verification control\n");
        ++failures;
        clear_liveness();
        return;
    }
    control = mir_stream_open();
    retry = mir_stream_open();
    if (control == NULL || retry == NULL) {
        fprintf(stderr, "FAIL spilled indirect width exact stream allocation\n");
        ++failures;
        mir_stream_close(retry);
        mir_stream_close(control);
        clear_liveness();
        return;
    }
    first_label = label_id;
    mir_extrn_begin_attempt();
    result = mir_try_emit_spilled_scalar_cfg(control);
    ok = ok && result == 1 && mir_stream_size(control) > 0 &&
         !mir_spilled_cfg_uses_exact_semantic_kernel();
    mir_stream_rewind(control);
    control_bytes = mir_stream_read(
        control_text, 1, sizeof(control_text), control);
    ok = ok && control_bytes < sizeof(control_text);

    mir_stream_puts("; preserved prefix\n", retry);
    prefix_end = mir_stream_tell(retry);
    mir.insns[2].memory_size = 3;
    mir_invalidate_use_cache();
    label_id = first_label;
    result = try_spilled_scalar_cfg_with_report(retry, report, sizeof(report));
    ok = ok && result == 0;
    ok = ok && mir_stream_tell(retry) == prefix_end;
    ok = ok && mir_stream_size(retry) == prefix_end;
    ok = ok && label_id == first_label;
    ok = ok && mir_spilled_cfg_emitted_frame_bytes() == 0;
    ok = ok && spilled_report_mentions_reason(report, "indirect-width");

    mir.insns[2].memory_size = 2;
    mir_invalidate_use_cache();
    mir_extrn_begin_attempt();
    result = mir_try_emit_spilled_scalar_cfg(retry);
    ok = ok && result == 1;
    ok = ok && mir_stream_seek(retry, prefix_end, SEEK_SET) == 0;
    retry_bytes = mir_stream_read(
        retry_text, 1, sizeof(retry_text), retry);
    ok = ok && retry_bytes < sizeof(retry_text);
    ok = ok && control_bytes == retry_bytes;
    ok = ok && memcmp(control_text, retry_text, control_bytes) == 0;
    if (!ok) {
        fprintf(stderr, "FAIL spilled indirect width exact rejection\n");
        ++failures;
    }
    mir_stream_close(retry);
    mir_stream_close(control);
    clear_liveness();
}

static void verify_spilled_call_abi_exact_rejection(void)
{
    MirStream *control;
    MirStream *retry;
    char control_text[2048];
    char retry_text[2048];
    char report[256];
    size_t control_bytes;
    size_t retry_bytes;
    int first_label;
    int result;
    long prefix_end;
    int ok = 1;

    setup(3, 0, 1);
    mir.return_type = TYPE_VOID;
    mir.next_call_id = 1;
    mir.insns[1].opcode = MIR_CALL;
    mir.insns[1].dst = -1;
    mir.insns[1].type = TYPE_VOID;
    mir.insns[1].secondary_offset = 0;
    strcpy(mir.insns[1].name, "verify_spilled_call_abi");
    mir.insns[2].src1 = -1;
    if (!mir_verify_and_dump()) {
        fprintf(stderr, "FAIL spilled call ABI exact verification control\n");
        ++failures;
        clear_liveness();
        return;
    }
    control = mir_stream_open();
    retry = mir_stream_open();
    if (control == NULL || retry == NULL) {
        fprintf(stderr, "FAIL spilled call ABI exact stream allocation\n");
        ++failures;
        mir_stream_close(retry);
        mir_stream_close(control);
        clear_liveness();
        return;
    }
    first_label = label_id;
    mir_extrn_begin_attempt();
    result = mir_try_emit_spilled_scalar_cfg(control);
    ok = ok && result == 1 && mir_stream_size(control) > 0 &&
         !mir_spilled_cfg_uses_exact_semantic_kernel();
    mir_stream_rewind(control);
    control_bytes = mir_stream_read(
        control_text, 1, sizeof(control_text), control);
    ok = ok && control_bytes < sizeof(control_text);

    mir_stream_puts("; preserved prefix\n", retry);
    prefix_end = mir_stream_tell(retry);
    mir.insns[1].name[0] = '\0';
    mir_invalidate_use_cache();
    label_id = first_label;
    result = try_spilled_scalar_cfg_with_report(retry, report, sizeof(report));
    ok = ok && result == 0;
    ok = ok && mir_stream_tell(retry) == prefix_end;
    ok = ok && mir_stream_size(retry) == prefix_end;
    ok = ok && label_id == first_label;
    ok = ok && mir_spilled_cfg_emitted_frame_bytes() == 0;
    ok = ok && spilled_report_mentions_reason(report, "call-abi");

    strcpy(mir.insns[1].name, "verify_spilled_call_abi");
    mir_invalidate_use_cache();
    mir_extrn_begin_attempt();
    result = mir_try_emit_spilled_scalar_cfg(retry);
    ok = ok && result == 1;
    ok = ok && mir_stream_seek(retry, prefix_end, SEEK_SET) == 0;
    retry_bytes = mir_stream_read(
        retry_text, 1, sizeof(retry_text), retry);
    ok = ok && retry_bytes < sizeof(retry_text);
    ok = ok && control_bytes == retry_bytes;
    ok = ok && memcmp(control_text, retry_text, control_bytes) == 0;
    if (!ok) {
        fprintf(stderr, "FAIL spilled call ABI exact rejection\n");
        ++failures;
    }
    mir_stream_close(retry);
    mir_stream_close(control);
    clear_liveness();
}

static void verify_spilled_aggregate_call_abi_exact_rejection(void)
{
    MirStream *control;
    MirStream *retry;
    char control_text[2048];
    char retry_text[2048];
    char report[256];
    size_t control_bytes;
    size_t retry_bytes;
    int first_label;
    int result;
    int sid;
    long prefix_end;
    int ok = 1;

    sid = add_struct_def("verify_spilled_aggregate_result_abi", 1, 0);
    struct_defs[sid - 1].size = 2;
    setup(3, 1, 1);
    mir.local_bytes = 2;
    mir.next_call_id = 1;
    mir.insns[1].opcode = MIR_CALL_AGGREGATE;
    mir.insns[1].type = type_add_ptr(make_struct_type(sid));
    mir.insns[1].immediate = -2;
    mir.insns[1].memory_size = 2;
    mir.insns[1].secondary_offset = 0;
    strcpy(mir.insns[1].name, "verify_spilled_aggregate_call_abi");
    if (!mir_verify_and_dump()) {
        fprintf(stderr,
                "FAIL spilled aggregate call ABI exact verification control\n");
        ++failures;
        clear_liveness();
        return;
    }
    control = mir_stream_open();
    retry = mir_stream_open();
    if (control == NULL || retry == NULL) {
        fprintf(stderr,
                "FAIL spilled aggregate call ABI exact stream allocation\n");
        ++failures;
        mir_stream_close(retry);
        mir_stream_close(control);
        clear_liveness();
        return;
    }
    first_label = label_id;
    mir_extrn_begin_attempt();
    result = mir_try_emit_spilled_scalar_cfg(control);
    ok = ok && result == 1 && mir_stream_size(control) > 0 &&
         !mir_spilled_cfg_uses_exact_semantic_kernel();
    mir_stream_rewind(control);
    control_bytes = mir_stream_read(
        control_text, 1, sizeof(control_text), control);
    ok = ok && control_bytes < sizeof(control_text);

    mir_stream_puts("; preserved prefix\n", retry);
    prefix_end = mir_stream_tell(retry);
    mir.insns[1].memory_size = 0;
    mir_invalidate_use_cache();
    label_id = first_label;
    result = try_spilled_scalar_cfg_with_report(retry, report, sizeof(report));
    ok = ok && result == 0;
    ok = ok && mir_stream_tell(retry) == prefix_end;
    ok = ok && mir_stream_size(retry) == prefix_end;
    ok = ok && label_id == first_label;
    ok = ok && mir_spilled_cfg_emitted_frame_bytes() == 0;
    ok = ok && spilled_report_mentions_reason(report, "aggregate-call-abi");

    mir.insns[1].memory_size = 2;
    mir_invalidate_use_cache();
    mir_extrn_begin_attempt();
    result = mir_try_emit_spilled_scalar_cfg(retry);
    ok = ok && result == 1;
    ok = ok && mir_stream_seek(retry, prefix_end, SEEK_SET) == 0;
    retry_bytes = mir_stream_read(
        retry_text, 1, sizeof(retry_text), retry);
    ok = ok && retry_bytes < sizeof(retry_text);
    ok = ok && control_bytes == retry_bytes;
    ok = ok && memcmp(control_text, retry_text, control_bytes) == 0;
    if (!ok) {
        fprintf(stderr, "FAIL spilled aggregate call ABI exact rejection\n");
        ++failures;
    }
    mir_stream_close(retry);
    mir_stream_close(control);
    clear_liveness();
}

static void verify_spilled_value_operand_preflight_transaction(void)
{
    struct OperandMutation {
        int opcode;
        int field;
        int invalid_value;
        int indirect_call;
        int aggregate_value_destination;
    };
    static const struct OperandMutation mutations[] = {
        { MIR_PARAM, 0, -1, 0, 0 },
        { MIR_CONST, 0, -1, 0, 0 },
        { MIR_FLOAT_CONST, 0, -1, 0, 0 },
        { MIR_STRING_ADDRESS, 0, -1, 0, 0 },
        { MIR_ADDRESS, 0, -1, 0, 0 },
        { MIR_COMPOUND_ADDRESS, 0, -1, 0, 0 },
        { MIR_INDEX_ADDRESS, 0, -1, 0, 0 },
        { MIR_INDEX_ADDRESS, 1, -1, 0, 0 },
        { MIR_INDEX_ADDRESS, 2, -1, 0, 0 },
        { MIR_MEMBER_ADDRESS, 0, -1, 0, 0 },
        { MIR_MEMBER_ADDRESS, 1, -1, 0, 0 },
        { MIR_VLA_SIZE, 0, -1, 0, 0 },
        { MIR_LOAD, 0, -1, 0, 0 },
        { MIR_LOAD_INDIRECT, 0, -1, 0, 0 },
        { MIR_LOAD_INDIRECT, 1, -1, 0, 0 },
        { MIR_STORE, 1, -1, 0, 0 },
        { MIR_STORE_INDIRECT, 1, -1, 0, 0 },
        { MIR_STORE_INDIRECT, 2, -1, 0, 0 },
        { MIR_COPY_AGGREGATE, 1, -1, 0, 0 },
        { MIR_COPY_AGGREGATE, 2, -1, 0, 0 },
        { MIR_VLA_ALLOC, 1, -1, 0, 0 },
        { MIR_UNARY, 0, -1, 0, 0 },
        { MIR_UNARY, 1, -1, 0, 0 },
        { MIR_BINARY, 0, -1, 0, 0 },
        { MIR_BINARY, 1, -1, 0, 0 },
        { MIR_BINARY, 2, -1, 0, 0 },
        { MIR_ARG, 1, -1, 0, 0 },
        { MIR_CALL, 0, -1, 0, 0 },
        { MIR_CALL, 1, -1, 1, 0 },
        { MIR_CALL_AGGREGATE, 0, -1, 0, 0 },
        { MIR_CALL_AGGREGATE, 1, -1, 0, 1 },
        { MIR_VA_START, 0, -1, 0, 0 },
        { MIR_VA_END, 0, -1, 0, 0 },
        { MIR_VA_ARG, 0, -1, 0, 0 },
        { MIR_BRANCH_FALSE, 1, -1, 0, 0 },
        { MIR_PHI, 0, -1, 0, 0 },
        { MIR_PHI, 1, -1, 0, 0 },
        { MIR_PHI, 2, -1, 0, 0 },
        { MIR_RETURN, 1, -1, 0, 0 },
        { MIR_BINARY, 0, 3, 0, 0 },
        { MIR_BINARY, 1, 3, 0, 0 },
        { MIR_BINARY, 2, 3, 0, 0 },
        { MIR_BINARY, 1, -2, 0, 0 }
    };
    MirStream *control;
    char control_text[2048];
    char retry_text[2048];
    size_t control_bytes;
    size_t retry_bytes;
    int first_label;
    size_t mutation;
    int result;
    int ok = 1;

    setup(6, 3, 1);
    mir.local_bytes = 2;
    mir.object_count = 1;
    memset(&mir.objects[0], 0, sizeof(mir.objects[0]));
    mir.objects[0].storage = SC_LOCAL;
    mir.objects[0].type = TYPE_INT;
    mir.objects[0].offset = -2;
    strcpy(mir.objects[0].name, "verify_spilled_operand");
    mir.insns[2].opcode = MIR_CONST;
    mir.insns[2].dst = 1;
    mir.insns[3].opcode = MIR_BINARY;
    mir.insns[3].dst = 2;
    mir.insns[3].src1 = 0;
    mir.insns[3].src2 = 1;
    mir.insns[3].immediate = '+';
    mir.insns[3].secondary_offset = TYPE_INT;
    mir.insns[4].opcode = MIR_NOP;
    mir.insns[5].src1 = 2;
    if (!mir_verify_and_dump()) {
        fprintf(stderr, "FAIL spilled value operand verification control\n");
        ++failures;
        clear_liveness();
        return;
    }
    control = mir_stream_open();
    if (control == NULL) {
        fprintf(stderr, "FAIL spilled value operand stream allocation\n");
        ++failures;
        mir_stream_close(control);
        clear_liveness();
        return;
    }
    first_label = label_id;
    mir_extrn_begin_attempt();
    result = mir_try_emit_spilled_scalar_cfg(control);
    ok = ok && result == 1 && mir_stream_size(control) > 0;
    mir_stream_rewind(control);
    control_bytes = mir_stream_read(
        control_text, 1, sizeof(control_text), control);
    ok = ok && control_bytes < sizeof(control_text);

    for (mutation = 0;
         mutation < sizeof(mutations) / sizeof(mutations[0]);
         ++mutation) {
        MirStream *retry = mir_stream_open();
        int *operand =
            mutations[mutation].field == 0 ? &mir.insns[3].dst :
            mutations[mutation].field == 1 ? &mir.insns[3].src1 :
                                             &mir.insns[3].src2;
        struct MirInsn original = mir.insns[3];
        int original_next_call_id = mir.next_call_id;
        int mutation_ok = 1;

        if (retry == NULL) {
            ok = 0;
            break;
        }
        label_id = first_label;
        mir.insns[3].opcode = mutations[mutation].opcode;
        mir.insns[3].object = 0;
        mir.insns[3].memory_size = 2;
        strcpy(mir.insns[3].name, mir.objects[0].name);
        if (mutations[mutation].opcode == MIR_BRANCH_FALSE)
            mir.insns[3].label = 0;
        if (mutations[mutation].opcode == MIR_CALL ||
            mutations[mutation].opcode == MIR_CALL_AGGREGATE) {
            mir.next_call_id = 1;
            mir.insns[3].secondary_offset = 0;
            strcpy(mir.insns[3].name, "verify_spilled_operand_call");
        }
        if (mutations[mutation].opcode == MIR_CALL_AGGREGATE) {
            mir.insns[3].type = type_add_ptr(TYPE_INT);
            mir.insns[3].immediate = 0;
        }
        if (mutations[mutation].opcode == MIR_VA_ARG) {
            mir.insns[3].immediate = -2;
            mir.insns[3].secondary_offset = 2;
        }
        if (mutations[mutation].indirect_call)
            strcpy(mir.insns[3].name, "<indirect>");
        if (mutations[mutation].aggregate_value_destination)
            mir.insns[3].immediate = MIR_AGGREGATE_VALUE_DEST_OFFSET;
        *operand = mutations[mutation].invalid_value;
        mir_extrn_begin_attempt();
        result = mir_try_emit_spilled_scalar_cfg(retry);
        mutation_ok = mutation_ok && result == 0;
        mutation_ok = mutation_ok && mir_stream_tell(retry) == 0 &&
                      mir_stream_size(retry) == 0;
        mutation_ok = mutation_ok && label_id == first_label;
        mutation_ok =
            mutation_ok && mir_spilled_cfg_emitted_frame_bytes() == 0;
        mutation_ok = mutation_ok &&
            !mir_spilled_cfg_depends_on_promoted_local_slot_reuse();

        mir.insns[3] = original;
        mir.next_call_id = original_next_call_id;
        mir_extrn_begin_attempt();
        result = mir_try_emit_spilled_scalar_cfg(retry);
        mutation_ok = mutation_ok && result == 1;
        mir_stream_rewind(retry);
        retry_bytes = mir_stream_read(
            retry_text, 1, sizeof(retry_text), retry);
        mutation_ok = mutation_ok && retry_bytes < sizeof(retry_text);
        mutation_ok = mutation_ok && control_bytes == retry_bytes;
        mutation_ok = mutation_ok &&
            memcmp(control_text, retry_text, control_bytes) == 0;
        if (!mutation_ok)
            fprintf(stderr,
                    "FAIL spilled operand opcode=%s field=%d value=%d\n",
                    mir_opcode_name(mutations[mutation].opcode),
                    mutations[mutation].field,
                    mutations[mutation].invalid_value);
        ok = ok && mutation_ok;
        mir_stream_close(retry);
    }
    if (!ok) {
        fprintf(stderr, "FAIL spilled value operand preflight transaction\n");
        ++failures;
    }
    mir_stream_close(control);
    clear_liveness();
}

static void verify_spilled_unused_value_operands(void)
{
    struct Sym *callee;
    MirStream *stream;
    int result;
    int ok = 1;

    callee = add_global("verify_spilled_void_call", TYPE_VOID, SC_FUNC);
    callee->has_proto = 1;
    callee->proto_nargs = 0;
    setup(6, 0, 2);
    mir.return_type = TYPE_VOID;
    mir.next_call_id = 1;
    mir.insns[1].opcode = MIR_CALL;
    mir.insns[1].dst = -1;
    mir.insns[1].type = TYPE_VOID;
    mir.insns[1].secondary_offset = 0;
    strcpy(mir.insns[1].name, callee->name);
    mir.insns[2].opcode = MIR_JUMP;
    mir.insns[2].label = 1;
    mir.insns[3].opcode = MIR_NOP;
    mir.insns[4].opcode = MIR_LABEL;
    mir.insns[4].label = 1;
    mir.insns[5].src1 = -1;
    if (!mir_verify_and_dump()) {
        fprintf(stderr, "FAIL spilled unused operand verification control\n");
        ++failures;
        clear_liveness();
        return;
    }
    stream = mir_stream_open();
    if (stream == NULL) {
        fprintf(stderr, "FAIL spilled unused operand stream allocation\n");
        ++failures;
        clear_liveness();
        return;
    }
    mir_extrn_begin_attempt();
    result = mir_try_emit_spilled_scalar_cfg(stream);
    ok = ok && result == 1 && mir_stream_size(stream) > 0;
    if (!ok) {
        fprintf(stderr, "FAIL spilled legitimate unused value operands\n");
        ++failures;
    }
    mir_stream_close(stream);
    clear_liveness();
}

static void verify_va_arg_offset_preflight(void)
{
    static const long invalid_offsets[] = { LONG_MIN, -129, 127, LONG_MAX };
    static const long valid_offsets[] = { -128, 126 };
    size_t invalid;
    size_t valid;

    for (valid = 0; valid < sizeof(valid_offsets) / sizeof(valid_offsets[0]);
         ++valid) {
        for (invalid = 0;
             invalid < sizeof(invalid_offsets) / sizeof(invalid_offsets[0]);
             ++invalid) {
            MirStream *control;
            MirStream *retry;
            char control_text[2048];
            char retry_text[2048];
            size_t control_bytes;
            size_t retry_bytes;
            int first_label;
            int result;

            setup(4, 2, 1);
            mir.local_bytes = 128;
            mir.insns[2].opcode = MIR_VA_ARG;
            mir.insns[2].dst = 1;
            mir.insns[2].immediate = valid_offsets[valid];
            mir.insns[2].secondary_offset = 2;
            mir.insns[3].src1 = 1;
            if (!mir_verify_and_dump()) {
                fprintf(stderr, "FAIL va_arg offset verification control\n");
                ++failures;
                clear_liveness();
                return;
            }
            control = mir_stream_open();
            retry = mir_stream_open();
            if (control == NULL || retry == NULL) {
                fprintf(stderr, "FAIL va_arg offset stream allocation\n");
                ++failures;
                mir_stream_close(control);
                mir_stream_close(retry);
                clear_liveness();
                return;
            }
            first_label = label_id;
            result = mir_try_emit_spilled_scalar_cfg(control);
            if (result != 1 || mir_stream_size(control) <= 0) {
                fprintf(stderr, "FAIL va_arg valid offset %ld\n",
                        valid_offsets[valid]);
                ++failures;
            }
            label_id = first_label;
            mir.insns[2].immediate = invalid_offsets[invalid];
            result = mir_try_emit_spilled_scalar_cfg(retry);
            if (result != 0) {
                fprintf(stderr, "FAIL va_arg invalid offset %ld accepted\n",
                        invalid_offsets[invalid]);
                ++failures;
            }
            if (mir_stream_tell(retry) != 0 || mir_stream_size(retry) != 0) {
                fprintf(stderr, "FAIL va_arg rejected offset %ld emitted text\n",
                        invalid_offsets[invalid]);
                ++failures;
            }
            if (label_id != first_label) {
                fprintf(stderr, "FAIL va_arg rejected offset %ld consumed labels\n",
                        invalid_offsets[invalid]);
                ++failures;
            }
            /* Retry without resetting the function, stream, or analysis caches. */
            mir.insns[2].immediate = valid_offsets[valid];
            result = mir_try_emit_spilled_scalar_cfg(retry);
            if (result != 1) {
                fprintf(stderr, "FAIL va_arg offset %ld retry after %ld\n",
                        valid_offsets[valid], invalid_offsets[invalid]);
                ++failures;
            }
            mir_stream_rewind(control);
            mir_stream_rewind(retry);
            control_bytes = mir_stream_read(
                control_text, 1, sizeof(control_text), control);
            retry_bytes = mir_stream_read(
                retry_text, 1, sizeof(retry_text), retry);
            if (control_bytes == sizeof(control_text) ||
                retry_bytes == sizeof(retry_text) ||
                control_bytes != retry_bytes ||
                memcmp(control_text, retry_text, control_bytes) != 0) {
                fprintf(stderr, "FAIL va_arg retry changed valid offset %ld text\n",
                        valid_offsets[valid]);
                ++failures;
            }
            mir_stream_close(control);
            mir_stream_close(retry);
            clear_liveness();
        }
    }
}

static void verify_direct_call_name_preflight(void)
{
    MirStream *control;
    MirStream *retry;
    char control_text[2048];
    char retry_text[2048];
    size_t control_bytes;
    size_t retry_bytes;
    int first_label;
    int result;

    setup(3, 1, 1);
    mir.next_call_id = 1;
    mir.insns[1].opcode = MIR_CALL;
    mir.insns[1].secondary_offset = 0;
    strcpy(mir.insns[1].name, "verify_named_call");
    if (!mir_verify_and_dump()) {
        fprintf(stderr, "FAIL direct call name verification control\n");
        ++failures;
        clear_liveness();
        return;
    }
    control = mir_stream_open();
    retry = mir_stream_open();
    if (control == NULL || retry == NULL) {
        fprintf(stderr, "FAIL direct call name stream allocation\n");
        ++failures;
        mir_stream_close(control);
        mir_stream_close(retry);
        clear_liveness();
        return;
    }
    first_label = label_id;
    mir_extrn_begin_attempt();
    result = mir_try_emit_spilled_scalar_cfg(control);
    if (result != 1 || mir_stream_size(control) <= 0) {
        fprintf(stderr, "FAIL valid direct call name\n");
        ++failures;
    }
    label_id = first_label;
    mir.insns[1].name[0] = '\0';
    mir_extrn_begin_attempt();
    result = mir_try_emit_spilled_scalar_cfg(retry);
    if (result != 0) {
        fprintf(stderr, "FAIL empty direct call name accepted\n");
        ++failures;
    }
    if (mir_stream_tell(retry) != 0 || mir_stream_size(retry) != 0) {
        fprintf(stderr, "FAIL empty direct call name emitted text\n");
        ++failures;
    }
    if (label_id != first_label) {
        fprintf(stderr, "FAIL empty direct call name consumed labels\n");
        ++failures;
    }
    strcpy(mir.insns[1].name, "verify_named_call");
    mir_extrn_begin_attempt();
    result = mir_try_emit_spilled_scalar_cfg(retry);
    if (result != 1) {
        fprintf(stderr, "FAIL direct call retry after empty name\n");
        ++failures;
    }
    mir_stream_rewind(control);
    mir_stream_rewind(retry);
    control_bytes = mir_stream_read(
        control_text, 1, sizeof(control_text), control);
    retry_bytes = mir_stream_read(
        retry_text, 1, sizeof(retry_text), retry);
    if (control_bytes == sizeof(control_text) ||
        retry_bytes == sizeof(retry_text) ||
        control_bytes != retry_bytes ||
        memcmp(control_text, retry_text, control_bytes) != 0) {
        fprintf(stderr, "FAIL direct call retry changed valid output\n");
        ++failures;
    }
    mir_stream_close(control);
    mir_stream_close(retry);
    clear_liveness();
}

static void verify_aggregate_call_name_preflight(void)
{
    MirStream *control;
    MirStream *retry;
    char control_text[2048];
    char retry_text[2048];
    size_t control_bytes;
    size_t retry_bytes;
    int first_label;
    int result;
    int sid;

    sid = add_struct_def("verify_named_aggregate_result", 1, 0);
    struct_defs[sid - 1].size = 2;
    setup(3, 1, 1);
    mir.local_bytes = 2;
    mir.next_call_id = 1;
    mir.insns[1].opcode = MIR_CALL_AGGREGATE;
    mir.insns[1].type = type_add_ptr(make_struct_type(sid));
    mir.insns[1].immediate = -2;
    mir.insns[1].memory_size = 2;
    mir.insns[1].secondary_offset = 0;
    strcpy(mir.insns[1].name, "verify_named_aggregate_call");
    if (!mir_verify_and_dump()) {
        fprintf(stderr, "FAIL aggregate call name verification control\n");
        ++failures;
        clear_liveness();
        return;
    }
    control = mir_stream_open();
    retry = mir_stream_open();
    if (control == NULL || retry == NULL) {
        fprintf(stderr, "FAIL aggregate call name stream allocation\n");
        ++failures;
        mir_stream_close(control);
        mir_stream_close(retry);
        clear_liveness();
        return;
    }
    first_label = label_id;
    mir_extrn_begin_attempt();
    result = mir_try_emit_spilled_scalar_cfg(control);
    if (result != 1 || mir_stream_size(control) <= 0) {
        fprintf(stderr, "FAIL valid direct aggregate call name\n");
        ++failures;
    }
    label_id = first_label;
    mir.insns[1].name[0] = '\0';
    clear_liveness();
    if (!mir_verify_and_dump()) {
        fprintf(stderr, "FAIL empty aggregate call name was not verifier-valid\n");
        ++failures;
    }
    mir_extrn_begin_attempt();
    result = mir_try_emit_spilled_scalar_cfg(retry);
    if (result != 0) {
        fprintf(stderr, "FAIL empty aggregate call name accepted\n");
        ++failures;
    }
    if (mir_stream_tell(retry) != 0 || mir_stream_size(retry) != 0) {
        fprintf(stderr, "FAIL empty aggregate call name emitted text\n");
        ++failures;
    }
    if (label_id != first_label) {
        fprintf(stderr, "FAIL empty aggregate call name consumed labels\n");
        ++failures;
    }
    strcpy(mir.insns[1].name, "verify_named_aggregate_call");
    mir_extrn_begin_attempt();
    result = mir_try_emit_spilled_scalar_cfg(retry);
    if (result != 1) {
        fprintf(stderr, "FAIL aggregate call retry after empty name\n");
        ++failures;
    }
    mir_stream_rewind(control);
    mir_stream_rewind(retry);
    control_bytes = mir_stream_read(
        control_text, 1, sizeof(control_text), control);
    retry_bytes = mir_stream_read(
        retry_text, 1, sizeof(retry_text), retry);
    if (control_bytes == sizeof(control_text) ||
        retry_bytes == sizeof(retry_text) ||
        control_bytes != retry_bytes ||
        memcmp(control_text, retry_text, control_bytes) != 0) {
        fprintf(stderr, "FAIL aggregate call retry changed valid output\n");
        ++failures;
    }
    mir_stream_close(control);
    mir_stream_close(retry);
    clear_liveness();
}

static void verify_spilled_branch_target_preflight_transaction(void)
{
    struct TargetMutation {
        int opcode;
        int label;
    };
    static const struct TargetMutation mutations[] = {
        { MIR_JUMP, -1 },
        { MIR_JUMP, 2 },
        { MIR_JUMP, 3 },
        { MIR_BRANCH_FALSE, -1 },
        { MIR_BRANCH_FALSE, 2 },
        { MIR_BRANCH_FALSE, 3 }
    };
    MirStream *control;
    char control_text[2048];
    char retry_text[2048];
    size_t control_bytes;
    size_t retry_bytes;
    int first_label;
    size_t mutation;
    int result;
    int ok = 1;

    setup(5, 1, 3);
    mir.local_bytes = 2;
    mir.insns[2].opcode = MIR_JUMP;
    mir.insns[2].label = 1;
    mir.insns[3].opcode = MIR_LABEL;
    mir.insns[3].label = 1;
    if (!mir_verify_and_dump()) {
        fprintf(stderr, "FAIL spilled branch target verification control\n");
        ++failures;
        clear_liveness();
        return;
    }
    control = mir_stream_open();
    if (control == NULL) {
        fprintf(stderr, "FAIL spilled branch target stream allocation\n");
        ++failures;
        clear_liveness();
        return;
    }
    first_label = label_id;
    mir_extrn_begin_attempt();
    result = mir_try_emit_spilled_scalar_cfg(control);
    ok = ok && result == 1 && mir_stream_size(control) > 0;
    mir_stream_rewind(control);
    control_bytes = mir_stream_read(
        control_text, 1, sizeof(control_text), control);
    ok = ok && control_bytes < sizeof(control_text);

    for (mutation = 0;
         mutation < sizeof(mutations) / sizeof(mutations[0]);
         ++mutation) {
        MirStream *retry = mir_stream_open();
        int mutation_ok = 1;

        if (retry == NULL) {
            ok = 0;
            break;
        }
        label_id = first_label;
        mir.insns[2].opcode = mutations[mutation].opcode;
        mir.insns[2].src1 =
            mutations[mutation].opcode == MIR_BRANCH_FALSE ? 0 : -1;
        mir.insns[2].label = mutations[mutation].label;
        mir_extrn_begin_attempt();
        result = mir_try_emit_spilled_scalar_cfg(retry);
        mutation_ok = mutation_ok && result == 0;
        mutation_ok = mutation_ok && mir_stream_tell(retry) == 0 &&
                      mir_stream_size(retry) == 0;
        mutation_ok = mutation_ok && label_id == first_label;
        mutation_ok =
            mutation_ok && mir_spilled_cfg_emitted_frame_bytes() == 0;

        mir.insns[2].opcode = MIR_JUMP;
        mir.insns[2].src1 = -1;
        mir.insns[2].label = 1;
        mir_extrn_begin_attempt();
        result = mir_try_emit_spilled_scalar_cfg(retry);
        mutation_ok = mutation_ok && result == 1;
        mir_stream_rewind(retry);
        retry_bytes = mir_stream_read(
            retry_text, 1, sizeof(retry_text), retry);
        mutation_ok = mutation_ok && retry_bytes < sizeof(retry_text);
        mutation_ok = mutation_ok && control_bytes == retry_bytes;
        mutation_ok = mutation_ok &&
            memcmp(control_text, retry_text, control_bytes) == 0;
        if (!mutation_ok)
            fprintf(stderr,
                    "FAIL spilled branch target opcode=%s label=%d\n",
                    mir_opcode_name(mutations[mutation].opcode),
                    mutations[mutation].label);
        ok = ok && mutation_ok;
        mir_stream_close(retry);
    }
    if (!ok) {
        fprintf(stderr, "FAIL spilled branch target preflight transaction\n");
        ++failures;
    }
    mir_stream_close(control);
    clear_liveness();
}

static void verify_spilled_cfg_metadata_preflight_transaction(void)
{
    struct CfgMutation {
        const char *name;
        int successor_count;
        int successor0;
        int successor1;
    };
    static const struct CfgMutation mutations[] = {
        { "wrong branch target", 2, 4, 3 },
        { "missing branch fallthrough", 1, 5, 3 },
        { "wrong branch fallthrough predecessor", 2, 5, 4 },
        { "excess branch successor count", 3, 5, 3 }
    };
    MirStream *control;
    char control_text[2048];
    char retry_text[2048];
    size_t control_bytes;
    size_t retry_bytes;
    int first_label;
    int result;
    size_t mutation;
    int ok = 1;

    setup(8, 3, 2);
    mir.insns[2].opcode = MIR_BRANCH_FALSE;
    mir.insns[2].src1 = 0;
    mir.insns[2].label = 1;
    mir.insns[3].opcode = MIR_CONST;
    mir.insns[3].dst = 1;
    mir.insns[3].immediate = 11;
    mir.insns[4].opcode = MIR_RETURN;
    mir.insns[4].src1 = 1;
    mir.insns[5].opcode = MIR_LABEL;
    mir.insns[5].label = 1;
    mir.insns[6].opcode = MIR_CONST;
    mir.insns[6].dst = 2;
    mir.insns[6].immediate = 22;
    mir.insns[7].src1 = 2;
    if (!mir_verify_and_dump()) {
        fprintf(stderr, "FAIL spilled CFG metadata verification control\n");
        ++failures;
        clear_liveness();
        return;
    }
    control = mir_stream_open();
    if (control == NULL) {
        fprintf(stderr, "FAIL spilled CFG metadata stream allocation\n");
        ++failures;
        mir_stream_close(control);
        clear_liveness();
        return;
    }
    first_label = label_id;
    mir_extrn_begin_attempt();
    result = mir_try_emit_spilled_scalar_cfg(control);
    ok = ok && result == 1 && mir_stream_size(control) > 0 &&
         !mir_spilled_cfg_uses_exact_semantic_kernel();
    mir_stream_rewind(control);
    control_bytes = mir_stream_read(
        control_text, 1, sizeof(control_text), control);
    ok = ok && control_bytes < sizeof(control_text);

    for (mutation = 0;
         mutation < sizeof(mutations) / sizeof(mutations[0]); ++mutation) {
        MirStream *retry = mir_stream_open();
        int mutation_ok = retry != NULL;

        if (!mutation_ok)
            break;
        label_id = first_label;
        mir.insns[2].successor_count = mutations[mutation].successor_count;
        mir.insns[2].successors[0] = mutations[mutation].successor0;
        mir.insns[2].successors[1] = mutations[mutation].successor1;
        mir_extrn_begin_attempt();
        result = mir_try_emit_spilled_scalar_cfg(retry);
        mutation_ok = mutation_ok && result == 0 &&
            mir_stream_tell(retry) == 0 && mir_stream_size(retry) == 0 &&
            label_id == first_label &&
            mir_spilled_cfg_emitted_frame_bytes() == 0;

        mir.insns[2].successor_count = 2;
        mir.insns[2].successors[0] = 5;
        mir.insns[2].successors[1] = 3;
        mir_extrn_begin_attempt();
        result = mir_try_emit_spilled_scalar_cfg(retry);
        mutation_ok = mutation_ok && result == 1;
        mir_stream_rewind(retry);
        retry_bytes = mir_stream_read(
            retry_text, 1, sizeof(retry_text), retry);
        mutation_ok = mutation_ok && retry_bytes < sizeof(retry_text) &&
            retry_bytes == control_bytes &&
            memcmp(retry_text, control_text, control_bytes) == 0;
        if (!mutation_ok)
            fprintf(stderr, "FAIL spilled CFG metadata %s\n",
                    mutations[mutation].name);
        ok = ok && mutation_ok;
        mir_stream_close(retry);
    }

    setup(7, 2, 2);
    mir.insns[2].opcode = MIR_JUMP;
    mir.insns[2].label = 1;
    mir.insns[3].opcode = MIR_CONST;
    mir.insns[3].dst = 1;
    mir.insns[3].immediate = 33;
    mir.insns[4].opcode = MIR_RETURN;
    mir.insns[4].src1 = 1;
    mir.insns[5].opcode = MIR_LABEL;
    mir.insns[5].label = 1;
    mir.insns[6].src1 = 0;
    if (!mir_verify_and_dump()) {
        fprintf(stderr, "FAIL spilled jump metadata verification control\n");
        ++failures;
        mir_stream_close(control);
        clear_liveness();
        return;
    }
    {
        MirStream *jump_control = mir_stream_open();
        MirStream *retry = mir_stream_open();
        char jump_control_text[2048];
        size_t jump_control_bytes = 0;
        int mutation_ok = jump_control != NULL && retry != NULL;

        if (mutation_ok) {
            label_id = first_label;
            result = mir_try_emit_spilled_scalar_cfg(jump_control);
            mutation_ok = result == 1;
            mir_stream_rewind(jump_control);
            jump_control_bytes = mir_stream_read(
                jump_control_text, 1, sizeof(jump_control_text),
                jump_control);
            mutation_ok = mutation_ok &&
                jump_control_bytes < sizeof(jump_control_text);

            label_id = first_label;
            mir.insns[2].successors[0] = 3;
            mir_extrn_begin_attempt();
            result = mir_try_emit_spilled_scalar_cfg(retry);
            mutation_ok = mutation_ok && result == 0 &&
                mir_stream_tell(retry) == 0 &&
                mir_stream_size(retry) == 0 &&
                label_id == first_label;
            mir.insns[2].successors[0] = 5;
            result = mir_try_emit_spilled_scalar_cfg(retry);
            mutation_ok = mutation_ok && result == 1;
            mir_stream_rewind(retry);
            retry_bytes = mir_stream_read(
                retry_text, 1, sizeof(retry_text), retry);
            mutation_ok = mutation_ok &&
                retry_bytes == jump_control_bytes &&
                memcmp(retry_text, jump_control_text,
                       jump_control_bytes) == 0;
        }
        mir_stream_close(jump_control);
        mir_stream_close(retry);
        if (!mutation_ok)
            fprintf(stderr, "FAIL spilled CFG metadata wrong jump target\n");
        ok = ok && mutation_ok;
    }
    if (!ok) {
        fprintf(stderr,
                "FAIL spilled CFG metadata preflight transaction\n");
        ++failures;
    }
    mir_stream_close(control);
    clear_liveness();
}

static void verify_spilled_dimension_preflight_transaction(void)
{
    int invalid_dimensions[2];
    MirStream *stream;
    int first_label;
    int saved_next_label;
    int saved_next_value;
    int result;
    int mutation;
    int ok = 1;

    setup(3, 1, 1);
    if (!mir_verify_and_dump()) {
        fprintf(stderr, "FAIL spilled dimension verification control\n");
        ++failures;
        clear_liveness();
        return;
    }
    stream = mir_stream_open();
    if (stream == NULL) {
        fprintf(stderr, "FAIL spilled dimension stream allocation\n");
        ++failures;
        clear_liveness();
        return;
    }
    first_label = label_id;
    saved_next_label = mir.next_label;
    saved_next_value = mir.next_value;
    invalid_dimensions[0] = mir.capacity + 1;
    invalid_dimensions[1] = INT_MAX;

    for (mutation = 0; mutation < 2; ++mutation) {
        mir.next_label = invalid_dimensions[mutation];
        result = mir_try_emit_spilled_scalar_cfg(stream);
        ok = ok && result == 0 &&
             mir_stream_tell(stream) == 0 && mir_stream_size(stream) == 0 &&
             label_id == first_label;
        mir.next_label = saved_next_label;

        mir.next_value = invalid_dimensions[mutation];
        result = mir_try_emit_spilled_scalar_cfg(stream);
        ok = ok && result == 0 &&
             mir_stream_tell(stream) == 0 && mir_stream_size(stream) == 0 &&
             label_id == first_label;
        mir.next_value = saved_next_value;
    }

    result = mir_try_emit_spilled_scalar_cfg(stream);
    ok = ok && result == 1 && mir_stream_size(stream) > 0;
    if (!ok) {
        fprintf(stderr, "FAIL spilled dimension preflight transaction\n");
        ++failures;
    }
    mir_stream_close(stream);
    clear_liveness();
}

static void verify_spilled_structural_preflight(void)
{
    struct Sym *callee;
    MirStream *control;
    MirStream *retry;
    char control_text[2048];
    char retry_text[2048];
    size_t control_bytes;
    size_t retry_bytes;
    int first_label;
    int saved_capacity;
    int result;
    int ok = 1;

    setup(6, 3, 1);
    mir.insns[2].opcode = MIR_CONST;
    mir.insns[2].dst = 1;
    mir.insns[3].opcode = MIR_BINARY;
    mir.insns[3].dst = 2;
    mir.insns[3].src1 = 0;
    mir.insns[3].src2 = 1;
    mir.insns[3].immediate = '+';
    mir.insns[3].secondary_offset = TYPE_INT;
    mir.insns[5].src1 = 2;
    expect_spilled_candidate("structural valid control", 1);

    mir.insns[2].dst = 0;
    expect_spilled_candidate("duplicate definition rejection", 0);

    mir.insns[2].dst = 1;
    mir.insns[2].opcode = MIR_NOP;
    mir.insns[2].dst = -1;
    expect_spilled_candidate("undefined value rejection", 0);

    mir.insns[2].opcode = MIR_CONST;
    mir.insns[2].dst = 1;
    mir.insns[3].src1 = 2;
    expect_spilled_candidate("self use rejection", 0);

    setup(3, 1, 1);
    mir.next_call_id = -1;
    expect_spilled_candidate("negative call dimension rejection", 0);

    mir.next_call_id = mir.capacity + 1;
    expect_spilled_candidate("oversized call dimension rejection", 0);

    setup(3, 1, 1);
    saved_capacity = mir.capacity;
    mir.capacity = INT_MAX;
    mir.next_value = INT_MAX;
    expect_spilled_candidate("capacity-independent value bound", 0);
    mir.next_value = 1;
    mir.next_label = INT_MAX;
    expect_spilled_candidate("capacity-independent label bound", 0);
    mir.next_label = 1;
    mir.next_call_id = INT_MAX;
    expect_spilled_candidate("capacity-independent call bound", 0);
    mir.capacity = saved_capacity;

    setup(5, 2, 1);
    mir.insns[2].opcode = MIR_CALL;
    mir.insns[2].dst = 1;
    mir.insns[2].secondary_offset = 0;
    strcpy(mir.insns[2].name, "verify_spilled_call");
    mir.insns[4].src1 = 1;
    mir.next_call_id = 1;
    expect_spilled_candidate("call metadata valid control", 1);

    mir.insns[2].secondary_offset = 1;
    expect_spilled_candidate("out of range call ID rejection", 0);

    setup(5, 3, 1);
    mir.insns[1].opcode = MIR_CALL;
    mir.insns[1].dst = 0;
    mir.insns[1].secondary_offset = 0;
    strcpy(mir.insns[1].name, "verify_spilled_call_a");
    mir.insns[2].opcode = MIR_CALL;
    mir.insns[2].dst = 1;
    mir.insns[2].secondary_offset = 1;
    strcpy(mir.insns[2].name, "verify_spilled_call_b");
    mir.insns[3].opcode = MIR_BINARY;
    mir.insns[3].dst = 2;
    mir.insns[3].src1 = 0;
    mir.insns[3].src2 = 1;
    mir.insns[3].immediate = '+';
    mir.insns[3].secondary_offset = TYPE_INT;
    mir.insns[4].src1 = 2;
    mir.next_call_id = 2;
    expect_spilled_candidate("unique call IDs valid control", 1);

    mir.insns[2].secondary_offset = 0;
    expect_spilled_candidate("duplicate call ID rejection", 0);

    callee = add_global("verify_spilled_arg", TYPE_INT, SC_FUNC);
    callee->has_proto = 1;
    callee->proto_nargs = 1;
    callee->proto_types[0] = TYPE_INT;
    setup(5, 2, 1);
    mir.insns[2].opcode = MIR_ARG;
    mir.insns[2].src1 = 0;
    mir.insns[2].immediate = 0;
    mir.insns[2].secondary_offset = 0;
    mir.insns[3].opcode = MIR_CALL;
    mir.insns[3].dst = 1;
    mir.insns[3].secondary_offset = 0;
    strcpy(mir.insns[3].name, "verify_spilled_arg");
    mir.insns[4].src1 = 1;
    mir.next_call_id = 1;
    expect_spilled_candidate("argument metadata valid control", 1);

    mir.insns[3].src1 = 0;
    expect_spilled_candidate("direct call source rejection", 0);

    mir.insns[3].src1 = -1;
    mir.insns[2].type = TYPE_LONG;
    expect_spilled_candidate("argument ABI type rejection", 0);

    mir.insns[2].type = TYPE_INT;
    mir.insns[1].type = TYPE_LONG;
    expect_spilled_candidate("argument source type rejection", 0);

    mir.insns[1].type = TYPE_INT;
    mir.insns[2].opcode = MIR_NOP;
    mir.insns[2].src1 = -1;
    expect_spilled_candidate("missing prototype argument rejection", 0);

    mir.insns[2].opcode = MIR_ARG;
    mir.insns[2].src1 = 0;
    callee->storage = SC_GLOBAL;
    expect_spilled_candidate("non-function callee rejection", 0);

    callee->storage = SC_FUNC;
    mir.insns[3].type = TYPE_CHAR;
    expect_spilled_candidate("call return ABI rejection", 0);

    mir.insns[3].type = TYPE_INT;
    mir.insns[2].secondary_offset = 1;
    expect_spilled_candidate("out of range argument ID rejection", 0);

    mir.insns[2].secondary_offset = 0;
    mir.insns[2].immediate = 1;
    expect_spilled_candidate("noncontiguous argument rejection", 0);

    mir.insns[2].immediate = 0;
    memset(mir.insns[3].name, 'x', sizeof(mir.insns[3].name));
    expect_spilled_candidate("unterminated call name rejection", 0);

    setup(6, 2, 1);
    mir.insns[2].opcode = MIR_ARG;
    mir.insns[2].src1 = 0;
    mir.insns[2].immediate = 0;
    mir.insns[2].secondary_offset = 0;
    mir.insns[3].opcode = MIR_ARG;
    mir.insns[3].src1 = 0;
    mir.insns[3].immediate = 0;
    mir.insns[3].secondary_offset = 0;
    mir.insns[4].opcode = MIR_CALL;
    mir.insns[4].dst = 1;
    mir.insns[4].secondary_offset = 0;
    strcpy(mir.insns[4].name, "verify_spilled_duplicate_arg");
    mir.insns[5].src1 = 1;
    mir.next_call_id = 1;
    expect_spilled_candidate("duplicate argument rejection", 0);

    setup(11, 4, 4);
    mir.insns[2].opcode = MIR_CONST;
    mir.insns[2].dst = 2;
    mir.insns[3].opcode = MIR_BRANCH_FALSE;
    mir.insns[3].src1 = 0;
    mir.insns[3].label = 2;
    mir.insns[4].opcode = MIR_LABEL;
    mir.insns[4].label = 1;
    mir.insns[5].opcode = MIR_CONST;
    mir.insns[5].dst = 1;
    mir.insns[6].opcode = MIR_JUMP;
    mir.insns[6].label = 3;
    mir.insns[7].opcode = MIR_LABEL;
    mir.insns[7].label = 2;
    mir.insns[8].opcode = MIR_LABEL;
    mir.insns[8].label = 3;
    mir.insns[9].opcode = MIR_PHI;
    mir.insns[9].dst = 3;
    mir.insns[9].src1 = 1;
    mir.insns[9].src2 = 2;
    mir.insns[9].phi_pred1 = 1;
    mir.insns[9].phi_pred2 = 2;
    mir.insns[10].src1 = 3;
    expect_spilled_candidate("PHI metadata valid control", 1);

    mir.insns[9].phi_pred1 = 0;
    expect_spilled_candidate("non-predecessor PHI label rejection", 0);

    mir.insns[9].phi_pred1 = 1;
    mir.insns[9].src1 = 2;
    mir.insns[9].src2 = 1;
    expect_spilled_candidate("non-dominating PHI source rejection", 0);

    setup(3, 1, 1);
    mir.local_bytes = 2;
    mir.object_count = 1;
    memset(&mir.objects[0], 0, sizeof(mir.objects[0]));
    mir.objects[0].storage = SC_LOCAL;
    mir.objects[0].type = TYPE_INT;
    mir.objects[0].offset = INT_MAX;
    strcpy(mir.objects[0].name, "verify_spilled_offset");
    mir.insns[1].opcode = MIR_LOAD;
    mir.insns[1].object = 0;
    mir.insns[1].immediate = 1;
    strcpy(mir.insns[1].name, mir.objects[0].name);
    expect_spilled_candidate("overflowing object offset rejection", 0);

    setup(6, 3, 1);
    mir.insns[2].opcode = MIR_CONST;
    mir.insns[2].dst = 1;
    mir.insns[3].opcode = MIR_BINARY;
    mir.insns[3].dst = 2;
    mir.insns[3].src1 = 0;
    mir.insns[3].src2 = 1;
    mir.insns[3].immediate = '+';
    mir.insns[3].secondary_offset = TYPE_INT;
    mir.insns[5].src1 = 2;
    prepare_test_cfg_metadata();
    control = mir_stream_open();
    retry = mir_stream_open();
    if (control == NULL || retry == NULL) {
        fprintf(stderr, "FAIL spilled structural stream allocation\n");
        ++failures;
        mir_stream_close(control);
        mir_stream_close(retry);
        clear_liveness();
        return;
    }
    first_label = label_id;
    mir_extrn_begin_attempt();
    result = mir_try_emit_spilled_scalar_cfg(control);
    ok = ok && result == 1 && mir_stream_size(control) > 0;
    mir_stream_rewind(control);
    control_bytes = mir_stream_read(
        control_text, 1, sizeof(control_text), control);
    ok = ok && control_bytes < sizeof(control_text);

    mir.insns[2].opcode = MIR_NOP;
    mir.insns[2].dst = -1;
    label_id = first_label;
    mir_invalidate_use_cache();
    mir_extrn_begin_attempt();
    result = mir_try_emit_spilled_scalar_cfg(retry);
    ok = ok && result == 0 &&
         mir_stream_tell(retry) == 0 && mir_stream_size(retry) == 0 &&
         label_id == first_label &&
         mir_spilled_cfg_emitted_frame_bytes() == 0;

    mir.insns[2].opcode = MIR_CONST;
    mir.insns[2].dst = 1;
    mir_invalidate_use_cache();
    mir_extrn_begin_attempt();
    result = mir_try_emit_spilled_scalar_cfg(retry);
    ok = ok && result == 1;
    mir_stream_rewind(retry);
    retry_bytes = mir_stream_read(
        retry_text, 1, sizeof(retry_text), retry);
    ok = ok && retry_bytes < sizeof(retry_text) &&
         retry_bytes == control_bytes &&
         memcmp(retry_text, control_text, control_bytes) == 0;
    if (!ok) {
        fprintf(stderr, "FAIL spilled structural preflight transaction\n");
        ++failures;
    }
    mir_stream_close(control);
    mir_stream_close(retry);
    clear_liveness();
}

static void verify_spilled_declared_metadata_preflight(void)
{
    int control_label;

    setup(3, 1, 1);
    expect_spilled_candidate("declared metadata control", 1);
    control_label = label_id;

    mir_reserve_declared(0);
    mir.declared_count = -1;
    expect_spilled_candidate_transaction_rejection(
        "negative declared count",
        control_label);
    mir.declared_count = mir.declared_capacity + 1;
    expect_spilled_candidate_transaction_rejection(
        "oversized declared count",
        control_label);
    mir.declared_count = INT_MAX;
    expect_spilled_candidate_transaction_rejection(
        "extreme declared count",
        control_label);
    mir_reserve_declared(0);
    mir.declared_count = 1;
    memset(mir.declared_names[0], 'n', sizeof(mir.declared_names[0]));
    expect_spilled_candidate_transaction_rejection(
        "unterminated declared name",
        control_label);
    memset(mir.declared_names[0], 0, sizeof(mir.declared_names[0]));
    memset(mir.declared_link_names[0],
           'l',
           sizeof(mir.declared_link_names[0]));
    expect_spilled_candidate_transaction_rejection(
        "unterminated declared link name",
        control_label);
    memset(mir.declared_link_names[0],
           0,
           sizeof(mir.declared_link_names[0]));
    memset(mir.declared_runtime_stride_names[0],
           'r',
           sizeof(mir.declared_runtime_stride_names[0]));
    expect_spilled_candidate_transaction_rejection(
        "unterminated declared runtime stride name",
        control_label);

    setup(3, 1, 1);
    expect_spilled_candidate("declared metadata valid retry", 1);
}

static void verify_spilled_widened_call_argument_preflight(void)
{
    struct Sym *callee;
    MirStream *control;
    MirStream *retry;
    char control_text[4096];
    char retry_text[4096];
    size_t control_bytes;
    size_t retry_bytes;
    int control_label;
    int result;

    callee = add_global("verify_spilled_widened_arg", TYPE_INT, SC_FUNC);
    callee->has_proto = 1;
    callee->proto_nargs = 1;
    callee->proto_types[0] = TYPE_LONG;
    setup(5, 2, 1);
    mir.insns[2].opcode = MIR_ARG;
    mir.insns[2].src1 = 0;
    mir.insns[2].type = TYPE_LONG;
    mir.insns[3].opcode = MIR_CALL;
    mir.insns[3].dst = 1;
    strcpy(mir.insns[3].name, callee->name);
    mir.insns[4].src1 = 1;
    mir.next_call_id = 1;
    expect_spilled_candidate("narrow source widened call argument control", 1);
    control_label = label_id;

    mir.insns[1].type = TYPE_FLOAT;
    expect_spilled_candidate_transaction_rejection(
        "float source cannot supply integer wide argument",
        control_label);
    mir.insns[1].type = TYPE_LONG;
    mir.insns[2].type = TYPE_INT;
    callee->proto_types[0] = TYPE_INT;
    expect_spilled_candidate_transaction_rejection(
        "wide source cannot supply narrow argument",
        control_label);
    mir.insns[1].type = TYPE_INT;
    mir.insns[2].type = TYPE_LONG;
    callee->proto_types[0] = TYPE_LONG;
    expect_spilled_candidate("narrow source widened call argument retry", 1);

    callee->proto_types[0] = TYPE_BOOL;
    setup(5, 2, 1);
    mir.insns[1].type = 0;
    mir.insns[2].opcode = MIR_ARG;
    mir.insns[2].src1 = 0;
    mir.insns[2].type = TYPE_BOOL;
    mir.insns[3].opcode = MIR_CALL;
    mir.insns[3].dst = 1;
    strcpy(mir.insns[3].name, callee->name);
    mir.insns[4].src1 = 1;
    mir.next_call_id = 1;
    prepare_test_cfg_metadata();
    control = mir_stream_open();
    retry = mir_stream_open();
    if (control == NULL || retry == NULL) {
        fprintf(stderr,
                "FAIL spilled implicit-word argument stream allocation\n");
        ++failures;
        mir_stream_close(control);
        mir_stream_close(retry);
        clear_liveness();
        return;
    }
    control_label = label_id;
    mir_extrn_begin_attempt();
    result = mir_try_emit_spilled_scalar_cfg(control);
    if (result != 1 || mir_stream_size(control) == 0) {
        fprintf(stderr,
                "FAIL spilled implicit-word boolean argument control\n");
        ++failures;
    }
    mir_stream_rewind(control);
    control_bytes = mir_stream_read(
        control_text, 1, sizeof(control_text), control);

    mir.insns[1].type = TYPE_LONG;
    label_id = control_label;
    mir_invalidate_use_cache();
    mir_extrn_begin_attempt();
    result = mir_try_emit_spilled_scalar_cfg(retry);
    if (result != 0 ||
        mir_stream_tell(retry) != 0 ||
        mir_stream_size(retry) != 0 ||
        label_id != control_label ||
        mir_spilled_cfg_emitted_frame_bytes() != 0) {
        fprintf(stderr,
                "FAIL spilled wide boolean argument transaction\n");
        ++failures;
    }

    mir.insns[1].type = 0;
    mir_invalidate_use_cache();
    mir_extrn_begin_attempt();
    result = mir_try_emit_spilled_scalar_cfg(retry);
    mir_stream_rewind(retry);
    retry_bytes = mir_stream_read(
        retry_text, 1, sizeof(retry_text), retry);
    if (result != 1 ||
        control_bytes >= sizeof(control_text) ||
        retry_bytes >= sizeof(retry_text) ||
        retry_bytes != control_bytes ||
        memcmp(retry_text, control_text, control_bytes) != 0) {
        fprintf(stderr,
                "FAIL spilled implicit-word boolean argument retry\n");
        ++failures;
    }
    mir_stream_close(control);
    mir_stream_close(retry);
    clear_liveness();
}

static void verify_spilled_aggregate_call_preflight(void)
{
    struct Sym *callee;
    int control_label;
    int struct_id;
    int struct_type;

    struct_id = add_struct_def("verify_spilled_aggregate_argument", 1, 0);
    struct_defs[struct_id - 1].size = 4;
    struct_type = make_struct_type(struct_id);
    callee = add_global("spilled_aggregate_target", struct_type, SC_FUNC);
    callee->has_proto = 1;
    callee->proto_nargs = 2;
    callee->proto_types[0] = struct_type;
    callee->proto_types[1] = TYPE_INT;

    setup(7, 3, 1);
    mir.return_type = TYPE_VOID;
    mir.local_bytes = 4;
    mir.aggregate_temp_bytes = 4;
    mir.object_count = 1;
    mir.objects[0].type = struct_type;
    mir.objects[0].storage = SC_LOCAL;
    mir.objects[0].offset = -4;
    strcpy(mir.objects[0].name, "aggregate_argument");
    mir.insns[1].opcode = MIR_ADDRESS;
    mir.insns[1].dst = 0;
    mir.insns[1].type = type_add_ptr(struct_type);
    mir.insns[1].object = 0;
    strcpy(mir.insns[1].name, mir.objects[0].name);
    mir.insns[2].opcode = MIR_ARG;
    mir.insns[2].src1 = 0;
    mir.insns[2].type = struct_type;
    mir.insns[3].opcode = MIR_CONST;
    mir.insns[3].dst = 1;
    mir.insns[3].type = TYPE_INT;
    mir.insns[3].immediate = 7;
    mir.insns[4].opcode = MIR_ARG;
    mir.insns[4].src1 = 1;
    mir.insns[4].type = TYPE_INT;
    mir.insns[4].immediate = 1;
    mir.insns[5].opcode = MIR_CALL_AGGREGATE;
    mir.insns[5].dst = 2;
    mir.insns[5].type = type_add_ptr(struct_type);
    mir.insns[5].immediate = -8;
    mir.insns[5].memory_size = 4;
    strcpy(mir.insns[5].name, callee->name);
    mir.insns[6].src1 = -1;
    mir.next_call_id = 1;
    expect_spilled_candidate("aggregate direct call control", 1);
    control_label = label_id;

    mir.insns[4].opcode = MIR_NOP;
    mir.insns[4].src1 = -1;
    expect_spilled_candidate_transaction_rejection(
        "aggregate call missing argument",
        control_label);
    mir.insns[4].opcode = MIR_ARG;
    mir.insns[4].src1 = 1;
    mir.insns[3].type = TYPE_LONG;
    mir.insns[4].type = TYPE_LONG;
    expect_spilled_candidate_transaction_rejection(
        "aggregate fixed parameter type mismatch",
        control_label);
    mir.insns[4].type = TYPE_INT;
    expect_spilled_candidate_transaction_rejection(
        "aggregate int argument rejects long source",
        control_label);
    mir.insns[3].type = TYPE_FLOAT;
    expect_spilled_candidate_transaction_rejection(
        "aggregate int argument rejects float source",
        control_label);
    mir.insns[3].type = TYPE_INT;
    expect_spilled_candidate("aggregate direct call valid retry", 1);
}

static void verify_spilled_vla_size_preflight_transaction(void)
{
    static const int wide_offsets[] = { -130, -129, 127, 128 };
    MirStream *control;
    MirStream *retry;
    char control_text[2048];
    char retry_text[2048];
    size_t control_bytes;
    size_t retry_bytes;
    int first_label;
    int result;
    int index;
    int ok = 1;

    setup(4, 2, 1);
    mir.insns[2].opcode = MIR_VLA_SIZE;
    mir.insns[2].dst = 1;
    mir.insns[2].immediate = -2;
    mir.insns[3].src1 = 1;
    if (!mir_verify_and_dump()) {
        fprintf(stderr, "FAIL spilled VLA-size verification control\n");
        ++failures;
        clear_liveness();
        return;
    }
    control = mir_stream_open();
    retry = mir_stream_open();
    if (control == NULL || retry == NULL) {
        fprintf(stderr, "FAIL spilled VLA-size stream allocation\n");
        ++failures;
        mir_stream_close(control);
        mir_stream_close(retry);
        clear_liveness();
        return;
    }
    first_label = label_id;
    mir_extrn_begin_attempt();
    result = mir_try_emit_spilled_scalar_cfg(control);
    ok = ok && result == 1 && mir_stream_size(control) > 0 &&
         !mir_spilled_cfg_uses_exact_semantic_kernel();
    mir_stream_rewind(control);
    control_bytes = mir_stream_read(
        control_text, 1, sizeof(control_text), control);
    ok = ok && control_bytes < sizeof(control_text);

    for (index = 0;
         index < (int)(sizeof(wide_offsets) / sizeof(wide_offsets[0]));
         ++index) {
        MirStream *wide = mir_stream_open();
        if (wide == NULL)
            fatal("cannot allocate VLA-size offset test stream");
        label_id = first_label;
        mir.insns[2].immediate = wide_offsets[index];
        mir_extrn_begin_attempt();
        result = mir_try_emit_spilled_scalar_cfg(wide);
        ok = ok && result == 1 && mir_stream_size(wide) > 0;
        mir_stream_close(wide);
    }

    label_id = first_label;
    mir.insns[2].opcode = MIR_VA_START;
    mir.insns[2].immediate = 127;
    mir_extrn_begin_attempt();
    result = mir_try_emit_spilled_scalar_cfg(retry);
    ok = ok && result == 0 &&
         mir_stream_tell(retry) == 0 && mir_stream_size(retry) == 0 &&
         label_id == first_label &&
         mir_spilled_cfg_emitted_frame_bytes() == 0;

    mir.insns[2].opcode = MIR_VLA_SIZE;
    mir.insns[2].immediate = -2;
    mir_extrn_begin_attempt();
    result = mir_try_emit_spilled_scalar_cfg(retry);
    ok = ok && result == 1;
    mir_stream_rewind(retry);
    retry_bytes = mir_stream_read(
        retry_text, 1, sizeof(retry_text), retry);
    ok = ok && retry_bytes < sizeof(retry_text) &&
         retry_bytes == control_bytes &&
         memcmp(retry_text, control_text, control_bytes) == 0;
    if (!ok) {
        fprintf(stderr, "FAIL spilled VLA-size preflight transaction\n");
        ++failures;
    }
    mir_stream_close(control);
    mir_stream_close(retry);
    clear_liveness();
}

static void verify_spilled_frame_offset_exact_rejection(void)
{
    MirStream *control;
    MirStream *retry;
    char control_text[2048];
    char retry_text[2048];
    char report[256];
    size_t control_bytes;
    size_t retry_bytes;
    int first_label;
    int result;
    long prefix_end;
    int ok = 1;

    setup(4, 2, 1);
    mir.local_bytes = 2;
    mir.insns[2].opcode = MIR_VLA_SIZE;
    mir.insns[2].dst = 1;
    mir.insns[2].immediate = -2;
    mir.insns[3].src1 = 1;
    if (!mir_verify_and_dump()) {
        fprintf(stderr, "FAIL spilled frame-offset exact verification control\n");
        ++failures;
        clear_liveness();
        return;
    }
    control = mir_stream_open();
    retry = mir_stream_open();
    if (control == NULL || retry == NULL) {
        fprintf(stderr, "FAIL spilled frame-offset exact stream allocation\n");
        ++failures;
        mir_stream_close(retry);
        mir_stream_close(control);
        clear_liveness();
        return;
    }
    first_label = label_id;
    mir_extrn_begin_attempt();
    result = mir_try_emit_spilled_scalar_cfg(control);
    ok = ok && result == 1 && mir_stream_size(control) > 0 &&
         !mir_spilled_cfg_uses_exact_semantic_kernel();
    mir_stream_rewind(control);
    control_bytes = mir_stream_read(
        control_text, 1, sizeof(control_text), control);
    ok = ok && control_bytes < sizeof(control_text);

    mir_stream_puts("; preserved prefix\n", retry);
    prefix_end = mir_stream_tell(retry);
    mir.insns[2].opcode = MIR_VA_START;
    mir.insns[2].immediate = 127;
    mir_invalidate_use_cache();
    label_id = first_label;
    result = try_spilled_scalar_cfg_with_report(retry, report, sizeof(report));
    ok = ok && result == 0;
    ok = ok && mir_stream_tell(retry) == prefix_end;
    ok = ok && mir_stream_size(retry) == prefix_end;
    ok = ok && label_id == first_label;
    ok = ok && mir_spilled_cfg_emitted_frame_bytes() == 0;
    ok = ok && spilled_report_mentions_reason(report, "frame-offset");

    mir.insns[2].opcode = MIR_VLA_SIZE;
    mir.insns[2].immediate = -2;
    mir_invalidate_use_cache();
    mir_extrn_begin_attempt();
    result = mir_try_emit_spilled_scalar_cfg(retry);
    ok = ok && result == 1;
    ok = ok && mir_stream_seek(retry, prefix_end, SEEK_SET) == 0;
    retry_bytes = mir_stream_read(
        retry_text, 1, sizeof(retry_text), retry);
    ok = ok && retry_bytes < sizeof(retry_text);
    ok = ok && control_bytes == retry_bytes;
    ok = ok && memcmp(control_text, retry_text, control_bytes) == 0;
    if (!ok) {
        fprintf(stderr, "FAIL spilled frame-offset exact rejection\n");
        ++failures;
    }
    mir_stream_close(retry);
    mir_stream_close(control);
    clear_liveness();
}

static void verify_immediate_phi_return_forwarding(void)
{
    setup(11, 4, 4);
    mir.insns[2].opcode = MIR_CONST;
    mir.insns[2].dst = 2;
    mir.insns[3].opcode = MIR_BRANCH_FALSE;
    mir.insns[3].src1 = 0;
    mir.insns[3].label = 2;
    mir.insns[4].opcode = MIR_LABEL;
    mir.insns[4].label = 1;
    mir.insns[5].opcode = MIR_CONST;
    mir.insns[5].dst = 1;
    mir.insns[6].opcode = MIR_JUMP;
    mir.insns[6].label = 3;
    mir.insns[7].opcode = MIR_LABEL;
    mir.insns[7].label = 2;
    mir.insns[8].opcode = MIR_LABEL;
    mir.insns[8].label = 3;
    mir.insns[9].opcode = MIR_PHI;
    mir.insns[9].dst = 3;
    mir.insns[9].src1 = 1;
    mir.insns[9].src2 = 2;
    mir.insns[9].phi_pred1 = 1;
    mir.insns[9].phi_pred2 = 2;
    mir.insns[10].src1 = 3;
    if (!mir_verify_and_dump()) {
        fprintf(stderr, "FAIL immediate PHI return control\n");
        ++failures;
        clear_liveness();
        return;
    }
    mir_reset_phi_return_forwarding_count();
    mir_forward_immediate_phi_returns();
    if (mir_phi_return_forwarding_count_value() != 1 ||
        mir.insns[6].opcode != MIR_RETURN ||
        mir.insns[6].src1 != 1 ||
        mir.insns[8].opcode != MIR_RETURN ||
        mir.insns[8].src1 != 2 ||
        mir.insns[9].opcode != MIR_LABEL ||
        !mir_verify_and_dump()) {
        fprintf(stderr, "FAIL immediate PHI return forwarding\n");
        ++failures;
    }
    clear_liveness();
}

static void verify_common_expression_elimination(void)
{
    struct Sym *mutable_global;
    int ok = 1;

    setup(5, 3, 1);
    mir.insns[1].opcode = MIR_ADDRESS;
    mir.insns[1].type = TYPE_INT | TYPE_PTR;
    strcpy(mir.insns[1].name, "verify_address");
    mir.insns[2].opcode = MIR_ADDRESS;
    mir.insns[2].dst = 1;
    mir.insns[2].type = TYPE_INT | TYPE_PTR;
    strcpy(mir.insns[2].name, "verify_address");
    mir.insns[3].opcode = MIR_BINARY;
    mir.insns[3].dst = 2;
    mir.insns[3].src1 = 0;
    mir.insns[3].src2 = 1;
    mir.insns[3].immediate = '+';
    mir.insns[3].secondary_offset = TYPE_INT;
    mir.insns[4].src1 = 2;
    ok = ok && mir_eliminate_common_block_expressions() == 1;
    ok = ok && mir_common_block_expression_elimination_count() == 1;
    ok = ok && mir.insns[2].opcode == MIR_NOP;
    ok = ok && mir.insns[3].src1 == 0 && mir.insns[3].src2 == 0;

    setup(5, 3, 1);
    mir.insns[1].opcode = MIR_ADDRESS;
    mir.insns[1].type = TYPE_INT | TYPE_PTR;
    strcpy(mir.insns[1].name, "verify_address");
    mir.insns[2].opcode = MIR_ADDRESS;
    mir.insns[2].dst = 1;
    mir.insns[2].type = TYPE_INT | TYPE_PTR;
    strcpy(mir.insns[2].name, "verify_address");
    mir.insns[3].opcode = MIR_BINARY;
    mir.insns[3].dst = 2;
    mir.insns[3].src1 = 0;
    mir.insns[3].src2 = 1;
    mir.insns[3].immediate = '+';
    mir.insns[3].secondary_offset = TYPE_INT;
    mir.insns[4].src1 = 2;
    ok = ok && mir_eliminate_common_region_expressions() == 1;
    ok = ok && mir.insns[2].opcode == MIR_NOP;
    ok = ok && mir.insns[3].src1 == 0 && mir.insns[3].src2 == 0;

    mutable_global =
        add_global("verify_mutable_global", TYPE_INT, SC_GLOBAL);
    mutable_global->is_static = 0;
    setup(7, 3, 2);
    mir.object_count = 1;
    memset(&mir.objects[0], 0, sizeof(mir.objects[0]));
    strcpy(mir.objects[0].name, mutable_global->name);
    mir.objects[0].type = TYPE_INT;
    mir.objects[0].storage = SC_GLOBAL;
    mir.insns[1].opcode = MIR_JUMP;
    mir.insns[1].dst = -1;
    mir.insns[1].label = 1;
    mir.insns[2].opcode = MIR_LABEL;
    mir.insns[2].label = 1;
    mir.insns[3].opcode = MIR_LOAD;
    mir.insns[3].dst = 0;
    mir.insns[3].object = 0;
    strcpy(mir.insns[3].name, mutable_global->name);
    mir.insns[4].opcode = MIR_LOAD;
    mir.insns[4].dst = 1;
    mir.insns[4].object = 0;
    strcpy(mir.insns[4].name, mutable_global->name);
    mir.insns[5].opcode = MIR_BINARY;
    mir.insns[5].dst = 2;
    mir.insns[5].src1 = 0;
    mir.insns[5].src2 = 1;
    mir.insns[5].immediate = '+';
    mir.insns[5].secondary_offset = TYPE_INT;
    mir.insns[6].src1 = 2;
    ok = ok && mir_verify_and_dump();
    ok = ok && mir_eliminate_common_block_expressions() == 0;
    ok = ok && mir.insns[3].opcode == MIR_LOAD;
    ok = ok && mir.insns[4].opcode == MIR_LOAD;
    if (!ok) {
        fprintf(stderr, "FAIL common expression elimination contracts\n");
        ++failures;
    }
    clear_liveness();
}

static void verify_repeated_index_addresses(void)
{
    struct Sym *rows = add_global("index_cse_rows", TYPE_INT, SC_GLOBAL);
    struct Sym *indices = add_global("index_cse_indices", TYPE_INT, SC_GLOBAL);
    int pointer = type_add_ptr(TYPE_INT);
    int test;

    rows->is_static = indices->is_static = 1;
    rows->is_array = indices->is_array = 1;
    for (test = 0; test < 7; ++test) {
        int chain;
        setup(20, 18, 1);
        mir.object_count = 1;
        memset(&mir.objects[0], 0, sizeof(mir.objects[0]));
        strcpy(mir.objects[0].name, "index_cse_param");
        mir.objects[0].storage = SC_PARAM;
        mir.objects[0].type = TYPE_INT;
        for (chain = 0; chain < 2; ++chain) {
            int i = 2 + chain * 8;
            int v = 1 + chain * 7;
            memory_proof_instruction(i, MIR_ADDRESS, v, -1, -1, pointer, 0);
            strcpy(mir.insns[i].name, rows->name);
            memory_proof_instruction(i + 1, MIR_LOAD, v + 1, -1, -1, TYPE_INT, 0);
            mir.insns[i + 1].object = 0;
            strcpy(mir.insns[i + 1].name, "index_cse_param");
            memory_proof_instruction(i + 2, MIR_INDEX_ADDRESS, v + 2, v,
                                     v + 1, pointer, 144);
            memory_proof_instruction(i + 3, MIR_ADDRESS, v + 3, -1, -1, pointer, 0);
            strcpy(mir.insns[i + 3].name, indices->name);
            memory_proof_instruction(i + 4, MIR_INDEX_ADDRESS, v + 4, v + 3,
                                     v + 1, pointer, 2);
            memory_proof_instruction(i + 5, MIR_LOAD_INDIRECT, v + 5,
                                     v + 4, -1, TYPE_INT, 0);
            mir.insns[i + 5].memory_size = 2;
            memory_proof_instruction(i + 6, MIR_INDEX_ADDRESS, v + 6,
                                     v + 2, v + 5, pointer, 3);
            memory_proof_instruction(i + 7, MIR_STORE_INDIRECT, -1,
                                     v + 6, 0, TYPE_VOID, 0);
            mir.insns[i + 7].memory_size = 2;
        }
        if (test == 1)
            mir.insns[9].src1 = 5; /* store to the index array */
        if (test == 2)
            mir.insns[9].src1 = 0; /* unknown store destination */
        if (test == 3)
            mir.insns[7].memory_flags = MIR_MEMORY_FLAG_VOLATILE;
        if (test == 4)
            mir.insns[9].opcode = MIR_OPAQUE;
        if (test == 5)
            memory_proof_instruction(9, MIR_CALL, -1, -1, -1, TYPE_VOID, 0);
        if (test == 6) {
            memory_proof_instruction(9, MIR_STORE, -1, 0, -1, TYPE_INT, 0);
            mir.insns[9].object = 0;
            strcpy(mir.insns[9].name, "index_cse_param");
        }
        mir_invalidate_use_cache();
        mir_eliminate_repeated_index_addresses();
        if ((test == 0 && (mir.insns[16].opcode != MIR_NOP ||
                           mir.insns[17].src1 != 7)) ||
            (test != 0 && (mir.insns[16].opcode != MIR_INDEX_ADDRESS ||
                           mir.insns[17].src1 != 14))) {
            fprintf(stderr, "FAIL repeated index address case %d\n", test);
            ++failures;
        }
        clear_liveness();
    }
}

static void verify_factored_word_multiply(void)
{
    MirStream *stream;
    char output[256] = {0};

    setup(3, 1, 1);
    stream = mir_stream_open();
    if (stream == NULL)
        fatal("cannot open MIR multiplication test stream");
    mir_emit_mul_hl_const(stream, 1152UL);
    mir_emit_mul_hl_const(stream, 2304UL);
    mir_stream_rewind(stream);
    (void)mir_stream_read(output, 1, sizeof(output) - 1, stream);
    if (!mir_mul_const_fast_path_eligible(1152UL, 0) ||
        !mir_mul_const_fast_path_eligible(2304UL, 0) ||
        strstr(output, "__mulu") != NULL ||
        strstr(output, "\tsrl h\n\trr l\n\tld h,l\n\tld l,0\n\trr l\n") == NULL ||
        strstr(output, "\tld h,l\n\tld l,0\n") == NULL) {
        fprintf(stderr, "FAIL factored word multiplication:\n%s", output);
        ++failures;
    }
    mir_stream_close(stream);
    clear_liveness();
}

static void verify_scalar_dag_emission(void)
{
    MirStream *stream;
    char output[256];
    int saved_stack_check = opt_stack_check;

    setup(3, 1, 1);
    if (!mir_verify_and_dump()) {
        fprintf(stderr, "FAIL scalar DAG verification control\n");
        ++failures;
        clear_liveness();
        return;
    }
    stream = mir_stream_open();
    if (stream == NULL) {
        fprintf(stderr, "FAIL scalar DAG stream allocation\n");
        ++failures;
        clear_liveness();
        return;
    }
    opt_stack_check = 0;
    memset(output, 0, sizeof(output));
    if (!mir_try_emit_scalar_dag(stream)) {
        fprintf(stderr, "FAIL scalar DAG constant-return emission\n");
        ++failures;
    } else {
        mir_stream_rewind(stream);
        (void)mir_stream_read(
            output, 1, sizeof(output) - 1, stream);
        if (strstr(output,
                "\tpush ix\n\tld ix,0\n\tadd ix,sp\n"
                "\tld hl,0\n\tld sp,ix\n\tpop ix\n\tret\n") == NULL) {
            fprintf(stderr, "FAIL scalar DAG output contract:\n%s", output);
            ++failures;
        }
    }
    opt_stack_check = saved_stack_check;
    mir_stream_close(stream);
    clear_liveness();
}

static void verify_scalar_dag_preflight_transaction(void)
{
    MirStream *control;
    MirStream *retry;
    char control_output[512];
    char retry_output[512];
    size_t control_bytes;
    size_t retry_bytes;
    int first_label;
    int result;
    int ok = 1;
    int saved_stack_check = opt_stack_check;

    setup(9, 7, 1);
    mir.insns[1].immediate = 2;
    mir.insns[2].opcode = MIR_CONST;
    mir.insns[2].dst = 1;
    mir.insns[2].immediate = 3;
    mir.insns[3].opcode = MIR_BINARY;
    mir.insns[3].dst = 2;
    mir.insns[3].src1 = 0;
    mir.insns[3].src2 = 1;
    mir.insns[3].immediate = '*';
    mir.insns[4].opcode = MIR_UNARY;
    mir.insns[4].dst = 3;
    mir.insns[4].src1 = 2;
    mir.insns[4].immediate = '!';
    mir.insns[5].opcode = MIR_CONST;
    mir.insns[5].dst = 4;
    mir.insns[5].immediate = 1;
    mir.insns[6].opcode = MIR_UNARY;
    mir.insns[6].dst = 5;
    mir.insns[6].src1 = 4;
    mir.insns[6].immediate = '+';
    mir.insns[7].opcode = MIR_BINARY;
    mir.insns[7].dst = 6;
    mir.insns[7].src1 = 3;
    mir.insns[7].src2 = 5;
    mir.insns[7].immediate = '+';
    mir.insns[8].src1 = 6;
    if (!mir_verify_and_dump()) {
        fprintf(stderr, "FAIL scalar DAG verification control\n");
        ++failures;
        clear_liveness();
        return;
    }
    control = mir_stream_open();
    retry = mir_stream_open();
    if (control == NULL || retry == NULL) {
        fprintf(stderr, "FAIL scalar DAG stream allocation\n");
        ++failures;
        mir_stream_close(control);
        mir_stream_close(retry);
        clear_liveness();
        return;
    }
    opt_stack_check = 0;
    first_label = label_id;
    mir_extrn_begin_attempt();
    result = mir_try_emit_scalar_dag(control);
    ok = ok && result == 1 && mir_stream_size(control) > 0;
    mir_stream_rewind(control);
    memset(control_output, 0, sizeof(control_output));
    control_bytes = mir_stream_read(
        control_output, 1, sizeof(control_output) - 1, control);
    ok = ok && control_bytes < sizeof(control_output);
    ok = ok && strstr(control_output, "\textrn __mulu\n\tcall __mulu\n") != NULL;

    label_id = first_label;
    mir.insns[6].immediate = '?';
    mir_extrn_begin_attempt();
    result = mir_try_emit_scalar_dag(retry);
    ok = ok && result == 0;
    ok = ok && mir_stream_tell(retry) == 0 && mir_stream_size(retry) == 0;
    ok = ok && label_id == first_label;

    mir.insns[6].immediate = '+';
    result = mir_try_emit_scalar_dag(retry);
    ok = ok && result == 1;
    mir_stream_rewind(retry);
    memset(retry_output, 0, sizeof(retry_output));
    retry_bytes = mir_stream_read(
        retry_output, 1, sizeof(retry_output) - 1, retry);
    ok = ok && retry_bytes < sizeof(retry_output);
    ok = ok && control_bytes == retry_bytes;
    ok = ok && memcmp(control_output, retry_output, control_bytes) == 0;
    if (!ok) {
        fprintf(stderr, "FAIL scalar DAG preflight transaction\n");
        ++failures;
    }
    opt_stack_check = saved_stack_check;
    mir_stream_close(control);
    mir_stream_close(retry);
    clear_liveness();
}

static void diamond(void)
{
    setup(11, 4, 4);
    mir.insns[2].opcode = MIR_BRANCH_FALSE;
    mir.insns[2].src1 = 0;
    mir.insns[2].label = 2;
    mir.insns[3].opcode = MIR_LABEL;
    mir.insns[3].label = 1;
    mir.insns[4].opcode = MIR_CONST;
    mir.insns[4].dst = 1;
    mir.insns[5].opcode = MIR_JUMP;
    mir.insns[5].label = 3;
    mir.insns[6].opcode = MIR_LABEL;
    mir.insns[6].label = 2;
    mir.insns[7].opcode = MIR_CONST;
    mir.insns[7].dst = 2;
    mir.insns[8].opcode = MIR_LABEL;
    mir.insns[8].label = 3;
    mir.insns[9].opcode = MIR_PHI;
    mir.insns[9].dst = 3;
    mir.insns[9].src1 = 1;
    mir.insns[9].src2 = 2;
    mir.insns[9].phi_pred1 = 1;
    mir.insns[9].phi_pred2 = 2;
    mir.insns[10].src1 = 3;
}

static void verify_boolean_branch_phi_target(void)
{
    struct MirInsn prefix[10];
    struct MirInsn regions[2][17];
    int variant;

    diamond();
    memcpy(prefix, mir.insns, sizeof(prefix));
    for (variant = 0; variant < 3; ++variant) {
        int phi = variant == 2 ? 15 : 14;
        int guarded = variant != 0;
        setup(17, 6, 6);
        memcpy(mir.insns, prefix, sizeof(prefix));
        mir.insns[4].immediate = 1;
        mir.insns[10].opcode = MIR_BRANCH_FALSE;
        mir.insns[10].src1 = 3;
        mir.insns[10].label = 4;
        mir.insns[11].opcode = MIR_LABEL;
        mir.insns[11].label = 5;
        mir.insns[12].opcode = MIR_JUMP;
        mir.insns[12].label = 4;
        mir.insns[13].opcode = MIR_LABEL;
        mir.insns[13].label = 4;
        if (variant == 2) {
            mir.insns[14].opcode = MIR_CONST;
            mir.insns[14].dst = 5;
        }
        mir.insns[phi].opcode = guarded ? MIR_PHI : MIR_UNARY;
        mir.insns[phi].dst = 4;
        mir.insns[phi].src1 = 0;
        mir.insns[phi].src2 = guarded ? 0 : -1;
        mir.insns[phi].immediate = '+';
        mir.insns[phi].phi_pred1 = guarded ? 3 : -1;
        mir.insns[phi].phi_pred2 = guarded ? 5 : -1;
        mir.insns[16].src1 = 4;
        expect_verification("boolean branch target fixture", 1);
        if (variant == 0 || variant == 2)
            memcpy(regions[variant == 2], mir.insns, sizeof(regions[0]));
        if (mir_boolean_phi_branch_candidate_count() != 1) {
            fprintf(stderr, "FAIL boolean branch PHI target candidate %d\n", variant);
            ++failures;
        }
        mir_simplify_boolean_phi_branches();
        if (mir_boolean_phi_branch_simplification_count() != !guarded ||
            (guarded && mir.insns[10].opcode != MIR_BRANCH_FALSE)) {
            fprintf(stderr, "FAIL boolean branch PHI target preservation %d\n", variant);
            ++failures;
        }
        expect_verification("boolean branch preserves target PHI edges", 1);
    }
    /* A safe branch before an unsafe one must not leave a partial candidate. */
    setup(34, 12, 12);
    memcpy(mir.insns, regions[0], sizeof(regions[0]));
    memcpy(mir.insns + 17, regions[1], sizeof(regions[1]));
    mir.insns[16].opcode = MIR_NOP;
    mir.insns[16].src1 = -1;
    for (variant = 17; variant < 34; ++variant) {
        struct MirInsn *insn = &mir.insns[variant];
        if (insn->dst >= 0) insn->dst += 6;
        if (insn->src1 >= 0) insn->src1 += 6;
        if (insn->src2 >= 0) insn->src2 += 6;
        if (insn->label >= 0) insn->label += 6;
        if (insn->phi_pred1 >= 0) insn->phi_pred1 += 6;
        if (insn->phi_pred2 >= 0) insn->phi_pred2 += 6;
    }
    expect_verification("mixed boolean branch target fixture", 1);
    mir_simplify_boolean_phi_branches();
    if (mir_boolean_phi_branch_candidate_count() != 2 ||
        mir_boolean_phi_branch_simplification_count() != 0 ||
        mir.insns[10].opcode != MIR_BRANCH_FALSE ||
        mir.insns[27].opcode != MIR_BRANCH_FALSE) {
        fprintf(stderr, "FAIL boolean branch PHI target whole candidate preservation\n");
        ++failures;
    }
    expect_verification("mixed boolean branch target preservation", 1);
}

static void verify_target_constraints(void)
{
    struct MirInsn insn;
    struct MirTargetConstraint constraint;
    unsigned narrow = (1u << MIR_COLOR_HL) | (1u << MIR_COLOR_DE) |
                      (1u << MIR_COLOR_BC) | (1u << MIR_COLOR_IY);
    unsigned wide = (1u << MIR_COLOR_HL_DE) | (1u << MIR_COLOR_BC_IY);
    int types[] = { TYPE_CHAR, TYPE_INT, TYPE_LONG, TYPE_FLOAT };
    int index;
    int ok = 1;

    setup(4, 2, 1);
    mir.insns[1].type = TYPE_LONG;
    mir.insns[2].opcode = MIR_CONST;
    mir.insns[2].dst = 1;
    mir.insns[2].type = TYPE_INT | TYPE_PTR;
    memset(&insn, 0, sizeof(insn));
    insn.src1 = 0;
    insn.src2 = 1;
    for (index = 0; index < 4; ++index) {
        int width = type_size(types[index]);
        insn.opcode = types[index] == TYPE_FLOAT ? MIR_FLOAT_CONST : MIR_CONST;
        insn.type = types[index];
        if (!mir_target_constraint_for_insn(&insn, &constraint) ||
            constraint.template_kind != MIR_TARGET_MATERIALIZE ||
            constraint.allowed_colors != (width == 4 ? wide : narrow) ||
            constraint.required_output !=
                (width == 4 ? MIR_Z80_DE | MIR_Z80_HL : MIR_Z80_HL) ||
            !(constraint.flags & MIR_TARGET_FLAG_REMATERIALIZABLE) ||
            !!(constraint.flags & MIR_TARGET_FLAG_BYTE) != (width == 1) ||
            !!(constraint.flags & MIR_TARGET_FLAG_WIDE) != (width == 4))
            ok = 0;
    }
    insn.opcode = MIR_INDEX_ADDRESS;
    insn.type = TYPE_INT | TYPE_PTR;
    if (!mir_target_constraint_for_insn(&insn, &constraint) ||
        constraint.template_kind != MIR_TARGET_ADDRESS ||
        constraint.required_input1 != MIR_Z80_HL ||
        constraint.required_input2 != MIR_Z80_DE ||
        constraint.required_output != MIR_Z80_HL ||
        constraint.clobbers != MIR_Z80_FLAGS)
        ok = 0;
    insn.opcode = MIR_LOAD_INDIRECT;
    insn.memory_size = 1;
    if (!mir_target_constraint_for_insn(&insn, &constraint) ||
        constraint.template_kind != MIR_TARGET_LOAD ||
        !(constraint.flags & MIR_TARGET_FLAG_MEMORY) ||
        !(constraint.flags & MIR_TARGET_FLAG_BYTE) ||
        constraint.required_input1 != MIR_Z80_HL)
        ok = 0;
    insn.memory_size = 0;
    insn.opcode = MIR_STORE;
    if (!mir_target_constraint_for_insn(&insn, &constraint) ||
        constraint.required_input1 != (MIR_Z80_DE | MIR_Z80_HL))
        ok = 0;
    insn.opcode = MIR_STORE_INDIRECT;
    insn.src1 = 1;
    insn.src2 = 0;
    if (!mir_target_constraint_for_insn(&insn, &constraint) ||
        constraint.required_input1 != MIR_Z80_BC ||
        constraint.required_input2 != (MIR_Z80_DE | MIR_Z80_HL))
        ok = 0;
    insn.src1 = 0;
    insn.src2 = 1;
    insn.opcode = MIR_UNARY;
    insn.type = TYPE_LONG;
    if (!mir_target_constraint_for_insn(&insn, &constraint) ||
        constraint.required_input1 != (MIR_Z80_DE | MIR_Z80_HL) ||
        constraint.required_output != (MIR_Z80_DE | MIR_Z80_HL))
        ok = 0;
    insn.opcode = MIR_BINARY;
    insn.immediate = '+';
    insn.secondary_offset = TYPE_LONG;
    if (!mir_target_constraint_for_insn(&insn, &constraint) ||
        constraint.template_kind != MIR_TARGET_BINARY ||
        constraint.required_input2 != (MIR_Z80_BC | MIR_Z80_IY) ||
        (constraint.flags & MIR_TARGET_FLAG_CALL))
        ok = 0;
    for (index = 0; index < 2; ++index) {
        insn.type = index == 0 ? TYPE_LONG : TYPE_FLOAT;
        insn.secondary_offset = insn.type;
        insn.immediate = index == 0 ? '*' : '+';
        if (!mir_target_constraint_for_insn(&insn, &constraint) ||
            constraint.template_kind != MIR_TARGET_CALL ||
            !(constraint.flags & MIR_TARGET_FLAG_CALL) ||
            constraint.clobbers != MIR_Z80_CALLER_CLOBBERS ||
            (constraint.clobbers & MIR_Z80_IY))
            ok = 0;
    }
    insn.opcode = MIR_CALL;
    if (!mir_target_constraint_for_insn(&insn, &constraint) ||
        constraint.minimum_tstates != 17 || constraint.minimum_bytes != 3 ||
        constraint.clobbers != MIR_Z80_CALLER_CLOBBERS)
        ok = 0;
    insn.opcode = MIR_BRANCH_FALSE;
    if (!mir_target_constraint_for_insn(&insn, &constraint) ||
        constraint.required_input1 != (MIR_Z80_DE | MIR_Z80_HL) ||
        !(constraint.flags & MIR_TARGET_FLAG_EDGE))
        ok = 0;
    insn.opcode = MIR_RETURN;
    if (!mir_target_constraint_for_insn(&insn, &constraint) ||
        constraint.required_input1 != (MIR_Z80_DE | MIR_Z80_HL))
        ok = 0;
    insn.opcode = MIR_OPAQUE;
    if (mir_target_constraint_for_insn(&insn, &constraint) ||
        constraint.template_kind != MIR_TARGET_UNSUPPORTED ||
        mir_target_constraint_for_insn(NULL, &constraint) ||
        mir_target_constraint_for_insn(&insn, NULL))
        ok = 0;
    if (!ok) {
        fprintf(stderr, "FAIL diagnostic target constraint contracts\n");
        ++failures;
    }
}

static void check_shadow_schedule(
    const char *name, int blocks, int edges, int phi_uses, int calls,
    int pressure, int spills)
{
    struct MirScheduleSummary summary;
    struct MirScheduleSummary repeated;
    struct MirFunction *saved;
    struct MirInsn *instructions;
    MirLiveWord *live_in;
    MirLiveWord *live_out;
    size_t bytes;
    int labels = label_id;
    EmitSink saved_sink = g_emit_sink;
    FILE *output = tmpfile();
    int ok;

    if (output == NULL)
        fatal("tmpfile in shadow schedule test");
    if (!mir_verify_and_dump()) {
        fprintf(stderr, "FAIL shadow fixture verification %s\n", name);
        ++failures;
        clear_liveness();
        fclose(output);
        return;
    }
    bytes = MIR_LIVE_MATRIX_WORDS(mir.count, mir.next_value) * sizeof(*live_in);
    saved = xmalloc(sizeof(*saved));
    instructions = xmalloc((size_t)mir.count * sizeof(*instructions));
    live_in = xmalloc(bytes);
    live_out = xmalloc(bytes);
    memcpy(saved, &mir, sizeof(*saved));
    memcpy(instructions, mir.insns, (size_t)mir.count * sizeof(*instructions));
    memcpy(live_in, mir.live_in, bytes);
    memcpy(live_out, mir.live_out, bytes);
    g_emit_sink.purpose = EMIT_SINK_FINAL;
    g_emit_sink.stream = output;
    ok = mir_build_shadow_schedule(&summary) &&
         mir_build_shadow_schedule(&repeated);
    ok = ok && summary.blocks == blocks && summary.cfg_edges == edges &&
         summary.phi_edge_uses == phi_uses && summary.call_splits == calls &&
         summary.maximum_pressure == pressure &&
         (spills ? summary.spilled_segments > 0 : summary.spilled_segments == 0) &&
         summary.segments == summary.colored_segments +
             summary.rematerialized_segments + summary.spilled_segments &&
         summary.unsupported == 0 &&
         memcmp(&summary, &repeated, sizeof(summary)) == 0;
    if (calls)
        ok = ok && summary.iy_segments > 0 &&
             summary.split_moves > 0 && summary.boundary_moves > 0;
    ok = ok && memcmp(saved, &mir, sizeof(mir)) == 0 &&
         memcmp(instructions, mir.insns,
                (size_t)mir.count * sizeof(*instructions)) == 0 &&
         memcmp(live_in, mir.live_in, bytes) == 0 &&
         memcmp(live_out, mir.live_out, bytes) == 0 &&
         label_id == labels && ftell(output) == 0;
    if (!ok) {
        fprintf(stderr,
                "FAIL shadow schedule %s blocks=%d edges=%d phi=%d calls=%d "
                "pressure=%d colored=%d remat=%d spills=%d iy=%d split=%d "
                "boundary=%d\n",
                name, summary.blocks, summary.cfg_edges, summary.phi_edge_uses,
                summary.call_splits, summary.maximum_pressure,
                summary.colored_segments, summary.rematerialized_segments,
                summary.spilled_segments, summary.iy_segments,
                summary.split_moves, summary.boundary_moves);
        ++failures;
    }
    free(live_out);
    free(live_in);
    free(instructions);
    free(saved);
    clear_liveness();
    g_emit_sink = saved_sink;
    fclose(output);
}

static void verify_shadow_schedules(void)
{
    struct MirScheduleSummary summary;
    struct Sym *callee;
    int index;
    int width;

    setup(3, 1, 1);
    check_shadow_schedule("constant", 1, 0, 0, 0, 1, 0);
    diamond();
    check_shadow_schedule("diamond", 4, 4, 2, 0, 1, 0);
    setup(12, 4, 4);
    mir.insns[1].opcode = MIR_PARAM;
    mir.insns[2].opcode = MIR_JUMP;
    mir.insns[2].label = 1;
    mir.insns[3].opcode = MIR_LABEL;
    mir.insns[3].label = 1;
    mir.insns[4].opcode = MIR_PHI;
    mir.insns[4].dst = 1;
    mir.insns[4].src1 = 0;
    mir.insns[4].src2 = 2;
    mir.insns[4].phi_pred1 = 0;
    mir.insns[4].phi_pred2 = 2;
    mir.insns[5].opcode = MIR_BRANCH_FALSE;
    mir.insns[5].src1 = 1;
    mir.insns[5].label = 3;
    mir.insns[6].opcode = MIR_LABEL;
    mir.insns[6].label = 2;
    mir.insns[7].opcode = MIR_CONST;
    mir.insns[7].dst = 3;
    mir.insns[7].immediate = 1;
    mir.insns[8].opcode = MIR_BINARY;
    mir.insns[8].dst = 2;
    mir.insns[8].src1 = 1;
    mir.insns[8].src2 = 3;
    mir.insns[8].immediate = '+';
    mir.insns[8].secondary_offset = TYPE_INT;
    mir.insns[9].opcode = MIR_JUMP;
    mir.insns[9].label = 1;
    mir.insns[10].opcode = MIR_LABEL;
    mir.insns[10].label = 3;
    mir.insns[11].src1 = 1;
    check_shadow_schedule("loop PHI", 4, 4, 2, 0, 3, 0);
    callee = add_global("verify_shadow_call", TYPE_VOID, SC_FUNC);
    callee->has_proto = 1;
    callee->proto_nargs = 0;
    for (width = 0; width < 2; ++width) {
        setup(14, 11, 1);
        mir.next_call_id = 1;
        for (index = 0; index < 6; ++index) {
            mir.insns[index + 1].opcode = MIR_PARAM;
            mir.insns[index + 1].dst = index;
            mir.insns[index + 1].type = width ? TYPE_LONG : TYPE_INT;
            mir.insns[index + 1].immediate = 4 + index * (width ? 4 : 2);
        }
        mir.insns[7].opcode = MIR_CALL;
        mir.insns[7].type = TYPE_VOID;
        strcpy(mir.insns[7].name, callee->name);
        for (index = 0; index < 5; ++index) {
            mir.insns[index + 8].opcode = MIR_BINARY;
            mir.insns[index + 8].dst = index + 6;
            mir.insns[index + 8].src1 = index ? index + 5 : 0;
            mir.insns[index + 8].src2 = index + 1;
            mir.insns[index + 8].type = width ? TYPE_LONG : TYPE_INT;
            mir.insns[index + 8].secondary_offset = mir.insns[index + 8].type;
            mir.insns[index + 8].immediate = '+';
        }
        mir.insns[13].src1 = 10;
        mir.insns[13].type = width ? TYPE_LONG : TYPE_INT;
        check_shadow_schedule(width ? "wide call pressure" : "word call pressure",
                              3, 2, 0, 1, 7, 1);
    }
    setup(5, 130, 1);
    mir.insns[1].dst = 63;
    mir.insns[2].opcode = MIR_CONST;
    mir.insns[2].dst = 64;
    mir.insns[2].immediate = 2;
    mir.insns[3].opcode = MIR_BINARY;
    mir.insns[3].dst = 129;
    mir.insns[3].src1 = 63;
    mir.insns[3].src2 = 64;
    mir.insns[3].immediate = '+';
    mir.insns[3].secondary_offset = TYPE_INT;
    mir.insns[4].src1 = 129;
    check_shadow_schedule("sparse bit boundaries", 1, 0, 0, 0, 3, 0);
    setup(3, 1, 1);
    mir.count = 0;
    if (!mir_build_shadow_schedule(&summary) ||
        summary.blocks != 0 || summary.segments != 0 ||
        mir_build_shadow_schedule(NULL)) {
        fprintf(stderr, "FAIL empty/null shadow schedule\n");
        ++failures;
    }
    setup(3, 1, 1);
    mir.insns[1].opcode = MIR_OPAQUE;
    if (mir_build_shadow_schedule(&summary) || summary.unsupported != 1) {
        fprintf(stderr, "FAIL unsupported shadow schedule\n");
        ++failures;
    }
}

static void promotion_loop(int initialized)
{
    setup(12, 3, 4);
    mir.local_bytes = 2;
    mir.object_count = 1;
    memset(&mir.objects[0], 0, sizeof(mir.objects[0]));
    strcpy(mir.objects[0].name, "loop_value");
    mir.objects[0].type = TYPE_INT;
    mir.objects[0].storage = SC_LOCAL;
    mir.objects[0].offset = -2;
    mir.objects[0].entry_value = -1;
    if (initialized) {
        mir.insns[2].opcode = MIR_STORE;
        mir.insns[2].src1 = 0;
        mir.insns[2].object = 0;
    }
    mir.insns[3].opcode = MIR_LABEL;
    mir.insns[3].label = 1;
    mir.insns[4].opcode = MIR_BRANCH_FALSE;
    mir.insns[4].src1 = 0;
    mir.insns[4].label = 3;
    mir.insns[5].opcode = MIR_CONST;
    mir.insns[5].dst = 1;
    mir.insns[6].opcode = MIR_STORE;
    mir.insns[6].src1 = 1;
    mir.insns[6].object = 0;
    mir.insns[7].opcode = MIR_LABEL;
    mir.insns[7].label = 2;
    mir.insns[8].opcode = MIR_JUMP;
    mir.insns[8].label = 1;
    mir.insns[9].opcode = MIR_LABEL;
    mir.insns[9].label = 3;
    mir.insns[10].opcode = MIR_LOAD;
    mir.insns[10].dst = 2;
    mir.insns[10].object = 0;
    mir.insns[11].src1 = 2;
}

static void verify_diamond_mutations(void)
{
    int instruction;
    int field;
    int mutation_count = 0;

    for (instruction = 0; instruction < 11; ++instruction) {
        for (field = 0; field < 6; ++field) {
            int *operand;
            int original;
            char name[96];
            diamond();
            switch (field) {
            case 0: operand = &mir.insns[instruction].src1; break;
            case 1: operand = &mir.insns[instruction].src2; break;
            case 2: operand = &mir.insns[instruction].dst; break;
            case 3: operand = &mir.insns[instruction].label; break;
            case 4: operand = &mir.insns[instruction].phi_pred1; break;
            default: operand = &mir.insns[instruction].phi_pred2; break;
            }
            if (*operand < 0)
                continue;
            original = *operand;
            *operand = 1000000;
            sprintf(name, "diamond invalid field %d at instruction %d", field, instruction);
            expect_verification(name, 0);
            *operand = original;
            sprintf(name, "diamond repaired field %d at instruction %d", field, instruction);
            expect_verification(name, 1);
            ++mutation_count;
        }
    }
    if (mutation_count != 16) {
        fprintf(stderr, "FAIL diamond mutation inventory: %d\n", mutation_count);
        ++failures;
    }
    printf("MIR diamond mutations=%d\n", mutation_count);
}

/* Reproduces a real fatal DCC_MIR_CACHE_VERIFY=1 divergence found compiling
 * an empty void helper immediately after a normal-sized function.
 * mir_use_cache_count_capacity/mir_use_cache_arg_head_capacity are
 * high-water marks that never shrink between functions, and
 * mir_definition/mir_value_use_count/mir_call_uses_value all bounds-check
 * against those capacities rather than the current function's own
 * next_value/next_call_id. The reset loop in mir_ensure_use_cache used to
 * clear only up to the CURRENT function's smaller next_value/next_call_id,
 * leaving high indices holding a previous, unrelated function's cached
 * def-index/arg-head answers. A later trivial function with next_value==0
 * (or fewer calls than its predecessor) could then read stale, wrong data
 * for an index it never legitimately used. The fix clears the full
 * allocated capacity every time. This control proves the fix directly: a
 * normal function establishes cache capacity with value 0 defined at
 * instruction 1, then an immediately-following zero-value function must not
 * see that stale definition when queried for its own (nonexistent) value 0. */
static void verify_use_cache_capacity_reset_across_functions(void)
{
    int large_ok;
    int trivial_ok;

    /* A normal function: setup()'s own fixed shape defines value 0 at
     * instruction 1 (a MIR_CONST), establishing cache capacity >= 2. */
    setup(3, 2, 1);
    large_ok = mir_verify_and_dump();
    large_ok = large_ok && mir_definition(0) == &mir.insns[1];

    /* An immediately-following, genuinely empty function: one label, zero
     * values, matching cmpw45_extra_helper's real reported MIR shape
     * ("insns=1 values=0"). Built directly rather than through setup(),
     * which assumes at least a MIR_CONST/MIR_RETURN pair. */
    mir_begin_function("verify_test", "_verify_test", EMIT_SINK_FINAL, 0, 0, 0);
    mir.count = 1;
    mir.next_value = 0;
    mir.next_label = 1;
    memset(&mir.insns[0], 0, sizeof(mir.insns[0]));
    mir.insns[0].opcode = MIR_LABEL;
    mir.insns[0].label = 0;
    mir.insns[0].src1 = -1;
    mir.insns[0].src2 = -1;
    mir.insns[0].dst = -1;
    mir.insns[0].object = -1;
    mir.insns[0].phi_pred1 = -1;
    mir.insns[0].phi_pred2 = -1;
    mir.insns[0].type = TYPE_INT;
    trivial_ok = mir_verify_and_dump();
    /* Value 0 does not exist in this function at all (next_value == 0);
     * the fixed cache must report no definition, not the previous
     * function's stale instruction-1 pointer. */
    trivial_ok = trivial_ok && mir_definition(0) == NULL;
    trivial_ok = trivial_ok && mir_value_use_count(0) == 0;

    if (!large_ok || !trivial_ok) {
        fprintf(stderr,
                "FAIL use-cache capacity reset across shrinking functions\n");
        ++failures;
    }
    clear_liveness();
}

static void verify_conditional_callable_prototypes(void)
{
    struct Sym left;
    struct Sym right;
    struct AstNode left_node;
    struct AstNode right_node;
    struct AstNode condition;
    struct AstNode callee;
    struct AstNode call;
    struct AstNode null_pointer;
    struct AstNode null_pointer_cast;
    struct AstNode left_address;
    struct AstNode right_address;
    struct AstNode nested_call;
    struct AstNode argument;
    struct AstNode *arguments[1];
    struct Sym left_result;
    struct Sym right_result;

    memset(&left, 0, sizeof(left));
    memset(&right, 0, sizeof(right));
    memset(&left_node, 0, sizeof(left_node));
    memset(&right_node, 0, sizeof(right_node));
    memset(&condition, 0, sizeof(condition));
    memset(&callee, 0, sizeof(callee));
    memset(&call, 0, sizeof(call));
    memset(&null_pointer, 0, sizeof(null_pointer));
    memset(&null_pointer_cast, 0, sizeof(null_pointer_cast));
    memset(&left_address, 0, sizeof(left_address));
    memset(&right_address, 0, sizeof(right_address));
    memset(&nested_call, 0, sizeof(nested_call));
    memset(&argument, 0, sizeof(argument));
    memset(&left_result, 0, sizeof(left_result));
    memset(&right_result, 0, sizeof(right_result));
    left.storage = SC_FUNC;
    strcpy(left.name, "conditional_left");
    left.type = TYPE_LONG;
    left.has_proto = 1;
    left.proto_nargs = 1;
    left.proto_types[0] = TYPE_LONG;
    right = left;
    strcpy(right.name, "conditional_right");
    left_node.kind = AST_IDENT;
    left_node.type = type_add_ptr(TYPE_LONG);
    left_node.sym = &left;
    left_node.sval = left.name;
    right_node.kind = AST_IDENT;
    right_node.type = type_add_ptr(TYPE_LONG);
    right_node.sym = &right;
    right_node.sval = right.name;
    callee.kind = AST_COND;
    condition.kind = AST_INT_LIT;
    condition.type = TYPE_INT;
    condition.ival = 1;
    callee.a = &condition;
    callee.b = &left_node;
    callee.c = &right_node;
    callee.type = type_add_ptr(TYPE_LONG);
    call.kind = AST_CALL;
    call.type = TYPE_LONG;
    call.a = &callee;
    argument.kind = AST_INT_LIT;
    argument.type = TYPE_LONG;
    argument.ival = 7;
    arguments[0] = &argument;
    call.list = arguments;
    call.list_len = 1;
    call.list_cap = 1;

    if (ast_indirect_call_proto_sym(&call) != &left) {
        fprintf(stderr, "FAIL matching conditional callback prototype\n");
        ++failures;
    }
    mir_begin_function(
        "conditional_call_snapshot", "_conditional_call_snapshot",
        EMIT_SINK_FINAL, 0, 0, 0);
    mir_capture_discarded_expr(&call);
    if (mir.next_call_id != 1 || mir.call_signature_capacity <= 0 ||
        !mir.call_signatures[0].present ||
        !mir.call_signatures[0].has_proto ||
        mir.call_signatures[0].parameter_count != 1 ||
        mir.call_signatures[0].parameter_types[0] != TYPE_LONG ||
        mir.call_signatures[0].return_type != TYPE_LONG) {
        fprintf(stderr, "FAIL conditional call signature snapshot\n");
        ++failures;
    }
    right.proto_types[0] = TYPE_INT;
    if (ast_indirect_call_proto_sym(&call) != NULL) {
        fprintf(stderr, "FAIL conflicting conditional callback argument type\n");
        ++failures;
    }
    right.proto_types[0] = TYPE_LONG;
    right.type = TYPE_INT;
    if (ast_indirect_call_proto_sym(&call) != NULL) {
        fprintf(stderr, "FAIL conflicting conditional callback return type\n");
        ++failures;
    }
    right.type = TYPE_LONG;
    right.proto_variadic = 1;
    if (ast_indirect_call_proto_sym(&call) != NULL) {
        fprintf(stderr, "FAIL conflicting conditional callback variadic type\n");
        ++failures;
    }
    right.proto_variadic = 0;
    right.has_proto = 0;
    if (ast_indirect_call_proto_sym(&call) != &left) {
        fprintf(stderr, "FAIL partly unprototyped conditional callback\n");
        ++failures;
    }
    left.has_proto = 0;
    if (ast_indirect_call_proto_sym(&call) != &right) {
        fprintf(stderr, "FAIL unprototyped conditional callback preservation\n");
        ++failures;
    }
    right.has_proto = 1;
    if (ast_indirect_call_proto_sym(&call) != &right) {
        fprintf(stderr, "FAIL compatible mixed conditional callback prototype\n");
        ++failures;
    }
    right.proto_types[0] = TYPE_CHAR;
    if (ast_indirect_call_proto_sym(&call) != NULL) {
        fprintf(stderr, "FAIL promoted mixed conditional callback conflict\n");
        ++failures;
    }
    left.has_proto = 1;
    left.proto_types[0] = TYPE_LONG;
    right.proto_types[0] = TYPE_LONG;
    null_pointer.kind = AST_INT_LIT;
    null_pointer.type = TYPE_INT;
    null_pointer.ival = 0;
    callee.c = &null_pointer;
    if (ast_indirect_call_proto_sym(&call) != &left) {
        fprintf(stderr, "FAIL null-arm conditional callback prototype\n");
        ++failures;
    }
    null_pointer_cast.kind = AST_CAST;
    null_pointer_cast.type = type_add_ptr(TYPE_VOID);
    null_pointer_cast.a = &null_pointer;
    callee.c = &null_pointer_cast;
    if (ast_indirect_call_proto_sym(&call) != &left) {
        fprintf(stderr, "FAIL cast-null-arm conditional callback prototype\n");
        ++failures;
    }
    callee.c = &right_node;
    left_result.storage = SC_LOCAL;
    left_result.type = type_add_ptr(TYPE_LONG);
    left_result.funcptr_return_type = TYPE_LONG;
    left_result.has_proto = 0;
    left_result.proto_nargs = 1;
    left_result.proto_types[0] = TYPE_LONG;
    right_result = left_result;
    right_result.has_proto = 1;
    left.type = type_add_ptr(TYPE_LONG);
    right.type = type_add_ptr(TYPE_LONG);
    left.funcptr_result_prototype = &left_result;
    right.funcptr_result_prototype = &right_result;
    if (ast_indirect_call_proto_sym(&call) != &right) {
        fprintf(stderr, "FAIL structural returned-callback prototype\n");
        ++failures;
    }
    nested_call.kind = AST_CALL;
    nested_call.a = &call;
    if (ast_indirect_call_proto_sym(&nested_call) != &right_result) {
        fprintf(stderr, "FAIL nested composite callback prototype\n");
        ++failures;
    }
    left.funcptr_result_prototype = NULL;
    right.funcptr_result_prototype = NULL;
    left.type = TYPE_LONG;
    right.type = TYPE_LONG;
    left.proto_nargs = 1;
    right.proto_nargs = 1;
    left.is_fastcall = 1;
    right.is_fastcall = 1;
    left.is_fastcall = 0;
    right.is_fastcall = 0;
    left.proto_nargs = 1;
    right.proto_nargs = 1;
    left_address.kind = AST_UNARY;
    left_address.op = '&';
    left_address.a = &left_node;
    right_address.kind = AST_UNARY;
    right_address.op = '&';
    right_address.a = &right_node;
    callee.b = &left_address;
    callee.c = &right_address;
    if (ast_indirect_call_proto_sym(&call) != &left) {
        fprintf(stderr, "FAIL addressed conditional callback prototype\n");
        ++failures;
    }
    {
        struct Sym *support_left =
            add_global("conditional_support_left", TYPE_LONG, SC_FUNC);
        struct Sym *support_right =
            add_global("conditional_support_right", TYPE_LONG, SC_FUNC);
        struct AstNode support_left_node;
        struct AstNode support_right_node;
        struct AstNode support_condition;
        struct AstNode support_callee;
        struct AstNode support_argument;
        struct AstNode support_call;
        struct AstNode *support_arguments[1];

        support_left->has_proto = 1;
        support_left->proto_nargs = 1;
        support_left->proto_types[0] = TYPE_LONG;
        support_right->has_proto = 1;
        support_right->proto_nargs = 1;
        support_right->proto_types[0] = TYPE_LONG;
        memset(&support_left_node, 0, sizeof(support_left_node));
        memset(&support_right_node, 0, sizeof(support_right_node));
        memset(&support_condition, 0, sizeof(support_condition));
        memset(&support_callee, 0, sizeof(support_callee));
        memset(&support_argument, 0, sizeof(support_argument));
        memset(&support_call, 0, sizeof(support_call));
        support_left_node.kind = AST_IDENT;
        support_left_node.type = type_add_ptr(TYPE_LONG);
        support_left_node.sym = support_left;
        support_left_node.sval = support_left->name;
        support_right_node.kind = AST_IDENT;
        support_right_node.type = type_add_ptr(TYPE_LONG);
        support_right_node.sym = support_right;
        support_right_node.sval = support_right->name;
        support_condition.kind = AST_INT_LIT;
        support_condition.type = TYPE_INT;
        support_condition.ival = 1;
        support_callee.kind = AST_COND;
        support_callee.type = type_add_ptr(TYPE_LONG);
        support_callee.a = &support_condition;
        support_callee.b = &support_left_node;
        support_callee.c = &support_right_node;
        support_argument.kind = AST_INT_LIT;
        support_argument.type = TYPE_LONG;
        support_argument.ival = 7;
        support_arguments[0] = &support_argument;
        support_call.kind = AST_CALL;
        support_call.type = TYPE_LONG;
        support_call.a = &support_callee;
        support_call.list = support_arguments;
        support_call.list_len = 1;
        support_call.list_cap = 1;
        if (!ast_call_indirect_supported(&support_call)) {
            fprintf(stderr, "FAIL matching conditional callback support\n");
            ++failures;
        }
        support_right->proto_types[0] = TYPE_INT;
        if (ast_call_indirect_supported(&support_call)) {
            fprintf(stderr, "FAIL incompatible conditional callback support\n");
            ++failures;
        }
        support_right->proto_types[0] = TYPE_LONG;
        support_right->is_fastcall = 1;
        if (ast_call_indirect_supported(&support_call)) {
            fprintf(stderr, "FAIL mixed fastcall conditional callback support\n");
            ++failures;
        }
        support_left->is_fastcall = 1;
        if (ast_call_indirect_supported(&support_call)) {
            fprintf(stderr, "FAIL conditional fastcall callback support\n");
            ++failures;
        }
    }
}

static void verify_frontend_initializer_capture_only(void)
{
    EmitSink saved_sink = g_emit_sink;
    int saved_scan_mode = scan_mode;
    struct Sym symbol;
    FILE *output = tmpfile();
    int active;
    int scanning;

    if (output == NULL)
        fatal("cannot create frontend capture test stream");
    g_emit_sink.stream = output;
    g_emit_sink.purpose = EMIT_SINK_FINAL;
    memset(&symbol, 0, sizeof(symbol));
    strcpy(symbol.name, "capture_array");
    symbol.storage = SC_LOCAL;
    symbol.type = TYPE_LONG;
    symbol.offset = -16;
    symbol.size = 16;
    symbol.is_array = 1;
    symbol.array_len = 4;
    symbol.elem_size = 4;

    for (active = 0; active <= 1; ++active) {
        for (scanning = 0; scanning <= 1; ++scanning) {
            int start;
            int values;
            int labels = label_id;

            mir_begin_function("capture_only", "_capture_only",
                               EMIT_SINK_FINAL, 1, 16, 0);
            mir.active = active;
            scan_mode = scanning;
            start = mir.count;
            values = mir.next_value;
            capture_local_init_constant(&symbol, 0, TYPE_BOOL, 17);
            capture_local_array_init_constant(&symbol, TYPE_LONG, 2, 123);
            capture_local_init_zero_bytes(&symbol, 12, 2);
            capture_local_string_initializer(
                &symbol, 0, 4, "xy", 3);
            capture_vla_save_sp(-18);
            capture_vla_restore_sp(-18);

            if (ftell(output) != 0 || label_id != labels) {
                fprintf(stderr, "FAIL frontend capture emitted assembly or labels"
                        " active=%d scan=%d\n", active, scanning);
                ++failures;
            }
            if (!active) {
                if (mir.count != start || mir.next_value != values) {
                    fprintf(stderr, "FAIL inactive frontend capture mutated MIR\n");
                    ++failures;
                }
            } else if (mir.count != start + 18 ||
                       mir.next_value != values + 8 ||
                       mir.insns[start].opcode != MIR_CONST ||
                       mir.insns[start].immediate != 1 ||
                       mir.insns[start + 1].opcode != MIR_STORE ||
                       mir.insns[start + 1].type != TYPE_BOOL ||
                       mir.insns[start + 3].immediate != 8 ||
                       mir.insns[start + 7].immediate != 13 ||
                       mir.insns[start + 8].immediate != 'x' ||
                       mir.insns[start + 10].immediate != 'y' ||
                       mir.insns[start + 12].immediate != 0 ||
                       mir.insns[start + 14].immediate != 0 ||
                       mir.insns[start + 16].opcode != MIR_VLA_SAVE ||
                       mir.insns[start + 16].immediate != -18 ||
                       mir.insns[start + 17].opcode != MIR_VLA_RESTORE ||
                       mir.insns[start + 17].immediate != -18) {
                fprintf(stderr, "FAIL frontend initializer/VLA capture shape\n");
                ++failures;
            }
        }
    }
    mir.active = 0;
    scan_mode = saved_scan_mode;
    g_emit_sink = saved_sink;
    fclose(output);
}

/* Run before verifier/selection scopes activate. Mutation queries must see
 * each operand rewrite immediately, without depending on invalidation. */
static void verify_uncached_call_use_counts(void)
{
    int ok;
    setup(10, 3, 1);
    mir.next_call_id = 2;
    mir.insns[2].opcode = MIR_ARG;
    mir.insns[2].src1 = 0;
    mir.insns[3].opcode = MIR_ARG;
    mir.insns[3].src1 = 0;
    mir.insns[4].opcode = MIR_CALL;
    mir.insns[4].src1 = 0; /* indirect callee is a separate explicit use */
    mir.insns[5].opcode = MIR_CALL_AGGREGATE;
    mir.insns[5].secondary_offset = 1;
    mir.insns[6].opcode = MIR_ARG;
    mir.insns[6].src1 = 0;
    mir.insns[6].secondary_offset = 1;
    mir.insns[7].opcode = MIR_BINARY;
    mir.insns[7].src1 = 0;
    mir.insns[7].src2 = 0;
    ok = mir_value_use_count(0) == 9;
    mir.insns[3].src1 = 1;
    ok = ok && mir_value_use_count(0) == 8;
    mir.insns[2].src1 = 1;
    ok = ok && mir_value_use_count(0) == 6;
    mir.insns[5].secondary_offset = 0;
    ok = ok && mir_value_use_count(0) == 5;
    /* Synthetic/malformed call ids must retain the reference semantics. */
    mir.insns[5].secondary_offset = -1;
    mir.insns[6].secondary_offset = -1;
    ok = ok && mir_value_use_count(0) == 6;
    mir.insns[5].secondary_offset = 20;
    mir.insns[6].secondary_offset = 20;
    ok = ok && mir_value_use_count(0) == 6;
    setup(3, 1, 1);
    ok = ok && mir_value_use_count(0) == 1;
    if (!ok) {
        fprintf(stderr, "FAIL uncached call use counts after mutation\n");
        ++failures;
    }
}

static void verify_indexed_backend_queries(void)
{
    int struct_id = add_struct_def("verify_odd_argument", 1, 0);
    int odd_type = make_struct_type(struct_id);
    int ok;
    struct_defs[struct_id - 1].size = 3;

    /* Enter the existing immutable analysis scope through a valid function. */
    setup(3, 1, 1);
    ok = mir_verify_and_dump();
    clear_liveness();
    setup(8, 3, 1);
    mir.next_call_id = 2;
    mir.insns[2].opcode = MIR_ARG;
    mir.insns[2].src1 = 0;
    mir.insns[2].type = odd_type;
    mir.insns[3].opcode = MIR_ARG;
    mir.insns[3].src1 = 0;
    mir.insns[3].type = TYPE_CHAR; /* scalar arguments occupy even slots */
    mir.insns[4].opcode = MIR_ARG;
    mir.insns[4].src1 = 0;
    mir.insns[4].type = odd_type;
    mir.insns[4].secondary_offset = 1;
    mir.insns[5].opcode = MIR_CALL;
    mir.insns[6].opcode = MIR_CALL_AGGREGATE;
    mir.insns[6].secondary_offset = 1;
    ok = ok && mir_call_has_odd_argument_bytes(&mir.insns[5]);
    ok = ok && !mir_call_has_odd_argument_bytes(&mir.insns[6]);
    mir.insns[2].type = TYPE_LONG;
    mir_invalidate_use_cache();
    ok = ok && !mir_call_has_odd_argument_bytes(&mir.insns[5]);
    mir.insns[3].type = odd_type;
    mir.insns[6].opcode = MIR_CALL;
    mir_invalidate_use_cache();
    ok = ok && mir_call_has_odd_argument_bytes(&mir.insns[5]);
    ok = ok && mir_call_has_odd_argument_bytes(&mir.insns[6]);
    ok = ok && !mir_call_has_odd_argument_bytes(NULL);
    setup(5, 1, 2);
    mir.insns[2].opcode = MIR_JUMP;
    mir.insns[2].label = 1;
    mir.insns[3].opcode = MIR_LABEL;
    mir.insns[3].label = 1;
    ok = ok && !mir_has_cfg_backedge();
    mir.insns[2].label = 0;
    mir_invalidate_use_cache();
    ok = ok && mir_has_cfg_backedge();
    mir.insns[2].label = 20;
    mir_invalidate_use_cache();
    ok = ok && !mir_has_cfg_backedge();
    if (!ok) {
        fprintf(stderr, "FAIL indexed argument/backedge queries\n");
        ++failures;
    }
}

int main(int argc, char **argv)
{
    struct Sym *callee;
    int mutation;
#ifndef _WIN32
    mir_verify_ensure_stack(argv);
#endif
    if (argc == 2 && !strcmp(argv[1], "--use-query-proof")) {
        verify_uncached_call_use_counts();
        verify_indexed_backend_queries();
        printf("MIR use query failures=%d\n", failures);
        return failures != 0;
    }
    if (argc == 2 && !strcmp(argv[1], "--bitset-proof")) {
        set_test_environment("DCC_MIR_LIVENESS_VERIFY", "1");
        verify_bitset_word_boundaries();
        printf("MIR bitset layout checks=8 failures=%d\n", failures);
        return failures != 0;
    }
    if (argc == 2 && !strcmp(argv[1], "--shadow-schedule-require-invalid")) {
        setup(4, 1, 1);
        strcpy(mir.name, "coverage_unsupported");
        mir.insns[2].opcode = MIR_OPAQUE;
        mir.insns[2].type = TYPE_VOID;
        if (!mir_verify_and_dump()) {
            fprintf(stderr, "FAIL unsupported shadow fixture verification\n");
            return 1;
        }
        mir_schedule_report_shadow_plan();
        clear_liveness();
        return 0;
    }
    if (argc != 1) {
        fprintf(stderr, "unknown MIR verifier test arguments\n");
        return 2;
    }
    set_test_environment("DCC_MIR_ALLOCATION_ORDER_VERIFY", "1");
    set_test_environment("DCC_MIR_QUERY_CACHE_VERIFY", "1");
    verify_frontend_token_paths();
    verify_preprocessor_characters();
    verify_global_pointer_write_ownership();
    verify_target_constraints();
    verify_boolean_branch_phi_target();
    verify_shadow_schedules();
    verify_frontend_initializer_capture_only();
    setup(3, 1, 1);
    mir.count = 0;
    if (!mir_verify_dominance()) {
        fprintf(stderr, "FAIL empty dominance graph\n");
        ++failures;
    }
    mir.count = -1;
    if (mir_verify_dominance()) {
        fprintf(stderr, "FAIL negative dominance graph\n");
        ++failures;
    }
    mir.count = INT_MAX;
    if (mir_verify_dominance()) {
        fprintf(stderr, "FAIL oversized dominance graph\n");
        ++failures;
    }
    verify_diamond_mutations();
    verify_ast_binary_folds();
    verify_use_cache_capacity_reset_across_functions();
    verify_dominated_memory_rewrites();
    verify_endian_memory_rewrites();
    verify_endian_store_rewrites();
    verify_word_value_proofs();
    verify_conditional_callable_prototypes();
    verify_ast_assignment_support();
    verify_call_lowering_preflight();
    verify_expression_lowering_preflight();
    verify_large_expression_preflight();
    verify_call_fast_path_preflight();
    verify_diamond_edge_liveness();
    verify_immediate_phi_consumer_forwarding();
    verify_call_argument_liveness();
    verify_mir_stream_io();
    verify_indexed_debug_events();
    verify_cached_mir_metadata_queries();
    verify_mir_stream_seek_transaction();
    verify_ast_kind_names();
    verify_simple_mir_feature_queries();
    verify_parameter_emitters();
    verify_member_metadata_and_address();
    verify_deferred_function_pointer_metadata();
    verify_deferred_direct_call_conversion();
    verify_deferred_binary_conversion();
    verify_shift_count_never_widens_result();
    verify_deferred_metadata_coordinates();
    verify_deferred_subscript_probe_cleanup();
    verify_deferred_metadata_alias_bounds();
    verify_deferred_for_init_alias_window();
    verify_deferred_metadata_merge_demotion();
    verify_deferred_scoped_type_repair();
    verify_deferred_load_return_conversions();
    verify_deferred_argument_expression_abi();
    verify_deferred_metadata_call_ordering();
    verify_five_call_arguments();
    verify_spilled_feature_defaults();
    verify_homed_parameter_preflight_transaction();
    verify_homed_parameter_exact_rejections();
    verify_homed_value_operand_preflight_transaction();
    verify_homed_branch_target_preflight_transaction();
    verify_homed_dimension_preflight_transaction();
    verify_homed_noncall_preflight_transaction();
    verify_homed_noncall_dominance_transaction();
    verify_homed_memory_preflight_transaction();
    verify_homed_indirect_load_exact_rejection();
    verify_homed_aggregate_copy_exact_rejection();
    verify_homed_phi_preflight_transaction();
    verify_homed_call_preflight_transaction();
    verify_homed_call_dominance_preflight_transaction();
    verify_homed_unused_value_operands();
    verify_spilled_preflight_rejection();
    verify_spilled_indirect_width_exact_rejection();
    verify_spilled_call_abi_exact_rejection();
    verify_spilled_aggregate_call_abi_exact_rejection();
    verify_spilled_value_operand_preflight_transaction();
    verify_spilled_unused_value_operands();
    verify_va_arg_offset_preflight();
    verify_direct_call_name_preflight();
    verify_aggregate_call_name_preflight();
    verify_spilled_branch_target_preflight_transaction();
    verify_spilled_cfg_metadata_preflight_transaction();
    verify_spilled_dimension_preflight_transaction();
    verify_spilled_structural_preflight();
    verify_spilled_declared_metadata_preflight();
    verify_spilled_widened_call_argument_preflight();
    verify_spilled_aggregate_call_preflight();
    verify_spilled_vla_size_preflight_transaction();
    verify_spilled_frame_offset_exact_rejection();
    verify_immediate_phi_return_forwarding();
    verify_common_expression_elimination();
    verify_repeated_index_addresses();
    verify_factored_word_multiply();
    verify_scalar_dag_emission();
    verify_scalar_dag_preflight_transaction();
    for (mutation = 0; mutation < 5; ++mutation) {
        setup(5, 1, 1);
        mir.next_call_id = 1;
        mir.insns[2].opcode = MIR_ARG;
        mir.insns[2].src1 = 0;
        mir.insns[3].opcode = MIR_CALL;
        expect_verification("call mutation control", 1);
        switch (mutation) {
        case 0: mir.insns[3].secondary_offset = -1; break;
        case 1: mir.insns[3].secondary_offset = 1; break;
        case 2: mir.insns[2].secondary_offset = -1; break;
        case 3: mir.insns[2].secondary_offset = 1; break;
        default: mir.insns[2].immediate = -1; break;
        }
        expect_verification("invalid call/argument identity", 0);
    }
    setup(3, 1, 1);
    expect_verification("constant return", 1);
    setup(3, 1, 1);
    mir.insns[2].src1 = 1;
    expect_verification("out-of-range source", 0);
    setup(3, 1, 1);
    mir.insns[2].src1 = -2;
    expect_verification("negative source", 0);
    setup(3, 1, 1);
    mir.insns[1].dst = 1000000;
    expect_verification("out-of-range definition", 0);
    setup(3, 1, 1);
    mir.insns[1].object = 0;
    expect_verification("out-of-range object", 0);
    setup(3, 1, 1);
    mir.insns[1].opcode = MIR_OPAQUE + 1;
    expect_verification("unknown opcode", 0);
    setup(3, 1, 2);
    mir.insns[2].opcode = MIR_JUMP;
    mir.insns[2].label = 1;
    expect_verification("missing branch target", 0);
    setup(4, 1, 1);
    mir.insns[2].opcode = MIR_LABEL;
    mir.insns[2].label = 0;
    expect_verification("duplicate label", 0);
    setup(4, 1, 1);
    mir.insns[2].opcode = MIR_CONST;
    mir.insns[2].dst = 0;
    expect_verification("duplicate definition", 0);
    setup(3, 2, 1);
    mir.insns[2].src1 = 1;
    expect_verification("undefined value", 0);
    setup(3, 1, 1);
    mir.insns[1].opcode = MIR_BINARY;
    expect_verification("missing binary operands", 0);
    setup(3, 1, 1);
    mir.count = -1;
    expect_verification("negative instruction count", 0);
    setup(3, 1, 1);
    mir.object_count = 257;
    expect_verification("invalid object count", 0);
    diamond();
    expect_verification("valid diamond PHI", 1);
    diamond();
    mir.insns[10].src1 = 1;
    expect_verification("branch value cannot escape join", 0);
    diamond();
    mir.insns[9].src1 = 2;
    mir.insns[9].src2 = 1;
    expect_verification("PHI operands must dominate their own edges", 0);
    diamond();
    mir.insns[9].phi_pred1 = 0;
    expect_verification("PHI label must identify an incoming edge", 0);
    diamond();
    mir.insns[4].opcode = MIR_NOP;
    expect_verification("NOP cannot define a live PHI operand", 0);
    diamond();
    mir.next_value = 5;
    mir.insns[9].src2 = 4;
    expect_verification("undefined PHI input", 0);
    diamond();
    mir.next_label = 5;
    mir.insns[9].phi_pred2 = 4;
    expect_verification("missing PHI predecessor", 0);
    setup(7, 2, 3);
    mir.insns[2].opcode = MIR_LABEL;
    mir.insns[2].label = 1;
    mir.insns[3].opcode = MIR_PHI;
    mir.insns[3].dst = 1;
    mir.insns[3].src1 = 0;
    mir.insns[3].src2 = 0;
    mir.insns[3].phi_pred1 = 2;
    mir.insns[3].phi_pred2 = 0;
    mir.insns[4].opcode = MIR_RETURN;
    mir.insns[4].src1 = 1;
    mir.insns[5].opcode = MIR_LABEL;
    mir.insns[5].label = 2;
    if (mir_verify_dominance()) {
        fprintf(stderr,
                "FAIL independent dominance accepted missing first PHI predecessor\n");
        ++failures;
    }
    diamond();
    mir.insns[9].phi_pred2 = 1;
    expect_verification("duplicate PHI predecessor", 0);
    setup(6, 2, 2);
    mir.insns[2].opcode = MIR_BRANCH_FALSE;
    mir.insns[2].src1 = 0;
    mir.insns[2].label = 1;
    mir.insns[3].opcode = MIR_LABEL;
    mir.insns[3].label = 1;
    mir.insns[4].opcode = MIR_PHI;
    mir.insns[4].dst = 1;
    mir.insns[4].src1 = 0;
    mir.insns[4].src2 = 0;
    mir.insns[4].phi_pred1 = 0;
    mir.insns[4].phi_pred2 = 1;
    mir.insns[5].src1 = 1;
    expect_verification("duplicate CFG arcs are one PHI predecessor", 0);
    setup(7, 2, 3);
    mir.insns[2].opcode = MIR_BRANCH_FALSE;
    mir.insns[2].src1 = 0;
    mir.insns[2].label = 2;
    mir.insns[3].opcode = MIR_LABEL;
    mir.insns[3].label = 1;
    mir.insns[4].opcode = MIR_LABEL;
    mir.insns[4].label = 2;
    mir.insns[5].opcode = MIR_PHI;
    mir.insns[5].dst = 1;
    mir.insns[5].src1 = 0;
    mir.insns[5].src2 = 0;
    mir.insns[5].phi_pred1 = 1;
    mir.insns[5].phi_pred2 = 2;
    mir.insns[6].src1 = 1;
    expect_verification("duplicate CFG arcs cannot fill both PHI slots", 0);
    setup(11, 2, 5);
    mir.insns[2].opcode = MIR_BRANCH_FALSE;
    mir.insns[2].src1 = 0;
    mir.insns[2].label = 1;
    mir.insns[4].opcode = MIR_LABEL;
    mir.insns[4].label = 1;
    mir.insns[5].opcode = MIR_LABEL;
    mir.insns[5].label = 2;
    mir.insns[6].opcode = MIR_LABEL;
    mir.insns[6].label = 4;
    mir.insns[7].opcode = MIR_PHI;
    mir.insns[7].dst = 1;
    mir.insns[7].src1 = 0;
    mir.insns[7].src2 = 0;
    mir.insns[7].phi_pred1 = 1;
    mir.insns[7].phi_pred2 = 3;
    mir.insns[8].opcode = MIR_LABEL;
    mir.insns[8].label = 3;
    mir.insns[9].opcode = MIR_JUMP;
    mir.insns[9].label = 2;
    expect_verification("shared PHI entry alias accepts multiple arcs", 1);
    setup(8, 3, 3);
    mir.insns[2].opcode = MIR_LABEL;
    mir.insns[2].label = 1;
    mir.insns[3].opcode = MIR_PHI;
    mir.insns[3].dst = 1;
    mir.insns[3].src1 = 0;
    mir.insns[3].src2 = 2;
    mir.insns[3].phi_pred1 = 0;
    mir.insns[3].phi_pred2 = 1;
    mir.insns[4].opcode = MIR_BINARY;
    mir.insns[4].dst = 2;
    mir.insns[4].src1 = 1;
    mir.insns[4].src2 = 0;
    mir.insns[4].immediate = '+';
    mir.insns[4].secondary_offset = TYPE_INT;
    mir.insns[5].opcode = MIR_BRANCH_FALSE;
    mir.insns[5].src1 = 2;
    mir.insns[5].label = 1;
    mir.insns[6].opcode = MIR_LABEL;
    mir.insns[6].label = 2;
    mir.insns[7].src1 = 2;
    expect_verification("valid backedge PHI", 1);
    mir.insns[3].src1 = 2;
    expect_verification("backedge value cannot supply loop entry", 0);
    setup(9, 2, 3);
    mir.insns[2].opcode = MIR_JUMP;
    mir.insns[2].label = 1;
    mir.insns[3].opcode = MIR_LABEL;
    mir.insns[3].label = 2;
    mir.insns[4].opcode = MIR_RETURN;
    mir.insns[4].src1 = 1;
    mir.insns[5].opcode = MIR_LABEL;
    mir.insns[5].label = 1;
    mir.insns[6].opcode = MIR_CONST;
    mir.insns[6].dst = 1;
    mir.insns[7].opcode = MIR_JUMP;
    mir.insns[7].label = 2;
    expect_verification("CFG definition may follow use textually", 1);
    setup(4, 1, 1);
    mir.insns[1].opcode = MIR_UNARY;
    mir.insns[1].src1 = 0;
    expect_verification("ordinary definition cannot use itself", 0);
    diamond();
    mir.insns[10].opcode = MIR_CALL;
    mir.insns[10].src1 = -1;
    mir.next_call_id = 1;
    mir.insns[4].opcode = MIR_ARG;
    mir.insns[4].dst = -1;
    mir.insns[4].src1 = 0;
    mir.insns[9].opcode = MIR_NOP;
    mir.insns[9].src1 = -1;
    mir.insns[9].src2 = -1;
    expect_verification("argument must execute on every call path", 0);
    diamond();
    mir.insns[2].opcode = MIR_JUMP;
    mir.insns[2].label = 1;
    mir.insns[9].src2 = 1;
    expect_verification("unreachable PHI predecessor does not constrain dominance", 1);
    mir.insns[9].phi_pred2 = 0;
    expect_verification("unreachable PHI predecessor must still be real", 0);
    diamond();
    mir.insns[2].opcode = MIR_JUMP;
    mir.insns[2].label = 1;
    mir.insns[9].src1 = 2;
    expect_verification("unreachable definition cannot supply a reachable PHI edge", 0);
    diamond();
    mir.next_call_id = 1;
    mir.insns[9].opcode = MIR_ARG;
    mir.insns[9].dst = -1;
    mir.insns[9].src1 = 1;
    mir.insns[9].src2 = -1;
    mir.insns[10].opcode = MIR_CALL;
    mir.insns[10].src1 = -1;
    expect_verification("argument value must dominate a join call", 0);
    diamond();
    mir.count = 12;
    mir.next_value = 5;
    mir.insns[11] = mir.insns[10];
    mir.insns[10] = mir.insns[9];
    mir.insns[9].opcode = MIR_BINARY;
    mir.insns[9].dst = 4;
    mir.insns[9].src1 = 0;
    mir.insns[9].src2 = 0;
    mir.insns[9].immediate = '+';
    mir.insns[9].secondary_offset = TYPE_INT;
    expect_verification("late PHI retains logical block-entry dominance", 1);
    setup(8, 2, 3);
    mir.insns[2].opcode = MIR_BRANCH_FALSE;
    mir.insns[2].src1 = 0;
    mir.insns[2].label = 2;
    mir.insns[3].opcode = MIR_LABEL;
    mir.insns[3].label = 1;
    mir.insns[4].opcode = MIR_CONST;
    mir.insns[4].dst = 1;
    mir.insns[5].opcode = MIR_LABEL;
    mir.insns[5].label = 2;
    mir.insns[6].opcode = MIR_BRANCH_FALSE;
    mir.insns[6].src1 = 0;
    mir.insns[6].label = 1;
    expect_verification("irreducible CFG with entry-dominating value", 1);
    mir.insns[7].src1 = 1;
    expect_verification("irreducible CFG rejects one-entry definition", 0);
    setup(5, 2, 2);
    mir.insns[1].opcode = MIR_PHI;
    mir.insns[1].dst = 0;
    mir.insns[1].src1 = 1;
    mir.insns[1].src2 = 1;
    mir.insns[1].phi_pred1 = 0;
    mir.insns[1].phi_pred2 = 1;
    mir.insns[2].opcode = MIR_LABEL;
    mir.insns[2].label = 1;
    mir.insns[3].opcode = MIR_CONST;
    mir.insns[3].dst = 1;
    mir.insns[4].opcode = MIR_JUMP;
    mir.insns[4].src1 = -1;
    mir.insns[4].label = 0;
    expect_verification("entry PHI cannot manufacture an initial value", 0);
    promotion_loop(0);
    expect_verification("undefined entry retains memory value", 1);
    if (mir.insns[10].opcode != MIR_LOAD || mir.insns[11].src1 != 2) {
        fprintf(stderr, "FAIL loop backedge invented an entry definition\n");
        ++failures;
    }
    promotion_loop(1);
    expect_verification("initialized entry remains valid through loop", 1);
    setup(4, 1, 1);
    mir.next_call_id = 1;
    mir.insns[2].opcode = MIR_ARG;
    mir.insns[2].src1 = 0;
    expect_verification("orphan argument", 0);
    setup(5, 1, 1);
    mir.next_call_id = 1;
    mir.insns[2].opcode = MIR_CALL;
    mir.insns[3].opcode = MIR_CALL;
    expect_verification("duplicate call identity", 0);
    setup(4, 1, 1);
    mir.next_call_id = 1;
    mir.insns[2].opcode = MIR_CALL;
    strcpy(mir.insns[2].name, "<indirect>");
    expect_verification("indirect call requires a callee value", 0);
    setup(4, 1, 1);
    mir.next_call_id = 1;
    mir.insns[2].opcode = MIR_CALL_AGGREGATE;
    strcpy(mir.insns[2].name, "<indirect>");
    expect_verification("aggregate indirect call requires a callee value", 0);
    callee = add_global("cross_call_home_target", TYPE_INT, SC_FUNC);
    callee->has_proto = 1;
    callee->proto_nargs = 0;
    setup(5, 3, 1);
    mir.next_call_id = 1;
    mir.insns[2].opcode = MIR_CALL;
    mir.insns[2].dst = 1;
    mir.insns[2].secondary_offset = 0;
    strcpy(mir.insns[2].name, callee->name);
    mir.insns[3].opcode = MIR_BINARY;
    mir.insns[3].dst = 2;
    mir.insns[3].src1 = 1;
    mir.insns[3].src2 = 0;
    mir.insns[3].immediate = '+';
    mir.insns[3].secondary_offset = TYPE_INT;
    mir.insns[4].src1 = 2;
    expect_verification("call-crossing allocation control", 1);
    if (mir.allocation_colors[0] != MIR_COLOR_IY &&
        mir.allocation_spills[0] < 0) {
        fprintf(stderr, "FAIL caller-saved home across call\n");
        ++failures;
    }
    callee = add_global("guarded_call_target", TYPE_VOID, SC_FUNC);
    callee->has_proto = 1;
    callee->proto_nargs = 0;
    {
        MirStream *output;
        char text[2048];
        size_t bytes;
        const char *push;
        const char *call;
        const char *pop;
        int emitted;

        diamond();
        mir.count = 12;
        mir.next_call_id = 1;
        mir.insns[11] = mir.insns[10];
        mir.insns[10] = mir.insns[9];
        memset(&mir.insns[9], 0, sizeof(mir.insns[9]));
        mir.insns[9].opcode = MIR_CALL;
        mir.insns[9].src1 = -1;
        mir.insns[9].src2 = -1;
        mir.insns[9].dst = -1;
        mir.insns[9].object = -1;
        mir.insns[9].label = -1;
        mir.insns[9].phi_pred1 = -1;
        mir.insns[9].phi_pred2 = -1;
        mir.insns[9].type = TYPE_VOID;
        mir.insns[9].secondary_offset = 0;
        strcpy(mir.insns[9].name, callee->name);
        if (!mir_verify_and_dump()) {
            fprintf(stderr, "FAIL guarded call allocation control\n");
            ++failures;
        } else if (mir.allocation_colors[3] != MIR_COLOR_DE) {
            fprintf(stderr, "FAIL late PHI guarded call allocation\n");
            ++failures;
        } else {
            output = mir_stream_open();
            if (output == NULL)
                fatal("cannot open guarded call output");
            mir_extrn_begin_attempt();
            emitted = mir_try_emit_homed_scalar_cfg(output);
            mir_stream_rewind(output);
            bytes = mir_stream_read(text, 1, sizeof(text) - 1, output);
            text[bytes] = '\0';
            push = strstr(text, "\tpush de\n");
            call = strstr(text, "\tcall _guarded_call_target\n");
            pop = call != NULL ? strstr(call, "\tpop de\n") : NULL;
            if (!emitted || bytes >= sizeof(text) - 1 ||
                push == NULL || call == NULL || pop == NULL ||
                push >= call || call >= pop) {
                fprintf(stderr, "FAIL guarded call DE preservation\n");
                ++failures;
            }
            mir_stream_close(output);
        }
        clear_liveness();
    }
    {
        unsigned char rematerializable[4] = {0, 1, 1, 0};
        MirStream *output;
        char text[4096];
        size_t bytes;
        const char *push;
        const char *call;
        const char *pop;
        int emitted;

        diamond();
        mir.count = 12;
        mir.return_type = TYPE_LONG;
        mir.next_call_id = 1;
        mir.insns[4].type = TYPE_LONG;
        mir.insns[7].type = TYPE_LONG;
        mir.insns[11] = mir.insns[10];
        mir.insns[11].type = TYPE_LONG;
        mir.insns[10] = mir.insns[9];
        mir.insns[10].type = TYPE_LONG;
        memset(&mir.insns[9], 0, sizeof(mir.insns[9]));
        mir.insns[9].opcode = MIR_CALL;
        mir.insns[9].src1 = -1;
        mir.insns[9].src2 = -1;
        mir.insns[9].dst = -1;
        mir.insns[9].object = -1;
        mir.insns[9].label = -1;
        mir.insns[9].phi_pred1 = -1;
        mir.insns[9].phi_pred2 = -1;
        mir.insns[9].type = TYPE_VOID;
        mir.insns[9].secondary_offset = 0;
        strcpy(mir.insns[9].name, callee->name);
        if (!mir_verify_and_dump()) {
            fprintf(stderr, "FAIL wide guarded call allocation control\n");
            ++failures;
        } else if (!mir_probe_wide_colors_for_homed(
                       rematerializable, 1)) {
            fprintf(stderr, "FAIL wide guarded call allocation probe\n");
            ++failures;
        } else if (mir.allocation_colors[3] != MIR_COLOR_BC_IY) {
            fprintf(stderr, "FAIL late wide PHI guarded call allocation\n");
            ++failures;
        } else {
            output = mir_stream_open();
            if (output == NULL)
                fatal("cannot open wide guarded call output");
            mir_extrn_begin_attempt();
            emitted = mir_try_emit_compacted_regional_homed_cfg(output);
            mir_stream_rewind(output);
            bytes = mir_stream_read(text, 1, sizeof(text) - 1, output);
            text[bytes] = '\0';
            push = strstr(text, "\tpush iy\n\tpush bc\n");
            call = push != NULL
                ? strstr(push, "\tcall _guarded_call_target\n")
                : NULL;
            pop = call != NULL
                ? strstr(call, "\tpop bc\n\tpop iy\n")
                : NULL;
            if (!emitted || bytes >= sizeof(text) - 1 ||
                push == NULL || call == NULL || pop == NULL ||
                push >= call || call >= pop) {
                fprintf(stderr, "FAIL guarded call BC:IY preservation\n");
                ++failures;
            }
            mir_stream_close(output);
        }
        clear_liveness();
    }
    {
        unsigned char rematerializable[4] = {1, 0, 0, 0};

        setup(6, 4, 1);
        mir.return_type = TYPE_LONG;
        mir.next_call_id = 1;
        mir.insns[1].type = TYPE_LONG;
        mir.insns[2].opcode = MIR_BINARY;
        mir.insns[2].dst = 1;
        mir.insns[2].src1 = 0;
        mir.insns[2].src2 = 0;
        mir.insns[2].type = TYPE_LONG;
        mir.insns[2].immediate = '+';
        mir.insns[2].secondary_offset = TYPE_LONG;
        mir.insns[3].opcode = MIR_CALL;
        mir.insns[3].dst = 2;
        mir.insns[3].secondary_offset = 0;
        strcpy(mir.insns[3].name, callee->name);
        mir.insns[4].opcode = MIR_BINARY;
        mir.insns[4].dst = 3;
        mir.insns[4].src1 = 1;
        mir.insns[4].src2 = 0;
        mir.insns[4].type = TYPE_LONG;
        mir.insns[4].immediate = '+';
        mir.insns[4].secondary_offset = TYPE_LONG;
        mir.insns[5].src1 = 3;
        mir.insns[5].type = TYPE_LONG;
        if (!mir_verify_and_dump()) {
            fprintf(stderr, "FAIL wide call-crossing allocation control\n");
            ++failures;
        } else if (!mir_probe_wide_colors_for_homed(
                       rematerializable, 1)) {
            fprintf(stderr, "FAIL wide call-crossing allocation probe\n");
            ++failures;
        } else if (mir.allocation_spills[1] < 0) {
            fprintf(stderr,
                    "FAIL wide value retained caller-clobbered home across call\n");
            ++failures;
        }
        clear_liveness();
    }
    setup(6, 1, 1);
    mir.next_call_id = 1;
    mir.insns[2].opcode = MIR_ARG;
    mir.insns[2].src1 = 0;
    mir.insns[3].opcode = MIR_ARG;
    mir.insns[3].src1 = 0;
    mir.insns[4].opcode = MIR_CALL;
    expect_verification("duplicate argument position", 0);
    setup(5, 1, 1);
    mir.next_call_id = 1;
    mir.insns[2].opcode = MIR_CALL;
    mir.insns[3].opcode = MIR_ARG;
    mir.insns[3].src1 = 0;
    expect_verification("argument after its call", 0);
    callee = add_global("wide_target", TYPE_INT, SC_FUNC);
    callee->has_proto = 1;
    callee->proto_nargs = 1;
    callee->proto_types[0] = TYPE_LONG;
    setup(5, 1, 1);
    mir.next_call_id = 1;
    mir.insns[2].opcode = MIR_ARG;
    mir.insns[2].src1 = 0;
    mir.insns[3].opcode = MIR_CALL;
    strcpy(mir.insns[3].name, "wide_target");
    expect_verification("incorrect prototype argument type", 0);
    mir.insns[2].type = TYPE_LONG;
    expect_verification("argument ABI widening", 1);
    mir.insns[2].opcode = MIR_NOP;
    mir.insns[2].src1 = -1;
    expect_verification("known prototype requires its argument", 0);
    mir.insns[2].opcode = MIR_ARG;
    mir.insns[2].src1 = 0;
    mir.insns[2].immediate = 1;
    expect_verification("known prototype rejects excess argument position", 0);
    callee->proto_variadic = 1;
    expect_verification("variadic call cannot omit fixed argument", 0);
    mir.insns[2].immediate = 0;
    expect_verification("variadic call with fixed argument only", 1);
    setup(6, 1, 1);
    mir.next_call_id = 1;
    mir.insns[2].opcode = MIR_ARG;
    mir.insns[2].src1 = 0;
    mir.insns[2].type = TYPE_LONG;
    mir.insns[3].opcode = MIR_ARG;
    mir.insns[3].src1 = 0;
    mir.insns[3].immediate = 1;
    mir.insns[4].opcode = MIR_CALL;
    strcpy(mir.insns[4].name, "wide_target");
    expect_verification("variadic call with extra argument", 1);
    mir.insns[3].immediate = 2;
    expect_verification("variadic argument positions must be contiguous", 0);
    mir.insns[3].immediate = 1;
    callee->proto_variadic = 0;
    expect_verification("nonvariadic call rejects extra argument", 0);
    callee->has_proto = 0;
    expect_verification("unprototyped call permits extra arguments", 1);
    mir.insns[2].immediate = 1;
    mir.insns[3].immediate = 0;
    expect_verification("argument records may be in reverse order", 1);
    mir.insns[2].immediate = 1000000;
    expect_verification("unprototyped argument positions cannot be sparse", 0);
    callee->has_proto = 1;
    callee->proto_nargs = 0;
    setup(4, 1, 1);
    mir.next_call_id = 1;
    mir.insns[2].opcode = MIR_CALL;
    strcpy(mir.insns[2].name, "wide_target");
    expect_verification("void parameter list accepts no arguments", 1);
    callee = add_global("callback", TYPE_INT | TYPE_PTR, SC_GLOBAL);
    callee->has_proto = 1;
    callee->is_funcptr = 1;
    callee->proto_nargs = 1;
    callee->proto_types[0] = TYPE_LONG;
    setup(6, 2, 1);
    mir.next_call_id = 1;
    mir.insns[2].opcode = MIR_LOAD;
    mir.insns[2].type = TYPE_INT | TYPE_PTR;
    mir.insns[2].dst = 1;
    strcpy(mir.insns[2].name, "callback");
    mir.insns[3].opcode = MIR_ARG;
    mir.insns[3].src1 = 0;
    mir.insns[4].opcode = MIR_CALL;
    mir.insns[4].src1 = 1;
    strcpy(mir.insns[4].name, "<indirect>");
    expect_verification("incorrect indirect argument type", 0);
    mir.insns[3].type = TYPE_LONG;
    expect_verification("indirect argument ABI widening", 1);
    mir.insns[3].opcode = MIR_NOP;
    mir.insns[3].src1 = -1;
    expect_verification("indirect prototype requires its argument", 0);
    setup_phi_indirect_call(1, 0, 1, 0, TYPE_LONG);
    expect_verification("PHI callback rejects excess argument", 0);
    setup_phi_indirect_call(1, 1, 1, 1, TYPE_LONG);
    expect_verification("PHI callback accepts matching prototype", 1);
    mir.insns[10].type = TYPE_INT;
    mir.insns[11].type = TYPE_INT;
    expect_verification("PHI callback rejects incorrect argument type", 0);
    setup_phi_indirect_call(1, 1, 1, 2, TYPE_LONG);
    expect_verification("conflicting PHI callback prototypes remain unknown", 1);
    setup_phi_indirect_call(1, 1, 0, 0, TYPE_LONG);
    expect_verification("partly unprototyped PHI callback remains unknown", 1);
    setup_phi_indirect_call(0, 0, 1, 1, TYPE_LONG);
    expect_verification("reverse unprototyped PHI callback remains unknown", 1);
    setup_phi_indirect_call(1, 1, 1, 1, TYPE_LONG);
    mir.declared_proto_variadic[1] = 1;
    expect_verification("variadic PHI callback conflict remains unknown", 1);
    mir.declared_proto_variadic[1] = 0;
    mir.declared_funcptr_return_types[1] = TYPE_LONG;
    expect_verification("return-type PHI callback conflict remains unknown", 1);
    mir.declared_funcptr_return_types[1] = TYPE_INT;
    mir.declared_proto_types[1][0] = TYPE_INT;
    expect_verification("parameter-type PHI callback conflict remains unknown", 1);
    {
        struct Sym *left_function =
            add_global("phi_direct_left", TYPE_INT, SC_FUNC);
        struct Sym *right_function =
            add_global("phi_direct_right", TYPE_INT, SC_FUNC);

        left_function->has_proto = 1;
        left_function->proto_nargs = 0;
        right_function->has_proto = 1;
        right_function->proto_nargs = 0;
        setup_phi_indirect_call(0, 0, 0, 0, TYPE_LONG);
        mir.insns[4].opcode = MIR_ADDRESS;
        strcpy(mir.insns[4].name, left_function->name);
        mir.insns[7].opcode = MIR_ADDRESS;
        strcpy(mir.insns[7].name, right_function->name);
        expect_verification("PHI function designators reject excess argument", 0);
    }
    {
        struct Sym recorded_callback;
        struct Sym *fallback_callback;

        memset(&recorded_callback, 0, sizeof(recorded_callback));
        recorded_callback.type = TYPE_INT | TYPE_PTR;
        recorded_callback.storage = SC_LOCAL;
        recorded_callback.is_funcptr = 1;
        recorded_callback.funcptr_return_type = TYPE_INT;
        recorded_callback.has_proto = 1;
        recorded_callback.proto_nargs = 1;
        recorded_callback.proto_types[0] = TYPE_LONG;
        setup_recorded_indirect_call(&recorded_callback, TYPE_INT);
        expect_verification("recorded indirect call argument ABI", 0);
        mir.insns[3].type = TYPE_LONG;
        expect_verification("recorded indirect call matching ABI", 1);
        mir.insns[3].opcode = MIR_NOP;
        mir.insns[3].src1 = -1;
        expect_verification("recorded indirect call arity", 0);
        fallback_callback = add_global(
            "recorded_fallback_callback", TYPE_INT | TYPE_PTR, SC_GLOBAL);
        fallback_callback->is_funcptr = 1;
        fallback_callback->funcptr_return_type = TYPE_INT;
        fallback_callback->has_proto = 1;
        fallback_callback->proto_nargs = 1;
        fallback_callback->proto_types[0] = TYPE_LONG;
        recorded_callback.has_proto = 0;
        setup_recorded_indirect_call(&recorded_callback, TYPE_INT);
        mir.insns[2].opcode = MIR_LOAD;
        strcpy(mir.insns[2].name, fallback_callback->name);
        expect_verification(
            "recorded unprototyped call overrides inferred prototype", 1);
    }
    {
        struct Sym local_callback;
        memset(&local_callback, 0, sizeof(local_callback));
        strcpy(local_callback.name, "local_callback");
        local_callback.type = TYPE_INT | TYPE_PTR;
        local_callback.storage = SC_PARAM;
        local_callback.offset = 4;
        local_callback.is_funcptr = 1;
        local_callback.has_proto = 1;
        local_callback.proto_nargs = 1;
        local_callback.proto_variadic = 1;
        local_callback.proto_types[0] = TYPE_LONG;
        setup(7, 2, 1);
        mir_note_declared_symbol(&local_callback);
        mir.next_call_id = 1;
        mir.insns[2].opcode = MIR_PARAM;
        mir.insns[2].dst = 1;
        mir.insns[2].type = local_callback.type;
        strcpy(mir.insns[2].name, local_callback.name);
        mir.insns[3].opcode = MIR_ARG;
        mir.insns[3].src1 = 0;
        mir.insns[3].type = TYPE_LONG;
        mir.insns[4].opcode = MIR_ARG;
        mir.insns[4].src1 = 0;
        mir.insns[4].immediate = 1;
        mir.insns[5].opcode = MIR_CALL;
        mir.insns[5].src1 = 1;
        strcpy(mir.insns[5].name, "<indirect>");
        expect_verification("local variadic callback retains fixed prefix", 1);
        mir.insns[3].immediate = 2;
        expect_verification("local variadic callback rejects missing fixed prefix", 0);
        mir.insns[3].immediate = 0;
        local_callback.proto_variadic = 0;
        mir_note_declared_symbol(&local_callback);
        expect_verification("local fixed callback rejects extra argument", 0);
        mir.insns[4].opcode = MIR_NOP;
        mir.insns[4].src1 = -1;
        expect_verification("local fixed callback accepts exact arity", 1);
    }
    {
        struct Sym local_callback;
        callee = add_global("shadow_callback", TYPE_INT | TYPE_PTR, SC_GLOBAL);
        callee->has_proto = 1;
        callee->is_funcptr = 1;
        callee->proto_nargs = 2;
        callee->proto_types[0] = TYPE_LONG;
        callee->proto_types[1] = TYPE_LONG;
        memset(&local_callback, 0, sizeof(local_callback));
        strcpy(local_callback.name, callee->name);
        local_callback.type = TYPE_INT | TYPE_PTR;
        local_callback.storage = SC_PARAM;
        local_callback.offset = 4;
        local_callback.is_funcptr = 1;
        setup(6, 2, 1);
        mir_note_declared_symbol(&local_callback);
        mir.next_call_id = 1;
        mir.insns[2].opcode = MIR_PARAM;
        mir.insns[2].dst = 1;
        mir.insns[2].type = local_callback.type;
        strcpy(mir.insns[2].name, local_callback.name);
        mir.insns[3].opcode = MIR_ARG;
        mir.insns[3].src1 = 0;
        mir.insns[4].opcode = MIR_CALL;
        mir.insns[4].src1 = 1;
        strcpy(mir.insns[4].name, "<indirect>");
        expect_verification(
            "unprototyped local callback ignores same-named global prototype", 1);
    }
    printf("MIR verifier failures=%d\n", failures);
    return failures != 0;
}
