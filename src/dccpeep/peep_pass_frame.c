/**
 * @file peep_pass_frame.c
 * @brief Function-wide frame-slot value reuse, narrowing and dead-state removal.
 *
 * @par Role
 * Numbers the byte values held by A-L and by every (ix+d) slot, carrying them
 * across forward control flow, and uses them to drop reloads and stores of a
 * value already in place, to copy from a register instead of the frame, and to
 * test or compare one byte where the other is only its zero or sign extension.
 * A backward slot-liveness solution then removes stores no path reads again.
 *
 * @par Key entry points
 * pass_frame_values() runs both stages to a bounded fixed point.
 * pass_forward_byte_through_a() loads A directly where another register was
 * only the way there; it follows frame elimination, which recognizes the
 * two-register parameter loads it breaks up.
 *
 * @par Boundary
 * Only functions dcc marks ";@dcc.frame-cacheable" are changed. The
 * ";@dcc.frame-objects" line lists the slots a pointer can reach; without it,
 * or after a frame address outside those ranges, every slot is assumed
 * reachable. Each stage plans its edits for every function before applying
 * any, so the shared line and flow analyses are rebuilt once per stage, not
 * once per function; value state is kept per block, not per line.
 */
#include "dccpeep_internal.h"

#define SLOT_COUNT 256
#define SLOT_BIAS 128
#define REGISTER_COUNT 7
#define LOCATION_COUNT (REGISTER_COUNT + SLOT_COUNT)
#define FIRST_VALUE 257             /* 1..256 number the constant bytes */
#define MAX_ROUNDS 8
#define SLOT_WORDS (SLOT_COUNT / 32)
#define ALL_FLAGS (PEEP_FLAG_C | PEEP_FLAG_Z | PEEP_FLAG_S | PEEP_FLAG_PV)

enum { LOC_A, LOC_B, LOC_C, LOC_D, LOC_E, LOC_H, LOC_L };
static const char register_names[REGISTER_COUNT + 1] = "abcdehl";

typedef struct FrameState {
    int value[LOCATION_COUNT];      /* 0 = not known */
    int carry_sign_of;              /* carry holds this value's sign bit */
} FrameState;

typedef struct FrameFunction {
    int start;
    int end;
    unsigned char escaped[SLOT_COUNT];
} FrameFunction;

/* The stage's planned replacements and deletions, by line. */
static char **planned_edits;
static unsigned char *planned_removals;
static int planned_changes;

/* sign_extension[v] is the value holding v's sign byte, or 0. */
static int *sign_extension;
static int value_count;
static int value_capacity;

static int new_value(void)
{
    if (value_count == value_capacity) {
        int capacity = value_capacity ? value_capacity * 2 : 4096;
        int *grown = (int *)realloc(sign_extension,
                                    (size_t)capacity * sizeof(*grown));

        if (!grown) {
            fprintf(stderr, "out of memory\n");
            exit(1);
        }
        sign_extension = grown;
        value_capacity = capacity;
    }
    sign_extension[value_count] = 0;
    return value_count++;
}

static void reset_values(void)
{
    int byte;

    value_count = 0;
    while (value_count < FIRST_VALUE)
        new_value();
    for (byte = 0; byte < 256; ++byte)
        sign_extension[byte + 1] = byte < 128 ? 1 : 256;
}

static int constant_value(long number)
{
    return (int)(number & 255) + 1;
}

static int value_is_constant(int value)
{
    return value > 0 && value < FIRST_VALUE;
}

static int value_at(FrameState *state, int location)
{
    if (state->value[location] == 0)
        state->value[location] = new_value();
    return state->value[location];
}

static int sign_of(int value)
{
    if (sign_extension[value] == 0) {
        int extension = new_value();
        sign_extension[value] = extension;
    }
    return sign_extension[value];
}

/* The location of a byte operand: a register or a numeric (ix+d) slot. */
static int operand_location(const PeepOperand *operand)
{
    int index;

    if (operand->kind == PEEP_OPERAND_FRAME && operand->frame_offset_valid &&
        operand->frame_offset >= -128 && operand->frame_offset <= 127)
        return REGISTER_COUNT + SLOT_BIAS + operand->frame_offset;
    if (operand->kind == PEEP_OPERAND_REGISTER)
        for (index = 0; index < REGISTER_COUNT; ++index)
            if (operand->registers == (1u << index))
                return index;
    return -1;
}

static int is_iy_memory(const PeepLineInfo *info)
{
    return (info->left.kind == PEEP_OPERAND_INDIRECT &&
            (info->left.registers & PEEP_REG_IY)) ||
           (info->right.kind == PEEP_OPERAND_INDIRECT &&
            (info->right.registers & PEEP_REG_IY));
}

