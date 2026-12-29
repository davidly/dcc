/**
 * @file peep_pass_control_flow.c
 * @brief Implements label and branch simplification passes.
 *
 * @par Role
 * Collapses adjacent labels, removes unreferenced labels when safe, folds
 * branch-over-jump shapes, threads and shortcuts jump targets, replaces
 * jumps to plain returns, and turns a call immediately followed by a bare
 * ret into a tail-call jump.
 *
 * @par Key entry points
 * pass_labels(), pass_branch_over_jump(), pass_jump_thread(),
 * pass_cond_skip_shortcut(), pass_jp_to_plain_ret(),
 * pass_cond_jp_to_cond_ret(), and pass_call_to_tail_jp().
 *
 * @par Boundary
 * peep_control_flow.c owns shared label indexes and textual branch queries;
 * this module owns only rewrites. dccpeep.c decides when they run.
 */
#include "dccpeep_internal.h"
#include <limits.h>

static void rewrite_jump_target(int i, const char *newtarget)
{
    char out[256];
    char *comma;

    comma = strchr(lines[i], ',');
    if (comma) {
        int prefix_len;
        prefix_len = (int)(comma - lines[i]) + 1;
        if (prefix_len > 200) prefix_len = 200;
        memcpy(out, lines[i], (size_t)prefix_len);
        out[prefix_len] = 0;
        strcat(out, " ");
        strcat(out, newtarget);
    } else {
        strcpy(out, "jp ");
        strcat(out, newtarget);
    }

    replace1(i, out);
}

/* The number of lines referring to lab, counting up to limit (0: no limit).
 * A line that refers to it twice counts once. */
static int label_references(const char *lab, int limit)
{
    int i;
    int count = 0;
    char tgt[128];
    int lablen;
    const char *found;
    char before;
    char after;

    /* Opaque user-asm barriers must survive adjacent-label cleanup. */
    if (strncmp(lab, "__dcc_user_asm_", 15) == 0)
        return INT_MAX;

    lablen = (int)strlen(lab);

    for (i = 0; i < nlines && (limit == 0 || count < limit); i++) {
        if (jump_target_any(lines[i], tgt) && strcmp(tgt, lab) == 0) {
            count++;
            continue;
        }

        /* Be conservative for data or non-jump references. */
        if (!starts_label(lines[i]) && !is_jump_line(lines[i])) {
            found = strstr(lines[i], lab);
            while (found != NULL) {
                /* Require word boundaries so "L1" does not match inside "L10". */
                before = (found > lines[i]) ? *(found - 1) : 0;
                after  = *(found + lablen);
                if (!isalnum((unsigned char)before) && before != '_' &&
                    !isalnum((unsigned char)after)  && after  != '_') {
                    count++;
                    break;
                }
                found = strstr(found + 1, lab);
            }
        }
    }

    return count;
}

int is_label_referenced(const char *lab)
{
    return label_references(lab, 1) != 0;
}

int label_reference_count(const char *lab)
{
    return label_references(lab, 0);
}

/*
 * Collapse adjacent-label chains:
 *
 *   L1:
 *   L2:
 *
 * redirects references to L1 to L2, then removes L1 if unreferenced.
 * This also handles:
 *
 *   jp L1
 *   L1:
 *   L2:
 *
 * after the redirect, the existing jump-to-next-label rule can remove
 * jp L2 / L2: on a later pass.
 */
int pass_labels(void)
{
    int i, j;
    int changed;
    char oldlab[128];
    char newlab[128];
    char tgt[128];

    changed = 0;

    for (i = 0; i + 1 < nlines; i++) {
        if (!label_name_at(i, oldlab))
            continue;

        j = i + 1;
        while (j < nlines && is_blank_or_comment(lines[j]))
            j++;

        if (!label_name_at(j, newlab))
            continue;

        /* Rewrite all jumps to old label to the following label. */
        {
            int k;
            for (k = 0; k < nlines; k++) {
                if (jump_target(lines[k], tgt) && strcmp(tgt, oldlab) == 0) {
                    rewrite_jump_target(k, newlab);
                    changed = 1;
                }
            }
        }

        if (!is_label_referenced(oldlab)) {
            delete_n(i, 1);
            changed = 1;
            if (i > 0) i--;
        }
    }

    return changed;
}

int pass_branch_over_jump(void)
{
    int i;
    int changed;
    char cond[16];
    char lbody[128];
    char lexit[128];
    const char *inv;
    char newline[160];

    changed = 0;

    for (i = 0; i + 2 < nlines; ++i) {
        if (peep_parse_any_cond_jump(lines[i], cond, lbody) &&
            peep_parse_jp_uncond_label(lines[i + 1], lexit) &&
            line_is_label_name(i + 2, lbody)) {
            inv = peep_inverse_cond(cond);
            if (!inv)
                continue;
            sprintf(newline, "jp %s, %s", inv, lexit);
            replace1_tagged(i, newline, "branch_over_jump");
            delete_n(i + 1, 1);
            changed = 1;
            if (i > 0)
                --i;
        }
    }

    return changed;
}

/*
 * pass_jump_thread:
 *
 * Replace a jump to a trampoline label (a label whose only content is an
 * unconditional jp) with a direct jump to the trampoline's target.
 *
 *   jp cc, Lx                       jp cc, Ly
 *   ...           becomes:          ...
 *   Lx:                             Lx: (now unreferenced; removed next pass)
 *     jp Ly                           jp Ly
 *
 * Applies to both conditional and unconditional source jumps.  Fires in the
 * pos*func winner-check functions where DCC emits intermediate boolean
 * accumulation labels that are pure trampolines, e.g.:
 *
 *   jp z, L10    ; L10 contains only "jp L18"
 * becomes:
 *   jp z, L18
 */
