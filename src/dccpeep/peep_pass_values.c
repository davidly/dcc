/**
 * @file peep_pass_values.c
 * @brief Register value reuse, copy elimination and dead-result removal.
 *
 * @par Role
 * Works on straight-line runs of the settled instruction stream, whatever
 * produced them, instead of matching particular sequences. Its stages
 * repeat to a bounded fixed point: (1) number the byte values in A-L and the
 * frame slots, and drop or cheapen loads of a value a register already holds;
 * (2) remove instructions whose results no path reads; (3) remove register
 * copies and "ex de,hl" by renaming the registers on one side of them;
 * (4) drop push/pop pairs around code that leaves the value alone; (5) reach
 * fields through an index register directly, not through a copy in HL.
 *
 * @par Key entry points
 * pass_register_values() runs every stage; pass_combine_loads() then joins
 * adjacent loads that have a shorter form together.
 *
 * @par Boundary
 * Liveness here refines peep_dataflow.c with the call and return conventions
 * of dcc code; anything unrecognized still reads and writes everything. Loads
 * are never removed when the location might be volatile. Each stage analyses
 * the whole program once and plans all of its edits before applying any, so
 * host time stays linear in the program for each round. No edit makes the
 * code longer, which keeps earlier jr choices in range.
 */
#include "dccpeep_internal.h"

#define SLOT_COUNT 256
#define SLOT_BIAS 128
#define REGISTER_COUNT 7
#define LOCATION_COUNT (REGISTER_COUNT + SLOT_COUNT)
#define FIRST_VALUE 257             /* 1..256 number the constant bytes */
#define MAX_ROUNDS 8
#define MAX_SYMBOLS 16
#define WINDOW_LIMIT 48             /* lines one renaming may span */
#define FLAG_SHIFT 16
#define BYTE_REGISTERS (PEEP_REG_A | PEEP_REG_BC | PEEP_REG_DE | PEEP_REG_HL)
#define ALL_FLAGS (PEEP_FLAG_C | PEEP_FLAG_Z | PEEP_FLAG_S | PEEP_FLAG_PV)
#define EVERYTHING (((1u << 10) - 1u) | ((unsigned)ALL_FLAGS << FLAG_SHIFT))

enum { LOC_A, LOC_B, LOC_C, LOC_D, LOC_E, LOC_H, LOC_L };
static const char register_names[REGISTER_COUNT + 1] = "abcdehl";

typedef enum ValueLineKind {
    VALUE_LINE_SKIP,                /* no code */
    VALUE_LINE_CODE,
    VALUE_LINE_BRANCH,              /* conditional jump within the function */
    VALUE_LINE_CALL,                /* C call: ends every scratch register */
    VALUE_LINE_BARRIER
} ValueLineKind;

typedef struct ValueLine {
    ValueLineKind kind;
    char op[8];
    char left[56];
    char right[56];
    unsigned reads;                 /* registers, and flags << FLAG_SHIFT */
    unsigned writes;
    unsigned live_in;
    unsigned live_out;
    int is_volatile;                /* an access that must stay as it is */
} ValueLine;

/* A register renaming, one entry per byte register. */
typedef struct RegisterMap {
    char source[REGISTER_COUNT];
    char target[REGISTER_COUNT];
} RegisterMap;

typedef struct Cost {
    int cycles;
    int bytes;
} Cost;

static ValueLine *code;
static char **planned_edits;
static unsigned char *planned_removals;
static unsigned char *claimed;
static int planned_changes;

static void *checked_calloc(size_t count, size_t size)
{
    void *memory = calloc(count + 1, size);

    if (!memory) {
        fprintf(stderr, "out of memory\n");
        exit(1);
    }
    return memory;
}

/* ------------------------------------------------------------------ */
/* Operands and instruction costs                                     */

static int register_index(const char *text)
{
    const char *at = text[0] && !text[1] ? strchr(register_names, text[0]) : NULL;

    return at ? (int)(at - register_names) : -1;
}

/* First register of a pair name, whose low byte follows it, or -1. */
static int pair_index(const char *text)
{
    if (!strcmp(text, "bc")) return LOC_B;
    if (!strcmp(text, "de")) return LOC_D;
    if (!strcmp(text, "hl")) return LOC_H;
    return -1;
}

static int is_indexed(const char *text)
{
    return !strncmp(text, "(ix", 3) || !strncmp(text, "(iy", 3);
}

static int is_immediate(const char *text)
{
    return text[0] && text[0] != '(' && register_index(text) < 0 &&
           pair_index(text) < 0 && strcmp(text, "sp") && strcmp(text, "ix") &&
           strcmp(text, "iy") && strcmp(text, "af") && strcmp(text, "i") &&
           strcmp(text, "r");
}

static int is_absolute(const char *text)
{
    return text[0] == '(' && !is_indexed(text) && strcmp(text, "(hl)") &&
           strcmp(text, "(de)") && strcmp(text, "(bc)") && strcmp(text, "(sp)");
}

static int set_cost(Cost *cost, int cycles, int bytes)
{
    cost->cycles = cycles;
    cost->bytes = bytes;
    return 1;
}

static int load_cost(const char *left, const char *right, Cost *cost)
{
    int to = register_index(left), from = register_index(right);
    int to_pair = pair_index(left), from_pair = pair_index(right);

    if (to >= 0) {
        if (from >= 0) return set_cost(cost, 4, 1);
        if (is_indexed(right)) return set_cost(cost, 19, 3);
        if (!strcmp(right, "(hl)")) return set_cost(cost, 7, 1);
        if (is_immediate(right)) return set_cost(cost, 7, 2);
        if (to != LOC_A) return 0;
        if (!strcmp(right, "(de)") || !strcmp(right, "(bc)"))
            return set_cost(cost, 7, 1);
        return is_absolute(right) ? set_cost(cost, 13, 3) : 0;
    }
    if (to_pair >= 0) {
        if (is_immediate(right)) return set_cost(cost, 10, 3);
        if (!is_absolute(right)) return 0;
        return to_pair == LOC_H ? set_cost(cost, 16, 3) : set_cost(cost, 20, 4);
    }
    if (from >= 0) {
        if (is_indexed(left)) return set_cost(cost, 19, 3);
        if (!strcmp(left, "(hl)")) return set_cost(cost, 7, 1);
        if (from != LOC_A) return 0;
        if (!strcmp(left, "(de)") || !strcmp(left, "(bc)"))
            return set_cost(cost, 7, 1);
        return is_absolute(left) ? set_cost(cost, 13, 3) : 0;
    }
    if (from_pair >= 0 && is_absolute(left))
        return from_pair == LOC_H ? set_cost(cost, 16, 3) : set_cost(cost, 20, 4);
    if (!strcmp(left, "(hl)") && is_immediate(right))
        return set_cost(cost, 10, 2);
    return 0;
}

/* Cost of one of the forms renaming can produce; 0 when it does not exist. */
static int instruction_cost(const char *op, const char *left, const char *right,
                            Cost *cost)
{
    const char *operand = right[0] ? right : left;

    if (!strcmp(op, "ld"))
        return load_cost(left, right, cost);
    if (!strcmp(op, "push"))
        return pair_index(left) >= 0 && set_cost(cost, 11, 1);
    if (!strcmp(op, "pop"))
        return pair_index(left) >= 0 && set_cost(cost, 10, 1);
    if (!strcmp(op, "inc") || !strcmp(op, "dec")) {
        if (register_index(left) >= 0) return set_cost(cost, 4, 1);
        if (pair_index(left) >= 0) return set_cost(cost, 6, 1);
        return !strcmp(left, "(hl)") && set_cost(cost, 11, 1);
    }
    if (!strcmp(op, "add") || !strcmp(op, "adc") || !strcmp(op, "sbc")) {
        if (!strcmp(left, "hl") && pair_index(right) >= 0)
            return op[1] == 'd' && op[2] == 'd' ? set_cost(cost, 11, 1)
                                                : set_cost(cost, 15, 2);
        if (right[0] && strcmp(left, "a")) return 0;
    } else if (!strcmp(op, "rl") || !strcmp(op, "rr") || !strcmp(op, "rlc") ||
               !strcmp(op, "rrc") || !strcmp(op, "sla") || !strcmp(op, "sra") ||
               !strcmp(op, "srl")) {
        if (right[0]) return 0;
        if (register_index(left) >= 0) return set_cost(cost, 8, 2);
        return !strcmp(left, "(hl)") && set_cost(cost, 15, 2);
    } else if (!strcmp(op, "bit") || !strcmp(op, "set") || !strcmp(op, "res")) {
        if (register_index(right) >= 0) return set_cost(cost, 8, 2);
        return !strcmp(right, "(hl)") &&
               set_cost(cost, op[0] == 'b' ? 12 : 15, 2);
    } else if (strcmp(op, "sub") && strcmp(op, "and") && strcmp(op, "or") &&
               strcmp(op, "xor") && strcmp(op, "cp")) {
        return 0;
    }
    if (register_index(operand) >= 0) return set_cost(cost, 4, 1);
    return !strcmp(operand, "(hl)") && set_cost(cost, 7, 1);
}

/* ------------------------------------------------------------------ */
/* Program model                                                      */