/* ------------------------------------------------------------------ */
/* Function eligibility and escaped slots                             */

static void escape_range(FrameFunction *function, long offset, long size)
{
    long slot;

    for (slot = offset < -128 ? -128 : offset;
         slot < offset + size && slot <= 127; ++slot)
        function->escaped[slot + SLOT_BIAS] = 1;
}

/* Parse the "off:size ..." of a note; ranges[] receives pairs. */
int peep_parse_frame_ranges(const char *at, long ranges[][2], int limit)
{
    int count = 0;

    while (*at) {
        char *end;
        long offset, size;

        while (*at == ' ') ++at;
        if (!*at) break;
        offset = strtol(at, &end, 10);
        if (end == at || *end != ':' || count == limit) return -1;
        at = end + 1;
        size = strtol(at, &end, 10);
        if (end == at || size <= 0) return -1;
        at = end;
        ranges[count][0] = offset;
        ranges[count][1] = size;
        ++count;
    }
    return count;
}

/* Decode the constant frame address built after "push ix" at `line`:
 * "pop hl" then "ld de,N / add hl,de" or an inc/dec chain, or the indexed
 * "pop de / add hl,de" followed or preceded by the constant. */
static int formed_frame_address(int line, int start, int end, long *offset)
{
    char number[64];
    char *stop;
    long total = 0;
    int found = 0;
    int at = line + 2;

    if (line + 2 >= end)
        return 0;
    if (eq(line + 1, "pop de")) {
        if (!eq(at, "add hl,de"))
            return 0;
        if (line > start &&
            parse_ld_hl_imm(lines[line - 1], number, sizeof(number))) {
            total = strtol(number, &stop, 0);
            if (*stop) return 0;
            found = 1;
        }
        ++at;
    } else if (!eq(line + 1, "pop hl")) {
        return 0;
    }
    for (; at < end; ++at) {
        if (at + 1 < end && eq(at + 1, "add hl,de") &&
            parse_ld_de_imm(lines[at], number, sizeof(number))) {
            long delta = strtol(number, &stop, 0);

            if (*stop) break;
            total += delta > 32767 ? delta - 65536 : delta;
            ++at;
        } else if (eq(at, "inc hl")) {
            ++total;
        } else if (eq(at, "dec hl")) {
            --total;
        } else {
            break;
        }
        found = 1;
    }
    *offset = total > 32767 ? total - 65536 : total;
    return found;
}

/* HL still holds the new SP after an allocation. The prologue's copy is
 * scratch to a following call, which takes its arguments on the stack. */
static int allocation_base_is_unused(int line, int end, int in_prologue)
{
    int first = line;

    for (; line < end; ++line) {
        const PeepLineInfo *info = peep_line_info(line);

        if (info->kind == PEEP_LINE_LABEL)
            return 0;
        if (info->kind != PEEP_LINE_INSTRUCTION)
            continue;
        if (!in_prologue)
            break;
        if (info->opcode == PEEP_OPCODE_CALL)
            return 1;
        if (info->effects.unknown || info->effects.control_flow ||
            ((info->effects.reads | info->effects.writes) & PEEP_REG_HL))
            break;
    }
    return line < end && peep_registers_dead_after(first - 1, PEEP_REG_HL);
}

/* "add hl,sp" at `line` forms an address that only reads the stack: HL steps
 * and loads until it is overwritten or dead, and never reaches a store. */
static int stack_address_only_reads(int line, int end)
{
    unsigned held = PEEP_REG_HL;

    while (++line < end) {
        const PeepLineInfo *info = peep_line_info(line);
        unsigned reads = info->effects.reads & held;

        if (info->kind == PEEP_LINE_COMMENT || info->kind == PEEP_LINE_BLANK)
            continue;
        if (info->opcode == PEEP_OPCODE_CALL &&
            peep_call_uses_stack_args_only(lines[line]))
            return 1;
        if (info->kind != PEEP_LINE_INSTRUCTION || info->effects.unknown ||
            info->effects.control_flow)
            return 0;
        if (eq(line, "inc hl") || eq(line, "dec hl"))
            continue;
        if (reads && (info->effects.memory_written ||
                      !(info->effects.memory_read & PEEP_MEM_INDIRECT)))
            return 0;
        held &= ~info->effects.writes;
        if (!held || peep_registers_dead_after(line, held))
            return 1;
    }
    return 0;
}

/* With stack_reads, accept functions that read their stack through SP. Such a
 * read may see any slot, so the caller must not remove a store as unread. */