int pass_jump_thread(void)
{
    int label_count;
    LabelIndexEntry *labels = peep_index_labels(&label_count);
    int i, k, changed = 0;
    char cond[16], lx[128], ly[128];
    char newjump[256];
    char tmp[MAX_LINE];
    char target[160];

    for (i = 0; i < nlines; i++) {
        int is_cond;

        strip_peep_comment_copy(tmp, lines[i]);

        /* A call to a one-jump stub calls the stub's target directly. */
        if (strncmp(tmp, "call ", 5) == 0) {
            const char *rest = tmp + 5;
            const char *comma = strchr(rest, ',');

            cond[0] = 0;
            if (comma != NULL) {
                size_t n = (size_t)(comma - rest);
                if (n == 0 || n >= sizeof(cond))
                    continue;
                memcpy(cond, rest, n);
                cond[n] = 0;
                rest = comma + 1;
            }
            while (*rest == ' ' || *rest == '\t')
                rest++;
            if (*rest == 0 || strlen(rest) >= sizeof(lx))
                continue;
            strcpy(lx, rest);
            sprintf(target, "%s:", lx);
            k = peep_find_label_line(labels, label_count, target);
            if (k < 0 || k + 1 >= nlines)
                continue;
            strip_peep_comment_copy(tmp, lines[k + 1]);
            if (!peep_parse_jp_uncond_label(tmp, ly) || ly[0] == '(' ||
                strcmp(ly, lx) == 0)
                continue;
            if (cond[0])
                sprintf(newjump, "call %s,%s", cond, ly);
            else
                sprintf(newjump, "call %s", ly);
            replace1_tagged(i, newjump, "call_thread");
            changed = 1;
            continue;
        }

        is_cond = peep_parse_any_cond_jump(tmp, cond, lx);
        if (!is_cond && !peep_parse_jp_uncond_label(tmp, lx))
            continue;

        /* Find the definition of lx */
        sprintf(target, "%s:", lx);
        k = peep_find_label_line(labels, label_count, target);
        if (k < 0 || k >= nlines)
            continue;

        /* The label must be followed immediately by an unconditional jump */
        if (k + 1 >= nlines)
            continue;
        strip_peep_comment_copy(tmp, lines[k + 1]);
        if (!peep_parse_jp_uncond_label(tmp, ly))
            continue;

        /* Don't thread to self */
        if (strcmp(ly, lx) == 0)
            continue;

        if (is_cond)
            sprintf(newjump, "jp %s, %s", cond, ly);
        else
            sprintf(newjump, "jp %s", ly);

        replace1_tagged(i, newjump, "jump_thread");
        changed = 1;
    }

    free(labels);
    return changed;
}

/*
 * pass_cond_skip_shortcut:
 *
 * Pattern:
 *   jp cc, LSKIP    ; conditional jump over one instruction
 *   INSTR           ; one non-label, non-jump instruction
 *   LSKIP:          ; skip target
 *   jp LDEST        ; unconditional jump to real destination
 *
 * Replace the conditional jump so it points directly at LDEST.
 * LSKIP becomes unreferenced and will be removed by pass_labels.
 *
 * This avoids the two-jump cost (10T + 10T) when the condition fires,
 * replacing it with a single direct jump (10T).
 */
int pass_cond_skip_shortcut(void)
{
    int i;
    int changed = 0;

    for (i = 0; i + 3 < nlines; i++) {
        char lskip[128], ldest[128], new_jp[256];
        const char *cond = NULL;

        if      (parse_jp_nz_label(lines[i], lskip)) cond = "nz";
        else if (parse_jp_z_label (lines[i], lskip)) cond = "z";
        else if (parse_jp_c_label (lines[i], lskip)) cond = "c";
        else if (parse_jp_nc_label(lines[i], lskip)) cond = "nc";

        if (!cond)
            continue;
        if (starts_label(lines[i + 1]))
            continue;
        if (strncmp(lines[i + 1], "jp ", 3) == 0)
            continue;
        if (!line_is_label_name(i + 2, lskip))
            continue;
        if (!is_uncond_jp(lines[i + 3]))
            continue;
        if (!peep_parse_jp_uncond_label(lines[i + 3], ldest))
            continue;
        if (strcmp(lskip, ldest) == 0)
            continue;

        peep_make_cond_jump(new_jp, sizeof(new_jp), cond, ldest);
        replace1(i, new_jp);
        changed = 1;
        if (i > 0) i--;
    }

    return changed;
}

/*
 * Replace an unconditional jump to a label whose body is just RET with RET.
 *
 * DCC commonly emits byte-return helpers as:
 *     ld l,b
 *     jp Lret
 *   Lret:
 *     ret
 *
 * If the target really is a plain return label, the jump has no semantic
 * purpose.  This pass deliberately does not fire for framed epilogues such as
 * "ld sp,ix / pop ix / ret"; those labels are not immediately followed by ret.
 */
