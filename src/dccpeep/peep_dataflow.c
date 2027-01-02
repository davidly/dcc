/**
 * @file peep_dataflow.c
 * @brief Builds dccpeep's versioned CFG and backward liveness solution.
 *
 * @par Role
 * Derives per-function successors and basic blocks, then solves register and
 * flag liveness against the current line-program version for safety queries.
 *
 * @par Key entry points
 * peep_flow_line(), peep_basic_block(), peep_basic_block_count(),
 * peep_registers_dead_after(), and peep_flags_dead_after().
 *
 * @par Boundary
 * peep_effects.c classifies individual instructions and
 * peep_control_flow.c owns shared textual label indexes. This module never
 * mutates the line program, and unknown effects remain fully live.
 */
#include "dccpeep_internal.h"

#define PEEP_ALL_REGISTERS ((1u << 10) - 1u)
#define PEEP_ALL_FLAGS (PEEP_FLAG_C | PEEP_FLAG_Z | PEEP_FLAG_S | PEEP_FLAG_PV)

static int is_return_line(const char *line)
{
    char clean[MAX_LINE];

    strip_peep_comment_lower_copy(clean, line);
    return !strcmp(clean, "ret") || !strcmp(clean, "reti") ||
           !strcmp(clean, "retn") || !strncmp(clean, "ret ", 4);
}

static int parse_branch(const char *line, char *target, int *conditional)
{
    char clean[MAX_LINE];
    const char *comma;

    strip_peep_comment_copy(clean, line);
    if (strncmp(clean, "jp ", 3) && strncmp(clean, "jr ", 3) &&
        strncmp(clean, "djnz ", 5))
        return 0;
    if (!strncmp(clean, "djnz ", 5)) {
        const char *p = clean + 5;
        while (*p == ' ' || *p == '\t') ++p;
        if (!*p || strlen(p) >= 128)
            return 0;
        strcpy(target, p);
        *conditional = 1;
        return 1;
    }
    if (!jump_target_any(clean, target))
        return 0;
    comma = strchr(clean + 3, ',');
    *conditional = comma != NULL;
    return 1;
}

static void ensure_flow_capacity(PeepIndexes *indexes)
{
    if (indexes->flow_line_capacity < nlines) {
        PeepFlowLine *flow_lines = (PeepFlowLine *)realloc(
            indexes->flow_lines, (size_t)nlines * sizeof(*flow_lines));
        PeepBasicBlock *blocks = (PeepBasicBlock *)realloc(
            indexes->blocks, (size_t)nlines * sizeof(*blocks));
        if (nlines && (!flow_lines || !blocks)) {
            fprintf(stderr, "out of memory\n");
            exit(1);
        }
        indexes->flow_lines = flow_lines;
        indexes->blocks = blocks;
        indexes->flow_line_capacity = nlines;
        indexes->block_capacity = nlines;
    }
}

static void add_successor(PeepFlowLine *flow, int line)
{
    int i;

    if (line < 0 || line >= nlines)
        return;
    for (i = 0; i < flow->successor_count; ++i)
        if (flow->successors[i] == line)
            return;
    if (flow->successor_count < 256)
        flow->successors[flow->successor_count++] = line;
}

/* Recover the targets of dcc's canonical adjacent jump table:
 *
 *     ld de,Ltable
 *     ...
 *     jp (hl)
 * Ltable:
 *     dw Lcase0
 *     ...
 *
 * The indirect jump otherwise looks like an unknown function exit and makes
 * every register artificially live. The table is data, not executable
 * fallthrough, and every entry names a label in the same function. */
static int add_local_jump_table_successors(
    PeepFlowLine *flow, int line, int start, int end,
    unsigned char *leaders)
{
    char clean[MAX_LINE];
    int scan;
    int entries = 0;

    if (!peep_local_jump_table_dispatch(line, start, end))
        return 0;
    for (scan = line + 2; scan < end; ++scan) {
        char target[128];
        int target_line;

        strip_peep_comment_copy(clean, lines[scan]);
        if (strncmp(clean, "dw ", 3) != 0)
            break;
        if (strlen(clean + 3) >= sizeof(target))
            return 0;
        strcpy(target, clean + 3);
        target_line = find_label_line_in_range(target, start, end);
        if (target_line < 0)
            return 0;
        add_successor(flow, target_line);
        leaders[target_line] = 1;
        ++entries;
    }
    return entries > 0;
}