static int prepare_function(FrameFunction *function, int stack_reads)
{
    static const char marker[] = PEEP_FRAME_OBJECTS;
    long ranges[64][2];
    int range_count = -1;
    int cacheable = 0, prologue = -1, everything = 0;
    int line, range;

    memset(function->escaped, 0, sizeof(function->escaped));
    for (line = function->start; line < function->end; ++line) {
        const PeepLineInfo *info = peep_line_info(line);

        if (info->kind == PEEP_LINE_OPAQUE)
            return 0;
        if (info->kind == PEEP_LINE_COMMENT) {
            /* Hand-scheduled bodies lay out their own frame, and volatile
             * slots keep every access. */
            if (strstr(lines[line], "@dcc.mir exact-kernel") ||
                !strncmp(lines[line], "; MIR ", 6) ||
                strstr(lines[line], "@dcc.volatile-parameter"))
                return 0;
            if (strstr(lines[line], "@dcc.frame-cacheable"))
                cacheable = 1;
            else if (!strncmp(lines[line], marker, sizeof(marker) - 1))
                range_count = peep_parse_frame_ranges(
                    lines[line] + sizeof(marker) - 1, ranges, (int)(sizeof(ranges) / sizeof(ranges[0])));
            continue;
        }
        if (prologue < 0 && eq(line, "push ix") &&
            eq(line + 1, "ld ix,0") && eq(line + 2, "add ix,sp"))
            prologue = line;
    }
    if (!cacheable || prologue < 0 ||
        peep_function_has_local_calls(function->start, function->end))
        return 0;
    for (range = 0; range < range_count; ++range)
        escape_range(function, ranges[range][0], ranges[range][1]);

    for (line = function->start; line < function->end; ++line) {
        const PeepLineInfo *info = peep_line_info(line);

        if (info->kind != PEEP_LINE_INSTRUCTION)
            continue;
        if (line > prologue && line <= prologue + 2)
            continue;
        if (info->opcode == PEEP_OPCODE_CALL && strstr(lines[line], "setjmp"))
            return 0;
        if (strstr(lines[line], "@dcc.volatile-access"))
            return 0;
        if (eq(line, "jp (hl)") && peep_flow_line(line)->successor_count == 0)
            return 0;
        /* SP-relative addressing is understood only as frame allocation. */
        if (!strcmp(info->mnemonic, "add") && info->right.registers == PEEP_REG_SP) {
            if (stack_reads && eq(line, "add hl,sp") &&
                stack_address_only_reads(line, function->end))
                continue;
            if (!eq(line, "add hl,sp") || !eq(line + 1, "ld sp,hl") ||
                !allocation_base_is_unused(line + 2, function->end,
                                           line == prologue + 4 +
                                               eq(prologue + 3, "push iy")))
                return 0;
            continue;
        }
        /* Any other definition of IX would rebase every slot. */
        if ((info->effects.writes & PEEP_REG_IX) && !eq(line, "pop ix"))
            return 0;
        if (eq(line, "push ix") && line != prologue) {
            long offset;
            int listed = 0;

            if (formed_frame_address(line, function->start, function->end,
                                     &offset))
                for (range = 0; range < range_count; ++range)
                    if (offset >= ranges[range][0] &&
                        offset < ranges[range][0] + ranges[range][1])
                        listed = 1;
            if (!listed)
                everything = 1;
        }
    }
    if (everything)
        memset(function->escaped, 1, sizeof(function->escaped));
    return 1;
}

/* For other passes: the slots of a function a pointer can reach, or 0 when
 * its frame does not follow the conventions slot reasoning depends on. */
int peep_frame_slots_escaping(int start, int end, unsigned char *escaped)
{
    FrameFunction function;

    function.start = start;
    function.end = end;
    if (!prepare_function(&function, 1))
        return 0;
    memcpy(escaped, function.escaped, SLOT_COUNT);
    return 1;
}

/* ------------------------------------------------------------------ */
/* Planned edits                                                      */

static void plan_edit(int line, const char *text, const char *tag)
{
    char tagged[MAX_LINE];

    snprintf(tagged, sizeof(tagged), "%s ; peep: %s", text, tag);
    free(planned_edits[line]);
    planned_edits[line] = xstrdup2(tagged);
    planned_removals[line] = 0;
    ++planned_changes;
}

static void plan_removal(int line)
{
    planned_removals[line] = 1;
    ++planned_changes;
}

static void begin_plan(void)
{
    planned_removals = peep_new_edit_mask();
    planned_edits = (char **)calloc((size_t)nlines + 1, sizeof(*planned_edits));
    if (!planned_edits) {
        fprintf(stderr, "out of memory\n");
        exit(1);
    }
    planned_changes = 0;
}

static int apply_plan(void)
{
    int line;

    for (line = 0; line < nlines; ++line) {
        if (planned_edits[line] && !planned_removals[line])
            replace1(line, planned_edits[line]);
        free(planned_edits[line]);
    }
    if (planned_changes)
        peep_delete_marked(planned_removals);
    free(planned_edits);
    free(planned_removals);
    return planned_changes != 0;
}