int pass_jp_to_plain_ret(void)
{
    int label_count;
    LabelIndexEntry *labels = peep_index_labels(&label_count);
    int i;
    int k;
    int changed;
    char lab[128];
    char def[160];

    changed = 0;

    for (i = 0; i < nlines; ++i) {
        char tmp[MAX_LINE];

        strip_peep_comment_copy(tmp, lines[i]);
        if (!peep_parse_jp_uncond_label(tmp, lab))
            continue;

        sprintf(def, "%s:", lab);
        k = peep_find_label_line(labels, label_count, def);
        if (k < 0 || k + 1 >= nlines)
            continue;

        strip_peep_comment_copy(tmp, lines[k + 1]);
        if (strcmp(tmp, "ret") != 0)
            continue;

        replace1_tagged(i, "ret", "jp_to_plain_ret");
        changed = 1;
    }

    free(labels);
    return changed;
}

/* Z80 condition mnemonics RET accepts, in the same set JP does (JR only
 * ever encodes the first four - it has no p/m/pe/po form). */
static const char *const cond_jp_or_jr_names[] = {
    "nz", "z", "nc", "c", "po", "pe", "p", "m"
};
#define COND_JP_OR_JR_COUNT 8
#define COND_JR_ONLY_COUNT 4

/* Parses "jp cc,LABEL" or "jr cc,LABEL" (either amount of space around the
 * comma, matching both dccpeep's own emitted "jp cc, LABEL" and DCCRTL.MAC's
 * hand-written "jr cc,LABEL"). On success, cond_out gets the condition
 * mnemonic and lab_out gets the label; returns 0 for an unconditional or
 * unrecognized-condition jump. Scoped to this file rather than added to
 * peep_parse.c's shared peep_parse_any_cond_jump, which several other
 * passes already depend on for jp-only, four-condition matching - widening
 * that shared helper's scope isn't needed here and would be a behavior
 * change for all of its existing callers. */
static int parse_cond_jp_or_jr(const char *s, char *cond_out, char *lab_out)
{
    int is_jr;
    const char *rest;
    int ci;
    int limit;

    if (strncmp(s, "jp ", 3) == 0) {
        is_jr = 0;
        rest = s + 3;
    } else if (strncmp(s, "jr ", 3) == 0) {
        is_jr = 1;
        rest = s + 3;
    } else {
        return 0;
    }

    limit = is_jr ? COND_JR_ONLY_COUNT : COND_JP_OR_JR_COUNT;
    for (ci = 0; ci < limit; ++ci) {
        size_t clen = strlen(cond_jp_or_jr_names[ci]);

        if (strncmp(rest, cond_jp_or_jr_names[ci], clen) == 0 &&
            rest[clen] == ',') {
            const char *p = rest + clen + 1;
            int i = 0;

            while (*p == ' ' || *p == '\t')
                p++;
            while (*p && *p != ' ' && *p != '\t' && i < 120)
                lab_out[i++] = *p++;
            lab_out[i] = 0;
            if (i == 0)
                return 0;
            strcpy(cond_out, cond_jp_or_jr_names[ci]);
            return 1;
        }
    }
    return 0;
}

/*
 * Replace a conditional jump to a label whose body is just RET with a
 * conditional return of the same condition:
 *
 *   jp cc, LABEL          ret cc
 *   ...             ->    ...
 *   LABEL:                LABEL:
 *     ret                   ret
 *
 * Same shape and safety argument as pass_jp_to_plain_ret, just for a
 * conditional jump instead of an unconditional one, and handling both jp
 * cc,LABEL and jr cc,LABEL. The condition is carried over unchanged, not
 * inverted: RET cc fires in exactly the cases the original jump would have
 * taken (and returns with whatever state the jump would have left behind,
 * since the label's entire body was already nothing but that same RET);
 * when the condition is false, execution falls through to the next line
 * exactly as it did past the original jump. This pass deliberately does
 * not fire for a framed epilogue such as "ld sp,ix / pop ix / ret"; that
 * label is not immediately followed by a bare ret.
 */
int pass_cond_jp_to_cond_ret(void)
{
    int label_count;
    LabelIndexEntry *labels = peep_index_labels(&label_count);
    int i;
    int k;
    int changed;
    char cond[8];
    char lab[128];
    char def[160];
    char newline[32];

    changed = 0;

    for (i = 0; i < nlines; ++i) {
        char tmp[MAX_LINE];

        strip_peep_comment_copy(tmp, lines[i]);
        if (!parse_cond_jp_or_jr(tmp, cond, lab))
            continue;

        sprintf(def, "%s:", lab);
        k = peep_find_label_line(labels, label_count, def);
        if (k < 0 || k + 1 >= nlines)
            continue;

        strip_peep_comment_copy(tmp, lines[k + 1]);
        if (strcmp(tmp, "ret") != 0)
            continue;

        sprintf(newline, "ret %s", cond);
        replace1_tagged(i, newline, "cond_jp_to_cond_ret");
        changed = 1;
    }

    free(labels);
    return changed;
}