static int split_operands(ValueLine *at, const char *line)
{
    char clean[MAX_LINE];
    char *space, *comma;

    strip_peep_comment_copy(clean, line);
    space = strchr(clean, ' ');
    if (space)
        *space++ = 0;
    if (strlen(clean) >= sizeof(at->op))
        return 0;
    strcpy(at->op, clean);
    if (!space)
        return 1;
    while (*space == ' ') ++space;
    comma = strchr(space, ',');
    if (comma) {
        *comma++ = 0;
        while (*comma == ' ') ++comma;
        if (strlen(comma) >= sizeof(at->right))
            return 0;
        strcpy(at->right, comma);
    }
    if (strlen(space) >= sizeof(at->left))
        return 0;
    strcpy(at->left, space);
    return 1;
}

/* Registers and flags the caller of this function may still read. */
static unsigned returned_state(int start, int end, int local_calls)
{
    unsigned returned = PEEP_REG_IX | PEEP_REG_IY | PEEP_REG_SP | PEEP_REG_HL |
                        PEEP_REG_DE;
    int line, dcc_body = 0;

    if (local_calls)
        return EVERYTHING;
    for (line = start; line < end; ++line) {
        const char *text = lines[line];

        if (user_asm_original[line] || !strcmp(text, "_MinMax:") ||
            !strncmp(text, "; MIR ", 6) ||
            !strncmp(text, ";@dcc.mir exact-kernel", 22))
            return EVERYTHING;
        if (text[0] != ';')
            continue;
        if (strstr(text, "@dcc.frame-cacheable"))
            dcc_body = 1;
        else if (strstr(text, "@dcc.return-void"))
            returned &= ~(unsigned)(PEEP_REG_HL | PEEP_REG_DE);
        else if (strstr(text, "@dcc.return-word"))
            returned &= ~(unsigned)PEEP_REG_DE;
    }
    return dcc_body ? returned : EVERYTHING;
}

/* Runtime helpers with a documented register interface. */
static int describe_helper_call(ValueLine *at)
{
    const unsigned flags = (unsigned)ALL_FLAGS << FLAG_SHIFT;

    if (!strcmp(at->left, "__smf")) {
        at->reads = PEEP_REG_DE | PEEP_REG_HL | PEEP_REG_SP;
        at->writes = PEEP_REG_DE | PEEP_REG_HL | PEEP_REG_A | flags;
    } else if (!strcmp(at->left, "__mulu")) {
        at->reads = PEEP_REG_DE | PEEP_REG_HL | PEEP_REG_SP;
        at->writes = PEEP_REG_DE | PEEP_REG_HL;
    } else if (!strcmp(at->left, "__sdivmod") || !strcmp(at->left, "__mods")) {
        at->reads = PEEP_REG_DE | PEEP_REG_HL | PEEP_REG_SP;
        at->writes = PEEP_REG_DE | PEEP_REG_HL | PEEP_REG_A | flags;
    } else {
        return 0;
    }
    return 1;
}

static void describe_line(int line, unsigned returned, int local_calls)
{
    ValueLine *at = &code[line];
    const PeepLineInfo *info = peep_line_info(line);
    const PeepFlowLine *flow = peep_flow_line(line);

    if (info->kind == PEEP_LINE_BLANK || info->kind == PEEP_LINE_COMMENT) {
        at->kind = VALUE_LINE_SKIP;
        return;
    }
    at->kind = VALUE_LINE_BARRIER;
    if (info->kind == PEEP_LINE_LABEL || info->kind == PEEP_LINE_DIRECTIVE)
        return;
    at->reads = at->writes = EVERYTHING;
    at->is_volatile = strstr(lines[line], "@dcc.volatile") != NULL;
    if (info->kind == PEEP_LINE_OPAQUE || !split_operands(at, lines[line]))
        return;
    if (info->opcode == PEEP_OPCODE_CALL) {
        if (!local_calls && !at->right[0] &&
            peep_call_uses_stack_args_only(lines[line])) {
            at->kind = VALUE_LINE_CALL;
            at->reads = PEEP_REG_IX | PEEP_REG_IY | PEEP_REG_SP;
        } else if (!local_calls && !at->right[0]) {
            describe_helper_call(at);
        }
        return;
    }
    if (info->opcode == PEEP_OPCODE_RET) {
        /* The shared flow has no fall-through for a conditional return. */
        at->reads = returned | (at->left[0] ? EVERYTHING : 0);
        at->writes = 0;
        return;
    }
    if (!strcmp(at->op, "ex") && !strcmp(at->left, "de") &&
        !strcmp(at->right, "hl")) {
        at->kind = VALUE_LINE_CODE;
        at->reads = at->writes = PEEP_REG_DE | PEEP_REG_HL;
        return;
    }
    if (info->effects.unknown) {
        if (!strcmp(lines[line], "jp (hl)") && flow->successor_count > 0) {
            at->reads = PEEP_REG_HL;
            at->writes = 0;
        }
        return;
    }
    at->reads = info->effects.reads | (info->effects.flags_read << FLAG_SHIFT);
    at->writes = info->effects.writes |
                 (info->effects.flags_written << FLAG_SHIFT);
    if (info->opcode == PEEP_OPCODE_JP || info->opcode == PEEP_OPCODE_JR) {
        if (flow->successor_count == 0) {
            at->reads = EVERYTHING;
        } else if (at->right[0] && flow->successor_count == 2) {
            at->kind = VALUE_LINE_BRANCH;
        } else if (at->right[0]) {
            /* The other way leaves the function. */
            at->reads = EVERYTHING;
        }
        return;
    }
    if (info->effects.control_flow)
        return;
    at->kind = VALUE_LINE_CODE;
}

static void solve_liveness(int start, int end)
{
    int changed;

    do {
        int line;

        changed = 0;
        for (line = end - 1; line >= start; --line) {
            const PeepFlowLine *flow = peep_flow_line(line);
            ValueLine *at = &code[line];
            /* Only a plain return ends here; a conditional one goes on to a
             * next line the shared flow does not list. */
            unsigned out = flow->successor_count ||
                           (peep_line_info(line)->opcode == PEEP_OPCODE_RET &&
                            !at->left[0])
                ? 0 : EVERYTHING;
            unsigned in;
            int successor;

            for (successor = 0; successor < flow->successor_count; ++successor)
                out |= code[flow->successors[successor]].live_in;
            if (at->op[0] == 'e' && at->kind == VALUE_LINE_CODE) {
                /* ex de,hl permutes what is live. */
                in = out & ~(unsigned)(PEEP_REG_DE | PEEP_REG_HL);
                if (out & PEEP_REG_D) in |= PEEP_REG_H;
                if (out & PEEP_REG_E) in |= PEEP_REG_L;
                if (out & PEEP_REG_H) in |= PEEP_REG_D;
                if (out & PEEP_REG_L) in |= PEEP_REG_E;
            } else {
                in = at->reads | (out & ~at->writes);
            }
            if (at->live_in != in || at->live_out != out) {
                at->live_in = in;
                at->live_out = out;
                changed = 1;
            }
        }
    } while (changed);
}

static void build_model(void)
{
    int start, end, line;

    code = (ValueLine *)checked_calloc((size_t)nlines, sizeof(*code));
    for (start = 0; start < nlines; start = end) {
        unsigned returned;
        int local_calls;

        find_function_bounds_any(start, &line, &end);
        if (end <= start)
            end = start + 1;
        local_calls = peep_function_has_local_calls(start, end);
        returned = returned_state(start, end, local_calls);
        for (line = start; line < end; ++line)
            describe_line(line, returned, local_calls);
        solve_liveness(start, end);
    }
}

/* ------------------------------------------------------------------ */
/* Planned edits                                                      */

static void begin_stage(void)
{
    build_model();
    planned_removals = peep_new_edit_mask();
    planned_edits = (char **)checked_calloc((size_t)nlines, sizeof(*planned_edits));
    claimed = (unsigned char *)checked_calloc((size_t)nlines, 1);
    planned_changes = 0;
}

static int end_stage(void)
{
    int line;

    for (line = 0; line < nlines; ++line) {
        if (planned_edits[line] && !planned_removals[line])
            replace1_tagged(line, planned_edits[line], "register_values");
        free(planned_edits[line]);
    }
    if (planned_changes)
        peep_delete_marked(planned_removals);
    free(planned_edits);
    free(planned_removals);
    free(claimed);
    free(code);
    return planned_changes != 0;
}

static void plan_edit(int line, const char *text)
{
    free(planned_edits[line]);
    planned_edits[line] = xstrdup2(text);
    ++planned_changes;
}

static void plan_removal(int line)
{
    planned_removals[line] = 1;
    ++planned_changes;
}

/* ------------------------------------------------------------------ */
/* Stage 1: value numbering                                           */

typedef struct ValueState {
    int value[LOCATION_COUNT];      /* 0 = not known */
    int zero_if_z[2];               /* values that are 0 when Z is set */
    int equal_if_z;                 /* and one that then equals ... */
    int equal_constant;             /* ... this constant's value */
    struct {
        char text[56];
        int high, low;
    } symbols[MAX_SYMBOLS];
    int symbol_count;
    struct {
        char text[56];              /* "(name+N)", "" = free */
        int high, low;
    } globals[MAX_SYMBOLS];
    int next_global;
    struct {                        /* bc, de, hl: a word plus some steps */
        int high, low;              /* 0 = not known */
        int steps;
    } stepped[3];
} ValueState;