/* ------------------------------------------------------------------ */
/* Forward value numbering                                            */

static void forget_registers(FrameState *state)
{
    memset(state->value, 0, REGISTER_COUNT * sizeof(state->value[0]));
}

static void forget_slots(const FrameFunction *function, FrameState *state,
                         int all)
{
    int slot;

    for (slot = 0; slot < SLOT_COUNT; ++slot)
        if (all || function->escaped[slot])
            state->value[REGISTER_COUNT + slot] = 0;
}

/* The jump after a flag-only test uses Z alone and leaves no flag live. */
static int only_zero_flag_used(int test, int end)
{
    char condition[16], label[128];

    return test + 1 < end &&
           peep_parse_any_cond_jump(lines[test + 1], condition, label) &&
           (!strcmp(condition, "z") || !strcmp(condition, "nz")) &&
           peep_flags_dead_after(test + 1, ALL_FLAGS);
}

static void location_text(int location, char *text, size_t size)
{
    if (location < REGISTER_COUNT)
        snprintf(text, size, "%c", register_names[location]);
    else
        snprintf(text, size, "(ix%+d)", location - REGISTER_COUNT - SLOT_BIAS);
}

/* high adds nothing to a test of (high,low) against zero. */
static int extends_low_byte(int high, int low)
{
    return high == constant_value(0) || high == sign_of(low);
}

/* "ld a,X / or Y / jp z|nz": when one byte extends the other, test only
 * the other one. */
static int narrow_zero_test(FrameFunction *function, FrameState *state,
                            int line)
{
    const PeepLineInfo *load = line > function->start
        ? peep_line_info(line - 1) : NULL;
    const PeepLineInfo *test = peep_line_info(line);
    char operand[32], text[48];
    int first, second, first_value, second_value, kept;

    if (!load || load->opcode != PEEP_OPCODE_LD ||
        strcmp(test->mnemonic, "or") ||
        operand_location(&load->left) != LOC_A)
        return 0;
    first = operand_location(&load->right);
    second = operand_location(&test->left);
    if (first < 0 || second < 0 || first == LOC_A || second == LOC_A ||
        first == second ||
        !peep_registers_dead_after(line, PEEP_REG_A) ||
        !only_zero_flag_used(line, function->end))
        return 0;
    first_value = value_at(state, first);
    second_value = value_at(state, second);
    if (extends_low_byte(first_value, second_value))
        kept = second;
    else if (extends_low_byte(second_value, first_value))
        kept = first;
    else
        return 0;
    location_text(kept, operand, sizeof(operand));
    snprintf(text, sizeof(text), "ld a,%s", operand);
    plan_edit(line - 1, text, "frame_value_zero_test");
    plan_edit(line, "or a", "frame_value_zero_test");
    state->value[LOC_A] = kept == first ? first_value : second_value;
    return 1;
}

/* "or a / sbc hl,rr / jp z|nz" with equal or sign-extending high bytes. */
static int narrow_equality(FrameFunction *function, FrameState *state,
                           int line)
{
    const PeepLineInfo *info = peep_line_info(line);
    int high, low, h, l, other_high, other_low;
    char text[16];

    if (strcmp(info->mnemonic, "sbc") || info->left.registers != PEEP_REG_HL ||
        line == function->start || !eq(line - 1, "or a"))
        return 0;
    if (info->right.registers == PEEP_REG_DE) {
        high = LOC_D; low = LOC_E;
    } else if (info->right.registers == PEEP_REG_BC) {
        high = LOC_B; low = LOC_C;
    } else {
        return 0;
    }
    if (!peep_registers_dead_after(line, PEEP_REG_HL | PEEP_REG_A) ||
        !only_zero_flag_used(line, function->end))
        return 0;
    h = value_at(state, LOC_H);
    l = value_at(state, LOC_L);
    other_high = value_at(state, high);
    other_low = value_at(state, low);
    if (h != other_high && (h != sign_of(l) || other_high != sign_of(other_low)))
        return 0;
    plan_edit(line - 1, "ld a,l", "frame_value_byte_equality");
    snprintf(text, sizeof(text), "cp %c", register_names[low]);
    plan_edit(line, text, "frame_value_byte_equality");
    state->value[LOC_A] = l;
    state->carry_sign_of = 0;
    return 1;
}

/* A byte load: drop it when the value is in place, or copy a register that
 * already holds the slot's value, or a constant. Returns 1 when the state is updated. */