/*
 * Tail-call: replace a "call FUNC" immediately followed by "ret" with a
 * plain "jp FUNC". The callee's own eventual ret pops exactly the return
 * address our own ret would have popped, so control lands back in our
 * caller as soon as the callee finishes - skipping the extra call/ret
 * round trip through this function entirely.
 *
 * Safety: dcc's codegen only ever emits code between a call and this
 * function's own return when the callee's return-value shape doesn't
 * already match what this function needs to return (sign/zero extension
 * widening a narrower callee, truncation narrowing a wider one, a
 * struct-copy epilogue, and so on). Every case where the shapes already
 * match - including same-width signed/unsigned mismatches, and void
 * callers discarding any callee's return value - compiles to nothing at
 * all between the call and the ret. So requiring these two lines be
 * strictly adjacent, with nothing between them, already proves the
 * rewrite is safe: dccpeep never has to know either function's C-level
 * return type to make this call.
 *
 * Deliberately narrow for now: only fires when "ret" is the literal next
 * line, not e.g. "ld sp,ix" / "pop ix" / "ret" (a framed function tearing
 * its own IX frame down before returning). Folding a frame epilogue in
 * ahead of the call is a real further optimization, but a bigger, riskier
 * rewrite than this pass attempts - see the design notes this pass grew
 * out of. That said, this narrower form still costs nothing in the
 * debugger: dcc-debug-host's backtrace walks the IX-frame save chain (see
 * MiServer::stack_frames), so a function with no IX frame - which is
 * exactly what "ret" appearing with nothing before it implies - was
 * already invisible to it before this pass ever ran.
 *
 * Conditional calls ("call z,FUNC" etc.) are out of scope for now: dcc's
 * own codegen never emits one in this position, and excluding them keeps
 * the label extraction below unambiguous (no comma to strip out first).
 */
int pass_call_to_tail_jp(void)
{
    int i;
    int changed;
    char tmp[MAX_LINE];
    char next[MAX_LINE];
    char label[128];
    char new_jp[160];

    changed = 0;

    for (i = 0; i + 1 < nlines; ++i) {
        strip_peep_comment_copy(tmp, lines[i]);
        if (strncmp(tmp, "call ", 5) != 0)
            continue;
        if (strchr(tmp + 5, ',') != NULL)
            continue;
        strncpy(label, tmp + 5, sizeof(label) - 1);
        label[sizeof(label) - 1] = 0;
        if (label[0] == 0)
            continue;

        strip_peep_comment_copy(next, lines[i + 1]);
        if (strcmp(next, "ret") != 0)
            continue;

        snprintf(new_jp, sizeof(new_jp), "jp %s", label);
        replace1_tagged(i, new_jp, "call_to_tail_jp");
        changed = 1;
    }

    return changed;
}

/*
 * pass_rotate_loops:
 *
 *   L:                          jp L
 *     test                    LT:
 *     jp cc,X                   body
 *     body           ==>      L:
 *     jp L                      test
 *   X:                          jp !cc,LT
 *                             X:
 *
 * The size is the same, and every iteration runs one jump instead of two. A
 * jump to L from inside the body, as "continue" makes, still reaches the
 * test. Everything that recognizes a loop by its shape must run first.
 *
 * All loops are found first; the program is then put in its new order in one
 * step. The moved tests cannot overlap, since none contains a label or a
 * second jump. Debug metadata never changes which loops move, so a -gline
 * build runs the same code; see MetadataState for how it follows them.
 */
typedef struct RotatedLoop {
    int test_end;               /* line of "jp cc,X"; 0 = not a loop top */
    int label;                  /* number of the new body label */
    int starts_true;            /* no need to test before the first pass */
    struct MetadataState *before;   /* debug records in force at the top */
} RotatedLoop;

static int is_plain_label(int line)
{
    char name[128];

    return !user_asm_original[line] && lines[line][0] == 'L' &&
           label_name_at(line, name);
}

/* Whether the line is reached from the one above it. `top_of` marks the back
 * edges being rotated: each becomes a conditional jump, which falls through. */
static int fall_through_reaches(int line, const int *top_of)
{
    while (--line >= 0) {
        const PeepLineInfo *info;

        if (top_of[line] >= 0)
            return 1;
        info = peep_line_info(line);
        if (info->kind == PEEP_LINE_BLANK || info->kind == PEEP_LINE_COMMENT)
            continue;
        return !is_uncond_jp(lines[line]) && !eq(line, "ret");
    }
    return 0;
}

/* The line of the exit jump of a loop with its top at `top`, or 0. */
static int find_loop_test_end(int top, int back_edge)
{
    char condition[16], target[128], name[128];
    int line, after;

    for (line = top + 1; line < back_edge; ++line) {
        const PeepLineInfo *info = peep_line_info(line);

        if (info->kind == PEEP_LINE_COMMENT || info->kind == PEEP_LINE_BLANK)
            continue;
        if (info->kind != PEEP_LINE_INSTRUCTION ||
            info->opcode == PEEP_OPCODE_RET || !strcmp(info->mnemonic, "djnz"))
            return 0;
        if (info->opcode == PEEP_OPCODE_JP || info->opcode == PEEP_OPCODE_JR)
            break;
    }
    if (line >= back_edge || line == top + 1 ||
        !peep_parse_any_cond_jump(lines[line], condition, target) ||
        peep_inverse_cond(condition) == NULL)
        return 0;
    for (after = back_edge + 1; after < nlines; ++after) {
        const PeepLineInfo *info = peep_line_info(after);

        if (info->kind == PEEP_LINE_COMMENT || info->kind == PEEP_LINE_BLANK)
            continue;
        if (!is_plain_label(after))
            return 0;
        if (label_name_at(after, name) && !strcmp(name, target))
            return line;
    }
    return 0;
}

/* A small interpreter over bytes known at the loop entry. -1 = not known. */
#define KNOWN_WINDOW 24
#define KNOWN_STACK 4

typedef struct KnownState {
    int registers[7];           /* a b c d e h l */
    int slots[256];             /* (ix-128) .. (ix+127) */
    int iy;
    int carry, zero;
    char symbol[64];            /* one word global ... */
    int symbol_high, symbol_low;    /* ... and what it holds */
    int stack[KNOWN_STACK][2];
    int depth;
} KnownState;