static ValueState state;
static int next_value;

static int constant_value(long number)
{
    return (int)(number & 255) + 1;
}

static int is_constant_value(int value)
{
    return value > 0 && value < FIRST_VALUE;
}

static int value_at(int location)
{
    if (state.value[location] == 0)
        state.value[location] = next_value++;
    return state.value[location];
}

static void forget_condition(void)
{
    state.zero_if_z[0] = state.zero_if_z[1] = 0;
    state.equal_if_z = 0;
}

static void forget_globals(void)
{
    int index;

    for (index = 0; index < MAX_SYMBOLS; ++index)
        state.globals[index].text[0] = 0;
}

static void forget_everything(void)
{
    forget_globals();
    memset(state.value, 0, sizeof(state.value));
    memset(state.stepped, 0, sizeof(state.stepped));
    state.symbol_count = 0;
    forget_condition();
}

/* A value known only to the untaken side of a branch is this constant. */
static void learn_value(int value, int constant)
{
    int location;

    if (value == 0 || is_constant_value(value))
        return;
    for (location = 0; location < LOCATION_COUNT; ++location)
        if (state.value[location] == value)
            state.value[location] = constant;
}

static void immediate_values(const char *text, int *high, int *low)
{
    char *stop;
    long number = peep_parse_constant(text, &stop);
    int index;

    if (stop != text && *stop == 0) {
        *high = constant_value(number >> 8);
        *low = constant_value(number);
        return;
    }
    for (index = 0; index < state.symbol_count; ++index)
        if (!strcmp(state.symbols[index].text, text)) {
            *high = state.symbols[index].high;
            *low = state.symbols[index].low;
            return;
        }
    *high = next_value++;
    *low = next_value++;
    if (state.symbol_count < MAX_SYMBOLS) {
        strcpy(state.symbols[index].text, text);
        state.symbols[index].high = *high;
        state.symbols[index].low = *low;
        ++state.symbol_count;
    }
}

/* Global words. Different names are different objects; a numeric address
 * could be anything. */
static size_t global_base_length(const char *text)
{
    return strcspn(text, "+-)");
}

static int global_is_named(const char *text)
{
    return isalpha((unsigned char)text[1]) || text[1] == '_';
}

static int find_global(const char *text)
{
    int index;

    for (index = 0; index < MAX_SYMBOLS; ++index)
        if (!strcmp(state.globals[index].text, text))
            return index;
    return -1;
}

static void remember_global(const char *text, int high, int low)
{
    int index = find_global(text);

    if (!global_is_named(text))
        return;
    if (index < 0) {
        index = state.next_global;
        state.next_global = (index + 1) % MAX_SYMBOLS;
    }
    strcpy(state.globals[index].text, text);
    state.globals[index].high = high;
    state.globals[index].low = low;
}

static void forget_global_overlaps(const char *text)
{
    size_t length = global_base_length(text);
    int index;

    if (!global_is_named(text)) {
        forget_globals();
        return;
    }
    for (index = 0; index < MAX_SYMBOLS; ++index)
        if (global_base_length(state.globals[index].text) == length &&
            !strncmp(state.globals[index].text, text, length))
            state.globals[index].text[0] = 0;
}

/* "ld rr,(name)" of a word some register pair still holds. */
static void number_global_load(int line, int pair)
{
    const char *text = code[line].right;
    int index = find_global(text);

    if (peep_symbol_is_volatile(text)) {
        state.value[pair] = state.value[pair + 1] = 0;
        return;
    }
    if (index < 0) {
        state.value[pair] = next_value++;
        state.value[pair + 1] = next_value++;
        remember_global(text, state.value[pair], state.value[pair + 1]);
        return;
    }
    if (state.value[pair] == state.globals[index].high &&
        state.value[pair + 1] == state.globals[index].low)
        plan_removal(line);
    state.value[pair] = state.globals[index].high;
    state.value[pair + 1] = state.globals[index].low;
}

static int next_code_line(int line)
{
    do {
        ++line;
    } while (line < nlines && code[line].kind == VALUE_LINE_SKIP);
    return line;
}

/* Keep the word a pair was stepped from, as an instruction at `line` runs. */
static void track_steps(int line)
{
    const ValueLine *at = &code[line];
    int pair = pair_index(at->left), index;
    int step = !strcmp(at->op, "inc") ? 1 : !strcmp(at->op, "dec") ? -1 : 0;

    if (at->kind == VALUE_LINE_SKIP || at->kind == VALUE_LINE_BRANCH)
        return;
    if (step != 0 && pair >= 0) {
        index = pair / 2;
        if (state.stepped[index].steps == 0) {
            state.stepped[index].high = state.value[pair];
            state.stepped[index].low = state.value[pair + 1];
        }
        state.stepped[index].steps += step;
        return;
    }
    for (index = 0; index < 3; ++index)
        if (at->writes & (3u << (LOC_B + 2 * index)))
            memset(&state.stepped[index], 0, sizeof(state.stepped[index]));
}

/* The step back to (high,low) when `pair` is at most `limit` steps away. */
static const char *step_back(int pair, int high, int low, int limit)
{
    static const char *const text[3][2] = {
        { "inc bc", "dec bc" }, { "inc de", "dec de" }, { "inc hl", "dec hl" }
    };
    int index = pair / 2, steps = state.stepped[index].steps;

    if (!high || !low || steps == 0 || abs(steps) > limit ||
        state.stepped[index].high != high || state.stepped[index].low != low)
        return NULL;
    return text[index][steps > 0];
}

static int slot_location(const PeepOperand *operand)
{
    if (operand->kind != PEEP_OPERAND_FRAME || !operand->frame_offset_valid ||
        operand->frame_offset < -128 || operand->frame_offset > 127)
        return -1;
    return REGISTER_COUNT + SLOT_BIAS + operand->frame_offset;
}

static int register_holding(int value)
{
    int index;

    for (index = 0; index < REGISTER_COUNT; ++index)
        if (value != 0 && state.value[index] == value)
            return index;
    return -1;
}

/* Reuse a value for "ld r,X" and return the value r now holds. */
static void number_byte_load(int line, int to, int value)
{
    char text[32];
    int holder;
    Cost old;

    if (state.value[to] == value) {
        plan_removal(line);
        return;
    }
    holder = register_holding(value);
    if (holder >= 0 &&
        load_cost(code[line].left, code[line].right, &old) && old.cycles > 4) {
        snprintf(text, sizeof(text), "ld %c,%c", register_names[to],
                 register_names[holder]);
        plan_edit(line, text);
    }
    state.value[to] = value;
}

static void number_word_load(int line, int pair)
{
    int high, low, high_holder, low_holder;
    char text[48];

    immediate_values(code[line].right, &high, &low);
    high_holder = register_holding(high);
    low_holder = register_holding(low);
    if (state.value[pair] == high && state.value[pair + 1] == low) {
        plan_removal(line);
    } else if (state.value[pair] == high && low_holder >= 0) {
        snprintf(text, sizeof(text), "ld %c,%c", register_names[pair + 1],
                 register_names[low_holder]);
        plan_edit(line, text);
    } else if (state.value[pair + 1] == low && high_holder >= 0) {
        snprintf(text, sizeof(text), "ld %c,%c", register_names[pair],
                 register_names[high_holder]);
        plan_edit(line, text);
    } else if (state.value[pair] == high && is_constant_value(low)) {
        snprintf(text, sizeof(text), "ld %c,%d", register_names[pair + 1], low - 1);
        plan_edit(line, text);
    } else if (state.value[pair + 1] == low && is_constant_value(high)) {
        snprintf(text, sizeof(text), "ld %c,%d", register_names[pair], high - 1);
        plan_edit(line, text);
    }
    state.value[pair] = high;
    state.value[pair + 1] = low;
}