static int number_byte_load(FrameFunction *function, FrameState *state,
                            int line, const PeepLineInfo *info)
{
    int target = operand_location(&info->left);
    int source = operand_location(&info->right);
    int value;

    if (target < 0)
        return 0;
    if (source >= 0)
        value = value_at(state, source);
    else if (info->right.kind == PEEP_OPERAND_IMMEDIATE)
        value = constant_value(info->right.immediate);
    else
        return 0;
    if (state->value[target] == value) {
        plan_removal(line);
    } else if (source >= REGISTER_COUNT) {
        int candidate;

        for (candidate = 0; candidate < REGISTER_COUNT; ++candidate)
            if (state->value[candidate] == value) {
                char text[16];

                snprintf(text, sizeof(text), "ld %c,%c",
                         register_names[target], register_names[candidate]);
                plan_edit(line, text, "frame_value_copy");
                break;
            }
        if (candidate == REGISTER_COUNT && value_is_constant(value)) {
            char text[16];

            snprintf(text, sizeof(text), "ld %c,%d", register_names[target],
                     value - 1);
            plan_edit(line, text, "frame_value_constant");
        }
    }
    state->value[target] = value;
    return 1;
}

static void number_line(FrameFunction *function, FrameState *state, int line)
{
    const PeepLineInfo *info = peep_line_info(line);
    int index, sign_value = 0;

    if (info->kind != PEEP_LINE_INSTRUCTION)
        return;
    if (info->opcode == PEEP_OPCODE_LD) {
        if (number_byte_load(function, state, line, info))
            return;
        if (info->left.kind == PEEP_OPERAND_REGISTER &&
            info->right.kind == PEEP_OPERAND_IMMEDIATE &&
            (info->left.registers == PEEP_REG_HL ||
             info->left.registers == PEEP_REG_DE ||
             info->left.registers == PEEP_REG_BC)) {
            int high = info->left.registers == PEEP_REG_HL ? LOC_H :
                       info->left.registers == PEEP_REG_DE ? LOC_D : LOC_B;
            int high_value = constant_value(info->right.immediate >> 8);
            int low_value = constant_value(info->right.immediate);

            /* A pair that only feeds the next frame store is left for
             * pass_ix_const_store_when_hl_dead, which needs no register. */
            if (state->value[high] == high_value &&
                state->value[high + 1] == low_value &&
                !(line + 1 < function->end &&
                  (peep_line_info(line + 1)->effects.memory_written &
                   PEEP_MEM_FRAME)))
                plan_removal(line);
            state->value[high] = high_value;
            state->value[high + 1] = low_value;
            return;
        }
    }
    if (info->effects.unknown) {
        if (eq(line, "ex de,hl")) {
            int high = state->value[LOC_H], low = state->value[LOC_L];

            state->value[LOC_H] = state->value[LOC_D];
            state->value[LOC_L] = state->value[LOC_E];
            state->value[LOC_D] = high;
            state->value[LOC_E] = low;
            return;
        }
        /* A callee preserves IX and cannot reach an unlisted slot. */
        forget_registers(state);
        forget_slots(function, state, 0);
        state->carry_sign_of = 0;
        return;
    }
    if (narrow_zero_test(function, state, line) ||
        narrow_equality(function, state, line))
        return;
    if (!strcmp(info->mnemonic, "rlca")) {
        sign_value = value_at(state, LOC_A);
    } else if (!strcmp(info->mnemonic, "sbc") && state->carry_sign_of &&
               info->left.registers == PEEP_REG_A &&
               info->right.registers == PEEP_REG_A) {
        state->value[LOC_A] = sign_of(state->carry_sign_of);
        state->carry_sign_of = 0;
        return;
    }
    for (index = 0; index < REGISTER_COUNT; ++index)
        if (info->effects.writes & (1u << index))
            state->value[index] = 0;
    if (info->effects.memory_written & PEEP_MEM_FRAME) {
        int slot = operand_location(info->left.kind == PEEP_OPERAND_FRAME
                                    ? &info->left : &info->right);

        if (slot >= REGISTER_COUNT)
            state->value[slot] = 0;
        else
            forget_slots(function, state, 1);
    }
    /* A push lands below the frame. A (iy+d) store may be a second frame
     * base; any other store can reach only escaped slots. */
    if (info->opcode != PEEP_OPCODE_PUSH &&
        (info->effects.memory_written &
         (PEEP_MEM_INDIRECT | PEEP_MEM_STACK | PEEP_MEM_OPAQUE)))
        forget_slots(function, state, is_iy_memory(info));
    if (info->effects.flags_written & PEEP_FLAG_C)
        state->carry_sign_of = 0;
    if (sign_value)
        state->carry_sign_of = sign_value;
}

/* Keep what both predecessors agree on. Two locations equal to each other
 * on each path stay equal, through a value named for the pair. */