static void know_nothing(KnownState *state)
{
    memset(state, 0xff, sizeof(*state));
    state->symbol[0] = 0;
    state->depth = 0;
}

static int known_register_index(const PeepOperand *operand)
{
    int index;

    for (index = 0; index < 7; ++index)
        if (operand->kind == PEEP_OPERAND_REGISTER &&
            operand->registers == (1u << index))
            return index;
    return -1;
}

static int known_pair_index(const PeepOperand *operand)
{
    if (operand->kind != PEEP_OPERAND_REGISTER)
        return -1;
    return operand->registers == PEEP_REG_BC ? 1
         : operand->registers == PEEP_REG_DE ? 3
         : operand->registers == PEEP_REG_HL ? 5 : -1;
}

static int *known_slot(KnownState *state, const PeepOperand *operand)
{
    if (operand->kind != PEEP_OPERAND_FRAME || !operand->frame_offset_valid ||
        operand->frame_offset < -128 || operand->frame_offset > 127)
        return NULL;
    return &state->slots[operand->frame_offset + 128];
}

static int known_byte(KnownState *state, const PeepOperand *operand)
{
    int index = known_register_index(operand);
    int *slot = known_slot(state, operand);

    if (index >= 0) return state->registers[index];
    if (slot) return *slot;
    return operand->immediate_valid ? (int)(operand->immediate & 255) : -1;
}

static int known_word(const KnownState *state, int pair)
{
    int high = state->registers[pair], low = state->registers[pair + 1];

    return high < 0 || low < 0 ? -1 : high * 256 + low;
}

static void set_known_word(KnownState *state, int pair, int value)
{
    state->registers[pair] = value < 0 ? -1 : (value >> 8) & 255;
    state->registers[pair + 1] = value < 0 ? -1 : value & 255;
}

/* Follow one instruction. Anything not understood forgets what it writes. */
static void follow_instruction(KnownState *state, int line)
{
    const PeepLineInfo *info = peep_line_info(line);
    const char *op = info->mnemonic;
    int to = known_register_index(&info->left);
    int pair = known_pair_index(&info->left);
    int from_pair = known_pair_index(&info->right);
    int index;

    if (info->kind != PEEP_LINE_INSTRUCTION)
        return;
    if (eq(line, "ex de,hl")) {
        int d = state->registers[3], e = state->registers[4];

        state->registers[3] = state->registers[5];
        state->registers[4] = state->registers[6];
        state->registers[5] = d;
        state->registers[6] = e;
        return;
    }
    if (info->effects.unknown || info->opcode == PEEP_OPCODE_CALL) {
        know_nothing(state);
        return;
    }
    if (!strcmp(op, "push") && state->depth < KNOWN_STACK) {
        int high = -1, low = -1;

        if (pair >= 0) {
            high = state->registers[pair];
            low = state->registers[pair + 1];
        } else if (info->left.registers == PEEP_REG_IY && state->iy >= 0) {
            high = state->iy >> 8;
            low = state->iy & 255;
        }
        state->stack[state->depth][0] = high;
        state->stack[state->depth++][1] = low;
        return;
    }
    if (!strcmp(op, "pop") && state->depth > 0 && pair >= 0) {
        state->registers[pair] = state->stack[--state->depth][0];
        state->registers[pair + 1] = state->stack[state->depth][1];
        return;
    }
    if (info->effects.writes & PEEP_REG_SP)
        state->depth = 0;
    if (!strcmp(op, "ld")) {
        int *slot = known_slot(state, &info->left);

        if (to >= 0) {
            state->registers[to] = known_byte(state, &info->right);
        } else if (pair >= 0 && info->right.immediate_valid) {
            set_known_word(state, pair, (int)(info->right.immediate & 65535));
        } else if (info->left.registers == PEEP_REG_IY &&
                   info->left.kind == PEEP_OPERAND_REGISTER) {
            state->iy = info->right.immediate_valid
                ? (int)(info->right.immediate & 65535) : -1;
        } else if (slot) {
            *slot = known_byte(state, &info->right);
        } else {
            char clean[MAX_LINE];
            char *comma, *close;

            strip_peep_comment_copy(clean, lines[line]);
            comma = strchr(clean, ',');
            if (info->left.kind == PEEP_OPERAND_GLOBAL && from_pair >= 0 &&
                comma && comma - clean - 3 < (int)sizeof(state->symbol)) {
                *comma = 0;
                strcpy(state->symbol, clean + 3);
                state->symbol_high = state->registers[from_pair];
                state->symbol_low = state->registers[from_pair + 1];
            } else if (pair >= 0) {
                close = comma ? comma + 1 : clean;
                if (!strstr(lines[line], "@dcc.volatile") && state->symbol[0] &&
                    !strcmp(close, state->symbol)) {
                    state->registers[pair] = state->symbol_high;
                    state->registers[pair + 1] = state->symbol_low;
                } else {
                    set_known_word(state, pair, -1);
                }
            } else if (info->effects.memory_written) {
                state->symbol[0] = 0;
                if (info->effects.memory_written & ~(unsigned)PEEP_MEM_GLOBAL)
                    memset(state->slots, 0xff, sizeof(state->slots));
            }
        }
        return;
    }
    if (!info->effects.memory_written &&
        (!strcmp(op, "inc") || !strcmp(op, "dec"))) {
        int step = op[0] == 'i' ? 1 : -1;

        if (to >= 0) {
            int value = state->registers[to];

            state->registers[to] = value < 0 ? -1 : (value + step) & 255;
            state->zero = value < 0 ? -1 : state->registers[to] == 0;
        } else if (pair >= 0) {
            int value = known_word(state, pair);

            set_known_word(state, pair, value < 0 ? -1 : (value + step) & 65535);
        } else if (info->left.registers == PEEP_REG_IY && state->iy >= 0) {
            state->iy = (state->iy + step) & 65535;
        }
        return;
    }
    if (!strcmp(op, "sbc") && pair == 5 && from_pair >= 0) {
        int left = known_word(state, 5), right = known_word(state, from_pair);

        if (left < 0 || right < 0 || state->carry < 0) {
            set_known_word(state, 5, -1);
            state->carry = state->zero = -1;
        } else {
            int result = left - right - state->carry;

            state->carry = result < 0;
            state->zero = (result & 65535) == 0;
            set_known_word(state, 5, result & 65535);
        }
        return;
    }
    if (info->opcode == PEEP_OPCODE_ALU && pair < 0 &&
        !info->effects.memory_written) {
        const PeepOperand *operand = strchr(lines[line], ',') ? &info->right
                                                              : &info->left;
        int left = state->registers[0], right = known_byte(state, operand);
        int same = known_register_index(operand) == 0, result = -1, carry = -1;

        if (!strcmp(op, "or") || !strcmp(op, "and") || !strcmp(op, "xor")) {
            carry = 0;
            if (left >= 0 && right >= 0)
                result = op[0] == 'o' ? left | right
                       : op[0] == 'a' ? left & right : left ^ right;
            else if (same && op[0] == 'x')
                result = 0;
        } else if (left >= 0 && right >= 0 &&
                   (!strcmp(op, "cp") || !strcmp(op, "sub") ||
                    (!strcmp(op, "sbc") && state->carry >= 0))) {
            result = left - right - (op[1] == 'b' ? state->carry : 0);
            carry = result < 0;
            result &= 255;
        }
        state->carry = carry;
        state->zero = result < 0 ? -1 : result == 0;
        if (strcmp(op, "cp"))
            state->registers[0] = result;
        return;
    }
    for (index = 0; index < 7; ++index)
        if (info->effects.writes & (1u << index))
            state->registers[index] = -1;
    if (info->effects.writes & PEEP_REG_IY)
        state->iy = -1;
    if (info->effects.flags_written & PEEP_FLAG_C)
        state->carry = -1;
    if (info->effects.flags_written & PEEP_FLAG_Z)
        state->zero = -1;
    if (info->effects.memory_written) {
        state->symbol[0] = 0;
        memset(state->slots, 0xff, sizeof(state->slots));
    }
}