/* Record what an instruction leaves behind; loads were handled already. */
static void number_result(const ValueLine *at)
{
    int accumulator = state.value[LOC_A];
    int left = register_index(at->left), pair = pair_index(at->left);
    int step = !strcmp(at->op, "inc") ? 1 : !strcmp(at->op, "dec") ? -1 : 0;
    int index;

    if (!strcmp(at->op, "ex")) {
        for (index = LOC_D; index <= LOC_E; ++index) {
            int held = state.value[index];

            state.value[index] = state.value[index + 2];
            state.value[index + 2] = held;
        }
        return;
    }
    if (step != 0 && (left >= 0 || pair >= 0)) {
        if (left >= 0) {
            int value = state.value[left];

            state.value[left] = is_constant_value(value)
                ? constant_value(value - 1 + step) : next_value++;
            forget_condition();
            state.zero_if_z[0] = state.value[left];
        } else {
            int high = state.value[pair], low = state.value[pair + 1];

            if (is_constant_value(high) && is_constant_value(low)) {
                long word = (high - 1) * 256L + (low - 1) + step;

                state.value[pair] = constant_value(word >> 8);
                state.value[pair + 1] = constant_value(word);
            } else {
                state.value[pair] = state.value[pair + 1] = 0;
            }
        }
        return;
    }
    if (at->writes & ((unsigned)ALL_FLAGS << FLAG_SHIFT))
        forget_condition();
    if (!at->right[0] && left >= 0) {
        if (!strcmp(at->op, "or")) {
            int operand = value_at(left);

            accumulator = value_at(LOC_A);
            state.zero_if_z[0] = accumulator;
            state.zero_if_z[1] = operand;
            if (operand != accumulator) {
                if (operand == constant_value(0))
                    ;
                else if (accumulator == constant_value(0))
                    state.value[LOC_A] = operand;
                else
                    state.value[LOC_A] = next_value++;
            }
            return;
        }
        if (!strcmp(at->op, "and") && left == LOC_A) {
            state.zero_if_z[0] = value_at(LOC_A);
            return;
        }
        if ((!strcmp(at->op, "xor") || !strcmp(at->op, "sub")) && left == LOC_A) {
            state.value[LOC_A] = constant_value(0);
            return;
        }
    }
    if (!strcmp(at->op, "cp") && is_immediate(at->left)) {
        char *stop;
        long number = peep_parse_constant(at->left, &stop);

        if (*stop == 0) {
            state.equal_if_z = value_at(LOC_A);
            state.equal_constant = constant_value(number);
        }
        return;
    }
    for (index = 0; index < REGISTER_COUNT; ++index)
        if (at->writes & (1u << index))
            state.value[index] = 0;
}

/* A pair that is loaded again with the word it was stepped from: step back,
 * which is shorter. Returns the last line of the load, or -1. */
static int reuse_stepped_pair(int line, int frame)
{
    const ValueLine *at = &code[line];
    int pair = pair_index(at->left), low_register = register_index(at->left);
    int high, low, last = line;
    const char *text;

    if (at->kind != VALUE_LINE_CODE || at->is_volatile || strcmp(at->op, "ld"))
        return -1;
    if (pair >= 0) {
        if (is_immediate(at->right)) {
            immediate_values(at->right, &high, &low);
            /* pass_combine_loads looks for the address of a symbol. */
            if (!is_constant_value(high) || !is_constant_value(low))
                return -1;
        } else {
            int index = is_absolute(at->right) && !peep_symbol_is_volatile(at->right)
                ? find_global(at->right) : -1;

            if (index < 0)
                return -1;
            high = state.globals[index].high;
            low = state.globals[index].low;
        }
    } else {
        int high_slot, low_slot;

        last = next_code_line(line);
        if (!frame || (low_register != LOC_C && low_register != LOC_E &&
                       low_register != LOC_L) ||
            last >= nlines || code[last].kind != VALUE_LINE_CODE ||
            code[last].is_volatile || strcmp(code[last].op, "ld") ||
            register_index(code[last].left) != low_register - 1)
            return -1;
        low_slot = slot_location(&peep_line_info(line)->right);
        high_slot = slot_location(&peep_line_info(last)->right);
        if (low_slot < 0 || high_slot < 0)
            return -1;
        pair = low_register - 1;
        low = value_at(low_slot);
        high = value_at(high_slot);
    }
    /* Copies from registers are as short, and may make way for their source. */
    if ((state.value[pair] == high || register_holding(high) >= 0) &&
        (state.value[pair + 1] == low || register_holding(low) >= 0))
        return -1;
    text = step_back(pair, high, low, last == line ? 1 : 2);
    if (!text)
        return -1;
    plan_edit(line, text);
    if (last != line) {
        if (abs(state.stepped[pair / 2].steps) == 2)
            plan_edit(last, text);
        else
            plan_removal(last);
    }
    memset(&state.stepped[pair / 2], 0, sizeof(state.stepped[0]));
    state.value[pair] = high;
    state.value[pair + 1] = low;
    return last;
}

static void forget_slots(const unsigned char *escaped, int all)
{
    int slot;

    for (slot = 0; slot < SLOT_COUNT; ++slot)
        if (all || escaped[slot])
            state.value[REGISTER_COUNT + slot] = 0;
}

static void number_function(int start, int end)
{
    unsigned char escaped[SLOT_COUNT];
    int frame = peep_frame_slots_escaping(start, end, escaped);
    int line, index;

    next_value = FIRST_VALUE;
    forget_everything();
    for (line = start; line < end; ++line) {
        const ValueLine *at = &code[line];
        const PeepLineInfo *info = peep_line_info(line);
        int to, from, slot, last;

        if (at->kind == VALUE_LINE_SKIP)
            continue;
        last = reuse_stepped_pair(line, frame);
        if (last >= 0) {
            line = last;
            continue;
        }
        track_steps(line);
        if (at->kind == VALUE_LINE_BARRIER || at->kind == VALUE_LINE_CALL) {
            unsigned writes = at->writes;

            if (info->opcode != PEEP_OPCODE_CALL || !frame) {
                forget_everything();
                continue;
            }
            forget_condition();
            forget_globals();
            for (index = 0; index < REGISTER_COUNT; ++index)
                if (writes & (1u << index))
                    state.value[index] = 0;
            forget_slots(escaped, 0);
            continue;
        }
        if (at->kind == VALUE_LINE_BRANCH) {
            if (!strcmp(at->left, "nz")) {
                learn_value(state.zero_if_z[0], constant_value(0));
                learn_value(state.zero_if_z[1], constant_value(0));
                learn_value(state.equal_if_z, state.equal_constant);
            }
            continue;
        }
        if (strcmp(at->op, "ld")) {
            if (info->effects.memory_written & PEEP_MEM_INDIRECT)
                forget_globals();
            slot = !frame || !(info->effects.memory_written & PEEP_MEM_FRAME) ? -1
                : slot_location(info->right.kind == PEEP_OPERAND_FRAME
                                    ? &info->right : &info->left);
            if (slot >= 0)
                state.value[slot] = 0;
            else if (info->effects.memory_written & ~(unsigned)PEEP_MEM_STACK)
                forget_slots(escaped, !frame ||
                             (info->effects.memory_written & PEEP_MEM_FRAME));
            number_result(at);
            continue;
        }
        to = register_index(at->left);
        from = register_index(at->right);
        if (to >= 0) {
            if (from >= 0) {
                number_byte_load(line, to, value_at(from));
            } else if (is_immediate(at->right)) {
                char *stop;
                long number = peep_parse_constant(at->right, &stop);

                if (stop != at->right && *stop == 0)
                    number_byte_load(line, to, constant_value(number));
                else
                    state.value[to] = 0;
            } else if (frame && (slot = slot_location(&info->right)) >= 0) {
                number_byte_load(line, to, value_at(slot));
            } else {
                state.value[to] = 0;
            }
            continue;
        }
        to = pair_index(at->left);
        if (to >= 0) {
            if (is_immediate(at->right))
                number_word_load(line, to);
            else if (is_absolute(at->right) && !at->is_volatile)
                number_global_load(line, to);
            else
                state.value[to] = state.value[to + 1] = 0;
            continue;
        }
        if (is_absolute(at->left)) {
            int source = pair_index(at->right);

            forget_global_overlaps(at->left);
            if (source >= 0)
                remember_global(at->left, value_at(source), value_at(source + 1));
            continue;
        }
        if (info->effects.memory_written & PEEP_MEM_INDIRECT)
            forget_globals();
        slot = frame ? slot_location(&info->left) : -1;
        if (slot >= 0) {
            if (from >= 0) {
                int value = value_at(from);

                if (state.value[slot] == value)
                    plan_removal(line);
                state.value[slot] = value;
            } else {
                char *stop;
                long number = peep_parse_constant(at->right, &stop);

                state.value[slot] = stop != at->right && *stop == 0
                    ? constant_value(number) : 0;
            }
        } else if (info->effects.memory_written & ~(unsigned)PEEP_MEM_GLOBAL) {
            forget_slots(escaped, !frame ||
                         (info->effects.memory_written & PEEP_MEM_FRAME));
        }
    }
}

static int stage_reuse_values(void)
{
    int start, end, first;

    begin_stage();
    for (start = 0; start < nlines; start = end) {
        find_function_bounds_any(start, &first, &end);
        if (end <= start)
            end = start + 1;
        number_function(start, end);
    }
    return end_stage();
}

/* ------------------------------------------------------------------ */
/* Stage 2: dead results                                              */

/* dcc marks a function cacheable when none of its locals is volatile. */
static int frame_loads_are_plain(int start, int end)
{
    int cacheable = 0, line;

    for (line = start; line < end; ++line) {
        if (lines[line][0] != ';')
            continue;
        if (strstr(lines[line], "@dcc.volatile-parameter"))
            return 0;
        if (strstr(lines[line], "@dcc.frame-cacheable"))
            cacheable = 1;
    }
    return cacheable;
}

static int stage_remove_dead_results(void)
{
    int start, end, line;

    begin_stage();
    for (start = 0; start < nlines; start = end) {
        int frame;

        find_function_bounds_any(start, &line, &end);
        if (end <= start)
            end = start + 1;
        frame = frame_loads_are_plain(start, end);
        for (line = start; line < end; ++line) {
            const ValueLine *at = &code[line];
            const PeepEffects *effects = &peep_line_info(line)->effects;
            unsigned other = effects->memory_read & ~(unsigned)PEEP_MEM_FRAME;

            if (at->kind != VALUE_LINE_CODE || (at->live_out & at->writes) ||
                (at->writes & ~(BYTE_REGISTERS |
                                ((unsigned)ALL_FLAGS << FLAG_SHIFT))) ||
                at->is_volatile || effects->memory_written || other ||
                (effects->memory_read && !frame) || at->writes == 0)
                continue;
            plan_removal(line);
        }
    }
    return end_stage();
}