static void build_function_flow(int start, int end, unsigned char *leaders)
{
    PeepIndexes *indexes = &peep_context.indexes;
    int i;

    if (start >= end)
        return;
    leaders[start] = 1;
    for (i = start; i < end; ++i) {
        PeepFlowLine *flow = &indexes->flow_lines[i];
        char target[128];
        int conditional;
        int target_line;

        if (add_local_jump_table_successors(
                flow, i, start, end, leaders)) {
            if (i + 1 < end)
                leaders[i + 1] = 1;
        } else if (parse_branch(lines[i], target, &conditional)) {
            target_line = find_label_line_in_range(target, start, end);
            if (target_line >= 0) {
                add_successor(flow, target_line);
                leaders[target_line] = 1;
            } else {
                flow->leaves = 1;
            }
            if (conditional && i + 1 < end)
                add_successor(flow, i + 1);
            if (i + 1 < end)
                leaders[i + 1] = 1;
        } else if (!is_return_line(lines[i]) && i + 1 < end) {
            add_successor(flow, i + 1);
        }
        if (starts_label(lines[i]))
            leaders[i] = 1;
    }
}

static void build_blocks(unsigned char *leaders, int start, int end)
{
    PeepIndexes *indexes = &peep_context.indexes;
    int i = start;

    while (i < end) {
        int block_start = i;
        int block_index = indexes->block_count++;
        PeepBasicBlock *block = &indexes->blocks[block_index];

        ++i;
        while (i < end && !leaders[i])
            ++i;
        block->start = block_start;
        block->end = i;
        block->function_start = start;
        block->function_end = end;
        while (block_start < i)
            indexes->flow_lines[block_start++].block = block_index;
    }
}

int peep_function_has_local_calls(int start, int end)
{
    int i;

    for (i = start; i < end; ++i) {
        const PeepLineInfo *info = peep_line_info(i);

        if (info->opcode == PEEP_OPCODE_CALL &&
            (!strncmp(lines[i], "call L", 6) || strstr(lines[i], ",L")))
            return 1;
    }
    return 0;
}

/* Registers live at a plain return. dcc's own code returns in HL or DE:HL,
 * leaving A as scratch. Subroutines local to a function, hand-scheduled
 * bodies and the MinMax that pass_minmax_return_score_in_a builds return
 * bytes in A, so functions containing them keep every register live. */
static unsigned return_registers(int start, int end)
{
    int marked = 0;
    int i;

    if (peep_function_has_local_calls(start, end))
        return PEEP_ALL_REGISTERS;
    for (i = start; i < end; ++i) {
        if (!strcmp(lines[i], ";@dcc.frame-cacheable"))
            marked = 1;
        else if (!strcmp(lines[i], "_MinMax:") ||
                 !strncmp(lines[i], "; MIR ", 6) ||
                 !strncmp(lines[i], ";@dcc.mir exact-kernel", 22))
            return PEEP_ALL_REGISTERS;
    }
    return marked ? PEEP_ALL_REGISTERS & ~(unsigned)PEEP_REG_A
                  : PEEP_ALL_REGISTERS;
}