/* True when the values set just before a loop pass its first test, and the
 * body uses nothing the test computes: the entry can go straight to it. */
static int first_test_passes(int top, int test_end)
{
    KnownState state;
    char condition[16], target[128];
    unsigned written = 0;
    int line = top, steps, taken, depth = 0;

    for (steps = 0; steps < KNOWN_WINDOW && line > 0; ++steps, --line) {
        const PeepLineInfo *info = peep_line_info(line - 1);

        if (info->kind != PEEP_LINE_COMMENT && info->kind != PEEP_LINE_BLANK &&
            (info->kind != PEEP_LINE_INSTRUCTION ||
             (info->effects.control_flow && info->opcode != PEEP_OPCODE_CALL)))
            break;
    }
    know_nothing(&state);
    for (; line < test_end; ++line) {
        const PeepLineInfo *info = peep_line_info(line);

        if (line == top)
            depth = state.depth;
        follow_instruction(&state, line);
        if (state.depth < depth && line > top)
            return 0;
        if (line <= top || info->kind != PEEP_LINE_INSTRUCTION)
            continue;
        if (eq(line, "ex de,hl"))
            written |= PEEP_REG_DE | PEEP_REG_HL;
        else if (info->effects.unknown || info->effects.memory_written & ~(unsigned)PEEP_MEM_STACK ||
                 strstr(lines[line], "@dcc.volatile"))
            return 0;
        else
            written |= info->effects.writes;
    }
    if (!peep_parse_any_cond_jump(lines[test_end], condition, target))
        return 0;
    taken = !strcmp(condition, "z") ? state.zero
          : !strcmp(condition, "nz") ? (state.zero < 0 ? -1 : !state.zero)
          : !strcmp(condition, "c") ? state.carry
          : (state.carry < 0 ? -1 : !state.carry);
    if (taken != 0 || state.depth != depth)
        return 0;
    /* SP is back where it was: the test's pushes and pops balance. */
    return peep_flow_line(test_end + 1) != NULL &&
           !(peep_flow_line(test_end + 1)->live_in & written &
             ~(unsigned)PEEP_REG_SP) &&
           !peep_flow_line(test_end + 1)->flags_live_in;
}

/* A second way out, as a search has: such a loop often stops in its first
 * iteration, where the jump to its test costs more than it saves. */
static int loop_may_stop_early(int top, int test_end, int back_edge)
{
    int line, successor;

    for (line = test_end + 1; line < back_edge; ++line) {
        const PeepFlowLine *flow = peep_flow_line(line);

        if (peep_line_info(line)->opcode == PEEP_OPCODE_RET)
            return 1;
        for (successor = 0; successor < flow->successor_count; ++successor)
            if (flow->successors[successor] < top ||
                flow->successors[successor] > back_edge)
                return 1;
    }
    return 0;
}