/* ------------------------------------------------------------------ */
/* Stage 3: copies and exchanges                                      */

static void identity_map(RegisterMap *map)
{
    memcpy(map->source, register_names, REGISTER_COUNT);
    memcpy(map->target, register_names, REGISTER_COUNT);
}

/* Rename one register, pair or address operand. */
static int rename_operand(char *text, const char *names)
{
    int index = register_index(text);
    int bracket = text[0] == '(';
    int high, low;

    if (index >= 0) {
        text[0] = names[index];
        return 1;
    }
    if (bracket && strcmp(text, "(hl)") && strcmp(text, "(de)") &&
        strcmp(text, "(bc)"))
        return 1;
    if (bracket) {
        char pair[3] = { text[1], text[2], 0 };

        index = pair_index(pair);
    } else {
        index = pair_index(text);
    }
    if (index < 0)
        return 1;
    high = names[index];
    low = names[index + 1];
    if (!((high == 'b' && low == 'c') || (high == 'd' && low == 'e') ||
          (high == 'h' && low == 'l')))
        return 0;
    text[bracket] = (char)high;
    text[bracket + 1] = (char)low;
    return 1;
}

/* Apply `map` to a line. Returns 0 when no such instruction exists, and
 * otherwise adds the cost change; *text is empty for a copy onto itself. */
static int rename_line(int line, const RegisterMap *map, char *text, size_t size,
                       Cost *change)
{
    const ValueLine *at = &code[line];
    char left[56], right[56];
    unsigned mentioned = 0;
    Cost old, new;
    int index, loads = !strcmp(at->op, "ld") || !strcmp(at->op, "pop");
    int renames = 0;

    for (index = 0; index < REGISTER_COUNT; ++index)
        if (((at->reads & (1u << index)) &&
             map->source[index] != register_names[index]) ||
            ((at->writes & (1u << index)) &&
             map->target[index] != register_names[index])) {
            renames = 1;
            /* Read and rewritten in place: both names must agree. */
            if (!loads && (at->reads & at->writes & (1u << index)) &&
                map->source[index] != map->target[index])
                return 0;
        }
    text[0] = 0;
    if (!renames)
        return 1;
    if (at->is_volatile)
        return 0;
    strcpy(left, at->left);
    strcpy(right, at->right);
    if (!rename_operand(left, loads && left[0] != '(' ? map->target
                                                      : map->source) ||
        !rename_operand(right, map->source))
        return 0;
    /* Every renamed register must have been written out in the operands. */
    {
        const char *operands[2];
        int operand;

        operands[0] = at->left;
        operands[1] = at->right;
        for (operand = 0; operand < 2; ++operand) {
            const char *name = operands[operand];
            char bare[3] = { 0, 0, 0 };
            int single = register_index(name), pair;

            if (single >= 0) {
                mentioned |= 1u << single;
                continue;
            }
            if (name[0] == '(' && strlen(name) == 4)
                ++name;
            if (name[0] && name[1])
                bare[0] = name[0], bare[1] = name[1];
            pair = name[0] && (!name[2] || name[2] == ')') ? pair_index(bare) : -1;
            if (pair >= 0)
                mentioned |= 3u << pair;
        }
        /* The accumulator of an ALU operation is implied, not renameable. */
        if (peep_line_info(line)->opcode == PEEP_OPCODE_ALU &&
            strcmp(at->op, "inc") && strcmp(at->op, "dec") &&
            (at->reads | at->writes) & PEEP_REG_A &&
            (map->source[LOC_A] != 'a' || map->target[LOC_A] != 'a'))
            return 0;
        for (index = 0; index < REGISTER_COUNT; ++index)
            if (((at->reads | at->writes) & (1u << index)) &&
                !(mentioned & (1u << index)) &&
                (map->source[index] != register_names[index] ||
                 map->target[index] != register_names[index]))
                return 0;
    }
    if (!instruction_cost(at->op, at->left, at->right, &old) ||
        !instruction_cost(at->op, left, right, &new))
        return 0;
    if (!strcmp(at->op, "ld") && !strcmp(left, right)) {
        change->cycles -= old.cycles;
        change->bytes -= old.bytes;
        strcpy(text, "-");
        return 1;
    }
    change->cycles += new.cycles - old.cycles;
    change->bytes += new.bytes - old.bytes;
    if (right[0])
        snprintf(text, size, "%s %s,%s", at->op, left, right);
    else
        snprintf(text, size, "%s %s", at->op, left);
    return 1;
}

/* One candidate renaming: edits are held back until it is known to pay. */
typedef struct Renaming {
    int lines[WINDOW_LIMIT + 2];
    char text[WINDOW_LIMIT + 2][64];
    int count;
    Cost change;
} Renaming;

static Renaming renaming;

static int renaming_add(int line, const RegisterMap *map)
{
    if (renaming.count > WINDOW_LIMIT || claimed[line] ||
        !rename_line(line, map, renaming.text[renaming.count],
                     sizeof(renaming.text[0]), &renaming.change))
        return 0;
    renaming.lines[renaming.count++] = line;
    return 1;
}

static int renaming_apply(int first, int last)
{
    int index;

    if (renaming.change.bytes > 0 || renaming.change.cycles > 0 ||
        (renaming.change.bytes == 0 && renaming.change.cycles == 0))
        return 0;
    for (index = 0; index < renaming.count; ++index) {
        const char *text = renaming.text[index];

        if (!strcmp(text, "-"))
            plan_removal(renaming.lines[index]);
        else if (text[0])
            plan_edit(renaming.lines[index], text);
        claimed[renaming.lines[index]] = 1;
    }
    for (index = first; index <= last; ++index) {
        if (code[index].kind != VALUE_LINE_SKIP)
            plan_removal(index);
        claimed[index] = 1;
    }
    return 1;
}

static void renaming_begin(int cycles, int bytes)
{
    renaming.count = 0;
    renaming.change.cycles = -cycles;
    renaming.change.bytes = -bytes;
}

static unsigned branch_target_live(int line)
{
    const PeepFlowLine *flow = peep_flow_line(line);
    unsigned live = 0;
    int successor;

    for (successor = 0; successor < flow->successor_count; ++successor)
        if (flow->successors[successor] != line + 1)
            live |= code[flow->successors[successor]].live_in;
    return live;
}

/* A copy moves from[k] into to[k]; both are single byte registers. */
typedef struct Copy {
    int from[2];
    int to[2];
    int count;
    int first, last;                /* its lines */
    int cycles, bytes;
} Copy;

static unsigned copy_mask(const int *registers, int count)
{
    unsigned mask = 0;

    while (count-- > 0)
        mask |= 1u << registers[count];
    return mask;
}

/* Compute the value in its destination: the source register is dead after
 * the copy, so everything back to its definition can use the other name. */
static int retarget_copy_source(const Copy *copy)
{
    unsigned active_from = copy_mask(copy->from, copy->count);
    unsigned active_to = copy_mask(copy->to, copy->count);
    int line, part;

    if (code[copy->last].live_out & active_from & ~active_to)
        return 0;
    if (active_from & active_to)
        return 0;
    renaming_begin(copy->cycles, copy->bytes);
    for (line = copy->first - 1;
         line >= 0 && copy->first - line <= WINDOW_LIMIT; --line) {
        const ValueLine *at = &code[line];
        int defines = !strcmp(at->op, "ld") || !strcmp(at->op, "pop");
        RegisterMap map;

        if (at->kind == VALUE_LINE_SKIP)
            continue;
        if (at->kind == VALUE_LINE_BRANCH) {
            if (claimed[line] ||
                (branch_target_live(line) & (active_from | active_to)))
                return 0;
            continue;
        }
        if (at->kind != VALUE_LINE_CODE)
            return 0;
        identity_map(&map);
        for (part = 0; part < copy->count; ++part) {
            unsigned from = 1u << copy->from[part], to = 1u << copy->to[part];

            if (!(active_from & from))
                continue;
            if (at->writes & to)
                return 0;
            map.target[copy->from[part]] = register_names[copy->to[part]];
            if (defines && (at->writes & from))
                continue;           /* it still reads the older value */
            if (at->reads & to)
                return 0;
            map.source[copy->from[part]] = register_names[copy->to[part]];
        }
        if (!renaming_add(line, &map))
            return 0;
        for (part = 0; part < copy->count; ++part)
            if (defines && (at->writes & (1u << copy->from[part]) & active_from)) {
                active_from &= ~(1u << copy->from[part]);
                active_to &= ~(1u << copy->to[part]);
            }
        if (active_from == 0)
            return renaming_apply(copy->first, copy->last);
    }
    return 0;
}

/* Keep using the source: rename the destination in what follows. With
 * `take_over` the source is dead, so even updates in place can move there. */