static void meet_state(FrameState *state, const FrameState *other)
{
    enum { BUCKETS = 1024 };
    static int first_of[BUCKETS], second_of[BUCKETS], merged_of[BUCKETS];
    static unsigned stamp_of[BUCKETS], stamp;
    int index;

    ++stamp;
    for (index = 0; index < LOCATION_COUNT; ++index) {
        int first = state->value[index], second = other->value[index];
        unsigned bucket;

        if (first == second)
            continue;
        if (!first || !second) {
            state->value[index] = 0;
            continue;
        }
        bucket = ((unsigned)first * 31u + (unsigned)second * 17u) % BUCKETS;
        while (stamp_of[bucket] == stamp &&
               (first_of[bucket] != first || second_of[bucket] != second))
            bucket = (bucket + 1) % BUCKETS;
        if (stamp_of[bucket] != stamp) {
            stamp_of[bucket] = stamp;
            first_of[bucket] = first;
            second_of[bucket] = second;
            merged_of[bucket] = new_value();
        }
        state->value[index] = merged_of[bucket];
    }
}

static void reuse_frame_values(FrameFunction *function)
{
    int first_block = peep_flow_line(function->start)->block;
    int block_count = peep_flow_line(function->end - 1)->block - first_block + 1;
    /* incoming[b]: 0 = no predecessor seen, 1 = usable, 2 = blocked by a
     * back edge or an entry the CFG does not show. */
    unsigned char *incoming = (unsigned char *)calloc((size_t)block_count, 1);
    FrameState *states = (FrameState *)malloc(
        (size_t)block_count * sizeof(*states));
    FrameState state;
    int line, block;

    if (!incoming || !states) {
        fprintf(stderr, "out of memory\n");
        exit(1);
    }
    reset_values();
    incoming[0] = 2;
    for (block = 0; block < block_count; ++block) {
        const PeepBasicBlock *body = peep_basic_block(first_block + block);
        const PeepFlowLine *flow = peep_flow_line(body->end - 1);
        int successor;

        if (starts_label(lines[body->start]) && lines[body->start][0] != 'L')
            incoming[block] = 2;
        for (successor = 0; successor < flow->successor_count; ++successor) {
            int target =
                peep_flow_line(flow->successors[successor])->block - first_block;
            if (target <= block)
                incoming[target] = 2;
        }
    }
    for (block = 0; block < block_count; ++block) {
        const PeepBasicBlock *body = peep_basic_block(first_block + block);
        const PeepFlowLine *flow;
        int successor;

        if (incoming[block] == 1)
            state = states[block];
        else
            memset(&state, 0, sizeof(state));
        state.carry_sign_of = 0;
        for (line = body->start; line < body->end; ++line)
            number_line(function, &state, line);
        flow = peep_flow_line(body->end - 1);
        for (successor = 0; successor < flow->successor_count; ++successor) {
            int target =
                peep_flow_line(flow->successors[successor])->block - first_block;

            if (target <= block || incoming[target] == 2)
                continue;
            if (incoming[target] == 0) {
                states[target] = state;
                incoming[target] = 1;
            } else {
                meet_state(&states[target], &state);
            }
        }
    }
    free(incoming);
    free(states);
    }

/* ------------------------------------------------------------------ */
/* Backward slot liveness                                             */

typedef unsigned SlotSet[SLOT_WORDS];

static void slot_live_before(const SlotSet escaped, int line, SlotSet live)
{
    const PeepLineInfo *info = peep_line_info(line);
    int index, read_slot = -1, written_slot = -1;

    if (info->kind != PEEP_LINE_INSTRUCTION)
        return;
    /* A conditional return falls through, keeping what is live after it. */
    if (info->opcode == PEEP_OPCODE_RET) {
        if (eq(line, "ret"))
            memset(live, 0, sizeof(SlotSet));
        return;
    }
    if (info->effects.memory_written & PEEP_MEM_FRAME)
        written_slot = operand_location(info->left.kind == PEEP_OPERAND_FRAME
                                        ? &info->left : &info->right);
    if (info->effects.memory_read & PEEP_MEM_FRAME)
        read_slot = operand_location(info->left.kind == PEEP_OPERAND_FRAME
                                     ? &info->left : &info->right);
    if (written_slot >= REGISTER_COUNT) {
        index = written_slot - REGISTER_COUNT;
        live[index / 32] &= ~(1u << (index % 32));
    }
    if (read_slot >= REGISTER_COUNT) {
        index = read_slot - REGISTER_COUNT;
        live[index / 32] |= 1u << (index % 32);
    } else if (info->effects.memory_read & PEEP_MEM_FRAME) {
        memset(live, 0xff, sizeof(SlotSet));
    }
    if (is_iy_memory(info) ||
        ((info->opcode == PEEP_OPCODE_JP || info->opcode == PEEP_OPCODE_JR) &&
         peep_flow_line(line)->successor_count <
             (strchr(lines[line], ',') ? 2 : 1))) {
        memset(live, 0xff, sizeof(SlotSet));
    } else if (info->effects.unknown ||
               (info->opcode != PEEP_OPCODE_POP &&
                (info->effects.memory_read &
                 (PEEP_MEM_INDIRECT | PEEP_MEM_STACK | PEEP_MEM_OPAQUE)))) {
        for (index = 0; index < SLOT_WORDS; ++index)
            live[index] |= escaped[index];
    }
}