/* A multi-byte counter's increment usually ends an iteration by jumping past
 * its carry steps to the test. The back edge below it then hardly ever runs,
 * and there is nothing to save. */
static int back_edge_is_a_carry_path(int top, int back_edge)
{
    char condition[16], target[128], name[128];
    int line;

    label_name_at(top, name);
    for (line = back_edge - 1; line > top; --line) {
        const PeepLineInfo *info = peep_line_info(line);

        if (peep_parse_any_cond_jump(lines[line], condition, target))
            return !strcmp(condition, "nz") && !strcmp(target, name);
        if (info->kind == PEEP_LINE_INSTRUCTION && strcmp(info->mnemonic, "inc"))
            return 0;
        if (info->kind == PEEP_LINE_LABEL)
            return 0;
    }
    return 0;
}

/* ";@dcc-line" and ";@dcc-loc" records hold from where they stand until the
 * next one with the same key: the source line, or where a variable lives.
 * When code moves, the records in force at its old place have to be repeated
 * wherever the new order joins two places that were apart. */
typedef struct MetadataState {
    char **records;             /* the latest per key */
    int count;
    int capacity;
} MetadataState;

/* Length of the part of a record that names what it describes, or 0. */
static size_t metadata_key_length(const char *record)
{
    static const char line_record[] = ";@dcc-line ";
    static const char location_record[] = ";@dcc-loc ";
    const char *at = record;
    int field, quoted = 0;

    if (!strncmp(record, line_record, sizeof(line_record) - 1))
        return sizeof(line_record) - 1;
    if (strncmp(record, location_record, sizeof(location_record) - 1))
        return 0;
    /* function, name, declared offset */
    at += sizeof(location_record) - 1;
    for (field = 0; *at && field < 3; ++at) {
        if (*at == '\\' && at[1])
            ++at;
        else if (*at == '"')
            quoted = !quoted;
        else if (*at == ' ' && !quoted)
            ++field;
    }
    return (size_t)(at - record);
}

static char *metadata_copy(const char *text, size_t length)
{
    char *copy = (char *)malloc(length + 1);

    if (!copy) {
        fprintf(stderr, "out of memory\n");
        exit(1);
    }
    memcpy(copy, text, length);
    copy[length] = 0;
    return copy;
}

static int metadata_find(const MetadataState *state, const char *record)
{
    size_t length = metadata_key_length(record);
    int index;

    for (index = 0; index < state->count; ++index)
        if (!strncmp(state->records[index], record, length))
            return index;
    return -1;
}

static void metadata_clear(MetadataState *state)
{
    while (state->count > 0)
        free(state->records[--state->count]);
}

static void metadata_set(MetadataState *state, const char *record)
{
    int index = metadata_find(state, record);

    if (index >= 0) {
        free(state->records[index]);
    } else {
        if (state->count == state->capacity) {
            state->capacity = state->capacity ? 2 * state->capacity : 16;
            state->records = (char **)realloc(
                state->records, (size_t)state->capacity * sizeof(*state->records));
            if (!state->records) {
                fprintf(stderr, "out of memory\n");
                exit(1);
            }
        }
        index = state->count++;
    }
    state->records[index] = metadata_copy(record, strlen(record));
}

static void metadata_append(char **to, const char *record)
{
    size_t used = *to ? strlen(*to) : 0;
    char *grown = (char *)realloc(*to, used + strlen(record) + 2);

    if (!grown) {
        fprintf(stderr, "out of memory\n");
        exit(1);
    }
    if (used)
        grown[used++] = '\n';
    strcpy(grown + used, record);
    *to = grown;
}

enum { METADATA_POSITIONS = 1, METADATA_SCOPES = 2 };

/* Take the records of old line `line`: into `state`, and, for the wanted
 * kinds, onto the end of *to when `to` is not NULL. */
static void metadata_take(MetadataState *state, int line, char **to, int kinds)
{
    const char *at = debug_metadata[line];

    while (at && *at) {
        const char *end = strchr(at, '\n');
        size_t length = end ? (size_t)(end - at) : strlen(at);
        char *record = metadata_copy(at, length);
        int positional = metadata_key_length(record) != 0;

        if (positional)
            metadata_set(state, record);
        else if (!strncmp(record, ";@dcc-func-begin ", 17))
            metadata_clear(state);
        if (to && (kinds & (positional ? METADATA_POSITIONS : METADATA_SCOPES)))
            metadata_append(to, record);
        free(record);
        at = end ? end + 1 : NULL;
    }
}

/* Repeat in *to the records of `wanted` that `current` has changed. */
static void metadata_restore(const MetadataState *wanted,
                             const MetadataState *current, char **to)
{
    int index, now;

    for (index = 0; index < wanted->count; ++index) {
        now = metadata_find(current, wanted->records[index]);
        if (now < 0 || strcmp(current->records[now], wanted->records[index]))
            metadata_append(to, wanted->records[index]);
    }
}

static MetadataState *metadata_snapshot(const MetadataState *state)
{
    MetadataState *copy = (MetadataState *)calloc(1, sizeof(*copy));
    int index;

    if (!copy) {
        fprintf(stderr, "out of memory\n");
        exit(1);
    }
    for (index = 0; index < state->count; ++index)
        metadata_set(copy, state->records[index]);
    return copy;
}

static void metadata_free(MetadataState *state)
{
    metadata_clear(state);
    free(state->records);
}