static int forward_copy_source(const Copy *copy, int take_over)
{
    unsigned from_mask = copy_mask(copy->from, copy->count);
    unsigned active = copy_mask(copy->to, copy->count);
    int line, part;

    if (from_mask & active)
        return 0;
    if (take_over && (code[copy->last].live_out & from_mask))
        return 0;
    renaming_begin(copy->cycles, copy->bytes);
    for (line = copy->last + 1;
         line < nlines && line - copy->last <= WINDOW_LIMIT; ++line) {
        const ValueLine *at = &code[line];
        int defines = !strcmp(at->op, "ld") || !strcmp(at->op, "pop");
        unsigned finished = 0;
        RegisterMap map;

        active &= at->live_in;
        if (active == 0)
            return renaming_apply(copy->first, copy->last);
        if (at->kind == VALUE_LINE_SKIP)
            continue;
        if (at->kind == VALUE_LINE_BRANCH) {
            if (claimed[line] || (branch_target_live(line) & active))
                return 0;
            continue;
        }
        if (at->kind != VALUE_LINE_CODE)
            return 0;
        identity_map(&map);
        for (part = 0; part < copy->count; ++part) {
            unsigned from = 1u << copy->from[part], to = 1u << copy->to[part];
            int redefined;

            if (!(active & to))
                continue;
            map.source[copy->to[part]] = register_names[copy->from[part]];
            redefined = defines && (at->writes & to);
            if (take_over) {
                if ((at->reads | at->writes) & from)
                    return 0;
                if (!redefined)
                    map.target[copy->to[part]] = register_names[copy->from[part]];
            } else {
                if (!redefined && (at->writes & to))
                    return 0;
                if ((at->writes & from) && !redefined && (at->live_out & to))
                    return 0;
                if (at->writes & from)
                    finished |= to;
            }
            if (redefined)
                finished |= to;
        }
        if (!renaming_add(line, &map))
            return 0;
        active &= ~finished;
        if (active == 0)
            return renaming_apply(copy->first, copy->last);
    }
    return 0;
}

/* Drop "ex de,hl" by exchanging the names on one side of it, back to where
 * neither pair is live, or on to there or to the next exchange. */
static int swap_exchange_side(int exchange, int direction)
{
    const unsigned pairs = PEEP_REG_DE | PEEP_REG_HL;
    RegisterMap map;
    int line;

    memcpy(map.source, "abchlde", REGISTER_COUNT);
    memcpy(map.target, "abchlde", REGISTER_COUNT);
    renaming_begin(4, 1);
    for (line = exchange + direction;
         line >= 0 && line < nlines &&
         (line - exchange) * direction <= WINDOW_LIMIT;
         line += direction) {
        const ValueLine *at = &code[line];

        if (direction > 0 && !(at->live_in & pairs))
            return renaming_apply(exchange, exchange);
        if (direction < 0 && !(at->live_out & pairs))
            return renaming_apply(exchange, exchange);
        if (at->kind == VALUE_LINE_SKIP)
            continue;
        if (at->kind == VALUE_LINE_BRANCH) {
            if (claimed[line] || (branch_target_live(line) & pairs))
                return 0;
            continue;
        }
        if (at->kind != VALUE_LINE_CODE)
            return 0;
        if (!strcmp(at->op, "ex")) {
            if (claimed[line] || renaming.count > WINDOW_LIMIT)
                return 0;
            renaming.lines[renaming.count] = line;
            strcpy(renaming.text[renaming.count++], "-");
            renaming.change.cycles -= 4;
            renaming.change.bytes -= 1;
            return renaming_apply(exchange, exchange);
        }
        if (!renaming_add(line, &map))
            return 0;
    }
    return 0;
}

static int is_register_copy(int line, int *to, int *from)
{
    const ValueLine *at;

    if (line >= nlines)
        return 0;
    at = &code[line];
    if (at->kind != VALUE_LINE_CODE || strcmp(at->op, "ld") || claimed[line])
        return 0;
    *to = register_index(at->left);
    *from = register_index(at->right);
    return *to >= 0 && *from >= 0;
}

static int try_copy(const Copy *copy)
{
    return retarget_copy_source(copy) || forward_copy_source(copy, 0) ||
           forward_copy_source(copy, 1);
}

static void describe_exchange(Copy *copy, int line, int from, int to)
{
    copy->count = 2;
    copy->first = copy->last = line;
    copy->cycles = 4;
    copy->bytes = 1;
    copy->from[0] = from;
    copy->from[1] = from + 1;
    copy->to[0] = to;
    copy->to[1] = to + 1;
}

static int stage_remove_copies(void)
{
    int line;

    begin_stage();
    for (line = 0; line < nlines; ++line) {
        int next = next_code_line(line);
        Copy copy;

        if (claimed[line] || code[line].kind != VALUE_LINE_CODE)
            continue;
        if (!strcmp(code[line].op, "ex")) {
            unsigned live = code[line].live_out;

            if (!(live & PEEP_REG_HL)) {
                describe_exchange(&copy, line, LOC_H, LOC_D);
                if (retarget_copy_source(&copy) || forward_copy_source(&copy, 1))
                    continue;
            } else if (!(live & PEEP_REG_DE)) {
                describe_exchange(&copy, line, LOC_D, LOC_H);
                if (retarget_copy_source(&copy) || forward_copy_source(&copy, 1))
                    continue;
            }
            if (!swap_exchange_side(line, 1))
                swap_exchange_side(line, -1);
            continue;
        }
        if (!is_register_copy(line, &copy.to[0], &copy.from[0]))
            continue;
        if (is_register_copy(next, &copy.to[1], &copy.from[1]) &&
            copy.to[1] != copy.from[0] && copy.to[0] != copy.from[1] &&
            copy.to[1] != copy.to[0] && copy.from[1] != copy.from[0]) {
            copy.count = 2;
            copy.first = line;
            copy.last = next;
            copy.cycles = 8;
            copy.bytes = 2;
            if (try_copy(&copy))
                continue;
        }
        copy.count = 1;
        copy.first = copy.last = line;
        copy.cycles = 4;
        copy.bytes = 1;
        try_copy(&copy);
    }
    return end_stage();
}

/* ------------------------------------------------------------------ */
/* Stage 4: values saved on the stack around code that leaves them alone */

static int is_helper_call(const ValueLine *at)
{
    return at->kind == VALUE_LINE_BARRIER && !strcmp(at->op, "call") &&
           at->reads != EVERYTHING && at->writes != EVERYTHING;
}

/* "push P ... pop Q" with nothing else reaching the saved word. P unchanged
 * between: copy it at the pop, or do nothing when Q is P. Q unused between:
 * copy at the push. */
static int remove_stack_round_trip(int push)
{
    int from = pair_index(code[push].left), to, line, depth = 1, k;
    unsigned touched = 0, written = 0;
    char high[16], low[16];

    if (from < 0 || claimed[push])
        return 0;
    for (line = push + 1; line < nlines && line - push <= WINDOW_LIMIT; ++line) {
        const ValueLine *at = &code[line];

        if (at->kind == VALUE_LINE_SKIP)
            continue;
        if ((at->kind != VALUE_LINE_CODE && !is_helper_call(at)) || claimed[line])
            return 0;
        if (!strcmp(at->op, "push")) {
            ++depth;
        } else if (!strcmp(at->op, "pop")) {
            if (--depth == 0)
                break;
        } else if (at->kind == VALUE_LINE_CODE &&
                   ((at->reads | at->writes) & PEEP_REG_SP)) {
            return 0;
        }
        touched |= at->reads | at->writes;
        written |= at->writes;
    }
    if (line >= nlines || depth != 0)
        return 0;
    to = pair_index(code[line].left);
    if (to < 0)
        return 0;
    snprintf(high, sizeof(high), "ld %c,%c", register_names[to],
             register_names[from]);
    snprintf(low, sizeof(low), "ld %c,%c", register_names[to + 1],
             register_names[from + 1]);
    if (!(written & (3u << from))) {
        if (to == from) {
            plan_removal(push);
            plan_removal(line);
        } else {
            /* Both slots become copies when they are neighbours in effect:
             * the high byte can move early only if Q is free until then. */
            if ((touched & (1u << to)) || (code[push].live_out & (1u << to)))
                return 0;
            plan_edit(push, high);
            plan_edit(line, low);
        }
    } else if (to != from && !(touched & (3u << to)) &&
               !(code[push].live_out & (3u << to))) {
        /* One line holds one instruction; ex does both when P is spent. */
        if (from + to != LOC_D + LOC_H || (code[push].live_out & (3u << from)))
            return 0;
        plan_edit(push, "ex de,hl");
        plan_removal(line);
    } else {
        return 0;
    }
    for (k = push; k <= line; ++k)
        claimed[k] = 1;
    return 1;
}

/* ------------------------------------------------------------------ */
/* Stage 5: fields reached through a copy of an index register        */

/* "push iy / pop hl", a constant added, then loads and stores through HL as
 * it steps along: address them as (iy+N) and leave HL out of it. */