/* Removable when nothing it writes is read again: registers and flags from
 * the shared liveness solution, frame bytes from `live`. Reads of other
 * memory are kept because the location may be volatile. */
static int line_is_dead(int line, const SlotSet live)
{
    const PeepLineInfo *info = peep_line_info(line);
    const unsigned pointers = PEEP_REG_IX | PEEP_REG_IY | PEEP_REG_SP;

    if (info->kind != PEEP_LINE_INSTRUCTION || info->effects.unknown ||
        info->effects.control_flow || info->opcode == PEEP_OPCODE_PUSH ||
        info->opcode == PEEP_OPCODE_POP || info->opcode == PEEP_OPCODE_BLOCK ||
        ((info->effects.reads | info->effects.writes) & pointers & ~PEEP_REG_IX) ||
        (info->effects.writes & PEEP_REG_IX) ||
        ((info->effects.memory_read | info->effects.memory_written) &
         ~(unsigned)PEEP_MEM_FRAME))
        return 0;
    if (info->effects.memory_written & PEEP_MEM_FRAME) {
        int slot = operand_location(info->left.kind == PEEP_OPERAND_FRAME
                                    ? &info->left : &info->right);

        if (slot < REGISTER_COUNT)
            return 0;
        slot -= REGISTER_COUNT;
        if (live[slot / 32] & (1u << (slot % 32)))
            return 0;
    } else if (!info->effects.writes && !info->effects.flags_written) {
        return 0;
    }
    return peep_registers_dead_after(line, info->effects.writes) &&
           peep_flags_dead_after(line, info->effects.flags_written);
}

static void remove_dead_state(FrameFunction *function)
{
    int first_block = peep_flow_line(function->start)->block;
    int block_count = peep_flow_line(function->end - 1)->block - first_block + 1;
    SlotSet *live_in = (SlotSet *)calloc((size_t)block_count, sizeof(*live_in));
    SlotSet escaped;
    SlotSet live;
    int block, index, line, pass, changed;

    if (!live_in) {
        fprintf(stderr, "out of memory\n");
        exit(1);
    }
    memset(escaped, 0, sizeof(escaped));
    for (index = 0; index < SLOT_COUNT; ++index)
        if (function->escaped[index])
            escaped[index / 32] |= 1u << (index % 32);
    /* pass 0 repeats to the fixed point; pass 1 plans the removals. */
    for (pass = 0; pass < 2; ++pass) {
        do {
            changed = 0;
            for (block = block_count - 1; block >= 0; --block) {
                const PeepBasicBlock *body =
                    peep_basic_block(first_block + block);
                const PeepFlowLine *flow = peep_flow_line(body->end - 1);
                int successor;

                /* An exit other than a plain return keeps every slot. */
                memset(live, flow->successor_count ? 0 : 0xff, sizeof(live));
                for (successor = 0; successor < flow->successor_count;
                     ++successor) {
                    int target = peep_flow_line(
                        flow->successors[successor])->block - first_block;
                    for (index = 0; index < SLOT_WORDS; ++index)
                        live[index] |= live_in[target][index];
                }
                for (line = body->end - 1; line >= body->start; --line) {
                    if (pass == 1 && line_is_dead(line, live))
                        plan_removal(line);
                    slot_live_before(escaped, line, live);
                }
                if (memcmp(live, live_in[block], sizeof(live))) {
                    memcpy(live_in[block], live, sizeof(live));
                    changed = 1;
                }
            }
        } while (changed);
    }
    free(live_in);
    }

/* ------------------------------------------------------------------ */
/* Adjacent byte copies through a register nothing reads again        */