int pass_rotate_loops(void)
{
    LabelIndexEntry *labels;
    RotatedLoop *loops;
    int *top_of, *order;
    char **texts, **metadata;
    char *joined = NULL;
    const char *at, *end;
    MetadataState state, *after;
    int label_count = 0, next_label = 0, found = 0, count = 0, line, k;

    for (line = 0; line < nlines; ++line) {
        int number;

        if (lines[line][0] == 'L' && sscanf(lines[line], "LT%d:", &number) == 1 &&
            number >= next_label)
            next_label = number + 1;
    }
    labels = peep_index_labels(&label_count);
    loops = (RotatedLoop *)calloc((size_t)nlines + 1, sizeof(*loops));
    top_of = (int *)malloc(((size_t)nlines + 1) * sizeof(*top_of));
    if (!loops || !top_of) {
        fprintf(stderr, "out of memory\n");
        exit(1);
    }
    for (line = 0; line < nlines; ++line) {
        char target[128], definition[130];
        int top, test_end;

        top_of[line] = -1;
        if (!is_uncond_jp(lines[line]) || !jump_target_any(lines[line], target))
            continue;
        sprintf(definition, "%s:", target);
        top = peep_find_label_line(labels, label_count, definition);
        if (top < 0 || top >= line || !is_plain_label(top) ||
            loops[top].test_end != 0)
            continue;
        test_end = find_loop_test_end(top, line);
        if (test_end == 0 || back_edge_is_a_carry_path(top, line))
            continue;
        loops[top].test_end = test_end;
        loops[top].label = next_label++;
        loops[top].starts_true = first_test_passes(top, test_end);
        if (!loops[top].starts_true && fall_through_reaches(top, top_of) &&
            loop_may_stop_early(top, test_end, line)) {
            loops[top].test_end = 0;
            continue;
        }
        top_of[line] = top;
        ++found;
    }
    free(labels);
    if (found == 0) {
        free(loops);
        free(top_of);
        return 0;
    }
    /* Each loop turns its back edge into a label and gains an entry jump. */
    order = (int *)malloc(((size_t)nlines + 2 * (size_t)found + 1) * sizeof(*order));
    texts = (char **)calloc((size_t)nlines + 2 * (size_t)found + 1, sizeof(*texts));
    metadata = (char **)calloc((size_t)nlines + 2 * (size_t)found + 1,
                               sizeof(*metadata));
    if (!order || !texts || !metadata) {
        fprintf(stderr, "out of memory\n");
        exit(1);
    }
    memset(&state, 0, sizeof(state));
    for (line = 0; line < nlines; ++line) {
        char text[MAX_LINE], name[128], condition[16], target[128];
        RotatedLoop *loop = &loops[line];

        if (loop->test_end != 0) {
            loop->before = metadata_snapshot(&state);
            if (!loop->starts_true && fall_through_reaches(line, top_of)) {
                label_name_at(line, name);
                snprintf(text, sizeof(text), "jp %s ; peep: %s", name,
                         PEEP_ROTATED_LOOP_TAG);
                texts[count] = xstrdup2(text);
                order[count++] = -1;
            }
            /* The body starts with the state the test left. */
            for (k = line; k <= loop->test_end; ++k)
                metadata_take(&state, k, &metadata[count],
                              METADATA_POSITIONS | METADATA_SCOPES);
            snprintf(text, sizeof(text), "LT%d:", loop->label);
            texts[count] = xstrdup2(text);
            order[count++] = -1;
            line = loop->test_end;
            continue;
        }
        if (top_of[line] < 0) {
            metadata_take(&state, line, &metadata[count],
                          METADATA_POSITIONS | METADATA_SCOPES);
            order[count++] = line;
            continue;
        }
        /* The test, in the state it had at the top, then on as after the
         * back edge. The scope records stayed at the top. */
        loop = &loops[top_of[line]];
        metadata_take(&state, line, &metadata[count],
                      METADATA_POSITIONS | METADATA_SCOPES);
        after = metadata_snapshot(&state);
        metadata_restore(loop->before, &state, &metadata[count]);
        metadata_restore(loop->before, &state, &joined);
        for (at = joined; at && *at; at = end ? end + 1 : NULL) {
            char *record;

            end = strchr(at, '\n');
            record = metadata_copy(at, end ? (size_t)(end - at) : strlen(at));
            metadata_set(&state, record);
            free(record);
        }
        free(joined);
        joined = NULL;
        metadata_free(loop->before);
        free(loop->before);
        for (k = top_of[line]; k < loop->test_end; ++k) {
            metadata_take(&state, k, &metadata[count], METADATA_POSITIONS);
            order[count++] = k;
        }
        metadata_take(&state, k, &metadata[count], METADATA_POSITIONS);
        peep_parse_any_cond_jump(lines[k], condition, target);
        snprintf(text, sizeof(text), "jp %s,LT%d ; peep: %s",
                 peep_inverse_cond(condition), loop->label,
                 PEEP_ROTATED_LOOP_TAG);
        texts[count] = xstrdup2(text);
        order[count++] = k;
        metadata_restore(after, &state, &metadata[count]);
        metadata_free(&state);
        state = *after;
        free(after);
    }
    metadata_free(&state);
    for (line = 0; line < nlines; ++line)
        if (top_of[line] >= 0)
            free(lines[line]);  /* the old back edges are gone */
    peep_reorder_lines(order, texts, metadata, count);
    free(metadata);
    free(texts);
    free(order);
    free(top_of);
    free(loops);
    return 1;
}