static int address_through_index(int push)
{
    const char *base = code[push].left;
    char edits[WINDOW_LIMIT + 2][64];
    int edit_lines[WINDOW_LIMIT + 2];
    int count = 0, line, k, loaded_de = -1;
    long offset = 0;
    Cost change = { -25, -3 };
    unsigned index_register = base[1] == 'y' ? PEEP_REG_IY : PEEP_REG_IX;
    int pop = next_code_line(push);

    if (pop >= nlines || strcmp(code[pop].op, "pop") ||
        strcmp(code[pop].left, "hl") || claimed[push] || claimed[pop])
        return 0;
    for (line = pop + 1; line < nlines && line - push <= WINDOW_LIMIT; ++line) {
        const ValueLine *at = &code[line];
        const char *memory;
        char text[64], other[56];
        Cost cost;
        int to, store;

        if (!(at->live_in & PEEP_REG_HL))
            break;
        if (at->kind == VALUE_LINE_SKIP)
            continue;
        if (at->kind != VALUE_LINE_CODE || claimed[line] || at->is_volatile ||
            (at->writes & index_register) || count >= WINDOW_LIMIT)
            return 0;
        edit_lines[count] = line;
        edits[count][0] = 0;
        if (!strcmp(at->op, "ld") && !strcmp(at->left, "de") &&
            is_immediate(at->right) && loaded_de < 0) {
            int next = next_code_line(line);
            char *stop;
            long number = peep_parse_constant(at->right, &stop);

            if (*stop == 0 && next < nlines && !claimed[next] &&
                !strcmp(code[next].op, "add") && !strcmp(code[next].left, "hl") &&
                !strcmp(code[next].right, "de")) {
                if (code[next].live_out & ((unsigned)PEEP_FLAG_C << FLAG_SHIFT))
                    return 0;
                offset += number > 32767 ? number - 65536 : number;
                loaded_de = line;
                if (!(code[next].live_out & PEEP_REG_DE)) {
                    strcpy(edits[count++], "-");
                    change.cycles -= 10;
                    change.bytes -= 3;
                } else {
                    ++count;
                }
                edit_lines[count] = next;
                strcpy(edits[count++], "-");
                change.cycles -= 11;
                change.bytes -= 1;
                line = next;
                continue;
            }
        }
        if ((!strcmp(at->op, "inc") || !strcmp(at->op, "dec")) &&
            !strcmp(at->left, "hl")) {
            offset += at->op[0] == 'i' ? 1 : -1;
            strcpy(edits[count++], "-");
            change.cycles -= 6;
            change.bytes -= 1;
            continue;
        }
        if (!((at->reads | at->writes) & PEEP_REG_HL)) {
            ++count;
            continue;
        }
        store = !strcmp(at->left, "(hl)");
        memory = store ? at->left : at->right;
        if (offset < -128 || offset > 127)
            return 0;
        if (!strcmp(at->op, "ld") && !strcmp(memory, "(hl)")) {
            strcpy(other, store ? at->right : at->left);
            to = register_index(other);
            if ((to < 0 && !(store && is_immediate(other))) ||
                (store && to >= LOC_H))
                return 0;
            if (store)
                snprintf(text, sizeof(text), "ld (%s%+ld),%s", base, offset, other);
            else
                snprintf(text, sizeof(text), "ld %s,(%s%+ld)", other, base, offset);
            if (!load_cost(at->left, at->right, &cost))
                return 0;
            change.cycles += 19 - cost.cycles;
            change.bytes += (to < 0 ? 4 : 3) - cost.bytes;
        } else if (store && !at->right[0] &&
                   (!strcmp(at->op, "or") || !strcmp(at->op, "and") ||
                    !strcmp(at->op, "xor") || !strcmp(at->op, "cp") ||
                    !strcmp(at->op, "sub"))) {
            snprintf(text, sizeof(text), "%s (%s%+ld)", at->op, base, offset);
            to = -1;
            change.cycles += 12;
            change.bytes += 2;
        } else {
            return 0;
        }
        strcpy(edits[count++], text);
        if (!store && to >= LOC_H) {
            /* The address ends here, so its other half must be unwanted. */
            if (at->live_out & (1u << (LOC_H + LOC_L - to)))
                return 0;
            break;
        }
    }
    if (line >= nlines || line - push > WINDOW_LIMIT || change.bytes > 0 ||
        change.cycles >= 0)
        return 0;
    for (k = 0; k < count; ++k) {
        if (!strcmp(edits[k], "-"))
            plan_removal(edit_lines[k]);
        else if (edits[k][0])
            plan_edit(edit_lines[k], edits[k]);
        claimed[edit_lines[k]] = 1;
    }
    plan_removal(push);
    plan_removal(pop);
    claimed[push] = claimed[pop] = 1;
    return 1;
}

static int stage_remove_pushes(void)
{
    int line;

    begin_stage();
    for (line = 0; line < nlines; ++line) {
        if (code[line].kind != VALUE_LINE_CODE || strcmp(code[line].op, "push"))
            continue;
        if (!strcmp(code[line].left, "iy") || !strcmp(code[line].left, "ix"))
            address_through_index(line);
        else
            remove_stack_round_trip(line);
    }
    return end_stage();
}

int pass_register_values(void)
{
    int round, changed = 0;

    for (round = 0; round < MAX_ROUNDS; ++round) {
        int again = stage_reuse_values();

        again |= stage_remove_dead_results();
        again |= stage_remove_copies();
        again |= stage_remove_pushes();
        if (!again)
            break;
        changed = 1;
    }
    return changed;
}

/* ------------------------------------------------------------------ */
/* A pass of its own: shorter forms of adjacent loads                 */

static int is_plain_load(int line, const char *left, const char *right)
{
    return line < nlines && code[line].kind == VALUE_LINE_CODE &&
           !code[line].is_volatile && !strcmp(code[line].op, "ld") &&
           (left == NULL || !strcmp(code[line].left, left)) &&
           (right == NULL || !strcmp(code[line].right, right));
}

static int byte_constant(const char *text)
{
    char *end;
    long number = strtol(text, &end, 10);

    return text[0] >= '0' && text[0] <= '9' && *end == 0 && number < 256
        ? (int)number : -1;
}

/* "ld l,N / ld h,M", in either order, is "ld hl,N+256*M". */
static void combine_byte_constants(int line)
{
    static const char *const pairs[] = { "bc", "de", "hl" };
    int next = next_code_line(line);
    int number, other, pair;

    if (!is_plain_load(line, NULL, NULL) || !is_plain_load(next, NULL, NULL))
        return;
    number = byte_constant(code[line].right);
    other = byte_constant(code[next].right);
    if (number < 0 || other < 0 || code[line].left[1] || code[next].left[1])
        return;
    for (pair = 0; pair < 3; ++pair) {
        int high = pairs[pair][0], low = pairs[pair][1];
        char text[32];

        if (code[line].left[0] == low && code[next].left[0] == high)
            snprintf(text, sizeof(text), "ld %s,%d", pairs[pair], number + 256 * other);
        else if (code[line].left[0] == high && code[next].left[0] == low)
            snprintf(text, sizeof(text), "ld %s,%d", pairs[pair], other + 256 * number);
        else
            continue;
        plan_edit(line, text);
        plan_removal(next);
        return;
    }
}

/* "ld hl,(X) / ld a,l" is "ld a,(X)" where HL is not used again. */
static void combine_low_byte_load(int line)
{
    int next = next_code_line(line);
    char text[80];

    if (!is_plain_load(line, "hl", NULL) || !is_absolute(code[line].right) ||
        !is_plain_load(next, "a", "l") || (code[next].live_out & PEEP_REG_HL) ||
        peep_symbol_is_volatile(code[line].right))      /* both bytes are read */
        return;
    snprintf(text, sizeof(text), "ld a,%s", code[line].right);
    plan_edit(line, text);
    plan_removal(next);
}

/* The registers that a word is loaded into byte by byte, low one first. The
 * last byte may replace the pointer: "ld a,(hl) / inc hl / ld h,(hl)". */
static const char *loaded_pair(int low, int high)
{
    if (low < 0 || high < 0 || !is_plain_load(low, NULL, "(hl)") ||
        !is_plain_load(high, NULL, "(hl)") || code[low].left[1] || code[high].left[1])
        return NULL;
    if (code[low].left[0] == 'e' && code[high].left[0] == 'd')
        return "de";
    if (code[low].left[0] == 'c' && code[high].left[0] == 'b')
        return "bc";
    return code[low].left[0] == 'a' && code[high].left[0] == 'h' ? "hl" : NULL;
}

/* Write "(X+offset)"; X is a name, or a name with a number added. */
static int word_operand(char *text, size_t size, const char *address, int offset)
{
    size_t name = strspn(address, "_ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789");
    const char *rest = address + name;
    char *end;
    long added = 0;

    if (address[0] != '_')
        return 0;
    if (*rest == '+') {
        if (rest[1] < '0' || rest[1] > '9')
            return 0;
        added = strtol(rest + 1, &end, 10);
        rest = end;
    }
    if (*rest || added < 0 || added > 65000)
        return 0;
    added += offset;
    if (added == 0)
        return snprintf(text, size, "(%s)", address) < (int)size;
    return snprintf(text, size, "(%.*s+%ld)", (int)name, address, added) < (int)size;
}

/* "ld hl,X / ld e,(hl) / inc hl / ld d,(hl) / inc hl / ..." loads one or two
 * words: "ld de,(X)" and "ld hl,(X+2)" do, where HL is free or is itself the
 * last word. Returns whether it did. */