static void solve_liveness(int start, int end)
{
    PeepIndexes *indexes = &peep_context.indexes;
    /* C functions and the runtime entries compiled code calls exchange no
     * flags; a subroutine local to one function has no such convention. */
    unsigned boundary_flags =
        peep_function_has_local_calls(start, end) ? PEEP_ALL_FLAGS : 0;
    unsigned returned = return_registers(start, end);
    int changed;

    do {
        int i;
        changed = 0;
        for (i = end - 1; i >= start; --i) {
            PeepFlowLine *flow = &indexes->flow_lines[i];
            const PeepLineInfo *info = peep_line_info(i);
            int plain_return = info->opcode == PEEP_OPCODE_RET && eq(i, "ret");
            unsigned live_out = flow->successor_count && !flow->leaves ? 0
                : plain_return ? returned : PEEP_ALL_REGISTERS;
            unsigned flags_out = flow->successor_count && !flow->leaves ? 0
                : plain_return ? boundary_flags : PEEP_ALL_FLAGS;
            unsigned reads, writes, flags_read, flags_written;
            unsigned live_in, flags_in;
            int successor;

            for (successor = 0; successor < flow->successor_count; ++successor) {
                const PeepFlowLine *next =
                    &indexes->flow_lines[flow->successors[successor]];
                live_out |= next->live_in;
                flags_out |= next->flags_live_in;
            }
            reads = info->effects.reads;
            writes = info->effects.writes;
            flags_read = info->effects.flags_read;
            flags_written = info->effects.flags_written;
            if (info->effects.unknown &&
                strcmp(info->mnemonic, "ex") == 0) {
                char clean[MAX_LINE];

                strip_peep_comment_copy(clean, lines[i]);
                if (strcmp(clean, "ex de,hl") == 0) {
                    /* Exact transfer: the exchange is a permutation of
                     * D/E and H/L liveness and leaves flags untouched. */
                    unsigned swapped =
                        live_out & ~(PEEP_REG_DE | PEEP_REG_HL);
                    if (live_out & PEEP_REG_D) swapped |= PEEP_REG_H;
                    if (live_out & PEEP_REG_E) swapped |= PEEP_REG_L;
                    if (live_out & PEEP_REG_H) swapped |= PEEP_REG_D;
                    if (live_out & PEEP_REG_L) swapped |= PEEP_REG_E;
                    live_in = swapped;
                    flags_in = flags_out;
                    goto record;
                }
            }
            if (info->effects.unknown) {
                char clean[MAX_LINE];

                strip_peep_comment_copy(clean, lines[i]);
                if (flow->successor_count > 0 &&
                    strcmp(clean, "jp (hl)") == 0) {
                    /* A recovered local jump table is an ordinary indirect
                     * branch through HL, not an unknown call boundary. */
                    reads |= PEEP_REG_H | PEEP_REG_L;
                } else {
                    reads |= PEEP_ALL_REGISTERS;
                    writes |= PEEP_ALL_REGISTERS;
                    if (strcmp(clean, "exx") != 0 &&
                        strcmp(clean, "ex (sp),hl") != 0) {
                        flags_read |= strcmp(info->mnemonic, "call") == 0 &&
                                      strchr(clean, ',') == NULL
                            ? boundary_flags : PEEP_ALL_FLAGS;
                        flags_written |= PEEP_ALL_FLAGS;
                    }
                }
            }
            live_in = reads | (live_out & ~writes);
            flags_in = flags_read | (flags_out & ~flags_written);
        record:
            if (flow->live_in != live_in || flow->live_out != live_out ||
                flow->flags_live_in != flags_in ||
                flow->flags_live_out != flags_out) {
                flow->live_in = live_in;
                flow->live_out = live_out;
                flow->flags_live_in = flags_in;
                flow->flags_live_out = flags_out;
                changed = 1;
            }
        }
    } while (changed);
}

static void rebuild_flow(void)
{
    PeepIndexes *indexes = &peep_context.indexes;
    unsigned char *leaders;
    int function_index;
    int unused_start;
    int unused_end;

    if (indexes->flow_version == peep_context.program_version &&
        indexes->flow_lines)
        return;
    ensure_flow_capacity(indexes);
    /* Not memset: a line has room for 256 successors. */
    for (function_index = 0; function_index < nlines; ++function_index) {
        PeepFlowLine *flow = &indexes->flow_lines[function_index];

        flow->successor_count = 0;
        flow->leaves = 0;
        flow->block = -1;
        flow->live_in = flow->live_out = 0;
        flow->flags_live_in = flow->flags_live_out = 0;
    }
    leaders = (unsigned char *)calloc((size_t)nlines, 1);
    if (nlines && !leaders) {
        fprintf(stderr, "out of memory\n");
        exit(1);
    }

    peep_indexed_function_bounds(0, 1, &unused_start, &unused_end);
    indexes->block_count = 0;
    if (indexes->all_function_count == 0) {
        build_function_flow(0, nlines, leaders);
        build_blocks(leaders, 0, nlines);
        solve_liveness(0, nlines);
    }
    for (function_index = 0;
         function_index < indexes->all_function_count;
         ++function_index) {
        int start = indexes->all_functions[function_index];
        int end = function_index + 1 < indexes->all_function_count
                ? indexes->all_functions[function_index + 1] : nlines;
        build_function_flow(start, end, leaders);
        build_blocks(leaders, start, end);
        solve_liveness(start, end);
    }
    free(leaders);
    indexes->flow_version = peep_context.program_version;
}

const PeepFlowLine *peep_flow_line(int line)
{
    if (line < 0 || line >= nlines)
        return NULL;
    rebuild_flow();
    return &peep_context.indexes.flow_lines[line];
}

const PeepBasicBlock *peep_basic_block(int block)
{
    rebuild_flow();
    if (block < 0 || block >= peep_context.indexes.block_count)
        return NULL;
    return &peep_context.indexes.blocks[block];
}

int peep_basic_block_count(void)
{
    rebuild_flow();
    return peep_context.indexes.block_count;
}

int peep_registers_dead_after(int line, unsigned registers)
{
    const PeepFlowLine *flow = peep_flow_line(line);
    return flow && !(flow->live_out & registers);
}

int peep_flags_dead_after(int line, unsigned flags)
{
    const PeepFlowLine *flow = peep_flow_line(line);
    return flow && !(flow->flags_live_out & flags);
}