static void forward_byte_through_a(FrameFunction *function)
{
    int line;

    for (line = function->start; line + 1 < function->end; ++line) {
        const PeepLineInfo *first = peep_line_info(line);
        const PeepLineInfo *second = peep_line_info(line + 1);
        char clean[MAX_LINE], text[MAX_LINE];
        const char *source;
        int middle;

        if (first->opcode != PEEP_OPCODE_LD || second->opcode != PEEP_OPCODE_LD)
            continue;
        middle = operand_location(&first->left);
        if (middle <= LOC_A || middle >= REGISTER_COUNT ||
            operand_location(&second->left) != LOC_A ||
            operand_location(&second->right) != middle ||
            !peep_values_dead_after(line + 1, 1u << middle, 0))
            continue;
        strip_peep_comment_copy(clean, lines[line]);
        source = strchr(clean, ',');
        if (!source)
            continue;
        snprintf(text, sizeof(text), "ld a%.*s", MAX_LINE - 64, source);
        plan_edit(line, text, "frame_value_direct");
        plan_removal(line + 1);
        ++line;
    }
    }

typedef void FrameStage(FrameFunction *);

/* `slots`: the stage tracks frame slots, so skip a function it cannot model. */
static int run_stage(FrameStage *stage, int slots)
{
    int block_index = 0;

    begin_plan();
    while (block_index < peep_basic_block_count()) {
        const PeepBasicBlock *block = peep_basic_block(block_index);
        FrameFunction function;

        function.start = block->function_start;
        function.end = block->function_end;
        if (!slots || prepare_function(&function, 0))
            stage(&function);
        block_index = peep_flow_line(function.end - 1)->block + 1;
    }
    return apply_plan();
}

/* The offset of an "(ix+N)" or "(ix-N)" operand, 0 when the line has none. */
static long ix_operand_offset(int line)
{
    const char *at = strstr(lines[line], "(ix");

    return at != NULL ? strtol(at + 3, NULL, 10) : 0;
}

/*
 * A function that saves IY but no longer uses it: the only mentions left are
 * the save on entry, a restore before each return and loads of a constant
 * that no callee could take. Every other function preserves IY, so none of
 * them is needed. The save sits between the caller's arguments and the saved
 * IX, so a function that reads an argument, takes the frame's address or
 * addresses through SP other than to allocate is left alone.
 */
static void remove_unused_iy_save(FrameFunction *function)
{
    int line, save = -1, loads = 0, calls = 0, frames = 0;

    if (peep_function_has_local_calls(function->start, function->end))
        return;
    for (line = function->start; line < function->end; ++line) {
        const PeepLineInfo *info = peep_line_info(line);
        char code[MAX_LINE];

        if (info->kind == PEEP_LINE_OPAQUE)
            return;
        if (info->kind != PEEP_LINE_INSTRUCTION)
            continue;
        strip_peep_comment_copy(code, lines[line]);
        if (save < 0) {
            if (strcmp(code, "push iy"))
                return;
            save = line;
        } else if (!strcmp(code, "pop iy")) {
            if (line + 1 >= function->end || !eq(line + 1, "ret"))
                return;
        } else if (!strncmp(code, "ret", 3)) {
            if (strcmp(code, "ret") || !eq(line - 1, "pop iy"))
                return;
        } else if (!strncmp(code, "ld iy,", 6) &&
                   info->right.kind == PEEP_OPERAND_IMMEDIATE) {
            ++loads;
        } else if (!strcmp(code, "push ix")) {
            ++frames;
        } else if (info->opcode == PEEP_OPCODE_CALL) {
            calls += strcmp(code, "call __stchk") != 0;
        } else if (strstr(code, "iy") || ix_operand_offset(line) > 0 ||
                   peep_flow_line(line)->successor_count == 0 ||
                   (strstr(code, "sp") && strcmp(code, "add ix,sp") &&
                    strcmp(code, "ld sp,ix") && strcmp(code, "ld sp,hl") &&
                    strcmp(code, "dec sp") &&
                    !(eq(line, "add hl,sp") && eq(line + 1, "ld sp,hl")))) {
            return;
        }
    }
    /* A second `push ix` takes the frame's address. */
    if (frames > 1 || (loads > 0 && calls > 0))
        return;
    for (line = function->start; save >= 0 && line < function->end; ++line)
        if (peep_line_info(line)->kind == PEEP_LINE_INSTRUCTION &&
            (eq(line, "push iy") || eq(line, "pop iy") ||
             !strncmp(lines[line], "ld iy,", 6)))
            plan_removal(line);
}

int pass_unused_iy_save(void)
{
    return run_stage(remove_unused_iy_save, 0);
}

int pass_frame_values(void)
{
    int round, round_changed, changed = 0;

    for (round = 0; round < MAX_ROUNDS; ++round) {
        round_changed = run_stage(reuse_frame_values, 1);
        round_changed |= run_stage(remove_dead_state, 1);
        if (!round_changed)
            break;
        changed = 1;
    }
    return changed;
}

int pass_forward_byte_through_a(void)
{
    return run_stage(forward_byte_through_a, 1);
}