static int combine_word_loads(int line)
{
    int bytes[4], steps[4];
    const char *pairs[2] = { NULL, NULL };
    char text[80];
    int count = 0, words = 0, at, word, copy = -1, keeps_a = 0, last;

    if (!is_plain_load(line, "hl", NULL) || code[line].right[0] != '_')
        return 0;
    for (at = next_code_line(line); count < 4; at = next_code_line(at)) {
        if (!is_plain_load(at, NULL, "(hl)"))
            break;
        bytes[count] = at;
        steps[count] = next_code_line(at);
        at = steps[count++];
        if (at >= nlines || code[at].kind != VALUE_LINE_CODE ||
            strcmp(code[at].op, "inc") || strcmp(code[at].left, "hl"))
            break;
    }
    for (word = 0; word < 2 && 2 * word + 1 < count; ++word) {
        pairs[word] = loaded_pair(bytes[2 * word], bytes[2 * word + 1]);
        if (pairs[word] == NULL)
            break;
        ++words;
        if (pairs[word][0] == 'h')
            break;
    }
    if (words == 0 || count != 2 * words ||
        (words == 2 && !strcmp(pairs[0], pairs[1])))
        return 0;
    last = bytes[count - 1];
    if (pairs[words - 1][0] != 'h') {
        if (code[last].live_out & PEEP_REG_HL)
            return 0;
    } else {
        copy = next_code_line(last);
        if (code[last].live_out & PEEP_REG_L)
            return 0;
        if (!is_plain_load(copy, "l", "a"))
            copy = -1;
        keeps_a = (code[copy < 0 ? last : copy].live_out & PEEP_REG_A) != 0;
    }
    for (word = 0; word < words; ++word) {
        char operand[72];

        if (!word_operand(operand, sizeof(operand), code[line].right, 2 * word))
            return 0;
        snprintf(text, sizeof(text), "ld %s,%s", pairs[word], operand);
        plan_edit(word == 0 ? line : bytes[0], text);
    }
    for (at = words == 1 ? 0 : 1; at < count; ++at) {
        if (at == count - 1 && keeps_a)
            plan_edit(bytes[at], "ld a,l");
        else
            plan_removal(bytes[at]);
    }
    for (at = 0; at < count - 1; ++at)
        plan_removal(steps[at]);
    if (copy >= 0)
        plan_removal(copy);
    return 1;
}

/* "ex (sp),hl" counts too, although its effects are not modelled. */
static int is_step(int line, const char *op, const char *left, const char *right)
{
    return line < nlines && !strcmp(code[line].op, op) && !strcmp(code[line].left, left) &&
           !strcmp(code[line].right, right);
}

/* A long at HL is read low word first with the address kept on the stack, and
 * the low word is popped into HL or BC. Reading its bytes in order needs no
 * stack. HL ends at the last byte in both forms where BC takes the low word. */
static int combine_long_load(int line)
{
    static const char *const into_hl[] = {
        "ld e,(hl)", "inc hl", "ld d,(hl)", "inc hl", "ld a,(hl)", "inc hl",
        "ld h,(hl)", "ld l,a", "ex de,hl"
    };
    static const char *const into_bc[] = {
        "ld c,(hl)", "inc hl", "ld b,(hl)", "inc hl", "ld e,(hl)", "inc hl", "ld d,(hl)"
    };
    int at[11];
    const char *const *text;
    int count, k;

    if (!is_step(line, "push", "hl", ""))
        return 0;
    at[0] = line;
    for (k = 1; k < 11; ++k)
        at[k] = next_code_line(at[k - 1]);
    if (!is_plain_load(at[1], "a", "(hl)") || !is_step(at[2], "inc", "hl", "") ||
        !is_plain_load(at[3], "h", "(hl)") || !is_plain_load(at[4], "l", "a") ||
        !is_step(at[5], "ex", "(sp)", "hl") || !is_step(at[6], "inc", "hl", "") ||
        !is_step(at[7], "inc", "hl", "") || !is_plain_load(at[8], "e", "(hl)") ||
        !is_step(at[9], "inc", "hl", "") || !is_plain_load(at[10], "d", "(hl)"))
        return 0;
    k = next_code_line(at[10]);
    if (is_step(k, "pop", "hl", "")) {
        text = into_hl;
        count = 9;
    } else if (is_step(k, "pop", "bc", "")) {
        text = into_bc;
        count = 7;
    } else {
        return 0;
    }
    plan_removal(k);
    /* A still held the low byte. */
    if (code[k].live_out & PEEP_REG_A)
        plan_edit(at[10], count == 9 ? "ld a,l" : "ld a,c");
    else
        plan_removal(at[10]);
    for (k = 0; k < 10; ++k) {
        if (k < count)
            plan_edit(at[k], text[k]);
        else
            plan_removal(at[k]);
    }
    return 1;
}

static int is_planned(int line)
{
    return planned_edits[line] || planned_removals[line];
}

/* "ld de,N / add hl,de" with a small N is a run of "inc hl" or "dec hl". */
static int shorten_small_add(int line)
{
    int add = next_code_line(line);
    int pair, count;
    long number;
    char *end;

    if (!is_plain_load(line, NULL, NULL) || add >= nlines || is_planned(add) ||
        !is_step(add, "add", "hl", code[line].left))
        return 0;
    pair = pair_index(code[line].left);
    if ((pair != LOC_B && pair != LOC_D) ||
        (code[add].live_out & (3u << pair | (unsigned)PEEP_FLAG_C << FLAG_SHIFT)))
        return 0;
    number = strtol(code[line].right, &end, 10);
    if (end == code[line].right || *end)
        return 0;
    if (number > 32767)
        number -= 65536;
    count = (int)labs(number);
    /* Two lines are free, so a third step has no place to go. */
    if (count < 1 || count > 2)
        return 0;
    plan_edit(line, number < 0 ? "dec hl" : "inc hl");
    if (count == 2)
        plan_edit(add, number < 0 ? "dec hl" : "inc hl");
    else
        plan_removal(add);
    return 1;
}

/* A test whose flags an earlier one already left, or a shorter equal one. */
static int shorten_flag_test(int line)
{
    const unsigned other = (unsigned)(PEEP_FLAG_C | PEEP_FLAG_PV) << FLAG_SHIFT;
    const unsigned flags = (unsigned)ALL_FLAGS << FLAG_SHIFT;
    int next;

    if (code[line].kind != VALUE_LINE_CODE || code[line].is_volatile)
        return 0;
    if (is_step(line, "and", "255", "")) {
        if (code[line].live_out & flags)
            plan_edit(line, "or a");
        else
            plan_removal(line);
        return 1;
    }
    if (is_step(line, "cp", "0", "") &&
        !(code[line].live_out & ((unsigned)PEEP_FLAG_PV << FLAG_SHIFT))) {
        plan_edit(line, "or a");
        return 1;
    }
    next = next_code_line(line);
    if (next >= nlines || !is_step(next, "or", "a", "") || is_planned(next))
        return 0;
    if (!strcmp(code[line].op, "and") || !strcmp(code[line].op, "or") ||
        !strcmp(code[line].op, "xor") ||
        ((is_step(line, "inc", "a", "") || is_step(line, "dec", "a", "")) &&
         !(code[next].live_out & other))) {
        plan_removal(next);
        return 1;
    }
    return 0;
}

/* A joined constant hides its bytes from the stages above, so this runs last. */
int pass_combine_loads(void)
{
    int line;

    begin_stage();
    for (line = 0; line < nlines; ++line) {
        if (code[line].kind == VALUE_LINE_SKIP || is_planned(line))
            continue;
        if (is_step(line, "ld", "a", "0") &&
            !(code[line].live_out & ((unsigned)ALL_FLAGS << FLAG_SHIFT))) {
            plan_edit(line, "xor a");
            continue;
        }
        if (shorten_small_add(line) || shorten_flag_test(line))
            continue;
        if (!combine_long_load(line) && !combine_word_loads(line)) {
            combine_byte_constants(line);
            if (!planned_edits[line])
                combine_low_byte_load(line);
        }
    }
    return end_stage();
}

/* Drop the arguments of a call with "ld hl,2*N / add hl,sp / ld sp,hl" when N
 * is at least 5: 27 cycles and 5 bytes against 10 and 1 for each pop. Later
 * passes would have to follow SP, so this comes after all others. */
int pass_drop_arguments(void)
{
    int line, next;

    begin_stage();
    for (line = 0; line < nlines; line = next) {
        int at, count = 0, last = line;
        char text[32];

        for (next = line; next < nlines && is_step(next, "pop", "bc", "");
             next = next_code_line(next)) {
            last = next;
            ++count;
        }
        if (count == 0)
            next = line + 1;
        if (count < 5 ||
            (code[last].live_out & (PEEP_REG_BC | PEEP_REG_HL |
                                    (unsigned)PEEP_FLAG_C << FLAG_SHIFT)))
            continue;
        snprintf(text, sizeof(text), "ld hl,%d", 2 * count);
        plan_edit(line, text);
        at = next_code_line(line);
        plan_edit(at, "add hl,sp");
        at = next_code_line(at);
        plan_edit(at, "ld sp,hl");
        while ((at = next_code_line(at)) < next)
            plan_removal(at);
    }
    return end_stage();
}
