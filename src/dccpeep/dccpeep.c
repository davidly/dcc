/**
 * @file dccpeep.c
 * @brief Orchestrates dcc's Z80/M80 peephole optimizer.
 *
 * @par Role
 * Owns command-line handling, pass statistics, the fixed-point,
 * post-convergence, size-mode, and final-cleanup schedule, plus the core
 * transformations and register-claim queries not split into focused modules.
 *
 * @par Key entry points
 * main() reads an assembly file, runs the ordered pass pipeline, and writes
 * the settled line program.
 *
 * @par Boundary
 * peep_lines.c owns line storage and I/O; the peep_* analysis modules and
 * peep_pass_* families own their focused contracts. Pass ordering remains
 * solely in this file.
 */
#include "dccpeep_internal.h"
#include "dcc_version.h"

#define MAX_PASS_STATS 160
typedef struct PassStat {
    const char *name;
    unsigned long calls;
    unsigned long changes;
} PassStat;

static PassStat pass_stats[MAX_PASS_STATS];
static int pass_stats_count;

typedef struct PeepPass {
    const char *name;
    int (*run)(void);
    unsigned flags;
} PeepPass;

static int run_counted_pass(const char *name, int (*pass)(void))
{
    int i;
    int changed;

    for (i = 0; i < pass_stats_count; ++i)
        if (strcmp(pass_stats[i].name, name) == 0)
            break;
    if (i == pass_stats_count) {
        if (pass_stats_count >= MAX_PASS_STATS) {
            fprintf(stderr, "too many optimizer passes for statistics\n");
            exit(1);
        }
        pass_stats[i].name = name;
        pass_stats[i].calls = 0;
        pass_stats[i].changes = 0;
        ++pass_stats_count;
    }

    changed = pass();
    ++pass_stats[i].calls;
    if (changed)
        ++pass_stats[i].changes;
    return changed;
}

#define RUN_PASS(pass) run_counted_pass(#pass, pass)

static void report_stats(int iterations)
{
    int i;

    fprintf(stderr, "dccpeep stats: iterations=%d inserted=%lu deleted=%lu\n",
            iterations, peep_context.stats.lines_inserted,
            peep_context.stats.lines_deleted);
    for (i = 0; i < pass_stats_count; ++i)
        fprintf(stderr, "  %-44s calls=%lu changes=%lu\n",
                pass_stats[i].name, pass_stats[i].calls,
                pass_stats[i].changes);
}


/*
 * Collapse common address formation:
 *
 *     ld hl,_base
 *     push hl
 *     ld l,(ix+N)
 *     ld h,(ix+N+1)
 *     ex de,hl
 *     pop hl
 *     add hl,de
 *
 * into:
 *
 *     ld l,(ix+N)
 *     ld h,(ix+N+1)
 *     ld de,_base
 *     add hl,de
 *
 * This is a general DCC expression pattern for base + local/param index,
 * very common at hot string/memory call sites.  The expression result is HL;
 * DCC codegen should not depend on DE preserving the index after address
 * formation, so the shorter sequence is safe for normal expression code.
 */
static int pass_base_index_addr(void)
{
    int i;
    int changed;
    char base[128];
    char loff[32];
    char hoff[32];
    char out[256];

    changed = 0;

    for (i = 0; i + 6 < nlines; ++i) {
        if (!parse_ld_hl_imm(lines[i], base, sizeof(base)))
            continue;
        /* Only rewrite constants/labels that are also legal as ld de,<base>. */
        if (base[0] == '(')
            continue;
        if (!eq(i + 1, "push hl"))
            continue;
        if (!peep_parse_ld_l_ix(lines[i + 2], loff))
            continue;
        if (!peep_parse_ld_h_ix(lines[i + 3], hoff))
            continue;
        if (!eq(i + 4, "ex de,hl"))
            continue;
        if (!eq(i + 5, "pop hl"))
            continue;
        if (!eq(i + 6, "add hl,de"))
            continue;

        replace1_tagged(i, lines[i + 2], "base_index_addr");
        replace1(i + 1, lines[i + 3]);
        sprintf(out, "ld de,%s", base);
        replace1(i + 2, out);
        replace1(i + 3, "add hl,de");
        delete_n(i + 4, 3);
        changed = 1;
        if (i > 0)
            --i;
    }

    return changed;
}

/*
 * pass_fold_hl_base_const_offset:
 *
 * Struct field / array element address computation for a link-time-constant
 * base (a plain global/static symbol's own address - `ld hl,LABEL`, never
 * `ld hl,(LABEL)`, which loads a stored *value* through a runtime pointer,
 * not an address) often lands right next to adding a constant field offset:
 *
 *     ld hl,LABEL
 *     ld de,N
 *     add hl,de
 *
 * LABEL+N is itself a valid M80 assembler constant expression, so this
 * collapses to a single `ld hl,LABEL+N` and drops the other two
 * instructions. Conservative in the same spirit as
 * pass_double_de_before_add just above: this triple only ever appears as
 * address arithmetic feeding a later dereference or store, so the flags
 * `add hl,de` sets are dead here, and DE's incoming value was already
 * about to be clobbered by the `ld de,N` this pass removes, so leaving it
 * unclobbered can only be safe. Never matches `ld hl,(LABEL)`: an indirect
 * load through a runtime pointer variable's stored value isn't a
 * compile-time constant, so there's nothing to fold into it. Found via
 * corpus mining a static-struct-heavy interpreter (tests/cobint.c, whose
 * global state lives in one struct with ~20 fields - 567 instances of this
 * exact triple in that file alone; a broader sample of the tests directory's
 * .c files found it elsewhere too, just far less densely).
 */

/* Both range_is_user_asm callers below query it once per line position in
 * an O(nlines) outer loop; range_is_user_asm itself used to rescan from
 * line 0 every single call, making each caller O(nlines^2) - measured as
 * dccpeep's single largest hotspot (>50% of self time on tests/bint.c
 * under gprof). Precomputing the same depth-bracketing scan ONCE per pass
 * invocation into a mask, then doing an O(1)-ish bounded lookup per query,
 * preserves the exact semantics (both marker lines themselves count as
 * "inside", matching the original's depth++/return/depth-- ordering) at
 * O(nlines) total per pass instead of O(nlines^2). */
static char user_asm_mask[MAX_LINES];

static void build_user_asm_mask(void)
{
    int depth = 0, i;
    for (i = 0; i < nlines; ++i) {
        if (strcmp(lines[i], "; dcc user asm begin") == 0)
            depth++;
        user_asm_mask[i] = (char)(depth > 0);
        if (strcmp(lines[i], "; dcc user asm end") == 0 && depth > 0)
            depth--;
    }
}

static int mask_range_is_user_asm(int start, int end)
{
    int i;
    for (i = (start < 0 ? 0 : start); i <= end && i < nlines; ++i) {
        if (user_asm_mask[i])
            return 1;
    }
    return 0;
}

static int symbol_is_external(const char *symbol)
{
    int i;
    char name[128];
    char extra;

    /* Only a genuine EXTRN reference (a symbol defined in another module)
     * hits the Link-80 addend bug. A PUBLIC symbol is defined in this
     * module, so M80 folds BASE+offset within its own segment - the same
     * guarantee a private local label has. */
    for (i = 0; i < nlines; ++i) {
        if (sscanf(lines[i], "extrn %127s %c", name, &extra) == 1 &&
            strcmp(name, symbol) == 0)
            return 1;
    }

    return 0;
}

static int pass_fold_hl_base_const_offset(void)
{
    int i;
    int changed;
    char base[128];
    char off_text[64];
    int off;
    char out[256];

    changed = 0;
    build_user_asm_mask();
    for (i = 0; i + 2 < nlines; ++i) {
        if (!input_is_dcc_generated || mask_range_is_user_asm(i, i + 2))
            continue;
        if (!parse_ld_hl_imm(lines[i], base, sizeof(base)))
            continue;
        if (base[0] == '(')
            continue;
        if (!parse_ld_de_imm(lines[i + 1], off_text, sizeof(off_text)))
            continue;
        if (!parse_nonneg_int(off_text, &off) || off == 0)
            continue;
        if (!eq(i + 2, "add hl,de"))
            continue;
        if (symbol_is_external(base))
            continue;

        sprintf(out, "ld hl,%s+%d", base, off);
        replace1_tagged(i, out, "fold_hl_base_const_offset");
        delete_n(i + 1, 2);
        build_user_asm_mask(); /* lines shifted; mask indices after i are now stale */
        changed = 1;
        if (i > 0)
            --i;
    }

    return changed;
}

/*
 * pass_fold_hl_label_word_deref:
 *
 * Reading a 16-bit value stored at a link-time-constant address often
 * follows right after computing that address into HL (e.g. right after
 * pass_fold_hl_base_const_offset above folds a struct field's address, or
 * directly from dcc's own codegen for any global/static pointer- or
 * int-sized field/variable):
 *
 *     ld hl,LABEL
 *     ld e,(hl)
 *     inc hl
 *     ld d,(hl)
 *     ex de,hl
 *
 * This computes HL = the 16-bit value stored at LABEL - exactly what the
 * native Z80 `ld hl,(nn)` instruction does directly. Collapses five
 * instructions into one. Never matches `ld hl,(LABEL)`: that's already an
 * indirect load (a runtime pointer's stored value), not a link-time
 * address, so there's nothing to fold. Flag-neutral in both directions
 * (none of ld/16-bit inc/ex touch flags), so nothing downstream can
 * observe a difference there; DE ends up holding whatever it held before
 * the sequence instead of the LABEL+1 the original left there as a pure
 * side effect of dereferencing byte-at-a-time, which no correct compiler
 * output would intentionally depend on.
 *
 * Found the same way as pass_fold_hl_base_const_offset: profiling
 * tests/cint.c's run() dispatch loop after converting its own G-> heap
 * pointer to a static struct (test/pint.c-style "in = &code[pc++]" plus
 * the switch dispatch's opcode fetch, hot on every VM instruction) showed
 * this residual pattern immediately following that fold. Not confined to
 * interpreters - a corpus sample found it elsewhere too, e.g. 118
 * instances in tests/na.c (a text editor with heavy struct/global-array
 * state), just less densely.
 */
static int pass_fold_hl_label_word_deref(void)
{
    int i;
    int changed;
    char label[128];
    char out[160];

    changed = 0;
    build_user_asm_mask();
    for (i = 0; i + 3 < nlines; ++i) {
        if (!input_is_dcc_generated || mask_range_is_user_asm(i, i + 4))
            continue;
        if (!parse_ld_hl_imm(lines[i], label, sizeof(label)))
            continue;
        if (label[0] == '(')
            continue;
        if (!eq(i + 1, "ld e,(hl)"))
            continue;
        if (!eq(i + 2, "inc hl"))
            continue;
        if (!eq(i + 3, "ld d,(hl)"))
            continue;
        if (!eq(i + 4, "ex de,hl"))
            continue;

        sprintf(out, "ld hl,(%s)", label);
        replace1_tagged(i, out, "fold_hl_label_word_deref");
        delete_n(i + 1, 4);
        build_user_asm_mask(); /* lines shifted; mask indices after i are now stale */
        changed = 1;
        if (i > 0)
            --i;
    }

    return changed;
}


/* Match exactly:
 *     ld (ix+N),a
 *     ld a,(ix+N)
 * allowing optimizer tags/comments after either instruction.  This is safe
 * only for adjacent instructions because the store does not alter A and no
 * intervening instruction can clobber it.
 */


static int pass_remove_ix_store_reload_a(void)
{
    int i;
    int changed;
    char off1[32];
    char off2[32];

    changed = 0;

    for (i = 0; i + 1 < nlines; ++i) {
        if (peep_parse_ld_ix_a(lines[i], off1) &&
            peep_parse_ld_a_ix(lines[i + 1], off2) &&
            strcmp(off1, off2) == 0) {
            delete_n(i + 1, 1);
            changed = 1;
            if (i > 0)
                i--;
        }
    }

    return changed;
}







/* Recognize HL = IX + constant sequences emitted for frame addresses. */
static int scan_ix_frame_addr(int i, long *lowest_offset)
{
    char cur[MAX_LINE], next[MAX_LINE];
    char *endp;
    long offset;
    long delta;
    long lowest;
    int j;
    int saw_offset;
    int indexed = 0;

    if (i + 1 >= nlines)
        return 0;
    strip_peep_comment_copy(cur, lines[i]);
    strip_peep_comment_copy(next, lines[i + 1]);
    if (strcmp(cur, "push ix") != 0)
        return 0;
    offset = 0;
    lowest = 0;
    saw_offset = 0;
    j = i + 2;
    if (strcmp(next, "pop de") == 0) {
        /* The array-address passes reorder to "index + IX" with the frame
         * offset added after. */
        if (j >= nlines)
            return 0;
        strip_peep_comment_copy(cur, lines[j]);
        if (strcmp(cur, "add hl,de") != 0)
            return 0;
        ++j;
        indexed = 1;
    } else if (strcmp(next, "pop hl") != 0)
        return 0;
    while (j < nlines) {
        strip_peep_comment_copy(cur, lines[j]);
        if (j + 1 < nlines && strncmp(cur, "ld de,", 6) == 0) {
            strip_peep_comment_copy(next, lines[j + 1]);
            delta = strtol(cur + 6, &endp, 0);
            if (*endp == 0 && strcmp(next, "add hl,de") == 0) {
                offset += delta;
                if (!saw_offset || offset < lowest)
                    lowest = offset;
                saw_offset = 1;
                j += 2;
                continue;
            }
        }
        if (strcmp(cur, "inc hl") == 0 || strcmp(cur, "dec hl") == 0) {
            if (!saw_offset)
                lowest = 0;
            offset += strcmp(cur, "inc hl") == 0 ? 1 : -1;
            if (offset < lowest)
                lowest = offset;
            saw_offset = 1;
            j++;
            continue;
        }
        break;
    }
    if (!saw_offset && !indexed)
        return 0;
    *lowest_offset = lowest;
    return 1;
}

static int may_access_escaped_frame(const char *s)
{
    if (strncmp(s, "call ", 5) == 0 || strncmp(s, "rst ", 4) == 0 ||
        strcmp(s, "ldir") == 0 || strcmp(s, "lddr") == 0 ||
        strcmp(s, "ldi") == 0 || strcmp(s, "ldd") == 0 ||
        strcmp(s, "cpir") == 0 || strcmp(s, "cpi") == 0)
        return 1;
    return strchr(s, '(') != NULL && strstr(s, "(ix") == NULL;
}

/* Labels other than the local L... ones start a function. */
static int is_function_label(const char *s)
{
    size_t length = strlen(s);

    return length > 1 && s[length - 1] == ':' && s[0] != ' ' && s[0] != '\t' && s[0] != 'L';
}

/* What the dead-store pass must know about a function's frame slots, indexed
 * by offset + 128. */
struct FrameStoreFacts {
    int has_setjmp;
    int first_escape;                   /* no slot is escaped before this line */
    unsigned char escaped[256];         /* a pointer may reach it */
    unsigned char is_volatile[256];     /* every store counts */
};

/* Add `change` to each slot of a dcc note's "off:size ..." ranges; 0 on bad text.
 * A full count stays full. */
static int mark_frame_ranges(unsigned char slots[256], const char *ranges_text, int change)
{
    long ranges[64][2], offset;
    int count = peep_parse_frame_ranges(ranges_text, ranges, 64);
    int k;

    for (k = 0; k < count; ++k)
        for (offset = ranges[k][0]; offset < ranges[k][0] + ranges[k][1]; ++offset)
            if (offset >= -128 && offset <= 127 && (change < 0 || slots[offset + 128] < 255))
                slots[offset + 128] = (unsigned char)(slots[offset + 128] + change);
    return count >= 0;
}

/* Describe the function that starts at `start`. A pointer reaches the whole
 * of an object, below its own address too, so the objects dcc lists escape
 * with any frame address. Other addresses belong to temporaries, variable
 * arguments and hand-scheduled bodies, which use what lies above them. So does
 * an address in a private range, also where the range of the parameter before
 * it overlaps: the object may end beyond the slots. Without a list no slot is
 * private. The code before the first label runs once, so nothing has escaped
 * there until an address is formed. */
static void find_frame_store_facts(int start, struct FrameStoreFacts *facts)
{
    static const char volatile_local[] = ";@dcc.volatile-local";
    static const char private_objects[] = ";@dcc.frame-private";
    unsigned char in_private[256] = {0};
    char text[MAX_LINE];
    long offset, lowest = 128;
    int listed = 0, own_layout = 0, has_address = 0, i;

    memset(facts, 0, sizeof(*facts));
    facts->first_escape = -1;
    for (i = start; i < nlines; ++i) {
        const char *line = lines[i];

        strip_peep_comment_copy(text, line);
        if (i > start && is_function_label(text))
            break;
        if (*line == ';') {
            if (!strncmp(line, PEEP_FRAME_OBJECTS, strlen(PEEP_FRAME_OBJECTS)))
                listed = mark_frame_ranges(facts->escaped, line + strlen(PEEP_FRAME_OBJECTS), 1);
            /* The range of a parameter covers the first word of the next one,
             * which stays escaped when only the former is private. */
            else if (!strncmp(line, private_objects, sizeof(private_objects) - 1)) {
                mark_frame_ranges(facts->escaped, line + sizeof(private_objects) - 1, -1);
                mark_frame_ranges(in_private, line + sizeof(private_objects) - 1, 1);
            } else if (!strncmp(line, volatile_local, sizeof(volatile_local) - 1)) {
                if (!mark_frame_ranges(facts->is_volatile, line + sizeof(volatile_local) - 1, 1))
                    memset(facts->is_volatile, 1, 256);
            }
            else if (strstr(line, "@dcc.volatile-parameter"))
                memset(facts->is_volatile + 128, 1, 128);
            else if (strstr(line, "@dcc.mir exact-kernel"))
                own_layout = 1;
        } else if (strstr(text, "call _setjmp"))
            facts->has_setjmp = 1;
        else if (text[0] == 'L' && text[strlen(text) - 1] == ':') {
            if (facts->first_escape < 0)
                facts->first_escape = i;
        } else if (scan_ix_frame_addr(i, &offset)) {
            has_address = 1;
            if (facts->first_escape < 0)
                facts->first_escape = i;
            if (offset < lowest &&
                (own_layout || offset < -128 || offset > 127 ||
                 in_private[offset + 128] || !facts->escaped[offset + 128]))
                lowest = offset;
        }
    }
    if (!has_address || own_layout)
        memset(facts->escaped, 0, 256);
    else if (!listed)
        lowest = -128;
    if (lowest < -128)
        lowest = -128;
    if (lowest < 128)
        memset(&facts->escaped[lowest + 128], 1, (size_t)(128 - lowest));
}

/*
 * Dead IX-frame store elimination.
 *
 * Performs a forward-scan within each function/segment body.  A store to
 * (ix+N) is dead when it is overwritten by a later store to the same offset
 * before any read of that offset, or when the function returns (ret) without
 * ever reading the offset again.
 *
 * Conservative behaviour:
 *   - Internal labels (L...:) and forward/backward jumps flush all pending
 *     stores (we can no longer prove they are overwritten before read).
 *   - Segment boundaries (_Z...: labels etc.) also flush — the new segment's
 *     IX frame is different from the old one.
 *   - Every store to a volatile slot is kept.
 *
 * Fires on crc_update_byte: ix-8..ix-5 (temp "t") are written but never read
 * (16 dead stores); earlier writes to ix-4..ix-1 (idx) and ix+4..ix+7 (crc)
 * are killed by subsequent writes without intervening reads (20 more).
 */
static int pass_elim_dead_ix_stores(void)
{
    static char is_dead[MAX_LINES];
    struct FrameStoreFacts facts;
    int last_store[256];  /* last_store[offset+128] = line index; -1 = none */
    int i, idx, changed;
    char tmp[MAX_LINE];
    const char *p;
    char *endp;
    long v;
    int n;

    memset(is_dead, 0, sizeof(is_dead));
    memset(last_store, -1, sizeof(last_store));
    changed = 0;
    find_frame_store_facts(0, &facts);

    for (i = 0; i < nlines; i++) {
        strip_peep_comment_copy(tmp, lines[i]);
        n = (int)strlen(tmp);

        /* In a function that calls setjmp, any later call may longjmp back to
         * code that reads the frame, so a store before a call is never dead. */
        if (facts.has_setjmp && strncmp(tmp, "call ", 5) == 0) {
            memset(last_store, -1, sizeof(last_store));
            continue;
        }

        /* Compiler and optimizer local labels all start with L, including
         * LS/LI/LR and the longer optimizer-generated prefixes. */
        if (n > 1 && tmp[n-1] == ':' && tmp[0] != ' ' && tmp[0] != '\t') {
            /* A branch from elsewhere may rely on a pending store, and a new
             * segment has another IX. */
            memset(last_store, -1, sizeof(last_store));
            if (tmp[0] != 'L')
                find_frame_store_facts(i, &facts);
            continue;
        }

        /* ret: end of function — any pending store was never read → dead */
        if (strcmp(tmp, "ret") == 0) {
            for (idx = 0; idx < 256; idx++)
                if (last_store[idx] >= 0)
                    is_dead[last_store[idx]] = 1;
            memset(last_store, -1, sizeof(last_store));
            continue;
        }

        /* Jump instructions: flush — can't prove overwrite on all paths */
        if (strncmp(tmp, "jp ", 3) == 0 || strncmp(tmp, "jr ", 3) == 0 ||
            strncmp(tmp, "djnz ", 5) == 0) {
            memset(last_store, -1, sizeof(last_store));
            continue;
        }

        /* A direct store to escaped frame storage remains removable until an
         * indirect access or call could observe it. */
        if (may_access_escaped_frame(tmp)) {
            /* MIR uses IY as a second frame base for large frames. Such reads
             * alias IX slots without constructing an address in HL. */
            int all = strstr(tmp, "(iy") != NULL;

            for (idx = 0; idx < 256; ++idx)
                if (all || (i >= facts.first_escape && facts.escaped[idx]))
                    last_store[idx] = -1;
        }

        /* Check whether this instruction touches an IX-indexed address */
        if (strstr(tmp, "(ix") == NULL)
            continue;

        if (strncmp(tmp, "ld (ix", 6) == 0) {
            /* Store: ld (ix+N),something  — track as pending store */
            p = tmp + 6;
            v = strtol(p, &endp, 0);
            if (*endp == ')' && *(endp+1) == ',' && v >= -128 && v <= 127) {
                idx = (int)v + 128;
                if (last_store[idx] >= 0)
                    is_dead[last_store[idx]] = 1;  /* overwritten → dead */
                last_store[idx] = facts.is_volatile[idx] ? -1 : i;
            }
        } else {
            /* Any other use of (ix+N): mark the pending store as live */
            p = strstr(tmp, "(ix");
            if (p) {
                p += 3;
                if (*p == '+' || *p == '-' ||
                    (*p >= '0' && *p <= '9')) {
                    v = strtol(p, &endp, 0);
                    if (*endp == ')' && v >= -128 && v <= 127) {
                        idx = (int)v + 128;
                        last_store[idx] = -1;  /* store is live */
                    }
                }
            }
        }
    }

    /* Delete dead stores in reverse line order to preserve lower indices */
    for (i = nlines - 1; i >= 0; i--) {
        if (is_dead[i]) {
            delete_n(i, 1);
            changed = 1;
        }
    }

    return changed;
}

/*
 * Eliminate: store 32-bit DEHL to (ix+N)..(ix+N+3) immediately followed by
 * reload of the same four bytes back into l/h/e/d.  Since stores to memory do
 * not change the source registers, DEHL still holds the correct value after
 * the stores and the reload is redundant.
 *
 *   ld (ix+N),l      |  ld (ix+N),l
 *   ld (ix+N+1),h    |  ld (ix+N+1),h
 *   ld (ix+N+2),e    |  ld (ix+N+2),e
 *   ld (ix+N+3),d    |  ld (ix+N+3),d
 *   ld l,(ix+N)      |  (deleted)
 *   ld h,(ix+N+1)    |  (deleted)
 *   ld e,(ix+N+2)    |  (deleted)
 *   ld d,(ix+N+3)    |  (deleted)
 *
 * This fires heavily in 32-bit (long) expression code where the compiler
 * spills an intermediate to a local and then immediately reloads it.
 */
static int peep_is_harmless_between_store_reload(const char *s)
{
    char tmp[MAX_LINE];

    strip_peep_comment_copy(tmp, s);

    if (tmp[0] == 0 || tmp[0] == ';')
        return 1;

    /*
     * These stack-cleanup / assembler-directive lines do not alter DEHL and
     * do not read or write the stored local slots.  Keep this whitelist tiny:
     * the optimization is only intended to bridge the common "store; pop bc;
     * reload" shape after helper-call cleanup.
     */
    if (strcmp(tmp, "pop bc") == 0)
        return 1;
    if (strcmp(tmp, "push bc") == 0)
        return 1;
    if (strcmp(tmp, "inc sp") == 0)
        return 1;
    if (strncmp(tmp, "extrn ", 6) == 0)
        return 1;

    return 0;
}

static int peep_match_long_reload_at(int i,
                                     const char *off0,
                                     const char *off1,
                                     const char *off2,
                                     const char *off3)
{
    char expect[MAX_LINE];

    if (i + 3 >= nlines)
        return 0;

    sprintf(expect, "ld l,(ix%s)", off0);
    if (!eq(i, expect)) return 0;
    sprintf(expect, "ld h,(ix%s)", off1);
    if (!eq(i + 1, expect)) return 0;
    sprintf(expect, "ld e,(ix%s)", off2);
    if (!eq(i + 2, expect)) return 0;
    sprintf(expect, "ld d,(ix%s)", off3);
    if (!eq(i + 3, expect)) return 0;

    return 1;
}

/*
 * Eliminate: store 32-bit DEHL to (ix+N)..(ix+N+3) followed shortly by
 * reload of the same four bytes back into l/h/e/d.  Since stores to memory do
 * not change the source registers, DEHL still holds the correct value after
 * the stores and the reload is redundant.
 *
 * Original adjacent form:
 *
 *   ld (ix+N),l
 *   ld (ix+N+1),h
 *   ld (ix+N+2),e
 *   ld (ix+N+3),d
 *   ld l,(ix+N)       ; deleted
 *   ld h,(ix+N+1)     ; deleted
 *   ld e,(ix+N+2)     ; deleted
 *   ld d,(ix+N+3)     ; deleted
 *
 * Extended safe form allows only a tiny whitelist between the store and reload,
 * e.g. caller cleanup:
 *
 *   pop bc
 *
 * Anything else could clobber DEHL, change control flow, or touch the local
 * slots, so the pass refuses to fire.
 */

/*
 * pass_skip_ix_reload_across_label:
 *
 * A 32-bit DEHL store to (ix+N)..(ix+N+3) that falls straight into a label
 * which is immediately followed by the matching reload of those same four
 * bytes:
 *
 *   ld (ix+N),l
 *   ld (ix+N+1),h
 *   ld (ix+N+2),e
 *   ld (ix+N+3),d
 *   L1:
 *       ld l,(ix+N)
 *       ld h,(ix+N+1)
 *       ld e,(ix+N+2)
 *       ld d,(ix+N+3)
 *
 * pass_elim_long_store_reload refuses to touch this shape because L1 may be
 * a branch target: some other predecessor jumps straight to L1 without
 * having just stored DEHL, so the reload is genuinely needed on that path.
 * But DEHL still holds the stored value on the fall-through path (stores
 * don't change the source registers), so that path can jump straight past
 * the reload instead of redoing it:
 *
 *   ld (ix+N),l
 *   ld (ix+N+1),h
 *   ld (ix+N+2),e
 *   ld (ix+N+3),d
 *   jr Lskip            ; new
 *   L1:
 *       ld l,(ix+N)
 *       ld h,(ix+N+1)
 *       ld e,(ix+N+2)
 *       ld d,(ix+N+3)
 *   Lskip:               ; new
 *
 * The jump-in path is untouched. Saves four ix-relative loads on the
 * fall-through path at the cost of one always-taken jr.
 */
static int pass_skip_ix_reload_across_label(void)
{
    int i, ival, k, changed;
    char tmp[MAX_LINE], expect[MAX_LINE];
    char off0[32], off1[32], off2[32], off3[32];
    char lab[128];
    const char *p;

    changed = 0;

    for (i = 0; i + 8 < nlines; i++) {
        strip_peep_comment_copy(tmp, lines[i]);
        if (strncmp(tmp, "ld (ix", 6) != 0)
            continue;
        p = tmp + 6;
        k = 0;
        while (*p && *p != ')' && k < 30)
            off0[k++] = *p++;
        off0[k] = 0;
        if (*p != ')' || p[1] != ',' || p[2] != 'l' || p[3] != 0 || k == 0)
            continue;

        ival = (int)strtol(off0, NULL, 0);
        peep_format_ix_off(off1, ival + 1);
        peep_format_ix_off(off2, ival + 2);
        peep_format_ix_off(off3, ival + 3);

        sprintf(expect, "ld (ix%s),h", off1);
        if (!eq(i + 1, expect)) continue;
        sprintf(expect, "ld (ix%s),e", off2);
        if (!eq(i + 2, expect)) continue;
        sprintf(expect, "ld (ix%s),d", off3);
        if (!eq(i + 3, expect)) continue;

        /* Must fall straight into a label ... */
        if (!label_name_at(i + 4, lab))
            continue;

        /* ... immediately followed by the matching reload. */
        if (!peep_match_long_reload_at(i + 5, off0, off1, off2, off3))
            continue;

        {
            char skip_label[160], jr_line[192], skip_def[168];
            int suffix = i;

            /* "Lskrl_", not "Lpeep_skiprl_": M80 truncates non-public
             * labels to 16 significant characters (confirmed empirically -
             * not documented anywhere in the M80/L80 manual we have), and
             * "Lpeep_skiprl_" alone is already 13 of those, leaving just 3
             * digits of headroom before two different line-index suffixes
             * (e.g. i=160 and i=1609) silently collide into the same
             * symbol. Real-world impact isn't just an assembler error: M80
             * still emits a .REL despite the "multiply defined" fatals, so
             * the "jr" can end up wired to whichever definition won the
             * collision - confirmed as a silent miscompile on tests/pihex.c
             * (hangs after 2 lines of output instead of completing) when
             * assembled with the real M80.COM/M80.EXE, though not with the
             * project's m80c, which doesn't enforce this limit and let it
             * through unnoticed. Same fix applied to every other
             * Lpeep_..._%d generator below - see the shared rationale here. */
            /* Earlier iterations can leave a label with this line index
             * after other passes shrink the program. Keep those targets
             * distinct, including labels read from already optimized input. */
            do {
                sprintf(skip_label, "Lskrl_%d", suffix++);
            } while (find_label_line_in_range(skip_label, 0, nlines) >= 0);
            sprintf(jr_line, "jr %s", skip_label);
            sprintf(skip_def, "%s:", skip_label);

            insert_line_tagged(i + 4, jr_line, "skip_ix_reload_across_label");
            insert_line(i + 10, skip_def);
        }

        changed = 1;
    }

    return changed;
}

/*
 * In tiny posNfunc helpers, cache the selected board byte in B instead of
 * a one-byte stack local at ix-1.  These helpers make no calls, so B is safe.
 */



/* Is `line` unsafe to assume BC is free across it - i.e. could it clobber
 * B, C, or BC? Three independent hazards:
 *   - "call"/"rst": can clobber BC through whatever they invoke.
 *   - djnz, exx, and block instructions use or replace B/BC implicitly
 *     without spelling out "b" or "bc" in their operand text - a plain
 *     register-name text search would miss these.
 *   - an explicit "b"/"c"/"bc" register-name token anywhere else in the
 *     function body.
 *
 * "call __stchk" is explicitly exempted from the call check: -fstack-check
 * inserts it at the top of every function (the default build config, so
 * without this exemption no BC-caching pass could ever fire at all), and
 * DCCRTL.MAC shows it never touches B or C on any path that returns to the
 * caller - its fast/common path (no overflow) only uses HL/DE/AF, and its
 * overflow path, which does use C for a BDOS print call, ends in
 * "jp 0000h" (CP/M warm boot) without ever returning - so a clobbered C
 * there is never observed by anything. */

/* pass_cache_noix_byte_param_reload additionally needs SP to be stable (it
 * caches an SP-relative address, not just a value), so push/pop - which
 * don't clobber BC but do shift SP - are hazards there even though they
 * aren't for a plain register-value cache like
 * pass_cache_global_word_reload's. */

/* Recognizes both known "read a stack parameter via SP-relative addressing"
 * shapes a no-IX-frame function emits, immediately following the common
 * "ld hl,OFFSET / add hl,sp" address computation:
 *   - byte parameter:  ld l,(hl)                                (1 line)
 *   - int  parameter:  ld a,(hl) / inc hl / ld h,(hl) / ld l,a  (4 lines)
 * Both leave the SAME (H,L) pair - the parameter's value - which is what
 * makes one cache-and-reuse strategy work for either shape. Returns the
 * total line count of "ld hl,OFFSET/add hl,sp" plus the matched
 * continuation (3 for byte, 6 for int), or 0 if neither matches. */
static int match_noix_param_read(int i, int fend)
{
    if (i + 1 >= fend || !eq(i + 1, "add hl,sp"))
        return 0;
    if (i + 2 < fend && eq(i + 2, "ld l,(hl)"))
        return 3;
    if (i + 5 < fend && eq(i + 2, "ld a,(hl)") && eq(i + 3, "inc hl") &&
        eq(i + 4, "ld h,(hl)") && eq(i + 5, "ld l,a"))
        return 6;
    return 0;
}

/* Every "ld hl,off" in [fstart,fend) must match the expected read shape
 * (len) - not just the ones this pass already found. A literal `off` used
 * any other way here - most importantly a *write* through the same
 * computed address, which would make a cached copy stale, but also just a
 * same-valued constant used for an unrelated purpose - means this
 * candidate cannot be trusted. */
static int offset_used_only_as_expected_read(int fstart, int fend, int off, int len)
{
    int i;
    char valbuf[128];
    int v;

    for (i = fstart; i < fend; i++) {
        if (!parse_ld_hl_imm(lines[i], valbuf, sizeof(valbuf))) continue;
        if (!parse_nonneg_int(valbuf, &v)) continue;
        if (v != off) continue;
        if (match_noix_param_read(i, fend) != len) return 0;
    }
    return 1;
}

/*
 * pass_cache_noix_byte_param_reload:
 *
 * A no-IX-frame function accesses a stack parameter via:
 *   ld hl,OFFSET
 *   add hl,sp
 *   <byte or int load - see match_noix_param_read>
 * recomputed from scratch at EVERY reference - even when the same
 * parameter is read more than once in the function body (e.g. tests/
 * tchess.c's piece_side: separate 'A'-'Z' and 'a'-'z' range checks each
 * reload the parameter; abs_i: sign check + negation both reload it).
 * Since SP is provably unchanged between two such sequences whenever the
 * function contains no push/pop/call anywhere - exactly the property that
 * makes SP-relative addressing sound in the first place, see dcc_func.c's
 * tmpfile_unsafe_for_noix - the (H,L) pair this sequence produces is
 * bit-for-bit identical every time it appears for the same OFFSET.
 *
 * Cache it in BC after the first occurrence (verified unused anywhere else
 * in the function, and that OFFSET is never used any other way - see the
 * two helpers above) and replace every later occurrence with a 2-
 * instruction register copy instead of a fresh recomputation.
 *
 * Scoped to one cached offset per function (only one spare register pair
 * is claimed): the offset with the most repeated occurrences wins if a
 * function has more than one multiply-referenced parameter.
 */
static int line_starts_function_marker(const char *line)
{
    return peep_is_public_line(line) || strncmp(line, "; static function ", 18) == 0;
}

/* Forward declarations: full definitions (and their shared header comment)
 * live near pass_cache_global_word_reload below, the pass that originally
 * motivated them - but bc_regalloc_claimed_before is needed by several
 * passes defined earlier in the file than that. */
static int line_is_regalloc_bc_priming(const char *line);
int bc_regalloc_claimed_before(int at);
int bc_regalloc_claimed_in_range(int begin, int end);


















static int pass_ix_array_word_addr(void)
{
    int i;
    int changed;
    int baseoff;
    int idxoff;
    int step;
    int j;
    char line[160];

    changed = 0;

    for (i = 0; i + 10 < nlines; ++i) {
        if (eq(i, "push ix") &&
            eq(i + 1, "pop hl") &&
            peep_parse_ld_de_signed(lines[i + 2], &baseoff) &&
            eq(i + 3, "add hl,de") &&
            eq(i + 4, "push hl") &&
            peep_parse_ld_ix_pair(lines[i + 5], lines[i + 6], &idxoff)) {
            j = i + 7;
            step = 0;
            if (eq(j, "dec hl")) {
                step = -1;
                j++;
            } else if (eq(j, "inc hl")) {
                step = 1;
                j++;
            }

            if (eq(j, "add hl,hl") &&
                eq(j + 1, "ex de,hl") &&
                eq(j + 2, "pop hl") &&
                eq(j + 3, "add hl,de")) {
                replace1_tagged(i, lines[i + 5], "ix_array_word_addr");
                replace1(i + 1, lines[i + 6]);
                if (step < 0)
                    replace1(i + 2, "dec hl");
                else if (step > 0)
                    replace1(i + 2, "inc hl");
                else
                    replace1(i + 2, "add hl,hl");

                if (step != 0)
                    replace1(i + 3, "add hl,hl");
                else
                    replace1(i + 3, "push ix");
                if (step != 0)
                    replace1(i + 4, "push ix");
                else
                    replace1(i + 4, "pop de");
                if (step != 0)
                    replace1(i + 5, "pop de");
                else
                    replace1(i + 5, "add hl,de");
                if (step != 0)
                    replace1(i + 6, "add hl,de");
                else {
                    sprintf(line, "ld de,%d", baseoff);
                    replace1(i + 6, line);
                }
                if (step != 0) {
                    sprintf(line, "ld de,%d", baseoff);
                    replace1(i + 7, line);
                } else {
                    replace1(i + 7, "add hl,de");
                }
                if (step != 0)
                    replace1(i + 8, "add hl,de");

                if (step != 0)
                    delete_n(i + 9, (j + 4) - (i + 9));
                else
                    delete_n(i + 8, (j + 4) - (i + 8));

                changed = 1;
                if (i > 0) --i;
            }
        }
    }

    return changed;
}




/* Byte-array counterpart of pass_ix_array_word_addr: same canonical raw
 * shape, minus the "add hl,hl" doubling step (a byte array's stride is 1,
 * so the index needs no scaling before being added to the base address).
 * Matches:
 *   push ix
 *   pop hl
 *   ld de,BASEOFF
 *   add hl,de
 *   push hl
 *   ld l,(ix+O) / ld h,(ix+O+1)
 *   [dec hl | inc hl]        (optional index adjustment)
 *   ex de,hl
 *   pop hl
 *   add hl,de
 * and rewrites in place to the canonical block:
 *   ld l,(ix+O)
 *   ld h,(ix+O+1)
 *   [dec hl | inc hl]
 *   push ix
 *   pop de
 *   add hl,de
 *   ld de,ARROFF
 *   add hl,de */
static int pass_ix_array_byte_addr(void)
{
    int i;
    int changed;
    int baseoff;
    int idxoff;
    int step;
    int j;
    char line[160];

    changed = 0;

    for (i = 0; i + 9 < nlines; ++i) {
        if (eq(i, "push ix") &&
            eq(i + 1, "pop hl") &&
            peep_parse_ld_de_signed(lines[i + 2], &baseoff) &&
            eq(i + 3, "add hl,de") &&
            eq(i + 4, "push hl") &&
            peep_parse_ld_ix_pair(lines[i + 5], lines[i + 6], &idxoff)) {
            j = i + 7;
            step = 0;
            if (eq(j, "dec hl")) {
                step = -1;
                j++;
            } else if (eq(j, "inc hl")) {
                step = 1;
                j++;
            }

            if (eq(j, "ex de,hl") &&
                eq(j + 1, "pop hl") &&
                eq(j + 2, "add hl,de")) {
                replace1_tagged(i, lines[i + 5], "ix_array_byte_addr");
                replace1(i + 1, lines[i + 6]);
                if (step < 0)
                    replace1(i + 2, "dec hl");
                else if (step > 0)
                    replace1(i + 2, "inc hl");
                else
                    replace1(i + 2, "push ix");

                if (step != 0)
                    replace1(i + 3, "push ix");
                else
                    replace1(i + 3, "pop de");
                if (step != 0)
                    replace1(i + 4, "pop de");
                else
                    replace1(i + 4, "add hl,de");
                if (step != 0)
                    replace1(i + 5, "add hl,de");
                else {
                    sprintf(line, "ld de,%d", baseoff);
                    replace1(i + 5, line);
                }
                if (step != 0) {
                    sprintf(line, "ld de,%d", baseoff);
                    replace1(i + 6, line);
                } else {
                    replace1(i + 6, "add hl,de");
                }
                if (step != 0)
                    replace1(i + 7, "add hl,de");

                if (step != 0)
                    delete_n(i + 8, (j + 3) - (i + 8));
                else
                    delete_n(i + 7, (j + 3) - (i + 7));

                changed = 1;
                if (i > 0) --i;
            }
        }
    }

    return changed;
}


/* Byte-array counterpart of pass_reuse_array_word_addr. Two array-byte-
 * address blocks for the SAME array and SAME index variable, separated only
 * by a push hl / <straight-line gap that reads but never writes the index
 * variable, no label> / pop hl / ld (hl),R (single-byte store through the
 * address) - the second address is recomputed from scratch even though HL,
 * right after that single-byte store, is unchanged (still exactly
 * &array[idxA]+stepA, since - unlike the word-store tail's "inc hl" - a
 * one-byte store never moves HL). Common in the same e.c shape as the word
 * version: `a[n] = x % n; ... a[n-1] ...` once `a` has been narrowed from
 * int to unsigned char. */


/* This function's own boundaries: the most recent "public NAME" at or
 * before `from`, and the next "public NAME" after it (or nlines if this is
 * the last function in the file). Used to bound the label-reachability
 * check below to the current function only, so it can never be fooled by
 * a same-numbered label belonging to a different function. */

/* Same as find_function_bounds, but also recognizes "; static function "
 * (see emit_function_prologue) as a function boundary - a static
 * function's definition never emits a public line, so find_function_bounds
 * alone treats its whole body as still belonging to whichever public
 * function happens to precede it in the file. */


/*
 * IY is preserved by dcc-generated callees and the reviewed DCCRTL paths,
 * unlike BC which the codegen and runtime use constantly. That makes it a
 * near-unconditionally-safe register slot for a pass that wants to claim it
 * across a call - EXCEPT for a call into another function in this SAME
 * translation unit, which might itself have IY claimed by that same pass
 * for its own, unrelated purpose and would silently stomp the caller's live
 * value across the call. This scan (run once, before the fixed-point pass
 * loop) collects every function entry-point label in the file so such a
 * pass can tell those calls apart from RTL/library calls (whose reviewed
 * paths preserve IY).
 *
 * Matches the two shapes dcc_func.c's emit_function_prologue emits:
 *   public NAME       (non-static)      ; static function ORIGNAME (static)
 *   NAME:                               MANGLEDNAME:
 * In both cases the actual asm label used at call sites is on the line
 * immediately after the marker, so that's what gets collected - not the
 * original C name in the static-function comment.
 *
 * Residual gap: a multi-module ("-c -module") build where the callee lives
 * in a separately compiled-and-peepholed file is invisible to this per-file
 * scan. Every test in this repository's harness is single-module, so this
 * is a documented limitation, not a live bug against anything exercised
 * here.
 */


/*
 * Return non-zero if a token equal to the d, e or de register appears in the
 * operand portion of an instruction line (comment already stripped).  Used to
 * detect reads of the DE register pair.  Mnemonic letters (e.g. the 'd' in
 * "dec" or the 'e' in "ex") are ignored because only operands are scanned.
 */
static int insn_mentions_de(const char *buf)
{
    const char *ops;
    const char *t;
    int len;

    /* Skip mnemonic (up to first space/tab). */
    ops = buf;
    while (*ops && *ops != ' ' && *ops != '\t')
        ops++;

    while (*ops) {
        /* Skip separators. */
        while (*ops && !(( *ops >= 'a' && *ops <= 'z') ||
                         (*ops >= 'A' && *ops <= 'Z')))
            ops++;
        if (!*ops)
            break;
        t = ops;
        while ((*ops >= 'a' && *ops <= 'z') ||
               (*ops >= 'A' && *ops <= 'Z') ||
               (*ops >= '0' && *ops <= '9'))
            ops++;
        len = (int)(ops - t);
        if ((len == 1 && (t[0] == 'd' || t[0] == 'e')) ||
            (len == 2 && t[0] == 'd' && t[1] == 'e'))
            return 1;
    }
    return 0;
}

/*
 * Return non-zero if the DE register pair is provably dead starting at line
 * `start`: i.e. it is fully redefined (ld de,.. / pop de) before any read of
 * D, E or DE, and before any control-flow or alternate-register boundary.
 * Conservative: anything uncertain (labels, branches, calls, exx) yields "not
 * dead" so callers refrain from deleting the instruction that set DE.
 */
static int peep_de_dead_at(int start)
{
    int k;
    char buf[MAX_LINE];

    for (k = start; k < nlines; ++k) {
        if (is_blank_or_comment(lines[k]))
            continue;

        strip_peep_comment_copy(buf, lines[k]);
        if (buf[0] == 0)
            continue;

        if (starts_label(buf))
            return 0;

        /* Full redefinition of DE without reading it => dead. */
        if (strncmp(buf, "ld de,", 6) == 0 || strcmp(buf, "pop de") == 0)
            return 1;

        /* Control-flow / alternate-register boundary: be conservative. */
        if (strncmp(buf, "jp", 2) == 0 || strncmp(buf, "jr", 2) == 0 ||
            strncmp(buf, "call", 4) == 0 || strncmp(buf, "ret", 3) == 0 ||
            strncmp(buf, "djnz", 4) == 0 || strncmp(buf, "rst", 3) == 0 ||
            strcmp(buf, "exx") == 0)
            return 0;

        /* Any read (or partial write) of D/E/DE keeps it live. */
        if (insn_mentions_de(buf))
            return 0;
    }

    return 1;
}

static int pass_store_word_const_hl(void)
{
    int i;
    int changed;
    int imm;
    char line[160];

    changed = 0;

    for (i = 0; i + 3 < nlines; ++i) {
        if (peep_parse_ld_de_0_to_255(lines[i], &imm) &&
            eq(i + 1, "ld (hl),e") &&
            eq(i + 2, "inc hl") &&
            eq(i + 3, "ld (hl),d") &&
            !(i + 5 < nlines && eq(i + 4, "pop hl") && eq(i + 5, "ld (hl),e")) &&
            peep_de_dead_at(i + 4)) {
            sprintf(line, "ld (hl),%d", imm & 255);
            replace1_tagged(i, line, "store_word_const");
            replace1(i + 1, "inc hl");
            replace1(i + 2, "ld (hl),0");
            delete_n(i + 3, 1);
            changed = 1;
            if (i > 0) --i;
        }
    }

    return changed;
}



static int pass_remove_unreferenced_labels(void)
{
    int i, count = 0;
    int *unused = malloc((size_t)nlines * sizeof(*unused));
    char lab[128];

    if (nlines && !unused) {
        fprintf(stderr, "out of memory\n");
        exit(1);
    }
    /* Label definitions are not references. Keep the jump index valid
     * for the whole scan and check data references on a miss. */
    for (i = 0; i < nlines; ++i) {
        if (label_name_at(i, lab) && lab[0] == 'L' &&
            !peep_is_jump_target(lab) && !is_label_referenced(lab))
            unused[count++] = i;
    }
    for (i = count - 1; i >= 0; --i)
        delete_n(unused[i], 1);
    free(unused);
    return count != 0;
}

/*
 * Replace ld de,N; [extrn __mulu;] call __mulu with inline shift-add sequences
 * for small constants (10, 20, 40, 80, 160).  Uses DE as a scratch register to
 * save the original HL value; this matches what the caller already expects
 * (__mulu clobbers DE).
 *
 * Also constant-folds ld hl,C1; ld de,C2; call __mulu → ld hl,C1*C2 when
 * both operands are compile-time constants.
 */

/*
 * Replace integer-zero-to-float conversion followed by a 4-byte float store:
 *
 *   push <addr>
 *   ld hl,0
 *   call __fif
 *   ld b,d
 *   ld c,e
 *   pop de
 *   ex de,hl
 *   ld (hl),e
 *   inc hl
 *   ld (hl),d
 *   inc hl
 *   ld (hl),c
 *   inc hl
 *   ld (hl),b
 *
 * Since __fif(0) is exactly 0.0f, all four stored bytes are zero.  This is
 * common in mm.c's fillc()/ffillc() and avoids a runtime helper call inside
 * the clearing loops.
 */


static int pass_const_divmod_helpers(void)
{
    int i;
    int changed;

    changed = 0;

    for (i = 0; i + 1 < nlines; ++i) {
        long divv;
        int has_extrn;
        const char *oldname;
        const char *newname;
        char call_old[64];
        char extrn_old[64];
        char call_new[64];
        char extrn_new[64];

        if (!parse_ld_de_positive_imm(lines[i], &divv))
            continue;

        /* Leave divide-by-zero and unusual negative constants alone. */
        if (divv <= 0)
            continue;

        /* Dividing by 1 is the identity and a remainder modulo 1 is always
         * zero.  dcc cannot always fold these itself, because the divisor may
         * only become a literal here, after push_lde_pop collapses the way it
         * was pushed.  Left alone, each one runs a full 16-step restoring
         * division just to reproduce its own input -- and removing them can
         * leave the general divider with no callers at all, in which case the
         * linker drops it and the module shrinks by far more than these few
         * bytes.  The helpers preserve AF, so deleting a call (or swapping it
         * for "ld hl,0", which sets no flags) keeps the flag state intact. */
        if (divv == 1) {
            static const char *div1[] = {
                "__divu", "__divs", "__q2u", "__q2s", NULL
            };
            static const char *mod1[] = {
                "__modu", "__mods", "__r2u", "__r2s", NULL
            };
            int k;
            int matched;

            matched = 0;
            for (k = 0; !matched && div1[k] != NULL; ++k) {
                sprintf(call_old, "call %s", div1[k]);
                sprintf(extrn_old, "extrn %s", div1[k]);
                if (eq(i + 1, extrn_old) && eq(i + 2, call_old)) {
                    delete_n(i, 3);
                    matched = 1;
                } else if (eq(i + 1, call_old)) {
                    delete_n(i, 2);
                    matched = 1;
                }
            }
            for (k = 0; !matched && mod1[k] != NULL; ++k) {
                sprintf(call_old, "call %s", mod1[k]);
                sprintf(extrn_old, "extrn %s", mod1[k]);
                if (eq(i + 1, extrn_old) && eq(i + 2, call_old)) {
                    replace1_tagged(i, "ld hl,0", "divmod_by_one");
                    delete_n(i + 1, 2);
                    matched = 1;
                } else if (eq(i + 1, call_old)) {
                    replace1_tagged(i, "ld hl,0", "divmod_by_one");
                    delete_n(i + 1, 1);
                    matched = 1;
                }
            }
            if (matched) {
                changed = 1;
                --i;            /* re-examine whatever now sits at this index */
                continue;
            }
        }

        oldname = NULL;
        newname = NULL;

#define TRY_DIVMOD_HELPER(OLD, NEW) \
        do { \
            sprintf(call_old, "call %s", OLD); \
            sprintf(extrn_old, "extrn %s", OLD); \
            if (eq(i + 1, call_old) || \
                (i + 2 < nlines && eq(i + 1, extrn_old) && eq(i + 2, call_old))) { \
                oldname = OLD; \
                newname = NEW; \
            } \
        } while (0)

        TRY_DIVMOD_HELPER("__divu", "__q2u");
        /* A divisor that fits in a byte gets the even cheaper single-register
         * remainder helper (__r1u/__r1s take the divisor in E alone, with a
         * per-step 8-bit compare instead of __r2u/__r2s's 16-bit one). */
        if (!oldname && divv <= 255) TRY_DIVMOD_HELPER("__modu", "__r1u");
        if (!oldname) TRY_DIVMOD_HELPER("__modu", "__r2u");
        /* Signed divide by a power of two is a shift of the magnitude plus a
         * sign restore (__q1p), not a division.  E carries the shift COUNT,
         * so unlike __r1p this is not limited to byte-sized divisors.  16384
         * is the largest power of two that is a positive 16-bit signed int:
         * an "ld de,32768" divisor really means -32768, whose sign flip only
         * __q2s performs.  parse_ld_de_positive_imm already rejects anything
         * above 32767, so this cap only makes that dependency explicit. */
        if (!oldname && divv >= 2 && divv <= 16384 && (divv & (divv - 1)) == 0)
            TRY_DIVMOD_HELPER("__divs", "__q1p");
        if (!oldname) TRY_DIVMOD_HELPER("__divs", "__q2s");
        /* A power-of-two divisor skips division entirely: __r1p masks and,
         * for a negative dividend, negates twice to get C's truncate-toward-
         * zero sign.  Capped at 256 so the mask still fits in E.  dcc already
         * folds the UNSIGNED `x % 2^k` to a plain AND at compile time, but the
         * signed form has no such fast path and otherwise pays a full 16-pass
         * restoring division for what is a handful of byte ops. */
        if (!oldname && divv <= 256 && (divv & (divv - 1)) == 0)
            TRY_DIVMOD_HELPER("__mods", "__r1p");
        if (!oldname && divv <= 255) TRY_DIVMOD_HELPER("__mods", "__r1s");
        if (!oldname) TRY_DIVMOD_HELPER("__mods", "__r2s");

#undef TRY_DIVMOD_HELPER

        if (!oldname)
            continue;

        sprintf(call_old, "call %s", oldname);
        sprintf(extrn_old, "extrn %s", oldname);
        sprintf(call_new, "call %s", newname);
        sprintf(extrn_new, "extrn %s", newname);

        has_extrn = (i + 2 < nlines && eq(i + 1, extrn_old) && eq(i + 2, call_old));
        if (has_extrn) {
            replace1_tagged(i + 1, extrn_new, "const_divmod_helper");
            replace1(i + 2, call_new);
        } else {
            replace1_tagged(i + 1, call_new, "const_divmod_helper");
        }

        /* __r1u/__r1s only read E, so shrink the 3-byte "ld de,N" divisor
         * load to the 2-byte "ld e,N" form to match.  __r1p is the same
         * shape but wants the MASK, one less than the power-of-two divisor,
         * and __q1p wants the SHIFT COUNT, its base-2 logarithm. */
        if (!strcmp(newname, "__r1u") || !strcmp(newname, "__r1s")) {
            char l_e[32];
            sprintf(l_e, "ld e,%ld", divv);
            replace1(i, l_e);
        } else if (!strcmp(newname, "__r1p")) {
            char l_e[32];
            sprintf(l_e, "ld e,%ld", (divv - 1) & 0xff);
            replace1(i, l_e);
        } else if (!strcmp(newname, "__q1p")) {
            char l_e[32];
            long shift;
            long v;
            shift = 0;
            for (v = divv; v > 1; v >>= 1)
                ++shift;
            sprintf(l_e, "ld e,%ld", shift);
            replace1(i, l_e);
        }

        changed = 1;
    }

    return changed;
}


/* Every caller passes either a string literal (a handful of chars) or a
 * name out of original_extrn_names[MAX_ORIGINAL_EXTRNS][64], which
 * strncpy(..., name, 63) already truncates to 63 chars - so "extrn "/
 * "call " (<=6 chars) plus name plus the nul always fits well inside
 * want's MAX_LINE (512) bytes. GCC can't see that bound through the
 * const char * parameter, so -Wformat-truncation flags a truncation that
 * can't actually happen; suppressed locally rather than widening `name`'s
 * type or growing want past what any real caller can produce. */
#ifdef __GNUC__
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wformat-truncation"
#endif

static int peep_is_exact_extrn_for(const char *line, const char *name)
{
    char clean[MAX_LINE];
    char want[MAX_LINE];

    strip_peep_comment_copy(clean, line);
    snprintf(want, sizeof(want), "extrn %s", name);
    return strcmp(clean, want) == 0;
}

static int peep_is_exact_call_for(const char *line, const char *name)
{
    char clean[MAX_LINE];
    char want[MAX_LINE];

    strip_peep_comment_copy(clean, line);
    snprintf(want, sizeof(want), "call %s", name);
    if (strcmp(clean, want) == 0)
        return 1;
    /* call_to_tail_jp turns a final call into a jump that still needs it. */
    snprintf(want, sizeof(want), "jp %s", name);
    return strcmp(clean, want) == 0;
}

#ifdef __GNUC__
#pragma GCC diagnostic pop
#endif

static int peep_line_is_divmod_extrn(const char *line)
{
    static const char *names[] = {
        "__divu", "__modu", "__divs", "__mods",
        "__q2u", "__r2u", "__q2s", "__r2s",
        "__r1u", "__r1s", "__r1p", "__q1p",
        NULL
    };
    int i;

    for (i = 0; names[i]; ++i)
        if (peep_is_exact_extrn_for(line, names[i]))
            return 1;
    return 0;
}

/*
 * pass_fix_divmod_extrns:
 *
 * pass_const_divmod_helpers may rewrite the first call after an EXTRN from
 * __modu/__mods/etc. to the constant-divisor helper __r2u/__r2s/etc.  If the
 * same function later still contains variable-divisor calls to the old helper,
 * M80 reports them as undefined at assembly time because the only EXTRN was
 * consumed by the rewrite.  Conversely, leaving an unused EXTRN is bad for the
 * reduced-runtime link because dccrtlstrip/L80 can keep or require an unused
 * block.
 *
 * Normalize this small helper family at the very end: remove stale EXTRNs for
 * the div/mod helper names, scan the final calls, then insert exactly the EXTRNs
 * still required by the optimized module.
 */
static void pass_fix_divmod_extrns(void)
{
    /* Keep in sync with peep_line_is_divmod_extrn's table.  used[] is sized
     * generously and the length is derived from the NULL terminator so adding
     * a helper here cannot silently fall off the end of the loops below. */
    static const char *names[] = {
        "__divu", "__modu", "__divs", "__mods",
        "__q2u", "__r2u", "__q2s", "__r2s",
        "__r1u", "__r1s", "__r1p", "__q1p",
        NULL
    };
    int used[32];
    int count;
    int i, k;
    char line[64];

    count = 0;
    while (names[count] != NULL && count < (int)(sizeof(used) / sizeof(used[0])))
        ++count;

    for (k = 0; k < count; ++k)
        used[k] = 0;

    /* Delete all existing EXTRNs for this helper family. */
    for (i = 0; i < nlines; ++i) {
        if (peep_line_is_divmod_extrn(lines[i])) {
            delete_n(i, 1);
            --i;
        }
    }

    /* Scan final code for calls that remain. */
    for (i = 0; i < nlines; ++i) {
        for (k = 0; k < count; ++k) {
            if (peep_is_exact_call_for(lines[i], names[k]))
                used[k] = 1;
        }
    }

    /* Insert in reverse so final order matches names[]. */
    for (k = count - 1; k >= 0; --k) {
        if (used[k]) {
            sprintf(line, "extrn %s", names[k]);
            insert_line(0, line);
        }
    }
}


static int peep_line_is_mulu_extrn(const char *line)
{
    return peep_is_exact_extrn_for(line, "__mulu");
}

/*
 * pass_fix_missing_extrns:
 *
 * peep_pass_once.c's duplicate-declaration cleanup ("Duplicate declarations
 * anywhere before code are safe to remove") keeps only the textually first
 * "extrn X" line for a given symbol and deletes later ones as redundant.
 * That is correct only if the first occurrence's own basic block is never
 * later deleted by dead/unreachable-code elimination. When a symbol is
 * called from multiple blocks and the block holding the surviving "extrn X"
 * is itself unreachable (e.g. a compile-time-false `assert()` whose call
 * site is folded away), every remaining "call X" in the file is left
 * without any "extrn X" declaration. M80/L80 then resolve the undeclared
 * symbol to address 0 instead of erroring, so the bug silently manifests
 * as a wild jump to the CP/M warm-boot vector at runtime instead of a link
 * error - exactly the failure mode this pass prevents.
 *
 * Mirrors pass_fix_divmod_extrns/pass_fix_mulu_extrn's established shape,
 * generalized to every symbol declared "extrn" in the original input: strip
 * all remaining declarations for that symbol, then re-insert exactly one if
 * any reference to it still exists in the final code.
 */
#define MAX_ORIGINAL_EXTRNS 256
static char original_extrn_names[MAX_ORIGINAL_EXTRNS][64];
static int original_extrn_count;

static void capture_original_extrns(void)
{
    int i;
    char name[128];
    char extra;

    original_extrn_count = 0;
    for (i = 0; i < nlines && original_extrn_count < MAX_ORIGINAL_EXTRNS; ++i) {
        int j;
        int dup = 0;

        if (sscanf(lines[i], "extrn %127s %c", name, &extra) != 1)
            continue;
        for (j = 0; j < original_extrn_count; ++j) {
            if (strcmp(original_extrn_names[j], name) == 0) {
                dup = 1;
                break;
            }
        }
        if (!dup) {
            char *dst = original_extrn_names[original_extrn_count];
            strncpy(dst, name, 63);
            dst[63] = 0;
            ++original_extrn_count;
        }
    }
}

/* Non-zero if `name` is still referenced by any surviving instruction, i.e.
 * used as an operand/target rather than merely declared via extrn/public. */
static int symbol_still_referenced(const char *name)
{
    int i;
    size_t len = strlen(name);

    for (i = 0; i < nlines; ++i) {
        const char *p = lines[i];

        if (strncmp(p, "extrn ", 6) == 0 || strncmp(p, "public ", 7) == 0)
            continue;
        p = strstr(lines[i], name);
        while (p != NULL) {
            char before = (p == lines[i]) ? 0 : p[-1];
            char after = p[len];
            int before_ok = !(isalnum((unsigned char)before) || before == '_');
            int after_ok = !(isalnum((unsigned char)after) || after == '_');

            if (before_ok && after_ok)
                return 1;
            p = strstr(p + 1, name);
        }
    }
    return 0;
}

static void pass_fix_missing_extrns(void)
{
    int k;

    for (k = 0; k < original_extrn_count; ++k) {
        const char *name = original_extrn_names[k];
        int i;
        int has_extrn = 0;

        for (i = 0; i < nlines; ++i) {
            if (peep_is_exact_extrn_for(lines[i], name)) {
                has_extrn = 1;
                break;
            }
        }
        if (has_extrn)
            continue;
        if (!symbol_still_referenced(name))
            continue;

        {
            /* name is original_extrn_names[k], already bounded to 63
             * chars - see the -Wformat-truncation comment above
             * peep_is_exact_extrn_for for why this can't truncate. */
            char line[MAX_LINE];
#ifdef __GNUC__
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wformat-truncation"
#endif
            snprintf(line, sizeof(line), "extrn %s", name);
#ifdef __GNUC__
#pragma GCC diagnostic pop
#endif
            insert_line(0, line);
        }
    }
}

/*
 * pass_fix_mulu_extrn:
 *
 * pass_mulu_const may consume the one EXTRN __mulu line when it inlines or
 * folds the first constant multiply in a module.  If later variable or
 * unsupported-constant unsigned multiplies remain, M80 then reports those
 * call __mulu sites as undefined.
 *
 * Normalize __mulu exactly like the div/mod helper family: remove stale
 * EXTRNs, scan the final code, and insert one EXTRN if any call remains.
 */
static void pass_fix_mulu_extrn(void)
{
    int i;
    int used;

    used = 0;

    for (i = 0; i < nlines; ++i) {
        if (peep_line_is_mulu_extrn(lines[i])) {
            delete_n(i, 1);
            --i;
        }
    }

    for (i = 0; i < nlines; ++i) {
        if (peep_is_exact_call_for(lines[i], "__mulu")) {
            used = 1;
            break;
        }
    }

    if (used)
        insert_line(0, "extrn __mulu");
}

static int pass_mulu_const(void)
{
    int i, changed = 0;

    for (i = 0; i + 1 < nlines; i++) {
        long de_val;
        int has_extrn;
        int n_delete;
        int shift_count;
        char tmp[MAX_LINE];
        char *endp;

        if (!parse_ld_de_positive_imm(lines[i], &de_val))
            continue;

        has_extrn = (i + 2 < nlines &&
                     eq(i + 1, "extrn __mulu") &&
                     eq(i + 2, "call __mulu"));
        if (!has_extrn && !eq(i + 1, "call __mulu"))
            continue;

        n_delete = has_extrn ? 3 : 2;

        /* Constant fold: ld hl,C1 immediately before ld de,C2; call __mulu */
        if (i > 0) {
            strip_peep_comment_copy(tmp, lines[i - 1]);
            if (strncmp(tmp, "ld hl,", 6) == 0) {
                long hl_val = strtol(tmp + 6, &endp, 0);
                while (*endp == ' ' || *endp == '\t') endp++;
                if (*endp == '\0' && hl_val >= 0 && hl_val <= 32767) {
                    long prod = hl_val * de_val;
                    if (prod >= 0 && prod <= 65535) {
                        char buf[64];
                        sprintf(buf, "ld hl,%ld ; peep: mulu_const_fold", prod);
                        replace1(i - 1, buf);
                        delete_n(i, n_delete);
                        changed = 1;
                        if (i > 1) i -= 2;
                        continue;
                    }
                }
            }
        }

        if (de_val == 0 || de_val == 1 ||
            (de_val > 0 && de_val <= 32768 && (de_val & (de_val - 1)) == 0)) {
            delete_n(i, n_delete);

            if (de_val == 0) {
                insert_line_tagged(i, "ld hl,0", "mulu0");
            } else {
                shift_count = 0;
                while (de_val > 1) {
                    de_val >>= 1;
                    shift_count++;
                }
                while (shift_count-- > 0)
                    insert_line_tagged(i, "add hl,hl", "mulu_pow2");
            }

            changed = 1;
            if (i > 0) i--;
            continue;
        }

        /* Inline expansion for specific multiplier constants.
         * Strategy: save HL in DE (ld d,h; ld e,l), compute 4x, add original
         * to get 5x, then shift left to reach the target.
         * 5   = 5 * 1    :  ×1→DE, ×2, ×4, +DE(=5)
         * 10  = 5 * 2    :  ×1→DE, ×2, ×4, +DE(=5), ×2
         * 20  = 5 * 4    :  ×1→DE, ×2, ×4, +DE(=5), ×2, ×2
         * 40  = 5 * 8    :  ×1→DE, ×2, ×4, +DE(=5), ×2, ×2, ×2
         * 80  = 5 * 16   :  ×1→DE, ×2, ×4, +DE(=5), ×2, ×2, ×2, ×2
         * 160 = 5 * 32   :  ×1→DE, ×2, ×4, +DE(=5), ×2, ×2, ×2, ×2, ×2  */
        if (de_val != 5 && de_val != 10 && de_val != 20 &&
            de_val != 40 && de_val != 80 && de_val != 160)
            continue;

        delete_n(i, n_delete);

        /* Insert instructions in REVERSE order so position i holds the first. */
        /* Extra trailing shifts (160 needs one more than 80, etc.) */
        if (de_val >= 160) insert_line(i, "add hl,hl");   /* ×160 */
        if (de_val >=  80) insert_line(i, "add hl,hl");   /* ×80  */
        if (de_val >=  40) insert_line(i, "add hl,hl");   /* ×40  */
        if (de_val >=  20) insert_line(i, "add hl,hl");   /* ×20  */
        if (de_val >=  10) insert_line(i, "add hl,hl");   /* ×10  */
        /* Core 5× sequence: */
        insert_line(i, "add hl,de");                       /* ×5 = ×4 + ×1 */
        insert_line(i, "add hl,hl");                       /* ×4  */
        insert_line(i, "add hl,hl");                       /* ×2  */
        insert_line(i, "ld e,l");                          /* save ×1 low  */
        {
            char tag[32];
            sprintf(tag, "mulu%ld", de_val);
            insert_line_tagged(i, "ld d,h", tag);          /* save ×1 high */
        }

        changed = 1;
        if (i > 0) i--;
    }

    return changed;
}

int stride_parse_ld_r_ix_neg(const char *s, char r, int *n); /* forward */

/* Is `line` inside the body of the function labeled `func`? Originally
 * always scanned forward from line 0 to `line` on every call - O(line)
 * every time, called once per line from the main peephole loop's per-line
 * pattern checks (profiled: the single largest self-time contributor when
 * compiling tests/cobint.c, the largest generated .mac in the suite - the
 * only real caller passes "_main:", whose body sits near the top of the
 * file with the next `public` boundary thousands of lines later, so almost
 * every call scans nearly the whole file just to conclude "no").
 *
 * A first attempt scanned backward from `line` instead, expecting to stop
 * at the nearest earlier `public` boundary - it didn't help, because that
 * boundary is exactly as far away going backward as going forward (same
 * gap, same iteration count), and unlike the forward version's short-
 * circuited "start<0 so skip the public check" fast path, the backward
 * version must check every line for "is this a public boundary" before it
 * even knows whether `func`'s label is nearer, so it did strictly more
 * work per iteration - a measured regression, not an improvement.
 *
 * The actual fix: `func`'s [start, end) range is the same answer for every
 * query until the line table itself changes shape (an insert/delete
 * shifting positions - replace1 rewrites a line's text in place without
 * moving anything, so it can't invalidate this), so compute it once and
 * reuse it - keyed on `nlines`, the cheapest-to-check proxy for "has
 * anything shifted", already maintained by every insert/delete site. */
/*
 * Eliminate the IX frame-pointer prologue/epilogue from leaf functions where
 * the peephole optimizer has already removed all IX-relative memory accesses.
 *
 * Pattern to remove:
 *   push ix          ← prologue (3 lines deleted)
 *   ld ix,0
 *   add ix,sp
 *   ... body with no (ix+N)/(ix-N) references ...
 *   ld sp,ix         ← epilogue simplified: these 2 lines deleted, "ret" kept
 *   pop ix
 *   ret
 *
 * Safety checks: abort if any line in the body contains "(ix" (live IX usage)
 * or if an un-removed local-allocation sequence is present.
 */
/* Upper bound on distinct reachable-or-duplicate epilogues tracked per
 * function by pass_elim_ix_frame().  A function with more early-return
 * paths than this is left untouched entirely (see the epi_count overflow
 * check below) - always safe, just misses an optimization opportunity
 * that essentially never occurs in practice. */
#define MAX_ELIM_IX_EPILOGUES 64

static int ix_pair_only_dead_push_stores(
    int off, int func_start, int func_end)
{
    char pat_hi[24];
    char pat_lo[24];
    int found = 0;
    int i;

    sprintf(pat_lo, "(ix%+d)", off);
    sprintf(pat_hi, "(ix%+d)", off + 1);
    for (i = func_start; i < func_end; ++i) {
        int store_off;

        if (strstr(lines[i], pat_lo) == NULL &&
            strstr(lines[i], pat_hi) == NULL)
            continue;
        if (i + 2 < func_end &&
            peep_parse_st_ix_pair(lines[i], lines[i + 1], &store_off) &&
            store_off == off && eq(i + 2, "push hl")) {
            found = 1;
            ++i;
            continue;
        }
        return 0;
    }
    return found;
}

static int ix_pair_store_dead_after_push(
    int store_line, int off, int func_start, int func_end)
{
    static unsigned char visited[MAX_LINES];
    static int queue[MAX_LINES];
    char pat_hi[24];
    char pat_lo[24];
    const PeepFlowLine *start_flow;
    int head = 0;
    int tail = 0;
    int successor;

    sprintf(pat_lo, "(ix%+d)", off);
    sprintf(pat_hi, "(ix%+d)", off + 1);
    memset(visited, 0, (size_t)nlines);
    start_flow = peep_flow_line(store_line + 2);
    if (start_flow == NULL)
        return 0;
    for (successor = 0;
         successor < start_flow->successor_count; ++successor)
        queue[tail++] = start_flow->successors[successor];

    while (head < tail) {
        const PeepFlowLine *flow;
        const PeepLineInfo *info;
        int i = queue[head++];
        int store_off;

        if (i < func_start || i >= func_end || visited[i])
            continue;
        visited[i] = 1;
        info = peep_line_info(i);
        if (info != NULL && info->kind == PEEP_LINE_OPAQUE)
            return 0;
        if (strstr(lines[i], pat_lo) != NULL ||
            strstr(lines[i], pat_hi) != NULL) {
            if (i + 1 < func_end &&
                peep_parse_st_ix_pair(
                    lines[i], lines[i + 1], &store_off) &&
                store_off == off)
                continue;
            return 0;
        }
        flow = peep_flow_line(i);
        if (flow == NULL)
            return 0;
        for (successor = 0;
             successor < flow->successor_count; ++successor) {
            if (tail >= MAX_LINES)
                return 0;
            queue[tail++] = flow->successors[successor];
        }
    }
    return 1;
}

static int function_has_frame_address_escape(int func_start, int func_end)
{
    int i;

    for (i = func_start; i < func_end; ++i) {
        const PeepLineInfo *info = peep_line_info(i);
        long unused_offset;

        if (info != NULL && info->kind == PEEP_LINE_OPAQUE)
            return 1;
        if (scan_ix_frame_addr(i, &unused_offset))
            return 1;
        if (eq(i, "add hl,sp"))
            return 1;
    }
    return 0;
}

/*
 * MIR stack-forwarded PHI arguments leave their incoming constants in HL,
 * push that value on the edge, and never read the temporary IX slot that the
 * correctness-first backend assigned. Remove those write-only pairs only
 * after selection is final.
 */

/* A leaf with no body stack/frame references cannot observe an unused
 * leading allocation. Remove that allocation first; the existing IX-frame
 * pass can then remove the now-empty prologue and epilogue. */
static int pass_elim_dead_leaf_allocation(void)
{
    int i,changed=0;
    for(i=0;i+6<nlines;++i) {
        int allocation=i+3,end=allocation,j,boundary=nlines,epilogue=-1,valid=1,bytes=0,word_form=0;
        char immediate[64];
        if(!eq(i,"push ix") || !eq(i+1,"ld ix,0") || !eq(i+2,"add ix,sp")) continue;
        while(end<nlines && eq(end,"dec sp") && end-allocation<64) ++end;
        if(end==allocation && end+2<nlines &&
           parse_ld_hl_imm(lines[end],immediate,sizeof(immediate)) && immediate[0]=='-' &&
           parse_nonneg_int(immediate+1,&bytes) && bytes>0 && bytes<=64 &&
           eq(end+1,"add hl,sp") && eq(end+2,"ld sp,hl")) { end+=3;word_form=1; }
        if(end==allocation) continue;
        for(j=end;j<nlines;++j) if(!strncmp(lines[j],"public ",7) || is_global_asm_label_line(j)) { boundary=j;break; }
        for(j=end;j<boundary;++j) {
            const PeepLineInfo *info;
            if(j+2<boundary && eq(j,"ld sp,ix") && eq(j+1,"pop ix") && eq(j+2,"ret")) { epilogue=j;break; }
            info=peep_line_info(j);
            if(info==NULL) { valid=0;break; }
            if(info->kind==PEEP_LINE_BLANK || info->kind==PEEP_LINE_COMMENT) continue;
            /* These exact register-only instructions remain opaque to the
             * general effects model, but cannot observe the discarded frame.
             * Do not relax the model for other optimization passes. */
            if (info->kind == PEEP_LINE_INSTRUCTION &&
                (eq(j,"rla") || eq(j,"rra") || eq(j,"ccf") || eq(j,"ex de,hl") ||
                 eq(j,"rl a") || eq(j,"rl b") || eq(j,"rl c") || eq(j,"rl d") ||
                 eq(j,"rl e") || eq(j,"rl h") || eq(j,"rl l"))) continue;
            if(info->kind!=PEEP_LINE_INSTRUCTION || info->effects.unknown || info->effects.control_flow ||
               ((info->effects.reads|info->effects.writes)&(PEEP_REG_SP|PEEP_REG_IX))!=0) { valid=0;break; }
        }
        if(epilogue<0 || !valid) continue;
        for(j=epilogue+3;j<boundary;++j) {
            const PeepLineInfo *info=peep_line_info(j);
            if(info==NULL || (info->kind!=PEEP_LINE_BLANK && info->kind!=PEEP_LINE_COMMENT && !eq(j,"end"))) { valid=0;break; }
        }
        if(!valid || (word_form && !peep_registers_dead_after(end-1,PEEP_REG_HL))) continue;
        delete_n(allocation,end-allocation);changed=1;i--;
    }
    return changed;
}

static int pass_elim_ix_frame(void)
{
    int i, j;
    int changed;
    int next_func;
    int has_ix_use;
    int epi_positions[MAX_ELIM_IX_EPILOGUES];
    int epi_count;

    changed = 0;

    for (i = 0; i + 4 < nlines; i++) {
        if (!eq(i, "push ix") || !eq(i+1, "ld ix,0") || !eq(i+2, "add ix,sp"))
            continue;

        /* Find the function boundary: next "public" directive or EOF */
        next_func = nlines;
        for (j = i + 3; j < nlines; j++) {
            if (strncmp(lines[j], "public ", 7) == 0 || is_global_asm_label_line(j)) {
                next_func = j;
                break;
            }
        }

        /* Scan the body for IX usage and locate every epilogue occurrence.
         *
         * A function can legitimately contain more than one matching
         * epilogue - either multiple reachable early-return paths, or a
         * genuinely reachable epilogue followed by a dead-code duplicate
         * dcc sometimes emits after an unconditional return.  A single
         * "epi" slot that gets overwritten by whichever match is found
         * *last* silently drops the earlier, actually-reachable epilogue:
         * the prologue is removed on the (correct) assumption that some
         * epilogue was found, but the wrong occurrence gets its "ld
         * sp,ix / pop ix" stripped, leaving the real return path still
         * restoring SP/IX from a frame pointer that no longer exists.
         * That corrupts SP with whatever garbage IX held on entry, and
         * the following "pop ix; ret" then returns to a garbage address -
         * this is exactly what tests/extended-tests 00062 et al. exposed
         * under -fstack-check, where the __stchk call between the
         * prologue and body pushed the reachable epilogue earlier than a
         * dead-code copy the old single-slot scan preferred. */
        has_ix_use = 0;
        epi_count = 0;
        for (j = i + 3; j < next_func; j++) {
            /* Locate epilogue occurrences first.  Their IX references are
             * the only ones allowed when deciding whether the frame
             * pointer is dead. */
            if (eq(j, "ld sp,ix") && j + 2 < next_func &&
                eq(j + 1, "pop ix") && eq(j + 2, "ret")) {
                if (epi_count >= MAX_ELIM_IX_EPILOGUES) {
                    /* More epilogues than we can track individually:
                     * bail out on this function rather than removing the
                     * prologue while only deleting the first N epilogues,
                     * which would leave the remaining ones dangling on a
                     * now-nonexistent frame pointer - the same corruption
                     * this rewrite exists to fix. */
                    has_ix_use = 1;
                    break;
                }
                epi_positions[epi_count++] = j;
                j += 1;
                continue;
            }

            /* Any other remaining IX use means the frame pointer is still
             * live.  The old test only looked for "(ix" indexed memory
             * operands, but generated code also uses IX as a value via:
             *
             *     push ix
             *     pop hl
             *     ld de,4
             *     add hl,de
             *
             * to form parameter/local addresses.  Removing the prologue in
             * that case leaves IX uninitialised and breaks make_move(). */
            {
                char tmp_ix_scan[MAX_LINE];
                strip_peep_comment_copy(tmp_ix_scan, lines[j]);
                if (strstr(tmp_ix_scan, "ix") != NULL) {
                    has_ix_use = 1;
                    break;
                }
            }
            /* Detect an un-removed local allocation.  This pass runs
             * after other peepholes, so local allocation may be in either the
             * original form:
             *
             *     ld hl,-N / add hl,sp / ld sp,hl
             *
             * or the compact form:
             *
             *     dec sp
             *     dec sp
             *
             * Removing the IX prologue/epilogue while leaving either form
             * corrupts the return address.  tgoto's gt_block_label exposed
             * this when local_alloc_2 had already compacted the allocation
             * before pass_elim_ix_frame saw it.
             */
            if (eq(j, "dec sp")) {
                has_ix_use = 1;
                break;
            }
            if (j + 2 < next_func &&
                strncmp(lines[j], "ld hl,-", 7) == 0 &&
                eq(j+1, "add hl,sp") &&
                eq(j+2, "ld sp,hl")) {
                has_ix_use = 1;
                break;
            }
        }

        if (!has_ix_use && epi_count > 0) {
            int k;

            delete_n(i, 3);     /* remove push ix / ld ix,0 / add ix,sp */
            /* Delete every epilogue occurrence, highest index first, so
             * that earlier positions in epi_positions[] stay valid as
             * later ones are removed. */
            for (k = epi_count - 1; k >= 0; k--) {
                int epipos = epi_positions[k] - 3;
                delete_n(epipos, 2); /* remove ld sp,ix / pop ix; "ret" stays */
            }
            changed = 1;
            i--;                /* re-examine same position after deletions */
        }
    }

    return changed;
}

/*
 * Parameter-only IX frames.
 *
 * The spilled MIR emitter always addresses parameters through an IX frame,
 * even when the function allocates no locals. When the frame pointer's only
 * remaining uses are `ld r,(ix+N)` parameter reads, the frame costs
 * push ix / ld ix,0 / add ix,sp / pop ix (58 T-states, 8 bytes) per call and
 * each read can instead be an SP-relative load once the stack depth at that
 * point is known. The depth is propagated over the liveness CFG from the
 * prologue; every push/pop/inc sp/dec sp adjusts it and every join must agree.
 *
 * Rewrites (the scratch registers and carry must be dead after the load;
 * `add hl,sp` leaves Z, S and P/V untouched):
 *
 *   ld l,(ix+N) / ld h,(ix+N+1)  ->  ld hl,off / add hl,sp / ld a,(hl) /
 *                                    inc hl / ld h,(hl) / ld l,a      (+7 T)
 *   ld e,(ix+N) / ld d,(ix+N+1)  ->  ld hl,off / add hl,sp / ld e,(hl) /
 *                                    inc hl / ld d,(hl)               (+7 T)
 *   ld r,(ix+N)                  ->  ld hl,off / add hl,sp / ld r,(hl) (+9 T)
 *
 * with off = depth + N - 2. The rewrite only applies when the static sum of
 * those per-load costs stays below the frame cost in both T-states and bytes
 * and no rewritten load sits inside a loop, so the dynamic count of each
 * load is bounded by its static count and the function is strictly cheaper.
 */

#define MAX_PARAM_FRAME_LOADS 8

struct ParamFrameLoad {
    int line;
    int count;              /* 1 = byte, 2 = word pair */
    int sp_offset;
    char low;               /* destination of the first load */
    char high;              /* destination of the second load, or 0 */
    int via_a;              /* word pair into HL through A, else through DE */
};

static int param_frame_parse_load(int line, char *reg, int *offset)
{
    char clean[MAX_LINE];
    char *end;
    long value;

    strip_peep_comment_copy(clean, lines[line]);
    if (strncmp(clean, "ld ", 3) != 0 || clean[3] == 0 ||
        strchr("abcdehl", clean[3]) == NULL || clean[4] != ',' ||
        strncmp(clean + 5, "(ix+", 4) != 0)
        return 0;
    value = strtol(clean + 9, &end, 10);
    if (end == clean + 9 || strcmp(end, ")") != 0 || value < 4 || value > 255)
        return 0;
    *reg = clean[3];
    *offset = (int)value;
    return 1;
}

static unsigned param_frame_register_bit(char reg)
{
    switch (reg) {
    case 'a': return PEEP_REG_A;
    case 'b': return PEEP_REG_B;
    case 'c': return PEEP_REG_C;
    case 'd': return PEEP_REG_D;
    case 'e': return PEEP_REG_E;
    case 'h': return PEEP_REG_H;
    case 'l': return PEEP_REG_L;
    default: return 0;
    }
}

/* Depth propagation over the function's flow graph. Returns 0 when any
 * instruction changes SP unpredictably, any join disagrees, or any exit is
 * not a `pop ix / ret` epilogue at depth zero. */
static int param_frame_depths(int body, int end, int *depth)
{
    static int queue[MAX_LINES];
    int head = 0, tail = 0;
    int j;

    for (j = body; j < end; ++j)
        depth[j] = -1;
    depth[body] = 0;
    queue[tail++] = body;
    while (head < tail) {
        int line = queue[head++];
        const PeepLineInfo *info = peep_line_info(line);
        const PeepFlowLine *flow = peep_flow_line(line);
        char clean[MAX_LINE];
        int next = depth[line];
        int s;

        if (info == NULL || flow == NULL || info->kind == PEEP_LINE_OPAQUE)
            return 0;
        strip_peep_comment_copy(clean, lines[line]);
        if (info->kind == PEEP_LINE_INSTRUCTION) {
            if (strcmp(clean, "pop ix") == 0) {
                if (next != 0 || line + 1 >= end || !eq(line + 1, "ret"))
                    return 0;
            } else if (strcmp(clean, "ld sp,ix") == 0) {
                if (next != 0)
                    return 0;
            } else if (strstr(clean, "ix") != NULL) {
                char reg;
                int offset;

                if (!param_frame_parse_load(line, &reg, &offset))
                    return 0;
            } else if (strncmp(clean, "push ", 5) == 0) {
                next += 2;
            } else if (strncmp(clean, "pop ", 4) == 0) {
                next -= 2;
            } else if (strcmp(clean, "inc sp") == 0) {
                next -= 1;
            } else if (strcmp(clean, "dec sp") == 0) {
                next += 1;
            } else if (strcmp(clean, "ex (sp),hl") == 0) {
                ;
            } else if (strstr(clean, "sp") != NULL) {
                return 0;
            } else if (strncmp(clean, "ret", 3) == 0) {
                if (next != 0 || line - 1 < body || !eq(line - 1, "pop ix"))
                    return 0;
            }
            if (next < 0)
                return 0;
            if (flow->successor_count == 0 && strncmp(clean, "ret", 3) != 0)
                return 0;
        }
        for (s = 0; s < flow->successor_count; ++s) {
            int target = flow->successors[s];

            if (target < body || target >= end)
                return 0;
            if (depth[target] < 0) {
                depth[target] = next;
                queue[tail++] = target;
            } else if (depth[target] != next) {
                return 0;
            }
        }
    }
    return 1;
}

static int param_frame_in_loop(int body, int end, int line)
{
    int j;

    for (j = line; j < end; ++j) {
        const PeepFlowLine *flow = peep_flow_line(j);
        int s;

        if (flow == NULL)
            return 1;
        for (s = 0; s < flow->successor_count; ++s)
            if (flow->successors[s] >= body && flow->successors[s] <= line)
                return 1;
    }
    return 0;
}

/* A compiler-owned leaf returning its first word argument can restore the
 * caller's stack with POP/PUSH rather than build an IX frame. BC is an ABI
 * scratch pair; all other registers and flags keep their original effects.
 * Restrict the body to straight-line, stack-independent instructions and
 * require the sole argument read immediately before the return conversion. */
static int pass_leaf_return_argument_without_frame(void)
{
    int i,changed=0;
    for(i=0;i+7<nlines;++i) {
        int start,end,k,load=-1,epilogue=-1,safe=1,owned=0;
        if(!eq(i,"push ix") || !eq(i+1,"ld ix,0") || !eq(i+2,"add ix,sp"))continue;
        find_function_bounds_any(i,&start,&end);
        for(k=start;k<end;++k)if(strstr(lines[k],"@dcc.frame-cacheable"))owned=1;
        if(!owned || peep_register_claimed_in_range(PEEP_REG_BC,start,end))continue;
        for(k=i+3;k<end;++k) {
            const PeepLineInfo *info=peep_line_info(k);
            if(eq(k,"ld l,(ix+4)") && eq(k+1,"ld h,(ix+5)")) {load=k;break;}
            if(!info || (info->kind!=PEEP_LINE_COMMENT && info->kind!=PEEP_LINE_BLANK &&
               (info->kind!=PEEP_LINE_INSTRUCTION || info->effects.unknown || info->effects.control_flow ||
                ((info->effects.reads|info->effects.writes)&(PEEP_REG_SP|PEEP_REG_IX))))) {safe=0;break;}
        }
        if(!safe || load<0)continue;
        epilogue=load+2;
        if(eq(epilogue,"ld h,0"))++epilogue;
        if(epilogue+1>=end || !eq(epilogue,"pop ix") || !eq(epilogue+1,"ret"))continue;
        for(k=epilogue+2;k<end;++k) {
            const PeepLineInfo *info=peep_line_info(k);
            if(!info || (info->kind!=PEEP_LINE_COMMENT && info->kind!=PEEP_LINE_BLANK && !eq(k,"end")))safe=0;
        }
        if(!safe)continue;
        delete_n(epilogue,1);
        replace1_tagged(load,"pop bc","leaf_return_argument");
        replace1(load+1,"pop hl");
        insert_line(load+2,"push hl");insert_line(load+3,"push bc");
        delete_n(i,3);
        changed=1;
    }
    return changed;
}

/* Inline a small compiler-owned conditional counter update only at loop
 * calls. Preserve BC's cleanup-pop value, HL/A/flags and all other register
 * effects exactly; the sole parameter is read once and never escapes. */
static int pass_inline_loop_counter_guard(void)
{
    static int sequence;
    int i,changed=0;
    for(i=0;i+2<nlines;++i) {
        char clean[MAX_LINE],symbol[128],counter[128],expected[MAX_LINE],label[128];
        int entry,start,end,k,n=0,body[13],owned=0,void_result=0,safe=1,caller_start,caller_end;
        const PeepLineInfo *call;
        if(!eq(i,"push hl") || !eq(i+2,"pop bc"))continue;
        call=peep_line_info(i+1);
        if(!call || call->opcode!=PEEP_OPCODE_CALL)continue;
        strip_peep_comment_copy(clean,lines[i+1]);
        if(strncmp(clean,"call ",5) || strlen(clean+5)>=sizeof(symbol))continue;
        strcpy(symbol,clean+5);
        entry=find_label_line_in_range(symbol,0,nlines);
        if(entry<0)continue;
        find_function_bounds_any(entry,&start,&end);
        for(k=start;k<end;++k) {
            const PeepLineInfo *info=peep_line_info(k);
            if(strstr(lines[k],"@dcc.frame-cacheable"))owned=1;
            if(strstr(lines[k],"@dcc.return-void"))void_result=1;
            if(strstr(lines[k],"@dcc.volatile-parameter"))safe=0;
            if(k>entry && strstr(lines[k],"@dcc.lto end "))break;
            if(k<=entry || !info || info->kind==PEEP_LINE_COMMENT || info->kind==PEEP_LINE_BLANK)continue;
            if(n>=13 || info->kind!=PEEP_LINE_INSTRUCTION) {safe=0;break;}
            body[n++]=k;
        }
        if(!safe || !owned || !void_result || n!=13 ||
           !eq(body[0],"ld hl,2") || !eq(body[1],"add hl,sp") ||
           !eq(body[2],"ld a,(hl)") || !eq(body[3],"inc hl") ||
           !eq(body[4],"ld h,(hl)") || !eq(body[5],"ld l,a") ||
           !eq(body[6],"ld a,h") || !eq(body[7],"or l") ||
           (!eq(body[8],"ret nz") && !eq(body[8],"ret z")) ||
           !peep_parse_ld_hl_paren_sym(lines[body[9]],counter) ||
           !eq(body[10],"inc hl") || !eq(body[12],"ret"))continue;
        sprintf(expected,"ld (%s),hl",counter);
        if(!eq(body[11],expected))continue;
        find_function_bounds_any(i,&caller_start,&caller_end);
        if(!param_frame_in_loop(caller_start,caller_end,i))continue;
        do {sprintf(label,"LCG%d",sequence++);} while(find_label_line_in_range(label,0,nlines)>=0);
        sprintf(expected,"jp %s,%s",eq(body[8],"ret nz")?"nz":"z",label);
        replace1_tagged(i,"ld b,h","inline_loop_counter_guard");
        replace1(i+1,"ld c,l");replace1(i+2,"ld a,h");
        insert_line(i+3,"or l");insert_line(i+4,expected);
        sprintf(expected,"ld hl,(%s)",counter);insert_line(i+5,expected);
        insert_line(i+6,"inc hl");
        sprintf(expected,"ld (%s),hl",counter);insert_line(i+7,expected);
        strcat(label,":");insert_line(i+8,label);
        changed=1;i+=8;
    }
    return changed;
}

static int pass_elim_param_only_ix_frame(void)
{
    static int depth[MAX_LINES];
    int i;
    int changed = 0;

    for (i = 0; i + 4 < nlines; i++) {
        int end, body = i + 3;
        int j, k;
        struct ParamFrameLoad loads[MAX_PARAM_FRAME_LOADS];
        int load_count = 0;
        int saved_tstates = 58, saved_bytes = 8;
        int added_tstates = 0, added_bytes = 0;
        int ok = 1;

        if (!eq(i, "push ix") || !eq(i + 1, "ld ix,0") || !eq(i + 2, "add ix,sp"))
            continue;
        end = nlines;
        for (j = body; j < nlines; j++) {
            if (strncmp(lines[j], "public ", 7) == 0 || is_global_asm_label_line(j)) {
                end = j;
                break;
            }
        }
        if (!param_frame_depths(body, end, depth))
            continue;

        for (j = body; j < end && ok; j++) {
            struct ParamFrameLoad *load;
            char reg, reg2;
            int offset, offset2;

            if (eq(j, "ld sp,ix")) {
                saved_tstates += 10;
                saved_bytes += 2;
                continue;
            }
            if (!param_frame_parse_load(j, &reg, &offset))
                continue;
            if (depth[j] < 0 || load_count >= MAX_PARAM_FRAME_LOADS ||
                param_frame_in_loop(body, end, j)) {
                ok = 0;
                break;
            }
            load = &loads[load_count++];
            load->line = j;
            load->low = reg;
            load->high = 0;
            load->sp_offset = depth[j] + offset - 2;
            load->via_a = 0;
            if (j + 1 < end && param_frame_parse_load(j + 1, &reg2, &offset2) &&
                offset2 == offset + 1 && depth[j + 1] == depth[j] &&
                ((reg == 'l' && reg2 == 'h') || (reg == 'e' && reg2 == 'd') ||
                 (reg == 'c' && reg2 == 'b'))) {
                load->count = 2;
                load->high = reg2;
                if (reg == 'l') {
                    if (peep_registers_dead_after(j + 1, PEEP_REG_A))
                        load->via_a = 1;
                    else if (!peep_registers_dead_after(j + 1, PEEP_REG_DE))
                        ok = 0;
                } else if (!peep_registers_dead_after(j + 1, PEEP_REG_HL)) {
                    ok = 0;
                }
                if (!peep_flags_dead_after(j + 1, PEEP_FLAG_C))
                    ok = 0;
                added_tstates += 7;
                added_bytes += 2;
                j++;
            } else {
                unsigned clobbered = PEEP_REG_HL & ~param_frame_register_bit(reg);

                load->count = 1;
                if (!peep_registers_dead_after(j, clobbered) ||
                    !peep_flags_dead_after(j, PEEP_FLAG_C))
                    ok = 0;
                added_tstates += 9;
                added_bytes += 2;
            }
        }
        if (!ok || load_count == 0 ||
            added_tstates >= saved_tstates || added_bytes > saved_bytes)
            continue;

        /* Rewrite from the bottom so earlier line indexes stay valid. */
        for (j = end - 1; j >= body; j--) {
            if (eq(j, "pop ix") || eq(j, "ld sp,ix")) {
                delete_n(j, 1);
                continue;
            }
            for (k = 0; k < load_count; k++)
                if (loads[k].line == j)
                    break;
            if (k == load_count)
                continue;
            {
                struct ParamFrameLoad *load = &loads[k];
                char text[64];
                int at = j;

                delete_n(j, load->count);
                sprintf(text, "ld hl,%d", load->sp_offset);
                insert_line_tagged(at++, text, "param_frame");
                insert_line(at++, "add hl,sp");
                if (load->count == 1) {
                    sprintf(text, "ld %c,(hl)", load->low);
                    insert_line(at++, text);
                } else if (load->via_a) {
                    insert_line(at++, "ld a,(hl)");
                    insert_line(at++, "inc hl");
                    insert_line(at++, "ld h,(hl)");
                    insert_line(at++, "ld l,a");
                } else if (load->low == 'l') {
                    insert_line(at++, "ld e,(hl)");
                    insert_line(at++, "inc hl");
                    insert_line(at++, "ld d,(hl)");
                    insert_line(at++, "ex de,hl");
                } else {
                    sprintf(text, "ld %c,(hl)", load->low);
                    insert_line(at++, text);
                    insert_line(at++, "inc hl");
                    sprintf(text, "ld %c,(hl)", load->high);
                    insert_line(at++, text);
                }
            }
        }
        delete_n(i, 3);
        changed = 1;
        i--;
    }
    return changed;
}

static int pass_byte_minmax_patterns(void)
{
    int i;
    int changed;
    int imm;
    char off[32];
    char newline[160];

    changed = 0;

    for (i = 0; i + 11 < nlines; ++i) {
        /*
         * Unsigned byte local/parameter compare against small constant:
         *
         *   ld hl,N
         *   push hl
         *   ld l,(ix+K)
         *   ld h,0
         *   ex de,hl
         *   pop hl
         *   or a
         *   sbc hl,de
         *   jp cc,L
         *
         * The subtraction is N - byte. For z/nz that is equivalent to:
         *
         *   ld a,(ix+K)
         *   cp N
         *   jp cc,L
         *
         * c (N < byte) is byte >= N+1, so "cp N+1 / jp nc", and nc (byte <= N)
         * is "cp N+1 / jp c". With N = 255 there is no N+1; keep the original.
         */
        if (peep_parse_ld_hl_0_to_255(lines[i], &imm) &&
            eq(i + 1, "push hl") &&
            peep_parse_ld_l_ix(lines[i + 2], off) &&
            eq(i + 3, "ld h,0") &&
            eq(i + 4, "ex de,hl") &&
            eq(i + 5, "pop hl") &&
            eq(i + 6, "or a") &&
            eq(i + 7, "sbc hl,de") &&
            (strncmp(lines[i + 8], "jp z,", 5) == 0 ||
             strncmp(lines[i + 8], "jp nz,", 6) == 0 ||
             (imm < 255 &&
              (strncmp(lines[i + 8], "jp c,", 5) == 0 ||
               strncmp(lines[i + 8], "jp nc,", 6) == 0)))) {
            char jump[160];
            int carry_test = 1;

            if (strncmp(lines[i + 8], "jp c,", 5) == 0)
                sprintf(jump, "jp nc,%s", lines[i + 8] + 5);
            else if (strncmp(lines[i + 8], "jp nc,", 6) == 0)
                sprintf(jump, "jp c,%s", lines[i + 8] + 6);
            else {
                strcpy(jump, lines[i + 8]);
                carry_test = 0;
            }
            if (carry_test)
                ++imm;
            sprintf(newline, "ld a,(ix%s)", off);
            replace1_tagged(i, newline, "byte_const_cmp");
            sprintf(newline, "cp %d", imm);
            replace1(i + 1, newline);
            replace1(i + 2, jump);
            delete_n(i + 3, 6);
            changed = 1;
            if (i > 0) --i;
            continue;
        }

        /*
         * Same compare, but the constant is in DE because push_lde_pop
         * has already folded a push/pop pair:
         *
         *   ld l,(ix+K)
         *   ld h,0
         *   ld de,N
         *   or a
         *   sbc hl,de
         *   jp cc,L
         */
        if (peep_parse_ld_l_ix(lines[i], off) &&
            eq(i + 1, "ld h,0") &&
            peep_parse_ld_de_0_to_255(lines[i + 2], &imm) &&
            eq(i + 3, "or a") &&
            eq(i + 4, "sbc hl,de") &&
            (strncmp(lines[i + 5], "jp z,", 5) == 0 ||
             strncmp(lines[i + 5], "jp nz,", 6) == 0 ||
             strncmp(lines[i + 5], "jp c,", 5) == 0 ||
             strncmp(lines[i + 5], "jp nc,", 6) == 0)) {
            sprintf(newline, "ld a,(ix%s)", off);
            replace1_tagged(i, newline, "byte_de_cmp");
            sprintf(newline, "cp %d", imm);
            replace1(i + 1, newline);
            replace1(i + 2, lines[i + 5]);
            delete_n(i + 3, 3);
            changed = 1;
            if (i > 0) --i;
            continue;
        }

        /*
         * Byte local/parameter compare:
         *
         *   ld l,(ix+A)
         *   ld h,0
         *   push hl
         *   ld l,(ix+B)
         *   ld h,0
         *   ex de,hl
         *   pop hl
         *   or a
         *   sbc hl,de
         *   jp cc,L
         *
         * becomes:
         *   ld a,(ix+A)
         *   cp (ix+B)
         *   jp cc,L
         */
        {
            char off2[32];
            if (peep_parse_ld_l_ix(lines[i], off) &&
                eq(i + 1, "ld h,0") &&
                eq(i + 2, "push hl") &&
                peep_parse_ld_l_ix(lines[i + 3], off2) &&
                eq(i + 4, "ld h,0") &&
                eq(i + 5, "ex de,hl") &&
                eq(i + 6, "pop hl") &&
                eq(i + 7, "or a") &&
                eq(i + 8, "sbc hl,de") &&
                (strncmp(lines[i + 9], "jp z,", 5) == 0 ||
                 strncmp(lines[i + 9], "jp nz,", 6) == 0 ||
                 strncmp(lines[i + 9], "jp c,", 5) == 0 ||
                 strncmp(lines[i + 9], "jp nc,", 6) == 0)) {
                sprintf(newline, "ld a,(ix%s)", off);
                replace1_tagged(i, newline, "byte_ix_cmp");
                sprintf(newline, "cp (ix%s)", off2);
                replace1(i + 1, newline);
                replace1(i + 2, lines[i + 9]);
                delete_n(i + 3, 7);
                changed = 1;
                if (i > 0) --i;
                continue;
            }
        }

        /*
         * Byte "(x & 1)" branch:
         *
         *   ld l,(ix+K)
         *   ld h,0
         *   ld de,1
         *   ld a,h
         *   and d
         *   ld h,a
         *   ld a,l
         *   and e
         *   ld l,a
         *   ld a,h
         *   or l
         *   jp z/nz,L
         */
        if (peep_parse_ld_l_ix(lines[i], off) &&
            eq(i + 1, "ld h,0") &&
            peep_parse_ld_de_0_to_255(lines[i + 2], &imm) &&
            imm == 1 &&
            eq(i + 3, "ld a,h") &&
            eq(i + 4, "and d") &&
            eq(i + 5, "ld h,a") &&
            eq(i + 6, "ld a,l") &&
            eq(i + 7, "and e") &&
            eq(i + 8, "ld l,a") &&
            eq(i + 9, "ld a,h") &&
            eq(i + 10, "or l") &&
            (strncmp(lines[i + 11], "jp z,", 5) == 0 ||
             strncmp(lines[i + 11], "jp nz,", 6) == 0)) {
            sprintf(newline, "ld a,(ix%s)", off);
            replace1_tagged(i, newline, "byte_and1_bool");
            replace1(i + 1, "and 1");
            replace1(i + 2, lines[i + 11]);
            delete_n(i + 3, 9);
            changed = 1;
            if (i > 0) --i;
            continue;
        }
    }

    return changed;
}






static int pass_dead_hl_load_before_ldhl(void)
{
    int i;
    int changed;
    char off[32], off2[32];
    char imm[128];

    changed = 0;

    for (i = 0; i + 2 < nlines; ++i) {
        if (peep_parse_ld_l_ix(lines[i], off) &&
            (eq(i + 1, "ld h,0") || peep_parse_ld_h_ix(lines[i + 1], off2)) &&
            parse_ld_hl_imm(lines[i + 2], imm, sizeof(imm))) {
            delete_n(i, 2);
            changed = 1;
            if (i > 0) --i;
        }
    }

    return changed;
}

/* Names the compiler listed with ";@dcc.MARKER NAME" lines, sorted. They are
 * collected once: passes never add or remove such a line. */
typedef struct PeepNameSet {
    const char *marker;
    const char **names;
    int count;
} PeepNameSet;

/* These take arguments in HL, DE and BC instead of on the stack. */
static PeepNameSet fastcall_names = { ";@dcc.fastcall ", NULL, 0 };
static PeepNameSet volatile_names = { ";@dcc.volatile-global ", NULL, 0 };

static int compare_names(const void *a, const void *b)
{
    return strcmp(*(const char *const *)a, *(const char *const *)b);
}

static void collect_names(PeepNameSet *set)
{
    const size_t marker_len = strlen(set->marker);
    int i;

    for (i = 0; i < nlines; ++i)
        if (!strncmp(lines[i], set->marker, marker_len))
            ++set->count;
    if (set->count == 0)
        return;
    set->names = (const char **)malloc((size_t)set->count * sizeof(*set->names));
    if (set->names == NULL) {
        fprintf(stderr, "out of memory\n");
        exit(1);
    }
    set->count = 0;
    for (i = 0; i < nlines; ++i)
        if (!strncmp(lines[i], set->marker, marker_len))
            set->names[set->count++] = xstrdup2(lines[i] + marker_len);
    qsort(set->names, (size_t)set->count, sizeof(*set->names), compare_names);
}

static int name_is_listed(const PeepNameSet *set, const char *name)
{
    return set->count > 0 &&
           bsearch(&name, set->names, (size_t)set->count, sizeof(*set->names),
                   compare_names) != NULL;
}

int peep_symbol_is_volatile(const char *operand)
{
    char name[MAX_LINE];
    size_t length;

    operand += operand[0] == '(';
    length = strcspn(operand, "+-) ");
    if (length >= sizeof(name))
        return 1;
    memcpy(name, operand, length);
    name[length] = 0;
    return name_is_listed(&volatile_names, name);
}

int peep_call_uses_stack_args_only(const char *s)
{
    char tmp[MAX_LINE];
    const char *name;

    strip_peep_comment_copy(tmp, s);
    if (strncmp(tmp, "call ", 5) != 0)
        return 0;

    name = tmp + 5;
    if (strncmp(name, "__", 2) == 0) {
        return strcmp(name, "__scmp") == 0 ||
               strcmp(name, "__ncmp") == 0 ||
               strcmp(name, "__mset") == 0;
    }

    return name[0] == '_' && !name_is_listed(&fastcall_names, name);
}

/* Stack-argument C calls end the lifetime of caller-clobbered registers.
 * Shared liveness deliberately treats opaque calls as reading every register.
 * Refine that proof for cache rewrites using the existing call ABI classifier,
 * following every CFG successor and preserving explicit register reads. */
/* A call of the runtime entry `name`, not of a function of the program that has
 * its name (`_pchr` is `__pchr` here too). */
static int peep_calls_runtime(int at, const char *name)
{
    return eq(at, name) && !name_is_listed(&fastcall_names, name + 5);
}

/* The entries of the runtime that do not read B or C, without the two
 * underscores, sorted. Whether they keep BC is not said. An entry that is
 * missing here costs speed. These read BC: __bdosf, __bhlf, __bhf, __msf,
 * __mcf, __ncf, __cmpf, __mhf, __m1s, __m1u, __m1q, __m1mu and __m88u. */
static const char *const bc_free_entries[] = {
    "asfl", "caa", "can", "cct", "cdg", "cgr", "chf", "clo", "conout",
    "cpr", "cpu", "csp", "ctl", "ctu", "cup", "cxd", "d10u", "divs", "divu", "fabs",
    "faf", "fdf", "fdiv", "feqf", "ffi", "ffl", "ffu", "fful", "fgef", "fgetc",
    "fgtf", "fif", "finf", "flef", "flf", "fltf", "fmadd", "fmaf", "fmf", "fnan",
    "fnef", "fpc", "fps", "frcoal", "fsf", "fsgn", "fuf", "fulf", "fzro", "gchr",
    "getc", "gtch", "icf", "kbht", "lcnv", "lds", "ldu", "les", "leu", "lgs", "lgu",
    "lks", "lku", "lms", "lmu", "lmul", "ltim", "lts", "ltu", "mcmp", "mcpy", "mlh",
    "mmov", "mods", "modu", "mset", "mulu", "ncat", "ncmp", "ncpy", "pchr", "pfehx",
    "pfeoc", "putc", "q2u", "rcf", "real", "scat", "scf", "schr", "scmp", "scol",
    "scpy", "scsp", "sdivmod", "sdup", "sicm", "slen", "slf", "smf", "spbr", "ssf",
    "sspn", "sstr", "stok", "stol", "stou", "tmcv", "udivmod",
};

static int peep_call_ignores_bc(int at)
{
    char call[MAX_LINE];
    int low = 0;
    int high = (int)(sizeof(bc_free_entries) / sizeof(*bc_free_entries)) - 1;

    strip_peep_comment_copy(call, lines[at]);
    if (strncmp(call, "call __", 7) != 0 || name_is_listed(&fastcall_names, call + 5))
        return 0;
    while (low <= high) {
        int middle = (low + high) / 2;
        int order = strcmp(call + 7, bc_free_entries[middle]);

        if (order == 0)
            return 1;
        if (order < 0)
            high = middle - 1;
        else
            low = middle + 1;
    }
    return 0;
}

/* What the instruction at a line reads and writes: registers in the low 16
 * bits, flags in the high 16. Returns 1 if that is not known. */
static int peep_value_effects(int at, const PeepLineInfo *info,
                              unsigned *reads, unsigned *writes)
{
    unsigned flag_reads = info->effects.flags_read;
    unsigned flag_writes = info->effects.flags_written;
    unsigned register_reads = info->effects.reads;
    unsigned register_writes = info->effects.writes;
    int unknown = info->effects.unknown;
    char condition[16], target[128];

    /* Refine common opaque instructions only for this cache proof. */
    if (!strcmp(info->mnemonic, "bit")) {
        register_reads = info->right.registers;
        register_writes = flag_reads = 0;
        flag_writes = PEEP_FLAG_Z | PEEP_FLAG_S | PEEP_FLAG_PV;
        unknown = 0;
    } else if (eq(at, "rlca") || eq(at, "rrca") ||
               eq(at, "rla") || eq(at, "rra")) {
        register_reads = register_writes = PEEP_REG_A;
        flag_reads = eq(at, "rla") || eq(at, "rra") ? PEEP_FLAG_C : 0;
        flag_writes = PEEP_FLAG_C;
        unknown = 0;
    } else if (eq(at, "ex (sp),hl")) {
        register_reads = PEEP_REG_HL | PEEP_REG_SP;
        register_writes = PEEP_REG_HL;
        flag_reads = flag_writes = 0;
        unknown = 0;
    } else if (peep_calls_runtime(at, "call __smf")) {
        /* Fast strcmp reads DE/HL and preserves BC. */
        register_reads = PEEP_REG_DE | PEEP_REG_HL;
        register_writes = register_reads | PEEP_REG_A;
        flag_reads = 0;
        flag_writes = PEEP_FLAG_C | PEEP_FLAG_Z |
                      PEEP_FLAG_S | PEEP_FLAG_PV;
        unknown = 0;
    } else if (peep_calls_runtime(at, "call __scf")) {
        /* Fast strcpy reads DE/HL and keeps the result in BC. */
        register_reads = PEEP_REG_DE | PEEP_REG_HL;
        register_writes = register_reads | PEEP_REG_A | PEEP_REG_BC;
        flag_reads = 0;
        flag_writes = PEEP_FLAG_C | PEEP_FLAG_Z |
                      PEEP_FLAG_S | PEEP_FLAG_PV;
        unknown = 0;
    } else if (peep_calls_runtime(at, "call __mulu")) {
        /* Multiply takes DE/HL and saves/restores BC and AF. */
        register_reads = register_writes = PEEP_REG_DE | PEEP_REG_HL;
        flag_reads = flag_writes = 0;
        unknown = 0;
    } else if (peep_calls_runtime(at, "call __sdivmod") || peep_calls_runtime(at, "call __mods")) {
        /* Division takes DE/HL, preserves BC and clobbers AF. */
        register_reads = PEEP_REG_DE | PEEP_REG_HL;
        register_writes = register_reads | PEEP_REG_A;
        flag_reads = 0;
        flag_writes = PEEP_FLAG_C | PEEP_FLAG_Z |
                      PEEP_FLAG_S | PEEP_FLAG_PV;
        unknown = 0;
    }

    /* The shared effects conservatively read all flags at a jump.
     * A zero/sign/parity branch does not consume carry. */
    if (peep_parse_any_cond_jump(lines[at], condition, target) &&
        (!strcmp(condition, "z") || !strcmp(condition, "nz") ||
         !strcmp(condition, "m") || !strcmp(condition, "p") ||
         !strcmp(condition, "pe") || !strcmp(condition, "po")))
        flag_reads &= ~PEEP_FLAG_C;
    *reads = register_reads | (flag_reads << 16);
    *writes = register_writes | (flag_writes << 16);
    return unknown;
}

/* Solve which registers (low 16 bits) and flags (high 16 bits) each line of a
 * function needs on entry, by one backward data flow. */
static void solve_values_live(int start, int end, unsigned *live)
{
    enum { ORDINARY, EXCHANGE, FIXED };
    unsigned return_clobbers = PEEP_REG_A | PEEP_REG_BC |
        ((PEEP_FLAG_C | PEEP_FLAG_Z | PEEP_FLAG_S | PEEP_FLAG_PV) << 16);
    unsigned *reads = malloc((size_t)(end - start) * sizeof(*reads));
    unsigned *writes = malloc((size_t)(end - start) * sizeof(*writes));
    unsigned char *kind = calloc((size_t)(end - start), 1);
    int returns_known = 0;
    int opaque = reads == NULL || writes == NULL || kind == NULL;
    int at, changed;

    for (at = start; at < end; ++at) {
        live[at] = 0;
        if (strcmp(lines[at], "; dcc user asm begin") == 0)
            opaque = 1;
        if (!returns_known && strstr(lines[at], "@dcc.return-")) {
            returns_known = 1;
            if (strstr(lines[at], "@dcc.return-void"))
                return_clobbers |= PEEP_REG_DE | PEEP_REG_HL;
            else if (strstr(lines[at], "@dcc.return-word"))
                return_clobbers |= PEEP_REG_DE;
            else
                returns_known = 0;
        }
    }
    for (at = start; at < end; ++at) {
        const PeepLineInfo *info = opaque ? NULL : peep_line_info(at);

        if (info == NULL) {
            live[at] = ~0u;
            if (!opaque)
                kind[at - start] = FIXED;
            continue;
        }
        /* __real and __pchr are the stack-argument entries of realloc and
         * putchar. */
        if (peep_call_uses_stack_args_only(lines[at]) ||
            peep_calls_runtime(at, "call __real") || peep_calls_runtime(at, "call __pchr")) {
            kind[at - start] = FIXED;
        } else if (eq(at, "ret")) {
            /* C returns expose DE:HL, a word return only HL. A, BC and flags
             * are caller-clobbered. */
            kind[at - start] = FIXED;
            live[at] = ~return_clobbers;
        } else if (eq(at, "ex de,hl")) {
            kind[at - start] = EXCHANGE;
        } else if (peep_value_effects(at, info, &reads[at - start], &writes[at - start])) {
            kind[at - start] = FIXED;
            live[at] = ~0u;
        }
    }
    do {
        changed = 0;
        for (at = end - 1; !opaque && at >= start; --at) {
            const PeepFlowLine *flow = peep_flow_line(at);
            unsigned out = flow->successor_count && !flow->leaves ? 0 : ~0u;
            int successor;

            if (kind[at - start] == FIXED)
                continue;
            for (successor = 0; successor < flow->successor_count; ++successor) {
                int next = flow->successors[successor];

                out |= next < start || next >= end ? ~0u : live[next];
            }
            if (kind[at - start] == EXCHANGE) {
                unsigned in = out & ~(PEEP_REG_DE | PEEP_REG_HL);

                if (out & PEEP_REG_D) in |= PEEP_REG_H;
                if (out & PEEP_REG_E) in |= PEEP_REG_L;
                if (out & PEEP_REG_H) in |= PEEP_REG_D;
                if (out & PEEP_REG_L) in |= PEEP_REG_E;
                out = in;
            } else {
                out = reads[at - start] | (out & ~writes[at - start]);
            }
            if (out != live[at]) {
                live[at] = out;
                changed = 1;
            }
        }
    } while (changed);
    free(kind);
    free(writes);
    free(reads);
}

/* Whether nothing reads these registers and flags after `line` before they are
 * written, on any path. The answers for a function are kept until an edit. */
int peep_values_dead_after(int line, unsigned registers, unsigned flags)
{
    static unsigned *live;
    static unsigned char *solved;
    static int capacity;
    static unsigned long version;
    int func_start, func_end;

    if (peep_registers_dead_after(line, registers) &&
        peep_flags_dead_after(line, flags))
        return 1;
    find_function_bounds_any(line, &func_start, &func_end);
    if (line + 1 >= func_end)
        return 0;
    if (capacity < nlines) {
        free(live);
        free(solved);
        live = malloc((size_t)nlines * sizeof(*live));
        solved = malloc((size_t)nlines);
        capacity = live && solved ? nlines : 0;
        version = peep_context.program_version - 1;
        if (capacity == 0)
            return 0;
    }
    if (version != peep_context.program_version) {
        memset(solved, 0, (size_t)nlines);
        version = peep_context.program_version;
    }
    if (!solved[func_start]) {
        solve_values_live(func_start, func_end, live);
        solved[func_start] = 1;
    }
    return !(live[line + 1] & (registers | (flags << 16)));
}

/* The lines of the file after which an instruction may read B or C: what
 * peep_values_dead_after() answers for one line, by one backward data flow, for
 * a pass that asks at many lines. NULL without memory. */
static unsigned char *peep_bc_live_after(void)
{
    unsigned char *live = calloc((size_t)nlines + 1, 1);
    int start = 0;
    int line;

    if (live == NULL)
        return NULL;
    while (start < nlines) {
        int func_start, func_end;
        int at, changed;

        find_function_bounds_any(start, &func_start, &func_end);
        if (func_start > start || func_end <= start ||
            mask_range_is_user_asm(func_start, func_end)) {
            /* Not a function: nothing is known. */
            int end = func_end > start ? func_end : start + 1;

            memset(live + start, 1, (size_t)(end - start));
            start = end;
            continue;
        }
        do {
            changed = 0;
            for (at = func_end - 1; at >= start; --at) {
                const PeepLineInfo *info = peep_line_info(at);
                const PeepFlowLine *flow = peep_flow_line(at);
                unsigned reads, writes;
                unsigned out = 0;
                int successor;

                if (live[at] == 3)
                    continue;
                if (info == NULL || flow == NULL) {
                    out = 3;
                } else if (peep_call_uses_stack_args_only(lines[at]) ||
                           peep_calls_runtime(at, "call __real") ||
                           peep_calls_runtime(at, "call __pchr") ||
                           eq(at, "ret")) {
                    continue;
                } else {
                    if (flow->successor_count == 0 || flow->leaves)
                        out = 3;
                    for (successor = 0; successor < flow->successor_count; ++successor) {
                        int next = flow->successors[successor];

                        out |= next < start || next >= func_end ? 3u : live[next];
                    }
                    if (eq(at, "ex de,hl") || peep_call_ignores_bc(at)) {
                        /* passes B and C on */
                    } else if (!strcmp(info->mnemonic, "djnz")) {
                        out |= 1;
                    } else if (peep_value_effects(at, info, &reads, &writes)) {
                        out = 3;
                    } else {
                        out &= ~(((writes & PEEP_REG_B) != 0 ? 1u : 0u) |
                                 ((writes & PEEP_REG_C) != 0 ? 2u : 0u));
                        out |= ((reads & PEEP_REG_B) != 0 ? 1u : 0u) |
                               ((reads & PEEP_REG_C) != 0 ? 2u : 0u);
                    }
                }
                if ((out | live[at]) != live[at]) {
                    live[at] |= (unsigned char)out;
                    changed = 1;
                }
            }
        } while (changed);
        start = func_end;
    }
    for (line = 0; line < nlines; ++line)
        live[line] = live[line + 1] != 0 &&
                     !peep_registers_dead_after(line, PEEP_REG_BC);
    return live;
}

static int peep_call_uses_long_stack_args(const char *s)
{
    char tmp[MAX_LINE];
    const char *name;

    strip_peep_comment_copy(tmp, s);
    if (strncmp(tmp, "call ", 5) != 0)
        return 0;

    name = tmp + 5;
    if (strncmp(name, "__", 2) == 0) {
        return strcmp(name, "__lts") == 0 ||
               strcmp(name, "__les") == 0 ||
               strcmp(name, "__lgs") == 0 ||
               strcmp(name, "__lks") == 0 ||
               strcmp(name, "__lds") == 0 ||
               strcmp(name, "__ltu") == 0 ||
               strcmp(name, "__lmu") == 0 ||
               strcmp(name, "__lms") == 0 ||
               strcmp(name, "__fgt") == 0 ||
               strcmp(name, "__fadd") == 0;
    }

    return name[0] == '_';
}

/*
 * A common by-reference load used as an immediate stack argument:
 *
 *   ld e,(hl)
 *   inc hl
 *   ld d,(hl)
 *   ex de,hl
 *   push hl
 *   call _func
 *
 * The loaded word is already in DE.  For ordinary stack-argument calls the
 * transient HL/DE register values are not part of the call ABI, so push DE
 * directly and avoid the exchange.  Do not apply to register-ABI helpers.
 */
static int pass_word_load_push_de_call(void)
{
    int i;
    int changed = 0;

    for (i = 0; i + 5 < nlines; ++i) {
        if (!eq(i,     "ld e,(hl)")) continue;
        if (!eq(i + 1, "inc hl")) continue;
        if (!eq(i + 2, "ld d,(hl)")) continue;
        if (!eq(i + 3, "ex de,hl")) continue;
        if (!eq(i + 4, "push hl")) continue;
        if (!peep_call_uses_stack_args_only(lines[i + 5])) continue;

        replace1_tagged(i + 3, "push de", "word_load_push_de_call");
        delete_n(i + 4, 1);
        changed = 1;
        if (i > 0) --i;
    }

    return changed;
}

/*
 * MIR-shape counterpart of pass_word_load_push_de_call just above. The MIR
 * backend loads the same by-reference word through hl/a rather than
 * directly into de - hl is still the source pointer when the low byte is
 * read, and there's no "ld l,(hl)" that wouldn't clobber that pointer
 * before the high byte's read, so it stages the low byte through a first:
 *
 *   ld a,(hl)
 *   inc hl
 *   ld h,(hl)
 *   ld l,a
 *   push hl
 *   call _func
 *
 * de doesn't have that problem - it's a different register pair than the
 * source pointer hl, so both bytes can load into it directly with no
 * scratch needed, one instruction shorter overall. Same precondition as
 * the pass above and for the same reason: only safe when de's transient
 * value isn't part of the call's own ABI. */
static int pass_word_load_push_de_call_mir(void)
{
    int i;
    int changed = 0;
    int call_line;

    for (i = 0; i + 5 < nlines; ++i) {
        if (!eq(i,     "ld a,(hl)")) continue;
        if (!eq(i + 1, "inc hl")) continue;
        if (!eq(i + 2, "ld h,(hl)")) continue;
        if (!eq(i + 3, "ld l,a")) continue;
        if (!eq(i + 4, "push hl")) continue;

        /* The call may be preceded by an extrn declaration for its own
         * first reference, same as pass_long_load_push_no_ex_call handles
         * elsewhere in this file. */
        call_line = i + 5;
        if (call_line < nlines && strncmp(lines[call_line], "extrn ", 6) == 0)
            call_line++;
        if (call_line >= nlines ||
            !peep_call_uses_stack_args_only(lines[call_line]))
            continue;
        {
            char call_text[MAX_LINE];
            const char *callee;

            strip_peep_comment_copy(call_text, lines[call_line]);
            callee = strncmp(call_text, "call ", 5) == 0
                ? call_text + 5 : "";
            if (!strcmp(callee, "_free") ||
                is_local_func_label(callee))
                continue;
        }

        replace1_tagged(i, "ld e,(hl)", "word_load_push_de_call_mir");
        replace1_tagged(i + 2, "ld d,(hl)", "word_load_push_de_call_mir");
        replace1_tagged(i + 3, "push de", "word_load_push_de_call_mir");
        delete_n(i + 4, 1);
        changed = 1;
        if (i > 0) --i;
    }

    return changed;
}

/*
 * A 32-bit value loaded from memory is often pushed immediately as a long or
 * float stack argument:
 *
 *   ld e,(hl) / inc hl / ld d,(hl)          ; DE = low word
 *   inc hl / ld a,(hl) / inc hl / ld h,(hl)
 *   ld l,a                                  ; HL = high word
 *   ex de,hl
 *   push de
 *   push hl
 *   call __helper
 *
 * Before the exchange, HL is already the high word and DE the low word.  Push
 * them in that order and skip the exchange.  Constrain this to immediate
 * stack-argument calls; register-ABI helpers are deliberately excluded.
 */
static int pass_long_load_push_no_ex_call(void)
{
    int i;
    int call_line;
    int changed = 0;

    for (i = 0; i + 11 < nlines; ++i) {
        if (!eq(i,      "ld e,(hl)")) continue;
        if (!eq(i + 1,  "inc hl")) continue;
        if (!eq(i + 2,  "ld d,(hl)")) continue;
        if (!eq(i + 3,  "inc hl")) continue;
        if (!eq(i + 4,  "ld a,(hl)")) continue;
        if (!eq(i + 5,  "inc hl")) continue;
        if (!eq(i + 6,  "ld h,(hl)")) continue;
        if (!eq(i + 7,  "ld l,a")) continue;
        if (!eq(i + 8,  "ex de,hl")) continue;
        if (!eq(i + 9,  "push de")) continue;
        if (!eq(i + 10, "push hl")) continue;

        call_line = i + 11;
        if (call_line < nlines && strncmp(lines[call_line], "extrn ", 6) == 0)
            call_line++;
        if (call_line >= nlines || !peep_call_uses_long_stack_args(lines[call_line]))
            continue;

        replace1_tagged(i + 8, "push hl", "long_load_push_no_ex_call");
        replace1(i + 9, "push de");
        delete_n(i + 10, 1);
        changed = 1;
        if (i > 0) --i;
    }

    return changed;
}

/*
 * Remove the 6-instruction signed-compare bias (xor 80h trick) from
 * for-loop back edges where the loop counter is provably non-negative.
 *
 * DCC emits for a signed 16-bit compare against a small positive constant:
 *
 *   ld a,h       ; }
 *   xor 80h      ; } bias both operands by flipping sign bit so that
 *   ld h,a       ; } signed subtraction with SBC gives the right carry
 *   ld a,d       ; }
 *   xor 80h      ; }
 *   ld d,a       ; }
 *   or a
 *   sbc hl,de
 *   jp c/nc, BODY
 *
 * When the full pattern immediately preceded by the loop back-edge increment
 * is recognised, both the counter (fresh from the 16-bit inc) and the limit
 * (CONST <= 32767) have sign bit 0, so the XOR 80h operations are no-ops.
 * Remove the 6-instruction block; the remaining unsigned SBC gives the same
 * carry as the signed comparison would.
 *
 * Required context (looking backward from "ld a,h" at position i):
 *   i-1: ld de,CONST         0 < CONST <= 32767
 *   i-2: ld h,(ix+HOFF)
 *   i-3: ld l,(ix+LOFF)
 *   i-4: LSKIP:
 *   i-5: inc (ix+HOFF)       HOFF == LOFF+1 (little-endian adjacent bytes)
 *   i-6: jp nz,LSKIP
 *   i-7: inc (ix+LOFF)
 */


/*
 * Replace a full 16-bit compare against zero used only for a Z/NZ branch:
 *
 *     ld de,0
 *     or a
 *     sbc hl,de
 *     jp z,L        ; or jp nz,L
 *
 * with the standard 16-bit zero test:
 *
 *     ld a,h
 *     or l
 *     jp z,L        ; or jp nz,L
 *
 * This is safe only for equality/non-equality branches.  Carry is different,
 * so relational branches must not be rewritten by this pass.
 */
static int pass_hl_cmp_zero_to_or_hl(void)
{
    int i;
    int changed;

    changed = 0;

    for (i = 0; i + 3 < nlines; ++i) {
        if (eq(i, "ld de,0") &&
            eq(i + 1, "or a") &&
            eq(i + 2, "sbc hl,de") &&
            (strncmp(lines[i + 3], "jp z,", 5) == 0 ||
             strncmp(lines[i + 3], "jp nz,", 6) == 0)) {
            replace1_tagged(i, "ld a,h", "cmp0_or_hl");
            replace1(i + 1, "or l");
            delete_n(i + 2, 1);
            changed = 1;
            if (i > 0)
                --i;
        }
    }

    return changed;
}

static int pass_cp_zero_to_or_a(void)
{
    int i;
    int changed;

    changed = 0;

    for (i = 0; i + 2 < nlines; ++i) {
        if (eq(i + 1, "cp 0") &&
            (strncmp(lines[i + 2], "jp z,", 5) == 0 ||
             strncmp(lines[i + 2], "jp nz,", 6) == 0)) {
            replace1_tagged(i + 1, "or a", "cp0_or_a");
            changed = 1;
        }
    }

    return changed;
}


/*
 * Narrow a byte value compared as a zero-extended 16-bit integer to a direct
 * 8-bit CP.  DCC often emits this after the usual integer promotions:
 *
 *     ld l,(ix+N)
 *     ld h,0
 *     ld de,K
 *     or a
 *     sbc hl,de
 *     jp cc,L
 *
 * or, for signed int comparisons, with the standard xor-80h bias before the
 * subtraction.  When the left operand was explicitly zero-extended from a
 * byte, both forms have the same Z/C result as:
 *
 *     ld a,(ix+N)
 *     cp K
 *     jp cc,L
 *
 * JP does not alter flags, so this is also safe when the compiler emits two
 * adjacent flag checks after the compare, such as jp z,L / jp c,L.
 */

/*
 * Optimize the common signed 16-bit compare against a positive constant whose
 * low byte is zero.  DCC emits signed compares by biasing both high bytes and
 * doing a full 16-bit subtract:
 *
 *     ld de,4096
 *     ld a,h
 *     xor 80h
 *     ld h,a
 *     ld a,d
 *     xor 80h
 *     ld d,a
 *     or a
 *     sbc hl,de
 *     jp nc,L          ; branch when HL >= 4096
 *
 * For constants K*256, the low byte cannot affect < or >=, so compare the
 * biased high byte directly.  This is useful for loops such as i < 4096.
 */

/*
 * MIR-shape counterpart of pass_signed_cmp_const_low0 just above, for the
 * no-swap case: unlike the ex-de,hl-swapped shape
 * pass_signed_cmp_const_bias_fold_mir handles, when the MIR backend
 * happens to load the variable operand into HL first (the constant lands
 * directly in DE, no swap needed), the shape matches legacy's own exactly
 * except for decimal `xor 128` instead of hex `xor 80h` - "or a" is still
 * present before the sbc, because at the point in the fixed-point loop
 * where this pass runs, pass_elim_redundant_carry_clear (which would
 * otherwise prove the preceding xor already clears carry and drop it)
 * hasn't had its turn yet.
 *
 *     ld de,IMM            ld a,h
 *     ld a,h               xor 128
 *     xor 128         ==>  cp (IMM>>8)^0x80
 *     ld h,a               jp nc,L / jp c,L   (unchanged)
 *     ld a,d
 *     xor 128
 *     ld d,a
 *     or a
 *     sbc hl,de
 *     jp nc,L / jp c,L
 *
 * Same precondition as the pass above: IMM's low byte must be 0, so the
 * 16-bit subtract's outcome is fully determined by the high byte alone.
 * H already holds the variable here (no ex de,hl in this shape, so no
 * operand-role swap to account for - see pass_signed_cmp_const_bias_fold_
 * mir's comment for what happens when there is one, and why this pass
 * deliberately doesn't try to also handle that case - matching a shape
 * with a swap in it to this pass's fold would need the same carry-flag
 * re-derivation that fold's comment describes, not a copy-paste of this
 * one).
 */
static int pass_signed_cmp_const_low0_mir(void)
{
    int i;
    int changed;
    int imm;
    char line[128];

    changed = 0;

    for (i = 0; i + 8 < nlines; ++i) {
        if (!peep_parse_ld_de_signed(lines[i], &imm))
            continue;
        if (imm <= 0 || imm > 32767 || (imm & 255) != 0)
            continue;
        if (!eq(i + 1, "ld a,h"))
            continue;
        if (!eq(i + 2, "xor 128"))
            continue;
        if (!eq(i + 3, "ld h,a"))
            continue;
        if (!eq(i + 4, "ld a,d"))
            continue;
        if (!eq(i + 5, "xor 128"))
            continue;
        if (!eq(i + 6, "ld d,a"))
            continue;
        /* Unlike the shape pass_signed_cmp_const_bias_fold_mir handles
         * (which never has one, since the last xor before it already
         * clears carry - see that pass's own comment), this shape still
         * has "or a" here: at the point in the fixed-point loop where this
         * pass runs, no other pass has removed it yet. Confirmed by
         * tracing an actual compile - an earlier version of this pattern
         * omitted "or a" on the assumption it wouldn't be present (based
         * on inspecting only the fully-converged final output, where a
         * later, separate pass had already removed it), and as a result
         * never matched anything at all in the pipeline's actual running
         * order. */
        if (!eq(i + 7, "or a"))
            continue;
        if (!eq(i + 8, "sbc hl,de"))
            continue;
        if (i + 9 >= nlines)
            continue;
        /* jp_to_jr runs once, as the very last cleanup step after this
         * whole fixed-point loop has already converged (see its own call
         * site), so at the point this pass actually runs the branch is
         * still in "jp" form - "jr" is accepted too regardless, in case a
         * future reordering changes that. */
        if (strncmp(lines[i + 9], "jp nc,", 6) != 0 &&
            strncmp(lines[i + 9], "jp c,", 5) != 0 &&
            strncmp(lines[i + 9], "jr nc,", 6) != 0 &&
            strncmp(lines[i + 9], "jr c,", 5) != 0)
            continue;

        replace1_tagged(i, "ld a,h", "signed_cmp_const_low0_mir");
        replace1(i + 1, "xor 128");
        sprintf(line, "cp %d", ((imm >> 8) ^ 0x80) & 255);
        replace1(i + 2, line);
        delete_n(i + 3, 6);
        changed = 1;
        if (i > 0)
            --i;
    }

    return changed;
}

static int parse_carry_branch(const char *s, char *mnemonic, char *cond, char *label)
{
    char clean[MAX_LINE];
    const char *p;
    int i;

    strip_peep_comment_copy(clean, s);

    if (!strncmp(clean, "jp c,", 5)) {
        strcpy(mnemonic, "jp"); strcpy(cond, "c"); p = clean + 5;
    } else if (!strncmp(clean, "jp nc,", 6)) {
        strcpy(mnemonic, "jp"); strcpy(cond, "nc"); p = clean + 6;
    } else if (!strncmp(clean, "jr c,", 5)) {
        strcpy(mnemonic, "jr"); strcpy(cond, "c"); p = clean + 5;
    } else if (!strncmp(clean, "jr nc,", 6)) {
        strcpy(mnemonic, "jr"); strcpy(cond, "nc"); p = clean + 6;
    } else {
        return 0;
    }

    while (*p == ' ' || *p == '\t')
        p++;
    i = 0;
    while (*p && *p != ' ' && *p != '\t' && i < 120)
        label[i++] = *p++;
    label[i] = 0;
    return i > 0;
}

/*
 * pass_fold_signed_cmp_via_bytes:
 *
 * DCC's signed 16-bit comparison codegen biases both operands' high bytes
 * by XOR 128 (shifting the signed range so an ordinary unsigned SBC HL,DE
 * gives the right carry) and only ever wants that carry - confirmed via
 * tests/cobint.c: dozens of occurrences of this exact 7-instruction shape
 * in one program, most immediately followed by a bare carry branch with
 * nothing else in between. HL and DE's post-SBC contents go completely
 * unused in every one of those; the whole 45 T-state sequence is spent
 * purely to read one flag.
 *
 * The classic Z80 alternative gets the same signed-comparison carry from
 * three 8-bit ops plus one overflow-flag sign correction: subtract the low
 * bytes (for the borrow into the high half), subtract the high bytes, then
 * fix A's sign bit through the P/V (overflow) flag exactly when the 8-bit
 * high-byte subtraction itself signed-overflowed, and rotate that corrected
 * sign into the carry bit.
 *
 *     ld a,h              ld a,l
 *     xor 128             sub e
 *     ld h,a       ==>    ld a,h
 *     ld a,d              sbc a,d
 *     xor 128             jp po,LSnn
 *     ld d,a              xor 128
 *     sbc hl,de    LSnn:  rlca
 *     jp/jr c/nc,L        jp/jr c/nc,L   (unchanged)
 *
 * "sub e", not "sub a,e": M80 accepts SBC's two-operand register form
 * ("sbc a,d" assembles to the correct 9Ah) but silently mis-assembles SUB's
 * ("sub a,e" assembles to 97h - plain SUB A, self-subtract, silently
 * dropping the second operand) - confirmed by disassembling the actual
 * .COM bytes after a from-scratch standalone repro kept failing despite
 * the algorithm checking out symbolically by hand and by an exhaustive
 * 200,000-case Python model of the real Z80 flag semantics. Every other
 * candidate was ruled out first and in this order: the dccpeep pass
 * mechanics (a hand-edited copy of the pre-dccpeep .mac failed identically,
 * proving the bug lived in the instruction choice, not in replace1/
 * insert_line), the jp po/LABEL encoding and the branch's own relative
 * offset (both individually confirmed correct via a raw hex dump - M80's
 * own .PRN address column is not reliable evidence either way, since it
 * visibly lags by a line for forward-referenced labels), and only then the
 * individual instructions - isolating SUB's silent operand loss by writing
 * each operand to memory and printing it back, one instruction at a time,
 * until the exact instruction and exact wrong opcode byte were caught red-
 * handed. ntvcm's own flag emulation was never at fault.
 *
 * Only fires when the immediately following line is a bare NC/C branch -
 * the shape this codegen always produces to test the sign it just computed
 * - and only when H, L, D, and E are all provably dead afterward
 * (peep_values_dead_after): the replacement's rotate only reproduces the
 * flag, not HL/DE's post-SBC contents, unlike the original.
 */
static int pass_fold_signed_cmp_via_bytes(void)
{
    int i, j;
    int count = 0;
    static int label_counter;
    const unsigned regs = PEEP_REG_H | PEEP_REG_L | PEEP_REG_D | PEEP_REG_E;
    int *matches = malloc((size_t)(nlines / 8 + 1) * sizeof(*matches));
    if (!matches) {
        fprintf(stderr, "out of memory\n");
        exit(1);
    }

    for (i = 0; i + 6 < nlines; i++) {
        char mnemonic[8], cond[8], target[128];
        int has_or_a;
        int sbc_at;
        int branch_at;

        if (!eq(i, "ld a,h") || !eq(i + 1, "xor 128") || !eq(i + 2, "ld h,a") ||
            !eq(i + 3, "ld a,d") || !eq(i + 4, "xor 128") || !eq(i + 5, "ld d,a"))
            continue;

        has_or_a = eq(i + 6, "or a");
        sbc_at = has_or_a ? i + 7 : i + 6;
        branch_at = sbc_at + 1;
        if (!eq(sbc_at, "sbc hl,de") || branch_at >= nlines)
            continue;
        if (!parse_carry_branch(lines[branch_at], mnemonic, cond, target))
            continue;
        if (!peep_values_dead_after(branch_at, regs, 0))
            continue;
        /* The original SBC HL,DE also sets Z (and S, P/V) meaningfully -
         * confirmed as a real miscompile via tests/forint.c, where a "<="
         * comparison chains "jp c,L / jp z,L" off the one SBC to test
         * carry-or-zero: RLCA's own Z reflects whether the rotated byte is
         * zero, not whether the two original 16-bit operands were equal,
         * so that second branch silently tested the wrong thing and hung
         * a loop that needed its own "==" boundary to terminate. Requiring
         * every other flag dead too, not just the carry this fold
         * reproduces, is the same margin peep_flags_dead_after already
         * gives pass_fold_const_sub_via_stack and pass_elim_zero_add_via_
         * stack for ADD HL,DE's narrower flag substitution. */
        if (!peep_flags_dead_after(branch_at, PEEP_FLAG_Z | PEEP_FLAG_S | PEEP_FLAG_PV))
            continue;

        /* Each span has one entry, reads the same operands and leaves
         * the same live outputs. Check all disjoint spans on the original
         * flow graph before invalidating it with the first edit. */
        matches[count++] = i;
        i = branch_at;
    }

    /* Work backwards to keep indices stable, numbering labels forwards. */
    label_counter += count;
    for (j = count - 1; j >= 0; --j) {
        char label[32], skipline[40], jumpline[48];
        i = matches[j];
        sprintf(label, "LS%d", label_counter - count + j);
        sprintf(skipline, "%s:", label);
        sprintf(jumpline, "jp po,%s", label);

        replace1_tagged(i, "ld a,l", "fold_signed_cmp_via_bytes");
        replace1(i + 1, "sub e");
        replace1(i + 2, "ld a,h");
        replace1(i + 3, "sbc a,d");
        replace1(i + 4, jumpline);
        replace1(i + 5, "xor 128");
        if (eq(i + 6, "or a"))
            delete_n(i + 6, 1);
        insert_line(i + 6, skipline);
        replace1(i + 7, "rlca");
    }

    free(matches);
    return count != 0;
}

/*
 * pass_word_zero_test_via_mem:
 *
 * DCC's standard word-load idiom ("ld a,(hl)/inc hl/ld h,(hl)/ld l,a",
 * seen throughout this whole codebase) assembles the loaded word fully
 * into HL even when the only thing done with it next is a 16-bit zero
 * test ("ld a,h/or l") - confirmed via tests/cobint.c's OP_AND/OP_OR
 * handlers, where each vpop()'d operand is checked against zero for
 * short-circuit evaluation and never used as a value again. Z80 can OR
 * directly against a memory operand, so the high byte never needs to
 * land in H at all: read the low byte into A as before, advance the
 * pointer, then OR straight against *(hl) (now the high byte) instead of
 * finishing the word assembly first.
 *
 *     ld a,(hl)            ld a,(hl)
 *     inc hl               inc hl
 *     ld h,(hl)     ==>    or (hl)
 *     ld l,a
 *     ld a,h
 *     or l
 *
 * "or (hl)" confirmed to assemble to the correct Z80 opcode (B6h) via a
 * standalone repro before writing this pass, given this file's history
 * with M80 syntax surprises on other instructions.
 *
 * Only fires when H and L are both provably dead afterward
 * (peep_registers_dead_after): unlike the original, this never puts the
 * loaded word's value in HL at all, only its zero-ness in the flags.
 */
static int pass_word_zero_test_via_mem(void)
{
    int i;
    int changed = 0;
    const unsigned regs = PEEP_REG_H | PEEP_REG_L;

    for (i = 0; i + 5 < nlines; i++) {
        if (!eq(i, "ld a,(hl)") || !eq(i + 1, "inc hl") ||
            !eq(i + 2, "ld h,(hl)") || !eq(i + 3, "ld l,a") ||
            !eq(i + 4, "ld a,h") || !eq(i + 5, "or l"))
            continue;
        if (!peep_values_dead_after(i + 5, regs, 0))
            continue;

        replace1_tagged(i, "ld a,(hl)", "word_zero_test_via_mem");
        replace1(i + 1, "inc hl");
        replace1(i + 2, "or (hl)");
        delete_n(i + 3, 3);
        changed = 1;
        if (i > 0)
            --i;
    }

    return changed;
}

/* Parse "and <const>" -> const text, verbatim (whatever numeric literal dcc
 * used). Returns 1 on match. */
static int parse_and_const(int i, char *constant)
{
    char clean[MAX_LINE];
    if (i < 0 || i >= nlines)
        return 0;
    strip_peep_comment_copy(clean, lines[i]);
    if (strncmp(clean, "and ", 4) != 0)
        return 0;
    strcpy(constant, clean + 4);
    return constant[0] != 0;
}

/* Parse "ld (<dest>),a" -> dest text. Returns 1 on match. */
static int parse_ld_paren_a_store(int i, char *dest)
{
    char clean[MAX_LINE];
    size_t len;
    if (i < 0 || i >= nlines)
        return 0;
    strip_peep_comment_copy(clean, lines[i]);
    if (strncmp(clean, "ld (", 4) != 0)
        return 0;
    len = strlen(clean);
    if (len < 8 || strcmp(clean + len - 3, "),a") != 0)
        return 0;
    len = len - 3 - 4;
    memcpy(dest, clean + 4, len);
    dest[len] = 0;
    return len > 0;
}

/* Parse "jr z,<L>" / "jr nz,<L>" / "jp z,<L>" / "jp nz,<L>" -> cond ("z" or
 * "nz"), label. Both mnemonics are accepted since this pass runs in the
 * shared fixed-point loop alongside pass_jp_to_jr: by the time it fires the
 * branch is usually already a jr, but jp survives when the target is out of
 * jr's range. */
static int parse_znz_jump(int i, char *cond, char *label)
{
    char clean[MAX_LINE];
    const char *p;
    int n;
    if (i < 0 || i >= nlines)
        return 0;
    strip_peep_comment_copy(clean, lines[i]);
    if (!strncmp(clean, "jr z,", 5))       { strcpy(cond, "z");  p = clean + 5; }
    else if (!strncmp(clean, "jr nz,", 6)) { strcpy(cond, "nz"); p = clean + 6; }
    else if (!strncmp(clean, "jp z,", 5))  { strcpy(cond, "z");  p = clean + 5; }
    else if (!strncmp(clean, "jp nz,", 6)) { strcpy(cond, "nz"); p = clean + 6; }
    else return 0;
    while (*p == ' ' || *p == '\t')
        p++;
    n = 0;
    while (p[n] && n < 120) { label[n] = p[n]; n++; }
    label[n] = 0;
    return n > 0;
}

/* Count z/nz jumps (jr or jp) to a label anywhere in the file, used to
 * confirm a label this pass is about to delete isn't also targeted from
 * somewhere outside the exact instance being matched. */
static int count_znz_jumps_to(const char *label)
{
    int k, count = 0;
    char cond[8], lab[128];
    for (k = 0; k < nlines; k++)
        if (parse_znz_jump(k, cond, lab) && strcmp(lab, label) == 0)
            count++;
    return count;
}

/* Return non-zero when H is provably zero on the straight-line path into
 * line.  Some earlier peepholes remove the redundant "ld a,l" preceding a
 * byte mask, leaving pass_narrow_byte_and_mask_to_bool to anchor at the AND
 * instead.  Keep this deliberately local and conservative: stop at control
 * flow, calls, or anything that can replace/modify H. */
static int h_known_zero_before(int line)
{
    int i;
    char clean[MAX_LINE];

    for (i = line - 1; i >= 0 && i >= line - 12; --i) {
        if (starts_label(lines[i]))
            return 0;
        strip_peep_comment_copy(clean, lines[i]);
        if (!strcmp(clean, "ld h,0") || !strcmp(clean, "ld hl,0"))
            return 1;
        if (!strncmp(clean, "ld h,", 5) || !strncmp(clean, "ld hl,", 6) ||
            !strcmp(clean, "pop hl") || !strncmp(clean, "add hl,", 7) ||
            !strncmp(clean, "adc hl,", 7) || !strncmp(clean, "sbc hl,", 7) ||
            !strcmp(clean, "inc hl") || !strcmp(clean, "dec hl") ||
            !strcmp(clean, "ex de,hl") || !strcmp(clean, "ex (sp),hl") ||
            !strncmp(clean, "call ", 5) || !strncmp(clean, "jp ", 3) ||
            !strncmp(clean, "jr ", 3) || !strcmp(clean, "ret"))
            return 0;
    }
    return 0;
}

/*
 * pass_narrow_byte_and_mask_to_bool:
 *
 * dcc's codegen for "bool_field = (byte_expr) & CONST" always promotes the
 * byte to a 16-bit HL pair (per C's usual arithmetic conversions) before
 * the AND, then normalizes the masked result to a strict 0/1 _Bool via a
 * widen/test/conditional-increment dance -- even though the whole thing is
 * an 8-bit operation start to finish. Confirmed via a1.c's set_nz() macro
 * (cpu.fNegative = (x) & 0x80): 14 instructions for what a hand-written
 * version does in 3.
 *
 * Matched shape (L already holds the byte value from whatever loaded it --
 * either "ld l,a" after a global/absolute load, which only has an A-sized
 * form, or "ld l,(ix+d)" directly for a stack local; this pass doesn't
 * touch that load, it just anchors on the zero-extend that always follows
 * it):
 *     ld h,0
 *     ld a,l
 *     and <CONST>
 *     ld l,a
 *     ld a,h
 *     or l
 *     ld hl,0
 *     jr z,<L>          (or jp z,<L>)
 *     inc hl
 * <L>:
 *     ld a,l
 *     ld (<DEST>),a
 *
 * Replaced with:
 *     ld a,l
 *     and <CONST>
 *     neg
 *     ld a,0
 *     adc a,0
 *     ld l,a
 *     ld h,0
 *     ld (<DEST>),a
 *
 * NEG computes 0-A; that only borrows (sets carry) when A was nonzero, so
 * it turns "was the masked byte nonzero" directly into the carry flag. LD
 * A,0 doesn't touch flags, so ADC A,0 then reads that carry into a clean
 * 0/1. The trailing "ld l,a / ld h,0" reproduces H=0/L=result, the same
 * end state the original left HL in -- dcc's calling convention returns
 * values in HL, and the peephole layer can't prove from the .MAC alone
 * that a given function is void, so HL is never provably dead right
 * before a ret; matching the original's HL exactly sidesteps needing
 * that proof at all.
 */
static int pass_narrow_byte_and_mask_to_bool(void)
{
    int i, changed = 0;
    char constant[64], dest[128], cond[8], label[128];
    char and_line[80], ld_line[160];

    for (i = 0; i < nlines; i++) {
        /* pass_once may already have removed "ld a,l" because A still holds
         * the byte loaded into L.  In that form the block starts directly at
         * the mask.  The original word test remains valid only because H is
         * zero, which h_known_zero_before verifies rather than assumes. */
        if (i + 9 < nlines && parse_and_const(i, constant) &&
            (!strcmp(constant, "128") || !strcmp(constant, "080h")) &&
            h_known_zero_before(i) && eq(i + 1, "ld l,a") &&
            eq(i + 2, "ld a,h") && eq(i + 3, "or l") &&
            eq(i + 4, "ld hl,0") &&
            parse_znz_jump(i + 5, cond, label) && !strcmp(cond, "z") &&
            eq(i + 6, "inc hl") && line_is_label_name(i + 7, label) &&
            eq(i + 8, "ld a,l") && parse_ld_paren_a_store(i + 9, dest) &&
            count_znz_jumps_to(label) == 1 &&
            peep_flags_dead_after(i + 9,
                PEEP_FLAG_C | PEEP_FLAG_Z | PEEP_FLAG_S | PEEP_FLAG_PV)) {
            sprintf(ld_line, "ld (%s),a", dest);
            replace1_tagged(i, "rlca", "narrow_byte_highbit_to_bool_compact");
            replace1(i + 1, "and 1");
            replace1(i + 2, "ld l,a");
            replace1(i + 3, "ld h,0");
            replace1(i + 4, ld_line);
            delete_n(i + 5, 5);
            changed = 1;
            if (i > 0)
                --i;
            continue;
        }

        if (i + 11 >= nlines)
            continue;
        if (!eq(i, "ld h,0") || !eq(i + 1, "ld a,l"))
            continue;
        if (!parse_and_const(i + 2, constant))
            continue;
        if (!eq(i + 3, "ld l,a") || !eq(i + 4, "ld a,h") || !eq(i + 5, "or l") ||
            !eq(i + 6, "ld hl,0"))
            continue;
        if (!parse_znz_jump(i + 7, cond, label) || strcmp(cond, "z") != 0)
            continue;
        if (!eq(i + 8, "inc hl"))
            continue;
        if (!line_is_label_name(i + 9, label))
            continue;
        if (!eq(i + 10, "ld a,l"))
            continue;
        if (!parse_ld_paren_a_store(i + 11, dest))
            continue;
        if (count_znz_jumps_to(label) != 1)
            continue;

        /* L=result/H=0 is reproduced explicitly (rather than requiring H/L
         * dead) since the original left them in that state as an observable
         * side effect: dcc's calling convention returns values in HL, and
         * the peephole layer has no way to know from the .MAC alone whether
         * a given function is void, so H is conservatively never provably
         * dead right before a ret. Two extra instructions buys unconditional
         * safety instead of a liveness proof that routinely can't be made. */
        sprintf(and_line, "and %s", constant);
        sprintf(ld_line, "ld (%s),a", dest);

        /* A single-bit high mask has an even cheaper strict-_Bool form:
         * rotate bit 7 into bit 0, then mask it. Unlike the general NEG/
         * ADC materialization this changes P/V, so use it only when the
         * complete flag set is dead after the destination store. */
        if ((!strcmp(constant, "128") || !strcmp(constant, "080h")) &&
            peep_flags_dead_after(i + 11,
                PEEP_FLAG_C | PEEP_FLAG_Z | PEEP_FLAG_S | PEEP_FLAG_PV)) {
            replace1_tagged(i, "ld a,l", "narrow_byte_highbit_to_bool");
            replace1(i + 1, "rlca");
            replace1(i + 2, "and 1");
            replace1(i + 3, "ld l,a");
            replace1(i + 4, "ld h,0");
            replace1(i + 5, ld_line);
            delete_n(i + 6, 6);
            changed = 1;
            if (i > 0)
                --i;
            continue;
        }

        replace1_tagged(i, "ld a,l", "narrow_byte_and_mask_to_bool");
        replace1(i + 1, and_line);
        replace1(i + 2, "neg");
        replace1(i + 3, "ld a,0");
        replace1(i + 4, "adc a,0");
        replace1(i + 5, "ld l,a");
        replace1(i + 6, "ld h,0");
        replace1(i + 7, ld_line);
        delete_n(i + 8, 4);
        changed = 1;
        if (i > 0)
            --i;
    }
    return changed;
}

/*
 * pass_narrow_byte_not_to_bool:
 *
 * dcc's codegen for "bool_field = !(byte_expr)" widens the byte to HL,
 * computes the zero test, and normalizes it to a strict 0/1 _Bool -- then,
 * because "!x" is itself a boolean-context C expression, immediately
 * re-normalizes that already-strict 0/1 result a second time before the
 * assignment: an entirely redundant identity operation on a value that's
 * already exactly 0 or 1. Confirmed via a1.c's set_nz() macro
 * (cpu.fZero = !(x)): 16 instructions for what a hand-written version
 * does in 4.
 *
 * Matched shape (L already holds the byte value from whatever loaded it --
 * see pass_narrow_byte_and_mask_to_bool above for why this anchors on the
 * zero-extend rather than the load itself):
 *     ld h,0
 *     ld a,h
 *     or l
 *     ld hl,0
 *     jr nz,<L1>
 *     inc l
 * <L1>:
 *     ld a,h
 *     or l
 *     ld hl,0
 *     jr z,<L2>
 *     inc hl
 * <L2>:
 *     ld a,l
 *     ld (<DEST>),a
 *
 * Replaced with:
 *     ld a,l
 *     cp 1
 *     ld a,0
 *     adc a,0
 *     ld l,a
 *     ld h,0
 *     ld (<DEST>),a
 *
 * CP 1 sets the carry iff A < 1, i.e. iff A was exactly 0 (A is a byte,
 * 0-255, so that's the only way to be less than 1). LD A,0 doesn't touch
 * flags, so ADC A,0 turns that carry into a clean 0/1 directly -- the
 * whole "!x" plus its redundant re-normalization in one step. The trailing
 * "ld l,a / ld h,0" reproduces the original's H=0/L=result end state; see
 * pass_narrow_byte_and_mask_to_bool above for why that's cheaper than
 * proving HL dead.
 */
static int pass_narrow_byte_not_to_bool(void)
{
    int i, changed = 0;
    char dest[128], cond1[8], label1[128], cond2[8], label2[128];
    char ld_line[160];

    for (i = 0; i + 14 < nlines; i++) {
        if (!eq(i, "ld h,0") ||
            !eq(i + 1, "ld a,h") || !eq(i + 2, "or l") || !eq(i + 3, "ld hl,0"))
            continue;
        if (!parse_znz_jump(i + 4, cond1, label1) || strcmp(cond1, "nz") != 0)
            continue;
        if (!eq(i + 5, "inc l"))
            continue;
        if (!line_is_label_name(i + 6, label1))
            continue;
        if (!eq(i + 7, "ld a,h") || !eq(i + 8, "or l") || !eq(i + 9, "ld hl,0"))
            continue;
        if (!parse_znz_jump(i + 10, cond2, label2) || strcmp(cond2, "z") != 0)
            continue;
        if (!eq(i + 11, "inc hl"))
            continue;
        if (!line_is_label_name(i + 12, label2))
            continue;
        if (!eq(i + 13, "ld a,l"))
            continue;
        if (!parse_ld_paren_a_store(i + 14, dest))
            continue;
        if (count_znz_jumps_to(label1) != 1 || count_znz_jumps_to(label2) != 1)
            continue;

        sprintf(ld_line, "ld (%s),a", dest);
        replace1_tagged(i, "ld a,l", "narrow_byte_not_to_bool");
        replace1(i + 1, "cp 1");
        replace1(i + 2, "ld a,0");
        replace1(i + 3, "adc a,0");
        replace1(i + 4, "ld l,a");
        replace1(i + 5, "ld h,0");
        replace1(i + 6, ld_line);
        delete_n(i + 7, 8);
        changed = 1;
        if (i > 0)
            --i;
    }
    return changed;
}

/*
 * pass_collapse_word_shift_right_byte_boundary:
 *
 * dcc's codegen for a constant-shift "x >> N" on a 16-bit value never
 * recognizes that once N reaches 8, the entire low byte's original
 * contents are gone and the shift is now operating on a single register --
 * it just unrolls N repetitions of a 1-bit "srl <hi> / rr <lo>" 16-bit
 * shift regardless of N, an increasingly wasteful approach as N grows.
 * Found by comparing a1.c's get_mem() against zsdcc's generated code for
 * the same expression: "address >> 12" compiles to 24 instructions (12
 * pairs) under dcc where zsdcc uses 8. Confirmed this isn't a1-specific:
 * the pattern survives to the final peephole-optimized output in 13 apps
 * across the standard suite (147 "srl h" and 29 "srl d" instances total).
 *
 * For N in [8,15], everything past the first 8 shifts operates on a
 * single byte (what was originally the high byte): "srl <hi> / rr <lo>"
 * only pulls a bit out of <hi> into <lo> via the carry, and once <hi>
 * reaches 0 (after the first 8 iterations) it stays 0 and every further
 * carry-in is 0 too -- so a plain "srl <lo>" is exactly equivalent to the
 * remaining "srl <hi> / rr <lo>" pairs once <hi> has bottomed out. That
 * means the whole thing collapses to a byte move (<lo> = <hi>, <hi> = 0)
 * followed by K = N-8 more SRLs on <lo> alone -- 2+K instructions
 * replacing 2N, using only the registers the original shift already used
 * (no new register dependency, so no liveness proof is needed to apply
 * it unconditionally). zsdcc's own generated code for this expression
 * goes further still, routing the tail shift through A to use RLCA
 * (cheaper than SRL, but A-only) -- a possible follow-up once a register
 * ends up provably dead here, but this form is already a 2-9x reduction
 * with no precondition at all.
 *
 * Handles both HL and DE as the register pair being shifted (both appear
 * in the wild).
 */
static int pass_collapse_word_shift_right_byte_boundary(void)
{
    int i, changed = 0;
    static const char * const pairs[2][2] = { { "h", "l" }, { "d", "e" } };
    int p;

    for (i = 0; i < nlines; i++) {
        for (p = 0; p < 2; p++) {
            char srl_line[16], rr_line[16], srl_lo_line[16];
            int n, k, idx, j;
            char out[16][16];

            sprintf(srl_line, "srl %s", pairs[p][0]);
            sprintf(rr_line, "rr %s", pairs[p][1]);
            sprintf(srl_lo_line, "srl %s", pairs[p][1]);

            if (!eq(i, srl_line))
                continue;

            n = 0;
            while (eq(i + 2 * n, srl_line) && eq(i + 2 * n + 1, rr_line))
                n++;

            if (n < 8)
                continue;

            k = n - 8;
            idx = 0;
            sprintf(out[idx++], "ld %s,%s", pairs[p][1], pairs[p][0]);
            sprintf(out[idx++], "ld %s,0", pairs[p][0]);
            for (j = 0; j < k; j++)
                strcpy(out[idx++], srl_lo_line);

            replace1_tagged(i, out[0], "collapse_word_shift_right_byte_boundary");
            for (j = 1; j < idx; j++)
                replace1(i + j, out[j]);
            delete_n(i + idx, 2 * n - idx);
            changed = 1;
            if (i > 0)
                --i;
            break;
        }
    }
    return changed;
}

/* XOR with a byte-shifted copy changes only one byte of the original HL.
 * Preserve temporary DE unless CFG liveness proves it dead. */
static int pass_fold_xor_byte_shift(void)
{
    int i;
    int changed = 0;

    for (i = 0; i + 10 < nlines; ++i) {
        int right;
        int shifts = 0;
        int tail;
        int end;
        int output;
        int keep_de;
        int j;

        if (!eq(i, "push hl"))
            continue;
        right = eq(i + 1, "ld l,h") && eq(i + 2, "ld h,0");
        if (!right && !(eq(i + 1, "ld h,l") && eq(i + 2, "ld l,0")))
            continue;
        if (right)
            while (shifts < 7 && eq(i + 3 + shifts, "srl l"))
                ++shifts;
        tail = i + 3 + shifts;
        end = tail + 7;
        if (end >= nlines ||
            !eq(tail, "ex de,hl") || !eq(tail + 1, "pop hl") ||
            !eq(tail + 2, "ld a,h") || !eq(tail + 3, "xor d") ||
            !eq(tail + 4, "ld h,a") || !eq(tail + 5, "ld a,l") ||
            !eq(tail + 6, "xor e") || !eq(end, "ld l,a"))
            continue;

        keep_de = !peep_registers_dead_after(end, PEEP_REG_DE);
        replace1_tagged(i, keep_de ? (right ? "ld e,h" : "ld d,l") :
                       "ld a,h", "fold_xor_byte_shift");
        output = i + 1;
        if (keep_de)
            replace1(output++, right ? "ld d,0" : "ld e,0");
        if (right) {
            for (j = 0; j < shifts; ++j)
                replace1(output++, keep_de ? "srl e" : "srl a");
            if (keep_de)
                replace1(output++, "ld a,l");
            replace1(output++, keep_de ? "xor e" : "xor l");
            replace1(output++, "ld l,a");
        } else {
            if (keep_de)
                replace1(output++, "ld a,h");
            replace1(output++, keep_de ? "xor d" : "xor l");
            replace1(output++, "ld h,a");
            /* The original final XOR uses E=0: preserve A and flags too. */
            replace1(output++, "ld a,l");
            replace1(output++, "or a");
        }
        delete_n(output, end - output + 1);
        changed = 1;
    }
    return changed;
}

/*
 * pass_narrow_ix_byte_sub_via_stack:
 *
 * dcc's codegen for "(uint16_t)a - (uint16_t)b" where a and b are both
 * uint8_t stack locals/parameters always widens both to 16 bits (via a
 * push/push/pop/pop shuffle into HL/DE) and does a 16-bit SBC HL,DE, even
 * when -- as in op_cmp(), which immediately truncates back with
 * "(uint8_t)(...)" -- only the low byte of the result is ever used.
 * Confirmed against zsdcc's generated code for the identical C expression:
 * a plain 8-bit "ld a,lhs / sub rhs" gives the same low byte directly,
 * with the Z80 carry out of that SUB being exactly the borrow flag the
 * comparison needs too, at a fraction of the cost.
 *
 * Matched shape:
 *     ld l,(ix+<N1>)
 *     ld h,0
 *     push hl
 *     ld l,(ix+<N2>)
 *     push hl
 *     pop de
 *     pop hl
 *     or a
 *     sbc hl,de
 *
 * optionally followed by a "ld h,0" that dcc emits to re-affirm H holds
 * the zero-extended high byte of the (now 8-bit-valued) result -- present
 * or not depending on what pass_elim_redundant_ld_h_zero already trimmed
 * on an earlier iteration.
 *
 * Replaced with:
 *     ld a,(ix+<N1>)
 *     sub (ix+<N2>)
 *     ld l,a
 *     ld h,0
 *
 * H=0/L=result is reproduced explicitly so whatever follows -- which
 * consumes the low byte, exactly as the original did after its own
 * "ld h,0" -- sees the identical value regardless of whether the optional
 * trailing "ld h,0" had already been elided.
 */
static int pass_narrow_ix_byte_sub_via_stack(void)
{
    int i, changed = 0;
    char off1[32], off2[32];

    for (i = 0; i + 8 < nlines; i++) {
        int tail;
        char a_line[48], sub_line[48];

        if (!peep_parse_ld_l_ix(lines[i], off1))
            continue;
        if (!eq(i + 1, "ld h,0") || !eq(i + 2, "push hl"))
            continue;
        if (!peep_parse_ld_l_ix(lines[i + 3], off2))
            continue;
        if (!eq(i + 4, "push hl") || !eq(i + 5, "pop de") ||
            !eq(i + 6, "pop hl") || !eq(i + 7, "or a") ||
            !eq(i + 8, "sbc hl,de"))
            continue;

        tail = eq(i + 9, "ld h,0") ? 1 : 0;

        sprintf(a_line, "ld a,(ix%s)", off1);
        sprintf(sub_line, "sub (ix%s)", off2);
        replace1_tagged(i, a_line, "narrow_ix_byte_sub_via_stack");
        replace1(i + 1, sub_line);
        replace1(i + 2, "ld l,a");
        replace1(i + 3, "ld h,0");
        delete_n(i + 4, 5 + tail);
        changed = 1;
        if (i > 0)
            --i;
    }
    return changed;
}

static int pass_zeroext_byte_cmp_const(void)
{
    int i;
    int changed;
    int imm;
    char off[32];
    char newline[128];

    changed = 0;

    for (i = 0; i + 5 < nlines; ++i) {
        if (!peep_parse_ld_l_ix(lines[i], off))
            continue;
        if (!eq(i + 1, "ld h,0"))
            continue;

        /* MIR may fold the signed-compare bias into the constant before
         * dccpeep sees it.  Since H starts at zero, xor 128 maps the byte
         * value into 0x8000..0x80ff; comparing it with 0x8000+N is exactly
         * an unsigned byte comparison with N. */
        if (i + 7 < nlines &&
            peep_parse_ld_de_signed(lines[i + 2], &imm) &&
            imm >= 32768 && imm <= 33023 &&
            eq(i + 3, "ld a,h") &&
            (eq(i + 4, "xor 128") || eq(i + 4, "xor 80h")) &&
            eq(i + 5, "ld h,a") &&
            eq(i + 6, "sbc hl,de") &&
            (strncmp(lines[i + 7], "jp z,", 5) == 0 ||
             strncmp(lines[i + 7], "jp nz,", 6) == 0 ||
             strncmp(lines[i + 7], "jp c,", 5) == 0 ||
             strncmp(lines[i + 7], "jp nc,", 6) == 0)) {
            imm -= 32768;
            sprintf(newline, "ld a,(ix%s)", off);
            replace1_tagged(i, newline, "zeroext_byte_cmp_biased_const");
            if (imm == 0)
                replace1(i + 1, "or a");
            else {
                sprintf(newline, "cp %d", imm);
                replace1(i + 1, newline);
            }
            replace1(i + 2, lines[i + 7]);
            delete_n(i + 3, 5);
            changed = 1;
            if (i > 0) --i;
            continue;
        }

        if (!peep_parse_ld_de_0_to_255(lines[i + 2], &imm))
            continue;

        /* Plain unsigned 16-bit subtract compare. */
        if (eq(i + 3, "or a") &&
            eq(i + 4, "sbc hl,de") &&
            (strncmp(lines[i + 5], "jp z,", 5) == 0 ||
             strncmp(lines[i + 5], "jp nz,", 6) == 0 ||
             strncmp(lines[i + 5], "jp c,", 5) == 0 ||
             strncmp(lines[i + 5], "jp nc,", 6) == 0)) {
            sprintf(newline, "ld a,(ix%s)", off);
            replace1_tagged(i, newline, "zeroext_byte_cmp_const");
            if (imm == 0)
                replace1(i + 1, "or a");
            else {
                sprintf(newline, "cp %d", imm);
                replace1(i + 1, newline);
            }
            replace1(i + 2, lines[i + 5]);
            delete_n(i + 3, 3);
            changed = 1;
            if (i > 0) --i;
            continue;
        }

        /* Signed compare bias around the same zero-extended byte value. */
        if (i + 11 < nlines &&
            eq(i + 3, "ld a,h") &&
            eq(i + 4, "xor 80h") &&
            eq(i + 5, "ld h,a") &&
            eq(i + 6, "ld a,d") &&
            eq(i + 7, "xor 80h") &&
            eq(i + 8, "ld d,a") &&
            eq(i + 9, "or a") &&
            eq(i + 10, "sbc hl,de") &&
            (strncmp(lines[i + 11], "jp z,", 5) == 0 ||
             strncmp(lines[i + 11], "jp nz,", 6) == 0 ||
             strncmp(lines[i + 11], "jp c,", 5) == 0 ||
             strncmp(lines[i + 11], "jp nc,", 6) == 0)) {
            sprintf(newline, "ld a,(ix%s)", off);
            replace1_tagged(i, newline, "zeroext_byte_cmp_const");
            if (imm == 0)
                replace1(i + 1, "or a");
            else {
                sprintf(newline, "cp %d", imm);
                replace1(i + 1, newline);
            }
            replace1(i + 2, lines[i + 11]);
            delete_n(i + 3, 9);
            changed = 1;
            if (i > 0) --i;
            continue;
        }
    }

    return changed;
}

static int parse_ld_bc_positive_byte(const char *line, int *value)
{
    char text[MAX_LINE];
    char extra;

    strip_peep_comment_copy(text, line);
    if (sscanf(text, "ld bc,%d %c", value, &extra) != 1)
        return 0;
    return *value > 0 && *value <= 255;
}

static int parse_store_ix_pair(const char *low, const char *high, int *offset)
{
    char low_text[MAX_LINE];
    char expected[48];
    char extra;

    strip_peep_comment_copy(low_text, low);
    if (sscanf(low_text, "ld (ix%d),l %c", offset, &extra) != 1)
        return 0;
    sprintf(expected, "ld (ix%+d),h", *offset + 1);
    return strcmp(high, expected) == 0;
}

static int parse_load_ix_pair(const char *low, const char *high, int *offset)
{
    char low_text[MAX_LINE], high_text[MAX_LINE];
    char expected[48];
    char extra;

    strip_peep_comment_copy(low_text, low);
    if (sscanf(low_text, "ld l,(ix%d) %c", offset, &extra) != 1)
        return 0;
    sprintf(expected, "ld h,(ix%+d)", *offset + 1);
    strip_peep_comment_copy(high_text, high);
    return strcmp(high_text, expected) == 0;
}

/* DCC's fused unsigned division leaves quotient in HL and remainder in DE.
 * For a byte-narrowed array store, MIR can nevertheless spill the remainder
 * as a word, reload it, and then retain only L.  In the exact address shape
 * below A is free and remains untouched until the store, so retain E there
 * directly.  The later ex de,hl overwrites DE before any meaningful use of
 * the old quotient/remainder pair, and its HL result is immediately replaced
 * by the array-base load. */
static int pass_udivmod_byte_remainder_spill(void)
{
    int i, changed = 0;

    for (i = 0; i + 17 < nlines; ++i) {
        int quotient_off, remainder_off, reload_off, base_off;
        int k, func_start, func_end, bad;
        char rem_low[32], rem_high[32], clean[MAX_LINE];

        if (!eq(i, "call __udivmod") ||
            !parse_store_ix_pair(lines[i + 1], lines[i + 2], &quotient_off) ||
            !eq(i + 3, "ex de,hl") ||
            !parse_store_ix_pair(lines[i + 4], lines[i + 5], &remainder_off) ||
            !eq(i + 8, "ex de,hl") ||
            !parse_load_ix_pair(lines[i + 9], lines[i + 10], &base_off) ||
            !eq(i + 11, "add hl,de") || !eq(i + 12, "push hl") ||
            !parse_load_ix_pair(lines[i + 13], lines[i + 14], &reload_off) ||
            reload_off != remainder_off || !eq(i + 15, "ld a,l") ||
            !eq(i + 16, "pop hl") || !eq(i + 17, "ld (hl),a"))
            continue;
        if (quotient_off == remainder_off)
            continue;

        /* The two lines loading the index may use either its frame slot or a
         * registerized value, but must be a plain 16-bit load into HL. */
        if (!(eq(i + 6, "ld l,c") && eq(i + 7, "ld h,b"))) {
            int index_off;
            if (!parse_load_ix_pair(lines[i + 6], lines[i + 7], &index_off))
                continue;
        }
        for (k = i + 4; k <= i + 14; ++k)
            if (line_touches_a(lines[k]))
                break;
        if (k <= i + 14)
            continue;

        /* The compiler spill must be private to this one definition/use.
         * Decline if frame-slot reuse or another reference would make
         * deleting the stores observable. */
        find_function_bounds_any(i, &func_start, &func_end);
        sprintf(rem_low, "(ix%d)", remainder_off);
        sprintf(rem_high, "(ix%d)", remainder_off + 1);
        bad = 0;
        for (k = func_start; k < func_end; ++k) {
            strip_peep_comment_copy(clean, lines[k]);
            if (!strstr(clean, rem_low) && !strstr(clean, rem_high))
                continue;
            if (k != i + 4 && k != i + 5 && k != i + 13 && k != i + 14) {
                bad = 1;
                break;
            }
        }
        if (bad)
            continue;

        (void)quotient_off;
        (void)base_off;
        replace1_tagged(i + 3, "ld a,e", "udivmod_byte_remainder");
        delete_n(i + 13, 3);
        delete_n(i + 4, 2);
        changed = 1;
    }
    return changed;
}

/* Collapse the canonical DCC aggregate-swap sequence
 *
 *     temp = *left; *left = *(left + size); *(left + size) = temp;
 *
 * from three equal-size LDIR copies into one in-place byte-swap loop.  The
 * matcher proves that all three sizes, both source addresses, the temporary,
 * and the two compiler spill pairs agree before replacing the sequence. */
static int pass_aggregate_swap_ldir(void)
{
    int i;
    int changed = 0;
    int size;
    int second_size;
    int third_size;
    int first_spill;
    int second_spill;
    int final_spill;
    int initial_spill;
    int reload_spill;
    int tail;
    int third_start;
    char temp[128];
    char pointer[128];
    char repeated_pointer[128];
    char line[160];
    char loop[64];

    for (i = 0; i + 28 < nlines; ++i) {
        if (!input_is_dcc_generated ||
            !eq(i, "ld l,c") || !eq(i + 1, "ld h,b"))
            continue;
        initial_spill = 0;
        if (eq(i + 2, "ex de,hl") &&
            parse_ld_hl_imm(lines[i + 3], temp, sizeof(temp)) &&
            temp[0] != '(' && eq(i + 4, "ex de,hl") &&
            parse_ld_bc_positive_byte(lines[i + 5], &size) &&
            eq(i + 6, "ldir")) {
            tail = i + 7;
        } else if (parse_store_ix_pair(lines[i + 2], lines[i + 3],
                                       &initial_spill) &&
                   parse_ld_hl_imm(lines[i + 4], temp, sizeof(temp)) &&
                   temp[0] != '(' && eq(i + 5, "ex de,hl") &&
                   parse_load_ix_pair(lines[i + 6], lines[i + 7],
                                      &reload_spill) &&
                   reload_spill == initial_spill &&
                   parse_ld_bc_positive_byte(lines[i + 8], &size) &&
                   eq(i + 9, "ldir")) {
            tail = i + 10;
        } else {
            continue;
        }
        if (tail + 21 >= nlines ||
            !parse_ld_hl_imm(lines[tail], pointer, sizeof(pointer)) ||
            pointer[0] != '(' ||
            !parse_store_ix_pair(lines[tail + 1], lines[tail + 2],
                                 &first_spill) ||
            !parse_ld_hl_imm(lines[tail + 3], repeated_pointer,
                             sizeof(repeated_pointer)) ||
            strcmp(pointer, repeated_pointer) != 0)
            continue;
        /* The newer emitter spills the first source too. Its slot must be
         * overwritten by the second copy before any subsequent observation. */
        if (tail == i + 10 && initial_spill != first_spill)
            continue;
        sprintf(line, "ld de,%d", size);
        if (!eq(tail + 4, line) || !eq(tail + 5, "add hl,de") ||
            !parse_store_ix_pair(lines[tail + 6], lines[tail + 7],
                                 &second_spill))
            continue;
        sprintf(line, "ld l,(ix%+d)", first_spill);
        if (!eq(tail + 8, line)) continue;
        sprintf(line, "ld h,(ix%+d)", first_spill + 1);
        if (!eq(tail + 9, line) || !eq(tail + 10, "ex de,hl")) continue;
        sprintf(line, "ld l,(ix%+d)", second_spill);
        if (!eq(tail + 11, line)) continue;
        sprintf(line, "ld h,(ix%+d)", second_spill + 1);
        if (!eq(tail + 12, line) ||
            !parse_ld_bc_positive_byte(lines[tail + 13], &second_size) ||
            second_size != size || !eq(tail + 14, "ldir") ||
            !parse_ld_hl_imm(lines[tail + 15], repeated_pointer,
                             sizeof(repeated_pointer)) ||
            strcmp(pointer, repeated_pointer) != 0)
            continue;
        sprintf(line, "ld de,%d", size);
        if (!eq(tail + 16, line) || !eq(tail + 17, "add hl,de"))
            continue;
        third_start = tail + 18;
        if (third_start + 1 < nlines &&
            parse_store_ix_pair(lines[third_start], lines[third_start + 1],
                                &final_spill)) {
            if (final_spill != first_spill)
                continue;
            third_start += 2;
        }
        if (third_start + 3 >= nlines ||
            !eq(third_start, "ex de,hl") ||
            !parse_ld_hl_imm(lines[third_start + 1], repeated_pointer,
                             sizeof(repeated_pointer)) ||
            strcmp(temp, repeated_pointer) != 0 ||
            !parse_ld_bc_positive_byte(lines[third_start + 2], &third_size) ||
            third_size != size || !eq(third_start + 3, "ldir"))
            continue;

        sprintf(loop, "Laswap_%d", i);
        replace1_tagged(i, "push bc", "aggregate_swap_ldir");
        replace1(i + 1, "pop de");
        sprintf(line, "ld hl,%d", size);
        replace1(i + 2, line);
        replace1(i + 3, "add hl,de");
        replace1(i + 4, "ex de,hl");
        sprintf(line, "ld b,%d", size);
        replace1(i + 5, line);
        sprintf(line, "%s:", loop);
        replace1(i + 6, line);
        replace1(i + 7, "ld c,(hl)");
        replace1(i + 8, "ld a,(de)");
        replace1(i + 9, "ld (hl),a");
        replace1(i + 10, "ld a,c");
        replace1(i + 11, "ld (de),a");
        replace1(i + 12, "inc hl");
        replace1(i + 13, "inc de");
        sprintf(line, "djnz %s", loop);
        replace1(i + 14, line);
        delete_n(i + 15, third_start - i - 11);
        changed = 1;
    }
    return changed;
}

/*
 * When a zero-extended byte value is compared to a small constant (0..255),
 * DCC emits a push/sbc/pop sequence to preserve HL across the compare:
 *
 *   ld h,0
 *   push hl           ; save HL (byte in L)
 *   ld de,N           ; 0 <= N <= 255
 *   or a
 *   sbc hl,de         ; set Z/C flags, destroys HL
 *   pop hl            ; restore byte in HL
 *
 * Because H=0 and D=0, the 16-bit sbc produces the same Z and C flags as
 * an 8-bit cp on L.  We can use ld a,l; cp N directly and skip the
 * push/sbc/pop entirely, leaving HL untouched.
 */

/*
 * pass_word_switch_cmp_avoid_push_pop:
 *
 * emit_switch_jump_table's upper-bound check emits, for every switch
 * statement dcc compiles to a jump table:
 *
 *   push hl           ; save the switch value across the compare
 *   ld de,N           ; N = maxv-minv (the range width)
 *   or a
 *   sbc hl,de         ; destroys hl, sets Z/C
 *   pop hl            ; restore the switch value (needed again below)
 *   jp z,OK           ; value == N: still in range
 *   jp nc,DEFAULT     ; value > N: out of range
 *
 * When the switch value was just zero-extended from a byte (`ld h,0`
 * immediately before "push hl"), pass_byte_cmp_push_pop_hl (just above)
 * already collapses this whole thing to a single 8-bit `cp` instruction -
 * far cheaper than anything this pass could do, so this pass explicitly
 * declines whenever that precondition is present, and only ever fires on
 * exactly the cases that pass leaves alone.
 *
 * For a genuinely word-sized switch value (e.g. fint.c's `int op` field -
 * dispatched on every single VM instruction of every interpreted program,
 * confirmed via dccprof profiling to be the hottest code in the whole
 * interpreter benchmark suite, well above any individual opcode handler),
 * no such byte collapse is possible, and the push/pop is still avoidable:
 * swap the operand order (N - hl instead of hl - N) so the SBC destroys
 * the constant instead of the switch value, keeping the value alive in DE
 * via an EX DE,HL instead of a push/pop - trading an 11T push + 10T pop
 * for a cheaper 4T+4T register copy plus a 4T ex. This flips the carry
 * flag's meaning (borrow now happens when hl > N, not <), so the
 * out-of-range branch must flip from jp nc, to jp c, to match; Z is
 * unaffected (N-hl and hl-N are zero at the same time), so jp z, is
 * untouched. Verified against all three cases (below/at/above the
 * boundary) with a standalone assembly test before landing this - the
 * same class of subtle correctness trap a naive version of this
 * transformation could otherwise hide.
 *
 * An earlier, more sweeping attempt applied this same transformation
 * directly in emit_switch_jump_table itself (dcc_stmt.c), unconditionally
 * for every switch-to-jump-table compile. That measured as a broad
 * PERFORMANCE REGRESSION (cint/bint/pint/adaint/cobint all 3-7% slower)
 * caught by the full suite's perf-baseline check: every one of those
 * apps' switch values IS byte-sized, so changing the emitted shape
 * silently defeated pass_byte_cmp_push_pop_hl's much bigger win across
 * the board. Doing it here instead, gated on that pass's own precondition
 * being absent, targets only the cases where there is no competing
 * optimization to lose.
 */


/*
 * Byte-indexed array address through a global base pointer.
 *
 * When a float/int array is indexed by a uint8_t variable and the base comes
 * from a global (either a direct label or a dereferenced pointer), the
 * compiler emits:
 *
 *   ld hl,X             ; load base (address or pointer value) into HL
 *   push hl             ; save base
 *   ld l,(ix-K)         ; byte index
 *   ld h,0
 *   add hl,hl × S       ; scale (S doublings: ×2, ×4, ×8, ...)
 *   ex de,hl            ; DE = scaled index
 *   pop hl              ; HL = base (restored)
 *   add hl,de           ; HL = base + scaled_index
 *
 * The push/pop can be removed by computing the index first, then loading the
 * base — X is a constant expression so reordering is always safe:
 *
 *   ld l,(ix-K)
 *   ld h,0
 *   add hl,hl × S
 *   ex de,hl            ; DE = scaled index
 *   ld hl,X             ; HL = base
 *   add hl,de           ; HL = base + scaled_index
 *
 * Saves 2 instructions and ~21 T-states per array access.
 */


/*
 * Byte variable pre-decrement with immediate zero/nonzero test.
 *
 * The dcc code generator emits this sequence for while (--n) when n is an
 * unsigned char local at (ix-K):
 *
 *   push ix
 *   pop hl
 *   [dec hl × K]        ; address form A: K consecutive "dec hl"
 *   push hl             ; or form B: ld de,-K; add hl,de
 *   ld l,(hl)
 *   ld h,0
 *   dec hl
 *   ld h,0              ; clamp H back to 0 after possible underflow
 *   ex de,hl
 *   pop hl
 *   ld (hl),e
 *   ex de,hl
 *   ld a,h
 *   or l
 *   jp z/nz, LABEL
 *
 * Becomes the optimal two-instruction form:
 *
 *   dec (ix-K)
 *   jp z/nz, LABEL
 */

/*
 * Byte load into DE via HL push/pop roundtrip:
 *
 *   push hl
 *   ld l,(ix+N)
 *   ld h,0              ; optional
 *   ex de,hl
 *   pop hl
 *
 * DE is always dead before the push, so we can load the byte directly
 * into DE without touching HL or the stack:
 *
 *   ld e,(ix+N)
 *   ld d,0              ; or original H when extension is absent and D is live
 */
static int pass_ix_byte_load_to_de(void)
{
    int i, changed = 0;
    char off[32], new_lo[64];

    for (i = 0; i + 3 < nlines; i++) {
        int zero_extend;
        int restore;
        int keep_d;

        if (!eq(i, "push hl")) continue;
        if (!peep_parse_ld_l_ix(lines[i + 1], off)) continue;
        zero_extend = eq(i + 2, "ld h,0");
        restore = i + 3 + zero_extend;
        if (restore >= nlines || !eq(restore - 1, "ex de,hl") ||
            !eq(restore, "pop hl"))
            continue;
        keep_d = zero_extend ||
                 !peep_registers_dead_after(restore, PEEP_REG_D);

        sprintf(new_lo, "ld e,(ix%s)", off);
        replace1_tagged(i, new_lo, "ix_byte_load_to_de");
        if (keep_d) {
            replace1(i + 1, zero_extend ? "ld d,0" : "ld d,h");
            delete_n(i + 2, restore - i - 1);
        } else {
            delete_n(i + 1, restore - i);
        }

        changed = 1;
        if (i > 0) i--;
    }
    return changed;
}


/*
 * A byte is widened in HL and exchanged into DE just before HL is loaded:
 *   ld l,a / ld h,0 / ex de,hl / ld l,X / ld h,Y
 *   -> ld e,a / ld d,0 / ld l,X / ld h,Y      (X, Y in B, C or the frame)
 */
static int pass_widen_byte_in_de(void)
{
    int i, changed = 0;

    for (i = 0; i + 4 < nlines; i++) {
        int off;

        if (!eq(i, "ld l,a") || !eq(i + 1, "ld h,0") || !eq(i + 2, "ex de,hl"))
            continue;
        if (!(eq(i + 3, "ld l,c") && eq(i + 4, "ld h,b")) &&
            !peep_parse_ld_ix_pair(lines[i + 3], lines[i + 4], &off))
            continue;
        replace1_tagged(i, "ld e,a", "widen_byte_in_de");
        replace1(i + 1, "ld d,0");
        delete_n(i + 2, 1);
        changed = 1;
    }
    return changed;
}

/*
 * A high byte is copied to another slot through L, and the whole word is
 * loaded next. Copy it through H, which then already holds it:
 *   ld l,(ix+N+1) / ld (ix+M),l / ld l,(ix+N) / ld h,(ix+N+1)
 *   -> ld h,(ix+N+1) / ld (ix+M),h / ld l,(ix+N)
 */
static int pass_ix_high_byte_copy_reuse(void)
{
    char high[64], line[64];
    int i, k, n, m, start, end = 0, owned = 0, changed = 0;

    for (i = 0; i + 3 < nlines; i++) {
        if (!peep_parse_ld_ix_pair(lines[i + 2], lines[i + 3], &n))
            continue;
        sprintf(high, "ld l,(ix%+d)", n + 1);
        if (!eq(i, high) || sscanf(lines[i + 1], " ld (ix%d),l", &m) != 1)
            continue;
        sprintf(line, "ld (ix%+d),l", m);
        if (!eq(i + 1, line) || m == n || m == n + 1)
            continue;
        if (i >= end) {
            find_function_bounds_any(i, &start, &end);
            for (owned = 0, k = start; k < end && !owned; ++k)
                owned = strstr(lines[k], "@dcc.frame-cacheable") != NULL;
        }
        if (!owned)
            continue;
        sprintf(high, "ld h,(ix%+d)", n + 1);
        replace1_tagged(i, high, "ix_high_byte_copy_reuse");
        sprintf(line, "ld (ix%+d),h", m);
        replace1(i + 1, line);
        delete_n(i + 3, 1);
        --end;
        changed = 1;
    }
    return changed;
}

/*
 * Binary operations (ADD, SUB, CMP, etc.) load the second operand via:
 *
 *   push hl             ; save HL (first operand 'a')
 *   ld l,(ix+N)         ; load second operand 'b' low
 *   ld h,(ix+N+1)       ; load second operand 'b' high
 *   ex de,hl            ; HL = old DE (stale), DE = b
 *   pop hl              ; HL = a (restored)
 *
 * DE is always dead before the push (it held a consumed frame pointer),
 * so we can load b directly into DE without touching the stack:
 *
 *   ld e,(ix+N)
 *   ld d,(ix+N+1)
 */
static int pass_ix_pair_load_to_de(void)
{
    int i, off, changed = 0;
    char new_lo[64], new_hi[64];

    for (i = 0; i + 4 < nlines; i++) {
        int transfer;           /* lines moving HL to DE: ex, or ld e,l/ld d,h */

        if (!eq(i, "push hl")) continue;
        if (!peep_parse_ld_ix_pair(lines[i + 1], lines[i + 2], &off)) continue;
        if (eq(i + 3, "ex de,hl"))
            transfer = 1;
        else if (i + 5 < nlines && eq(i + 3, "ld e,l") && eq(i + 4, "ld d,h"))
            transfer = 2;
        else
            continue;
        if (!eq(i + 3 + transfer, "pop hl")) continue;

        sprintf(new_lo, "ld e,(ix%+d)", off);
        sprintf(new_hi, "ld d,(ix%+d)", off + 1);
        replace1_tagged(i, new_lo, "ix_pair_load_to_de");
        replace1(i + 1, new_hi);
        delete_n(i + 2, 2 + transfer);
        /* A byte store takes only E. */
        if (eq(i + 2, "ld (hl),e") && peep_values_dead_after(i + 2, PEEP_REG_D, 0))
            delete_n(i + 1, 1);

        changed = 1;
        if (i > 0) i--;
    }

    return changed;
}

/*
 * BC-resident counterpart of pass_ix_pair_load_to_de above: a compiler-owned
 * value parked in BC loads
 * into DE via the same generic "push hl / load into hl / ex de,hl / pop hl"
 * scaffolding used for any expression operand, since dcc's codegen has no
 * AST-level knowledge, at a generic operand-evaluation call site, that the
 * operand happens to be a plain register-resident ident eligible for a
 * cheaper direct move - it just evaluates the operand into HL (whose REG_BC
 * branch is "ld l,c"/"ld h,b") like any other subexpression. As with the ix
 * case, DE is always dead before the push (it held a consumed frame
 * pointer), and BC itself is never disturbed by push hl/pop hl, so the
 * whole five-instruction dance collapses to a single register-to-register
 * move pair - cheaper even than the ix case, since there's no memory access
 * involved at all.
 */
static int pass_bc_pair_load_to_de(void)
{
    int i, changed = 0;

    for (i = 0; i + 4 < nlines; i++) {
        if (!eq(i, "push hl")) continue;
        if (!eq(i + 1, "ld l,c")) continue;
        if (!eq(i + 2, "ld h,b")) continue;
        if (!eq(i + 3, "ex de,hl")) continue;
        if (!eq(i + 4, "pop hl")) continue;

        replace1_tagged(i, "ld e,c", "bc_pair_load_to_de");
        replace1(i + 1, "ld d,b");
        delete_n(i + 2, 3);

        changed = 1;
        if (i > 0) i--;
    }
    return changed;
}

/* Returns 1 if the instruction at line is safe to skip over when checking
 * whether a reload of HL from (ix+off_lo)/(ix+off_hi) is redundant.  An
 * instruction is safe when it neither modifies L/H nor writes to the two
 * stored slots. */
static int hl_store_reload_safe_intervening(
    int line, int off_lo, int off_hi)
{
    const char *s = lines[line];
    const PeepLineInfo *info = peep_line_info(line);
    char tmp[MAX_LINE];
    char store_lo[64], store_hi[64];

    /* Shifts and rotates (`sra h`, `rr l`) are not modelled; any unmodelled
     * instruction naming H or L, or one touching a stored slot other than a
     * plain load, may change what the reload would read. */
    if (info == NULL || (info->effects.writes & PEEP_REG_HL) != 0)
        return 0;
    if (info->effects.unknown &&
        ((info->left.registers | info->right.registers) & PEEP_REG_HL) != 0)
        return 0;
    if (info->opcode != PEEP_OPCODE_LD &&
        ((info->left.frame_offset_valid &&
          (info->left.frame_offset == off_lo ||
           info->left.frame_offset == off_hi)) ||
         (info->right.frame_offset_valid &&
          (info->right.frame_offset == off_lo ||
           info->right.frame_offset == off_hi))))
        return 0;
    strip_peep_comment_copy(tmp, s);
    if (starts_label(tmp))          return 0;
    if (strncmp(tmp, "ld l,",   5) == 0) return 0;
    if (strncmp(tmp, "ld h,",   5) == 0) return 0;
    if (strncmp(tmp, "ld hl,",  6) == 0) return 0;
    if (strncmp(tmp, "add hl,", 7) == 0) return 0;
    if (strncmp(tmp, "sbc hl,", 7) == 0) return 0;
    if (strncmp(tmp, "adc hl,", 7) == 0) return 0;
    if (strcmp (tmp, "inc hl")      == 0) return 0;
    if (strcmp (tmp, "dec hl")      == 0) return 0;
    if (strcmp (tmp, "pop hl")      == 0) return 0;
    if (strcmp (tmp, "ex de,hl")    == 0) return 0;
    if (strcmp (tmp, "ex (sp),hl")  == 0) return 0;
    if (strcmp (tmp, "exx")         == 0) return 0;
    if (strncmp(tmp, "jp ",   3) == 0) return 0;
    if (strncmp(tmp, "jr ",   3) == 0) return 0;
    if (strncmp(tmp, "call ", 5) == 0) return 0;
    if (strcmp (tmp, "ret")       == 0) return 0;
    if (strncmp(tmp, "ret ",  4) == 0) return 0;
    /* Writes to the stored memory slots */
    sprintf(store_lo, "ld (ix%+d),", off_lo);
    sprintf(store_hi, "ld (ix%+d),", off_hi);
    if (strncmp(tmp, store_lo, strlen(store_lo)) == 0) return 0;
    if (strncmp(tmp, store_hi, strlen(store_hi)) == 0) return 0;
    return 1;
}

static int byte_slot_reload_safe_intervening(int line)
{
    const PeepLineInfo *info = peep_line_info(line);

    return info != NULL &&
           (info->kind == PEEP_LINE_INSTRUCTION ||
            info->kind == PEEP_LINE_BLANK ||
            info->kind == PEEP_LINE_COMMENT) &&
           !info->effects.unknown &&
           !info->effects.control_flow &&
           (info->effects.writes & PEEP_REG_HL) == 0 &&
           (info->effects.memory_written & PEEP_MEM_FRAME) == 0;
}

static int pass_remove_ix_store_reload_hl(void)
{
    int i, j, off, changed = 0;
    char expected_lo[64], expected_hi[64];

    for (i = 0; i + 3 < nlines; i++) {
        if (!peep_parse_st_ix_pair(lines[i], lines[i + 1], &off)) continue;
        sprintf(expected_lo, "ld l,(ix%+d)", off);
        sprintf(expected_hi, "ld h,(ix%+d)", off + 1);
        for (j = i + 2; j < nlines && j <= i + 10; j++) {
            if (eq(j, expected_lo)) {
                if (j + 1 < nlines && eq(j + 1, expected_hi)) {
                    delete_n(j, 2);
                    changed = 1;
                    if (i > 0) i--;
                }
                break;
            }
            if (!hl_store_reload_safe_intervening(j, off, off + 1))
                break;
        }
    }
    for (i = 0; i + 1 < nlines; ++i) {
        char clean[MAX_LINE];
        char *end;

        if (strstr(lines[i], ";@dcc.mir byte-slot") == NULL)
            continue;
        strip_peep_comment_copy(clean, lines[i]);
        if (strncmp(clean, "ld (ix", 6) != 0)
            continue;
        off = (int)strtol(clean + 6, &end, 10);
        if (*end != ')' || end[1] != ',' ||
            end[2] != 'l' || end[3] != 0)
            continue;
        sprintf(expected_lo, "ld l,(ix%+d)", off);
        for (j = i + 1; j < nlines && j <= i + 10; ++j) {
            if (eq(j, expected_lo)) {
                delete_n(j, 1);
                changed = 1;
                if (i > 0)
                    --i;
                break;
            }
            if (!byte_slot_reload_safe_intervening(j))
                break;
        }
    }
    return changed;
}


static int count_jumps_to_label(const char *label)
{
    int k, count = 0;
    char lab[128], cond[16];
    for (k = 0; k < nlines; k++) {
        if (peep_parse_any_cond_jump(lines[k], cond, lab) && strcmp(lab, label) == 0)
            count++;
        else if (peep_parse_jp_uncond_label(lines[k], lab) && strcmp(lab, label) == 0)
            count++;
    }
    return count;
}

static int pass_bool_from_cmp(void)
{
    int i, changed = 0;
    char ltrue[128], lexit[128], cond[16], new_jp[256];
    const char *inv_cond;

    for (i = 0; i + 5 < nlines; i++) {
        if (!peep_parse_any_cond_jump(lines[i], cond, ltrue)) continue;
        if (!eq(i + 1, "ld hl,0")) continue;
        if (!peep_parse_jp_uncond_label(lines[i + 2], lexit)) continue;
        if (!line_is_label_name(i + 3, ltrue)) continue;
        if (!eq(i + 4, "ld hl,1")) continue;
        if (!line_is_label_name(i + 5, lexit)) continue;
        if (strcmp(ltrue, lexit) == 0) continue;
        /* Only safe to delete Ltrue: if no other jump targets it */
        if (count_jumps_to_label(ltrue) != 1) continue;
        inv_cond = peep_inverse_cond(cond);
        if (!inv_cond) continue;
        peep_make_cond_jump(new_jp, sizeof(new_jp), inv_cond, lexit);
        replace1_tagged(i, "ld hl,0", "bool_from_cmp");
        replace1(i + 1, new_jp);
        replace1(i + 2, "inc l");
        delete_n(i + 3, 2);
        changed = 1;
        if (i > 0) i--;
    }
    return changed;
}

/* Return 1 if the flags set by inc (ix+d) — Z, S, H, PV but NOT C — are
 * guaranteed dead at `start` (i.e. overwritten before any conditional branch
 * that reads them).  Returns 0 when uncertain (conservative). */
static int flags_dead_from(int start)
{
    int j;
    char tmp[MAX_LINE];
    for (j = start; j < start + 20 && j < nlines; j++) {
        strip_peep_comment_copy(tmp, lines[j]);
        /* Label: flags may arrive from a different path — stop scanning */
        if (starts_label(tmp)) return 0;
        /* Instructions that clobber Z/S/H/PV before any branch can read them */
        if (strncmp(tmp, "or ",   3) == 0) return 1;
        if (strcmp (tmp, "or a")    == 0)  return 1;
        if (strncmp(tmp, "and ",  4) == 0) return 1;
        if (strncmp(tmp, "xor ",  4) == 0) return 1;
        if (strncmp(tmp, "cp ",   3) == 0) return 1;
        if (strncmp(tmp, "add a,",6) == 0) return 1;
        if (strncmp(tmp, "sub ",  4) == 0) return 1;
        if (strncmp(tmp, "sbc a,",6) == 0) return 1;
        if (strncmp(tmp, "adc a,",6) == 0) return 1;
        if (strncmp(tmp, "sbc hl,",7)== 0) return 1;
        if (strncmp(tmp, "call ", 5) == 0) return 1;  /* callee overwrites flags */
        /* Conditional branches that read the flags inc modifies */
        if (strncmp(tmp, "jp z,",  5) == 0) return 0;
        if (strncmp(tmp, "jp nz,", 6) == 0) return 0;
        if (strncmp(tmp, "jp m,",  5) == 0) return 0;
        if (strncmp(tmp, "jp p,",  5) == 0) return 0;
        if (strncmp(tmp, "jp pe,", 6) == 0) return 0;
        if (strncmp(tmp, "jp po,", 6) == 0) return 0;
        if (strncmp(tmp, "jr z,",  5) == 0) return 0;
        if (strncmp(tmp, "jr nz,", 6) == 0) return 0;
        if (strncmp(tmp, "call z,",  7) == 0) return 0;
        if (strncmp(tmp, "call nz,", 8) == 0) return 0;
        if (strncmp(tmp, "ret z",  5) == 0) return 0;
        if (strncmp(tmp, "ret nz", 6) == 0) return 0;
        if (strncmp(tmp, "ret m",  5) == 0) return 0;
        if (strncmp(tmp, "ret p",  5) == 0) return 0;
        if (strncmp(tmp, "ret pe", 6) == 0) return 0;
        if (strncmp(tmp, "ret po", 6) == 0) return 0;
    }
    return 0;  /* conservative: scan limit exceeded or unknown */
}

/* Replace the 16-bit post-increment-through-stack pattern:
 *   push hl / ld l,(ix+N) / ld h,(ix+N+1) /
 *   push hl / inc hl / ld (ix+N),l / ld (ix+N+1),h / pop hl
 * with:
 *   push hl / ld l,(ix+N) / ld h,(ix+N+1) /
 *   inc (ix+N) / jr nz,Lskip / inc (ix+N+1) / Lskip:
 *
 * After the pattern HL still holds the old (pre-increment) value of (ix+N),
 * as required by the callers (e.g. "in = &code[pc++]").
 * Saves 35T in the common (no-carry) case.  Only applied when the flags
 * set by inc (ix+N) are dead before any conditional branch (flags_dead_from). */

/* Fold `cp N; jp z, L1; jp nc, L2; L1:` into `cp N+1; jp nc, L2; L1:`.
 * Both forms mean "if A <= N, fall through to L1; else goto L2".
 * Eliminates one branch on the hot path; saves 10T.
 * Valid when N < 255 so N+1 stays in the byte range. */

/*
 * Fold unsigned less-than-or-equal compare:
 *
 *   cp N
 *   jp z, LABEL     ; jump if A == N
 *   jp c, LABEL     ; jump if A < N  (same label)
 *
 * Combined: jump when A <= N, i.e. A < N+1.  Becomes:
 *
 *   cp N+1
 *   jp c, LABEL
 */

/*
 * General signed 16-bit compare against a constant: fold the constant's half
 * of the sign bias at compile time.
 *
 * DCC implements a signed compare by flipping bit 15 (xor 8000h) of BOTH
 * operands so a plain unsigned SBC produces the correct signed carry:
 *
 *     ld de,CONST          ld de,(CONST XOR 8000h)
 *     ld a,h               ld a,h
 *     xor 80h              xor 80h
 *     ld h,a          ==>  ld h,a
 *     ld a,d               or a
 *     xor 80h              sbc hl,de
 *     ld d,a
 *     or a
 *     sbc hl,de
 *
 * When the right operand is a compile-time constant held in DE, its bias is a
 * constant too: biasing DE at run time (ld a,d / xor 80h / ld d,a) is identical
 * to loading the already-biased immediate.  The XOR only affects D (the high
 * byte = bit 15), so E is unchanged, matching ld de,(CONST XOR 8000h).
 *
 * The H bias stays because the left operand is not known here.  This is the
 * general fallback for signed const compares the more specific passes above do
 * not cover (loop-back non-negative counters, low-byte-zero constants,
 * zero-extended bytes).  Those collapse to smaller code and run first; this
 * only fires on what remains.  Saves 3 instructions (4 bytes, ~12 T-states)
 * per site.  Requiring the trailing "or a / sbc hl,de" guarantees the DE value
 * is consumed only by this comparison.
 */
static int pass_signed_cmp_const_bias_fold(void)
{
    int i;
    int changed;
    int imm;
    unsigned int biased;
    char line[128];

    changed = 0;

    for (i = 0; i + 8 < nlines; ++i) {
        if (!peep_parse_ld_de_signed(lines[i], &imm))
            continue;
        if (!eq(i + 1, "ld a,h"))
            continue;
        if (!eq(i + 2, "xor 80h"))
            continue;
        if (!eq(i + 3, "ld h,a"))
            continue;
        if (!eq(i + 4, "ld a,d"))
            continue;
        if (!eq(i + 5, "xor 80h"))
            continue;
        if (!eq(i + 6, "ld d,a"))
            continue;
        if (!eq(i + 7, "or a"))
            continue;
        if (!eq(i + 8, "sbc hl,de"))
            continue;

        biased = ((unsigned int)imm ^ 0x8000u) & 0xffffu;
        sprintf(line, "ld de,%u", biased);
        replace1_tagged(i, line, "signed_cmp_const_bias_fold");
        /* Keep the H bias at i+1..i+3; delete the D bias triple at i+4..i+6. */
        delete_n(i + 4, 3);
        changed = 1;
        if (i > 0)
            --i;
    }

    return changed;
}

/*
 * MIR-shape counterpart of pass_signed_cmp_const_bias_fold just above. The
 * MIR backend materializes both operands into registers before comparing,
 * rather than folding the sign-bias into a compile-time constant the way
 * legacy's codegen does, so a signed comparison against a constant comes
 * out as:
 *
 *     ld de,IMM            ld de,BIASED_IMM
 *     ex de,hl             ex de,hl
 *     ld a,h          ==>  ld a,d
 *     xor 128              xor 128
 *     ld h,a               ld d,a
 *     ld a,d               or a
 *     xor 128              sbc hl,de
 *     ld d,a
 *     or a
 *     sbc hl,de
 *
 * instead of the already-biased-constant form the pass above recognizes.
 * Two differences keep that pass from matching this shape at all: the
 * extra `ex de,hl`, and `xor 128` vs `xor 80h` - the identical value (0x80,
 * the sign bit), but a decimal literal here instead of the hex literal
 * that pass's string match requires.
 *
 * The ex de,hl means the two bias triples bias the OPPOSITE operands from
 * what their register names suggest at a glance, and from what the
 * legacy-shape pass above folds: ld de,IMM / ex de,hl puts the constant in
 * HL and the variable in DE, so the H-bias triple (ld a,h/xor 128/ld h,a)
 * biases the CONSTANT, and the D-bias triple biases the VARIABLE. A first
 * version of this pass got that backwards - kept the (pointless, foldable)
 * H-bias and deleted the (required, runtime) D-bias, silently miscomputing
 * every such comparison. Confirmed via tests/tstring.c: `argc > 1 ? ... :
 * ...` failed with cascading garbage output starting at the very next
 * memcpy/memcmp test, caught by the full suite (not by hand-tracing the
 * fold's logic closely enough the first time, which is exactly why the
 * fix below was re-verified against the fold's actual operand each was
 * biasing, not just pattern-matched against the sibling pass's shape).
 *
 * Correct fold: pre-bias the constant in the ld de line, before the swap
 * (constant known at compile time, so its own bias can happen there);
 * delete the now-redundant H-bias triple; leave the ex de,hl and the
 * D-bias triple untouched, since the D-bias operates on the variable and
 * must still happen at runtime. Does not attempt to also remove the ex
 * de,hl - doing that would require swapping sbc hl,de's operand order too,
 * which flips the sense of every flag the branch after it tests; not
 * worth the risk for one more instruction when this already saves 3 per
 * site (the H-bias triple), matching the sibling pass's own savings.
 */
static int pass_signed_cmp_const_bias_fold_mir(void)
{
    int i;
    int changed;
    int imm;
    unsigned int biased;
    char line[128];

    changed = 0;

    for (i = 0; i + 9 < nlines; ++i) {
        if (!peep_parse_ld_de_signed(lines[i], &imm))
            continue;
        if (!eq(i + 1, "ex de,hl"))
            continue;
        if (!eq(i + 2, "ld a,h"))
            continue;
        if (!eq(i + 3, "xor 128"))
            continue;
        if (!eq(i + 4, "ld h,a"))
            continue;
        if (!eq(i + 5, "ld a,d"))
            continue;
        if (!eq(i + 6, "xor 128"))
            continue;
        if (!eq(i + 7, "ld d,a"))
            continue;
        if (!eq(i + 8, "or a"))
            continue;
        if (!eq(i + 9, "sbc hl,de"))
            continue;

        biased = ((unsigned int)imm ^ 0x8000u) & 0xffffu;
        sprintf(line, "ld de,%u", biased);
        replace1_tagged(i, line, "signed_cmp_const_bias_fold_mir");
        /* Delete only the now-redundant H-bias triple (i+2..i+4), which
         * biases the constant this fold already pre-biased above. Leave
         * ex de,hl (i+1) and the D-bias triple (i+5..i+7, which biases the
         * variable and must still run at runtime) untouched. */
        delete_n(i + 2, 3); /* ld a,h / xor 128 / ld h,a */
        changed = 1;
        if (i > 0)
            --i;
    }

    return changed;
}

static int signed_zero_branch_emit(char out[][160], int *nout,
                                   const char *cond, const char *label,
                                   int *last_test)
{
    char jump_cond[8];
    int test_kind;

    if (!strcmp(cond, "z") || !strcmp(cond, "nz")) {
        test_kind = 1;
        strcpy(jump_cond, cond);
    } else if (!strcmp(cond, "c")) {
        test_kind = 2;
        strcpy(jump_cond, "nz");
    } else if (!strcmp(cond, "nc")) {
        test_kind = 2;
        strcpy(jump_cond, "z");
    } else {
        return 0;
    }

    if (*last_test != test_kind) {
        if (test_kind == 1) {
            strcpy(out[(*nout)++], "ld a,h");
            strcpy(out[(*nout)++], "or l");
        } else {
            strcpy(out[(*nout)++], "bit 7,h");
        }
        *last_test = test_kind;
    }

    sprintf(out[(*nout)++], "jp %s, %s", jump_cond, label);
    return 1;
}

/*
 * After pass_signed_cmp_const_bias_fold, a signed comparison against zero is:
 *
 *   ld de,32768
 *   ld a,h
 *   xor 80h
 *   ld h,a
 *   or a
 *   sbc hl,de
 *   jp cc,L
 *
 * The subtract's useful facts are just: Z iff HL was zero, C iff signed HL
 * was negative.  Use a direct zero test for z/nz branches and a sign-bit test
 * for c/nc branches.  Handle up to two adjacent conditional jumps because DCC
 * commonly emits combined relation tests such as z+c for <=.
 */
static int pass_signed_zero_branch(void)
{
    int i;
    int changed;

    changed = 0;

    for (i = 0; i + 6 < nlines; ++i) {
        char cond1[16];
        char cond2[16];
        char lab1[128];
        char lab2[128];
        char unused_lab[128];
        char out[6][160];
        int ncond;
        int nout;
        int last_test;
        int k;

        if (!eq(i, "ld de,32768"))
            continue;
        if (!eq(i + 1, "ld a,h"))
            continue;
        if (!eq(i + 2, "xor 80h"))
            continue;
        if (!eq(i + 3, "ld h,a"))
            continue;
        if (!eq(i + 4, "or a"))
            continue;
        if (!eq(i + 5, "sbc hl,de"))
            continue;
        if (!peep_parse_any_cond_jump(lines[i + 6], cond1, lab1))
            continue;

        ncond = 1;
        if (i + 7 < nlines && peep_parse_any_cond_jump(lines[i + 7], cond2, lab2)) {
            ncond = 2;
            if (i + 8 < nlines && peep_parse_any_cond_jump(lines[i + 8], cond2, unused_lab))
                continue;
        }

        nout = 0;
        last_test = 0;
        if (!signed_zero_branch_emit(out, &nout, cond1, lab1, &last_test))
            continue;
        if (ncond == 2 && !signed_zero_branch_emit(out, &nout, cond2, lab2, &last_test))
            continue;

        replace1_tagged(i, out[0], "signed_zero_branch");
        for (k = 1; k < nout; ++k)
            replace1(i + k, out[k]);
        delete_n(i + nout, 6 + ncond - nout);

        changed = 1;
        if (i > 0)
            --i;
    }

    return changed;
}






/*
 * pass_minmax_pack_args:
 *
 * MinMax takes 4 ttt_t (uint8_t) parameters: alpha, beta, depth, move.
 * DCC passes each as a 16-bit word with H=0, using 4 pushes (8 bytes).
 * We can pack them into 2 words like ZCC does, saving ~46T per recursive call.
 *
 * New stack layout (low offset = top of stack = most-recently pushed):
 *   ix+4 = L of push hl = alpha (was ix+4)
 *   ix+5 = H of push hl = beta  (was ix+6)
 *   ix+6 = C of push bc = depth (was ix+8)
 *   ix+7 = B of push bc = move  (was ix+10)
 *
 * Phase 1: translate all frame accesses inside _MinMax (and _FindSolution).
 * Phase 2: transform the recursive self-call from 4 separate pushes to 2 packed.
 * Phase 3: transform FindSolution's call to MinMax to match the new convention.
 *
 * All three phases run in sequence within a single pass function.
 *
 * Guard: only runs while (ix+10) references still exist in _MinMax.
 * After phase 1 fires, (ix+10) is gone and the guard prevents re-firing.
 */


  /* pass_minmax_pack_call */



/*
 * Detect a sequential byte-store loop that initialises a global array to a
 * constant value, and replace it with LDIR (block move).  The pattern is:
 *
 *   Lhead:
 *     ld l,(ix-A)  ld h,(ix-A-1)   ; index variable
 *     ld de,SIZE
 *     or a
 *     sbc hl,de
 *     jp z, Lbody
 *     jp c, Lbody
 *     jp Lexit
 *   Lbody:
 *     ld l,(ix-A)  ld h,(ix-A-1)
 *     ld de,SYM                     ; array base (global symbol)
 *     add hl,de
 *     ld (hl),CONST                 ; small non-negative constant
 *   [Linc:]
 *     inc (ix-A)
 *     jp nz, Lnext
 *     inc (ix-A-1)
 *   Lnext:
 *     jp Lhead
 *   Lexit:
 *
 * Replaced with (only valid when the index starts from 0):
 *
 *     ld hl,SYM
 *     ld (hl),CONST
 *     ld de,SYM+1
 *     ld bc,SIZE
 *     ldir
 *
 * To verify the index starts at 0 we look for the pattern
 * "ld hl,0 / ld (ix-A),l / ld (ix-A-1),h" immediately before Lhead.
 */
int stride_parse_ld_r_ix_neg(const char *s, char r, int *n); /* forward */

/* Rotated-loop counterpart to pass_ldir_memset: recognises the identical
 * "loop stores a constant into every array element" idiom, but in the
 * bottom-tested shape ast_gen_for_stmt emits when it can prove the loop's
 * first iteration is certain (a plain `var = CONST; var OP CONST2; var++`
 * header where the entry test is statically known true) - body first, then
 * the increment, then the bound compare branching back to the body. This is
 * a cyclic rotation of the exact same instructions pass_ldir_memset matches
 * (store, increment, compare, in a different order around the back-edge),
 * not a new idiom, so it produces the identical LDIR replacement. */

/*
 * Parse "ld R,(ix-N)" extracting N (positive int). R is a single register
 * character ('l','h','e','d'). Returns 1 on success.
 */
int stride_parse_ld_r_ix_neg(const char *s, char r, int *n)
{
    char prefix[16];
    const char *p;
    int v;

    sprintf(prefix, "ld %c,(ix-", r);
    if (strncmp(s, prefix, strlen(prefix)) != 0)
        return 0;
    p = s + strlen(prefix);
    if (*p < '0' || *p > '9')
        return 0;
    v = 0;
    while (*p >= '0' && *p <= '9')
        v = v * 10 + (*p++ - '0');
    if (*p != ')' || p[1] != 0 || v <= 0)
        return 0;
    *n = v;
    return 1;
}

/* Parse "ld (ix-N),R" extracting N. Returns 1 on success. */
static int stride_parse_ld_ix_neg_r(const char *s, char r, int *n)
{
    char suffix[8];
    const char *p;
    int v;

    if (strncmp(s, "ld (ix-", 7) != 0)
        return 0;
    p = s + 7;
    if (*p < '0' || *p > '9')
        return 0;
    v = 0;
    while (*p >= '0' && *p <= '9')
        v = v * 10 + (*p++ - '0');
    sprintf(suffix, "),%c", r);
    if (strcmp(p, suffix) != 0 || v <= 0)
        return 0;
    *n = v;
    return 1;
}

/*
 * Convert a stride-indexed inner loop into a pointer-walk loop.
 *
 * Detects the pattern:
 *
 *   LH:
 *     ld l,(ix-A)  ld h,(ix-A-1)    ; index variable (lo/hi)
 *     ld de,CONST                    ; upper bound
 *     or a
 *     sbc hl,de
 *     jp z, LB
 *     jp c, LB                       ; ≤ CONST → body
 *     jp LE                          ; > CONST → exit
 *   LB:
 *     ld l,(ix-A)  ld h,(ix-A-1)    ; reload index
 *     ld de,SYM                      ; array base (global symbol)
 *     add hl,de
 *     ld (hl),0                      ; array[k] = 0
 *   [LI:]
 *     ld l,(ix-A)  ld h,(ix-A-1)    ; reload index
 *     ld e,(ix-B)  ld d,(ix-B-1)    ; stride
 *     add hl,de
 *     ld (ix-A),l  ld (ix-A-1),h    ; store updated index
 *     jp LH
 *   LE:
 *
 * Replaces it with a pointer-walk that keeps ptr in HL, stride in DE,
 * and end address in BC — eliminating the three IX-relative reloads
 * per iteration:
 *
 *     ld e,(ix-B)  ld d,(ix-B-1)    ; DE = stride
 *     ld l,(ix-A)  ld h,(ix-A-1)    ; HL = initial index
 *     ld bc,SYM                      ; BC = array base
 *     add hl,bc                      ; HL = initial ptr
 *     ld bc,SYM+CONST+1              ; BC = end address
 *     push hl / or a / sbc hl,bc / pop hl
 *     jp nc,LE                       ; skip loop if ptr >= end
 *   LH:
 *     ld (hl),0
 *     add hl,de
 *     push hl / or a / sbc hl,bc / pop hl
 *     jp c,LH
 *   LE:
 */



/*
 * pass_reuse_sbc_result_for_flagcheck_rotated:
 *
 * Rotated-loop counterpart to pass_reuse_sbc_result_for_flagcheck above. In a
 * rotated loop the bound compare sits at the BOTTOM, branching back to the
 * body at the TOP - so unlike the non-rotated case, the compare does not
 * unconditionally precede every use of the body's address computation: the
 * very first iteration reaches the body by falling out of the loop's init,
 * never through the compare. Reusing the compare's leftover HL therefore
 * needs an extra one-time "prime" load right after the init, computing the
 * same HL value the compare would have produced, so every entry into the
 * body - first iteration included - sees consistent state. Restricted to a
 * zero literal loop index (the same restriction pass_ldir_memset_rotated
 * relies on), so the prime is always the constant -(N+1).
 *
 * Matches (compare block, found first, scanning backward from there):
 *   Lbody:
 *     ld l,(ix-K) / ld h,(ix-K-1)
 *     ld de,SYM (global symbol)
 *     add hl,de
 *     ld a,(hl)
 *     or a
 *     jp z/nz,LDEST
 *     ...
 *   ld l,(ix-K) / ld h,(ix-K-1)
 *   ld de,N
 *   ld a,h / xor 80h / ld h,a / ld a,d / xor 80h / ld d,a   ; signed bias
 *   or a
 *   sbc hl,de
 *   jp z,Lbody
 *   jp c,Lbody
 *
 * immediately preceded (within the loop init, found by backward scan from
 * Lbody) by:
 *   ld hl,0
 *   ld (ix-K),l
 *   ld (ix-K-1),h
 *
 * Rewrites all three regions: the compare drops its signed bias and jp z
 * branch (unsigned N+1 folds both into a single "sbc hl,de; jp c,Lbody"),
 * the body's index reload + array-base add becomes a single "ld de,SYM+N+1;
 * add hl,de" reusing HL, and the init gains one extra "ld hl,-(N+1)" line so
 * the first entry into the body sees the same HL the compare would have left.
 */







/* Whole-file store count for a word-sized (int/pointer) global - used to
 * prove a repeated "ld hl,(NAME)" reload's value can't have changed between
 * two occurrences in the same hazard-free segment (see
 * pass_cache_global_word_reload below): if NAME is stored to (via
 * "ld (NAME),hl", the only word-store shape this codegen emits) at most
 * once in the WHOLE file, nothing anywhere - including whatever a call in a
 * *different* segment might do - can ever reassign it again. This is the
 * same "write once, then read-only" assumption dcc_global_scan.c's own
 * whole-file write-once proof already relies on for its (much narrower)
 * global-hoist fast path, just re-derived here textually since dccpeep has
 * no access to that C-source-level analysis. */
/* True if `line` is an older dcc BC priming load (with a leading tab in
 * dcc's own output): "\tld c,(ix%+d)\n" / "\tld b,(ix%+d)\n" -
 * confirmed by grep to be the ONLY place dcc's own codegen ever emits "ld
 * c,(ix" or "ld b,(ix" at all, so this text signature is unambiguous. The
 * comparison below has no leading tab because read_file's own trim() has
 * already stripped it from every line in lines[] by the time any pass sees
 * it - matching every other bare-mnemonic string this file compares
 * against (e.g. line_clobbers_bc's "rst"/"djnz" checks). Used by pass_
 * cache_global_word_reload (below) to recognize that BC is already spoken
 * for by dcc's own codegen from this point in the function onward - see
 * that pass's own use of this for why a purely per-segment view (line_
 * clobbers_bc) isn't enough here. */
/* True if `line` is a compiler-side register claim from dcc covering BC.
 *
 * Two forms are recognised, in order of preference:
 *
 *  1. The explicit "@dcc.reg claim=bc ..." directive emitted by MIR
 *     schedules. This states the register, the scope, the symbol and
 *     what the claim is worth, and - crucially - is paired with an
 *     "@dcc.reg free=bc" directive at the point the candidate's live range
 *     actually ends. Being told is strictly better than inferring: it is
 *     what lets bc_regalloc_claimed_in_range below give a real interval
 *     answer instead of the old "claimed once, claimed for the rest of the
 *     function" approximation.
 *
 *  2. The legacy text signature "ld c,(ix" / "ld b,(ix", the priming pair
 *     dcc emits for a local/param candidate, plus the older bare
 *     "@dcc-regalloc-bc-prime" marker used for globals. Kept because it
 *     costs nothing and fails safe: a claim inferred this way simply has
 *     no matching free, so it falls back to exactly the old whole-function
 *     behaviour rather than to something unsound. */
static int line_is_regalloc_bc_priming(const char *line)
{
    char clean[MAX_LINE];

    if (strstr(line, "@dcc.reg claim=bc") != NULL)
        return 1;
    if (strstr(line, "@dcc-regalloc-bc-prime") != NULL)
        return 1;
    strip_peep_comment_copy(clean, line);
    return strncmp(clean, "ld c,(ix", 8) == 0 || strncmp(clean, "ld b,(ix", 8) == 0;
}

/* True if `line` ends a compiler-side BC claim. */
static int line_is_regalloc_bc_release(const char *line)
{
    return strstr(line, "@dcc.reg free=bc") != NULL;
}

static unsigned peep_register_name_mask(const char *name, size_t length)
{
    if (length == 1) {
        switch (name[0]) {
        case 'a': return PEEP_REG_A;
        case 'b': return PEEP_REG_B;
        case 'c': return PEEP_REG_C;
        case 'd': return PEEP_REG_D;
        case 'e': return PEEP_REG_E;
        case 'h': return PEEP_REG_H;
        case 'l': return PEEP_REG_L;
        default: return 0;
        }
    }
    if (length == 2 && !strncmp(name, "bc", 2))
        return PEEP_REG_BC;
    if (length == 2 && !strncmp(name, "de", 2))
        return PEEP_REG_DE;
    if (length == 2 && !strncmp(name, "hl", 2))
        return PEEP_REG_HL;
    if (length == 2 && !strncmp(name, "ix", 2))
        return PEEP_REG_IX;
    if (length == 2 && !strncmp(name, "iy", 2))
        return PEEP_REG_IY;
    if (length == 2 && !strncmp(name, "sp", 2))
        return PEEP_REG_SP;
    if (length == 5 && !strncmp(name, "hl:de", 5))
        return PEEP_REG_HL | PEEP_REG_DE;
    if (length == 5 && !strncmp(name, "bc:iy", 5))
        return PEEP_REG_BC | PEEP_REG_IY;
    return 0;
}

static unsigned peep_register_directive_mask(
    const char *line, const char *directive)
{
    const char *name = strstr(line, directive);
    const char *end;

    if (name == NULL)
        return 0;
    name += strlen(directive);
    end = name;
    while ((*end >= 'a' && *end <= 'z') || *end == ':')
        ++end;
    return peep_register_name_mask(name, (size_t)(end - name));
}

int peep_register_claimed_in_range(unsigned mask, int begin, int end)
{
    int func_start, func_end;
    unsigned live = 0;
    int i;

    if (mask == 0)
        return 0;
    if (begin < 0)
        begin = 0;
    if (end > nlines)
        end = nlines;
    if (begin >= end)
        return 0;
    find_function_bounds_any(begin, &func_start, &func_end);
    if (func_end < end)
        end = func_end;
    for (i = func_start; i < end; ++i) {
        unsigned released = peep_register_directive_mask(
            lines[i], "@dcc.reg free=");
        unsigned claimed = peep_register_directive_mask(
            lines[i], "@dcc.reg claim=");

        live &= ~released;
        live |= claimed;
        if ((mask & PEEP_REG_BC) != 0 &&
            claimed == 0 &&
            line_is_regalloc_bc_priming(lines[i]))
            live |= PEEP_REG_BC;
        if ((live & mask) != 0 && i >= begin) {
            if (getenv("DCCPEEP_REGISTER_REPORT") != NULL)
                fprintf(stderr,
                        "register-blocked reason=claim mask=%x "
                        "begin=%d end=%d line=%d live=%x\n",
                        mask, begin, end, i, live);
            return 1;
        }
    }
    return 0;
}

int peep_register_claimed_from(unsigned mask, int at)
{
    int func_start, func_end;

    find_function_bounds_any(at, &func_start, &func_end);
    return peep_register_claimed_in_range(mask, at, func_end);
}

int peep_register_claimed_in_file(unsigned mask)
{
    int i;

    for (i = 0; i < nlines; ++i)
        if ((peep_register_directive_mask(
                 lines[i], "@dcc.reg claim=") & mask) != 0)
            return 1;
    return 0;
}

static void peep_report_register_directives(void)
{
    int i;

    if (getenv("DCCPEEP_REGISTER_REPORT") == NULL)
        return;
    for (i = 0; i < nlines; ++i) {
        unsigned claimed = peep_register_directive_mask(
            lines[i], "@dcc.reg claim=");
        unsigned released = peep_register_directive_mask(
            lines[i], "@dcc.reg free=");

        if (claimed != 0)
            fprintf(stderr,
                    "register-claim action=claim line=%d mask=%x\n",
                    i, claimed);
        if (released != 0)
            fprintf(stderr,
                    "register-claim action=free line=%d mask=%x\n",
                    i, released);
    }
}

int peep_register_available_in_range(
    unsigned mask, int begin, int end, const char *own_tag)
{
    int i;

    if (peep_register_claimed_in_range(mask, begin, end))
        return 0;
    if (begin < 0)
        begin = 0;
    if (end > nlines)
        end = nlines;
    for (i = begin; i < end; ++i) {
        const PeepLineInfo *info;

        if (own_tag != NULL && strstr(lines[i], own_tag) != NULL)
            continue;
        info = peep_line_info(i);
        if (info == NULL || info->kind != PEEP_LINE_INSTRUCTION)
            continue;
        if (info->effects.unknown) {
            if (getenv("DCCPEEP_REGISTER_REPORT") != NULL)
                fprintf(stderr,
                        "register-blocked reason=unknown mask=%x "
                        "begin=%d end=%d line=%d\n",
                        mask, begin, end, i);
            return 0;
        }
        if (((info->effects.reads | info->effects.writes) & mask) != 0) {
            if (getenv("DCCPEEP_REGISTER_REPORT") != NULL)
                fprintf(stderr,
                        "register-blocked reason=liveness mask=%x "
                        "begin=%d end=%d line=%d reads=%x writes=%x\n",
                        mask, begin, end, i,
                        info->effects.reads, info->effects.writes);
            return 0;
        }
    }
    return 1;
}

/* Does dcc's own compiler-side BC reservation cover ANY line in
 * [begin,end)?
 *
 * This is the query every dccpeep pass that wants to write into B, C or BC
 * really needs, and the one the old point-valued bc_regalloc_claimed_before
 * could only approximate. It walks forward from the start of the enclosing
 * function tracking claim/free directives, so a claim that dcc has
 * explicitly released - a loop-scoped candidate whose loop has ended - stops
 * blocking every later line in that function. That single change is the
 * largest source of recovered opportunity here: a 20-line loop claim in a
 * 400-line function used to forfeit BC for the other 380 lines, so
 * pass_cache_global_word_reload, pass_cache_ix_local_word_reload, and
 * pass_hoist_index_ptr_to_bc all declined regions where BC was in fact
 * dead.
 *
 * A claim with no matching free (a whole-function candidate, or one
 * inferred from the legacy text signature) stays live to the end of the
 * function, preserving the previous behaviour exactly for those cases.
 * Callers must pass the true span they intend to modify, not just its first
 * line: with intervals in play, an unclaimed start no longer implies an
 * unclaimed remainder. */
int bc_regalloc_claimed_in_range(int begin, int end)
{
    return peep_register_claimed_in_range(
        PEEP_REG_BC, begin, end);
}

/* Point form of the range query above, kept for the callers whose affected
 * span really is a single line. Everything with a wider span must use
 * bc_regalloc_claimed_in_range and pass that span, or it will miss a claim
 * that opens partway through it. */
int bc_regalloc_claimed_before(int at)
{
    return bc_regalloc_claimed_in_range(at, at + 1);
}

/* "Is BC spoken for anywhere from `at` to the end of its function?" - the
 * right question for a pass that inserts priming at `at` and then relies on
 * BC staying its own for the remainder of the body (the loop-registerisation
 * passes, which have no cheap upper bound on where the promoted value is
 * last read).
 *
 * Strictly safer than the point query these callers used before: that only
 * looked at claims already open at `at`, so a claim dcc opened LATER in the
 * same function was invisible to it. It is also strictly more permissive
 * where it matters, because a claim that dcc has already released before
 * `at` no longer counts - which is the whole point of the free directive. */
int bc_regalloc_claimed_from(int at)
{
    return peep_register_claimed_from(PEEP_REG_BC, at);
}

/* Is line `k` inside a dcc BC claim that dcc explicitly RELEASES - i.e. one
 * with a matching "@dcc.reg free=bc" directive?
 *
 * This is what lets the whole-function "is B or C touched anywhere?" gates
 * become precise without becoming unsafe. Those gates exist to catch
 * whole-function BC reservations made by other passes, which they detect by
 * the blunt proxy of any B/C mention anywhere in the body. dcc's own
 * loop-scoped priming and uses trip that proxy - "ld c,(ix+d)", "ld l,c" and
 * friends are all B/C mentions - so a single promoted loop used to disqualify
 * BC caching for the entire rest of the function even though dcc had already
 * told us, via the free directive, precisely where that value dies.
 *
 * Only CLOSED intervals qualify. A whole-function claim (scope=func) emits no
 * free and so is never skipped, and neither is a claim inferred from the
 * legacy text signature, which likewise has no free - both keep their old,
 * fully conservative treatment. Any B/C use that is not inside a span dcc has
 * both claimed and released still counts, so an unrelated pass's reservation
 * is as visible as it ever was. */
int line_in_released_bc_claim(int k)
{
    int func_start, func_end;
    int i, open_at;

    if (k < 0 || k >= nlines)
        return 0;
    find_function_bounds_any(k, &func_start, &func_end);

    open_at = -1;
    for (i = func_start; i < func_end; i++) {
        if (line_is_regalloc_bc_release(lines[i])) {
            if (open_at >= 0 && k >= open_at && k <= i)
                return 1;
            open_at = -1;
            continue;
        }
        if (line_is_regalloc_bc_priming(lines[i]) && open_at < 0)
            open_at = i;
    }
    return 0;
}

/* Has dcc claimed IY anywhere in this assembly file? This remains useful
 * local-contention information: a dccpeep pass must not overlap a compiler
 * IY home in the same file. It is not an ABI proof. A separately peepholed
 * caller is invisible here, so every dccpeep IY borrower also preserves its
 * incoming IY value independently of this answer. */
int dcc_iy_claimed_in_file(void)
{
    return peep_register_claimed_in_file(PEEP_REG_IY);
}

static int line_mentions_sp_token(const char *line)
{
    char clean[MAX_LINE];
    const char *p;

    strip_peep_comment_lower_copy(clean, line);
    p = clean;
    while (*p) {
        if ((p == clean ||
             (!isalnum((unsigned char)p[-1]) && p[-1] != '_')) &&
            p[0] == 's' && p[1] == 'p' &&
            (!isalnum((unsigned char)p[2]) && p[2] != '_'))
            return 1;
        ++p;
    }
    return 0;
}

/* Prove that a stack-saved IY borrow covering [loop_start,loop_end] cannot
 * be entered after the save or exited before the restore. Calls are allowed:
 * IY is callee-saved by the dcc ABI. The body must be a single linear stack
 * path whose explicit pushes and pops balance without ever consuming the
 * saved IY word. All jumps must be the backedge or an optional single restore
 * label immediately after it. */
int iy_loop_borrow_safe(int loop_start, int loop_end,
                        const char *header, const char *exit_target)
{
    int func_start, func_end;
    int exit_line;
    int k;
    int stack_depth;
    char target[128];
    char clean[MAX_LINE];

    if (loop_start < 0 || loop_end <= loop_start || header == NULL)
        return 0;
    find_function_bounds_any(loop_start, &func_start, &func_end);
    if (loop_end >= func_end ||
        !loop_body_internal_labels_safe(loop_start + 1, loop_end))
        return 0;

    exit_line = -1;
    if (exit_target != NULL) {
        exit_line = find_label_line_in_range(exit_target, func_start, func_end);
        if (exit_line != loop_end + 1)
            return 0;
        strip_peep_comment_copy(clean, lines[loop_end]);
        if (!jump_target_any(clean, target) || strcmp(target, header) != 0 ||
            strchr(clean, ',') != NULL)
            return 0;
    }

    for (k = func_start; k < func_end; ++k) {
        if (!jump_target_any(lines[k], target))
            continue;
        if (strcmp(target, header) == 0 &&
            (k <= loop_start || k > loop_end))
            return 0;
        if (exit_target != NULL && strcmp(target, exit_target) == 0 &&
            (k <= loop_start || k > loop_end))
            return 0;
    }

    stack_depth = 0;
    for (k = loop_start + 1; k <= loop_end; ++k) {
        const PeepLineInfo *info;

        if (jump_target_any(lines[k], target)) {
            if ((strcmp(target, header) == 0 ||
                 (exit_target != NULL && strcmp(target, exit_target) == 0)) &&
                stack_depth == 0)
                continue;
            return 0;
        }

        info = peep_line_info(k);
        if (info != NULL && info->opcode == PEEP_OPCODE_CALL)
            continue;
        if (info != NULL && info->opcode == PEEP_OPCODE_PUSH) {
            ++stack_depth;
            continue;
        }
        if (info != NULL && info->opcode == PEEP_OPCODE_POP) {
            if (--stack_depth < 0)
                return 0;
            continue;
        }
        if (info != NULL && info->effects.control_flow)
            return 0;
        if (info != NULL &&
            ((((info->effects.reads | info->effects.writes) & PEEP_REG_SP) != 0) ||
             (((info->effects.memory_read | info->effects.memory_written) &
               PEEP_MEM_STACK) != 0)))
            return 0;
        strip_peep_comment_lower_copy(clean, lines[k]);
        if (!strncmp(clean, "djnz", 4) || line_mentions_sp_token(lines[k]))
            return 0;
    }

    return stack_depth == 0;
}

static int global_write_count_in_file(const char *name)
{
    int i, n;
    char sym[128];

    n = 0;
    for (i = 0; i < nlines; i++) {
        if (peep_parse_ld_paren_sym_hl(lines[i], sym) && !strcmp(sym, name))
            n++;
    }
    return n;
}

/* Is `name` stored to (via "ld (name),hl") anywhere in [start,end)? Even a
 * symbol with at most one store in the WHOLE file (see
 * global_write_count_in_file) is not a safe cache candidate if that one
 * store falls INSIDE the very segment being cached - e.g.
 * tests/tforblk.c's static_shadows_auto: `x++; inner = x;` on a
 * function-static compiles to read/inc/store/read, and the store sits
 * between the two reads. global_write_count_in_file alone doesn't catch
 * this (it only proves nothing OUTSIDE this segment can have reassigned
 * the symbol) - this closes the gap by refusing any segment that contains
 * the write itself, mirroring dcc_global_scan.c's own
 * global_text_written_in_function check for its narrower C-source-level
 * version of the same proof. */
/* Can line i store to memory through a register pointer (ld (hl),r,
 * inc (hl), ldir, ...)? */
static int line_may_store_through_pointer(int i)
{
    const PeepLineInfo *info = peep_line_info(i);

    return info != NULL &&
           ((info->effects.memory_written &
             (PEEP_MEM_INDIRECT | PEEP_MEM_OPAQUE)) != 0 ||
            (info->effects.unknown &&
             (info->left.kind == PEEP_OPERAND_INDIRECT ||
              info->right.kind == PEEP_OPERAND_INDIRECT)));
}

static int range_may_store_through_pointer(int start, int end)
{
    int i;

    for (i = start; i < end && i < nlines; i++)
        if (line_may_store_through_pointer(i))
            return 1;
    return 0;
}

/* Does [start,end) take the address of a frame slot, so that a store
 * through a pointer may reach an (ix+d) local?  dcc forms one as
 * "push ix / pop rr" or an "add hl,sp" that is not a frame allocation. */
static int range_takes_frame_address(int start, int end)
{
    char clean[MAX_LINE];
    char next[MAX_LINE];
    int i;

    for (i = start; i < end && i < nlines; i++) {
        strip_peep_comment_copy(clean, lines[i]);
        if (i + 1 < nlines)
            strip_peep_comment_copy(next, lines[i + 1]);
        else
            next[0] = 0;
        if (strcmp(clean, "push ix") == 0 && strncmp(next, "pop ", 4) == 0)
            return 1;
        if (strcmp(clean, "add hl,sp") == 0 && strcmp(next, "ld sp,hl") != 0)
            return 1;
    }
    return 0;
}

/* Can a pointer reach global `base`?  Only if its address is used outside a
 * "(base...)" memory operand, or another module may take it. */
static int global_address_may_escape(const char *base, size_t base_len)
{
    char clean[MAX_LINE];
    int i;

    for (i = 0; i < nlines; i++) {
        const char *mention;
        int declaration;

        strip_peep_comment_copy(clean, lines[i]);
        declaration = strncmp(clean, "public", 6) == 0 ||
                      strncmp(clean, "extrn", 5) == 0;
        for (mention = strstr(clean, base); mention != NULL;
             mention = strstr(mention + 1, base)) {
            const char *before = mention;
            char after = mention[base_len];

            if ((mention > clean && (isalnum((unsigned char)mention[-1]) ||
                                     mention[-1] == '_')) ||
                isalnum((unsigned char)after) || after == '_')
                continue;
            if (declaration) {
                if (!peep_context.options.closed_program)
                    return 1;
                continue;
            }
            if (mention == clean)       /* its label or equ */
                continue;
            while (before > clean && before[-1] == ' ')
                --before;
            if (before == clean || before[-1] != '(')
                return 1;
        }
    }
    return 0;
}

/* Can the global word `name` (SYM or SYM+N) change in [start,end) other than
 * by "ld (name),hl" (symbol_written_in_range)?  A store through a pointer can
 * reach it if its address escapes, and a byte or word store at a nearby
 * offset of the same symbol can overlap it: `p = &m.f5; *p -= ...` wrote
 * m.f5 between two "ld hl,(_m+6)". */
static int global_word_may_change_in_range(const char *name, int start,
                                           int end)
{
    int escapes = -1;
    char base[128];
    size_t base_len = 0;
    int i;

    while (name[base_len] && name[base_len] != '+' && name[base_len] != '-' &&
           base_len + 1 < sizeof(base)) {
        base[base_len] = name[base_len];
        ++base_len;
    }
    base[base_len] = 0;
    for (i = start; i < end && i < nlines; i++) {
        const PeepLineInfo *info = peep_line_info(i);
        const char *mention;

        if (info == NULL)
            continue;
        if (line_may_store_through_pointer(i)) {
            if (escapes < 0)
                escapes = global_address_may_escape(base, base_len);
            if (escapes)
                return 1;
        }
        if ((info->effects.memory_written & PEEP_MEM_GLOBAL) == 0)
            continue;
        for (mention = strstr(lines[i], base); mention != NULL;
             mention = strstr(mention + 1, base)) {
            char before = mention == lines[i] ? ' ' : mention[-1];
            char after = mention[base_len];
            if (!(isalnum((unsigned char)before) || before == '_') &&
                !(isalnum((unsigned char)after) || after == '_'))
                return 1;
        }
    }
    return 0;
}

static int symbol_written_in_range(const char *name, int start, int end)
{
    int i;
    char sym[128];

    for (i = start; i < end; i++) {
        if (peep_parse_ld_paren_sym_hl(lines[i], sym) && !strcmp(sym, name))
            return 1;
    }
    return 0;
}

/*
 * pass_cache_global_word_field_reload:
 *
 * "ld hl,(NAME)" immediately followed by "ld de,N / add hl,de" computes the
 * address of a constant-offset field reached through a runtime pointer
 * variable NAME - e.g. an interpreter's central state allocated on the heap
 * and referenced through a global pointer (`static struct State *G;`),
 * where every G->field access needs NAME's value loaded before the field's
 * offset can be added. Unlike pass_fold_hl_base_const_offset just above,
 * NAME's own value is not a link-time constant, so LABEL+N can't fold into
 * a single assembler expression the way a plain static struct's field
 * address can - the address has to be computed at runtime, every time.
 *
 * A stack-based interpreter's inlined push/pop helper is exactly the shape
 * that pays for this repeatedly: popv()'s "G->stp = G->stp - 1; return
 * *G->stp;" references G->stp's address three times (the AST-level inliner
 * clones the whole expression at each of popv/pushv's separate call sites
 * with no shared subexpression elimination across them), and a single
 * `b = popv(); a = popv(); pushv(a OP b);` opcode handler chains three such
 * calls - all reaching for the identical G->stp address, recomputed from
 * scratch every time. Confirmed via tests/adaint.c's run() dispatch loop:
 * 173 occurrences of "ld de,112" (G->stp's own offset alone) in one
 * function.
 *
 * Shares pass_cache_global_word_reload's entire hazard-segmentation, BC-
 * ownership, and single-total-write safety machinery (see that pass's own
 * comment for the two miscompiles fixed there, both equally applicable
 * here since this differs only in what's cached) - not NAME's bare value,
 * but NAME's-value-plus-a-specific-constant-offset, i.e. the field ADDRESS
 * itself. The first "ld hl,(NAME)/ld de,N/add hl,de" triple in a segment is
 * kept as the real computation with a "ld c,l/ld b,h" cache-store appended;
 * each repeat triple for the identical (NAME, N) pair collapses to
 * "ld l,c/ld h,b".
 *
 * >= 2, not >= 3 like the bare-value pass: caching still costs a fixed 8
 * T-states (ld c,l/ld b,h), but each avoided triple here saves 29 T-states
 * (37 for "ld hl,(nn)"+"ld de,nn"+"add hl,de" vs 8 for the two-instruction
 * replacement) rather than the bare-value pass's single-reload 8T saving -
 * a single avoided repeat already clears the fixed cache-store cost by a
 * wide margin, where the bare-value pass's near-equal cost/benefit forced
 * the higher threshold.
 *
 * Runs before pass_cache_global_word_reload in the fixed-point list so it
 * sees the untouched three-line triple on the first pass; any bare
 * "ld hl,(NAME)" occurrences this pass doesn't consume (a different
 * constant offset, or no offset at all) remain for that later pass's own
 * scan of the same segment.
 */
static int pass_cache_global_word_field_reload(void)
{
    int i;
    int changed = 0;
    int segstart;

    segstart = 0;
    for (i = 0; i <= nlines; i++) {
        int j, k;
        char sym[128], best_sym[128];
        char off_text[64];
        int off, best_off;
        int best_count;
        struct { char name[128]; int off; int count; } seen[32];
        int nseen;
        int occ[64];
        int noc;
        int delta;

        if (i < nlines && !line_clobbers_bc(lines[i]) &&
            !starts_label(lines[i]) && !line_starts_function_marker(lines[i]))
            continue;

        /* [segstart, i) is one hazard-free segment. Find the best repeated
         * (NAME, N) field-address triple within it. A triple's second line
         * is examined via j+1 and third via j+2, so the last candidate
         * start is i-1 (checked against the segment end i, not nlines -
         * the triple must not reach past this segment's own hazard). */
        nseen = 0;
        for (j = segstart; j + 2 < i; j++) {
            if (!peep_parse_ld_hl_paren_sym(lines[j], sym))
                continue;
            if (!parse_ld_de_imm(lines[j + 1], off_text, sizeof(off_text)))
                continue;
            if (!parse_nonneg_int(off_text, &off) || off == 0)
                continue;
            if (!eq(j + 2, "add hl,de"))
                continue;
            for (k = 0; k < nseen; k++)
                if (seen[k].off == off && !strcmp(seen[k].name, sym)) break;
            if (k == nseen) {
                if (nseen < 32) {
                    strcpy(seen[nseen].name, sym);
                    seen[nseen].off = off;
                    seen[nseen].count = 1;
                    nseen++;
                }
            } else {
                seen[k].count++;
            }
        }

        best_count = 0;
        best_sym[0] = 0;
        best_off = 0;
        for (k = 0; k < nseen; k++) {
            if (seen[k].count > best_count) {
                best_count = seen[k].count;
                strcpy(best_sym, seen[k].name);
                best_off = seen[k].off;
            }
        }

        /* Mirrors pass_cache_global_word_reload's identical guard: any of
         * the three global-word-cache passes' still-pending load is a
         * hazard for a brand new cache store landing in the same BC
         * register (see that pass's own comment for the tptrlhs.c
         * miscompile this guards against). */
        if (i < nlines && strstr(lines[i], "global_word_cache_load"))
            best_count = 0;

        if (best_count >= 2 && global_write_count_in_file(best_sym) <= 1 &&
            !symbol_written_in_range(best_sym, segstart, i) &&
            !bc_regalloc_claimed_in_range(segstart, i + 1)) {
            noc = 0;
            for (j = segstart; j + 2 < i; j++) {
                if (!peep_parse_ld_hl_paren_sym(lines[j], sym)) continue;
                if (strcmp(sym, best_sym) != 0) continue;
                if (!parse_ld_de_imm(lines[j + 1], off_text, sizeof(off_text))) continue;
                if (!parse_nonneg_int(off_text, &off) || off != best_off) continue;
                if (!eq(j + 2, "add hl,de")) continue;
                if (noc == 0) {
                    /* The next BC reference may read a value already live
                     * when this segment began. */
                    if (!peep_values_dead_after(j + 2, PEEP_REG_BC, 0))
                        continue;
                } else if (!peep_values_dead_after(
                               j + 2, PEEP_REG_DE, PEEP_FLAG_C)) {
                    continue;
                }
                if (noc < 64) occ[noc++] = j;
            }
            if (noc < 2) {
                segstart = i + 1;
                continue;
            }

            delta = 0;
            /* Last occurrence first: only insert_line/delete_n ever shift
             * indices, and only at or after the edit point, so earlier
             * (not yet processed) entries in occ[], including occ[0],
             * stay valid throughout. */
            for (k = noc - 1; k >= 1; k--) {
                replace1_tagged(occ[k], "ld l,c", "global_word_cache_load_field");
                replace1(occ[k] + 1, "ld h,b");
                delete_n(occ[k] + 2, 1);
                delta -= 1;
                changed = 1;
            }

            /* occ[0]'s own triple is left as the real computation; cache
             * the address it leaves in HL right after it. */
            insert_line_tagged(occ[0] + 3, "ld c,l", "global_word_cache_store_field");
            insert_line(occ[0] + 4, "ld b,h");
            delta += 2;
            changed = 1;

            i += delta;
        }

        segstart = i + 1;
    }

    return changed;
}

/*
 * pass_cache_global_word_reload:
 *
 * "ld hl,(NAME)" for a word-sized global reloads it from memory at every
 * reference, even when the same global is read more than once in a short
 * span with no intervening call/push/pop (e.g. tests/cobint.c's central
 * interpreter-state pointer G, referenced 365 times across the file for a
 * value written exactly once at startup - exec_stmt_tokens's own loop
 * condition alone rereads it three times back to back).
 *
 * Unlike pass_cache_noix_byte_param_reload, this doesn't require the whole
 * function to be call-free - it partitions each function into hazard-free
 * segments (split at whatever line_clobbers_bc flags: a call, djnz/block-
 * repeat, or an explicit B/C mention) and caches independently within each
 * segment. Deliberately does NOT split on push/pop the way the no-IX-frame
 * pass does - those don't clobber BC and this pass isn't caching an SP-
 * relative address, so they're not a hazard here. That's what makes it
 * apply far more broadly than the no-IX-frame case: most ordinary
 * functions call other functions somewhere, but a short run of field
 * accesses (a loop condition, a handful of comparisons) with no call in
 * between is common. Requires the symbol be stored to at most once in the
 * WHOLE file (see global_write_count_in_file), not just within the
 * segment, since a call inside a *different* segment could otherwise have
 * reassigned it in between.
 */
static int pass_cache_global_word_reload(void)
{
    int i;
    int changed = 0;
    int segstart;
    unsigned char *bc_live = NULL;
    int moved = 0;              /* lines this pass has added so far */

    segstart = 0;
    for (i = 0; i <= nlines; i++) {
        int j, k;
        char sym[128], best_sym[128];
        int best_count;
        struct { char name[128]; int count; } seen[32];
        int nseen;
        int occ[64];
        int noc;
        int delta;

        /* A compiler-side MIR claim can keep a value resident in BC
         * across a span this pass cannot see in the surrounding text at
         * all: the priming load ("ld c,(ix+d)"/"ld b,(ix+d+1)") and the
         * candidate's own later reads/writes are the ONLY textual b/c
         * mentions, with everything genuinely hazard-free (by line_
         * clobbers_bc's own definition) in between - exactly the shape
         * this pass looks for to justify caching something else there.
         * Once BC's real owner is dcc's own reg_alloc, this pass storing a
         * completely unrelated global into it there silently overwrites
         * the live candidate - confirmed as a real miscompile: forint.c's
         * eval_e, where this pass cached g_syms's address in BC across a
         * span that, unknown to it, already held a live write candidate,
         * corrupting an array index computed several calls later. Guarded
         * below via the shared bc_regalloc_claimed_before (see its own
         * comment for the conservative "seen once, spoken for through the
         * rest of the function" rule this pass originally established and
         * every other BC-writing pass in this file now shares). */

        /* A segment must never cross a label or a function boundary in
         * addition to never crossing a BC-clobbering line: a label can be
         * a jump target reached from some other point in the function (or,
         * for a function marker, from an entirely unrelated call site)
         * where BC does not hold whatever this segment cached - there is
         * no reaching-definitions analysis here to prove otherwise, so
         * treat every label as an unconditional hazard, exactly like a
         * call. This is what an earlier version of this pass got wrong: it
         * only checked line_clobbers_bc, so a segment could span from one
         * function's tail straight into the next function's prologue
         * whenever nothing in between happened to look like a call/djnz/
         * register mention - confirmed as a real miscompile (cobint fails
         * with "too many statements" instead of computing correctly)
         * before this fix, not just a theoretical concern. */
        if (i < nlines && !line_clobbers_bc(lines[i]) &&
            !starts_label(lines[i]) && !line_starts_function_marker(lines[i]))
            continue;

        /* [segstart, i) is one hazard-free segment (i itself is the
         * hazard, or end of file). Find the best repeated global-word
         * reload within it. */
        nseen = 0;
        for (j = segstart; j < i; j++) {
            if (!peep_parse_ld_hl_paren_sym(lines[j], sym))
                continue;
            for (k = 0; k < nseen; k++)
                if (!strcmp(seen[k].name, sym)) break;
            if (k == nseen) {
                if (nseen < 32) { strcpy(seen[nseen].name, sym); seen[nseen].count = 1; nseen++; }
            } else {
                seen[k].count++;
            }
        }

        best_count = 0;
        best_sym[0] = 0;
        for (k = 0; k < nseen; k++) {
            if (seen[k].count > best_count) {
                best_count = seen[k].count;
                strcpy(best_sym, seen[k].name);
            }
        }

        /* If the hazard ending this segment is itself an EXISTING
         * "global_word_cache_load" (from a symbol this pass already cached
         * in a completely separate, earlier-processed segment - possibly
         * from a prior call to this same pass, on an earlier dccpeep
         * fixed-point iteration), that load's correctness depends on BC
         * being untouched all the way back to that OTHER symbol's cache
         * store, which lives further back than segstart, outside this
         * segment's own view. line_clobbers_bc correctly stops THIS
         * segment right before that load (so we never overwrite the load
         * instruction itself), but a NEW cache store anywhere in
         * [segstart, i) would still sit between that earlier store and
         * this pending load, clobbering BC before the load reads it.
         * Confirmed as a real miscompile: tests/tptrlhs.c cached gpwrap in
         * exactly such a segment, silently corrupting an unrelated
         * gpleaf cache read sitting immediately after it. Refuse to start
         * a brand new cache anywhere in a segment bounded by someone
         * else's still-pending load - safe to leave as plain reloads
         * either way, just forgoes a second, smaller-payoff cache in the
         * same neighborhood. */
        if (i < nlines && strstr(lines[i], "global_word_cache_load"))
            best_count = 0;

        /* >= 3, not >= 2: caching costs a fixed 8 T-states (ld c,l/ld b,h),
         * and each avoided reload saves exactly 8 T-states (ld hl,(nn) is
         * 16 T-states; the ld l,c/ld h,b replacement is 8) - so 2
         * occurrences is a wash, not a win, and rewriting the pattern also
         * risks defeating some other, more specific existing pass that
         * would otherwise have matched "ld hl,(NAME)" in its original form
         * (confirmed as a real, measured regression on several small,
         * otherwise-unrelated tests before this threshold was raised). */
        if (best_count >= 3 && global_write_count_in_file(best_sym) <= 1 &&
            !symbol_written_in_range(best_sym, segstart, i) &&
            !global_word_may_change_in_range(best_sym, segstart, i) &&
            !bc_regalloc_claimed_in_range(segstart, i + 1)) {
            noc = 0;
            for (j = segstart; j < i; j++) {
                if (!peep_parse_ld_hl_paren_sym(lines[j], sym)) continue;
                if (strcmp(sym, best_sym) != 0) continue;
                if (noc < 64) occ[noc++] = j;
            }
            /* A register argument or a string address may sit in BC since
             * before this segment. */
            if (bc_live == NULL)
                bc_live = peep_bc_live_after();
            if (bc_live == NULL || bc_live[occ[0] - moved]) {
                segstart = i + 1;
                continue;
            }

            delta = 0;
            /* Last occurrence first: insert_line only ever shifts indices
             * at or after the edit point, so earlier (not yet processed)
             * entries in occ[], including occ[0], stay valid. */
            for (k = noc - 1; k >= 1; k--) {
                replace1_tagged(occ[k], "ld l,c", "global_word_cache_load");
                insert_line(occ[k] + 1, "ld h,b");
                delta += 1;
                changed = 1;
            }

            /* occ[0] itself is left as the real load, keeping the cache
             * fresh right after it. */
            insert_line_tagged(occ[0] + 1, "ld c,l", "global_word_cache_store");
            insert_line(occ[0] + 2, "ld b,h");
            delta += 2;
            changed = 1;

            i += delta;
            moved += delta;
        }

        segstart = i + 1;
    }

    free(bc_live);
    return changed;
}

/* Textual write-detection for pass_elim_redundant_cache_reload below: 1 if
 * `line` writes to B, C, H, L, BC, or HL; 0 otherwise. Unlike
 * line_clobbers_bc (which treats any mention of "b" or "c" as a hazard,
 * because it has no idea whether a subsequent instruction reads or writes
 * them), this only needs to rule out writes - a plain register read, like
 * the "l"/"h" sources in "ld (ix-38),l" / "ld (ix-37),h" (a spill of a
 * just-restored HL to an ix-relative local), does not disturb a value
 * already sitting in BC or HL and must not be treated as a hazard here. */
static int line_writes_bc_or_hl(const char *line)
{
    char clean[MAX_LINE];
    char dest[16];
    const char *p;
    int i;

    strip_peep_comment_lower_copy(clean, line);

    if (!strncmp(clean, "call", 4) &&
        (clean[4] == ' ' || clean[4] == '\t') &&
        strcmp(clean, "call __stchk") != 0)
        return 1;
    if (!strncmp(clean, "jp", 2) || !strncmp(clean, "jr", 2) ||
        !strncmp(clean, "ret", 3) || !strncmp(clean, "djnz", 4) ||
        !strcmp(clean, "exx") || !strncmp(clean, "ex ", 3) ||
        !strncmp(clean, "rst", 3))
        return 1;
    if (!strncmp(clean, "pop ", 4)) {
        p = clean + 4;
        return !strcmp(p, "bc") || !strcmp(p, "hl");
    }
    if (!strncmp(clean, "ld ", 3)) {
        p = clean + 3;
        i = 0;
        while (*p && *p != ',' && i < (int)sizeof(dest) - 1)
            dest[i++] = *p++;
        dest[i] = 0;
        return !strcmp(dest, "b") || !strcmp(dest, "c") ||
               !strcmp(dest, "h") || !strcmp(dest, "l") ||
               !strcmp(dest, "bc") || !strcmp(dest, "hl");
    }
    if (!strncmp(clean, "inc ", 4) || !strncmp(clean, "dec ", 4)) {
        p = clean + 4;
        return !strcmp(p, "b") || !strcmp(p, "c") ||
               !strcmp(p, "h") || !strcmp(p, "l") ||
               !strcmp(p, "bc") || !strcmp(p, "hl");
    }
    if (!strncmp(clean, "add hl,", 7) || !strncmp(clean, "adc hl,", 7) ||
        !strncmp(clean, "sbc hl,", 7))
        return 1;

    return 0;
}

/*
 * pass_elim_redundant_cache_reload:
 *
 * pass_cache_global_word_reload and pass_cache_global_word_field_reload each
 * collapse every repeated occurrence within a hazard-free segment into its
 * own independent "ld l,c ; peep: global_word_cache_load[...]" / "ld h,b"
 * restore, written back at that occurrence's own original location. When a
 * segment repeats the same cached value three or more times, two of those
 * restores can land back to back with nothing between them but register-
 * preserving instructions - confirmed via tests/adaint.c's run() dispatch
 * loop, where a field address is restored, immediately spilled to an
 * ix-relative local ("ld (ix-38),l" / "ld (ix-37),h"), and then restored
 * again a line later for a dereference that follows: 17 sites, all of the
 * identical restore/spill/restore shape.
 *
 * The second restore in such a pair is provably dead: BC has not been
 * touched since the first restore already put its value in HL (verified via
 * line_writes_bc_or_hl, not line_clobbers_bc - a spill's "l"/"h" register
 * *reads* must not be mistaken for the write that would actually invalidate
 * this), so HL already holds what the second restore recomputes. Deleting
 * it is a pure two-line removal with no replacement needed.
 *
 * Runs after the caching passes above in the fixed-point list, since it
 * cleans up a pattern only they produce.
 */
static int pass_elim_redundant_cache_reload(void)
{
    int i;
    int changed = 0;

    for (i = 0; i + 1 < nlines; i++) {
        int j;

        if (!eq(i, "ld l,c") || !strstr(lines[i], "global_word_cache_load"))
            continue;
        if (!eq(i + 1, "ld h,b"))
            continue;

        for (j = i + 2; j + 1 < nlines; j++) {
            if (starts_label(lines[j]) || line_starts_function_marker(lines[j]))
                break;
            if (eq(j, "ld l,c") && strstr(lines[j], "global_word_cache_load")) {
                if (eq(j + 1, "ld h,b")) {
                    delete_n(j, 2);
                    changed = 1;
                }
                break;
            }
            if (line_writes_bc_or_hl(lines[j]))
                break;
        }
    }

    return changed;
}

/*
 * pass_cache_global_word_reload_de:
 *
 * Identical in every respect to pass_cache_global_word_reload just above
 * (same segment/hazard logic, same BC-ownership guards, same >= 3
 * threshold and its exact cost/benefit reasoning - see that pass's own
 * comment) except for the register being reloaded: "ld de,(NAME)" instead
 * of "ld hl,(NAME)". A separate pass rather than a parameterized shared
 * implementation deliberately: pass_cache_global_word_reload has already
 * had two hard-won, independently-discovered miscompiles fixed in it (the
 * forint.c BC-regalloc conflict and the cobint.c segment-crossing-a-
 * function-boundary bug, both documented in its own comment) - duplicating
 * its now-proven-safe logic here, rather than editing it to also handle a
 * second register, keeps zero risk of disturbing either fix while this
 * new instance gets its own independent verification.
 *
 * "ld de,(nn)" costs even more than "ld hl,(nn)" to begin with (20T,
 * ED-prefixed, vs HL's compact 16T direct form), so each avoided reload
 * here saves 12T (20 - the 8T "ld e,c"/"ld d,b" replacement), a wider
 * margin than the HL case's 8T - the same >= 3 threshold that's a bare
 * break-even-or-better call for HL is a clearer win for DE.
 *
 * Found via bint.c's pushv/popv (`st[sp++/--sp]`, inlined into every
 * arithmetic/comparison opcode's case body in run()): the index
 * computation naturally lands in HL (doubling sp for word-sized
 * elements), leaving the array base to load into DE - and a binary op's
 * standard `b = popv(); a = popv(); pushv(a OP b);` shape reloads that
 * same DE-based array pointer three times in a single hazard-free span.
 * The same shape recurs in every other interpreter with a comparable
 * evaluation-stack helper (fint.c's lst/lsp, cobint.c's vs/vsp, etc.).
 */

/* ------------------------------------------------------------------------- *
 * pass_cache_global_array_word_reload:
 *
 * Two sibling inline calls whose single-use bodies each take the same
 * global-array-element argument (e.g. `lookupA(arr[i]) + lookupB(arr[i])`)
 * each get that argument inlined as its own from-scratch address
 * computation - unlike pass_cache_global_word_reload's plain "ld hl,(NAME)"
 * scalar reload, an array element needs its own base-plus-index arithmetic,
 * so there is no already-captured slot to simply reuse (the way sibling
 * calls sharing a struct-field argument have - see
 * pass_elim_dup_iy_field_capture above). Recognizes the fixed 11-instruction
 * shape dcc emits for `GLOBAL[idx]` (idx a stable ix-relative value: a
 * parameter, or any local this pass's own safety checks below confirm is
 * unmodified across the span):
 *
 *     ld hl,SYM        ld hl,SYM
 *     push hl          push hl
 *     ld l,(ix+N)      ld l,(ix+N)
 *     ld h,(ix+N+1)    ld h,(ix+N+1)
 *     add hl,hl        add hl,hl
 *     pop de     ->    pop de
 *     add hl,de        add hl,de
 *     ld a,(hl)        ld a,(hl)
 *     inc hl           inc hl
 *     ld h,(hl)        ld h,(hl)
 *     ld l,a           ld l,a
 *     ...              ld c,l   ; cache store, right after the kept original
 *                      ld b,h
 *     [repeat]         ld l,c   ; cache load, replaces every repeat in full
 *                      ld h,b
 *
 * Shares pass_cache_global_word_reload's entire hazard-segmentation
 * machinery (line_clobbers_bc segment boundaries, bc_regalloc_claimed_in_
 * range against dcc's own reg_alloc, symbol_written_in_range and
 * global_write_count_in_file for the array symbol itself) verbatim - see
 * that pass's own comment for why each of those is load-bearing, not just
 * defensive: this exact neighborhood has produced three independent real
 * miscompiles (forint.c's eval_e, a cobint.c segment-crossing-a-function-
 * boundary case, tests/tptrlhs.c's gpwrap/gpleaf) before those checks
 * existed. Two additions specific to caching an ELEMENT rather than a whole
 * symbol's own value:
 *
 *   - ix_slot_written_signed(off, ...): the index itself must not change
 *     between occurrences (symbol_written_in_range alone only proves the
 *     ARRAY's base is stable, not that idx still selects the same element).
 *
 *   - computed_ptr_write_in_range: any "ld (hl)," or "ld (de)," store in the
 *     span is treated as a hazard even though it never mentions the array
 *     symbol by name - unlike a whole-symbol write (always "ld (NAME),"),
 *     an element write goes through a freshly-computed address that this
 *     pass cannot prove is or isn't the same array, so it declines rather
 *     than assume no aliasing. Frame-relative ("ld (ix+d),") and stack
 *     (push/pop) stores don't count: neither can ever alias a global
 *     array's own storage.
 *
 * Threshold is >= 2 occurrences, not the >= 3 the plain scalar-reload passes
 * require: those cost 8T to cache and save 8T per avoided reload (a wash at
 * 2), but here every avoided occurrence saves the entire 11-instruction
 * recomputation for an 8T caching cost, a clear win even at 2.
 * ------------------------------------------------------------------------- */
/* Defined alongside pass_elim_dup_iy_field_capture further down this file;
 * forward-declared here since pass_cache_global_array_word_reload below
 * needs the same signed-ix-offset write check. */
static int ix_slot_written_signed(int off, int start, int end);

static int computed_ptr_write_in_range(int start, int end)
{
    char clean[MAX_LINE];
    int i;

    for (i = start; i < end && i < nlines; i++) {
        strip_peep_comment_copy(clean, lines[i]);
        if (strncmp(clean, "ld (hl),", 8) == 0 ||
            strncmp(clean, "ld (de),", 8) == 0)
            return 1;
    }
    return 0;
}

static int peep_parse_global_array_word_read(int i, char *sym, int *off)
{
    char tmp[MAX_LINE];
    const char *p;
    int n;

    if (i < 0 || i + 10 >= nlines)
        return 0;

    strip_peep_comment_copy(tmp, lines[i]);
    if (strncmp(tmp, "ld hl,", 6) != 0)
        return 0;
    p = tmp + 6;
    if (*p == 0 || *p == '(')
        return 0;
    n = 0;
    while (*p && n < 120)
        sym[n++] = *p++;
    sym[n] = 0;
    /* Reject a folded struct-field offset form ("SYM+96") - see
     * peep_parse_ld_hl_paren_sym's own comment for why the later literal-
     * text symbol lookups in this pass need a bare global name. */
    if (strchr(sym, '+') != NULL)
        return 0;

    if (!eq(i + 1, "push hl"))
        return 0;
    if (!peep_parse_ld_ix_pair(lines[i + 2], lines[i + 3], off))
        return 0;
    if (!eq(i + 4, "add hl,hl"))
        return 0;
    if (!eq(i + 5, "pop de"))
        return 0;
    if (!eq(i + 6, "add hl,de"))
        return 0;
    if (!eq(i + 7, "ld a,(hl)"))
        return 0;
    if (!eq(i + 8, "inc hl"))
        return 0;
    if (!eq(i + 9, "ld h,(hl)"))
        return 0;
    if (!eq(i + 10, "ld l,a"))
        return 0;

    return 1;
}

static int pass_cache_global_array_word_reload(void)
{
    int i;
    int changed = 0;
    int segstart;

    segstart = 0;
    for (i = 0; i <= nlines; i++) {
        int j, k;
        char sym[128], best_sym[128];
        int off, best_off, best_count;
        struct { char name[128]; int off; int count; } seen[16];
        int nseen;
        int occ[32];
        int noc;
        int delta;

        if (i < nlines && !line_clobbers_bc(lines[i]) &&
            !starts_label(lines[i]) && !line_starts_function_marker(lines[i]))
            continue;

        nseen = 0;
        for (j = segstart; j < i; j++) {
            if (!peep_parse_global_array_word_read(j, sym, &off))
                continue;
            for (k = 0; k < nseen; k++)
                if (!strcmp(seen[k].name, sym) && seen[k].off == off)
                    break;
            if (k == nseen) {
                if (nseen < 16) {
                    strcpy(seen[nseen].name, sym);
                    seen[nseen].off = off;
                    seen[nseen].count = 1;
                    nseen++;
                }
            } else {
                seen[k].count++;
            }
        }

        best_count = 0;
        best_sym[0] = 0;
        best_off = 0;
        for (k = 0; k < nseen; k++) {
            if (seen[k].count > best_count) {
                best_count = seen[k].count;
                strcpy(best_sym, seen[k].name);
                best_off = seen[k].off;
            }
        }

        if (i < nlines && (strstr(lines[i], "global_word_cache_load") ||
                            strstr(lines[i], "global_array_word_cache_load")))
            best_count = 0;

        if (best_count >= 2 &&
            global_write_count_in_file(best_sym) <= 1 &&
            !symbol_written_in_range(best_sym, segstart, i) &&
            !computed_ptr_write_in_range(segstart, i) &&
            !ix_slot_written_signed(best_off, segstart, i) &&
            !bc_regalloc_claimed_in_range(segstart, i + 1)) {
            noc = 0;
            for (j = segstart; j < i; j++) {
                if (!peep_parse_global_array_word_read(j, sym, &off))
                    continue;
                if (strcmp(sym, best_sym) != 0 || off != best_off)
                    continue;
                if (noc < 32) occ[noc++] = j;
            }

            delta = 0;
            /* Last occurrence first: each edit only ever shifts indices at
             * or after its own position, so earlier (not yet processed)
             * entries in occ[], including occ[0], stay valid. */
            for (k = noc - 1; k >= 1; k--) {
                delete_n(occ[k], 11);
                insert_line_tagged(occ[k], "ld l,c", "global_array_word_cache_load");
                insert_line(occ[k] + 1, "ld h,b");
                delta += 2 - 11;
                changed = 1;
            }

            /* occ[0] is left as the real computation, with the cache primed
             * right after it. */
            insert_line_tagged(occ[0] + 11, "ld c,l", "global_array_word_cache_store");
            insert_line(occ[0] + 12, "ld b,h");
            delta += 2;
            changed = 1;

            i += delta;
        }

        segstart = i + 1;
    }

    return changed;
}

/* Parse "push R" or "pop R" for R in {hl,de,bc,af,ix,iy}, reporting which
 * via *reg (lowercase, e.g. "hl") and which mnemonic via *is_push (1 push,
 * 0 pop). Returns 0 for anything else, including a push/pop of a single
 * 8-bit register (not a real Z80 form).
 *
 * ix and iy are tracked for depth-counting purposes only (never returned
 * as a target register from pass_defer_global_push_reload's own
 * search - decline_af_or_frame_reg below excludes them the same way it
 * excludes af) - but they still MUST be recognized here, not just ignored:
 * "push ix / pop hl" is dcc's own standard idiom for copying the current
 * frame pointer into a general register (Z80 has no direct ix-to-hl move),
 * and omitting ix/iy from this recognition set left that idiom's "push ix"
 * uncounted while its own "pop hl" still was - silently unbalancing this
 * function's depth tracking by exactly one level, which let an outer
 * pass_defer_global_push_reload candidate's search match that inner "pop
 * hl" as if it were the outer's own, one push too early. Confirmed as a
 * real miscompile (a corrupted computed value) on tests/forint.c and
 * tests/pint.c, both of which use this exact frame-pointer-to-register
 * idiom heavily for local-array/struct addressing. */
static int peep_parse_push_or_pop(const char *s, char *reg, int *is_push)
{
    char clean[MAX_LINE];
    const char *r;

    strip_peep_comment_copy(clean, s);
    if (!strncmp(clean, "push ", 5)) {
        *is_push = 1;
        r = clean + 5;
    } else if (!strncmp(clean, "pop ", 4)) {
        *is_push = 0;
        r = clean + 4;
    } else {
        return 0;
    }
    if (!strcmp(r, "hl") || !strcmp(r, "de") || !strcmp(r, "bc") ||
        !strcmp(r, "af") || !strcmp(r, "ix") || !strcmp(r, "iy")) {
        strcpy(reg, r);
        return 1;
    }
    return 0;
}

/* True if `reg` (a peep_parse_push_or_pop register name) is never a valid
 * pass_defer_global_push_reload replacement target: af has no memory-load
 * form at all ("ld af,(nn)" is not a Z80 instruction), and ix/iy, while
 * loadable from memory, would change what the reloaded value actually IS
 * if this pass ever matched a push/pop of one of those two directly (it
 * doesn't today - pass_defer_global_push_reload only ever looks for "ld
 * hl,(NAME)/push hl" as the outer candidate's own start, never "push ix" -
 * but this check is what makes that constraint explicit and robust against
 * a future change to that candidate-matching logic, rather than relying on
 * it never changing). */
static int decline_af_or_frame_reg(const char *reg)
{
    return !strcmp(reg, "af") || !strcmp(reg, "ix") || !strcmp(reg, "iy");
}

/* The shared CFG proof treats accumulator rotates as opaque. Keep this
 * rule's straight-line byte-kill proof local so safe sign-extension loads
 * remain deferrable without changing other passes' effect classification. */
static int deferred_global_hl_dead_after_push(int push_line)
{
    unsigned live = PEEP_REG_HL;
    int j;

    if (peep_registers_dead_after(push_line, live))
        return 1;
    for (j = push_line + 1; j < nlines; ++j) {
        const PeepLineInfo *info = peep_line_info(j);

        if (starts_label(lines[j]) || line_starts_function_marker(lines[j]))
            return 0;
        if (info->effects.unknown) {
            if (info->kind != PEEP_LINE_OPAQUE &&
                (eq(j, "rlca") || eq(j, "rrca") ||
                 eq(j, "rla") || eq(j, "rra")))
                continue;
            return 0;
        }
        if (info->effects.reads & live)
            return 0;
        live &= ~info->effects.writes;
        if (!live)
            return 1;
        if (info->effects.control_flow)
            return 0;
    }
    return 0;
}

/*
 * pass_defer_global_push_reload:
 *
 * "ld hl,(NAME) / push hl", immediately followed - possibly much later,
 * with other, independently-balanced push/pop pairs in between - by the
 * matching pop (net push/pop depth reaching zero), with NAME written
 * nowhere in between: the whole point of the push/pop here is to carry
 * NAME's value across some computation that needs HL/DE/BC for itself,
 * then retrieve it back unchanged - which a fresh reload accomplishes for
 * less. "ld hl,(nn)" is 16 T-states; push+pop is 11+10=21; loading NAME
 * once up front and shuttling it through the stack this way costs 16+21=37
 * T-states versus just reloading it fresh at the pop site (16 T-states) -
 * a flat 21 T-state saving, independent of how long the value sits on the
 * stack or what the matching pop's own target register is (the reload
 * simply targets that same register instead).
 *
 * Confirmed as dcc's own default codegen shape for compound expressions
 * like `mem[sym[si].scalar]` (tests/bint.c's OP_LDV/OP_STA and similar):
 * dcc evaluates the outer index expression's own base pointer (mem) first
 * and pushes it immediately, then descends into the inner index expression
 * (sym[si].scalar, itself requiring sym's own base pushed the same way)
 * before finally popping each base back only once the address arithmetic
 * actually needs it - eagerly preserving a value across unrelated work
 * instead of deferring its load to the point of use, the same waste this
 * file's pass_cache_global_word_reload/pass_cache_ix_local_word_reload
 * each address for a *repeated* reload; this is the matched-single-use-
 * push/pop counterpart of that same general problem, so it runs right
 * after them.
 *
 * Declines (leaves the push/pop alone) on:
 *   - any use of the original HL value other than the removed push,
 *     including uses after a matching pop into another register pair,
 *   - anything that may write NAME in between: a whole-word store
 *     (symbol_written_in_range), a store at an overlapping offset, or a
 *     store through a pointer once NAME's address escapes
 *     (global_word_may_change_in_range),
 *   - any call (opaque - could write NAME, and this file has no way to
 *     know what an arbitrary callee does),
 *   - any label, jp/jr/djnz, ret, or "sp"/"(sp)" mention - reusing exactly
 *     pass_inline_temp_spill_to_stack's own break conditions, for the
 *     identical reasons: a label means this code might be reached from
 *     elsewhere with a different (or no) value at this stack depth; an
 *     explicit SP mention means push/pop-based depth tracking can no
 *     longer be trusted; and a jump or return leaving this scan's own
 *     straight-line assumption makes it impossible to be sure the matching
 *     pop being searched for is even still reachable from here.
 * Any OTHER balanced push/pop pair in between - including ones this same
 * pass rewrites on a later iteration - is fine and does not end the scan;
 * only the net depth reaching zero at some pop matters.
 *
 * Runs once after the main loop converges (see pass_cache_ix_local_word_
 * reload's own call site comment for why: this pass's own precondition can
 * become satisfiable on an earlier main-loop iteration than a more
 * specific pass's own precondition does if that pass needs some other
 * change first, and once this pass has rewritten the shape a more specific
 * pass wanted to match, that match is gone for good). Since this pass
 * shrinks code (never grows it) and never introduces a label, call, or new
 * push/pop nesting of its own, a single pass here is expected to be enough
 * - pass_labels tidies up.
 */
static int pass_defer_global_push_reload(void)
{
    int i, j;
    int changed = 0;
    char sym[128];
    char reg[4];
    int is_push;
    int depth;
    int pop_line;
    char pop_reg[4];
    char clean[MAX_LINE];

    for (i = 0; i + 1 < nlines; i++) {
        if (!peep_parse_ld_hl_paren_sym(lines[i], sym))
            continue;
        if (!eq(i + 1, "push hl"))
            continue;

        depth = 1;
        pop_line = -1;
        pop_reg[0] = 0;
        for (j = i + 2; j < nlines; j++) {
            if (starts_label(lines[j]) || line_starts_function_marker(lines[j]))
                break;
            strip_peep_comment_lower_copy(clean, lines[j]);
            if (strncmp(clean, "jp ", 3) == 0 || strncmp(clean, "jr ", 3) == 0 ||
                strncmp(clean, "djnz", 4) == 0 || strcmp(clean, "ret") == 0 ||
                strncmp(clean, "ret ", 4) == 0 || strstr(clean, "sp") != NULL)
                break;
            if (strncmp(clean, "call", 4) == 0 &&
                (clean[4] == ' ' || clean[4] == '\t'))
                break;
            if (peep_parse_push_or_pop(lines[j], reg, &is_push)) {
                if (is_push) {
                    depth++;
                } else {
                    depth--;
                    if (depth == 0) {
                        strcpy(pop_reg, reg);
                        pop_line = j;
                        break;
                    }
                }
            }
        }

        if (pop_line < 0 || decline_af_or_frame_reg(pop_reg))
            continue;
        if (symbol_written_in_range(sym, i + 2, pop_line) ||
            global_word_may_change_in_range(sym, i + 2, pop_line))
            continue;
        /* The push carries only one use of the load; resident HL may still
         * supply another operand even after the matching pop. */
        if (!deferred_global_hl_dead_after_push(i + 1))
            continue;

        {
            char newline[MAX_LINE];
            int target = pop_line - 2;

            sprintf(newline, "ld %s,(%s)", pop_reg, sym);
            delete_n(i, 2);
            replace1_tagged(target, newline, "defer_global_push_reload");
        }
        changed = 1;
        if (i > 0) --i;
    }

    return changed;
}

/* Parse the two-line "ld l,(ix-N)" / "ld h,(ix-(N-1))" shape dcc's own
 * codegen always emits, never split apart or reordered, for a 16-bit
 * ix-relative local's word reload - the ix-frame counterpart of
 * peep_parse_ld_hl_paren_sym's single-line "ld hl,(NAME)" for a global.
 * *n is the low byte's offset magnitude (N). Returns 1 and implicitly
 * consumes lines i and i+1 on success. */
static int peep_parse_ld_hl_ix_pair(int i, int *n)
{
    char tmp[MAX_LINE];
    const char *p;
    int lo;
    char hpat[32];

    strip_peep_comment_copy(tmp, lines[i]);
    if (strncmp(tmp, "ld l,(ix-", 9) != 0)
        return 0;
    p = tmp + 9;
    if (*p < '0' || *p > '9')
        return 0;
    lo = 0;
    while (*p >= '0' && *p <= '9')
        lo = lo * 10 + (*p++ - '0');
    if (*p != ')' || p[1] != 0 || lo <= 1)
        return 0;

    if (i + 1 >= nlines)
        return 0;
    sprintf(hpat, "ld h,(ix-%d)", lo - 1);
    if (!eq(i + 1, hpat))
        return 0;

    *n = lo;
    return 1;
}

/* Parse the two-line "ld (ix-N),l" / "ld (ix-(N-1)),h" shape dcc's own
 * codegen always emits for a 16-bit ix-relative local's word store - the
 * store-side counterpart of peep_parse_ld_hl_ix_pair just above. *n is the
 * low byte's offset magnitude (N). Returns 1 and implicitly consumes lines
 * i and i+1 on success. */
static int peep_parse_st_hl_ix_pair(int i, int *n)
{
    char tmp[MAX_LINE];
    const char *p;
    int lo;
    char hpat[32];

    strip_peep_comment_copy(tmp, lines[i]);
    if (strncmp(tmp, "ld (ix-", 7) != 0)
        return 0;
    p = tmp + 7;
    if (*p < '0' || *p > '9')
        return 0;
    lo = 0;
    while (*p >= '0' && *p <= '9')
        lo = lo * 10 + (*p++ - '0');
    if (strcmp(p, "),l") != 0 || lo <= 1)
        return 0;

    if (i + 1 >= nlines)
        return 0;
    sprintf(hpat, "ld (ix-%d),h", lo - 1);
    if (!eq(i + 1, hpat))
        return 0;

    *n = lo;
    return 1;
}

/*
 * pass_ix_word_zero_test_via_mem:
 *
 * ix-relative counterpart of pass_word_zero_test_via_mem above: dcc's
 * standard ix-relative word reload ("ld l,(ix-N)/ld h,(ix-(N-1))") still
 * assembles the full word into HL even when the only thing done with it
 * next is a 16-bit zero test ("ld a,h/or l") - confirmed via
 * tests/cobint.c's OP_AND/OP_OR handlers, immediately after
 * pass_word_zero_test_via_mem has already collapsed the sibling (hl)-
 * addressed load for the other operand. Z80's OR can address an ix-
 * relative byte directly (already used elsewhere in this file - see
 * pass_zeroext_byte_cmp_const below), so the low byte never needs to
 * land in L at all.
 *
 *     ld l,(ix-N)          ld a,(ix-(N-1))
 *     ld h,(ix-(N-1)) ==>  or (ix-N)
 *     ld a,h
 *     or l
 *
 * Only fires when H and L are both provably dead afterward
 * (peep_registers_dead_after): unlike the original, this never puts the
 * reloaded word's value in HL at all, only its zero-ness in the flags.
 */
static int pass_ix_word_zero_test_via_mem(void)
{
    int i;
    int changed = 0;
    const unsigned regs = PEEP_REG_H | PEEP_REG_L;

    for (i = 0; i + 3 < nlines; i++) {
        int n;
        char loline[32], orline[32];

        if (!parse_load_ix_pair(lines[i], lines[i+1], &n))
            continue;
        if (n >= 0) {
            int begin,end,k,local=0;
            find_function_bounds_any(i,&begin,&end);
            for(k=begin;k<end;++k) if(strstr(lines[k],"(ix-")!=NULL) {local=1;break;}
            if(!local) continue; /* Preserve the frameless parameter rewrite. */
        }
        if (!eq(i + 2, "ld a,h") || !eq(i + 3, "or l"))
            continue;
        if (!peep_registers_dead_after(i + 3, regs))
            continue;

        sprintf(loline, "ld a,(ix%+d)", n + 1);
        sprintf(orline, "or (ix%+d)", n);
        replace1_tagged(i, loline, "ix_word_zero_test_via_mem");
        replace1(i + 1, orline);
        delete_n(i + 2, 2);
        changed = 1;
        if (i > 0)
            --i;
    }

    return changed;
}

/*
 * mir-text-size: a phi merge into a homed local can be reached by more than
 * one alias label immediately preceding the same merge point (e.g. an
 * empty `else` arm whose only content is materializing a constant before
 * falling through several consecutive labels into the merge). Each such
 * alias label independently re-resolves and re-emits the identical reload-
 * then-store copy, producing this exact 4-line block twice back to back:
 *
 *   ld l,(ix-M)      ld l,(ix-M)
 *   ld h,(ix-(M-1))  ld h,(ix-(M-1))
 *   ld (ix-N),l  ==>  (deleted - dead repeat of the block on the left)
 *   ld (ix-(N-1)),h
 *
 * The second occurrence is pure waste: it reloads and re-stores the exact
 * same value to the exact same destination with nothing in between that
 * could have changed it. Fixing this at its source (the MIR emitter that
 * decides which edges need a phi copy) was tried and reverted - it also
 * changes the byte counts the backend's own candidate-selection cost model
 * compares, which shifted which of several competing code-generation
 * strategies won for unrelated constructs elsewhere in the same function,
 * regressing some apps while improving others (confirmed via full-suite
 * measurement, not a hypothetical). Collapsing the duplicate here instead,
 * strictly after the backend has already committed to its output, cannot
 * perturb any selection decision - dccpeep only ever cleans up text that
 * already "won".
 */
static int pass_dedup_ix_pair_reload_store(void)
{
    int i;
    int changed = 0;

    for (i = 0; i + 7 < nlines; ++i) {
        int load_off, store_off;
        int load_off2, store_off2;

        if (!peep_parse_ld_hl_ix_pair(i, &load_off))
            continue;
        if (!peep_parse_st_hl_ix_pair(i + 2, &store_off))
            continue;
        if (!peep_parse_ld_hl_ix_pair(i + 4, &load_off2))
            continue;
        if (!peep_parse_st_hl_ix_pair(i + 6, &store_off2))
            continue;
        if (load_off != load_off2 || store_off != store_off2)
            continue;

        delete_n(i + 4, 4);
        changed = 1;
    }

    return changed;
}

/* Is ix-offset `off` (the low byte; off-1 is the paired high byte) written
 * to - via any "ld (ix-off),R" or "ld (ix-off),imm" - anywhere in
 * [start,end)? A write's destination always has a trailing comma right
 * after the closing paren ("ld (ix-N),e"), which a read never does ("ld
 * e,(ix-N)" ends the operand there instead) - the same asymmetry
 * symbol_written_in_range above exploits for "NAME),hl" vs a bare reload,
 * just applied to an ix-relative offset instead of a symbol name. */
static int ix_offset_written_in_range(int off, int start, int end)
{
    char pat_lo[24], pat_hi[24];
    char clean[MAX_LINE];
    int i;

    sprintf(pat_lo, "(ix-%d),", off);
    sprintf(pat_hi, "(ix-%d),", off - 1);
    for (i = start; i < end; i++) {
        strip_peep_comment_copy(clean, lines[i]);
        if (strstr(clean, pat_lo) != NULL || strstr(clean, pat_hi) != NULL)
            return 1;
    }
    return 0;
}

/*
 * pass_cache_ix_local_word_reload:
 *
 * The ix-frame counterpart of pass_cache_global_word_reload above, for the
 * exact same "reloaded more than once in a short hazard-free span" waste,
 * just for a word-sized LOCAL (frame slot) instead of a global. Confirmed
 * on tests/bint.c's OP_STA handler (`mem[sym[si].base+idx] = v;`): si, idx,
 * and v are all plain run()-locals, each materialized once (from an
 * earlier computation or a popv() call) and reloaded once more, tens of
 * instructions of bounds-check logic later, via two full "ld r,(ix+d)"
 * byte reads each way (19 T-states apiece) - none of it inline-call-
 * argument machinery (that's pass_inline_temp_spill_to_stack /
 * inline_temp_de_live's territory, gated on a compiler-emitted tag this
 * pass doesn't need and doesn't look for), so nothing else in this file
 * previously touched it.
 *
 * Shares pass_cache_global_word_reload's entire hazard-segmentation
 * machinery (line_clobbers_bc segment boundaries, the label/function-marker
 * boundary fix from the cobint "too many statements" miscompile,
 * bc_regalloc_claimed_before against dcc's own reg_alloc from the forint.c
 * eval_e miscompile, and the "declined if the segment is bounded by another
 * pass's still-pending load" rule from the tptrlhs.c gpwrap/gpleaf
 * miscompile) - see that pass's own comments for why each of those is
 * load-bearing, not just defensive. The one addition specific to locals: no
 * whole-file write-count proof is needed (unlike a global, an ix-relative
 * offset only means anything within this one function, and a segment
 * already never crosses a call or a function boundary), just that the
 * offset isn't written anywhere in-segment (ix_offset_written_in_range
 * above), and that no store through a pointer can reach it: one in the
 * segment declines once the function takes any frame address
 * (range_takes_frame_address), as for a global whose address escapes.
 *
 * Uses line_clobbers_bc directly for its own segment boundaries - this
 * pass's own target shape (a value materialized once, then reloaded across
 * a run of comparisons) originally hit line_clobbers_bc's "jp c,LABEL"/
 * "jr c,LABEL"/"ret c" false positive (the bare "C" condition code read as
 * a reference to register C) constantly enough, on exactly the
 * bounds-check bodies that motivated this pass, that a local exclusion
 * lived here first - see line_clobbers_bc's own comment for why that fix
 * was moved there instead once it became clear other passes sharing that
 * function (pass_word_loop_var_to_reg_bc, pass_byte_loop_var_to_reg_c, ...)
 * could benefit from it too, not just this one. */

/* Is BC used ANYWHERE in the function containing `at` - not just
 * backward from `at` (bc_regalloc_claimed_before's own scope), and not
 * just for dcc's own compiler-level reg_alloc priming pattern
 * (bc_regalloc_claimed_before's own trigger)? This pass runs after the
 * main fixed-point loop has already fully converged (see this pass's own
 * call site for why), by which point pass_word_loop_var_to_reg_bc and
 * pass_byte_loop_var_to_reg_c may already have promoted some OTHER local
 * into BC/C for the function's ENTIRE body - a dccpeep-level reservation
 * with its own text signature ("; peep: word_loop_var_bc" / "; peep:
 * byte_loop_var_c"), invisible to bc_regalloc_claimed_before, which only
 * recognizes dcc's own "ld c,(ix+d)" compiler-side priming line. Confirmed
 * as a real miscompile (an infinite loop) on tests/tlngnarw.c's heap_pop:
 * pass_word_loop_var_to_reg_bc had already promoted the loop's own index
 * into BC for heap_pop's whole body; this pass, not recognizing that
 * reservation at all, cached a completely unrelated ix-relative local into
 * BC too, silently corrupting the live loop variable.
 *
 * Conservative by construction: rather than enumerate every pass that
 * might reserve BC/C this same way (fragile against any future one this
 * file doesn't know about yet), this declines to cache anything in BC
 * anywhere in a function where BC or C is mentioned at all, by
 * line_clobbers_bc's own definition - the same per-token test already used
 * for this pass's own segment boundaries, just applied to the whole
 * function instead of one segment. Strictly more conservative than
 * necessary (a function that uses C only in a part that provably can't
 * overlap this pass's own candidate span still declines), but simple, and
 * matches this codebase's own established default of forgoing a smaller
 * optimization rather than risking a data-corrupting one. */
/* Shared implementation behind every "is this register already spoken for
 * anywhere in this function?" gate.
 *
 * Three passes needed the same three-part answer and each had spelled it out
 * separately: scan the enclosing function, skip the lines THIS pass itself
 * tagged on an earlier segment, and report any remaining use of the register.
 * The tag exclusion is what makes a segment-scoped cache legal at all - each
 * one is bounded by its own hazard scan, so an already-closed cache earlier in
 * the same function must not veto a later unrelated one. Without it only the
 * very first segment in any function could ever benefit, which measured as
 * most of pass_cache_ix_local_word_reload's value on tests/bint.c alone.
 *
 * Everything else that mentions the register still counts, by design: dcc's
 * own compiler priming, pass_word_loop_var_to_reg_bc,
 * pass_byte_loop_var_to_reg_c, pass_promote_ix_pointer_to_iy, or anything
 * this file does not have a name for yet. Deliberately more conservative than
 * strictly necessary - a function that uses the register only where it
 * provably cannot overlap the caller's span still declines - but simple, and
 * in keeping with this codebase's default of forgoing a smaller optimisation
 * rather than risking a data-corrupting one. */
int peep_reg_used_in_function(int at, const char *own_tag,
                                     int (*line_uses_reg)(const char *))
{
    int func_start, func_end;
    int k;

    find_function_bounds_any(at, &func_start, &func_end);
    for (k = func_start; k < func_end; ++k) {
        if (own_tag != NULL && strstr(lines[k], own_tag) != NULL)
            continue;
        if (line_uses_reg(lines[k]))
            return 1;
    }
    return 0;
}

static int ix_cache_bc_used_in_function(int at)
{
    int func_start, func_end;
    int k;

    find_function_bounds_any(at, &func_start, &func_end);
    for (k = func_start; k < func_end; ++k) {
        if (strstr(lines[k], "ix_local_word_cache"))
            continue;
        /* Lines dcc has both claimed and explicitly released are accounted
         * for: they are that candidate's own priming and uses, and dcc has
         * told us exactly where its live range ends. The caller separately
         * proves its own segment does not overlap any claim
         * (bc_regalloc_claimed_in_range), so a released span elsewhere in
         * the function is no reason to forfeit BC here - which under the
         * old blanket scan it always was. This extra allowance is why this
         * one cannot simply call peep_reg_used_in_function. */
        if (line_in_released_bc_claim(k))
            continue;
        if (line_clobbers_bc(lines[k]))
            return 1;
    }
    return 0;
}
static int pass_cache_ix_local_word_reload(void)
{
    int i;
    int changed = 0;
    int segstart;

    segstart = 0;
    for (i = 0; i <= nlines; i++) {
        int j, k;
        int off;
        int best_off, best_count;
        struct { int off; int count; } seen[32];
        int nseen;
        int occ[64];
        int noc;
        int delta;

        if (i < nlines && !strstr(lines[i],"@dcc.volatile-access") && !line_clobbers_bc(lines[i]) &&
            !starts_label(lines[i]) && !line_starts_function_marker(lines[i]))
            continue;

        /* [segstart, i) is one hazard-free segment. Find the best repeated
         * ix-relative word reload within it. Scanning one line at a time
         * (rather than skipping past a matched pair's second line) is safe:
         * a pair's own second line ("ld h,(ix-(N-1))") never itself starts
         * with "ld l,(ix-", so it silently fails to match as some other
         * pair's first line and the scan just continues. */
        nseen = 0;
        for (j = segstart; j < i; j++) {
            if (!peep_parse_ld_hl_ix_pair(j, &off))
                continue;
            for (k = 0; k < nseen; k++)
                if (seen[k].off == off) break;
            if (k == nseen) {
                if (nseen < 32) { seen[nseen].off = off; seen[nseen].count = 1; nseen++; }
            } else {
                seen[k].count++;
            }
        }

        best_count = 0;
        best_off = 0;
        for (k = 0; k < nseen; k++) {
            if (seen[k].count > best_count) {
                best_count = seen[k].count;
                best_off = seen[k].off;
            }
        }

        /* See pass_cache_global_word_reload's own identical check (tptrlhs.c
         * gpwrap/gpleaf miscompile) - refuse to start a brand new cache in a
         * segment bounded by anyone else's (or this pass's own, from an
         * earlier segment) still-pending load. */
        if (i < nlines && (strstr(lines[i], "global_word_cache_load") ||
                            strstr(lines[i], "ix_local_word_cache_load")))
            best_count = 0;

        /* >= 3, not >= 2: see pass_cache_global_word_reload's own comment
         * for the cost/benefit reasoning behind requiring a clear margin,
         * not just a break-even one - the numbers differ here (a two-byte
         * ix-relative reload is 38 T-states, not 16, so the margin per
         * avoided reload is even wider than the global case's), but the
         * same "don't rewrite a pattern some other, more specific pass might
         * still want to match in its original form" caution applies, and
         * >= 3 is the threshold already proven safe for that. */
        if (best_count >= 3 && !bc_regalloc_claimed_in_range(segstart, i + 1) &&
            !ix_cache_bc_used_in_function(i)) {
            noc = 0;
            for (j = segstart; j < i; j++) {
                if (!peep_parse_ld_hl_ix_pair(j, &off)) continue;
                if (off != best_off) continue;
                if (noc < 64) occ[noc++] = j;
            }

            /* Unlike symbol_written_in_range for a global (checked across
             * the WHOLE segment, since a global can legitimately be read
             * before this segment even starts), a local's own leading
             * write - materializing it in the first place - is always
             * inside [segstart, occ[0]) here: every local is written
             * before its first read, so checking from segstart would flag
             * that ordinary initialization as a hazard on every single
             * candidate, never firing at all. What actually matters is
             * whether the slot is reassigned anywhere from occ[0]'s own
             * reload onward - occ[0]+2 skips past that reload's own two
             * lines, which read, not write, the slot. */
            if (noc > 0 && ix_offset_written_in_range(best_off, occ[0] + 2, i))
                noc = 0;
            /* Nor through a pointer, once the function has taken a frame
             * address: `p = (unsigned char *)&k; ... p[0] = 7;` between reads
             * of k. */
            if (noc > 0 && range_may_store_through_pointer(occ[0] + 2, i)) {
                int func_start, func_end;

                find_function_bounds_any(i - 1, &func_start, &func_end);
                if (range_takes_frame_address(func_start, func_end))
                    noc = 0;
            }

            if (noc > 0) {
                delta = 0;
                /* Last occurrence first, same reasoning as
                 * pass_cache_global_word_reload: insert/delete only ever
                 * shift indices at or after the edit point. Each
                 * occurrence is a 2-line pair ("ld l,.."/"ld h,.."),
                 * replaced with a 2-line register move ("ld l,c"/"ld
                 * h,b"), so no line-count delta at the occurrence itself. */
                for (k = noc - 1; k >= 1; k--) {
                    replace1_tagged(occ[k], "ld l,c", "ix_local_word_cache_load");
                    replace1(occ[k] + 1, "ld h,b");
                    changed = 1;
                }

                /* occ[0] is left as the real reload, with the cache primed
                 * right after it. */
                insert_line_tagged(occ[0] + 2, "ld c,l", "ix_local_word_cache_store");
                insert_line(occ[0] + 3, "ld b,h");
                delta = 2;
                changed = 1;

                i += delta;
            }
        }

        segstart = i + 1;
    }

    return changed;
}

/* Forward declarations: both defined further down this file (line_mentions_iy
 * alongside pass_promote_ix_pointer_to_iy, peep_parse_ld_de_ix_pair alongside
 * that same pass's other parse helpers), needed here for pass_cache_ix_
 * spill_via_iy below. */
static int line_mentions_iy(const char *line);
static int peep_parse_ld_de_ix_pair(int line, int *offset);

static int line_is_call_or_rst(const char *line)
{
    char clean[MAX_LINE];

    strip_peep_comment_lower_copy(clean, line);
    if (strncmp(clean, "call", 4) == 0 && (clean[4] == ' ' || clean[4] == '\t'))
        return 1;
    if (strncmp(clean, "rst", 3) == 0 && (clean[3] == ' ' || clean[3] == '\t'))
        return 1;
    return 0;
}

static int exx_spill_span_line_safe(int line)
{
    const PeepLineInfo *info;
    char clean[MAX_LINE];

    info = peep_line_info(line);
    if (info == NULL || info->kind == PEEP_LINE_OPAQUE ||
        info->kind == PEEP_LINE_DIRECTIVE || info->kind == PEEP_LINE_LABEL)
        return 0;
    if (info->kind == PEEP_LINE_BLANK || info->kind == PEEP_LINE_COMMENT)
        return 1;
    if (info->effects.control_flow ||
        ((info->effects.reads | info->effects.writes) &
         (PEEP_REG_BC | PEEP_REG_DE)) != 0 ||
        ((info->effects.reads | info->effects.writes) & PEEP_REG_SP) != 0 ||
        ((info->effects.memory_read | info->effects.memory_written) &
         PEEP_MEM_STACK) != 0)
        return 0;
    if (!info->effects.unknown)
        return 1;

    strip_peep_comment_lower_copy(clean, lines[line]);
    return !strcmp(clean, "nop") || !strcmp(clean, "ex de,hl");
}

static int function_uses_exx(int at)
{
    int func_start, func_end;
    int line;

    find_function_bounds_any(at, &func_start, &func_end);
    for (line = func_start; line < func_end; ++line)
        if (eq(line, "exx") &&
            strstr(lines[line], "ix_spill_exx") == NULL)
            return 1;
    return 0;
}

static int function_uses_any_exx(int at)
{
    int func_start, func_end;
    int line;

    find_function_bounds_any(at, &func_start, &func_end);
    for (line = func_start; line < func_end; ++line)
        if (eq(line, "exx"))
            return 1;
    return 0;
}

static int carry_overwritten_after_local_jump(int line, int func_start,
                                              int func_end)
{
    char clean[MAX_LINE], target[128];
    int target_line;
    int k;

    if (line < func_start || line >= func_end ||
        !jump_target_any(lines[line], target) || target[0] == '(')
        return 0;
    strip_peep_comment_lower_copy(clean, lines[line]);
    if ((strncmp(clean, "jp ", 3) != 0 &&
         strncmp(clean, "jr ", 3) != 0) || strchr(clean, ',') != NULL)
        return 0;
    target_line = find_label_line_in_range(target, func_start, func_end);
    if (target_line < 0)
        return 0;

    for (k = target_line + 1;
         k < func_end && k <= target_line + 24; ++k) {
        const PeepLineInfo *info = peep_line_info(k);

        if (info == NULL || info->kind == PEEP_LINE_DIRECTIVE ||
            info->kind == PEEP_LINE_OPAQUE)
            return 0;
        if (info->kind != PEEP_LINE_INSTRUCTION)
            continue;
        if (info->effects.unknown) {
            strip_peep_comment_lower_copy(clean, lines[k]);
            if (strcmp(clean, "ex de,hl") != 0)
                return 0;
            continue;
        }
        if (!strcmp(info->mnemonic, "adc") ||
            !strcmp(info->mnemonic, "sbc") ||
            (info->effects.flags_read & PEEP_FLAG_C) != 0)
            return 0;
        if (strcmp(info->mnemonic, "inc") != 0 &&
            strcmp(info->mnemonic, "dec") != 0 &&
            (info->effects.flags_written & PEEP_FLAG_C) != 0)
            return 1;
        if (info->effects.control_flow)
            return 0;
    }
    return 0;
}

/* Replace a profitable run of native IY increments with a balanced use of
 * the alternate DE bank. EXX preserves every visible register, and the
 * function-wide ownership check ensures no generated or user-written EXX
 * depends on the alternate bank. ADD IY,DE changes carry while INC IY does
 * not, so CFG liveness or a bounded direct-backedge scan must prove carry
 * overwritten before any read after the complete run. */
static int pass_fold_wide_iy_increment(void)
{
    int i;
    int changed = 0;

    build_user_asm_mask();
    for (i = nlines - 1; i >= 0; --i) {
        int func_start, func_end;
        int k;

        if (strncmp(lines[i], "; static function ", 18) != 0 &&
            strncmp(lines[i], "public ", 7) != 0)
            continue;
        find_function_bounds_any(i + 1, &func_start, &func_end);
        if (func_start != i ||
            mask_range_is_user_asm(func_start, func_end) ||
            function_uses_any_exx(i))
            continue;

        for (k = func_end - 1; k > func_start; --k) {
            int run_end;
            int count;
            char immediate[48];

            if (!eq(k, "inc iy"))
                continue;
            run_end = k;
            while (k > func_start + 1 && eq(k - 1, "inc iy"))
                --k;
            count = run_end - k + 1;
            if (count < 4 ||
                (!peep_flags_dead_after(run_end, PEEP_FLAG_C) &&
                 !carry_overwritten_after_local_jump(
                     run_end + 1, func_start, func_end)))
                continue;
            replace1_tagged(k, "exx", "wide_iy_increment");
            sprintf(immediate, "ld de,%d", count);
            replace1_tagged(k + 1, immediate, "wide_iy_increment");
            replace1_tagged(k + 2, "add iy,de", "wide_iy_increment");
            replace1_tagged(k + 3, "exx", "wide_iy_increment");
            delete_n(k + 4, count - 4);
            changed = 1;
        }
    }
    return changed;
}

static int bc_dead_on_straight_exit(int start, int func_end)
{
    int line;
    char clean[MAX_LINE];

    for (line = start; line < func_end; ++line) {
        const PeepLineInfo *info = peep_line_info(line);

        if (info == NULL || info->kind == PEEP_LINE_OPAQUE ||
            info->kind == PEEP_LINE_DIRECTIVE ||
            info->kind == PEEP_LINE_LABEL)
            return 0;
        if (info->kind == PEEP_LINE_BLANK ||
            info->kind == PEEP_LINE_COMMENT)
            continue;
        if (info->opcode == PEEP_OPCODE_RET)
            return eq(line, "ret");
        if (info->effects.unknown) {
            strip_peep_comment_lower_copy(clean, lines[line]);
            if (!strcmp(clean, "nop") || !strcmp(clean, "ex de,hl"))
                continue;
            return 0;
        }
        if (info->effects.control_flow ||
            ((info->effects.reads | info->effects.writes) &
             PEEP_REG_BC) != 0)
            return 0;
    }
    return 0;
}

/* Is ix-offset `off` (signed, as returned by peep_parse_st_ix_pair/
 * peep_parse_ld_de_ix_pair - NOT the positive-magnitude convention
 * ix_offset_written_in_range above uses) referenced anywhere in
 * [func_start,func_end) OTHER than at the four given line indices (the
 * matched store's two lines and the matched reload's two lines)? Read OR
 * write, any register - stronger than ix_offset_written_in_range needs,
 * because this pass eliminates the frame slot's only store and only
 * reload both (pass_cache_ix_local_word_reload, by contrast, keeps a real
 * first store/reload pair around and only rewrites repeats, so it only
 * ever needs to rule out a WRITE, never a read, in between). */
static int ix_offset_pair_referenced_outside(int off, int func_start, int func_end,
                                             int excl_a, int excl_b, int excl_c, int excl_d)
{
    char pat_lo[24], pat_hi[24];
    int i;

    sprintf(pat_lo, "(ix%+d)", off);
    sprintf(pat_hi, "(ix%+d)", off + 1);
    for (i = func_start; i < func_end; ++i) {
        if (i == excl_a || i == excl_b || i == excl_c || i == excl_d)
            continue;
        if (strstr(lines[i], pat_lo) != NULL || strstr(lines[i], pat_hi) != NULL)
            return 1;
    }
    return 0;
}

/*
 * pass_cache_ix_spill_via_exx:
 *
 * A block-scoped C temp materialized once from a computed value and read
 * back exactly once shortly after (e.g. `{ int _t = lst[--lsp]; lst[lsp-1]
 * += _t; }` - fint.c's OP_ADD/SUB/MUL/EQ/NE/LT/GT/AND/OR, hit on nearly
 * every binary VM opcode) round-trips through its own frame slot: `ld
 * (ix+N),l` / `ld (ix+N+1),h` to store (38T), then later `ld e,(ix+N)` /
 * `ld d,(ix+N+1)` to reload (38T) - 76T total for a value that's dead the
 * instant it's reloaded. pass_cache_ix_local_word_reload (just above)
 * targets a related but different shape - a value reloaded 3+ times, kept
 * in BC - and never fires here: its own >=3-reload threshold is never met
 * by a single store-then-single-reload. BC itself is also frequently
 * unavailable for this shape specifically: run_at-style giant dispatch
 * functions often already reserve BC/C for a DIFFERENT, whole-function
 * global-pointer cache (pass_cache_global_word_reload), which
 * ix_cache_bc_used_in_function's own deliberately whole-function-
 * conservative check (see its comment) correctly declines to disturb.
 *
 * Cache the value in the alternate HL bank. BC is stack-saved because EXX
 * swaps it too; the span proof excludes BC/DE use, calls, control flow, and
 * stack mutation. At the reload, a second EXX exposes the cached HL, the
 * value is pushed, and a third EXX restores the live HL before DE receives
 * the cached value. This is 54T versus the original 76T and 7 bytes versus
 * 12. When a straight-line epilogue proves BC dead, its save/restore is
 * omitted for 33T and 5 bytes. No ABI-visible callee-saved register is
 * borrowed.
 *
 * Narrower than pass_promote_ix_pointer_to_iy's whole-function register
 * promotion: the alternate bank only needs to survive a short, straight-line
 * span here, so this requires simply that no call, control-flow edge, label,
 * BC/DE access, or stack mutation falls between the store and matched reload.
 * Both H and L must be redefined before either is read, because EXX moves the
 * cached value out of the main HL bank for the duration of the span.
 * The function must not use EXX independently because the alternate bank has
 * no liveness metadata. The frame slot must be referenced nowhere else in the
 * function at all (ix_offset_pair_referenced_outside - stronger
 * than pass_cache_ix_local_word_reload needs, since that pass keeps the
 * real memory slot around for its first, unrewritten occurrence - this
 * pass eliminates the memory slot's only store and only reload both, so
 * nothing else may depend on it holding the value).
 */
static int pass_cache_ix_spill_via_exx(void)
{
    int i;
    int changed = 0;

    for (i = 0; i + 1 < nlines; ++i) {
        int off, reload_off;
        int func_start, func_end;
        int reload_line;
        int save_bc;
        int k;
        unsigned hl_written;

        if (!peep_parse_st_ix_pair(lines[i], lines[i + 1], &off))
            continue;

        find_function_bounds_any(i, &func_start, &func_end);

        reload_line = -1;
        hl_written = 0;
        for (k = i + 2; k < func_end; ++k) {
            const PeepLineInfo *info;
            int other_off;

            if (starts_label(lines[k]) || line_starts_function_marker(lines[k]) ||
                line_is_call_or_rst(lines[k]))
                break;
            if (peep_parse_ld_de_ix_pair(k, &reload_off) && reload_off == off) {
                if ((hl_written & PEEP_REG_HL) == PEEP_REG_HL)
                    reload_line = k;
                break;
            }
            if (!exx_spill_span_line_safe(k))
                break;
            info = peep_line_info(k);
            if (info != NULL && !info->effects.unknown) {
                if ((info->effects.reads & PEEP_REG_HL & ~hl_written) != 0)
                    break;
                hl_written |= info->effects.writes & PEEP_REG_HL;
            }
            /* A DIFFERENT local's own store (e.g. tests/tstruct.c's
             * `i = "Karina"; j = "Winter";` - two distinct register-char*
             * locals, each independently store/reload-shaped) landing
             * inside THIS candidate's span means the two candidates'
             * store-to-reload spans overlap: both would claim IY for
             * themselves, and whichever fires second clobbers the first's
             * still-pending value before its own reload ever runs - a real
             * miscompile (tstruct's stack[0]/[1] fields all reading back
             * the LAST-stored string instead of their own) caught by the
             * full suite before this pass ever shipped. Declining whenever
             * another store-shaped line appears in the span - regardless
             * of whether IT ends up qualifying as its own candidate - is
             * the simple, sufficient fix: it forces every accepted
             * candidate's span to be genuinely self-contained. */
            if (k != i && k + 1 < nlines &&
                peep_parse_st_ix_pair(lines[k], lines[k + 1], &other_off)) {
                break;
            }
        }
        if (reload_line < 0 || function_uses_exx(i))
            continue;

        if (ix_offset_pair_referenced_outside(off, func_start, func_end,
                                              i, i + 1, reload_line, reload_line + 1))
            continue;
        /* Removing the store also removes the value seen through any
         * frame pointer, including a different member of a local union. */
        {
            int addressed = 0;
            for (k = func_start; k < func_end; ++k) {
                long lowest;
                int known_address = scan_ix_frame_addr(k, &lowest);
                if ((known_address && lowest <= off + 1) ||
                    (!known_address && eq(k, "push ix") && k + 1 < func_end &&
                     !strncmp(lines[k + 1], "pop ", 4)) ||
                    (eq(k, "add hl,sp") && k + 1 < func_end &&
                     !eq(k + 1, "ld sp,hl"))) {
                    addressed = 1;
                    break;
                }
            }
            if (addressed)
                continue;
        }

        save_bc = !bc_dead_on_straight_exit(
            reload_line + 2, func_end);
        if (save_bc) {
            replace1_tagged(i, "push bc", "ix_spill_exx");
            replace1_tagged(i + 1, "exx", "ix_spill_exx");
        } else {
            replace1_tagged(i, "exx", "ix_spill_exx");
            delete_n(i + 1, 1);
            --reload_line;
        }
        replace1_tagged(reload_line, "exx", "ix_spill_exx");
        replace1_tagged(reload_line + 1, "push hl", "ix_spill_exx");
        insert_line_tagged(reload_line + 2, "exx", "ix_spill_exx");
        insert_line_tagged(reload_line + 3, "pop de", "ix_spill_exx");
        if (save_bc)
            insert_line_tagged(reload_line + 4, "pop bc", "ix_spill_exx");
        changed = 1;
    }

    return changed;
}

/* Leaf helpers can reserve an otherwise unused BC for an immutable word
 * argument, including reads reached through different CFG arms. The incoming
 * copy cannot change without an explicit store or an escaped frame address. */
/* A call-free leaf with an unescaped frame may keep a frequently accessed
 * local word in otherwise unused BC across all CFG arms. Each access is a
 * byte-for-byte register substitution; volatile locals and unknown effects
 * decline. Initial writes must precede all reads and control-flow splits. */
/* A one-bit self shift needs no register round trip when its result
 * registers are dead. Require compiler-owned, nonvolatile frames;
 * match every byte independently because wide spill homes need not be laid
 * out in register order. */
/* Promote a private word whose register round trips already use BC. The
 * call-free compiler-owned leaf may use BC only for this accumulator, its
 * full-word add, and a dead temporary used to test a masked byte. Keeping
 * the accumulator resident removes the repeated save/load/store shuffles. */
/* For these late scalar folds, follow the actual jump condition and
 * documented 16-bit flag effects. The shared effects model deliberately
 * overestimates branch uses; changing it globally would disturb structural
 * passes and their cost choices. Unknown instructions and ABI exits decline. */
static unsigned scalar_branch_flags(int line)
{
    const PeepLineInfo *info=peep_line_info(line);
    char condition[8],clean[MAX_LINE],*comma;
    if(info && (info->opcode==PEEP_OPCODE_JP || info->opcode==PEEP_OPCODE_JR)) {
        size_t length;
        strip_peep_comment_copy(clean,lines[line]);
        comma=strchr(clean,',');
        if(comma==NULL)return 0;
        length=(size_t)(comma-(clean+3));
        while(length && isspace((unsigned char)clean[3+length-1]))--length;
        if(length==0 || length>=sizeof(condition))return ~0U;
        memcpy(condition,clean+3,length);condition[length]=0;
        if(!strcmp(condition,"c") || !strcmp(condition,"nc"))return PEEP_FLAG_C;
        if(!strcmp(condition,"z") || !strcmp(condition,"nz"))return PEEP_FLAG_Z;
        if(!strcmp(condition,"m") || !strcmp(condition,"p"))return PEEP_FLAG_S;
        if(!strcmp(condition,"pe") || !strcmp(condition,"po"))return PEEP_FLAG_PV;
    }
    return info?info->effects.flags_read:~0U;
}

static int scalar_flags_dead_after(int line,unsigned flags)
{
    unsigned bit;
    int *queue=(int *)malloc((size_t)nlines*sizeof(int));
    unsigned char *seen=(unsigned char *)malloc((size_t)nlines);
    int safe=queue!=NULL && seen!=NULL;
    for(bit=PEEP_FLAG_C;safe && bit<=PEEP_FLAG_PV;bit<<=1)if(flags&bit) {
        const PeepFlowLine *origin=peep_flow_line(line);
        int head=0,tail=0,j;
        memset(seen,0,(size_t)nlines);
        if(!origin || !origin->successor_count){safe=0;break;}
        for(j=0;j<origin->successor_count;++j) {
            int next=origin->successors[j];
            if(!seen[next]){seen[next]=1;queue[tail++]=next;}
        }
        while(head<tail && safe) {
            int at=queue[head++];
            const PeepLineInfo *info=peep_line_info(at);
            const PeepFlowLine *flow=peep_flow_line(at);
            unsigned writes=info->effects.flags_written;
            if(info->effects.unknown || (scalar_branch_flags(at)&bit)) {safe=0;break;}
            if((!strcmp(info->mnemonic,"inc") || !strcmp(info->mnemonic,"dec"))) {
                if(info->left.kind==PEEP_OPERAND_REGISTER &&
                   (info->left.registers==PEEP_REG_HL || info->left.registers==PEEP_REG_DE ||
                    info->left.registers==PEEP_REG_BC || info->left.registers==PEEP_REG_IX ||
                    info->left.registers==PEEP_REG_IY || info->left.registers==PEEP_REG_SP))writes=0;
                else writes&=~PEEP_FLAG_C;
            }
            if(!strcmp(info->mnemonic,"add") &&
               (info->left.registers==PEEP_REG_HL || info->left.registers==PEEP_REG_IX ||
                info->left.registers==PEEP_REG_IY))writes=PEEP_FLAG_C;
            if(info->opcode==PEEP_OPCODE_BLOCK) {safe=0;break;}
            if(writes&bit)continue;
            if(!flow || !flow->successor_count){safe=0;break;}
            for(j=0;j<flow->successor_count;++j) {
                int next=flow->successors[j];
                if(!seen[next]){seen[next]=1;queue[tail++]=next;}
            }
        }
    }
    free(queue);free(seen);return safe;
}

/* A subtraction that keeps both words and whose carry alone decides the jump
 * after it: a byte comparison through A needs no saves. */
static int saved_word_compare(int i)
{
    char target[128];
    const unsigned others=PEEP_FLAG_Z|PEEP_FLAG_S|PEEP_FLAG_PV;

    return i+6<nlines && eq(i,"push hl") && eq(i+1,"push de") && eq(i+2,"or a") &&
        eq(i+3,"sbc hl,de") && eq(i+4,"pop de") && eq(i+5,"pop hl") &&
        jump_target_any(lines[i+6],target) && peep_line_info(i+6) &&
        scalar_branch_flags(i+6)==PEEP_FLAG_C &&
        peep_registers_dead_after(i+6,PEEP_REG_A) && scalar_flags_dead_after(i+6,others);
}

/* Late scalar folds retain the structural loop shapes until larger
 * transforms have finished. Each replacement proves its extra clobbers or
 * changed flags dead on both branch successors. */
static int pass_scalar_word_roundtrips(void)
{
    int i,changed=0;
    unsigned flags=PEEP_FLAG_C|PEEP_FLAG_Z|PEEP_FLAG_S|PEEP_FLAG_PV;
    for(i=0;i+5<nlines;++i) {
        char target[128];
        if(eq(i,"ld l,c") && eq(i+1,"ld h,b")) {
            int shift=i+2;
            if(eq(shift,"ld de,1"))++shift;
            if(eq(shift,"srl h") && eq(shift+1,"rr l") &&
               eq(shift+2,"ld c,l") && eq(shift+3,"ld b,h") &&
               peep_registers_dead_after(shift+3,PEEP_REG_HL)) {
                int keep_de=shift!=i+2 && !peep_registers_dead_after(shift+3,PEEP_REG_DE);
                replace1_tagged(i,keep_de?"ld de,1":"srl b","scalar_word_shift");
                replace1(i+1,keep_de?"srl b":"rr c");
                if(keep_de)replace1(i+2,"rr c");
                delete_n(i+2+keep_de,shift+2-i-keep_de);changed=1;continue;
            }
            if(eq(i+2,"ld a,h") && eq(i+3,"or l") &&
               peep_registers_dead_after(i+3,PEEP_REG_HL)) {
                replace1_tagged(i,"ld a,b","scalar_word_test");replace1(i+1,"or c");
                delete_n(i+2,2);changed=1;continue;
            }
        }
        if(eq(i,"ld l,c") && eq(i+1,"ld a,l") && peep_registers_dead_after(i+1,PEEP_REG_L)) {
            replace1_tagged(i,"ld a,c","scalar_word_test");delete_n(i+1,1);changed=1;continue;
        }
        if(eq(i,"ld iy,1") && eq(i+1,"push de") && eq(i+2,"push iy") &&
           eq(i+3,"pop de") && eq(i+4,"add hl,de") && eq(i+5,"pop de") &&
           peep_registers_dead_after(i+5,PEEP_REG_IY) && scalar_flags_dead_after(i+5,PEEP_FLAG_C)) {
            replace1_tagged(i,"inc hl","scalar_word_increment");delete_n(i+1,5);changed=1;continue;
        }
        if(eq(i,"ld e,l") && eq(i+1,"ld d,h") && eq(i+2,"add hl,de") &&
           peep_registers_dead_after(i+2,PEEP_REG_DE)) {
            replace1_tagged(i,"add hl,hl","scalar_word_double");delete_n(i+1,2);changed=1;continue;
        }
        if(eq(i,"ld h,0") && eq(i+1,"ld a,l") && eq(i+3,"ld l,a") &&
           eq(i+4,"ld a,h") && eq(i+5,"or l") && i+6<nlines &&
           jump_target_any(lines[i+6],target)) {
            const PeepLineInfo *mask=peep_line_info(i+2),*branch=peep_line_info(i+6);
            if(mask && !strcmp(mask->mnemonic,"and") && mask->left.immediate_valid &&
               branch && scalar_branch_flags(i+6)==PEEP_FLAG_Z &&
               peep_registers_dead_after(i+6,PEEP_REG_HL)) {
                delete_n(i+3,3);delete_n(i,1);changed=1;continue;
            }
        }
        if(saved_word_compare(i)) {
            replace1_tagged(i,"ld a,l","scalar_word_compare");replace1(i+1,"sub e");
            replace1(i+2,"ld a,h");replace1(i+3,"sbc a,d");delete_n(i+4,2);changed=1;
        }
    }
    return changed;
}

/* Resolve a leaf's immutable BC frame pointer for a word read/add/write.
 * Every BC use must belong to a matched update, and the address must be
 * formed once in the straight-line entry prefix. No pointer escapes remain.
 * Keep both reads before both writes and mark the direct accesses so later
 * local-register promotion cannot cache a potentially volatile pointee. */
static int pass_leaf_frame_word_update(void)
{
    int i,changed=0;
    for(i=0;i+8<nlines;++i) {
        int start,end,k,at,off=0,init_end,owned=0,safe=1,count=0;
        int matches[1200],lengths[1200];
        if(!eq(i,"push ix") || !eq(i+1,"ld ix,0") || !eq(i+2,"add ix,sp"))continue;
        find_function_bounds_any(i,&start,&end);
        for(k=i+3;k<end;++k)if(strstr(lines[k],"@dcc.lto end ")){end=k;break;}
        if(end-i>=1200)continue;
        for(k=start;k<end;++k)if(strstr(lines[k],"@dcc.frame-cacheable"))owned=1;
        if(!owned)continue;
        for(at=i+3;at+3<end;++at) {
            const PeepLineInfo *info=peep_line_info(at);
            if(info && info->kind==PEEP_LINE_INSTRUCTION && info->effects.control_flow)break;
            if(starts_label(lines[at]))break;
            if(eq(at,"push ix") && eq(at+1,"pop hl"))break;
        }
        if(at+3>=end || !eq(at,"push ix") || !eq(at+1,"pop hl"))continue;
        k=at+2;
        while(k<end && (eq(k,"dec hl") || eq(k,"inc hl"))) {off+=eq(k,"dec hl")?-1:1;++k;}
        if(off < -128 || off > -2 || !eq(k,"ld c,l") || !eq(k+1,"ld b,h"))continue;
        init_end=k+2;
        if(!peep_registers_dead_after(init_end-1,PEEP_REG_HL))continue;
        for(k=i+3;k<end && safe;) {
            const PeepLineInfo *info=peep_line_info(k);
            if(k==at){k=init_end;continue;}
            if(k>=init_end && k+18<end && eq(k,"ld l,c") && eq(k+1,"ld h,b") && eq(k+2,"push hl") &&
               eq(k+3,"ld l,c") && eq(k+4,"ld h,b") && eq(k+5,"ld a,(hl)") &&
               eq(k+6,"inc hl") && eq(k+7,"ld h,(hl)") && eq(k+8,"ld l,a") && eq(k+11,"add hl,de")) {
                const PeepLineInfo *lo=peep_line_info(k+9),*hi=peep_line_info(k+10);
                int tail=k+12;
                if(!lo || !hi || lo->opcode!=PEEP_OPCODE_LD || hi->opcode!=PEEP_OPCODE_LD ||
                   !lo->right.frame_offset_valid || !hi->right.frame_offset_valid ||
                   lo->left.registers!=PEEP_REG_E || hi->left.registers!=PEEP_REG_D ||
                   hi->right.frame_offset!=lo->right.frame_offset+1) {safe=0;break;}
                /* An optional compiler spill of the result stays in place. */
                if(!eq(tail,"ex de,hl")) {
                    const PeepLineInfo *a=peep_line_info(tail),*b=peep_line_info(tail+1);
                    if(!a || !b || a->opcode!=PEEP_OPCODE_LD || b->opcode!=PEEP_OPCODE_LD ||
                       !a->left.frame_offset_valid || !b->left.frame_offset_valid ||
                       a->right.registers!=PEEP_REG_L || b->right.registers!=PEEP_REG_H ||
                       b->left.frame_offset!=a->left.frame_offset+1) {safe=0;break;}
                    tail+=2;
                }
                if(!eq(tail,"ex de,hl") || !eq(tail+1,"pop hl") || !eq(tail+2,"ld (hl),e") ||
                   !eq(tail+3,"inc hl") || !eq(tail+4,"ld (hl),d") ||
                   !peep_registers_dead_after(tail+4,PEEP_REG_HL|PEEP_REG_DE)) {safe=0;break;}
                matches[count]=k;lengths[count++]=tail+5-k;k=tail+5;continue;
            }
            if(eq(k,"push ix") ||
               (info && (info->effects.writes&PEEP_REG_IX) &&
                !(eq(k,"pop ix") && eq(k+1,"ret")))) {safe=0;break;}
            {
                char target[128];
                if(jump_target_any(lines[k],target) &&
                   (target[0]=='(' || find_label_line_in_range(target,init_end,end)<0)) {safe=0;break;}
            }
            if(info && info->kind==PEEP_LINE_INSTRUCTION &&
               (info->opcode==PEEP_OPCODE_CALL ||
                (info->effects.unknown && !eq(k,"srl h") && !eq(k,"rr l")) ||
                ((info->effects.reads|info->effects.writes)&PEEP_REG_BC)))safe=0;
            if(info && info->kind==PEEP_LINE_OPAQUE)safe=0;
            ++k;
        }
        if(!safe || !count)continue;
        while(count--) {
            char line[128];int begin=matches[count],tail=begin+lengths[count]-5;
            sprintf(line,"ld (ix%+d),l ;@dcc.volatile-access",off);replace1(tail,line);
            sprintf(line,"ld (ix%+d),h ;@dcc.volatile-access",off+1);replace1(tail+1,line);
            delete_n(tail+2,3);
            sprintf(line,"ld a,(ix%+d) ;@dcc.volatile-access",off);replace1(begin,line);
            replace1(begin+1,"ld l,a");
            sprintf(line,"ld h,(ix%+d) ;@dcc.volatile-access",off+1);replace1(begin+2,line);
            delete_n(begin+3,6);
        }
        delete_n(at,init_end-at);changed=1;
    }
    return changed;
}

static int pass_leaf_mirrored_word_cache(void)
{
    static const char regs[]="dehl";
    int i,changed=0;
    for(i=0;i+8<nlines;++i) {
        int start,end,k,j,off=0,have=0,init=0,stores=0,reads=0,safe=1,owned=0;
        int lengths[1200],kind[1200],write_end=-1;
        char low[64],high[64],clean[MAX_LINE],target[128];
        if(!eq(i,"push ix") || !eq(i+1,"ld ix,0") || !eq(i+2,"add ix,sp"))continue;
        find_function_bounds_any(i,&start,&end);
        for(k=i+3;k<end;++k)if(strstr(lines[k],"@dcc.lto end ")){end=k;break;}
        if(end-i>=1200 || range_takes_frame_address(i+3,end) || peep_register_claimed_in_range(PEEP_REG_BC,start,end))continue;
        for(k=start;k<end;++k) {
            if(strstr(lines[k],"@dcc.frame-cacheable"))owned=1;
            if(strstr(lines[k],"@dcc.volatile"))safe=0;
        }
        if(!owned || !safe)continue;
        /* Identify the local word's first BC-to-frame mirror. */
        for(k=i+3;k+5<end;++k) {
            const PeepLineInfo *lo=peep_line_info(k+3),*hi=peep_line_info(k+4);
            if(eq(k,"push hl") && eq(k+1,"ld h,b") && eq(k+2,"ld l,c") && eq(k+5,"pop hl") &&
               lo && hi && lo->opcode==PEEP_OPCODE_LD && hi->opcode==PEEP_OPCODE_LD &&
               lo->left.frame_offset_valid && hi->left.frame_offset_valid &&
               lo->left.frame_offset<0 && hi->left.frame_offset==lo->left.frame_offset+1) {
                off=lo->left.frame_offset;have=1;break;
            }
        }
        if(!have)continue;
        sprintf(low,"ld l,(ix%+d)",off);sprintf(high,"ld h,(ix%+d)",off+1);
        memset(lengths,0,sizeof(lengths));memset(kind,0,sizeof(kind));
        for(k=i+3;k<end && safe;) {
            const PeepLineInfo *info=peep_line_info(k);
            char store_lo[64],store_hi[64];
            int rel=k-i;
            sprintf(store_lo,"ld (ix%+d),l",off);sprintf(store_hi,"ld (ix%+d),h",off+1);
            if(k+5<end && eq(k,"push hl") && eq(k+1,"ld h,b") && eq(k+2,"ld l,c") &&
               eq(k+3,store_lo) && eq(k+4,store_hi) && eq(k+5,"pop hl")) {
                if(!init || write_end!=k){safe=0;break;}
                write_end=-1;
                lengths[rel]=6;kind[rel]=1;++stores;k+=6;continue;
            }
            if(init && k+5<end && eq(k,"push hl") && eq(k+1,low) && eq(k+2,high) &&
               eq(k+3,"ld b,h") && eq(k+4,"ld c,l") && eq(k+5,"pop hl")) {
                lengths[rel]=6;kind[rel]=1;++reads;k+=6;continue;
            }
            if(init && k+1<end && eq(k,low) && eq(k+1,high)) {
                lengths[rel]=2;kind[rel]=2;++reads;k+=2;continue;
            }
            /* This Boolean scratch is never observed except by its truth
             * test. Replacing it leaves BC resident and reproduces A/flags. */
            if(init && k+9<end && eq(k,"ld a,l") && eq(k+2,"ld c,a") && eq(k+3,"ld b,0") &&
               eq(k+4,"push hl") && eq(k+5,"ld h,b") && eq(k+6,"ld l,c") &&
               eq(k+7,"ld a,h") && eq(k+8,"or l") && eq(k+9,"pop hl")) {
                const PeepLineInfo *mask=peep_line_info(k+1);
                if(mask && !strcmp(mask->mnemonic,"and") && mask->left.immediate_valid &&
                   mask->left.immediate>=0 && mask->left.immediate<=255) {
                    lengths[rel]=10;kind[rel]=3;k+=10;continue;
                }
            }
            if(init && k+5<end && eq(k,"ld a,c") && eq(k+2,"ld c,a") &&
               eq(k+3,"ld a,b") && eq(k+5,"ld b,a")) {
                int match=0;
                for(j=0;j<2;++j) {
                    char a[32],b[32];sprintf(a,"add a,%c",regs[j*2+1]);sprintf(b,"adc a,%c",regs[j*2]);
                    if(eq(k+1,a) && eq(k+4,b))match=1;
                }
                if(match && k>=i+9 && eq(k-6,"push hl") && eq(k-5,low) && eq(k-4,high) &&
                   eq(k-3,"ld b,h") && eq(k-2,"ld c,l") && eq(k-1,"pop hl") &&
                   k+11<end && eq(k+6,"push hl") && eq(k+7,"ld h,b") && eq(k+8,"ld l,c") &&
                   eq(k+9,store_lo) && eq(k+10,store_hi) && eq(k+11,"pop hl")) {write_end=k+6;k+=6;continue;}
            }
            strip_peep_comment_copy(clean,lines[k]);
            if(!strncmp(clean,"ld bc,",6)) {
                char *last;long value=strtol(clean+6,&last,10);
                if(!init && last!=clean+6 && !*last && value>=-32768 && value<=65535) {init=1;write_end=k+1;++k;continue;}
            }
            if(strstr(clean,"(ix")) {
                char operand[32];sprintf(operand,"(ix%+d)",off);
                if(strstr(clean,operand)){safe=0;break;}
                sprintf(operand,"(ix%+d)",off+1);if(strstr(clean,operand)){safe=0;break;}
            }
            if(jump_target_any(clean,target) && (target[0]=='(' || find_label_line_in_range(target,start,end)<0)){safe=0;break;}
            if(info && info->kind==PEEP_LINE_INSTRUCTION) {
                int rotate=0;
                for(j=0;j<4;++j) {
                    char op[32];sprintf(op,"rl %c",regs[j]);if(eq(k,op))rotate=1;
                    sprintf(op,"rr %c",regs[j]);if(eq(k,op))rotate=1;
                    sprintf(op,"srl %c",regs[j]);if(eq(k,op))rotate=1;
                    sprintf(op,"sla %c",regs[j]);if(eq(k,op))rotate=1;
                }
                if(!rotate && !eq(k,"ex de,hl") &&
                   (info->effects.unknown || ((info->effects.reads|info->effects.writes)&PEEP_REG_BC)))safe=0;
                if(info->opcode==PEEP_OPCODE_CALL)safe=0;
                if(info->effects.control_flow && !init)safe=0;
            } else if(info && info->kind==PEEP_LINE_OPAQUE)safe=0;
            ++k;
        }
        if(!safe || stores<2 || reads<2)continue;
        for(k=end-1;k>=i+3;--k)if(lengths[k-i]) {
            int count=lengths[k-i],action=kind[k-i];
            if(action==1)delete_n(k,count);
            else if(action==2){replace1_tagged(k,"ld l,c","leaf_mirrored_word");replace1(k+1,"ld h,b");}
            else {replace1_tagged(k,"ld a,l","leaf_mirrored_word");replace1(k+2,"or a");delete_n(k+3,count-3);}
        }
        /* This shape reserved exactly the promoted word and nothing else. */
        if(off==-2 && eq(i+3,"dec sp") && eq(i+4,"dec sp"))delete_n(i+3,2);
        insert_line(i+3,";@dcc.reg claim=bc scope=function kind=peep-local");
        changed=1;
    }
    return changed;
}

static int pass_wide_frame_mask_test(void)
{
    static const char regs[4]={'l','h','e','d'};
    int i,changed=0;
    for(i=0;i+6<nlines;++i) {
        int k,off[4],safe=1,start,end,owned=0;
        char expected[64],target[128];
        const PeepLineInfo *load=peep_line_info(i+4),*mask=peep_line_info(i+5);
        int selected=-1;
        if(!load || load->opcode!=PEEP_OPCODE_LD || !mask || strcmp(mask->mnemonic,"and") ||
           !mask->left.immediate_valid || !jump_target_any(lines[i+6],target))continue;
        for(k=0;k<4;++k) {
            sprintf(expected,"ld a,%c",regs[k]);
            if(eq(i+4,expected))selected=k;
        }
        if(selected<0)continue;
        for(k=0;k<4;++k) {
            const PeepLineInfo *info=peep_line_info(i+k);
            if(!info || info->opcode!=PEEP_OPCODE_LD ||
               info->right.kind!=PEEP_OPERAND_FRAME || !info->right.frame_offset_valid) {safe=0;break;}
            off[k]=info->right.frame_offset;
            sprintf(expected,"ld %c,(ix%+d)",regs[k],off[k]);
            if(!eq(i+k,expected)) {safe=0;break;}
        }
        if(!safe || !peep_registers_dead_after(i+6,PEEP_REG_HL|PEEP_REG_DE))continue;
        find_function_bounds_any(i,&start,&end);
        for(k=start;k<end;++k) {
            if(strstr(lines[k],"@dcc.frame-cacheable"))owned=1;
            if(strstr(lines[k],"@dcc.volatile"))safe=0;
        }
        if(!owned || !safe)continue;
        sprintf(expected,"ld a,(ix%+d)",off[selected]);
        replace1_tagged(i,expected,"wide_frame_mask_test");
        delete_n(i+1,4);changed=1;
    }
    return changed;
}

static int pass_wide_frame_shift_in_place(void)
{
    static const char regs[4] = {'l','h','e','d'};
    int i, changed = 0;
    for (i = 0; i + 10 < nlines; ++i) {
        int start,end,k,j,off[4],left,arithmetic=0,store,end_at,safe=1,owned=0;
        char clean[MAX_LINE],expected[64],replacement[64];
        left = eq(i+4,"add hl,hl") && eq(i+5,"rl e") && eq(i+6,"rl d");
        if (!left) {
            arithmetic=eq(i+4,"sra d");
            if ((!arithmetic && !eq(i+4,"srl d")) ||
                !eq(i+5,"rr e") || !eq(i+6,"rr h") || !eq(i+7,"rr l")) continue;
        }
        store=i+(left?7:8); end_at=store+3;
        if (end_at>=nlines) continue;
        find_function_bounds_any(i,&start,&end);
        for (k=start;k<end;++k) {
            if (strstr(lines[k],"@dcc.frame-cacheable")) owned=1;
            if (strstr(lines[k],"@dcc.volatile")) safe=0;
        }
        if (!owned || !safe) continue;
        for (k=0;k<4;++k) {
            const PeepLineInfo *info=peep_line_info(i+k);
            if (!info || info->opcode!=PEEP_OPCODE_LD ||
                info->right.kind!=PEEP_OPERAND_FRAME || !info->right.frame_offset_valid) {safe=0;break;}
            off[k]=info->right.frame_offset;
            sprintf(expected,"ld %c,(ix%+d)",regs[k],off[k]);
            if (!eq(i+k,expected)) {safe=0;break;}
            sprintf(expected,"ld (ix%+d),%c",off[k],regs[k]);
            if (!eq(store+k,expected)) {safe=0;break;}
            for (j=0;j<k;++j) if (off[j]==off[k]) safe=0;
        }
        /* The last RL/RR computes the same result byte and carry in both
         * forms, so every documented flag is preserved. */
        if (!safe || !peep_registers_dead_after(end_at,PEEP_REG_HL|PEEP_REG_DE)) continue;
        for (k=0;k<4;++k) {
            j=left?k:3-k;
            sprintf(replacement,"%s (ix%+d)",k? (left?"rl":"rr"):
                (left?"sla":arithmetic?"sra":"srl"),off[j]);
            replace1_tagged(i+k,replacement,"wide_frame_shift");
        }
        delete_n(i+4,end_at-i-3);
        changed=1;
    }
    return changed;
}

static int cache_leaf_local_word(unsigned pair, char lo, char hi)
{
    int i,changed=0;
    for(i=0;i+2<nlines;++i) {
        int start,end,k,off,best=0,best_count=0,safe=1,cacheable=0;
        if(!eq(i,"push ix") || !eq(i+1,"ld ix,0") || !eq(i+2,"add ix,sp")) continue;
        find_function_bounds_any(i,&start,&end);
        for(k=start;k<end;++k)if(strstr(lines[k],"@dcc.frame-cacheable"))cacheable=1;
        if(!cacheable)continue;
        if(end-i>1200 || range_takes_frame_address(i+3,end) ||
           peep_register_claimed_in_range(pair,start,end)) continue;
        for(k=start;k<end;++k) {
            const PeepLineInfo *info=peep_line_info(k);
            char clean[MAX_LINE];
            strip_peep_comment_copy(clean,lines[k]);
            {
                char target[128];
                if(jump_target_any(lines[k],target) &&
                   (target[0]=='(' || find_label_line_in_range(target,start,end)<0)) {safe=0;break;}
            }
            if(strstr(lines[k],"@dcc.volatile-local") ||
               (pair==PEEP_REG_DE && !strcmp(clean,"ex de,hl")) ||
               strncmp(clean,"call ",5)==0 || strncmp(clean,"rst ",4)==0 ||
               (k>i && starts_label(lines[k]) && lines[k][0]!='L') ||
               (info && info->kind==PEEP_LINE_OPAQUE) ||
               (info && info->kind==PEEP_LINE_INSTRUCTION &&
                ((info->effects.unknown &&
                  !((!strcmp(info->mnemonic,"srl") || !strcmp(info->mnemonic,"sra") ||
                     !strcmp(info->mnemonic,"sla") || !strcmp(info->mnemonic,"rl") ||
                     !strcmp(info->mnemonic,"rr")) && info->left.kind==PEEP_OPERAND_REGISTER &&
                    !(info->left.registers&pair)) && strcmp(clean,"ex de,hl") &&
                  strcmp(clean,"ccf") && strcmp(clean,"scf") && strcmp(clean,"cpl") &&
                  strcmp(clean,"rlca") && strcmp(clean,"rrca") &&
                  strcmp(clean,"rla") && strcmp(clean,"rra")) ||
                 (!info->effects.unknown &&
                  ((info->effects.reads|info->effects.writes)&pair))))) {safe=0;break;}
        }
        if(!safe) continue;
        for(off=-128;off<=-2;++off) {
            int count=0,valid=1,initialized=0,first_write=-1,last_write=-1;
            char low[24],high[24];
            sprintf(low,"(ix%+d)",off);sprintf(high,"(ix%+d)",off+1);
            for(k=i+3;k<end;++k) {
                char clean[MAX_LINE],*operand,*suffix;
                int bit,write=0,read=1;
                strip_peep_comment_copy(clean,lines[k]);
                operand=strstr(clean,low);bit=1;
                if(!operand) {operand=strstr(clean,high);bit=2;}
                if(!operand) continue;
                if(strstr(lines[k],"@dcc.volatile-access")) {valid=0;break;}
                suffix=operand+strlen(bit==1?low:high);
                if(!strncmp(clean,"ld ",3) && operand==clean+3 && *suffix==',') {
                    char *value=suffix+1,*last;
                    long number;
                    write=1;read=0;
                    if(strlen(value)==1 && strchr("adehl",*value)) { /* register */ }
                    else {number=strtol(value,&last,10);if(*last || last==value || number < -128 || number>255) valid=0;}
                } else if(!strncmp(clean,"ld ",3) && operand==clean+5 &&
                          strchr("adehl",clean[3]) && !*suffix) { /* read */ }
                else if((!strncmp(clean,"inc ",4) || !strncmp(clean,"dec ",4)) &&
                        operand==clean+4 && !*suffix) write=1;
                else if(!*suffix &&
                        ((!strncmp(clean,"or ",3) && operand==clean+3) ||
                         (!strncmp(clean,"cp ",3) && operand==clean+3) ||
                         (!strncmp(clean,"and ",4) && operand==clean+4) ||
                         (!strncmp(clean,"xor ",4) && operand==clean+4) ||
                         (!strncmp(clean,"sub ",4) && operand==clean+4) ||
                         (!strncmp(clean,"add a,",6) && operand==clean+6) ||
                         (!strncmp(clean,"adc a,",6) && operand==clean+6) ||
                         (!strncmp(clean,"sbc a,",6) && operand==clean+6))) { /* ALU read */ }
                else valid=0;
                if(read && !(initialized&bit)) valid=0;
                if(write && !read && !(initialized&bit)) {
                    if(first_write<0) first_write=k;
                    last_write=k;initialized|=bit;
                }
                if(!valid) break;
                ++count;
            }
            /* Prefix branches may converge before initialization (such as
             * Boolean materialization), but none may bypass either write. */
            for(k=i+3;valid && k<last_write;++k) {
                char target[128];
                if(jump_target_any(lines[k],target)) {
                    int at=find_label_line_in_range(target,start,end);
                    if(target[0]=='(' || at<0 || at>first_write) valid=0;
                }
            }
            if(valid && initialized==3 && count>best_count) {best=off;best_count=count;}
        }
        if(best_count<10) continue;
        for(k=i+3;k<end;++k) {
            char clean[MAX_LINE],low[24],high[24],line[MAX_LINE],*operand;
            size_t prefix;
            strip_peep_comment_copy(clean,lines[k]);
            sprintf(low,"(ix%+d)",best);sprintf(high,"(ix%+d)",best+1);
            operand=strstr(clean,low);
            if(!operand) operand=strstr(clean,high);
            if(!operand) continue;
            prefix=(size_t)(operand-clean);
            snprintf(line,sizeof(line),"%.*s%c%s",(int)prefix,clean,
                !strncmp(operand,low,strlen(low))?lo:hi,strchr(operand,')')+1);
            replace1_tagged(k,line,"leaf_local_word_cache");
        }
        {
            char claim[96];
            sprintf(claim,";@dcc.reg claim=%c%c scope=function kind=peep-local",hi,lo);
            insert_line(i+3,claim);
        }
        changed=1;i=end+1;
    }
    return changed;
}

static int pass_cache_leaf_local_word(void)
{
    int changed=cache_leaf_local_word(PEEP_REG_BC,'c','b');
    changed|=cache_leaf_local_word(PEEP_REG_DE,'e','d');
    return changed;
}

static int cache_leaf_word_argument(unsigned pair,char lo,char hi)
{
    int i,changed=0;
    for(i=0;i+2<nlines;++i) {
        int start,end,k,offset,best=0,best_count=0;
        int safe=1;
        if(!eq(i,"push ix") || !eq(i+1,"ld ix,0") || !eq(i+2,"add ix,sp")) continue;
        find_function_bounds_any(i,&start,&end);
        if(pair==PEEP_REG_DE) {
            int cacheable=0;
            for(k=start;k<end;++k)if(strstr(lines[k],"@dcc.frame-cacheable"))cacheable=1;
            if(!cacheable)continue;
        }
        {
            int marker=i;
            while(marker>=0 && strncmp(lines[marker],";@dcc.lto begin ",16)!=0 &&
                  strncmp(lines[marker],";@dcc.lto end ",14)!=0) --marker;
            if(marker<0 || strncmp(lines[marker],";@dcc.lto begin ",16)!=0) continue;
        }
        {
            int local=0;
            for(k=i+3;k<end;++k) if(strstr(lines[k],"(ix-")!=NULL) {local=1;break;}
            if(pair==PEEP_REG_DE && peep_register_claimed_in_range(PEEP_REG_BC,start,end)) local=1;
            for(k=start;k<end;++k)
                if(strstr(lines[k],"@dcc.volatile-parameter")!=NULL) local=0;
            if(!local || peep_register_claimed_in_range(pair,start,end)) continue;
        }
        if(end-i>1200 || range_takes_frame_address(i+3,end)) continue;
        for(k=i+3;k<end;++k) {
            const struct PeepLineInfo *info=peep_line_info(k);
            char clean[MAX_LINE];
            strip_peep_comment_copy(clean,lines[k]);
            {
                char target[128];
                if(jump_target_any(lines[k],target) &&
                   (target[0]=='(' || find_label_line_in_range(target,start,end)<0)) {safe=0;break;}
            }
            if((pair==PEEP_REG_DE && !strcmp(clean,"ex de,hl")) || strncmp(clean,"call ",5)==0 || strncmp(clean,"rst ",4)==0 ||
               strstr(clean,"@dcc.volatile-parameter")!=NULL ||
               (starts_label(lines[k]) && lines[k][0]!='L') ||
               (info!=NULL && ((info->effects.unknown && strcmp(clean,"ccf") &&
                 strcmp(clean,"ex de,hl") && strcmp(clean,"rl l") &&
                 strcmp(clean,"rlca") && strcmp(clean,"rla") && strcmp(clean,"rra") &&
                 strcmp(clean,"rrca") && strcmp(clean,"cpl") && strcmp(clean,"scf")) ||
                (!info->effects.unknown && ((info->effects.reads|info->effects.writes)&pair)!=0)))) {
                safe=0;break;
            }
        }
        if(!safe) continue;
        for(offset=4;offset<=30;offset+=2) {
            int count=0,valid=1;
            char low[32],high[32],clean[MAX_LINE];
            sprintf(low,"(ix+%d)",offset);sprintf(high,"(ix+%d)",offset+1);
            for(k=i+3;k<end;++k) {
                char *operand;
                strip_peep_comment_copy(clean,lines[k]);
                operand=strstr(clean,low);if(operand==NULL) operand=strstr(clean,high);
                if(operand==NULL) continue;
                if (!((strncmp(clean,"ld ",3)==0 && operand==clean+5 &&
                       strchr("aldeh",clean[3])!=NULL) ||
                      (strncmp(clean,"or ",3)==0 && operand==clean+3)) ||
                    operand[strlen(operand)-1]!=')') {valid=0;break;}
                ++count;
            }
            if(valid && count>best_count) {best=offset;best_count=count;}
        }
        if(best_count<6) continue;
        for(k=i+3;k<end;++k) {
            char clean[MAX_LINE],low[32],high[32],line[40];
            strip_peep_comment_copy(clean,lines[k]);
            sprintf(low,"(ix+%d)",best);sprintf(high,"(ix+%d)",best+1);
            if(strstr(clean,low)!=NULL || strstr(clean,high)!=NULL) {
                if(strncmp(clean,"or ",3)==0)
                    sprintf(line,"or %c",strstr(clean,low)!=NULL?lo:hi);
                else sprintf(line,"ld %c,%c",clean[3],strstr(clean,low)!=NULL?lo:hi);
                replace1_tagged(k,line,"leaf_word_argument_cache");
            }
        }
        {
            char line[40];
            sprintf(line,"ld %c,(ix+%d)",lo,best);insert_line(i+3,line);
            sprintf(line,"ld %c,(ix+%d)",hi,best+1);insert_line(i+4,line);
        }
        changed=1;i=end+1;
    }
    return changed;
}

static int pass_cache_leaf_word_argument(void)
{
    int changed=cache_leaf_word_argument(PEEP_REG_BC,'c','b');
    changed|=cache_leaf_word_argument(PEEP_REG_DE,'e','d');
    return changed;
}

/* Parse dcc's four-line little-endian long load from consecutive ix offsets:
 * ld l,(ix+N) / ld h,(ix+N+1) / ld e,(ix+N+2) / ld d,(ix+N+3). */
static int peep_parse_ld_long_ix_at(int line, int *offset)
{
    char eoff[32], doff[32];
    int lo, e, d;

    if (line < 0 || line + 3 >= nlines ||
        !peep_parse_ld_ix_pair(lines[line], lines[line + 1], &lo) ||
        !peep_parse_ld_e_ix(lines[line + 2], eoff) ||
        !peep_parse_ld_d_ix(lines[line + 3], doff) ||
        !parse_ix_off_numeric(eoff, &e) ||
        !parse_ix_off_numeric(doff, &d) || e != lo + 2 || d != lo + 3)
        return 0;
    *offset = lo;
    return 1;
}

static int ix_long_slot_written_in_range(int offset, int start, int end)
{
    char patterns[4][24];
    char clean[MAX_LINE];
    int i, byte;

    for (byte = 0; byte < 4; ++byte)
        sprintf(patterns[byte], "(ix%+d),", offset + byte);
    for (i = start; i < end; ++i) {
        strip_peep_comment_copy(clean, lines[i]);
        for (byte = 0; byte < 4; ++byte)
            if (strstr(clean, patterns[byte]) != NULL)
                return 1;
    }
    return 0;
}

/* Repeated long-parameter loads in small framed leaf helpers are expensive:
 * four indexed loads cost 76T and 12 bytes each time. Save the first DE:HL
 * value beneath the working stack, then restore and re-save it at every later
 * occurrence (42T, 4 bytes). The canonical IX epilogue discards the saved copy
 * on every exit path. */
static int pass_cache_ix_long_param_reload(void)
{
    int i;
    int changed = 0;

    for (i = 3; i + 3 < nlines; ++i) {
        int offset, func_start, func_end;
        int prologue_line;
        int occurrences[64];
        int occurrence_count = 0;
        int k, other_offset;
        int safe = 1;
        int saw_epilogue = 0;

        prologue_line = -1;
        if (eq(i - 3, "push ix") && eq(i - 2, "ld ix,0") &&
            eq(i - 1, "add ix,sp"))
            prologue_line = i - 3;
        else if (i >= 4 && eq(i - 4, "push ix") &&
                 eq(i - 3, "ld ix,0") && eq(i - 2, "add ix,sp") &&
                 eq(i - 1, "call __stchk"))
            prologue_line = i - 4;
        if (prologue_line < 0 || !peep_parse_ld_long_ix_at(i, &offset))
            continue;

        find_function_bounds_any(i, &func_start, &func_end);
        if (func_start > prologue_line - 1 || offset < 4)
            continue;

        for (k = i; k + 3 < func_end; ++k) {
            if (!peep_parse_ld_long_ix_at(k, &other_offset))
                continue;
            if (other_offset != offset) {
                safe = 0;
                break;
            }
            if (occurrence_count >= 64) {
                safe = 0;
                break;
            }
            occurrences[occurrence_count++] = k;
            k += 3;
        }
        if (!safe || occurrence_count < 3 ||
            ix_long_slot_written_in_range(offset, i + 4, func_end))
            continue;

        for (k = i + 4; k < func_end && safe; ++k) {
            char clean[MAX_LINE];
            char target[128];

            if (eq(k, "ld sp,ix") && k + 2 < func_end &&
                eq(k + 1, "pop ix") && eq(k + 2, "ret")) {
                saw_epilogue = 1;
                k += 2;
                continue;
            }
            strip_peep_comment_copy(clean, lines[k]);
            if (!strncmp(clean, "call ", 5) || !strncmp(clean, "rst ", 4) ||
                !strcmp(clean, "exx") || !strncmp(clean, "push ", 5) ||
                !strncmp(clean, "pop ", 4) || !strncmp(clean, "ret", 3) ||
                strstr(clean, "sp") != NULL) {
                safe = 0;
                break;
            }
            if (jump_target_any(clean, target) &&
                find_label_line_in_range(target, func_start, func_end) < 0) {
                safe = 0;
                break;
            }
        }
        if (!safe || !saw_epilogue)
            continue;

        for (k = occurrence_count - 1; k >= 1; --k) {
            int line = occurrences[k];
            replace1_tagged(line, "pop hl", "ix_long_param_cache_load");
            replace1(line + 1, "pop de");
            replace1(line + 2, "push de");
            replace1(line + 3, "push hl");
        }
        insert_line_tagged(i + 4, "push de", "ix_long_param_cache_store");
        insert_line(i + 5, "push hl");
        changed = 1;
        i = func_end + 1;
    }
    return changed;
}

/* A jump into a recognized dense-switch table (`jp (hl)` fed by the
 * canonical table-dispatch idiom) always lands at compiler-generated case
 * code, which never assumes an incoming flag state - C has no way to
 * observe ambient flags. Treat that as a proof of "dead" so bounds-check
 * removal (which deletes the `cp` that used to satisfy this scanner) does
 * not accidentally block unrelated IY/flags-liveness optimizations. */
static int all_compare_flags_dead_from_bounded(int start, int func_start,
                                               int func_end)
{
    int i;
    char clean[MAX_LINE];

    for (i = start; i < start + 20 && i < nlines; ++i) {
        strip_peep_comment_copy(clean, lines[i]);
        if (eq(i, "jp (hl)") &&
            peep_local_jump_table_dispatch(i, func_start, func_end))
            return 1;
        if (starts_label(clean) || !strncmp(clean, "jp ", 3) ||
            !strncmp(clean, "jr ", 3) || !strncmp(clean, "ret", 3) ||
            !strncmp(clean, "djnz", 4))
            return 0;
        if (!strncmp(clean, "or ", 3) || !strncmp(clean, "and ", 4) ||
            !strncmp(clean, "xor ", 4) || !strncmp(clean, "cp ", 3) ||
            !strncmp(clean, "add a,", 6) || !strncmp(clean, "sub ", 4) ||
            !strncmp(clean, "sbc ", 4) || !strncmp(clean, "adc ", 4) ||
            !strncmp(clean, "call ", 5))
            return 1;
    }
    return 0;
}

static int all_compare_flags_dead_from(int start)
{
    return all_compare_flags_dead_from_bounded(start, 0, nlines);
}

static int is_uncond_jr(const char *s);

static int flags_dead_after_resolved_jump(int line, int func_start, int func_end)
{
    char target[128];
    int target_line;

    if (all_compare_flags_dead_from_bounded(line, func_start, func_end))
        return 1;
    if (line < 0 || line >= func_end ||
        (!is_uncond_jp(lines[line]) && !is_uncond_jr(lines[line])) ||
        !jump_target_any(lines[line], target))
        return 0;
    target_line = find_label_line_in_range(target, func_start, func_end);
    return target_line >= 0 &&
           all_compare_flags_dead_from_bounded(target_line + 1, func_start,
                                               func_end);
}

/* Preserve an IX-loaded pointer across `left < right` loop-bound tests.
 * DCC normally computes left-right in HL, then reloads left for an immediate
 * dereference. Computing right-left instead leaves left in DE; carry or zero
 * means left>=right, and EX DE,HL restores left on the continuing path. */
static int pass_preserve_ix_pointer_compare(void)
{
    int i;
    int changed = 0;

    for (i = 0; i + 12 < nlines; ++i) {
        int left, right;
        int eoff, doff;
        char ebuf[32], dbuf[32];
        char left_text[32], right_text[32];
        char target[128];
        char line[160];

        if (!peep_parse_ld_ix_pair(lines[i], lines[i + 1], &left) ||
            !peep_parse_ld_e_ix(lines[i + 2], ebuf) ||
            !peep_parse_ld_d_ix(lines[i + 3], dbuf) ||
            !parse_ix_off_numeric(ebuf, &eoff) ||
            !parse_ix_off_numeric(dbuf, &doff) || doff != eoff + 1)
            continue;
        right = eoff;
        if (!eq(i + 4, "or a") || !eq(i + 5, "sbc hl,de") ||
            !parse_jp_nc_label(lines[i + 6], target) ||
            !peep_parse_ld_ix_pair(lines[i + 7], lines[i + 8], &eoff) ||
            eoff != left || !eq(i + 9, "ld e,(hl)") ||
            !eq(i + 10, "inc hl") || !eq(i + 11, "ld d,(hl)") ||
            !eq(i + 12, "ex de,hl") ||
            !all_compare_flags_dead_from(i + 13))
            continue;

        peep_format_ix_off(left_text, left);
        peep_format_ix_off(right_text, right);
        sprintf(line, "ld l,(ix%s)", right_text);
        replace1_tagged(i, line, "preserve_ix_pointer_compare");
        sprintf(line, "ld h,(ix%+d)", right + 1);
        replace1(i + 1, line);
        sprintf(line, "ld e,(ix%s)", left_text);
        replace1(i + 2, line);
        sprintf(line, "ld d,(ix%+d)", left + 1);
        replace1(i + 3, line);
        sprintf(line, "jp c, %s", target);
        replace1(i + 6, line);
        sprintf(line, "jp z, %s", target);
        replace1(i + 7, line);
        replace1(i + 8, "ex de,hl");
        changed = 1;
    }
    return changed;
}

static int parse_nz_jump_any(const char *line, char *target)
{
    char clean[MAX_LINE];

    strip_peep_comment_copy(clean, line);
    if (strncmp(clean, "jp nz,", 6) != 0 &&
        strncmp(clean, "jr nz,", 6) != 0)
        return 0;
    return jump_target_any(clean, target);
}

static int count_jumps_any_to_label(const char *label)
{
    int i, count = 0;
    char target[128];

    for (i = 0; i < nlines; ++i)
        if (jump_target_any(lines[i], target) && !strcmp(target, label))
            ++count;
    return count;
}

/* Collapse a serial chain of equality tests against small constants:
 *
 *   ld (ix+N),l              ld (ix+N),l
 *   ld (ix+N+1),h            ld (ix+N+1),h
 *   ld de,K1                 ld a,h
 *   or a                     or a
 *   sbc hl,de                jp nz,Lfallback
 *   jp nz,Lnext              ld a,l
 *                         -> cp K1
 * Lnext:                     jp nz,Lnext
 *   ld l,(ix+N)           Lnext:
 *   ld h,(ix+N+1)            cp K2
 *   ld de,K2                 jp nz,...
 *   or a
 *   sbc hl,de
 *   jp nz,...
 *
 * The high-byte jump goes to the final failure target, exactly where the
 * original chain arrives after every small constant fails. Intermediate
 * labels must have one incoming jump, so retaining A across them cannot be
 * bypassed by another path. CP preserves the equality result used by each
 * original NZ branch; no carry-dependent use is admitted. */
static int pass_ix_word_small_eq_chain(void)
{
    int i;

    for (i = 0; i + 5 < nlines; ++i) {
        int slot, first_value, compare_count = 1;
        int label_lines[32], values[32];
        int previous_line = i;
        int func_start, func_end;
        char target[128], fallback[128];
        char first_jump[MAX_LINE], line[MAX_LINE];

        if (!peep_parse_st_ix_pair(lines[i], lines[i + 1], &slot) ||
            !peep_parse_ld_de_0_to_255(lines[i + 2], &first_value) ||
            first_value == 0 || !eq(i + 3, "or a") ||
            !eq(i + 4, "sbc hl,de") ||
            !parse_nz_jump_any(lines[i + 5], target))
            continue;

        find_function_bounds_any(i, &func_start, &func_end);
        strcpy(first_jump, lines[i + 5]);
        while (compare_count < 32) {
            int label_line, next_slot, value;
            char next_target[128];

            label_line = find_label_line_in_range(target, func_start, func_end);
            if (label_line <= previous_line || label_line + 6 >= func_end ||
                count_jumps_any_to_label(target) != 1 ||
                !peep_parse_ld_ix_pair(lines[label_line + 1],
                                       lines[label_line + 2], &next_slot) ||
                next_slot != slot ||
                !peep_parse_ld_de_0_to_255(lines[label_line + 3], &value) ||
                value == 0 || !eq(label_line + 4, "or a") ||
                !eq(label_line + 5, "sbc hl,de") ||
                !parse_nz_jump_any(lines[label_line + 6], next_target))
                break;

            label_lines[compare_count] = label_line;
            values[compare_count] = value;
            ++compare_count;
            previous_line = label_line;
            strcpy(target, next_target);
        }
        if (compare_count < 3)
            continue;
        strcpy(fallback, target);

        while (--compare_count > 0) {
            int label_line = label_lines[compare_count];
            sprintf(line, "cp %d", values[compare_count]);
            replace1_tagged(label_line + 1, line, "ix_word_small_eq_chain");
            replace1(label_line + 2, lines[label_line + 6]);
            delete_n(label_line + 3, 4);
        }

        replace1_tagged(i + 2, "ld a,h", "ix_word_small_eq_chain");
        sprintf(line, "jp nz, %s", fallback);
        replace1(i + 4, line);
        replace1(i + 5, "ld a,l");
        sprintf(line, "cp %d", first_value);
        insert_line(i + 6, line);
        insert_line(i + 7, first_jump);
        return 1;
    }
    return 0;
}

static int line_mentions_iy(const char *line)
{
    char clean[MAX_LINE];
    const char *p;

    strip_peep_comment_lower_copy(clean, line);
    if (!strncmp(clean, "db 0fdh,", 8))
        return 1;
    p = clean;
    while (*p) {
        if (isalnum((unsigned char)*p) || *p == '_') {
            const char *start = p;
            int length = 0;
            while (isalnum((unsigned char)*p) || *p == '_') {
                ++p;
                ++length;
            }
            if ((length == 2 && !strncmp(start, "iy", 2)) ||
                (length == 3 && (!strncmp(start, "iyh", 3) ||
                                 !strncmp(start, "iyl", 3))))
                return 1;
        } else {
            ++p;
        }
    }
    return 0;
}

static int peep_parse_ld_de_ix_pair(int line, int *offset)
{
    char ebuf[32], dbuf[32];
    int e, d;

    if (line < 0 || line + 1 >= nlines ||
        !peep_parse_ld_e_ix(lines[line], ebuf) ||
        !peep_parse_ld_d_ix(lines[line + 1], dbuf) ||
        !parse_ix_off_numeric(ebuf, &e) || !parse_ix_off_numeric(dbuf, &d) ||
        d != e + 1)
        return 0;
    *offset = e;
    return 1;
}

static int parse_small_add_a(const char *line, int *amount)
{
    char clean[MAX_LINE];
    char *end;
    long value;

    strip_peep_comment_copy(clean, line);
    if (strncmp(clean, "add a,", 6) != 0)
        return 0;
    value = strtol(clean + 6, &end, 10);
    if (*end || value < 1 || value > 4)
        return 0;
    *amount = (int)value;
    return 1;
}

static int find_ix_frame_save_point(int func_start, int func_end,
                                    int required_bytes, int *save_at)
{
    int add_ix_sp;
    int frame_bytes;
    int k;
    char value_text[64];
    char *end;
    long value;

    add_ix_sp = -1;
    for (k = func_start + 1; k < func_end; ++k) {
        if (eq(k, "add ix,sp")) {
            if (add_ix_sp >= 0)
                return 0;
            add_ix_sp = k;
        }
    }
    if (add_ix_sp < 0)
        return 0;

    k = add_ix_sp + 1;
    frame_bytes = 0;
    if (k + 2 < func_end &&
        parse_ld_hl_imm(lines[k], value_text, sizeof(value_text)) &&
        eq(k + 1, "add hl,sp") && eq(k + 2, "ld sp,hl")) {
        value = strtol(value_text, &end, 0);
        if (*end || value >= 0 || value < -32767)
            return 0;
        frame_bytes = (int)-value;
        k += 3;
    } else {
        while (k < func_end && eq(k, "dec sp")) {
            ++frame_bytes;
            ++k;
        }
    }
    if (required_bytes <= 0 || frame_bytes < required_bytes)
        return 0;

    *save_at = k;
    return 1;
}

static void insert_save_iy_to_ix_slot(int at, int offset, const char *tag)
{
    char low[48], high[48];

    sprintf(low, "ld (ix%+d),c", offset);
    sprintf(high, "ld (ix%+d),b", offset + 1);
    insert_line_tagged(at++, "push iy", tag);
    insert_line_tagged(at++, "pop bc", tag);
    insert_line_tagged(at++, low, tag);
    insert_line_tagged(at, high, tag);
}

static void insert_restore_iy_from_ix_slot(int at, int offset,
                                           const char *tag)
{
    char low[48], high[48];

    sprintf(low, "ld c,(ix%+d)", offset);
    sprintf(high, "ld b,(ix%+d)", offset + 1);
    insert_line_tagged(at++, low, tag);
    insert_line_tagged(at++, high, tag);
    insert_line_tagged(at++, "push bc", tag);
    insert_line_tagged(at, "pop iy", tag);
}

/* Promote one frame-resident pointer in a closed static helper to documented
 * IY. The candidate must have one HL initialization, only canonical HL/DE
 * reloads, and one small carry-skip increment whose flags are dead at the
 * loop target. Incoming IY is saved in the vacated frame slot before any
 * body path and restored at every canonical epilogue. Calls may only target
 * same-file functions or DCCRTL's reviewed IY-preserving helpers. */
static int pass_promote_ix_pointer_to_iy(void)
{
    int i, k;

    if (dcc_iy_claimed_in_file())
        return 0;
    for (i = 0; i < nlines; ++i)
        if (line_mentions_iy(lines[i]))
            return 0;

    for (i = 0; i < nlines; ++i) {
        int func_start, func_end;
        int offset = 0, init_line = -1, increment_line = -1, increment_amount = 0;
        int best_candidate_loads = -1;
        int loads[128], load_kinds[128], load_count = 0;
        int safe = 1;
        int save_at;
        int epilogues;
        char low_pat[24], high_pat[24];

        if (strncmp(lines[i], "; static function ", 18) != 0)
            continue;
        find_function_bounds_any(i + 1, &func_start, &func_end);
        if (func_start != i)
            continue;

        /* Find a single canonical small increment candidate first. */
        for (k = i + 1; k + 5 < func_end; ++k) {
            char offbuf[32], storebuf[32], highbuf[160], target[128];
            int parsed_offset, stored_offset;
            int candidate_loads = 0;
            int candidate_amount;
            int q, qoff;

            if (!peep_parse_ld_a_ix(lines[k], offbuf) ||
                !parse_ix_off_numeric(offbuf, &parsed_offset) ||
                !parse_small_add_a(lines[k + 1], &candidate_amount) ||
                !peep_parse_ld_ix_a(lines[k + 2], storebuf) ||
                !parse_ix_off_numeric(storebuf, &stored_offset) ||
                stored_offset != parsed_offset ||
                !peep_parse_inc_ix_byte(lines[k + 4], &stored_offset) ||
                stored_offset != parsed_offset + 1 ||
                !label_name_at(k + 5, target))
                continue;
            sprintf(highbuf, "jr nc,%s", target);
            if (!eq(k + 3, highbuf)) {
                sprintf(highbuf, "jp nc, %s", target);
                if (!eq(k + 3, highbuf))
                    continue;
            }
            if (!flags_dead_after_resolved_jump(k + 6, func_start, func_end))
                continue;
            for (q = i + 1; q + 1 < func_end; ++q) {
                if ((peep_parse_ld_ix_pair(lines[q], lines[q + 1], &qoff) ||
                     peep_parse_ld_de_ix_pair(q, &qoff)) &&
                    qoff == parsed_offset) {
                    ++candidate_loads;
                    ++q;
                }
            }
            if (candidate_loads > best_candidate_loads) {
                best_candidate_loads = candidate_loads;
                increment_line = k;
                offset = parsed_offset;
                increment_amount = candidate_amount;
            }
        }
        if (!safe || increment_line < 0)
            continue;

        peep_format_ix_off(low_pat, offset);
        peep_format_ix_off(high_pat, offset + 1);
        for (k = i + 1; k < func_end && safe; ++k) {
            int parsed_offset;
            char clean[MAX_LINE], target[128];

            if (k == increment_line) {
                k += 5;
                continue;
            }
            if (k + 1 < func_end &&
                peep_parse_st_ix_pair(lines[k], lines[k + 1], &parsed_offset) &&
                parsed_offset == offset) {
                if (init_line >= 0) {
                    safe = 0;
                    break;
                }
                init_line = k;
                ++k;
                continue;
            }
            if (k + 1 < func_end &&
                peep_parse_ld_ix_pair(lines[k], lines[k + 1], &parsed_offset) &&
                parsed_offset == offset) {
                if (load_count >= 128) { safe = 0; break; }
                loads[load_count] = k;
                load_kinds[load_count++] = 0;
                ++k;
                continue;
            }
            if (peep_parse_ld_de_ix_pair(k, &parsed_offset) &&
                parsed_offset == offset) {
                if (load_count >= 128) { safe = 0; break; }
                loads[load_count] = k;
                load_kinds[load_count++] = 1;
                ++k;
                continue;
            }
            strip_peep_comment_copy(clean, lines[k]);
            if (strstr(clean, low_pat) || strstr(clean, high_pat)) {
                safe = 0;
                break;
            }
            if (!strncmp(clean, "call ", 5)) {
                const char *callee = clean + 5;
                int is_runtime_call;

                while (*callee == ' ' || *callee == '\t') ++callee;
                is_runtime_call = callee[0] == '_' && callee[1] == '_' &&
                                  callee[2] != '_';
                if (!is_runtime_call && !is_local_func_label(callee)) {
                    safe = 0;
                    break;
                }
            }
            if (jump_target_any(clean, target)) {
                if (target[0] == '(' ||
                    find_label_line_in_range(
                        target, func_start, func_end) < 0) {
                    safe = 0;
                    break;
                }
            }
        }
        if (!safe || init_line < 0 || load_count < 3 ||
            init_line >= increment_line || offset >= 0 ||
            !find_ix_frame_save_point(func_start, func_end, -offset,
                                      &save_at))
            continue;

        epilogues = 0;
        for (k = func_start + 1; k < func_end; ++k) {
            const PeepLineInfo *info;

            info = peep_line_info(k);
            if (info == NULL || info->opcode != PEEP_OPCODE_RET)
                continue;
            if (!eq(k, "ret") || k < func_start + 3 ||
                !eq(k - 1, "pop ix") || !eq(k - 2, "ld sp,ix")) {
                safe = 0;
                break;
            }
            ++epilogues;
        }
        if (!safe || epilogues == 0)
            continue;

        replace1_tagged(init_line, "push hl", "ix_pointer_to_iy");
        replace1(init_line + 1, "pop iy");
        for (k = 0; k < load_count; ++k) {
            replace1_tagged(loads[k], "push iy", "ix_pointer_to_iy");
            replace1(loads[k] + 1, load_kinds[k] ? "pop de" : "pop hl");
        }
        for (k = 0; k < increment_amount; ++k)
            replace1_tagged(increment_line + k, "inc iy", "ix_pointer_to_iy");
        delete_n(increment_line + increment_amount, 5 - increment_amount);

        find_function_bounds_any(func_start + 1, &func_start, &func_end);
        for (k = func_end - 1; k > func_start; --k) {
            if (eq(k, "ld sp,ix") && k + 2 < func_end &&
                eq(k + 1, "pop ix") && eq(k + 2, "ret")) {
                insert_restore_iy_from_ix_slot(
                    k, offset, "ix_pointer_to_iy_abi");
            }
        }
        insert_save_iy_to_ix_slot(save_at, offset,
                                  "ix_pointer_to_iy_abi");
        return 1;
    }
    return 0;
}

static int parse_mutable_iy_increment(int line, int offset, int func_start,
                                      int func_end, int *amount)
{
    char clean[MAX_LINE], offbuf[32], storebuf[32], highbuf[160], target[128];
    char tail_target[128];
    char *end;
    long value;
    int parsed_offset, stored_offset;

    if (line < func_start || line + 5 >= func_end ||
        !peep_parse_ld_a_ix(lines[line], offbuf) ||
        !parse_ix_off_numeric(offbuf, &parsed_offset) ||
        parsed_offset != offset)
        return 0;
    strip_peep_comment_copy(clean, lines[line + 1]);
    if (strncmp(clean, "add a,", 6) != 0)
        return 0;
    value = strtol(clean + 6, &end, 10);
    if (*end || value < 1 || value > 8)
        return 0;
    *amount = (int)value;
    if (!peep_parse_ld_ix_a(lines[line + 2], storebuf) ||
        !parse_ix_off_numeric(storebuf, &stored_offset) ||
        stored_offset != offset ||
        !peep_parse_inc_ix_byte(lines[line + 4], &stored_offset) ||
        stored_offset != offset + 1 ||
        !jump_target_any(lines[line + 3], target) ||
        !peep_values_dead_after(line + 4, PEEP_REG_A, 0))
        return 0;
    sprintf(highbuf, "jr nc,%s", target);
    if (!eq(line + 3, highbuf)) {
        sprintf(highbuf, "jp nc, %s", target);
        if (!eq(line + 3, highbuf))
            return 0;
    }
    if (line_is_label_name(line + 5, target))
        return flags_dead_after_resolved_jump(line + 6, func_start, func_end);
    return (is_uncond_jp(lines[line + 5]) || is_uncond_jr(lines[line + 5])) &&
           jump_target_any(lines[line + 5], tail_target) &&
           strcmp(target, tail_target) == 0 &&
           flags_dead_after_resolved_jump(line + 5, func_start, func_end);
}

static int mutable_iy_postincrement_pair(int line, int offset)
{
    char first[MAX_LINE], second[MAX_LINE];
    int loaded_offset, stored_offset;

    if (line < 0 || line + 7 >= nlines ||
        !peep_parse_ld_ix_pair(lines[line], lines[line + 1], &loaded_offset) ||
        loaded_offset != offset ||
        !eq(line + 3, "inc hl") || !eq(line + 5, "inc hl") ||
        !peep_parse_st_ix_pair(lines[line + 6], lines[line + 7],
                               &stored_offset) ||
        stored_offset != offset)
        return 0;
    strip_peep_comment_copy(first, lines[line + 2]);
    strip_peep_comment_copy(second, lines[line + 4]);
    return strncmp(first, "ld ", 3) == 0 && strstr(first, "(hl)") != NULL &&
           strncmp(second, "ld ", 3) == 0 && strstr(second, "(hl)") != NULL;
}

/* A low-reference pointer is still profitable when its load/store round trip
 * executes at least five times: each IY replacement saves 26T, enough to pay
 * for preserving incoming IY in the vacated frame slot. Require the canonical
 * constant IX-byte counter immediately outside the loop header. */
static int mutable_iy_counted_loop_trip_count(int line, int func_start,
                                               int func_end)
{
    int k;

    for (k = line + 8; k + 1 < func_end; ++k) {
        char condition[16], target[128];
        int counter_offset, target_line, q;

        if (!peep_parse_dec_ix_byte(lines[k], &counter_offset) ||
            !peep_parse_any_cond_jump(lines[k + 1], condition, target) ||
            strcmp(condition, "nz") != 0)
            continue;
        target_line = find_label_line_in_range(target, func_start, func_end);
        if (target_line < func_start || target_line > line)
            continue;
        for (q = target_line - 1; q >= func_start && q >= target_line - 8; --q) {
            int init_offset, init_value;
            if (peep_parse_ld_ix_byte_imm(lines[q], &init_offset, &init_value) &&
                init_offset == counter_offset)
                return init_value;
            if (starts_label(lines[q]))
                break;
        }
    }
    return 0;
}

static int early_block_requires_initialized_pointer(int line, int func_start,
                                                    int func_end,
                                                    int first_ref)
{
    char label[128], target[128];
    int label_line, k, incoming = 0;

    for (label_line = line; label_line > func_start; --label_line)
        if (label_name_at(label_line, label))
            break;
    if (label_line <= func_start || label_line == 0 ||
        (!is_uncond_jp(lines[label_line - 1]) &&
         !is_uncond_jr(lines[label_line - 1]) &&
         strncmp(lines[label_line - 1], "ret", 3) != 0))
        return 0;
    for (k = func_start + 1; k < func_end; ++k) {
        if (!jump_target_any(lines[k], target) || strcmp(target, label) != 0)
            continue;
        if (k < first_ref)
            return 0;
        ++incoming;
    }
    return incoming > 0;
}

int peep_local_jump_table_dispatch(int line, int func_start, int func_end)
{
    char table[128], expected[160], clean[MAX_LINE];
    int entry;
    int entries = 0;

    if (line < func_start + 6 || line + 2 >= func_end ||
        !eq(line, "jp (hl)") ||
        !eq(line - 4, "ld e,(hl)") ||
        !eq(line - 3, "inc hl") ||
        !eq(line - 2, "ld d,(hl)") ||
        !eq(line - 1, "ex de,hl") ||
        !label_name_at(line + 1, table))
        return 0;
    sprintf(expected, "ld de,%s", table);
    if (!eq(line - 6, expected) || !eq(line - 5, "add hl,de"))
        return 0;

    for (entry = line + 2; entry < func_end; ++entry) {
        char target[128];
        char *p, *end;
        size_t length;

        strip_peep_comment_copy(clean, lines[entry]);
        if (strncmp(clean, "dw ", 3))
            break;
        p = clean + 3;
        while (*p == ' ' || *p == '\t')
            ++p;
        end = p;
        while (*end && *end != ' ' && *end != '\t' && *end != ',')
            ++end;
        length = (size_t)(end - p);
        while (*end == ' ' || *end == '\t')
            ++end;
        if (length == 0 || length >= sizeof(target) || *end != 0)
            return 0;
        memcpy(target, p, length);
        target[length] = 0;
        if (find_label_line_in_range(target, func_start, func_end) < 0)
            return 0;
        ++entries;
    }
    return entries > 0;
}

/* Cache a heavily used mutable frame pointer in documented IY. The vacated
 * frame slot saves incoming IY after the frame is allocated and restores it
 * without disturbing DE:HL return values, making the rewrite ABI-safe across
 * calls and recursion. Every slot reference must be a canonical pair
 * load/store or the standard small carry-skip increment. Low-reference
 * candidates additionally require a canonical post-increment pair in a
 * profitable constant-count loop. Canonical byte and offset-one word reads
 * use IY-indexed loads directly. Increments of four or more use a balanced
 * EXX/add sequence only when the function has no independent EXX ownership.
 * Every return must use a normal IX epilogue. */
static int pass_cache_mutable_ix_pointer_in_iy(void)
{
    int i;

    build_user_asm_mask();
    for (i = 0; i < nlines; ++i) {
        int func_start, func_end;
        int candidate_line, best_offset = 0, best_refs = 0;
        int best_increments = -1;
        unsigned char seen[128] = {0};
        int save_at;
        int k;

        if (strncmp(lines[i], "; static function ", 18) != 0)
            continue;
        find_function_bounds_any(i + 1, &func_start, &func_end);
        if (func_start != i)
            continue;
        if (mask_range_is_user_asm(func_start, func_end))
            continue;
        for (k = func_start + 1; k < func_end; ++k) {
            long unused_offset;
            if (line_mentions_iy(lines[k]) ||
                scan_ix_frame_addr(k, &unused_offset))
                break;
        }
        if (k < func_end)
            continue;

        for (candidate_line = func_start + 1;
             candidate_line + 1 < func_end; ++candidate_line) {
            int offset, refs = 0, increments = 0;
            int counted_postincrements = 0;
            int first_ref = -1, last_ref = -1;
            int epilogues = 0, prologue = -1, safe = 1;
            char low_pat[24], high_pat[24], off_text[16];

            if (!peep_parse_st_ix_pair(lines[candidate_line],
                                       lines[candidate_line + 1], &offset) ||
                offset >= 0)
                continue;
            /* Only the first store to a slot can be its first reference.
             * Later candidates would repeat the identical function scan. */
            if (offset >= -128) {
                if (seen[-offset - 1])
                    continue;
                seen[-offset - 1] = 1;
            }
            peep_format_ix_off(off_text, offset);
            sprintf(low_pat, "(ix%s)", off_text);
            peep_format_ix_off(off_text, offset + 1);
            sprintf(high_pat, "(ix%s)", off_text);
            for (k = func_start + 1; k < func_end && safe; ++k) {
                int parsed_offset, amount;
                const PeepLineInfo *info;
                char clean[MAX_LINE], target[128];

                if (eq(k, "add ix,sp") && prologue < 0)
                    prologue = k;
                info = peep_line_info(k);
                if (info != NULL && info->opcode == PEEP_OPCODE_RET) {
                    if (!eq(k, "ret") || k < 2 || !eq(k - 1, "pop ix") ||
                        !eq(k - 2, "ld sp,ix")) {
                        safe = 0;
                        break;
                    }
                    ++epilogues;
                }
                if (k + 1 < func_end &&
                    peep_parse_st_ix_pair(lines[k], lines[k + 1],
                                          &parsed_offset) &&
                    parsed_offset == offset) {
                    if (first_ref < 0) first_ref = k;
                    last_ref = k + 1;
                    ++refs;
                    ++k;
                    continue;
                }
                if (k + 1 < func_end &&
                    peep_parse_ld_ix_pair(lines[k], lines[k + 1],
                                          &parsed_offset) &&
                    parsed_offset == offset) {
                    if (first_ref < 0) first_ref = k;
                    last_ref = k + 1;
                    ++refs;
                    if (mutable_iy_postincrement_pair(k, offset) &&
                        mutable_iy_counted_loop_trip_count(k, func_start,
                                                          func_end) >= 5) {
                        ++increments;
                        ++counted_postincrements;
                    }
                    ++k;
                    continue;
                }
                if (peep_parse_ld_de_ix_pair(k, &parsed_offset) &&
                    parsed_offset == offset) {
                    if (first_ref < 0) first_ref = k;
                    last_ref = k + 1;
                    ++refs;
                    ++k;
                    continue;
                }
                if (parse_mutable_iy_increment(k, offset, func_start,
                                               func_end, &amount)) {
                    if (first_ref < 0) first_ref = k;
                    last_ref = k + 5;
                    ++refs;
                    ++increments;
                    k += 5;
                    continue;
                }
                strip_peep_comment_copy(clean, lines[k]);
                if (strstr(clean, low_pat) || strstr(clean, high_pat))
                    safe = 0;
                if (jump_target_any(clean, target) &&
                    ((target[0] == '(' &&
                      !peep_local_jump_table_dispatch(
                          k, func_start, func_end)) ||
                     (target[0] != '(' &&
                      find_label_line_in_range(
                          target, func_start, func_end) < 0)))
                    safe = 0;
            }
            if (!safe || prologue < 0 || epilogues == 0 ||
                (refs < 8 && counted_postincrements == 0) ||
                first_ref != candidate_line)
                continue;
            for (k = func_start + 1; k < first_ref; ++k) {
                char target[128];
                int target_line;
                if (!jump_target_any(lines[k], target))
                    continue;
                target_line = find_label_line_in_range(target, func_start,
                                                       func_end);
                if (target_line > first_ref && target_line <= last_ref &&
                    !early_block_requires_initialized_pointer(k, func_start,
                                                              func_end,
                                                              first_ref)) {
                    safe = 0;
                    break;
                }
            }
            if (safe && increments > 0 &&
                (increments > best_increments ||
                         (increments == best_increments && refs > best_refs))) {
                best_increments = increments;
                best_refs = refs;
                best_offset = offset;
            }
        }
        if (best_refs == 0)
            continue;
        if (!find_ix_frame_save_point(func_start, func_end, -best_offset,
                                      &save_at))
            continue;

        for (k = func_start + 1; k < func_end; ++k) {
            int parsed_offset, amount, q;
            if (k + 1 < func_end &&
                peep_parse_st_ix_pair(lines[k], lines[k + 1],
                                      &parsed_offset) &&
                parsed_offset == best_offset) {
                replace1_tagged(k, "push hl", "mutable_ix_pointer_to_iy");
                replace1(k + 1, "pop iy");
                ++k;
            } else if (k + 1 < func_end &&
                       peep_parse_ld_ix_pair(lines[k], lines[k + 1],
                                             &parsed_offset) &&
                       parsed_offset == best_offset) {
                if (k + 2 < func_end && eq(k + 2, "ld a,(hl)") &&
                    peep_registers_dead_after(
                        k + 2, PEEP_REG_H | PEEP_REG_L)) {
                    replace1_tagged(k, "ld a,(iy+0)",
                                    "mutable_ix_pointer_to_iy");
                    delete_n(k + 1, 2);
                    func_end -= 2;
                } else if (k + 6 < func_end && eq(k + 2, "inc hl") &&
                    eq(k + 3, "ld a,(hl)") && eq(k + 4, "inc hl") &&
                    eq(k + 5, "ld h,(hl)") && eq(k + 6, "ld l,a")) {
                    replace1_tagged(k, "ld l,(iy+1)",
                                    "mutable_ix_pointer_to_iy");
                    replace1(k + 1, "ld h,(iy+2)");
                    delete_n(k + 2, 5);
                    func_end -= 5;
                } else if (k + 3 < func_end && eq(k + 2, "ld l,(hl)") &&
                    eq(k + 3, "ld h,0")) {
                    replace1_tagged(k, "ld l,(iy+0)",
                                    "mutable_ix_pointer_to_iy");
                    replace1(k + 1, "ld h,0");
                    delete_n(k + 2, 2);
                    func_end -= 2;
                } else {
                    replace1_tagged(k, "push iy",
                                    "mutable_ix_pointer_to_iy");
                    replace1(k + 1, "pop hl");
                }
                ++k;
            } else if (peep_parse_ld_de_ix_pair(k, &parsed_offset) &&
                       parsed_offset == best_offset) {
                replace1_tagged(k, "push iy", "mutable_ix_pointer_to_iy");
                replace1(k + 1, "pop de");
                ++k;
            } else if (parse_mutable_iy_increment(k, best_offset, func_start,
                                                  func_end, &amount)) {
                int replacement_count;
                char increment[MAX_LINE];
                if (amount >= 4 &&
                    peep_registers_dead_after(
                        k + 4, PEEP_REG_D | PEEP_REG_E)) {
                    sprintf(increment, "ld de,%d", amount);
                    replace1_tagged(k, increment,
                                    "mutable_ix_pointer_to_iy");
                    replace1_tagged(k + 1, "add iy,de",
                                    "mutable_ix_pointer_to_iy");
                    replacement_count = 2;
                } else if (amount >= 4 &&
                    peep_registers_dead_after(
                        k + 4, PEEP_REG_B | PEEP_REG_C)) {
                    sprintf(increment, "ld bc,%d", amount);
                    replace1_tagged(k, increment,
                                    "mutable_ix_pointer_to_iy");
                    replace1_tagged(k + 1, "add iy,bc",
                                    "mutable_ix_pointer_to_iy");
                    replacement_count = 2;
                } else if (amount >= 4 && !function_uses_exx(k)) {
                    replace1_tagged(k, "exx",
                                    "mutable_ix_pointer_to_iy");
                    sprintf(increment, "ld de,%d", amount);
                    replace1_tagged(k + 1, increment,
                                    "mutable_ix_pointer_to_iy");
                    replace1_tagged(k + 2, "add iy,de",
                                    "mutable_ix_pointer_to_iy");
                    replace1_tagged(k + 3, "exx",
                                    "mutable_ix_pointer_to_iy");
                    replacement_count = 4;
                } else {
                    /* Preserve the label or jump following the five
                     * instructions even when the replacement is longer. */
                    for (q = 0; q < amount && q < 5; ++q)
                        replace1_tagged(k + q, "inc iy",
                                        "mutable_ix_pointer_to_iy");
                    for (; q < amount; ++q)
                        insert_line_tagged(k + q, "inc iy",
                                           "mutable_ix_pointer_to_iy");
                    replacement_count = amount;
                }
                if (replacement_count < 5)
                    delete_n(k + replacement_count, 5 - replacement_count);
                func_end += replacement_count - 5;
                k += replacement_count - 1;
            }
        }
        for (k = func_end - 1; k > func_start; --k) {
            if (!eq(k, "ld sp,ix") || k + 2 >= func_end ||
                !eq(k + 1, "pop ix") || !eq(k + 2, "ret"))
                continue;
            insert_restore_iy_from_ix_slot(
                k, best_offset, "mutable_ix_pointer_to_iy_abi");
            func_end += 6;
        }
        insert_save_iy_to_ix_slot(
            save_at, best_offset, "mutable_ix_pointer_to_iy_abi");
        return 1;
    }
    return 0;
}

/* Parse "ld (ix-N),R" for a single 8-bit register R, extracting N. Unlike
 * stride_parse_ld_ix_neg_r (which shares this exact shape but doesn't
 * strip a trailing peep-comment tag before comparing), this pass runs
 * after the main loop has converged, when an earlier pass may already
 * have tagged this exact line for an unrelated reason - stripping first
 * is required for a reliable match at this point in the pipeline. */
static int peep_parse_st_ix_neg_reg(const char *s, char reg, int *n)
{
    char tmp[MAX_LINE];
    char suffix[8];
    const char *p;
    int v;

    strip_peep_comment_copy(tmp, s);
    if (strncmp(tmp, "ld (ix-", 7) != 0)
        return 0;
    p = tmp + 7;
    if (*p < '0' || *p > '9')
        return 0;
    v = 0;
    while (*p >= '0' && *p <= '9')
        v = v * 10 + (*p++ - '0');
    sprintf(suffix, "),%c", reg);
    if (strcmp(p, suffix) != 0 || v <= 0)
        return 0;
    *n = v;
    return 1;
}

/* Parse "ld de,K" for a signed integer constant K (dcc emits negative
 * constants as literal "ld de,-K" text, never a normalized unsigned
 * 16-bit form - see e.g. pass_stride_loop_to_ptr's own comment on this),
 * requiring 0 < |K| <= 255 so a single 8-bit add/sub can stand in for the
 * low byte of a full 16-bit add/sub (pass_small_const_incr_carry_skip's
 * own precondition; K==0 would be a no-op not worth rewriting). */
static int peep_parse_ld_de_small_const(const char *s, int *k)
{
    char tmp[MAX_LINE];
    const char *p;
    int sign;
    long v;

    strip_peep_comment_copy(tmp, s);
    if (strncmp(tmp, "ld de,", 6) != 0)
        return 0;
    p = tmp + 6;
    sign = 1;
    if (*p == '-') { sign = -1; p++; }
    if (*p < '0' || *p > '9')
        return 0;
    v = 0;
    while (*p >= '0' && *p <= '9') {
        v = v * 10 + (*p++ - '0');
        if (v > 255)
            return 0;
    }
    if (*p != 0 || v == 0)
        return 0;
    *k = (int)(sign * v);
    return 1;
}

/*
 * pass_small_const_incr_carry_skip:
 *
 * "ld l,(ix-N) / ld h,(ix-(N-1)) / ld de,K / add hl,de / ld (ix-N),l /
 * ld (ix-(N-1)),h" (dcc's own codegen for `local += K;` or `local++;` on a
 * word-sized ix-relative local, K a compile-time constant small enough to
 * fit one byte) does a full 16-bit add every time: 19+19+10+11+19+19 = 97
 * T-states, unconditionally. Since only the low byte of a small constant
 * ever needs adding, and the low byte overflowing into the high byte (a
 * carry, for a positive K; a borrow, for a negative one) is rare, doing
 * the low byte's add/sub with an 8-bit register and only touching the
 * high byte on the rare carry/borrow is cheaper on both paths, not just
 * the common one:
 *
 *   ld a,(ix-N)      19
 *   add a,K / sub a,|K|   7
 *   ld (ix-N),a      19
 *   jp nc,SKIP / jp c,SKIP   10   (common case: no carry/borrow - done)
 *   inc (ix-(N-1)) / dec (ix-(N-1))   23   (rare case only)
 * SKIP:
 *
 * Common-case total: 19+7+19+10 = 55 T-states (a 42 T-state, 43% saving).
 * Rare-case total: 55+23 = 78 T-states (still a 19 T-state saving) - this
 * optimization has no downside case at all, unlike most that trade a rare
 * path's cost for a common one's.
 *
 * "ld (ix-N),a" and "inc"/"dec (ix-(N-1))" don't affect any flag ADD A/SUB
 * A didn't already set (LD never touches flags on Z80; INC/DEC touch Z/S/
 * H/PV/N but never carry, which only ADD/ADC/SUB/SBC/CP/NEG/RLA-family
 * instructions set), so the carry tested by "jp nc,"/"jp c," is exactly
 * the one the ADD/SUB two lines earlier left behind - nothing in between
 * can have changed it.
 *
 * Confirmed as z88dk/SDCC's own default codegen for this exact C shape
 * (tests/bint.c's `in++;`, advancing the bytecode dispatch loop's own
 * instruction pointer once per opcode - one of the hottest single lines
 * in any of this suite's interpreters), which dcc had no equivalent for.
 *
 * This pattern is generic (`local += K;`/`local++;`/`local--;` on any
 * word-sized ix-relative local, not just a VM instruction pointer), so
 * pass_stride_loop_to_ptr - a structural, loop-recognizing pass in the
 * main loop that looks for exactly this "index reload / add stride / store
 * back" shape as part of a larger loop transformation - needs to see it
 * in its original, untouched form first; folding it here, after the main
 * loop has already fully converged, avoids the same "steal a pattern
 * before a more specific pass is ready" risk pass_cache_ix_local_word_
 * reload was moved here to avoid for pass_cpir (see that pass's own call
 * site comment for the tests/tcpirlp.c regression that taught this
 * lesson). Placed after pass_cache_ix_local_word_reload and before frame
 * elimination for the same reason as that pass: an ix-relative local is
 * this pass's whole precondition, so it needs to run before frame
 * elimination might remove some functions' ix frames entirely.
 *
 * Declines only when the pattern doesn't match exactly as above (the
 * offsets between the two loads/stores must agree, and the constant must
 * fit one byte) - unlike this file's BC-caching passes, this rewrite
 * doesn't touch BC/C or need any whole-function or cross-segment
 * reasoning: it only ever uses A (already dead here - the original
 * six-line sequence never reads or writes A either, and dcc's codegen has
 * no convention of preserving a register's value across a statement
 * boundary for it to violate) and the exact same ix-relative slot the
 * original sequence already reads and writes, for a strictly shorter span
 * than the original already occupied.
 *
 * The equivalent five-line form with INC HL instead of LD DE,1/ADD HL,DE
 * is also accepted, but only when CFG liveness proves A, HL, and every flag
 * dead after the store. INC HL preserves flags and A while the replacement
 * does not, so this stricter proof is required for that input form.
 */
static int hl_observed_on_path(int start, int func_start, int func_end,
                               unsigned pending, int return_observed, int depth);

/* A private (or closed-program) function's return is dead only when every
 * reference is a direct call whose HL result is dead. Escapes decline. */
static int hl_return_is_observed(int func_start, int func_end)
{
    char name[MAX_LINE], clean[MAX_LINE], call[MAX_LINE + 8];
    int entry, i, calls = 0;
    size_t length;

    for (entry = func_start; entry < func_end; ++entry)
        if (starts_label(lines[entry]))
            break;
    if (entry == func_end)
        return 1;
    strip_peep_comment_copy(name, lines[entry]);
    length = strlen(name);
    if (length == 0 || length >= sizeof(name) || name[length - 1] != ':')
        return 1;
    name[--length] = 0;
    if (!is_local_func_label(name))
        return 1;
    sprintf(call, "call %s", name);
    for (i = 0; i < nlines; ++i) {
        const char *reference;
        if (i == entry || is_blank_or_comment(lines[i]))
            continue;
        strip_peep_comment_copy(clean, lines[i]);
        if (!strncmp(clean, "public ", 7) && !strcmp(clean + 7, name)) {
            if (!peep_context.options.closed_program)
                return 1;
            continue;
        }
        reference = clean;
        while ((reference = strstr(reference, name)) != NULL) {
            if ((reference == clean ||
                 (!isalnum((unsigned char)reference[-1]) && reference[-1] != '_')) &&
                !isalnum((unsigned char)reference[length]) && reference[length] != '_')
                break;
            ++reference;
        }
        if (reference == NULL)
            continue;
        if (strcmp(clean, call) != 0)
            return 1;
        if (!peep_registers_dead_after(i, PEEP_REG_HL)) {
            int caller_start, caller_end;
            find_function_bounds_any(i, &caller_start, &caller_end);
            if (hl_observed_on_path(i + 1, caller_start, caller_end,
                                    PEEP_REG_HL, 1, 0))
                return 1;
        }
        ++calls;
    }
    return calls == 0;
}

/* Skip a balanced save/restore whose interior replaces HL before reading it.
 * Its only use of the incoming value is to preserve it for later code. */
static int hl_preservation_end(int start, int end)
{
    int j, balance = 1;
    unsigned pending = PEEP_REG_HL;
    if (!eq(start, "push hl"))
        return -1;
    for (j = start + 1; j < end && j < start + 16; ++j) {
        const PeepLineInfo *info = peep_line_info(j);
        if (info == NULL || info->kind == PEEP_LINE_LABEL ||
            info->effects.unknown || info->effects.control_flow)
            return -1;
        if (info->opcode != PEEP_OPCODE_PUSH && info->opcode != PEEP_OPCODE_POP &&
            (((info->effects.reads | info->effects.writes) & PEEP_REG_SP) != 0 ||
             ((info->effects.memory_read | info->effects.memory_written) &
              (PEEP_MEM_STACK | PEEP_MEM_INDIRECT | PEEP_MEM_OPAQUE)) != 0))
            return -1;
        if (info->opcode == PEEP_OPCODE_PUSH)
            ++balance;
        if (info->opcode == PEEP_OPCODE_POP && --balance == 0)
            return eq(j, "pop hl") ? j : -1;
        if (info->effects.reads & pending)
            return -1;
        pending &= ~info->effects.writes;
    }
    return -1;
}

/* Find the `pop hl` of the save at `start` when the lines between run
 * straight through and use the stack only for balanced pushes and pops. */
static int hl_save_end(int start)
{
    int depth = 0;
    int j;

    if (!eq(start, "push hl"))
        return -1;
    for (j = start + 1; j < nlines && j < start + 10; ++j) {
        const PeepLineInfo *info = peep_line_info(j);

        if (info == NULL || info->kind == PEEP_LINE_LABEL ||
            info->effects.unknown || info->effects.control_flow)
            return -1;
        if (info->opcode == PEEP_OPCODE_PUSH)
            ++depth;
        else if (info->opcode == PEEP_OPCODE_POP) {
            if (depth-- == 0)
                return eq(j, "pop hl") ? j : -1;
        } else if (((info->effects.reads | info->effects.writes) & PEEP_REG_SP) != 0)
            return -1;
    }
    return -1;
}

/* Delete `push hl` and its `pop hl` when nothing reads the restored value.
 * dcc saves HL around a test before it knows that the test was the last use.
 * 21 cycles and two bytes. Saves are found first: no deletion makes HL live
 * where it was dead. pass_scalar_word_roundtrips() has a better sequence for a
 * comparison that it recognizes by both saves. */
static int pass_elim_dead_hl_save(void)
{
    int *saves = NULL;
    int count = 0, capacity = 0;
    int i, end;

    build_user_asm_mask();
    for (i = 0; i < nlines; ++i) {
        end = hl_save_end(i);
        if (end < 0 || mask_range_is_user_asm(i, end + 1) || saved_word_compare(i) ||
            !peep_values_dead_after(end, PEEP_REG_HL, 0))
            continue;
        if (count + 2 > capacity) {
            int *grown;

            capacity = capacity ? capacity * 2 : 64;
            grown = realloc(saves, (size_t)capacity * sizeof(*saves));
            if (grown == NULL)
                break;
            saves = grown;
        }
        saves[count++] = i;
        saves[count++] = end;
        i = end;
    }
    for (i = count - 1; i >= 0; --i)
        delete_n(saves[i], 1);
    free(saves);
    return count != 0;
}

/* Follow joins instead of assuming a label kills HL. C calls replace HL;
 * runtime register arguments, unknown code, and unbounded paths decline. */
static int hl_observed_on_path(int start, int func_start, int func_end,
                               unsigned pending, int return_observed, int depth)
{
    int j, steps = 0;
    char target[128], condition[16];
    if (depth > 8)
        return 1;
    for (j = start; j < func_end && steps < 128; ++j) {
        const PeepLineInfo *info = peep_line_info(j);
        int label, saved;
        if (info == NULL)
            return 1;
        if (info->kind == PEEP_LINE_BLANK || info->kind == PEEP_LINE_COMMENT ||
            info->kind == PEEP_LINE_LABEL)
            continue;
        ++steps;
        if (info->opcode == PEEP_OPCODE_RET)
            return !eq(j, "ret") || return_observed;
        if (info->opcode == PEEP_OPCODE_CALL)
            return !peep_call_uses_stack_args_only(lines[j]);
        saved = hl_preservation_end(j, func_end);
        if (saved >= 0) {
            j = saved;
            continue;
        }
        if (peep_parse_jp_uncond_label(lines[j], target)) {
            label = find_label_line_in_range(target, func_start, func_end);
            return label < 0 || hl_observed_on_path(
                label + 1, func_start, func_end, pending, return_observed, depth + 1);
        }
        if (peep_parse_any_cond_jump(lines[j], condition, target)) {
            label = find_label_line_in_range(target, func_start, func_end);
            if (label < 0 || hl_observed_on_path(
                    label + 1, func_start, func_end, pending, return_observed, depth + 1))
                return 1;
            continue;
        }
        if (info->effects.unknown || info->effects.control_flow ||
            (info->effects.reads & pending) != 0)
            return 1;
        pending &= ~info->effects.writes;
        if (pending == 0)
            return 0;
    }
    return 1;
}

/* Keep the incumbent conservative straight-line check. At a join or
 * return, use the bounded path proof: labels do not kill a value held in
 * HL, and a return can export it to a caller. */
static int hl_relied_on_after(int from)
{
    int j;
    char clean[MAX_LINE];
    unsigned pending = PEEP_REG_HL;

    for (j = from; j < nlines; j++) {
        const PeepLineInfo *info;

        if (starts_label(lines[j]) || line_starts_function_marker(lines[j]) ||
            eq(j, "ret")) {
            int func_start, func_end;
            find_function_bounds_any(from, &func_start, &func_end);
            return hl_observed_on_path(from, func_start, func_end, pending,
                hl_return_is_observed(func_start, func_end), 0);
        }
        strip_peep_comment_lower_copy(clean, lines[j]);
        if (strncmp(clean, "call", 4) == 0 &&
            (clean[4] == ' ' || clean[4] == '\t'))
            return pending != 0;
        if (strstr(clean, "hl") != NULL)
            return 1;
        info = peep_line_info(j);
        if (info && (info->effects.reads & pending))
            return 1;
        if (info)
            pending &= ~info->effects.writes;
    }
    return 0;
}

static int pass_small_const_incr_carry_skip(void)
{
    int i;
    int changed = 0;
    static int label_counter;
    const unsigned all_flags = PEEP_FLAG_C | PEEP_FLAG_Z |
                               PEEP_FLAG_S | PEEP_FLAG_PV;

    build_user_asm_mask();
    for (i = 0; i + 4 < nlines; i++) {
        int lo, hi, k;
        int st_lo, st_hi;
        int inc_form;
        int store_at;
        int direct_inc;
        char label[48];
        char line1[32], line2[32], line3[32], line4[64], line5[32];

        if (!peep_parse_ld_hl_ix_pair(i, &lo))
            continue;
        hi = lo - 1;
        inc_form = eq(i + 2, "inc hl");
        if (inc_form) {
            k = 1;
            store_at = i + 3;
        } else {
            if (i + 5 >= nlines ||
                !peep_parse_ld_de_small_const(lines[i + 2], &k) ||
                !eq(i + 3, "add hl,de"))
                continue;
            store_at = i + 4;
        }
        if (!peep_parse_st_ix_neg_reg(
                lines[store_at], 'l', &st_lo) || st_lo != lo)
            continue;
        if (!peep_parse_st_ix_neg_reg(
                lines[store_at + 1], 'h', &st_hi) || st_hi != hi)
            continue;
        if (mask_range_is_user_asm(i, store_at + 1))
            continue;

        /* The original "ld (ix-N),l / ld (ix-(N-1)),h" store leaves the
         * incremented pointer's own value still resident in HL (a plain
         * store never clobbers a register on Z80), and dcc's own codegen
         * relies on that: a later statement, if it needs the same address
         * again (the common `p++; p->field = x;` shape - a pointer bump
         * immediately followed by a dereference through the bumped
         * pointer, possibly after a few lines computing the value to
         * store first), reuses HL directly instead of reloading it. This
         * rewrite never puts the new value in HL at all (the low byte
         * lives in A throughout, and the high byte, when touched, goes
         * straight from memory to memory via INC/DEC), so it must decline
         * whenever anything reachable after this match could be relying
         * on that leftover HL value - confirmed as a real miscompile on
         * tests/tstruct.c's test2 (`sp++; sp->l = x;`, with two lines
         * computing x's own address in between: the dereference wasn't
         * even in the very next line, so an earlier version of this check
         * that only looked at that one line missed it and silently wrote
         * through the stale, pre-increment sp instead of the bumped one,
         * corrupting an unrelated struct field). hl_relied_on_after's own
         * comment covers why it's deliberately blunt about what counts as
         * "relying on it". */
        if (inc_form) {
            if (!peep_registers_dead_after(
                    store_at + 1, PEEP_REG_A | PEEP_REG_H | PEEP_REG_L) ||
                !peep_flags_dead_after(store_at + 1, all_flags))
                continue;
        } else if (hl_relied_on_after(i + 6)) {
            continue;
        }

        /* For +1, incrementing the low byte in memory is cheaper than
         * loading it through A: 23+7 T-states on the usual no-wrap path
         * versus 19+7+19+7.  INC leaves carry untouched whereas the
         * original ADD HL,DE sets it, and its Z/S/PV result describes only
         * the low byte, so use this form only when no flags escape the
         * statement.  (The generic A form remains valid for other small
         * constants and whenever its ADD/SUB flags must be retained.) */
        direct_inc = k == 1 &&
                     peep_flags_dead_after(store_at + 1, all_flags);

        /* Real M80 (unlike dcc's own m80c) only honors the first 6
         * significant characters of a symbol - see dcc_asmname.c's own
         * comment on the same constraint for PUBLIC symbols. A longer,
         * more descriptive prefix here would make every generated label in
         * a file collide on that 6-char prefix ("Lpeep_" alone is already
         * 6 characters) once there is more than one; "LI" (L + Incr) plus
         * up to 4 digits keeps every label at or under 6 characters, so
         * none can ever collide with another. */
        sprintf(label, "LI%d", label_counter++);
        if (direct_inc) {
            sprintf(line1, "inc (ix-%d)", lo);
            sprintf(line2, "jp nz, %s", label);
            sprintf(line3, "inc (ix-%d)", hi);
            sprintf(line4, "%s:", label);
            replace1_tagged(i, line1, "ix_word_inc_direct");
            replace1(i + 1, line2);
            replace1(i + 2, line3);
            replace1(i + 3, line4);
            delete_n(i + 4, store_at - i - 2);
            changed = 1;
            build_user_asm_mask();
            continue;
        }

        sprintf(line1, "ld a,(ix-%d)", lo);
        if (k > 0)
            sprintf(line2, "add a,%d", k);
        else
            sprintf(line2, "sub a,%d", -k);
        sprintf(line3, "ld (ix-%d),a", lo);
        sprintf(line4, "jp %s, %s", k > 0 ? "nc" : "c", label);
        sprintf(line5, k > 0 ? "inc (ix-%d)" : "dec (ix-%d)", hi);

        replace1_tagged(i, line1, "small_const_incr_carry_skip");
        replace1(i + 1, line2);
        replace1(i + 2, line3);
        replace1(i + 3, line4);
        replace1(i + 4, line5);
        {
            char labelline[56];
            sprintf(labelline, "%s:", label);
            if (inc_form)
                insert_line(i + 5, labelline);
            else
                replace1(i + 5, labelline);
        }
        changed = 1;
        build_user_asm_mask();
    }

    return changed;
}

/* Inline the exact shared two-word VM-stack pop helper emitted by DCC's MIR
 * interpreter schedules.  The helper is deliberately shared to control code
 * size, but under -Ot every invocation pays a 17T CALL and 10T RET around a
 * short register-only sequence.  TTT executes it hundreds of thousands of
 * times.  Match the complete helper body, require every reference to be an
 * ordinary CALL, expand those calls from the end of the file backwards, and
 * remove the now-unreferenced helper.  The call site enables this only for
 * time optimization; -Os retains the compact shared form. */
static int pass_inline_vm_pop_two_helper(void)
{
    int label_line;

    for (label_line = 1; label_line + 20 < nlines; label_line++) {
        char label[MAX_LINE];
        char label_name[MAX_LINE];
        char call_text[MAX_LINE];
        char clean[MAX_LINE];
        char lo_pat[32], hi_pat[32];
        const char *colon;
        int off;
        int i, calls, first_inline;
        int call_lines[128];
        char body[19][MAX_LINE];

        strip_peep_comment_copy(label, lines[label_line]);
        colon = strchr(label, ':');
        if (label[0] != 'L' || colon == NULL || colon[1] != 0)
            continue;
        for (i = 1; label[i] && label[i] != ':'; i++)
            if (label[i] < '0' || label[i] > '9')
                break;
        if (label[i] != ':')
            continue;

        strip_peep_comment_copy(clean, lines[label_line + 1]);
        if (sscanf(clean, "ld c,(ix%d)", &off) != 1)
            continue;
        sprintf(lo_pat, "ld c,(ix%+d)", off);
        sprintf(hi_pat, "ld b,(ix%+d)", off + 1);
        if (!eq(label_line + 1, lo_pat) || !eq(label_line + 2, hi_pat) ||
            !eq(label_line + 3, "dec bc") ||
            !eq(label_line + 4, "dec bc") ||
            !eq(label_line + 5, "ld l,c") ||
            !eq(label_line + 6, "ld h,b") ||
            !eq(label_line + 7, "ld e,(hl)") ||
            !eq(label_line + 8, "inc hl") ||
            !eq(label_line + 9, "ld d,(hl)") ||
            !eq(label_line + 10, "push de") ||
            !eq(label_line + 11, "dec bc") ||
            !eq(label_line + 12, "dec bc") ||
            !eq(label_line + 13, "ld l,c") ||
            !eq(label_line + 14, "ld h,b") ||
            !eq(label_line + 15, "ld e,(hl)") ||
            !eq(label_line + 16, "inc hl") ||
            !eq(label_line + 17, "ld d,(hl)") ||
            !eq(label_line + 18, "ex de,hl") ||
            !eq(label_line + 19, "pop de") ||
            !eq(label_line + 20, "ret") ||
            mask_range_is_user_asm(label_line, label_line + 20))
            continue;

        /* The helper must not also be reachable by fallthrough. */
        strip_peep_comment_copy(clean, lines[label_line - 1]);
        if (strncmp(clean, "jp L", 4) != 0)
            continue;

        sprintf(label_name, "%.*s", (int)(colon - label), label);
        sprintf(call_text, "call %s", label_name);
        calls = 0;
        for (i = 0; i < nlines; i++) {
            char ref[MAX_LINE];
            if (i >= label_line && i <= label_line + 20)
                continue;
            strip_peep_comment_copy(ref, lines[i]);
            if (strcmp(ref, call_text) == 0) {
                if (i >= label_line ||
                    calls >= (int)(sizeof(call_lines) / sizeof(call_lines[0])))
                    return 0;
                call_lines[calls++] = i;
            } else if (strstr(ref, label_name) != NULL) {
                calls = 0;
                break;
            }
        }
        if (calls < 2)
            continue;

        for (i = 0; i < 19; i++)
            strip_peep_comment_copy(body[i], lines[label_line + 1 + i]);

        /* Fully expanding a large interpreter's 18 sites costs about 400
         * bytes.  The later cases are its arithmetic/comparison handlers
         * and dominate measured execution, so cap expansion at the final
         * seven sites; earlier cold cases keep calling the shared helper. */
        first_inline = calls > 7 ? calls - 7 : 0;
        for (i = calls - 1; i >= first_inline; i--) {
            int j;
            int at = call_lines[i];
            replace1_tagged(at, body[0], "inline_vm_pop_two");
            for (j = 1; j < 19; j++)
                insert_line(at + j, body[j]);
        }

        if (first_inline == 0) {
            /* All expanded calls precede the helper in generated schedules,
             * so account for their inserted lines before deleting it. */
            label_line += calls * 18;
            delete_n(label_line, 21);
        }
        return 1;
    }
    return 0;
}

/*
 * pass_word_postinc_ix_local_no_save:
 *
 * dcc's codegen for `arr[idx++] = val;` (idx a word-sized ix-relative local)
 * needs idx's PRE-increment value for the address and must also leave idx
 * incremented in memory, so it round-trips the old value through the stack:
 *
 *   ld l,(ix-N) / ld h,(ix-(N-1))   ; HL = old idx
 *   push hl                        ; [A] save old idx for later use as index
 *   inc hl                         ; HL = idx+1
 *   ld (ix-N),l / ld (ix-(N-1)),h   ; store idx+1 back
 *   pop hl                         ; [B] restore old idx into HL
 *
 * The push/pop is unnecessary: HL already holds the old value the whole
 * time, so the +1 can be applied directly to memory (with dcc's own
 * byte-wise carry-skip trick - see pass_small_const_incr_carry_skip, which
 * this mirrors but for the "old value is still needed in a register"
 * shape) without ever touching HL at all:
 *
 *   ld l,(ix-N) / ld h,(ix-(N-1))   ; HL = old idx (unchanged, still needed)
 *   inc (ix-N)
 *   jp nz, L                       ; low byte didn't wrap: skip hi-byte bump
 *   inc (ix-(N-1))
 *   L:
 *
 * Confirmed against z88dk/sdcc's own codegen for the same C source (fint.c's
 * `lst[lsp++] = in->a;` in run_at) - sdcc already generates exactly this
 * shape, which is what led to finding this gap.
 *
 * The original 7-line sequence never touches any flag (push/inc hl/ld/pop
 * are all flag-transparent on Z80), so whatever flags were live coming in
 * are still live going out unchanged. The rewrite's "inc (ix-N)" does set
 * flags, so this must decline whenever anything reachable after the match
 * could still be relying on the flags that were live before it - checked
 * with the real dataflow-based peep_flags_dead_after rather than a blunt
 * textual scan, since this pass (unlike the older textual-heuristic passes
 * in this file) has that CFG-based liveness available.
 */

/* Matches, starting at `start`:
 *   ld l,(ix-A) / ld h,(ix-(A-1))   ; word-sized ix-local index
 *   [dec hl]                        ; optional: reading one slot below TOS
 *   add hl,hl                       ; index*2 (word-sized array elements)
 *   ld e,(ix-C) / ld d,(ix-(C-1))   ; word-sized ix-local array base
 *   add hl,de                       ; &arr[index]
 * - dcc's standard codegen shape for computing the address of a word-sized
 * array element indexed by a word-sized ix-local, itself indexed through a
 * word-sized ix-local base pointer/array-descriptor (the Forth stack-machine
 * `lst[lsp]`/`lst[lsp-1]` shape). Returns the block length (6 or 7,
 * depending on whether the optional dec hl is present) on a full match,
 * filling *a and *c (positive ix- magnitudes) and *has_dec; returns 0 on any
 * mismatch. */
static int match_ix_word_array_addr_block(int start, int *a, int *c, int *has_dec)
{
    int idx = start;
    int av;
    char ebuf[32], dbuf[32];
    int e, d;

    if (start < 0 || !peep_parse_ld_hl_ix_pair(idx, &av))
        return 0;
    idx += 2;
    *has_dec = eq(idx, "dec hl") ? 1 : 0;
    if (*has_dec)
        idx++;
    if (!eq(idx, "add hl,hl"))
        return 0;
    idx++;
    if (idx + 1 >= nlines)
        return 0;
    if (!peep_parse_ld_e_ix(lines[idx], ebuf) || !parse_ix_off_numeric(ebuf, &e))
        return 0;
    if (!peep_parse_ld_d_ix(lines[idx + 1], dbuf) || !parse_ix_off_numeric(dbuf, &d))
        return 0;
    if (d != e + 1)
        return 0;
    idx += 2;
    if (!eq(idx, "add hl,de"))
        return 0;
    idx++;

    *a = av;
    *c = -e;
    return idx - start;
}

/*
 * pass_elim_dup_ix_word_array_addr_after_push:
 *
 * dcc's codegen for a compound assignment through a shared array-element
 * expression - `arr[idx] = f(arr[idx], x);`, the shape behind every Forth
 * stack-machine binary op (`lst[lsp-1] = lst[lsp-1] == _t;` and friends) -
 * doesn't recognize that the read and the write share the same address
 * expression. It computes &arr[idx] (match_ix_word_array_addr_block's own
 * shape above), pushes it to use again later as the store target, and then
 * recomputes the exact same address a second time just to read through it.
 *
 * "push hl" doesn't modify HL (or any other register/flag) - it only reads
 * HL and writes memory + SP - so HL already holds &arr[idx] right after the
 * push; the second computation is provably redundant and is deleted
 * outright.
 *
 * Deliberately narrow (this one fixed, concrete ix-relative shape) and run
 * once, after the main fixed-point loop has fully converged, rather than as
 * a fully general "any duplicate block after any push" pass: an earlier,
 * broader version of that more general idea matched a global-symbol reload
 * that pass_defer_global_push_reload was still mid-transforming when both
 * ran inside the same shared fixed point, silently corrupting
 * tests/tforblk.c's static-pointer-initializer case (the duplicate lines
 * were textually identical and individually "safe" by that version's
 * criteria, but the surrounding transformation was not yet in its final
 * form). Restricting to this one shape - which no other pass produces or
 * touches - and running post-convergence, after every other pass has
 * already settled into its final output, avoids that entire class of
 * interaction.
 */

/*
 * Collapse DCC's generic code for *(p = p - 1), where p is an int * global.
 * This is the hot pint popv() workaround shape.  The following dereference
 * still sees HL equal to the updated pointer.
 */

/*
 * pass_elim_ex_de_hl_before_ix_store:
 *
 * After pass_global_ptr_word_predec_load the loaded value is in DE and HL
 * points one past the last byte read.  DCC then generates:
 *
 *   ex de,hl            ; HL = value, DE = stale stp pointer
 *   ld (ix-N),l         ; store value lo byte
 *   ld (ix-N+1),h       ; store value hi byte
 *   ld hl,(sym)         ; HL immediately overwritten by next instruction
 *
 * Because the store only needs the value (which is still in DE), the
 * exchange is unnecessary.  Store from E/D directly:
 *
 *   ld (ix-N),e
 *   ld (ix-N+1),d
 *   ld hl,(sym)
 *
 * Safe because the immediately following instruction (guarded to start with
 * "ld hl,") clobbers HL before it is read, so leaving HL as the stale
 * stp-pointer rather than the value does not matter.
 */
static int pass_elim_ex_de_hl_before_ix_store(void)
{
    int i, next_i, off, changed = 0;
    char next[MAX_LINE];
    char new_lo[64], new_hi[64];

    for (i = 0; i + 3 < nlines; i++) {
        if (!eq(i, "ex de,hl")) continue;
        if (!peep_parse_st_ix_pair(lines[i + 1], lines[i + 2], &off)) continue;

        next_i = i + 3;
        if (next_i < nlines &&
            strstr(lines[next_i], ";@dcc-inline-temp-single-use") != NULL)
            next_i++;
        if (next_i >= nlines)
            continue;
        strip_peep_comment_copy(next, lines[next_i]);

        if (strncmp(next, "ld hl,", 6) != 0) continue;

        sprintf(new_lo, "ld (ix%+d),e", off);
        sprintf(new_hi, "ld (ix%+d),d", off + 1);

        replace1_tagged(i, new_lo, "ex_de_hl_elim");
        replace1(i + 1, new_hi);
        delete_n(i + 2, 1);

        changed = 1;
        if (i > 0) i--;
    }

    return changed;
}


/*
 * pass_elim_redundant_pop_push:
 *
 * After pass_global_ptr_word_postinc_store_setup the generated sequence ends
 * with:
 *
 *   ld hl,(stp)       ; peep: global_ptr_word_postinc_setup
 *   push hl           ; [A] save old stp for the later store
 *   inc hl
 *   inc hl
 *   ld (stp),hl       ; advance stp
 *   pop hl            ; [B] restore old stp into HL ← remove
 *   push hl           ; [C] save it again           ← remove
 *   [instruction that immediately clobbers HL]
 *   ...
 *   pop hl            ; [D] pops [A]'s saved old stp for the store
 *
 * [B]+[C] together are a no-op on both the stack and HL: the same old-stp
 * value pushed at [A] is still on the stack after [C], and the first
 * instruction after [C] always clobbers HL (either ld hl,(x) or
 * ld l,(ix+N)).  Removing [B]+[C] leaves [D] still popping the [A] push.
 *
 * Note: pop de / push de looks similar but is NOT always removable — the
 * pop may set DE for use in the following code while also saving the value
 * back for a later pop into a different register (e.g. the xstrdup strcpy
 * loop).  Only hl is handled here.
 */
/* Returns 1 if HL is written (all of HL, or at least L with H following) before
 * it is read, scanning forward from line `start`.  Conservative: returns 0 if
 * uncertain.  Used to guard pop hl; push hl removal. */
static int hl_is_written_before_read_from(int start)
{
    int j;
    int ix_low_written = 0;
    char low_offset[32];
    unsigned pending = PEEP_REG_HL;

    /*
     * Keep the measured direct-store form: BC replaces both bytes of HL
     * before the reconstructed word is consumed by the following store.
     * Other byte-at-a-time register copies stay conservative because their
     * code-layout change is not uniformly profitable.
     */
    if (start + 2 < nlines &&
        eq(start, "ld h,b") && eq(start + 1, "ld l,c")) {
        const PeepLineInfo *consumer = peep_line_info(start + 2);

        if (consumer != NULL &&
            consumer->kind == PEEP_LINE_INSTRUCTION &&
            !consumer->effects.unknown &&
            !consumer->effects.control_flow &&
            (consumer->effects.reads & PEEP_REG_HL) == PEEP_REG_HL &&
            (consumer->effects.writes & PEEP_REG_HL) == 0 &&
            consumer->effects.memory_written != 0)
            return 1;
    }

    for (j = start; j < start + 4 && j < nlines; j++) {
        const PeepLineInfo *info = peep_line_info(j);

        if (info == NULL)
            return 0;
        if (line_starts_function_marker(lines[j]))
            return 0;
        if (info->kind == PEEP_LINE_BLANK ||
            info->kind == PEEP_LINE_COMMENT ||
            info->kind == PEEP_LINE_LABEL)
            continue;
        /*
         * An ordinary C call takes arguments from the stack, so the
         * incoming HL value is not part of its ABI. Treat it as a barrier
         * neither read nor overwrite: a later caller instruction must still
         * prove that HL is replaced before use. Register-ABI helpers and
         * conditional calls remain barriers.
         */
        if (info->kind == PEEP_LINE_INSTRUCTION &&
            info->opcode == PEEP_OPCODE_CALL &&
            peep_call_uses_stack_args_only(lines[j]))
            continue;
        if (info->kind != PEEP_LINE_INSTRUCTION ||
            info->effects.unknown || info->effects.control_flow)
            return 0;
        if ((info->effects.reads & pending) != 0)
            return 0;
        if ((info->effects.writes & pending) != 0) {
            unsigned written = info->effects.writes & pending;

            if (pending == PEEP_REG_HL && written != pending) {
                if (written != PEEP_REG_L ||
                    !peep_parse_ld_l_ix(lines[j], low_offset))
                    return 0;
                ix_low_written = 1;
            } else if (pending != PEEP_REG_HL && !ix_low_written) {
                return 0;
            }
            pending &= ~written;
        }
        if (pending == 0)
            return 1;
    }
    return 0;
}

static int pass_elim_redundant_pop_push(void)
{
    int i, changed = 0;

    for (i = 0; i + 1 < nlines; i++) {
        /*
         * Copying HL after `ex de,hl` requires the pop/push restore. Move
         * that copy before the exchange instead; the following pop restores
         * the same final HL and stack state without the extra round trip.
         */
        if (i >= 2 && i + 4 < nlines &&
            eq(i - 2, "push hl") && eq(i - 1, "ex de,hl") &&
            eq(i, "pop hl") && eq(i + 1, "push hl") &&
            eq(i + 2, "ld b,h") && eq(i + 3, "ld c,l") &&
            eq(i + 4, "pop hl")) {
            replace1_tagged(i - 2, "ld b,h",
                            "redundant_pop_push_reorder");
            replace1(i - 1, "ld c,l");
            replace1(i, "push hl");
            replace1(i + 1, "ex de,hl");
            replace1(i + 2, "pop hl");
            delete_n(i + 3, 2);
            changed = 1;
            i = i > 2 ? i - 3 : -1;
            continue;
        }
        if (eq(i, "pop hl") && eq(i + 1, "push hl") &&
            hl_is_written_before_read_from(i + 2)) {
            delete_n(i, 2);
            changed = 1;
            if (i > 0) i--;
        }
    }

    return changed;
}

/*
 * pass_double_de_before_add:
 *
 * DCC often forms word-array addresses as:
 *
 *     ...             ; DE = index, HL/base saved on stack
 *     ex de,hl
 *     add hl,hl
 *     ex de,hl
 *     pop hl
 *     add hl,de
 *
 * The three middle instructions only double DE while preserving HL for the
 * following pop.  Replace them with a direct 16-bit shift of DE.  This helps
 * pint's run() loop after loading in->a/in->b and using it as an int-array
 * index, and is conservative because it only fires immediately before
 * pop hl / add hl,de where the arithmetic flags from the doubling are dead.
 */

/*
 * pass_elim_zero_add_hl:
 *
 * An inlined helper called with a compile-time-zero index argument (e.g.
 * mem_get_word(base, 0, m), where the "0" is a literal at every call site)
 * constant-folds the index's stride multiply down to "ld de,0"/"ld bc,0",
 * but the following "add hl,de"/"add hl,bc" survives untouched even though
 * adding zero can never change HL. Found via adaint's profile: OP_LDG, its
 * single hottest opcode handler at ~12.6% of sieve.ada's total runtime,
 * does exactly this pair twice per call. Declines whenever anything later
 * could still depend on the flags this add would have set, using the same
 * CFG-based liveness as pass_word_postinc_ix_local_no_save above, except
 * that a live carry alone (a following adc) keeps "or a" to clear it. Any
 * "ld de,0"/"ld bc,0" left dead by the deletion is swept up later by
 * pass_elim_dead_register_loads.
 */
static int pass_elim_zero_add_hl(void)
{
    int i;
    int changed = 0;
    unsigned char *remove = peep_new_edit_mask();
    const unsigned all_flags = PEEP_FLAG_C | PEEP_FLAG_Z | PEEP_FLAG_S | PEEP_FLAG_PV;

    for (i = 0; i + 1 < nlines; i++) {
        int is_de = eq(i, "ld de,0") && eq(i + 1, "add hl,de");
        int is_bc = eq(i, "ld bc,0") && eq(i + 1, "add hl,bc");

        if (!is_de && !is_bc)
            continue;
        if (!peep_flags_dead_after(i + 1, all_flags)) {
            /* A long's high word may add with carry: keep the cleared
             * carry the zero add leaves, which "or a" gives for less. */
            if (!peep_flags_dead_after(i + 1, PEEP_FLAG_Z | PEEP_FLAG_S |
                                              PEEP_FLAG_PV))
                continue;
            remove[i + 1] = 2;
            changed = 1;
            continue;
        }

        remove[i + 1] = 1;
        changed = 1;
    }

    /* Query flags on the original graph. Neither rewrite reads flags,
     * and the carry-preserving form still defines carry. */
    if (changed) {
        for (i = 0; i < nlines; ++i)
            if (remove[i] == 2) {
                replace1_tagged(i, "or a", "zero_add_clears_carry");
                remove[i] = 0;
            }
        peep_delete_marked(remove);
    }
    free(remove);
    return changed;
}

/* True if `line` touches the stack pointer or transfers control - anything
 * that would make it unsafe to silently drop a push/pop pair spanning this
 * line, used by pass_elim_zero_add_via_stack below. */
static int line_touches_sp_or_flow(const char *line)
{
    char clean[MAX_LINE];

    strip_peep_comment_lower_copy(clean, line);
    return !strncmp(clean, "push ", 5) || !strncmp(clean, "pop ", 4) ||
           !strncmp(clean, "call", 4) || !strncmp(clean, "ret", 3) ||
           !strncmp(clean, "jp", 2) || !strncmp(clean, "jr", 2) ||
           !strncmp(clean, "djnz", 4) || strstr(clean, "(sp)") != NULL ||
           !strncmp(clean, "ld sp,", 6) || !strncmp(clean, "add sp,", 7) ||
           starts_label(line);
}

/*
 * pass_elim_zero_add_via_stack:
 *
 * A zero materialized via a push/pop round trip rather than loaded straight
 * into DE (the shape pass_elim_zero_add_hl above already handles) still
 * degrades to a no-op ADD once the round trip completes - the pushed 0 is
 * unreachable in between and comes back out of the stack unchanged no
 * matter what non-stack work happens while it sits there. Confirmed via
 * tests/adaint.c's mem_get_byte/mem_set_byte inlining, where the index
 * argument's own address computation lands between the push and the pop:
 *
 *     ld hl,0                (idx-scaling instructions run here,
 *     push hl                 leaving HL holding a new value -
 *     ...                      the pushed 0 is untouched)
 *     pop de
 *     add hl,de
 *
 * Deleting all four lines leaves HL exactly as the middle instructions left
 * it. Declines whenever anything between the push and the pop touches the
 * stack pointer, transfers control, or crosses a label - any of which could
 * mean this exact push isn't the one this exact pop retrieves - and,
 * mirroring pass_elim_zero_add_hl, whenever the ADD's own flags are still
 * live afterward.
 */
static int pass_elim_zero_add_via_stack(void)
{
    int i;
    int changed = 0;
    const unsigned all_flags = PEEP_FLAG_C | PEEP_FLAG_Z | PEEP_FLAG_S | PEEP_FLAG_PV;

    for (i = 0; i + 1 < nlines; i++) {
        int j;

        if (!eq(i, "ld hl,0") || !eq(i + 1, "push hl"))
            continue;

        for (j = i + 2; j + 1 < nlines; j++) {
            if (eq(j, "pop de")) {
                if (eq(j + 1, "add hl,de") &&
                    peep_flags_dead_after(j + 1, all_flags)) {
                    delete_n(j, 2);
                    delete_n(i, 2);
                    changed = 1;
                    if (i > 0)
                        i--;
                }
                break;
            }
            if (line_touches_sp_or_flow(lines[j]))
                break;
        }
    }

    return changed;
}

/*
 * pass_push_hl_pop_de_to_ex:
 *
 * "push hl / pop de" is DCC's generic idiom for copying HL into DE while
 * something else is about to be computed into HL - the copy itself doesn't
 * care that PUSH/POP round-trips through memory rather than swapping
 * registers directly. EX DE,HL produces the identical DE (old HL) in one
 * instruction instead of two, but it also overwrites HL with the OLD DE,
 * where PUSH/POP leaves HL holding its own old value unchanged - safe to
 * substitute only when nothing reads HL again before the very next
 * instructions overwrite it outright.
 *
 * Rather than a general HL-liveness scan, this only fires the single shape
 * confirmed pervasive in tests/adaint.c's run() dispatch: the copy is
 * immediately followed by "ld l,SRC1"/"ld h,SRC2" restoring HL from some
 * other source (typically an ix-relative spill slot) with neither SRC
 * referencing H, L, or HL - a complete, adjacent overwrite that makes HL's
 * pre-copy value provably dead the instant the pop completes, regardless of
 * what EX DE,HL leaves there in the meantime.
 *
 *     push hl              ex de,hl
 *     pop de        ==>    ld l,SRC1
 *     ld l,SRC1            ld h,SRC2
 *     ld h,SRC2
 *
 * Registered last among the fixed-point passes (just before pass_labels):
 * many earlier passes above also key off a literal "push hl"/"pop de" text
 * shape as part of larger, more valuable rewrites (register-cache reloads,
 * ix-spill collapses, and others found throughout this file). Running this
 * pass early was tried and measured a net slowdown on tests/adaint.c
 * despite passing every correctness suite - convincing evidence that an
 * earlier slot let this consume push/pop pairs before a bigger rewrite
 * elsewhere got its own turn to match them, a real but silent regression
 * class fixed-point convergence order can produce. Running last lets every
 * other pass claim a push/pop pair first; this only mops up whatever
 * survives untouched to the very end.
 */
/* Post-convergence counterpart of pass_push_hl_pop_de_to_ex's copy case:
 * `ld e,l / ld d,h` is `ex de,hl` whenever HL is dead afterwards (the
 * canonical case is a following `pop hl`, which overwrites HL without
 * reading it). */
static int pass_de_copy_before_pop_hl_to_ex(void)
{
    int i;
    int changed = 0;

    for (i = 0; i + 2 < nlines; i++) {
        if (!eq(i, "ld e,l") || !eq(i + 1, "ld d,h") ||
            !(eq(i + 2, "pop hl") ||
              peep_registers_dead_after(i + 1, PEEP_REG_HL)))
            continue;
        replace1_tagged(i, "ex de,hl", "de_copy_before_pop_hl_to_ex");
        delete_n(i + 1, 1);
        changed = 1;
    }
    return changed;
}

/*
 * pass_push_hl_pop_pair_to_copy:
 *
 *     push hl                 ld c,l
 *     <straight-line code>    ld b,h
 *     pop bc          ==>     <straight-line code>
 *
 * (and the same with DE). The push/pop pair only moves the value HL held at
 * the push into BC; when nothing in between touches the stack, the stack
 * pointer, control flow, or the destination pair, copying the two halves at
 * the push gives the identical BC in 8 cycles instead of 21, at the same
 * size. Only a short window is scanned, so the pass stays linear.
 *
 * Post-convergence only, for the same reason as pass_push_hl_pop_de_to_ex:
 * many structural passes key off the literal push/pop text and must get to
 * claim it first.
 */
static int pass_push_hl_pop_pair_to_copy(void)
{
    enum { MAX_MIDDLE_LINES = 8 };
    int i;
    int changed = 0;

    for (i = 0; i + 1 < nlines; i++) {
        unsigned touched = 0;
        int k;

        if (!eq(i, "push hl") || strstr(lines[i], "@dcc") != NULL)
            continue;
        for (k = i + 1; k < nlines && k <= i + MAX_MIDDLE_LINES; ++k) {
            const PeepLineInfo *info;
            unsigned pair;
            const char *lo, *hi;

            if (eq(k, "pop bc") || eq(k, "pop de")) {
                if (strstr(lines[k], "@dcc") != NULL)
                    break;
                if (eq(k, "pop bc")) {
                    pair = PEEP_REG_BC; lo = "ld c,l"; hi = "ld b,h";
                } else {
                    pair = PEEP_REG_DE; lo = "ld e,l"; hi = "ld d,h";
                }
                if (touched & pair)
                    break;
                delete_n(k, 1);
                replace1_tagged(i, lo, "push_hl_pop_pair_to_copy");
                insert_line(i + 1, hi);
                changed = 1;
                break;
            }
            info = peep_line_info(k);
            if (info->kind == PEEP_LINE_BLANK || info->kind == PEEP_LINE_COMMENT) {
                if (strstr(lines[k], "@dcc") != NULL)
                    break;
                continue;
            }
            if (info->kind != PEEP_LINE_INSTRUCTION ||
                info->effects.unknown || info->effects.control_flow ||
                info->opcode == PEEP_OPCODE_PUSH ||
                info->opcode == PEEP_OPCODE_POP ||
                info->opcode == PEEP_OPCODE_CALL ||
                info->opcode == PEEP_OPCODE_BLOCK ||
                strncmp(info->mnemonic, "ex", 2) == 0 ||
                ((info->effects.reads | info->effects.writes) & PEEP_REG_SP) ||
                ((info->effects.memory_read | info->effects.memory_written) &
                 (PEEP_MEM_STACK | PEEP_MEM_OPAQUE)) ||
                strstr(lines[k], "@dcc") != NULL)
                break;
            touched |= info->effects.reads | info->effects.writes;
        }
    }
    return changed;
}

#define PEEP_VOLATILE_GLOBAL_MARKER ";@dcc.volatile-global "

static int compare_cstr_ptrs(const void *a, const void *b)
{
    return strcmp(*(const char *const *)a, *(const char *const *)b);
}

/* Is the base symbol of SYM (before any +/- offset) one of the sorted
 * names the compiler marked `;@dcc.volatile-global NAME`? */
static int peep_symbol_is_volatile_global(const char *sym,
                                          const char **names, int count)
{
    char base[MAX_LINE];
    const char *key = base;
    size_t n = 0;

    while (sym[n] && sym[n] != '+' && sym[n] != '-' && sym[n] != ' ' &&
           n + 1 < sizeof(base)) {
        base[n] = sym[n];
        ++n;
    }
    base[n] = 0;
    return count > 0 &&
           bsearch(&key, names, (size_t)count, sizeof(*names),
                   compare_cstr_ptrs) != NULL;
}

static int peep_parse_jump_uncond_label(const char *s, char *lab)
{
    char tmp[MAX_LINE];

    strip_peep_comment_copy(tmp, s);
    if (strncmp(tmp, "jr ", 3) == 0) {
        memcpy(tmp, "jp", 2);
        if (strchr(tmp, ',') != NULL)
            return 0;
    }
    if (!peep_parse_jp_uncond_label(tmp, lab))
        return 0;
    return lab[0] != '(';
}

/*
 * pass_loop_edge_skip_reload:
 *
 *     ld (SYM),hl            ld (SYM),hl
 *     jp L                   jp LE
 *     ...             ==>    ...
 *   L:                     L:
 *     ld hl,(SYM)            ld hl,(SYM)
 *                          LE:
 *
 * A loop that keeps its counter in a global stores it at the bottom of the
 * body and jumps back to a test that first reloads it. Along that edge HL
 * already holds the value, so the jump can land just past the reload (16
 * cycles per iteration). The fall-through entry still reloads. Not done for
 * a global the compiler marked volatile, nor for a numeric address.
 *
 * Every jump is retargeted in one scan against the label index taken at the
 * start; the new labels are inserted afterwards, from the bottom up, so the
 * line numbers in the index stay valid throughout.
 */
typedef struct { int line; char label[16]; } PeepEdgeLabel;

static int compare_edge_labels_desc(const void *a, const void *b)
{
    int la = ((const PeepEdgeLabel *)a)->line;
    int lb = ((const PeepEdgeLabel *)b)->line;
    return (la < lb) - (la > lb);
}

static int pass_loop_edge_skip_reload(void)
{
    static int label_counter;
    const size_t marker_len = sizeof(PEEP_VOLATILE_GLOBAL_MARKER) - 1;
    int label_count;
    LabelIndexEntry *labels;
    PeepEdgeLabel *added = NULL;
    const char **volatile_names;
    int *planned;   /* reload line -> 1 + index into added[], or 0 */
    int nvolatile = 0;
    int nadded = 0, cap = 0;
    int i;
    char sym[MAX_LINE], sym2[MAX_LINE], lab[160], target[176];
    char tmp[MAX_LINE];

    volatile_names = (const char **)malloc(((size_t)nlines + 1) * sizeof(*volatile_names));
    planned = (int *)calloc((size_t)nlines + 1, sizeof(*planned));
    if (volatile_names == NULL || planned == NULL) {
        fprintf(stderr, "out of memory\n");
        exit(1);
    }
    for (i = 0; i < nlines; ++i)
        if (strncmp(lines[i], PEEP_VOLATILE_GLOBAL_MARKER, marker_len) == 0)
            volatile_names[nvolatile++] = lines[i] + marker_len;
    qsort(volatile_names, (size_t)nvolatile, sizeof(*volatile_names),
          compare_cstr_ptrs);

    labels = peep_index_labels(&label_count);
    for (i = 0; i + 1 < nlines; i++) {
        int jump, t, r, a;
        const char *use = NULL;

        if (!peep_parse_ld_paren_sym_hl(lines[i], sym))
            continue;
        if (isdigit((unsigned char)sym[0]) || strchr(sym, '(') != NULL)
            continue;
        jump = i + 1;
        while (jump < nlines && is_blank_or_comment(lines[jump]))
            ++jump;
        if (jump >= nlines || !peep_parse_jump_uncond_label(lines[jump], lab))
            continue;
        sprintf(target, "%s:", lab);
        t = peep_find_label_line(labels, label_count, target);
        if (t < 0)
            continue;
        r = t + 1;
        while (r < nlines && (is_blank_or_comment(lines[r]) || starts_label(lines[r])))
            ++r;
        if (r >= nlines || !peep_parse_ld_hl_paren_sym(lines[r], sym2) ||
            strcmp(sym, sym2) != 0 || strstr(lines[r], "@dcc") != NULL)
            continue;
        if (peep_symbol_is_volatile_global(sym, volatile_names, nvolatile))
            continue;

        /* Reuse a label already planned for this reload. */
        a = planned[r];
        if (a > 0)
            use = added[a - 1].label;
        else {
            if (nadded == cap) {
                cap = cap ? cap * 2 : 16;
                added = (PeepEdgeLabel *)realloc(added, (size_t)cap * sizeof(*added));
                if (added == NULL) {
                    fprintf(stderr, "out of memory\n");
                    exit(1);
                }
            }
            /* 6 significant characters at most, as for the LI labels. */
            do {
                sprintf(added[nadded].label, "LE%d", label_counter++);
                sprintf(tmp, "%s:", added[nadded].label);
            } while (peep_find_label_line(labels, label_count, tmp) >= 0);
            added[nadded].line = r;
            use = added[nadded].label;
            planned[r] = ++nadded;
        }
        sprintf(tmp, "jp %s", use);
        replace1_tagged(jump, tmp, "loop_edge_skip_reload");
    }
    free(labels);
    free(volatile_names);
    free(planned);

    /* Insert from the bottom up so earlier line numbers stay valid. */
    if (nadded > 1)
        qsort(added, (size_t)nadded, sizeof(*added), compare_edge_labels_desc);
    for (i = 0; i < nadded; ++i) {
        sprintf(tmp, "%s:", added[i].label);
        insert_line(added[i].line + 1, tmp);
    }
    free(added);
    return nadded > 0;
}

static int pass_push_hl_pop_de_to_ex(void)
{
    int i;
    int changed = 0;

    for (i = 0; i + 3 < nlines; i++) {
        const char *op1, *op2;
        char clean2[MAX_LINE], clean3[MAX_LINE];

        if (eq(i, "push hl") && eq(i + 2, "pop de")) {
            strip_peep_comment_copy(clean2, lines[i + 1]);
            if (strncmp(clean2, "ld hl,", 6) == 0) {
                replace1_tagged(i, "ex de,hl",
                                "push_hl_load_pop_de_to_ex");
                delete_n(i + 2, 1);
                changed = 1;
                continue;
            }
        }
        if (eq(i, "push hl")) {
            int pop_line;

            strip_peep_comment_copy(clean2, lines[i + 1]);
            strip_peep_comment_copy(clean3, lines[i + 2]);
            if (strncmp(clean2, "ld l,", 5) == 0 &&
                strncmp(clean3, "ld h,", 5) == 0 &&
                !line_touches_reg_pair(
                    clean2 + 5, "l", "h", "hl") &&
                !line_touches_reg_pair(
                    clean3 + 5, "l", "h", "hl") &&
                !line_touches_reg_pair(
                    clean2 + 5, "d", "e", "de") &&
                !line_touches_reg_pair(
                    clean3 + 5, "d", "e", "de")) {
                pop_line = i + 3;
                while (pop_line < nlines &&
                       pop_line <= i + 5 &&
                       (eq(pop_line, "add hl,hl") ||
                        eq(pop_line, "inc hl") ||
                        eq(pop_line, "dec hl") ||
                        eq(pop_line, "ld b,h") ||
                        eq(pop_line, "ld c,l")))
                    ++pop_line;
                if (pop_line < nlines && eq(pop_line, "pop de")) {
                    replace1_tagged(i, "ex de,hl",
                                    "push_hl_load_pop_de_to_ex");
                    delete_n(pop_line, 1);
                    changed = 1;
                    continue;
                }
            }
        }
        if (eq(i, "push hl") &&
            (eq(i + 1, "push ix") || eq(i + 1, "push iy")) &&
            eq(i + 2, "pop hl") && eq(i + 3, "pop de")) {
            replace1_tagged(i, "ex de,hl",
                            "push_hl_load_pop_de_to_ex");
            delete_n(i + 3, 1);
            changed = 1;
            continue;
        }
        if (!eq(i, "push hl") || !eq(i + 1, "pop de"))
            continue;

        strip_peep_comment_copy(clean2, lines[i + 2]);
        if (strncmp(clean2, "ld hl,", 6) == 0 &&
            !line_touches_reg_pair(clean2 + 6, "h", "l", "hl")) {
            replace1_tagged(i, "ex de,hl", "push_hl_pop_de_to_ex");
            delete_n(i + 1, 1);
            changed = 1;
            continue;
        }
        /* A stack-forwarded right operand followed by its planned-stack
         * left operand.  Copy rather than exchange: `ex` is opaque to the
         * effects model and would keep DE/A live for later passes. */
        if (strcmp(clean2, "pop hl") == 0) {
            replace1_tagged(i, "ld e,l", "push_hl_pop_de_to_copy");
            replace1(i + 1, "ld d,h");
            changed = 1;
            continue;
        }
        strip_peep_comment_copy(clean3, lines[i + 3]);
        if (strncmp(clean2, "ld l,", 5) != 0 || strncmp(clean3, "ld h,", 5) != 0)
            continue;
        op1 = clean2 + 5;
        op2 = clean3 + 5;
        if (line_touches_reg_pair(op1, "l", "h", "hl") ||
            line_touches_reg_pair(op2, "l", "h", "hl"))
            continue;

        replace1_tagged(i, "ex de,hl", "push_hl_pop_de_to_ex");
        delete_n(i + 1, 1);
        changed = 1;
    }

    return changed;
}

/*
 * Address formation often leaves the value being offset in DE only because
 * the generic stack-copy cleanup produced EX DE,HL:
 *
 *     ex de,hl
 *     ld hl,BASE
 *     add hl,de
 *
 * Loading BASE into DE instead computes the same sum one byte shorter.  ADD
 * preserves the same flags because addition is commutative; require DE dead
 * afterward because the shorter form leaves BASE there instead of the
 * original value.
 */
static int pass_add_hl_immediate_direct_de(void)
{
    int i;
    int changed = 0;

    for (i = 0; i + 2 < nlines; ++i) {
        char immediate[128];
        char load[MAX_LINE];

        if (!eq(i, "ex de,hl") ||
            !parse_ld_hl_imm(
                lines[i + 1], immediate, sizeof(immediate)) ||
            immediate[0] == '(' || !eq(i + 2, "add hl,de") ||
            !peep_registers_dead_after(
                i + 2, PEEP_REG_D | PEEP_REG_E))
            continue;
        snprintf(load, sizeof(load), "ld de,%s", immediate);
        replace1_tagged(i, load, "add_hl_immediate_direct_de");
        delete_n(i + 1, 1);
        changed = 1;
    }
    return changed;
}

static int pass_combine_hl_constant_adds(void)
{
    int i;
    int changed = 0;
    unsigned char *remove = peep_new_edit_mask();

    for (i = 0; i + 3 < nlines; ++i) {
        int first;
        int second;
        if (!peep_parse_ld_de_signed(lines[i], &first) ||
            !eq(i + 1, "add hl,de") ||
            !peep_parse_ld_de_signed(lines[i + 2], &second) ||
            !eq(i + 3, "add hl,de") ||
            !peep_flags_dead_after(i + 3, PEEP_FLAG_C))
            continue; /* add hl,de changes carry alone */
        /* Disjoint pairs have the same live inputs (HL, no flags).
         * Decide whether DE must survive before invalidating flow. */
        if (peep_registers_dead_after(i + 3, PEEP_REG_D | PEEP_REG_E))
            remove[i + 2] = 1;
        remove[i + 3] = 1;
        remove[i] = 2;
        changed = 1;
        i += 3;
    }
    for (i = 0; changed && i + 3 < nlines; ++i) {
        int first, second, combined;
        char load[64];

        if (remove[i] != 2)
            continue;
        remove[i] = 0;
        peep_parse_ld_de_signed(lines[i], &first);
        peep_parse_ld_de_signed(lines[i + 2], &second);
        combined = (first + second) & 0xffff;
        if (combined > 32767)
            combined -= 65536;
        snprintf(load, sizeof(load), "ld de,%d", combined);
        replace1_tagged(i, load, remove[i + 2] ?
                        "combine_hl_constant_adds" :
                        "combine_hl_constant_adds_preserve_de");
        i += 3;
    }
    if (changed)
        peep_delete_marked(remove);
    free(remove);
    return changed;
}

static int pass_ix_offset_word_load_direct(void)
{
    int i;
    int changed = 0;

    for (i = 0; i + 8 < nlines; ++i) {
        int offset;
        int preserve_a;
        int preserve_de;
        char low[64];
        char high[64];
        char accumulator[64];
        char de[64];

        if (!eq(i, "push ix") || !eq(i + 1, "pop hl") ||
            !peep_parse_ld_de_signed(lines[i + 2], &offset) ||
            !eq(i + 3, "add hl,de") ||
            !eq(i + 4, "ld a,(hl)") || !eq(i + 5, "inc hl") ||
            !eq(i + 6, "ld h,(hl)") || !eq(i + 7, "ld l,a") ||
            offset < -128 || offset + 1 > 127 ||
            !peep_flags_dead_after(i + 7, PEEP_FLAG_C))
            continue;
        preserve_a =
            !peep_registers_dead_after(i + 7, PEEP_REG_A);
        preserve_de = !peep_registers_dead_after(
            i + 7, PEEP_REG_D | PEEP_REG_E);
        if (preserve_a && preserve_de)
            continue;
        snprintf(low, sizeof(low), "ld l,(ix%+d)", offset);
        snprintf(high, sizeof(high), "ld h,(ix%+d)", offset + 1);
        snprintf(accumulator, sizeof(accumulator),
                 "ld a,(ix%+d)", offset);
        snprintf(de, sizeof(de), "ld de,%d", offset);
        delete_n(i, 8);
        insert_line_tagged(i, low, "ix_offset_word_load_direct");
        insert_line(i + 1, high);
        if (preserve_a)
            insert_line(i + 2, accumulator);
        if (preserve_de)
            insert_line(i + 2 + preserve_a, de);
        changed = 1;
    }
    return changed;
}

/* Reorder an IY-to-HL transfer around an IX-local word load:
 *
 *   push iy
 *   ld l,(ix-N) / ld h,(ix-(N-1))
 *   ex de,hl
 *   pop hl
 *
 * becomes:
 *
 *   push iy / pop hl
 *   ld e,(ix-N) / ld d,(ix-(N-1))
 *
 * Both forms finish with HL=IY and DE=the local word. None of these
 * instructions affects flags. This removes EX DE,HL (4T, one byte), and is
 * particularly hot in pointer-carried interpreter loop bound comparisons. */
static int pass_iy_restore_ix_word_direct_de(void)
{
    int i;
    int changed = 0;

    build_user_asm_mask();
    for (i = 0; i + 4 < nlines; i++) {
        int off;
        char low[32], high[32];

        if (!eq(i, "push iy") ||
            !peep_parse_ld_hl_ix_pair(i + 1, &off) ||
            !eq(i + 3, "ex de,hl") || !eq(i + 4, "pop hl") ||
            mask_range_is_user_asm(i, i + 4))
            continue;

        snprintf(low, sizeof(low), "ld e,(ix-%d)", off);
        snprintf(high, sizeof(high), "ld d,(ix-%d)", off - 1);
        replace1_tagged(i, "push iy", "iy_restore_ix_word_direct_de");
        replace1(i + 1, "pop hl");
        replace1(i + 2, low);
        replace1(i + 3, high);
        delete_n(i + 4, 1);
        changed = 1;
    }
    return changed;
}

static int pass_elim_redundant_iy_hl_copyback(void)
{
    int i;
    int changed = 0;

    for (i = 0; i + 4 < nlines; ++i) {
        char load[MAX_LINE];

        strip_peep_comment_copy(load, lines[i]);
        if (strncmp(load, "ld hl,", 6) == 0 &&
            eq(i + 1, "push hl") && eq(i + 2, "pop iy") &&
            strstr(lines[i + 1], "pointer_to_iy") == NULL &&
            !(i + 4 < nlines &&
              eq(i + 3, "push iy") && eq(i + 4, "pop hl")) &&
            peep_registers_dead_after(
                i + 2, PEEP_REG_H | PEEP_REG_L)) {
            char direct[MAX_LINE];

            snprintf(direct, sizeof(direct), "ld iy,%s", load + 6);
            replace1_tagged(i, direct, "direct_iy_load");
            delete_n(i + 1, 2);
            changed = 1;
            continue;
        }
        if (i + 4 < nlines &&
            eq(i, "push iy") && eq(i + 1, "pop hl") &&
            eq(i + 2, "inc hl") &&
            eq(i + 3, "push hl") && eq(i + 4, "pop iy") &&
            peep_registers_dead_after(
                i + 4, PEEP_REG_H | PEEP_REG_L)) {
            replace1_tagged(i, "inc iy", "direct_iy_increment");
            delete_n(i + 1, 4);
            changed = 1;
            continue;
        }
        if (eq(i, "push hl") && eq(i + 1, "pop iy") &&
            eq(i + 2, "push iy") && eq(i + 3, "pop hl")) {
            delete_n(i + 2, 2);
            changed = 1;
            continue;
        }
        if (eq(i, "push iy") && eq(i + 1, "pop hl") &&
            eq(i + 2, "push hl") && eq(i + 3, "pop iy")) {
            delete_n(i + 2, 2);
            changed = 1;
        }
    }
    return changed;
}

static int pass_elim_redundant_hl_de_stack_shuffle(void)
{
    int i;
    int changed = 0;

    for (i = 0; i + 4 < nlines; ++i) {
        if (!eq(i, "push hl") || !eq(i + 1, "push de") ||
            !eq(i + 2, "pop hl") || !eq(i + 3, "ex de,hl") ||
            !eq(i + 4, "pop hl"))
            continue;
        delete_n(i, 5);
        changed = 1;
        if (i > 0)
            --i;
    }
    return changed;
}

static int pass_ix_zero_store_before_hl_overwrite(void)
{
    int i;
    int changed = 0;

    for (i = 0; i + 4 < nlines; ++i) {
        int store_offset;
        int load_offset;
        char low[MAX_LINE];
        char high[MAX_LINE];

        if (!eq(i, "ld hl,0") ||
            !peep_parse_st_ix_pair(
                lines[i + 1], lines[i + 2], &store_offset) ||
            !peep_parse_ld_ix_pair(
                lines[i + 3], lines[i + 4], &load_offset))
            continue;
        snprintf(low, sizeof(low), "ld (ix%+d),0", store_offset);
        snprintf(high, sizeof(high), "ld (ix%+d),0", store_offset + 1);
        replace1_tagged(i, low, "ix_zero_store_before_hl_overwrite");
        replace1(i + 1, high);
        delete_n(i + 2, 1);
        changed = 1;
    }
    return changed;
}

static int pass_ix_const_store_when_hl_dead(void)
{
    int i, j;
    int count = 0;
    struct Store { int line, offset, value; };
    struct Store *stores = malloc((size_t)(nlines / 3 + 1) * sizeof(*stores));
    if (!stores) {
        fprintf(stderr, "out of memory\n");
        exit(1);
    }

    for (i = 0; i + 2 < nlines; ++i) {
        char immediate_text[64];
        int immediate;
        int store_offset;

        if (!parse_ld_hl_imm(
                lines[i], immediate_text, sizeof(immediate_text)) ||
            !parse_nonneg_int(immediate_text, &immediate) ||
            immediate > 65535 ||
            !peep_parse_st_ix_pair(
                lines[i + 1], lines[i + 2], &store_offset) ||
            !peep_values_dead_after(i + 2, PEEP_REG_HL, 0))
            continue;
        /* The immediate overwrites HL and the stores consume it
         * locally. No rewrite needs the incoming HL, so a single
         * liveness snapshot suffices even for consecutive triples. */
        stores[count].line = i;
        stores[count].offset = store_offset;
        stores[count++].value = immediate;
        i += 2;
    }
    for (j = count - 1; j >= 0; --j) {
        char low[MAX_LINE], high[MAX_LINE];
        int store_offset = stores[j].offset;
        int immediate = stores[j].value;
        i = stores[j].line;
        snprintf(low, sizeof(low), "ld (ix%+d),%d",
                 store_offset, immediate & 255);
        snprintf(high, sizeof(high), "ld (ix%+d),%d",
                 store_offset + 1, (immediate >> 8) & 255);
        replace1_tagged(i, low, "ix_const_store_hl_dead");
        replace1(i + 1, high);
        delete_n(i + 2, 1);
    }
    free(stores);
    return count != 0;
}

/* A compiler-private address spill cannot be changed by a C indirect
 * store. Keep HL as a byte-store cursor over that address, forwarding
 * reloads followed by constant increments when the cursor already covers
 * part of that displacement. INC HL preserves all flags. The search is
 * bounded, and all independent edits are collected before compacting lines
 * or invalidating the register liveness used for the high-byte loads. */
#define PEEP_ADDRESS_CURSOR_WINDOW 64

static int address_cursor_spill_dead_at_return(int start, int offset,
                                               const unsigned char *remove)
{
    int i;
    for (i = start; i < nlines && i < start + PEEP_ADDRESS_CURSOR_WINDOW; ++i) {
        const PeepLineInfo *info;
        if (remove[i])
            continue;
        if (user_asm_original[i])
            return 0;
        if (eq(i, "ret") ||
            (i + 2 < nlines && eq(i, "ld sp,ix") &&
             !user_asm_original[i + 1] && !user_asm_original[i + 2] &&
             eq(i + 1, "pop ix") && eq(i + 2, "ret")) ||
            (i + 1 < nlines && !user_asm_original[i + 1] &&
             eq(i, "pop ix") && eq(i + 1, "ret")))
            return 1;
        /* EX DE,HL has no memory effect even though the generic decoder
         * conservatively marks it unknown. */
        if (eq(i, "ex de,hl"))
            continue;
        info = peep_line_info(i);
        if (info->kind != PEEP_LINE_INSTRUCTION ||
            info->effects.unknown || info->effects.control_flow ||
            (info->effects.writes & PEEP_REG_IX) != 0 ||
            ((info->left.registers | info->right.registers) & PEEP_REG_IY) != 0 ||
            (info->left.kind == PEEP_OPERAND_FRAME && !info->left.frame_offset_valid) ||
            (info->right.kind == PEEP_OPERAND_FRAME && !info->right.frame_offset_valid) ||
            (info->left.frame_offset_valid &&
             (info->left.frame_offset == offset || info->left.frame_offset == offset + 1)) ||
            (info->right.frame_offset_valid &&
             (info->right.frame_offset == offset || info->right.frame_offset == offset + 1)))
            return 0;
    }
    return 0;
}

static int pass_reuse_spilled_hl_address(void)
{
    unsigned char *remove = peep_new_edit_mask();
    int i, changed = 0;

    for (i = 0; i + 2 < nlines; ++i) {
        int offset, j, displacement = 0, stores = 0;
        int limit = i + PEEP_ADDRESS_CURSOR_WINDOW;

        if (strstr(lines[i], ";@dcc.mir address-slot") == NULL ||
            user_asm_original[i] || user_asm_original[i + 1] ||
            !peep_parse_st_ix_pair(lines[i], lines[i + 1], &offset))
            continue;
        if (limit > nlines)
            limit = nlines;
        for (j = i + 2; j < limit;) {
            const PeepLineInfo *info = peep_line_info(j);
            int reload_offset;

            if (user_asm_original[j] || info->kind != PEEP_LINE_INSTRUCTION ||
                info->effects.unknown || info->effects.control_flow)
                break;
            if (j + 1 < limit && !user_asm_original[j + 1] &&
                parse_load_ix_pair(lines[j], lines[j + 1], &reload_offset) &&
                reload_offset == offset) {
                int end = j + 2;
                int target, k;
                while (end < limit && !user_asm_original[end] && eq(end, "inc hl"))
                    ++end;
                target = end - (j + 2);
                if (stores && displacement <= target) {
                    /* The original HL value is restored by the remaining
                     * INCs, so every subsequent use sees the same address. */
                    remove[j] = remove[j + 1] = 1;
                    for (k = 0; k < displacement; ++k)
                        remove[j + 2 + k] = 1;
                    changed = 1;
                }
                displacement = target;
                j = end;
                continue;
            }
            if (eq(j, "inc hl")) {
                ++displacement;
            } else if (info->opcode == PEEP_OPCODE_LD &&
                       info->left.kind == PEEP_OPERAND_INDIRECT &&
                       info->left.registers == PEEP_REG_HL) {
                ++stores;
            } else if (info->opcode == PEEP_OPCODE_LD &&
                       info->left.kind == PEEP_OPERAND_REGISTER &&
                       (info->left.registers & ~(PEEP_REG_DE | PEEP_REG_BC | PEEP_REG_A)) == 0 &&
                       info->right.frame_offset_valid &&
                       (info->right.registers & PEEP_REG_IX) != 0) {
                /* Byte stores need only E. Keep D when live at the store. */
                if (info->left.registers == PEEP_REG_D && j + 1 < limit &&
                    eq(j + 1, "ld (hl),e") &&
                    peep_registers_dead_after(j + 1, PEEP_REG_D)) {
                    remove[j] = 1;
                    changed = 1;
                }
            } else {
                break;
            }
            ++j;
        }
        if (stores >= 2 &&
            address_cursor_spill_dead_at_return(i + 2, offset, remove)) {
            remove[i] = remove[i + 1] = 1;
            changed = 1;
        }
    }
    if (changed)
        peep_delete_marked(remove);
    free(remove);
    return changed;
}

static int pass_narrow_indirect_byte_store(void)
{
    const unsigned flags =
        PEEP_FLAG_C | PEEP_FLAG_Z | PEEP_FLAG_S | PEEP_FLAG_PV;
    int i;
    int changed = 0;

    for (i = 0; i + 3 < nlines; ++i) {
        int prefix = 0;
        int transfer;

        if (i + 7 < nlines && eq(i, "ld a,l") &&
            eq(i + 1, "rlca") && eq(i + 2, "sbc a,a") &&
            eq(i + 3, "ld h,a"))
            prefix = 4;
        else if (eq(i, "ld h,0"))
            prefix = 1;
        transfer = i + prefix;
        if (transfer + 3 >= nlines ||
            !eq(transfer, "push hl") || !eq(transfer + 1, "pop de") ||
            !eq(transfer + 2, "pop hl") ||
            !eq(transfer + 3, "ld (hl),e") ||
            !peep_registers_dead_after(transfer + 3, PEEP_REG_D) ||
            (prefix == 4 &&
             (!peep_flags_dead_after(transfer + 3, flags) ||
              !peep_registers_dead_after(transfer + 3, PEEP_REG_A))))
            continue;
        replace1_tagged(i, "ld e,l", "narrow_indirect_byte_store");
        delete_n(i + 1, prefix + 1);
        changed = 1;
    }
    return changed;
}

static int pass_narrow_indirect_byte_store_after_exchange(void)
{
    const unsigned flags =
        PEEP_FLAG_C | PEEP_FLAG_Z | PEEP_FLAG_S | PEEP_FLAG_PV;
    int i;
    int changed = 0;

    for (i = 0; i + 2 < nlines; ++i) {
        unsigned pending_hl = PEEP_REG_H | PEEP_REG_L;
        int store = -1;
        int prefix = 0;
        int exchange;
        int j;

        if (i + 4 < nlines && eq(i, "ld a,l") &&
            eq(i + 1, "rlca") && eq(i + 2, "sbc a,a") &&
            eq(i + 3, "ld h,a"))
            prefix = 4;
        else if (eq(i, "ld h,0"))
            prefix = 1;
        exchange = i + prefix;
        if (exchange >= nlines || !eq(exchange, "ex de,hl"))
            continue;
        for (j = exchange + 1; j < nlines && j <= exchange + 6; ++j) {
            const PeepLineInfo *info;

            if (eq(j, "ld (hl),e")) {
                if (pending_hl == 0)
                    store = j;
                break;
            }
            info = peep_line_info(j);
            if (info->kind != PEEP_LINE_INSTRUCTION ||
                info->effects.unknown || info->effects.control_flow ||
                info->effects.flags_read != 0 ||
                (info->effects.reads & pending_hl) != 0 ||
                (info->effects.reads & PEEP_REG_DE) != 0 ||
                (info->effects.writes & PEEP_REG_DE) != 0)
                break;
            pending_hl &= ~info->effects.writes;
        }
        if (store < 0 ||
            (prefix == 4 &&
             (!peep_flags_dead_after(store, flags) ||
              !peep_registers_dead_after(store, PEEP_REG_A))) ||
            !peep_registers_dead_after(store, PEEP_REG_D))
            continue;
        replace1_tagged(
            i, "ld e,l", "narrow_indirect_byte_store_after_exchange");
        if (prefix > 0)
            delete_n(i + 1, prefix);
        changed = 1;
    }
    return changed;
}

static int pass_push_cached_bc_before_hl_overwrite(void)
{
    int i;
    int changed = 0;

    for (i = 0; i + 3 < nlines; ++i) {
        char next[MAX_LINE];
        int overwrite_offset;

        if (!eq(i, "ld l,c") || !eq(i + 1, "ld h,b") ||
            !eq(i + 2, "push hl"))
            continue;
        strip_peep_comment_copy(next, lines[i + 3]);
        if (strncmp(next, "ld hl,", 6) != 0 &&
            !(i + 4 < nlines &&
              peep_parse_ld_ix_pair(
                  lines[i + 3], lines[i + 4], &overwrite_offset)))
            continue;
        replace1_tagged(
            i, "push bc", "global_word_cache_load_push_cached_bc");
        delete_n(i + 1, 2);
        changed = 1;
    }
    return changed;
}

static int pass_push_iy_call_argument_direct(void)
{
    int i;
    int changed = 0;

    for (i = 0; i + 4 < nlines; ++i) {
        char call_line[MAX_LINE];
        int followed_by_call;

        if (!eq(i, "push iy") || !eq(i + 1, "pop hl") ||
            !eq(i + 2, "push hl"))
            continue;
        strip_peep_comment_copy(call_line, lines[i + 3]);
        followed_by_call = strncmp(call_line, "call ", 5) == 0;
        if (!followed_by_call && strncmp(call_line, "extrn ", 6) == 0) {
            strip_peep_comment_copy(call_line, lines[i + 4]);
            followed_by_call = strncmp(call_line, "call ", 5) == 0;
        }
        if (!followed_by_call &&
            !(eq(i + 3, "ld l,c") && eq(i + 4, "ld h,b")))
            continue;
        delete_n(i + 1, 2);
        changed = 1;
    }
    return changed;
}

/* Sieve's prime count is a word local incremented in the call-free hot scan
 * loop. Keep it in IY: this replaces indexed-memory increment/carry handling
 * with one INC IY. IY is callee-saved, so save it below the local frame and
 * restore it after copying the final count to HL for printf. */
static int pass_sieve_count_in_iy(void)
{
    int start, end, i;
    int alloc_end = -1, init = -1, increment = -1, final_load = -1;

    if (dcc_iy_claimed_in_file() ||
        !peep_in_function_range("_main:", &start, &end) ||
        peep_range_has_debug_annotations(start, end))
        return 0;
    for (i = start; i < end; ++i) {
        if (line_mentions_iy(lines[i]))
            return 0;
    }
    /* The _flags reference is the application guard; -1 means absent. */
    {
        int has_flags = 0;
        for (i = start; i < end; ++i)
            if (strstr(lines[i], "_flags")) { has_flags = 1; break; }
        if (!has_flags)
            return 0;
    }

    for (i = start; i + 2 < end; ++i) {
        if (eq(i, "dec sp") && eq(i + 1, "dec sp") &&
            eq(i + 2, "dec sp"))
            alloc_end = i + 3;
        if (eq(i, "ld (ix-2),0") && eq(i + 1, "ld (ix-1),0"))
            init = i;
        if (eq(i, "inc (ix-2)") && eq(i + 2, "inc (ix-1)")) {
            char jump[MAX_LINE], target[128];
            strip_peep_comment_copy(jump, lines[i + 1]);
            if ((!strncmp(jump, "jr nz,", 6) ||
                 !strncmp(jump, "jp nz,", 6)) &&
                jump_target_any(jump, target))
                increment = i;
        }
        if (eq(i, "ld l,(ix-2)") && eq(i + 1, "ld h,(ix-1)") &&
            eq(i + 2, "push hl"))
            final_load = i;
    }
    if (alloc_end < 0 || init < 0 || increment < 0 || final_load < 0 ||
        !(alloc_end <= init && init < increment && increment < final_load))
        return 0;

    replace1_tagged(final_load, "push iy", "sieve_count_iy");
    replace1(final_load + 1, "pop hl");
    replace1(final_load + 2, "pop iy");
    insert_line_tagged(final_load + 3, "push hl", "sieve_count_iy");

    replace1_tagged(increment, "inc iy", "sieve_count_iy");
    delete_n(increment + 1, 2);

    replace1_tagged(init, "ld iy,0", "sieve_count_iy");
    delete_n(init + 1, 1);

    insert_line_tagged(alloc_end, "push iy", "sieve_count_iy");
    return 1;
}

/* Promote an affine byte-store loop from base+index to an incrementing value.
 *
 * DCC's narrowed form for
 *     for (i=K; i<L; ++i) p[i] = (char)(base+i);
 * keeps p+i in BC, base in H, and i in E, but still executes ADD A,E on
 * every iteration.  When the loop exits directly through the function
 * epilogue, D is dead and can hold the terminal byte value instead:
 *
 *     E = base+K, D = base+L;  ... store E; ++E; while (E != D)
 *
 * This is valid modulo 256 (exactly the cast-to-char semantics), including
 * ranges which wrap.  The deliberately strict surrounding shape prevents
 * claiming unrelated hand-written loops or a live D value.
 */
static int pass_affine_byte_store_loop(void)
{
    int i, changed = 0;
    char label[128], back[160];

    for (i = 7; i + 9 < nlines; ++i) {
        int init, limit;
        if (!starts_label(lines[i]))
            continue;
        strcpy(label, lines[i]);
        strip_label_colon(label);
        if (sscanf(lines[i - 2], "ld e,%d", &init) != 1 ||
            !eq(i - 1, "ld h,a"))
            continue;
        if (!eq(i + 1, "ld a,h") || !eq(i + 2, "add a,e") ||
            !eq(i + 3, "ld (bc),a") || !eq(i + 4, "inc bc") ||
            !eq(i + 5, "inc e") || !eq(i + 6, "ld a,e") ||
            sscanf(lines[i + 7], "cp %d", &limit) != 1)
            continue;
        snprintf(back, sizeof(back), "jp c, %s", label);
        if (!eq(i + 8, back)) {
            snprintf(back, sizeof(back), "jp c,%s", label);
            if (!eq(i + 8, back))
                continue;
        }
        if (init < 0 || init > 255 || limit < 0 || limit > 255 ||
            init >= limit)
            continue;
        /* D must be dead at loop exit; accept only the canonical framed
         * epilogue emitted for this leaf shape, or the plain `ret` left
         * once the parameter-only frame has been removed. */
        if (!eq(i + 9, "ret") &&
            !(eq(i + 9, "ld sp,ix") && eq(i + 10, "pop ix") &&
              eq(i + 11, "ret")))
            continue;

        /* Rewrite back-to-front so the preheader indices remain stable. */
        replace1_tagged(i + 1, "ld a,e", "affine_byte_store_loop");
        replace1(i + 2, "ld (bc),a");
        replace1(i + 3, "inc bc");
        replace1(i + 4, "inc e");
        replace1(i + 5, "ld a,e");
        replace1_tagged(i + 6, "cp d", "affine_byte_store_loop");
        snprintf(back, sizeof(back), "jp nz, %s", label);
        replace1(i + 7, back);
        delete_n(i + 8, 1);

        /* A still holds base here and E holds the constant initial index.
         * Build start=base+init in H/E and terminal=start+(limit-init) in D. */
        replace1_tagged(i - 1, "add a,e", "affine_byte_store_loop");
        {
            char adddelta[40];
            snprintf(adddelta, sizeof(adddelta), "add a,%d", limit - init);
            insert_line_tagged(i, "ld e,h", "affine_byte_store_loop");
            insert_line_tagged(i, "ld d,a", "affine_byte_store_loop");
            insert_line_tagged(i, adddelta, "affine_byte_store_loop");
            insert_line_tagged(i, "ld h,a", "affine_byte_store_loop");
        }
        changed = 1;
        i += 10;
    }
    return changed;
}

/* Compare-loop counterpart of pass_affine_byte_store_loop.  The mismatch
 * exit already makes D scratch on every iteration, so D can hold the terminal
 * affine byte while E holds the evolving expected value. */
static int pass_affine_byte_compare_loop(void)
{
    int i, changed = 0;
    char label[128], back[160], cont[128], branch[160];

    for (i = 2; i + 14 < nlines; ++i) {
        int init, limit;
        int t;                  /* line of the mismatch exit's `ret` */
        const char *arg;
        char load_a[MAX_LINE], adddelta[40];
        if (!starts_label(lines[i]))
            continue;
        /* `ld e,N` directly precedes the H load, or precedes the
         * three-line SP-relative parameter load pass_elim_param_only_ix_frame
         * substitutes for `ld h,(ix+N)`; neither form touches E. */
        if (sscanf(lines[i - 2], "ld e,%d", &init) != 1 &&
            !(i >= 4 && sscanf(lines[i - 4], "ld e,%d", &init) == 1 &&
              strncmp(lines[i - 3], "ld hl,", 6) == 0 &&
              eq(i - 2, "add hl,sp")))
            continue;
        arg = strchr(lines[i - 1], ',');
        if (strncmp(lines[i - 1], "ld h,", 5) != 0 || arg == NULL)
            continue;
        strcpy(label, lines[i]);
        strip_label_colon(label);
        if (!eq(i + 1, "ld a,h") || !eq(i + 2, "add a,e") ||
            !eq(i + 3, "ld d,a") || !eq(i + 4, "ld a,(bc)") ||
            !eq(i + 5, "cp d") || !eq(i + 6, "inc bc") ||
            !jump_target_any(lines[i + 7], cont) ||
            strncmp(lines[i + 7], "jp z,", 5) != 0 ||
            !eq(i + 8, "ld hl,0"))
            continue;
        /* Framed epilogue, or the plain `ret` left once the parameter-only
         * frame has been removed. */
        if (eq(i + 9, "ret"))
            t = i + 9;
        else if (eq(i + 9, "ld sp,ix") && eq(i + 10, "pop ix") &&
                 eq(i + 11, "ret"))
            t = i + 11;
        else
            continue;
        if (t + 5 >= nlines ||
            !starts_label(lines[t + 1]) || !eq(t + 2, "inc e") ||
            !eq(t + 3, "ld a,e") ||
            sscanf(lines[t + 4], "cp %d", &limit) != 1)
            continue;
        {
            char actual_cont[128];
            strcpy(actual_cont, lines[t + 1]);
            strip_label_colon(actual_cont);
            if (strcmp(actual_cont, cont) != 0)
                continue;
        }
        snprintf(back, sizeof(back), "jp c, %s", label);
        if (!eq(t + 5, back)) {
            snprintf(back, sizeof(back), "jp c,%s", label);
            if (!eq(t + 5, back))
                continue;
        }
        if (init < 0 || init > 255 || limit < 0 || limit > 255 ||
            init >= limit)
            continue;

        replace1_tagged(t + 4, "cp d", "affine_byte_compare_loop");
        snprintf(branch, sizeof(branch), "jp nz, %s", label);
        replace1(t + 5, branch);
        replace1_tagged(i + 1, "ld a,(bc)", "affine_byte_compare_loop");
        replace1(i + 2, "cp e");
        replace1(i + 3, "inc bc");
        replace1(i + 4, lines[i + 7]);
        delete_n(i + 5, 3);

        snprintf(load_a, sizeof(load_a), "ld a,%s", arg + 1);
        replace1_tagged(i - 1, load_a, "affine_byte_compare_loop");
        snprintf(adddelta, sizeof(adddelta), "add a,%d", limit - init);
        insert_line_tagged(i, "ld e,h", "affine_byte_compare_loop");
        insert_line_tagged(i, "ld d,a", "affine_byte_compare_loop");
        insert_line_tagged(i, adddelta, "affine_byte_compare_loop");
        insert_line_tagged(i, "ld h,a", "affine_byte_compare_loop");
        insert_line_tagged(i, "add a,e", "affine_byte_compare_loop");
        changed = 1;
        i = t + 2;
    }
    return changed;
}

/* Store a returned 32-bit value through an IX-spilled pointer without
 * shuttling both result words through the stack.  BC is free at this shape:
 * preserve result-low there, load the destination into HL, then write BC/DE.
 */
static int pass_wide_result_store_through_ix_pointer(void)
{
    int i, changed = 0;

    for (i = 0; i + 12 < nlines; ++i) {
        if (!eq(i, "push de") || !eq(i + 1, "push hl") ||
            strncmp(lines[i + 2], "ld l,(ix", 8) != 0 ||
            strncmp(lines[i + 3], "ld h,(ix", 8) != 0 ||
            !eq(i + 4, "pop bc") || !eq(i + 5, "ld (hl),c") ||
            !eq(i + 6, "inc hl") || !eq(i + 7, "ld (hl),b") ||
            !eq(i + 8, "inc hl") || !eq(i + 9, "pop bc") ||
            !eq(i + 10, "ld (hl),c") || !eq(i + 11, "inc hl") ||
            !eq(i + 12, "ld (hl),b"))
            continue;

        replace1_tagged(i, "ld b,h", "wide_result_store_ix_ptr");
        replace1(i + 1, "ld c,l");
        /* i+2/i+3 remain the destination-pointer reload. */
        replace1(i + 4, "ld (hl),c");
        replace1(i + 5, "inc hl");
        replace1(i + 6, "ld (hl),b");
        replace1(i + 7, "inc hl");
        replace1(i + 8, "ld (hl),e");
        replace1(i + 9, "inc hl");
        replace1(i + 10, "ld (hl),d");
        delete_n(i + 11, 2);
        changed = 1;
        i += 10;
    }
    return changed;
}


/*
 * Fold a constant left shift emitted as repeated HL doublings:
 *
 *     ld hl,N
 *     add hl,hl
 *     ...
 *     add hl,hl
 *     push hl      ; or ex de,hl
 *
 * The folded load has the same 16-bit value.  Restrict the rewrite to the two
 * immediate successors DCC uses for argument/address setup, neither of which
 * consumes the carry/half-carry flags produced by ADD HL,HL.
 */
static int pass_const_hl_doubles(void)
{
    int i;
    int changed;

    changed = 0;
    for (i = 0; i + 2 < nlines; i++) {
        char imm_text[64];
        char line[64];
        int value;
        int count;
        unsigned int folded;

        if (!parse_ld_hl_imm(lines[i], imm_text, sizeof(imm_text)))
            continue;
        if (!parse_nonneg_int(imm_text, &value))
            continue;
        if (!eq(i + 1, "add hl,hl"))
            continue;

        folded = (unsigned int)value & 0xffffu;
        count = 0;
        while (i + 1 + count < nlines && eq(i + 1 + count, "add hl,hl")) {
            folded = (folded << 1) & 0xffffu;
            count++;
        }
        if (i + 1 + count >= nlines)
            continue;
        if (!eq(i + 1 + count, "push hl") && !eq(i + 1 + count, "ex de,hl"))
            continue;

        sprintf(line, "ld hl,%u", folded);
        replace1_tagged(i, line, "const_hl_doubles");
        delete_n(i + 1, count);
        changed = 1;
        if (i > 0)
            i--;
    }

    return changed;
}

/*
 * pass_fold_const_sub_via_stack:
 *
 * DCC's generic codegen for "expr - K" (K a compile-time integer literal)
 * round-trips through the evaluation stack even when K is small: push the
 * left operand, materialize K into HL, push it too, then pop both back out
 * in reverse order and subtract with SBC HL,DE. pass_global_ptr_word_predec_
 * load elsewhere in this file already recognizes one hardcoded instance of
 * this shape (an int* global's "ptr - 1", from popv()'s pointer-decrement
 * idiom) - this is the same seven-instruction idiom, generalized to any
 * preceding HL value and any constant K, wherever what follows doesn't need
 * SBC HL,DE's flags.
 *
 * Confirmed via tests/adaint.c's run() dispatch: every popv() call
 * decrementing G->stp by INTB hits this exact shape right after the field's
 * address is restored from cache (see pass_cache_global_word_field_reload
 * above) - 49 occurrences in one function, none of which
 * pass_global_ptr_word_predec_load can reach, since that pass requires a
 * bare "ld hl,(SYM)" start and a matching "ld (SYM),hl" store immediately
 * after, neither of which matches a cached field address restored into HL
 * mid-expression rather than a plain global symbol.
 *
 *     push hl              ld de,-K
 *     ld hl,K       ==>    add hl,de
 *     push hl
 *     pop de
 *     pop hl
 *     or a
 *     sbc hl,de
 *
 * ADD HL,DE and SBC HL,DE compute the same 16-bit result but set different
 * flags (ADD HL,DE leaves S/Z/P-V untouched; SBC HL,DE sets them from the
 * subtraction) - only safe when nothing downstream reads any flag SBC HL,DE
 * would have set, checked via the same peep_flags_dead_after machinery
 * pass_elim_zero_add_hl above relies on for its own, narrower ADD HL,DE
 * flag question.
 */
static int pass_fold_const_sub_via_stack(void)
{
    int i;
    int changed = 0;
    const unsigned all_flags = PEEP_FLAG_C | PEEP_FLAG_Z | PEEP_FLAG_S | PEEP_FLAG_PV;

    for (i = 0; i + 6 < nlines; i++) {
        char imm_text[64];
        char line[64];
        int value;

        if (!eq(i, "push hl"))
            continue;
        if (!parse_ld_hl_imm(lines[i + 1], imm_text, sizeof(imm_text)))
            continue;
        if (!parse_nonneg_int(imm_text, &value))
            continue;
        if (!eq(i + 2, "push hl"))
            continue;
        if (!eq(i + 3, "pop de"))
            continue;
        if (!eq(i + 4, "pop hl"))
            continue;
        if (!eq(i + 5, "or a"))
            continue;
        if (!eq(i + 6, "sbc hl,de"))
            continue;
        if (!peep_flags_dead_after(i + 6, all_flags))
            continue;

        if (value == 0)
            sprintf(line, "ld de,0");
        else
            sprintf(line, "ld de,-%d", value);
        replace1_tagged(i, line, "fold_const_sub_via_stack");
        replace1(i + 1, "add hl,de");
        delete_n(i + 2, 5);
        changed = 1;
        if (i > 0)
            i--;
    }

    return changed;
}

/*
 * pass_ix_frame_ptr_load:
 *
 * Collapse the indirect-via-IX idiom for loading a 16-bit local variable
 * (a pointer stored in the IX frame) into HL via push/pop/dec:
 *
 *   push ix
 *   pop hl
 *   [dec hl] × N        ; N >= 2: HL → IX-N (lo-byte address)
 *   ld e,(hl)           ; E = lo byte at IX-N
 *   inc hl              ; HL → IX-(N-1) (hi-byte address)
 *   ld d,(hl)           ; D = hi byte at IX-(N-1)
 *   ex de,hl            ; HL = 16-bit local pointer value
 *
 * Replaced with two instructions:
 *
 *   ld l,(ix-N)
 *   ld h,(ix-(N-1))
 *
 * Valid because the push/pop cancel on the stack, dec×N offsets HL from IX,
 * and the ld e/ld d/ex sequence is exactly what the IX-indexed loads do.
 * Requires N >= 2 so that both the lo byte (ix-N) and hi byte (ix-(N-1))
 * have strictly negative IX displacements (valid local-variable slots).
 */
static int pass_ix_frame_ptr_load(void)
{
    int i;
    int changed = 0;

    for (i = 0; i + 6 < nlines; i++) {
        int n_dec, j;
        char ld_l[64], ld_h[64];

        if (!eq(i,     "push ix")) continue;
        if (!eq(i + 1, "pop hl"))  continue;

        /* Count consecutive dec hl; require at least 2 */
        j = i + 2;
        n_dec = 0;
        while (j < nlines && eq(j, "dec hl") && n_dec < 7) {
            n_dec++;
            j++;
        }
        if (n_dec < 2) continue;

        /* Mandatory tail: ld e,(hl) / inc hl / ld d,(hl) / ex de,hl */
        if (!eq(j,     "ld e,(hl)")) continue;
        if (!eq(j + 1, "inc hl"))    continue;
        if (!eq(j + 2, "ld d,(hl)")) continue;
        if (!eq(j + 3, "ex de,hl"))  continue;

        /* Total lines consumed: 2 (push/pop) + n_dec + 4 */
        {
            int total = 2 + n_dec + 4;

            sprintf(ld_l, "ld l,(ix-%d)", n_dec);
            sprintf(ld_h, "ld h,(ix-%d)", n_dec - 1);

            delete_n(i, total);
            insert_line_tagged(i, ld_l, "ix_frame_ptr");
            insert_line(i + 1, ld_h);

            changed = 1;
        }
    }

    return changed;
}

/*
 * pass_deref_byte_cmp:
 *
 * After pass_ix_frame_ptr_load simplifies the pointer load, recognise and
 * collapse the pattern of dereferencing a byte through a local pointer and
 * comparing that byte (zero-extended to 16 bits) against another IX local:
 *
 *   ld l,(ix-N)              ; pointer lo  (N >= 2)
 *   ld h,(ix-M)              ; pointer hi  (M == N-1)
 *   ld l,(hl)                ; L = *ptr  (byte dereference)
 *   ld h,0                   ; H = 0     (zero-extend to 16-bit)
 *   push hl
 *   ld l,(ix+P) or (ix-P)    ; L = compare value
 *   ld h,0
 *   ex de,hl                 ; DE = compare value
 *   pop hl                   ; HL = *ptr
 *   or a
 *   sbc hl,de                ; HL = *ptr - cmp
 *   jp z/nz, LABEL
 *
 * Replaced with (6 instructions):
 *
 *   ld l,(ix-N)
 *   ld h,(ix-M)              ; HL = ptr
 *   ld a,(hl)                ; A = *ptr
 *   ld l,(ix+P) or (ix-P)    ; L = compare value
 *   cp l                     ; Z set iff A == L  (same as sbc hl,de for z/nz)
 *   jp z/nz, LABEL
 *
 * Safe for z/nz conditions: sbc hl,de with HL=(0,A) and DE=(0,L) sets Z
 * iff A==L, which is exactly what "cp l" tests.
 */

/*
 * pass_ix_frame_ptr_load_deadd:
 *
 * Collapse the generic IX+constant local load form used for wider negative
 * frame offsets into direct indexed byte loads:
 *
 *   push ix
 *   pop hl
 *   ld de,-12
 *   add hl,de
 *   ld e,(hl)
 *   inc hl
 *   ld d,(hl)
 *   ex de,hl
 *
 * to:
 *
 *   ld l,(ix-12)
 *   ld h,(ix-11)
 */
static int pass_ix_frame_ptr_load_deadd(void)
{
    int i;
    int changed;

    changed = 0;
    for (i = 0; i + 7 < nlines; i++) {
        int off;
        char ld_l[64];
        char ld_h[64];

        if (!eq(i,     "push ix")) continue;
        if (!eq(i + 1, "pop hl")) continue;
        if (!peep_parse_ld_de_signed(lines[i + 2], &off)) continue;
        if (!eq(i + 3, "add hl,de")) continue;
        if (!eq(i + 4, "ld e,(hl)")) continue;
        if (!eq(i + 5, "inc hl")) continue;
        if (!eq(i + 6, "ld d,(hl)")) continue;
        if (!eq(i + 7, "ex de,hl")) continue;

        if (off < -128 || off + 1 > 127)
            continue;

        sprintf(ld_l, "ld l,(ix%+d)", off);
        sprintf(ld_h, "ld h,(ix%+d)", off + 1);
        delete_n(i, 8);
        insert_line_tagged(i, ld_l, "ix_frame_ptr_deadd");
        insert_line(i + 1, ld_h);
        changed = 1;
        if (i > 0)
            i--;
    }

    return changed;
}

static int hoistbc_parse_ld_l_ix_off(const char *s, int *off)
{
    char buf[MAX_LINE];
    char *semi;
    int n;
    const char *p;
    int sign;
    int v;

    strncpy(buf, s, sizeof(buf) - 1);
    buf[sizeof(buf) - 1] = 0;
    semi = strchr(buf, ';');
    if (semi) *semi = 0;
    n = (int)strlen(buf);
    while (n > 0 && (buf[n - 1] == ' ' || buf[n - 1] == '\t'))
        buf[--n] = 0;

    if (strncmp(buf, "ld l,(ix", 8) != 0)
        return 0;
    p = buf + 8;
    if (*p == '+') { sign = 1; p++; }
    else if (*p == '-') { sign = -1; p++; }
    else return 0;
    if (*p < '0' || *p > '9') return 0;
    v = 0;
    while (*p >= '0' && *p <= '9')
        v = v * 10 + (*p++ - '0');
    if (strcmp(p, ")") != 0) return 0;
    *off = sign * v;
    return 1;
}

/* Conservative check: does this line reference register `lo`, `hi`, or
 * the `pair` register pair (e.g. "b"/"c"/"bc") in any way? Guards a pass's
 * exclusive claim on a register pair for the whole loop body. A false
 * positive just declines the optimization; a false negative could
 * silently corrupt a live value, so this errs deliberately broad - every
 * Z80 mnemonic that touches a register pair implicitly (the block/repeat
 * instructions all use BC as a counter and DE/HL as pointers) is
 * included, not just explicit register-name operands. */




/*
 * pass_hoist_index_ptr_to_bc:
 *
 * Hoists a loop-invariant pointer parameter/local used as an array/pointer
 * index base into BC for the duration of a straight-line for-loop body,
 * eliminating a redundant frame reload every iteration:
 *
 *   LABEL:
 *     ld l,(ix+P)
 *     ld h,(ix+P+1)
 *     ...
 *     jp COND, LABEL          (closing branch, no internal label)
 *
 * becomes:
 *
 *     ld c,(ix+P)
 *     ld b,(ix+P+1)
 *   LABEL:
 *     ld l,c
 *     ld h,b
 *     ...
 *     jp COND, LABEL
 *
 * Declines (never misapplies) unless, across the WHOLE loop body:
 *   - every reference to offset P or P+1 is exactly one of the two lines
 *     above (so the frame slot is never written, and never read any other
 *     way this pass doesn't already account for);
 *   - B, C, and BC are never referenced by anything else (so hoisting the
 *     pointer into BC can't clobber or be clobbered by anything else the
 *     loop does); and
 *   - every call in the body is on a small whitelist (__mods, __divs -
 *     documented to preserve BC).
 *
 * No write-back is needed: the transform only ever READS (ix+P)/(ix+P+1),
 * so the original frame slot is untouched and still correct for any use
 * after the loop - including an early-return/if-guarded exit inside the
 * loop body, as long as loop_body_internal_labels_safe proves every
 * internal label the loop contains is only ever reached from within the
 * loop itself (see that function's own comment for why this check exists
 * and what it protects against).
 */
static int pass_hoist_index_ptr_to_bc(void)
{
    int i, k;
    int changed;
    char label[128];
    char tgt[128];
    int loop_end;
    int off;
    char pat_l[40];
    char pat_h[40];
    char probe_p[40];
    char probe_p1[40];
    int ok;
    int found_pair;
    char prime_c[40];
    char prime_b[40];

    changed = 0;

    for (i = 0; i < nlines; ++i) {
        if (!starts_label(lines[i]))
            continue;

        strcpy(label, lines[i]);
        strip_label_colon(label);

        /* Find this loop's own closing branch back to LABEL - the LAST
         * line in the function that jumps back to it, not the first: an
         * if/else that both continue the same loop compiles to two
         * separate backward jumps (e.g. "jp nz, LABEL" then, a couple of
         * lines later, an unconditional "jp LABEL"), and stopping at the
         * first one would silently exclude the rest of the loop's own body
         * from every check below. An internal label (an if/early-return
         * inside the loop body, e.g. tests/tbig.c's check_record) is fine
         * PROVIDED loop_body_internal_labels_safe proves every such label
         * is only ever targeted from within this same range - never a
         * re-entry point some unrelated code elsewhere in the function
         * jumps into. An earlier, unconditional version of this relaxation
         * (ignoring every internal label outright) skipped that proof and
         * let the scan run past what was actually a single loop's own body
         * into unrelated code reusing the same frame offset for a
         * different, non-overlapping-scope variable, corrupting
         * tests/cint.c and tests/fint.c; this reachability check is what
         * makes the relaxed scan safe. Bounded by the next function's own
         * "public NAME" so a candidate that never loops back can't run
         * past this function's own code. */
        loop_end = find_last_loop_back(i + 1, label, 0);
        if (loop_end < 0)
            continue;
        if (!loop_body_internal_labels_safe(i + 1, loop_end))
            continue;

        /* Pick a candidate offset P from the first "ld l,(ix+P)" / "ld
         * h,(ix+P+1)" consecutive pair found in the body. */
        off = 0;
        found_pair = 0;
        for (k = i + 1; k < loop_end - 1 && !found_pair; ++k) {
            char exp_h[40];
            if (!hoistbc_parse_ld_l_ix_off(lines[k], &off))
                continue;
            sprintf(exp_h, "ld h,(ix%+d)", off + 1);
            if (eq(k + 1, exp_h))
                found_pair = 1;
        }
        if (!found_pair)
            continue;

        sprintf(pat_l, "ld l,(ix%+d)", off);
        sprintf(pat_h, "ld h,(ix%+d)", off + 1);
        sprintf(probe_p, "(ix%+d)", off);
        sprintf(probe_p1, "(ix%+d)", off + 1);

        ok = 1;
        for (k = i + 1; k < loop_end && ok; ++k) {
            if (strncmp(lines[k], "call ", 5) == 0) {
                if (!eq(k, "call __mods") && !eq(k, "call __divs")) { ok = 0; break; }
                continue;
            }
            if (eq(k, pat_l) || eq(k, pat_h))
                continue;
            if (strstr(lines[k], probe_p) != NULL || strstr(lines[k], probe_p1) != NULL) { ok = 0; break; }
            /* EXX replaces BC implicitly; a reload in the alternate bank
             * cannot use the BC primed before the loop. */
            if (line_touches_bc(lines[k]) || line_clobbers_bc(lines[k])) { ok = 0; break; }
        }
        if (!ok)
            continue;

        /* Only pay for whole-function checks after the loop itself
         * has a usable pair and passes the local clobber checks. */
        /* The priming "ld c,(ix+P) / ld b,(ix+P+1)" is inserted textually
         * immediately before LABEL, so LABEL's only fall-through
         * predecessor becomes the priming itself: any path that falls into
         * the header necessarily executes the priming first. The one way to
         * reach the header WITHOUT passing through the priming is a jump
         * whose target is LABEL and that originates OUTSIDE this loop's own
         * body - it lands on the header AFTER the priming and bypasses it,
         * leaving BC uninitialised so the rewritten "ld l,c / ld h,b" reads
         * garbage. (A back-edge from within the body is fine: the priming
         * already ran on first entry and BC is loop-invariant across the
         * body, which the guards below enforce.) Decline if any such
         * external branch to the header exists.
         *
         * Without this, tests/thoistbc.c - two while-loops sharing the frame
         * variable "head" - was silently miscompiled: the second loop's
         * header is reached by branches from the first loop, so the priming
         * placed before it never ran. Note it is the HEADER label that must
         * have no external entry; an external branch to a DIFFERENT label
         * stacked ABOVE the priming (e.g. tests/tautolcs.c, where an outer
         * "jp z, Lx" lands on a label sitting above the inserted priming and
         * still flows through it) stays correct and must remain optimised. */
        {
            int func_start, func_end;
            int external_entry = 0;
            /* _any, not the public-only find_function_bounds: this pass runs
             * on every loop, including ones in file-scope static functions,
             * whose bodies emit no "public NAME" line. With the public-only
             * bounds, func_end of a static function overshoots past any
             * following static function(s) to the next public label, so the
             * backward scan below would start inside a LATER function and
             * answer the ownership question for the wrong body. */
            find_function_bounds_any(i, &func_start, &func_end);
            /* The loop-body scan below cannot see a whole-function or
             * earlier-loop BC candidate primed elsewhere in this function.
             * Check through the shared ownership guard so both IX-based
             * local/parameter primes and marker-tagged global primes are
             * covered, along with BC claims made by an earlier peephole
             * iteration. The priming this pass inserts sits before the loop
             * header and stays live to the end of the function, so the span
             * asked about is the whole function body. */
            if (bc_regalloc_claimed_in_range(func_start, func_end))
                continue;
            for (k = func_start; k < func_end; ++k) {
                if (jump_target_any(lines[k], tgt) && strcmp(tgt, label) == 0) {
                    if (k <= i || k > loop_end) { external_entry = 1; break; }
                }
            }
            if (external_entry)
                continue;

            /* The body scan below proves the loop itself leaves BC alone,
             * and an ordinary BC write outside it is harmless: the priming
             * runs again on every entry. What it cannot see is another
             * pass's reservation that keeps a value in BC ACROSS this loop
             * - pass_byte_loop_var_to_reg_c holding an enclosing loop's
             * counter in C, say - which the priming would overwrite. Those
             * reservations are peep-tagged, and the claim guard above only
             * knows dcc's own priming, so decline when any tagged line
             * outside the loop mentions BC (clang-oracle-fuzz seed 4000205,
             * where the outer counter became the pointer's low byte and the
             * loop never ended). */
            for (k = func_start; k < func_end && !external_entry; ++k) {
                if (k > i && k <= loop_end)
                    continue;
                if (strstr(lines[k], "; peep:") != NULL &&
                    (line_touches_bc(lines[k]) || line_clobbers_bc(lines[k])))
                    external_entry = 1;
            }
            if (external_entry)
                continue;
        }

        /* A store through a pointer may write the slot once the function
         * has taken a frame address: `((unsigned char *)&k)[0] = k >> 3;`
         * in a loop otherwise kept reading k's first value from BC. */
        {
            int func_start, func_end;

            find_function_bounds_any(i, &func_start, &func_end);
            if (range_may_store_through_pointer(i + 1, loop_end) &&
                range_takes_frame_address(func_start, func_end))
                continue;
        }

        for (k = i + 1; k < loop_end; ++k) {
            if (eq(k, pat_l)) { replace1_tagged(k, "ld l,c", "hoist_index_ptr_to_bc"); continue; }
            if (eq(k, pat_h)) { replace1_tagged(k, "ld h,b", "hoist_index_ptr_to_bc"); continue; }
        }

        sprintf(prime_c, "ld c,(ix%+d)", off);
        sprintf(prime_b, "ld b,(ix%+d)", off + 1);
        insert_line_tagged(i, prime_b, "hoist_index_ptr_to_bc");
        insert_line_tagged(i, prime_c, "hoist_index_ptr_to_bc");

        changed = 1;
    }

    return changed;
}

static int zero_cond_jump_target_any(const char *s, char *out)
{
    char tmp[MAX_LINE];

    strip_peep_comment_copy(tmp, s);
    if (strncmp(tmp, "jp z,", 5) != 0 &&
        strncmp(tmp, "jp nz,", 6) != 0 &&
        strncmp(tmp, "jr z,", 5) != 0 &&
        strncmp(tmp, "jr nz,", 6) != 0)
        return 0;
    return jump_target_any(tmp, out);
}

/* True iff "a" or "af" appears as a whole token anywhere in `s` (comment
 * stripped first). Used only by a_dead_or_overwritten_from's conservative
 * liveness proof below - unlike line_touches_reg_pair's b/c/d/e callers,
 * there is no flag-condition mnemonic spelled "a" to special-case. */

static int is_uncond_jr(const char *s)
{
    const char *p;

    if (strncmp(s, "jr ", 3) != 0)
        return 0;
    p = s + 3;
    while (*p) {
        if (*p == ',')
            return 0;
        p++;
    }
    return 1;
}

/* Trace forward from `start`, following only unconditional control flow
 * (label fall-through, unconditional jp/jr), for up to a bounded number of
 * hops: true iff A is provably overwritten by a fresh "ld a,X" - so nothing
 * later on this path can observe whatever this pass just left in A - or
 * execution reaches the function's own epilogue ("ld sp,ix") with A never
 * referenced at all. A conditional jump (ambiguous which way execution
 * goes), a call (could return a value in A), or running out of hops without
 * resolving either way is treated as unprovable - a decline, not a
 * misapplication. Modelled directly on escape_path_reaches_epilogue_safely
 * above, checking A-liveness instead of a frame-offset pattern. */
static int a_dead_or_overwritten_from(int start, int func_end)
{
    int pos;
    int hops;
    char tmp[MAX_LINE];
    char tgt[128];

    pos = start;
    for (hops = 0; hops < 60; ++hops) {
        if (pos < 0 || pos >= func_end)
            return 0;
        if (eq(pos, "ld sp,ix"))
            return 1;
        strip_peep_comment_copy(tmp, lines[pos]);
        if (strncmp(tmp, "ld a,", 5) == 0)
            return 1;
        if (line_touches_a(lines[pos]))
            return 0;
        if (starts_label(lines[pos])) { ++pos; continue; }
        if (strncmp(lines[pos], "call ", 5) == 0)
            return 0;
        if (jump_target_any(lines[pos], tgt)) {
            if (!is_uncond_jp(lines[pos]) && !is_uncond_jr(lines[pos]))
                return 0;  /* a conditional jump - which way is ambiguous */
            pos = find_label_line_in_range(tgt, 0, func_end);
            continue;
        }
        ++pos;
    }
    return 0;
}

/* A full HL overwrite is harmless to an H-resident loop invariant when the
 * very next instruction unconditionally exits this loop. The target must be
 * resolved and lie outside [loop_start, loop_end]; ambiguous or conditional
 * control flow declines. */
static int hl_overwrite_exits_loop(int line, int loop_start, int loop_end)
{
    char clean[MAX_LINE];
    char target[128];
    int target_line;

    strip_peep_comment_copy(clean, lines[line]);
    if (strncmp(clean, "ld hl,", 6) != 0 || line + 1 >= nlines)
        return 0;
    if (!is_uncond_jp(lines[line + 1]) && !is_uncond_jr(lines[line + 1]))
        return 0;
    if (!jump_target_any(lines[line + 1], target))
        return 0;
    target_line = find_label_line_in_range(target, 0, nlines);
    return target_line >= 0 &&
           (target_line < loop_start || target_line > loop_end);
}


/*
 * pass_walk_row_cached_float_index:
 *
 * A float 2D array indexed as ROW[k] inside a k-loop, where ROW is itself a
 * loop-invariant row-base pointer already cached in a frame slot (by the
 * compiler's own row-invariant-2D-read hoist) - tests/mm.c's matmult()/
 * fmatmult(): A[i][k] inside the k-loop, with A[i]'s row address cached once
 * per (i,j) pair - still recomputes the element address from that cached
 * row base plus k*4 (the float stride) from scratch every iteration:
 *
 *   ld l,(ix-R)
 *   ld h,(ix-R-1)
 *   push hl
 *   ld l,(ix-K)
 *   ld h,0
 *   add hl,hl
 *   add hl,hl
 *   ex de,hl
 *   pop hl
 *   add hl,de          ; hl = row_base + k*4
 *   ld e,(hl)           ; 4-byte float read follows...
 *   inc hl
 *   ld d,(hl)
 *   inc hl
 *   ld a,(hl)
 *   inc hl
 *   ld h,(hl)
 *   ld l,a
 *   ex de,hl
 *   push de
 *   push hl             ; ...packed as a stack argument for a call
 *
 * IY is primed once, before the loop, to exactly this element's address and
 * then walks forward by the float stride (4) every iteration instead of
 * rebuilding the address from the cached row base and k from scratch.
 * Incoming IY is stack-saved before the single-entry loop and restored on
 * its only exit:
 *
 *   push iy              ; copy the walking pointer into hl for the read
 *   pop hl
 *   ld e,(hl)             ; unchanged 4-byte read
 *   ...
 *   ld l,a
 *   ex de,hl
 *   push de
 *   push hl
 *   ld de,4               ; borrowed here: de is dead from just after this
 *   add iy,de              ; "push hl" until the next statement's own fresh
 *                           ; "ld d,.." write (verified below)
 *
 * Unlike a direct memory read, IY's own indexed addressing mode carries a
 * real per-access tax (19T vs 7T for the same read through HL) that would
 * eat the whole saving if the 4-byte float read were done directly through
 * IY - so IY only ever holds the address; the read itself still goes
 * through HL, via a one-instruction-pair copy ("push iy"/"pop hl") that is
 * far cheaper than rebuilding the address from the row base and k.
 *
 * Every precondition is verified from the generated text, not assumed:
 *   - exactly one occurrence of the full address+read+pack shape above
 *     (more than one, or none, declines outright);
 *   - the row-base frame slot (ix-R)/(ix-R-1) is referenced nowhere else in
 *     the loop body (so it truly is loop-invariant, matching what the
 *     upstream row-invariant-2D-read hoist already proved when it created
 *     that slot - reverified here rather than trusted);
 *   - the counter's own frame slot (ix-K) is incremented by exactly one
 *     "inc (ix-K)" per iteration, matching this loop's own k++;
 *   - immediately after the argument-packing "push hl", D and E are free
 *     until the very next fresh "ld d,X" write, with no read of the stale
 *     value in between (verified by a bounded forward scan) - that gap is
 *     where the once-per-iteration "+4" borrows DE without needing its own
 *     push/pop.
 * Declining (0) is always safe: the loop keeps recomputing the address the
 * ordinary way.
 */
static int pass_walk_row_cached_float_index(void)
{
    int i, k;
    int changed;
    char label[128];
    int loop_end;
    int match_k;
    int row_off;
    int k_off;
    int match_count;
    int row_ok;
    int inc_count;
    int de_gap;
    int init_off, init_val;
    int found_init;
    int scan_limit;

    changed = 0;
    if (dcc_iy_claimed_in_file())
        return 0;

    for (i = 0; i < nlines; ++i) {
        if (!starts_label(lines[i]))
            continue;

        strcpy(label, lines[i]);
        strip_label_colon(label);

        loop_end = find_last_loop_back(i + 1, label, 1);
        if (loop_end < i + 22)
            continue;
        if (!loop_body_internal_labels_safe(i + 1, loop_end))
            continue;
        if (!iy_loop_borrow_safe(i, loop_end, label, NULL))
            continue;

        /* IY is a single register: a call anywhere in this loop's body to
         * another function defined in this same file, which might itself
         * have a loop promoted to IY by this same pass, would silently
         * clobber this loop's live walking pointer across the call - the
         * exact hazard scan_local_func_labels/is_local_func_label exist to
         * catch. An RTL call (e.g. __fmaf) is fine because reviewed DCCRTL
         * paths preserve IY. */
        {
            int call_ok = 1;
            for (k = i + 1; k < loop_end && call_ok; ++k) {
                char callee[128];
                const char *p;
                if (strncmp(lines[k], "call ", 5) != 0)
                    continue;
                strip_peep_comment_copy(callee, lines[k]);
                p = callee + 5;
                while (*p == ' ' || *p == '\t')
                    p++;
                if (is_local_func_label(p))
                    call_ok = 0;
            }
            if (!call_ok)
                continue;
        }

        match_k = -1;
        match_count = 0;
        row_off = 0;
        k_off = 0;
        for (k = i + 1; k + 20 < loop_end; ++k) {
            int r, kc;
            char exp_h[40];

            if (!stride_parse_ld_r_ix_neg(lines[k], 'l', &r))
                continue;
            sprintf(exp_h, "ld h,(ix-%d)", r - 1);
            if (!eq(k + 1, exp_h))
                continue;
            if (!eq(k + 2, "push hl"))
                continue;
            if (!stride_parse_ld_r_ix_neg(lines[k + 3], 'l', &kc))
                continue;
            if (!eq(k + 4, "ld h,0")) continue;
            if (!eq(k + 5, "add hl,hl")) continue;
            if (!eq(k + 6, "add hl,hl")) continue;
            if (!eq(k + 7, "ex de,hl")) continue;
            if (!eq(k + 8, "pop hl")) continue;
            if (!eq(k + 9, "add hl,de")) continue;
            if (!eq(k + 10, "ld e,(hl)")) continue;
            if (!eq(k + 11, "inc hl")) continue;
            if (!eq(k + 12, "ld d,(hl)")) continue;
            if (!eq(k + 13, "inc hl")) continue;
            if (!eq(k + 14, "ld a,(hl)")) continue;
            if (!eq(k + 15, "inc hl")) continue;
            if (!eq(k + 16, "ld h,(hl)")) continue;
            if (!eq(k + 17, "ld l,a")) continue;
            if (!eq(k + 18, "ex de,hl")) continue;
            if (!eq(k + 19, "push de")) continue;
            if (!eq(k + 20, "push hl")) continue;

            if (match_count == 0) {
                match_k = k;
                row_off = r;
                k_off = kc;
            }
            match_count++;
        }
        if (match_count != 1)
            continue;

        row_ok = 1;
        {
            char pat_row_lo[40], pat_row_hi[40];
            sprintf(pat_row_lo, "(ix-%d)", row_off);
            sprintf(pat_row_hi, "(ix-%d)", row_off - 1);
            for (k = i + 1; k < loop_end && row_ok; ++k) {
                if (k == match_k || k == match_k + 1)
                    continue;
                if (strstr(lines[k], pat_row_lo) != NULL ||
                    strstr(lines[k], pat_row_hi) != NULL)
                    row_ok = 0;
            }
        }
        if (!row_ok)
            continue;

        inc_count = 0;
        {
            char pat_inc[40];
            sprintf(pat_inc, "inc (ix-%d)", k_off);
            for (k = i + 1; k < loop_end; ++k)
                if (eq(k, pat_inc))
                    inc_count++;
        }
        if (inc_count != 1)
            continue;

        de_gap = -1;
        for (k = match_k + 21; k < loop_end; ++k) {
            char tmp[MAX_LINE];
            strip_peep_comment_copy(tmp, lines[k]);
            if (strncmp(tmp, "ld d,", 5) == 0) {
                de_gap = k;
                break;
            }
            if (line_touches_de(lines[k]))
                break;
        }
        if (de_gap < 0)
            continue;

        /* Unlike pass_byte_for_counter_to_reg_e's own backward scan for the
         * same shape of line (bounded to 8 lines back, since that pass's
         * loops are typically entered directly), this loop's counter init
         * sits right after the ENCLOSING loop's own label, with the row-
         * base and other per-outer-iteration address setup in between
         * (tests/mm.c: ~38 lines from k's own "ld (ix-K),0" to the k-loop's
         * label) - so this scan is bounded much further back, relying on
         * the starts_label() stop below as the real, correct boundary (an
         * intervening label means the init is not simply upstream in the
         * same basic block, which is unprovable here and correctly
         * declines) rather than an arbitrary nearby distance. */
        found_init = 0;
        init_val = 0;
        scan_limit = i - 200;
        if (scan_limit < 0) scan_limit = 0;
        for (k = i - 1; k >= scan_limit; --k) {
            if (starts_label(lines[k]))
                break;
            if (peep_parse_ld_ix_byte_imm(lines[k], &init_off, &init_val) &&
                init_off == -k_off) {
                found_init = 1;
                break;
            }
        }
        if (!found_init)
            continue;

        /* Commit back-to-front (highest index first) so earlier indices
         * stay valid for later edits: restore, de_gap, match_k, then i. */
        insert_line_tagged(loop_end + 1, "pop iy",
                           "walk_row_cached_float_index_abi");
        insert_line_tagged(de_gap, "ld de,4", "walk_row_cached_float_index");
        insert_line_tagged(de_gap + 1, "add iy,de", "walk_row_cached_float_index");

        delete_n(match_k, 10);
        insert_line_tagged(match_k, "push iy", "walk_row_cached_float_index");
        insert_line_tagged(match_k + 1, "pop hl", "walk_row_cached_float_index");

        /* insert_line_tagged(i, ...) always pushes whatever is currently at
         * i - including an earlier insertion made at this same i - one
         * further down, so building up a multi-line block in the desired
         * execution order means inserting the LAST line first and working
         * backward. */
        {
            char ld_row_lo[40], ld_row_hi[40];
            sprintf(ld_row_lo, "ld l,(ix-%d)", row_off);
            sprintf(ld_row_hi, "ld h,(ix-%d)", row_off - 1);
            insert_line_tagged(i, "pop iy", "walk_row_cached_float_index");
            insert_line_tagged(i, "push hl", "walk_row_cached_float_index");
            if (init_val > 0) {
                char ld_de_off[40];
                sprintf(ld_de_off, "ld de,%d", init_val * 4);
                insert_line_tagged(i, "add hl,de", "walk_row_cached_float_index");
                insert_line_tagged(i, ld_de_off, "walk_row_cached_float_index");
            }
            insert_line_tagged(i, ld_row_hi, "walk_row_cached_float_index");
            insert_line_tagged(i, ld_row_lo, "walk_row_cached_float_index");
            insert_line_tagged(i, "push iy",
                               "walk_row_cached_float_index_abi");
        }

        changed = 1;
    }

    return changed;
}





/*
 * pass_a_tracks_ix_byte:
 *
 * When A is loaded from (ix+N) and the value at (ix+N) is not modified
 * before a subsequent load of the same offset into another register, replace
 * the second load with a faster register-to-register copy.
 *
 *   ld a,(ix-3)          ; A = (ix-3)  [19 T-states, 3 bytes]
 *   cp 9                 ; A unchanged
 *   jp nc, L216          ; A unchanged
 *   ld hl,_g_board       ; A unchanged
 *   ld e,(ix-3)          ; redundant memory read → ld e,a  [4 T-states, 1 byte]
 *
 * Tracking resets at labels, calls, ret, any A-writing instruction, and any
 * store of another value to the tracked (ix+N) offset. Indirect/absolute writes
 * can alias the frame slot; stores of A preserve equality even when they alias.
 * Modifying IX changes which slot the offset denotes.
 */
static int pass_a_tracks_ix_byte(void)
{
    int i, changed = 0;
    int a_valid = 0;
    int a_off = 0;
    char tmp[MAX_LINE];
    struct FrameStoreFacts facts;

    find_frame_store_facts(0, &facts);
    for (i = 0; i < nlines; i++) {
        if (starts_label(lines[i])) {
            a_valid = 0;
            if (lines[i][0] != 'L')
                find_frame_store_facts(i, &facts);
            continue;
        }

        strip_peep_comment_copy(tmp, lines[i]);

        if (a_valid) {
            const PeepLineInfo *info = peep_line_info(i);
            /* A byte store of A preserves equality even if it aliases the
             * tracked slot. Other writes must invalidate the cached byte. */
            int stores_a = info != NULL && info->opcode == PEEP_OPCODE_LD &&
                           info->right.kind == PEEP_OPERAND_REGISTER &&
                           info->right.registers == PEEP_REG_A;
            if (info == NULL || info->effects.unknown ||
                (info->effects.writes & PEEP_REG_IX) != 0 ||
                (!stores_a && (info->effects.memory_written &
                 (PEEP_MEM_INDIRECT | PEEP_MEM_GLOBAL | PEEP_MEM_OPAQUE)) != 0) ||
                ((info->effects.memory_written & PEEP_MEM_FRAME) != 0 &&
                 (!info->left.frame_offset_valid ||
                  info->left.frame_offset == a_off)))
                a_valid = 0;
        }

        if (strncmp(tmp, "call ", 5) == 0 || strcmp(tmp, "ret") == 0) {
            a_valid = 0;
            continue;
        }

        /* ld a,(ix+N): if A already tracks the same offset, the reload is redundant */
        if (strncmp(tmp, "ld a,(ix", 8) == 0) {
            char *endp;
            long v = strtol(tmp + 8, &endp, 0);
            if (*endp == ')' && endp[1] == 0 && v >= -128 && v <= 127) {
                if (a_valid && a_off == (int)v) {
                    delete_n(i, 1);
                    changed = 1;
                    if (i > 0) i--;
                    continue;
                }
                a_valid = !facts.is_volatile[v + 128];
                a_off = (int)v;
            } else {
                a_valid = 0;
            }
            continue;
        }

        /* ld r,(ix+N) where r != a and same offset: replace with ld r,a */
        if (a_valid &&
            strncmp(tmp, "ld ", 3) == 0 &&
            tmp[4] == ',' &&
            strncmp(tmp + 5, "(ix", 3) == 0) {
            char r = tmp[3];
            if (r != 'a') {
                char *endp;
                long v = strtol(tmp + 8, &endp, 0);
                if (*endp == ')' && endp[1] == 0 && v == a_off) {
                    char newline[MAX_LINE];
                    sprintf(newline, "ld %c,a", r);
                    replace1_tagged(i, newline, "a_tracks_ix");
                    changed = 1;
                    continue;
                }
            }
        }

        /* ld (ix+N),a  → A and (ix+N) now hold the same value; establish tracking.
         * ld (ix+N),X  → if tracked slot written with non-A, invalidate.
         * Note: ld (ix+N),a with a_valid && a_off==N preserves (not clears) tracking. */
        if (strncmp(tmp, "ld (ix", 6) == 0) {
            char *endp;
            long v = strtol(tmp + 6, &endp, 0);
            if (*endp == ')' && v >= -128 && v <= 127) {
                if (endp[1] == ',' && endp[2] == 'a' && endp[3] == 0) {
                    a_valid = !facts.is_volatile[v + 128];
                    a_off = (int)v;
                } else if (a_valid && (int)v == a_off) {
                    a_valid = 0;
                }
            }
            continue;
        }

        /* Instructions that write A (cp, push, ld r/m for r!=a do not) */
        if (strncmp(tmp, "ld a,", 5) == 0 ||
            strncmp(tmp, "add a,", 6) == 0 ||
            strncmp(tmp, "adc a,", 6) == 0 ||
            strncmp(tmp, "sub ", 4) == 0 ||
            strncmp(tmp, "sbc a,", 6) == 0 ||
            strncmp(tmp, "and ", 4) == 0 ||
            (strncmp(tmp, "or ", 3) == 0 && strcmp(tmp, "or a") != 0) ||
            strncmp(tmp, "xor ", 4) == 0 ||
            strcmp(tmp, "inc a") == 0 ||
            strcmp(tmp, "dec a") == 0 ||
            strcmp(tmp, "rlca") == 0 ||
            strcmp(tmp, "rrca") == 0 ||
            strcmp(tmp, "rla") == 0 ||
            strcmp(tmp, "rra") == 0 ||
            strcmp(tmp, "daa") == 0 ||
            strcmp(tmp, "cpl") == 0 ||
            strcmp(tmp, "neg") == 0 ||
            strcmp(tmp, "pop af") == 0 ||
            strncmp(tmp, "in a,", 5) == 0) {
            a_valid = 0;
        }
    }

    return changed;
}

/*
 * pass_elim_redundant_ld_a_reg:
 *
 * Remove a "ld a,r" that is redundant because A already equals r.
 *
 * After "ld a,r", instructions that only affect flags (cp, jp) leave A
 * unchanged.  A subsequent "ld a,r" for the same r is therefore dead.
 *
 * This fires twice in the MinMax inner loop after pass_minmax_score_b_cache
 * promotes score into B.  The score-update branch pattern is:
 *
 *   ld a,b        ; score
 *   cp (ix-1)     ; compare — does not touch A
 *   jp z, L       ; conditional — does not touch A
 *   jp c, L       ; conditional — does not touch A
 *   ld a,b        ; ← redundant: A still equals B
 *   ld (ix-1),a
 *
 * The window (12 lines) is kept small and only cp/jp are treated as
 * A-transparent, so the rule is conservative and correct.
 */
static int pass_elim_redundant_ld_a_reg(void)
{
    int i, j, changed = 0;
    char tmp[MAX_LINE], tmp2[MAX_LINE];
    char r;

    for (i = 0; i + 1 < nlines; i++) {
        strip_peep_comment_copy(tmp, lines[i]);
        if (strncmp(tmp, "ld a,", 5) != 0)
            continue;
        r = tmp[5];
        if (tmp[6] != 0)
            continue;
        if (r != 'b' && r != 'c' && r != 'd' &&
            r != 'e' && r != 'h' && r != 'l')
            continue;

        for (j = i + 1; j < nlines && j < i + 12; j++) {
            if (starts_label(lines[j]))
                break;

            strip_peep_comment_copy(tmp2, lines[j]);

            if (strcmp(tmp2, tmp) == 0) {
                delete_n(j, 1);
                changed = 1;
                break;
            }

            if (strncmp(tmp2, "cp ", 3) == 0)
                continue;
            if (strncmp(tmp2, "jp ", 3) == 0)
                continue;
            /* or a: A = A|A = A, value unchanged — transparent */
            if (strcmp(tmp2, "or a") == 0)
                continue;

            break;
        }
    }

    return changed;
}

/*
 * pass_elim_c_reload_after_store:
 *
 * After "ld c,a", registers A and C hold the same value.  A subsequent
 * "ld a,c" is therefore redundant if A and C have not been modified between.
 *
 * Handles the dead-code crossing for the MinMax value-update pattern:
 *   ld c,a          ; value = score; A = C = score
 *   cp (ix+6)       ; A unchanged
 *   jp c, L227      ; conditional (taken = score < beta)
 *   ld l,a          ; success path (not taken)
 *   ld h,0
 *   jp L202         ; → enters dead code
 *   L227:           ; label after dead code → safe to cross
 *   ld a,c          ; ← redundant: A = C = score still
 */

/* A local straight-line definition can prove the byte is in 0..8.
 * Parameters, joins, calls, and possible indirect writes remain unknown. */
static int ix_byte_bounded_for_cp8(int from, int offset)
{
    unsigned source = 0;
    int j;

    for (j = from - 1; j >= 0; --j) {
        const PeepLineInfo *info = peep_line_info(j);
        const PeepOperand *value;

        if (!info || starts_label(lines[j]) ||
            line_starts_function_marker(lines[j]) ||
            info->effects.unknown || info->effects.control_flow ||
            (info->effects.memory_written &
             (PEEP_MEM_INDIRECT | PEEP_MEM_OPAQUE)) ||
            (info->effects.writes & PEEP_REG_IX))
            return 0;
        if (!source) {
            if (info->left.kind != PEEP_OPERAND_FRAME ||
                !info->left.frame_offset_valid ||
                info->left.frame_offset != offset ||
                !info->effects.memory_written)
                continue;
        } else if (!(info->effects.writes & source)) {
            continue;
        }
        if (source == PEEP_REG_A && !strcmp(info->mnemonic, "and") &&
            info->left.immediate_valid)
            return info->left.immediate >= 0 &&
                   (info->left.immediate <= 7 || info->left.immediate == 8);
        if (info->opcode != PEEP_OPCODE_LD)
            return 0;
        value = &info->right;
        if (value->immediate_valid)
            return value->immediate >= 0 && value->immediate <= 8;
        if (value->kind != PEEP_OPERAND_REGISTER ||
            !(value->registers & (PEEP_REG_A | PEEP_REG_BC |
                                  PEEP_REG_DE | PEEP_REG_HL)) ||
            (value->registers & (value->registers - 1)))
            return 0;
        source = value->registers;
    }
    return 0;
}

/* Return 1 for a bounded initial argument, 2 for this frame byte + 1. */
static int bounded_byte_call_arg(int call, int offset, int recursive)
{
    int word = (offset - 4) / 2;
    int j;
    unsigned byte = 0;

    for (j = call - 1; j >= 0 && j >= call - 24; --j) {
        const PeepLineInfo *info = peep_line_info(j);

        if (!info || info->effects.unknown || info->effects.control_flow ||
            starts_label(lines[j]) || line_starts_function_marker(lines[j]))
            return 0;
        if (info->opcode == PEEP_OPCODE_PUSH) {
            unsigned pair = info->left.registers;

            if (word-- != 0)
                continue;
            if (pair != PEEP_REG_BC && pair != PEEP_REG_DE &&
                pair != PEEP_REG_HL)
                return 0;
            byte = (offset & 1) ? (pair & (PEEP_REG_B | PEEP_REG_D | PEEP_REG_H))
                                : (pair & (PEEP_REG_C | PEEP_REG_E | PEEP_REG_L));
            break;
        }
        if (info->effects.writes & PEEP_REG_SP)
            return 0;
    }
    if (!byte)
        return 0;
    for (--j; j >= 0 && j >= call - 24; --j) {
        const PeepLineInfo *info = peep_line_info(j);

        if (!info || info->effects.unknown || info->effects.control_flow ||
            starts_label(lines[j]) || line_starts_function_marker(lines[j]))
            return 0;
        if (!(info->effects.writes & byte))
            continue;
        if (info->opcode != PEEP_OPCODE_LD)
            return 0;
        if (info->right.immediate_valid) {
            unsigned value = (unsigned)info->right.immediate & 65535u;

            if (info->left.registers & (info->left.registers - 1))
                value = (byte & (PEEP_REG_B | PEEP_REG_D | PEEP_REG_H))
                      ? value >> 8 : value & 255u;
            else
                value &= 255u;
            return value <= 8;
        }
        if (recursive && info->right.kind == PEEP_OPERAND_REGISTER &&
            info->right.registers == PEEP_REG_A && j >= 2 &&
            eq(j - 1, "inc a")) {
            char off[32];
            int source_offset;

            if (peep_parse_ld_a_ix(lines[j - 2], off) &&
                parse_ix_off_numeric(off, &source_offset) &&
                source_offset == offset)
                return 2;
        }
        return 0;
    }
    return 0;
}

static int line_has_symbol(const char *line, const char *symbol)
{
    const char *p = strstr(line, symbol);
    size_t length = strlen(symbol);

    while (p) {
        char before = p == line ? 0 : p[-1];
        char after = p[length];

        if (!isalnum((unsigned char)before) && before != '_' &&
            before != '$' && before != '?' && before != '@' &&
            !isalnum((unsigned char)after) && after != '_' &&
            after != '$' && after != '?' && after != '@')
            return 1;
        p = strstr(p + 1, symbol);
    }
    return 0;
}

/* Prove the inductive bound: visible roots pass 0..8, recursive edges pass
 * this immutable byte + 1, and no recursive edge is reachable when it is 8.
 * The driver must guarantee there are no unseen C callers. */
static int recursive_byte_bounded_for_cp8(int from, int offset)
{
    int start, end, entry, prologue, j, roots = 0, recursions = 0;
    int head = 0, tail = 0, result = 0;
    unsigned char *visited;
    int *queue;
    char symbol[128], call_text[144], label_text[144];
    char public_text[144], extern_text[144], clean[MAX_LINE];

    if (!peep_context.options.closed_program || !input_is_dcc_generated ||
        offset < 4 || offset > 32 ||
        mask_range_is_user_asm(0, nlines - 1))
        return 0;
    find_function_bounds_any(from, &start, &end);
    entry = start;
    while (entry < end && !starts_label(lines[entry]))
        ++entry;
    prologue = entry + 1;
    /* Function capability metadata does not change the entry sequence. */
    while (prologue < end) {
        strip_peep_comment_copy(clean, lines[prologue]);
        if (clean[0])
            break;
        ++prologue;
    }
    if (prologue + 2 >= end || !label_name_at(entry, symbol) ||
        !eq(prologue, "push ix") || !eq(prologue + 1, "ld ix,0") ||
        !eq(prologue + 2, "add ix,sp"))
        return 0;
    for (j = 0; symbol[j]; ++j)
        symbol[j] = (char)tolower((unsigned char)symbol[j]);
    sprintf(call_text, "call %s", symbol);
    sprintf(label_text, "%s:", symbol);
    sprintf(public_text, "public %s", symbol);
    sprintf(extern_text, "extrn %s", symbol);

    for (j = prologue + 3; j < end; ++j) {
        const PeepLineInfo *info = peep_line_info(j);
        char target[128];

        strip_peep_comment_copy(clean, lines[j]);
        if (!info ||
            (info->effects.unknown && info->opcode != PEEP_OPCODE_CALL &&
             !eq(j, "ex de,hl") && strcmp(info->mnemonic, "bit") &&
             strncmp(clean, "djnz ", 5)) ||
            eq(j, "push ix") || eq(j, "add hl,sp") ||
            !strncmp(clean, "ret ", 4) ||
            (info->effects.memory_written &&
             info->left.kind == PEEP_OPERAND_FRAME &&
             (!info->left.frame_offset_valid ||
              info->left.frame_offset == offset)) ||
            (info->left.kind == PEEP_OPERAND_REGISTER &&
             (info->effects.writes & PEEP_REG_IX) &&
             !(eq(j, "pop ix") && j + 1 < end && eq(j + 1, "ret"))))
            return 0;
        if (jump_target_any(clean, target) &&
            find_label_line_in_range(target, start, end) < 0)
            return 0;
    }
    for (j = 0; j < nlines; ++j) {
        int caller_start, caller_end, kind;

        strip_peep_comment_lower_copy(clean, lines[j]);
        if (!line_has_symbol(clean, symbol))
            continue;
        if (!strcmp(clean, public_text) || !strcmp(clean, extern_text) ||
            (j == entry && !strcmp(clean, label_text)))
            continue;
        if (strcmp(clean, call_text))
            return 0; /* Address taken, tail entry, data reference, or alias. */
        find_function_bounds_any(j, &caller_start, &caller_end);
        kind = bounded_byte_call_arg(j, offset, caller_start == start);
        if (!kind)
            return 0;
        if (caller_start == start) {
            if (kind != 2)
                return 0;
            ++recursions;
        } else {
            if (kind != 1)
                return 0;
            ++roots;
        }
    }
    if (!roots || !recursions)
        return 0;

    visited = (unsigned char *)calloc((size_t)(end - start), 1);
    queue = (int *)malloc((size_t)(end - start) * sizeof(*queue));
    if (!visited || !queue) {
        free(visited);
        free(queue);
        fprintf(stderr, "out of memory\n");
        exit(1);
    }
    queue[tail++] = entry;
    visited[entry - start] = 1;
    while (head < tail) {
        int line = queue[head++];
        const PeepFlowLine *flow = peep_flow_line(line);
        int chosen = -1, successor;
        char cond[16], target[128];

        strip_peep_comment_lower_copy(clean, lines[line]);
        if (!flow || !strcmp(clean, call_text))
            goto done;
        if (line >= start + 2 &&
            peep_parse_any_cond_jump(clean, cond, target)) {
            const PeepLineInfo *compare = peep_line_info(line - 1);
            char off[32];
            int compared_offset;

            if (compare && !strcmp(compare->mnemonic, "cp") &&
                compare->left.immediate_valid &&
                compare->left.immediate >= 0 && compare->left.immediate <= 255 &&
                peep_parse_ld_a_ix(lines[line - 2], off) &&
                parse_ix_off_numeric(off, &compared_offset) &&
                compared_offset == offset) {
                long value = compare->left.immediate;
                int taken = -1;

                if (!strcmp(cond, "z")) taken = value == 8;
                if (!strcmp(cond, "nz")) taken = value != 8;
                if (!strcmp(cond, "c")) taken = 8 < value;
                if (!strcmp(cond, "nc")) taken = 8 >= value;
                if (taken >= 0)
                    chosen = taken ? find_label_line_in_range(target, start, end)
                                   : line + 1;
            }
        }
        if (!flow->successor_count && !eq(line, "ret"))
            goto done;
        for (successor = 0; successor < flow->successor_count; ++successor) {
            int next = flow->successors[successor];

            if (chosen >= 0 && next != chosen)
                continue;
            if (next < start || next >= end)
                goto done;
            if (!visited[next - start]) {
                visited[next - start] = 1;
                queue[tail++] = next;
            }
        }
    }
    result = 1;
done:
    free(visited);
    free(queue);
    return result;
}

/*
 * pass_and1_ix_to_bit:
 *
 * Replace "ld a,(ix+K); and 1; jp z/nz, L" with "bit 0,(ix+K); jp z/nz, L".
 *
 * "bit 0,(ix+K)" is 20T vs "ld a,(ix+K); and 1" = 19+7 = 26T: saves 6T.
 * Safe when A is dead on both targets, which holds in MinMax where the
 * depth&1 branch is always followed by "ld a,e" or similar.
 */
static int pass_and1_ix_to_bit(void)
{
    int i, changed = 0;
    const char *p;
    char kstr[32], new_bit[64], tmp[MAX_LINE];
    int ki;
    char lab[128];

    for (i = 0; i + 2 < nlines; i++) {
        strip_peep_comment_copy(tmp, lines[i]);
        if (strncmp(tmp, "ld a,(ix", 8) != 0)
            continue;
        p = tmp + 8;
        ki = 0;
        while (*p && *p != ')' && ki < 30)
            kstr[ki++] = *p++;
        kstr[ki] = 0;
        if (*p != ')' || p[1] != 0)
            continue;

        /* "ld a,(ix+K); and 1; jp z/nz" → "bit 0,(ix+K); jp z/nz" */
        if (eq(i + 1, "and 1") &&
            (parse_jp_z_label(lines[i + 2], lab) ||
             parse_jp_nz_label(lines[i + 2], lab))) {
            sprintf(new_bit, "bit 0,(ix%s)", kstr);
            replace1_tagged(i, new_bit, "and1_to_bit");
            delete_n(i + 1, 1);
            changed = 1;
            if (i > 0) i--;
            continue;
        }

        /* "ld a,(ix+K); cp 8; jp nz, L" → "bit 3,(ix+K); jp z, L"
         * Valid for depth values 0-8: bit3 is set only at depth=8.
         * jp nz (jump if depth!=8) ≡ jp z after bit 3 (jump if bit3=0).
         * A is dead on both branch targets (next insn loads it fresh). */
        if (eq(i + 1, "cp 8") &&
            parse_jp_nz_label(lines[i + 2], lab)) {
            char newjp[MAX_LINE];
            int offset;

            if (!parse_ix_off_numeric(kstr, &offset) ||
                (!ix_byte_bounded_for_cp8(i, offset) &&
                 !recursive_byte_bounded_for_cp8(i, offset)))
                continue;
            sprintf(new_bit, "bit 3,(ix%s)", kstr);
            sprintf(newjp, "jp z, %s", lab);
            replace1_tagged(i, new_bit, "cp8_to_bit3");
            replace1(i + 1, newjp);
            delete_n(i + 2, 1);
            changed = 1;
            if (i > 0) i--;
            continue;
        }
    }
    return changed;
}

/*
 * pass_elim_redundant_ld_h_zero:
 *
 * Eliminate redundant "ld h,0" when H is already known to be zero.  DCC
 * zero-extends byte values to 16-bit HL with:
 *
 *   ld l,(ix-3)
 *   ld h,0
 *   push hl
 *   ld a,(ix+8)
 *   add a,1
 *   ld l,a
 *   ld h,0       ← H still 0 from above (push/ld a/add a/ld l don't touch H)
 *   push hl
 *   ld l,(ix+6)
 *   ld h,0       ← still redundant
 *   push hl
 *
 * Tracking resets at labels, calls, ret, and any H-clobbering instruction
 * (ld h/hl, pop hl, add/adc/sbc hl, inc/dec hl, ex de/sp,hl).
 */
static int pass_elim_redundant_ld_h_zero(void)
{
    int i;
    int changed = 0;
    unsigned char *remove = peep_new_edit_mask();
    int h_is_zero = 0;
    char tmp[MAX_LINE];

    for (i = 0; i < nlines; i++) {
        if (starts_label(lines[i])) {
            h_is_zero = 0;
            continue;
        }

        strip_peep_comment_copy(tmp, lines[i]);

        if (strcmp(tmp, "ld h,0") == 0) {
            if (h_is_zero) {
                remove[i] = 1;
                changed = 1;
            } else {
                h_is_zero = 1;
            }
            continue;
        }

        /* "ld hl,0" sets H=0 too, exactly like "ld h,0" does - it just
         * isn't itself a redundant/removable instruction the way a
         * standalone "ld h,0" can be (it's also setting L, still needed).
         * Recognizing that lets a *later* "ld h,0" in the same block -
         * e.g. dcc's own return-path pairing, "ld hl,0" for the 0 result
         * followed by another zero-extend on a different path that
         * happens to merge here - be caught as truly redundant instead of
         * this pass conservatively assuming "ld hl,0" clobbers H to an
         * unknown value the way any other "ld hl,<nonzero>" genuinely
         * does. */
        if (strcmp(tmp, "ld hl,0") == 0) {
            h_is_zero = 1;
            continue;
        }

        if (strncmp(tmp, "ld h,", 5) == 0 ||
            strncmp(tmp, "ld hl,", 6) == 0 ||
            strcmp(tmp, "pop hl") == 0 ||
            strncmp(tmp, "add hl,", 7) == 0 ||
            strncmp(tmp, "adc hl,", 7) == 0 ||
            strncmp(tmp, "sbc hl,", 7) == 0 ||
            strcmp(tmp, "inc hl") == 0 ||
            strcmp(tmp, "dec hl") == 0 ||
            strcmp(tmp, "ex de,hl") == 0 ||
            strcmp(tmp, "ex (sp),hl") == 0 ||
            strncmp(tmp, "call ", 5) == 0 ||
            strcmp(tmp, "ret") == 0) {
            h_is_zero = 0;
            continue;
        }

        /* Anything else that writes H also ends the run: inc/dec h, the
         * rotates, shifts and set/res on h, and exx, which swaps in the
         * alternate H. An "ld h,0" after exx zeroes H', not the H known
         * to be zero. */
        {
            const PeepLineInfo *info = peep_line_info(i);

            if (info == NULL || info->kind == PEEP_LINE_OPAQUE ||
                (info->kind == PEEP_LINE_INSTRUCTION &&
                 ((info->effects.writes & PEEP_REG_H) ||
                  (info->effects.unknown &&
                   (strcmp(tmp, "exx") == 0 ||
                    ((info->left.registers | info->right.registers) &
                     PEEP_REG_H))))))
                h_is_zero = 0;
        }
    }

    if (changed)
        peep_delete_marked(remove);
    free(remove);
    return changed;
}

static int function_has_mir_byte_slots(int line)
{
    int end;
    int start;
    int scan;

    find_function_bounds_any(line, &start, &end);
    for (scan = start; scan < end; ++scan)
        if (strstr(lines[scan], ";@dcc.mir byte-slot") != NULL)
            return 1;
    return 0;
}

static int pass_narrow_dead_h_constant(void)
{
    int i;
    int changed = 0;
    int checked_end = 0;
    int has_slots = 0;
    /* Each edit only shrinks what its own line writes, and that part is dead,
     * so every decision holds together on the unedited program. */
    unsigned char *narrow = peep_new_edit_mask();
    unsigned char *low_byte = peep_new_edit_mask();

    for (i = 0; i < nlines; ++i) {
        const PeepLineInfo *info = peep_line_info(i);
        unsigned high_register;

        if (info == NULL || info->opcode != PEEP_OPCODE_LD ||
            info->left.kind != PEEP_OPERAND_REGISTER ||
            info->right.kind != PEEP_OPERAND_IMMEDIATE ||
            !info->right.immediate_valid)
            continue;
        if (info->left.registers == PEEP_REG_HL) {
            high_register = PEEP_REG_H;
        } else if (info->left.registers == PEEP_REG_DE) {
            high_register = PEEP_REG_D;
        } else if (info->left.registers == PEEP_REG_BC) {
            high_register = PEEP_REG_B;
        } else
            continue;
        /* Replacing an immediate load never moves function boundaries
         * or introduces a byte-slot declaration. */
        if (i >= checked_end) {
            int start;
            find_function_bounds_any(i, &start, &checked_end);
            has_slots = function_has_mir_byte_slots(i);
        }
        if (!has_slots)
            continue;
        if (!peep_registers_dead_after(i, high_register))
            continue;
        narrow[i] = info->left.registers == PEEP_REG_HL ? 'h' :
                    info->left.registers == PEEP_REG_DE ? 'd' : 'b';
        low_byte[i] = (unsigned char)(info->right.immediate & 255L);
    }
    for (i = 0; i < nlines; ++i) {
        const char *low_register;
        const char *tag;
        char replacement[32];

        if (!narrow[i])
            continue;
        if (narrow[i] == 'h') {
            low_register = "l";
            tag = "narrow_dead_h_const";
        } else if (narrow[i] == 'd') {
            low_register = "e";
            tag = "narrow_dead_d_const";
        } else {
            low_register = "c";
            tag = "narrow_dead_b_const";
        }
        snprintf(replacement, sizeof(replacement), "ld %s,%d", low_register,
                 low_byte[i]);
        replace1_tagged(i, replacement, tag);
        changed = 1;
    }
    free(narrow);
    free(low_byte);
    for (i = 0; i + 1 < nlines; ++i)
        if ((eq(i, "ld l,a") && eq(i + 1, "ld a,l")) ||
            (eq(i, "ld h,a") && eq(i + 1, "ld a,h"))) {
            delete_n(i + 1, 1);
            changed = 1;
        }
    return changed;
}

/* Combine the exit test and backedge in DCC's byte-length scan:
 *
 *   ld b,0; L: ld a,(hl); or a; jp z,E; inc hl; inc b; jp L; E:
 *
 * Speculatively advance HL/B, loop on nonzero, then undo B for the NUL byte.
 * HL remains one byte past the terminator, so require it dead at E. */
static int pass_strlen_byte_counter(void)
{
    int i;
    int changed = 0;

    for (i = 0; i + 8 < nlines; ++i) {
        char head[128], exit_label[128], back_target[128];
        char condition[16];
        char jump[160];

        if (!eq(i, "ld b,0") || !label_name_at(i + 1, head) ||
            !eq(i + 2, "ld a,(hl)") || !eq(i + 3, "or a") ||
            !peep_parse_any_cond_jump(lines[i + 4], condition, exit_label) ||
            strcmp(condition, "z") != 0 ||
            !eq(i + 5, "inc hl") || !eq(i + 6, "inc b") ||
            !jump_target(lines[i + 7], back_target) ||
            strcmp(back_target, head) != 0 ||
            !line_is_label_name(i + 8, exit_label) ||
            !peep_registers_dead_after(i + 8, PEEP_REG_H | PEEP_REG_L))
            continue;

        replace1_tagged(i + 3, "inc hl", "strlen_byte_counter");
        replace1(i + 4, "inc b");
        replace1(i + 5, "or a");
        sprintf(jump, "jp nz, %s", head);
        replace1(i + 6, jump);
        replace1(i + 7, "dec b");
        changed = 1;
        i += 8;
    }
    return changed;
}

/* Parse an IX offset string (e.g. "+8", "-2") to an integer. */



/*
 * pass_cpir: Replace a byte-scan equality loop with a Z80 CPI-based loop.
 *
 * Detects the pattern produced by pass_deref_byte_cmp for loops of the form
 *   for (i = 0; i < c; i++) { if (*ptr != val) { fail-and-exit; } ptr++; }
 * where i is a local 16-bit counter, ptr is a local byte pointer, val is a
 * local byte, and c is a parameter or local count.
 *
 * NOTE: this must NOT be replaced with the auto-repeating CPIR instruction.
 * CPIR stops at the FIRST byte that matches A (or when BC reaches 0),
 * unconditionally - it has no way to keep scanning past a match. Since val
 * is the fill byte, byte 0 of a correctly-filled buffer already matches, so
 * a CPIR-based version would check exactly one byte and silently treat that
 * as "all c bytes verified" - a real, confirmed miscompile (a corruption at
 * any offset other than 0 goes completely undetected). The transformation
 * below issues one CPI per byte with explicit branches instead, which is
 * slower than (broken) CPIR but still several times faster than the
 * original multi-instruction stack-relative loop, and - unlike CPIR -
 * actually checks every byte.
 *
 * The pattern (in the peepholed output):
 *
 *   Lhead:
 *     ld l,(ix-A)  ld h,(ix-B)            ; loop counter i (B = A-1)
 *     push hl
 *     ld l,(ix+C)  ld h,(ix+D)            ; limit c (D = C+1, any sign)
 *     ex de,hl  pop hl  or a  sbc hl,de
 *     jp nc, Lexit                         ; i >= c → done
 *     ld l,(ix+P)  ld h,(ix+Q)            ; pointer ptr (Q = P+1, any sign)
 *     ld a,(hl)                            ; A = *ptr
 *     ld l,(ix+V)  cp l                   ; compare with val
 *     jp z, Lok                            ; equal → keep going
 *     [fail code containing call _exit]
 *   Lok:
 *     ld l,(ix+P)  ld h,(ix+Q)  inc hl
 *     ld (ix+P),l  ld (ix+Q),h            ; ptr++
 *     inc (ix-A)   jp nz, Lhead
 *     inc (ix-B)   jp Lhead               ; i++
 *   Lexit:
 *
 * Replaced with:
 *
 *     ld l,(ix+C)  ld h,(ix+D)            ; HL = c (count)
 *     ld a,h  or l                        ; guard: c == 0 is vacuously true
 *     jp z, Lexit
 *     push hl
 *     ld l,(ix+P)  ld h,(ix+Q)            ; HL = starting ptr
 *     pop bc                              ; BC = c
 *     ld a,(ix+V)                         ; A = byte to match
 *   Lhead:                                ; reuses the original loop-head label
 *     cpi                                 ; A-(HL); HL++; BC--; Z set if matched
 *     jp nz, Lmis                         ; mismatch → go fix up ptr, then fail
 *     jp pe, Lhead                        ; BC != 0 → more bytes to check
 *     jp Lexit                            ; BC == 0, last byte matched → success
 *   Lmis:
 *     dec hl                              ; HL now addresses the mismatched byte
 *     ld (ix+P),l  ld (ix+Q),h            ; write back so the fail code's own
 *                                         ; re-read of ptr reports the right byte
 *     [original fail code falls through]
 *   Lexit:
 *
 * Requirement: i must be initialised to 0 before Lhead (verified by finding
 * "ld de,-A" in the pre-loop code, which DCC emits to address the counter).
 */


/* ------------------------------------------------------------------------- *
 * Replace a redundant DE reload with register copies from HL.
 *
 *     ld l,(ix+N)          ld l,(ix+N)
 *     ld h,(ix+N+1)   ->   ld h,(ix+N+1)
 *     ld e,(ix+N)          ld e,l
 *     ld d,(ix+N+1)        ld d,h
 *
 * When DE is loaded from exactly the same frame slot that HL was just loaded
 * from (the canonical "x + x" / "x op x" shape, e.g. sieve's i + i), the two
 * 3-byte indexed loads become two 1-byte register copies.  DE ends up holding
 * the identical value, so this is safe no matter how DE is used afterwards
 * (unlike folding straight to add hl,hl, which would require DE to be dead).
 * Saves 4 bytes and two (ix+d) memory accesses per occurrence.
 * ------------------------------------------------------------------------- */
/* ------------------------------------------------------------------------- *
 * pass_elim_dup_iy_field_capture:
 *
 * When two sibling static-inline calls in the same case/statement are each
 * passed the same simple argument (e.g. cobint.c's OP_ADD_TO_S: var_set(vi,
 * 0, var_get(vi, 0) + a) - var_get and var_set both take the same `vi`),
 * dcc's inliner independently re-materializes that argument into a fresh
 * #itmpN frame slot for each call site, even when the two materializations
 * are adjacent and nothing between them could have changed the source. For
 * a "mutable pointer kept in iy" field (pass_cache_mutable_ix_pointer_in_iy's
 * own output - e.g. `in->a`, a struct field read through iy), that shows up
 * textually as:
 *
 *     ld l,(iy+N)          ld l,(iy+N)
 *     ld h,(iy+N+1)   ->   ld h,(iy+N+1)
 *     ld (ix-A),l          ld (ix-A),l
 *     ld (ix-A+1),h        ld (ix-A+1),h
 *     ...                  ...
 *     ld l,(iy+N)          (deleted - capture A's slot already has it)
 *     ld h,(iy+N+1)
 *     ld (ix-B),l
 *     ld (ix-B+1),h
 *     ...                  ...
 *     ld l,(ix-B)          ld l,(ix-A)
 *     ld h,(ix-B+1)        ld h,(ix-A+1)
 *
 * paying a full 4-instruction, 2-memory-access re-capture (the iy+d reads
 * are 19 T-states apiece) to reproduce a value already sitting in capture
 * A's slot.
 *
 * Deliberately narrow and quick to bail rather than searching past anything
 * ambiguous: this only ever wants the exact "two adjacent parameter
 * re-materializations, one clean consumer" shape a sibling pair of inlined
 * calls produces, not a coincidental textual match found deep inside
 * unrelated code. Every window bails the whole search (not just this
 * candidate) the moment it sees a label (a case/statement boundary - iy's
 * own field-object could differ across one), a call/rst, or *any* other
 * mention of "iy" (covers iy being reassigned, saved, or restored -
 * confirming iy itself, not just field offset N, is unchanged the whole
 * way through is what makes "same offset" mean "same value"). Capture A's
 * slot is required to go unwritten between capture A and the eventual use
 * (ix_offset_pair_referenced_outside-style text match); capture B's slot is
 * required to have no OTHER textual mention before the one clean read this
 * pass rewires - anything else (a byte-only access, a second write, a shape
 * this pass doesn't model) declines the whole candidate instead of guessing.
 * ------------------------------------------------------------------------- */
#define PEEP_DUP_IY_CAPTURE_SEARCH_WINDOW 10
#define PEEP_DUP_IY_CAPTURE_USE_WINDOW 12

static int ix_slot_written_signed(int off, int start, int end)
{
    char pat_lo[24], pat_hi[24];
    int i;

    sprintf(pat_lo, "(ix%+d),", off);
    sprintf(pat_hi, "(ix%+d),", off + 1);
    for (i = start; i < end && i < nlines; i++) {
        if (strstr(lines[i], pat_lo) != NULL || strstr(lines[i], pat_hi) != NULL)
            return 1;
    }
    return 0;
}

static int ix_slot_mentioned_signed(int off, int line)
{
    char pat_lo[24], pat_hi[24];

    if (line < 0 || line >= nlines)
        return 0;
    sprintf(pat_lo, "(ix%+d)", off);
    sprintf(pat_hi, "(ix%+d)", off + 1);
    return strstr(lines[line], pat_lo) != NULL || strstr(lines[line], pat_hi) != NULL;
}

/* Does the first mention of slot `off` in [start,end) read it, rather than
 * begin with a fresh word store? */
static int ix_slot_read_before_store(int off, int start, int end)
{
    int k, other;

    for (k = start; k < end && k < nlines; k++) {
        if (k + 1 < nlines && peep_parse_st_ix_pair(lines[k], lines[k + 1], &other) &&
            other == off)
            return 0;
        if (ix_slot_mentioned_signed(off, k))
            return 1;
    }
    return 0;
}

static int pass_elim_dup_iy_field_capture(void)
{
    int i;
    int changed = 0;

    for (i = 0; i + 3 < nlines; i++) {
        int src_off_a, dst_off_a;
        int j, k;
        int src_off_b, dst_off_b;
        int use_line;
        int found_b;

        if (!peep_parse_ld_iy_pair(lines[i], lines[i + 1], &src_off_a))
            continue;
        if (!peep_parse_st_ix_pair(lines[i + 2], lines[i + 3], &dst_off_a))
            continue;

        found_b = 0;
        dst_off_b = 0;
        j = i + 4;
        for (; j < nlines && j < i + 4 + PEEP_DUP_IY_CAPTURE_SEARCH_WINDOW; j++) {
            if (starts_label(lines[j]) || line_is_call_or_rst(lines[j]))
                break;
            if (j + 3 < nlines &&
                peep_parse_ld_iy_pair(lines[j], lines[j + 1], &src_off_b) &&
                src_off_b == src_off_a &&
                peep_parse_st_ix_pair(lines[j + 2], lines[j + 3], &dst_off_b) &&
                dst_off_b != dst_off_a) {
                found_b = 1;
                break;
            }
            if (strstr(lines[j], "iy") != NULL)
                break;
        }
        if (!found_b)
            continue;

        use_line = -1;
        for (k = j + 4; k < nlines && k < j + 4 + PEEP_DUP_IY_CAPTURE_USE_WINDOW; k++) {
            int test_off;

            if (starts_label(lines[k]) || line_is_call_or_rst(lines[k]))
                break;
            if (k + 1 < nlines && peep_parse_ld_ix_pair(lines[k], lines[k + 1], &test_off) &&
                test_off == dst_off_b) {
                use_line = k;
                break;
            }
            if (ix_slot_mentioned_signed(dst_off_b, k))
                break;
        }
        if (use_line < 0)
            continue;

        if (ix_slot_written_signed(dst_off_a, i + 4, use_line))
            continue;

        /* Deleting capture B drops its slot's value for every later reader,
         * not just the one clean read this pass rewires. A temp slot is
         * rewritten before it is read again; a named local is not. */
        {
            int func_start, func_end;

            find_function_bounds_any(i, &func_start, &func_end);
            if (ix_slot_read_before_store(dst_off_b, use_line + 2, func_end))
                continue;
        }

        delete_n(j, 4);
        use_line -= 4;
        {
            char newline[MAX_LINE];
            sprintf(newline, "ld l,(ix%+d)", dst_off_a);
            replace1_tagged(use_line, newline, "elim_dup_iy_field_capture");
            sprintf(newline, "ld h,(ix%+d)", dst_off_a + 1);
            replace1(use_line + 1, newline);
        }
        changed = 1;
    }

    return changed;
}

static int pass_dup_ix_load_to_reg_copy(void)
{
    int i;
    int changed = 0;
    struct FrameStoreFacts facts;

    find_frame_store_facts(0, &facts);
    for (i = 0; i + 3 < nlines; ++i) {
        int hl_off, de_off;

        if (starts_label(lines[i]) && lines[i][0] != 'L')
            find_frame_store_facts(i, &facts);
        if (!peep_parse_ld_ix_pair(lines[i], lines[i + 1], &hl_off) ||
            facts.is_volatile[(hl_off + 128) & 255])
            continue;
        if (!peep_parse_ld_ix_pair(lines[i + 2], lines[i + 3], &de_off)) {
            /* lines[i+2]/[i+3] are ld e,(ix)/ld d,(ix), not ld l/ld h, so the
             * generic pair parser does not match; check the e/d forms. */
            char eoff[32], doff[32];
            char *endp;
            int elo, dhi;

            if (!peep_parse_ld_e_ix(lines[i + 2], eoff))
                continue;
            if (!peep_parse_ld_d_ix(lines[i + 3], doff))
                continue;
            elo = (int)strtol(eoff, &endp, 10);
            if (*endp != 0)
                continue;
            dhi = (int)strtol(doff, &endp, 10);
            if (*endp != 0)
                continue;
            if (dhi != elo + 1)
                continue;
            if (elo != hl_off)
                continue;   /* DE must come from the same slot as HL */

            replace1_tagged(i + 2, "ld e,l", "dup_ix_load_reg_copy");
            replace1(i + 3, "ld d,h");
            changed = 1;
        }
    }

    return changed;
}

/* Preserve a frame word across the first half of a short-circuit range
 * check. MIR's signed comparison destroys HL, so the second comparison
 * otherwise reloads the identical local through two indexed loads. Save the
 * word on the stack, balancing the rare taken edge explicitly; the common
 * fallthrough replaces a 38-cycle IX reload with push/branch/pop costing 28.
 * Requiring the second load immediately after the carry branch limits this
 * to the normal `x < low || x > high` lowering. */
static int pass_preserve_ix_word_across_signed_range(void)
{
    int i;
    int changed = 0;
    static int label_counter;

    for (i = 1; i + 8 < nlines; ++i) {
        char mnemonic[8], cond[8], target[128];
        int offset;
        int second_offset;
        int branch = -1;
        int second_branch = -1;
        int scan;

        if (!peep_parse_ld_hl_ix_pair(i, &offset))
            continue;
        for (scan = i + 2; scan < nlines && scan <= i + 14; ++scan) {
            const PeepLineInfo *info;

            if (scan > i + 2 && eq(scan - 1, "sbc hl,de") &&
                parse_carry_branch(lines[scan], mnemonic, cond, target) &&
                !strcmp(cond, "c")) {
                branch = scan;
                break;
            }
            if (starts_label(lines[scan]) || line_is_call_or_rst(lines[scan]) ||
                line_clobbers_bc(lines[scan]))
                break;
            info = peep_line_info(scan);
            if (!info ||
                (info->effects.unknown && !eq(scan, "ex de,hl")) ||
                info->effects.control_flow ||
                ((info->effects.reads | info->effects.writes) & PEEP_REG_SP))
                break;
        }
        if (branch < 0 || branch + 2 >= nlines ||
            !peep_parse_ld_hl_ix_pair(branch + 1, &second_offset) ||
            second_offset != offset)
            continue;
        for (scan = branch + 3;
             scan < nlines && scan <= branch + 16; ++scan) {
            char second_mnemonic[8], second_cond[8], second_target[128];

            if (scan > branch + 3 && eq(scan - 1, "sbc hl,de") &&
                parse_carry_branch(lines[scan], second_mnemonic,
                                   second_cond, second_target) &&
                (!strcmp(second_cond, "c") ||
                 !strcmp(second_cond, "nc"))) {
                int same_exit = !strcmp(second_cond, "c") &&
                                !strcmp(second_target, target);
                int complementary_fallthrough = 0;

                if (!strcmp(second_cond, "nc") && scan + 1 < nlines) {
                    char exit_label[160];

                    sprintf(exit_label, "%s:", target);
                    complementary_fallthrough = eq(scan + 1, exit_label);
                }
                if (same_exit || complementary_fallthrough) {
                    second_branch = scan;
                    break;
                }
            }
            if (starts_label(lines[scan]) ||
                line_is_call_or_rst(lines[scan]))
                break;
        }
        if (second_branch < 0)
            continue;
        {
            char local_label[32];
            char branch_line[64];
            char target_line[160];

            sprintf(local_label, "LR%d", label_counter++);
            sprintf(branch_line, "jp nc,%s", local_label);
            sprintf(target_line, "jp %s", target);
            replace1_tagged(branch, branch_line,
                            "preserve_ix_word_signed_range");
            replace1(branch + 1, "pop hl");
            replace1(branch + 2, target_line);
            strcat(local_label, ":");
            insert_line(branch + 3, local_label);
            insert_line_tagged(branch + 4, "pop hl",
                               "preserve_ix_word_signed_range");
            insert_line_tagged(i + 2, "push hl",
                               "preserve_ix_word_signed_range");
        }
        changed = 1;
        i += 5;
    }
    return changed;
}

int main(int argc, char **argv)
{
    int changed;
    int passes;
    const char *infile = NULL;
    const char *outfile = NULL;
    int ai;

    if (argc == 2 && strcmp(argv[1], "--version") == 0) {
        printf("dccpeep %s\n", DCC_BUILD_VERSION);
        return 0;
    }

    peep_context_init();

    for (ai = 1; ai < argc; ++ai) {
        if (strcmp(argv[ai], "-Os") == 0) {
            peep_context.options.optimize_size = 1;
        } else if (strcmp(argv[ai], "-Ot") == 0) {
            peep_context.options.optimize_size = 0;
        } else if (strcmp(argv[ai], "-fstats") == 0) {
            peep_context.options.stats_enabled = 1;
        } else if (strcmp(argv[ai], "-closed-program") == 0) {
            peep_context.options.closed_program = 1;
        } else if (infile == NULL) {
            infile = argv[ai];
        } else if (outfile == NULL) {
            outfile = argv[ai];
        } else {
            infile = NULL;
            break;
        }
    }
    if (infile == NULL || outfile == NULL) {
        fprintf(stderr,
            "usage: dccpeep [-Ot|-Os] [-fstats] [-closed-program] input.mac output.mac\n");
        return 1;
    }

    read_file(infile);
    peep_report_register_directives();
    capture_original_extrns();
    collect_names(&fastcall_names);
    collect_names(&volatile_names);

    /* Needed by pass_walk_row_cached_float_index: a call to another
     * function in this same file that itself gets a loop promoted to IY
     * would silently stomp this one's live value if that collision were
     * not checked; see scan_local_func_labels's own comment for the
     * tests/too.c regression this exact check exists to prevent. */
    scan_local_func_labels();

    static const PeepPass fixed_point_passes[] = {
        { "pass_elim_dead_hl_save", pass_elim_dead_hl_save, 0 },
        { "pass_once", pass_once, 0 },
        { "pass_byte_minmax_patterns", pass_byte_minmax_patterns, 0 },
        { "pass_dead_hl_load_before_ldhl", pass_dead_hl_load_before_ldhl, 0 },
        { "pass_word_load_push_de_call", pass_word_load_push_de_call, 0 },
        { "pass_word_load_push_de_call_mir", pass_word_load_push_de_call_mir, 0 },
        { "pass_long_load_push_no_ex_call", pass_long_load_push_no_ex_call, 0 },
        { "pass_cp_zero_to_or_a", pass_cp_zero_to_or_a, 0 },
        { "pass_hl_cmp_zero_to_or_hl", pass_hl_cmp_zero_to_or_hl, 0 },
        { "pass_signed_cmp_const_low0_mir", pass_signed_cmp_const_low0_mir, 0 },
        { "pass_fold_signed_cmp_via_bytes", pass_fold_signed_cmp_via_bytes, 0 },
        { "pass_word_zero_test_via_mem", pass_word_zero_test_via_mem, 0 },
        { "pass_narrow_byte_and_mask_to_bool", pass_narrow_byte_and_mask_to_bool, 0 },
        { "pass_narrow_byte_not_to_bool", pass_narrow_byte_not_to_bool, 0 },
        { "pass_collapse_word_shift_right_byte_boundary", pass_collapse_word_shift_right_byte_boundary, 0 },
        { "pass_fold_xor_byte_shift", pass_fold_xor_byte_shift, 0 },
        { "pass_narrow_ix_byte_sub_via_stack", pass_narrow_ix_byte_sub_via_stack, 0 },
        { "pass_zeroext_byte_cmp_const", pass_zeroext_byte_cmp_const, 0 },
        { "pass_elim_redundant_ld_a_reg", pass_elim_redundant_ld_a_reg, 0 },
        { "pass_dedup_ix_pair_reload_store", pass_dedup_ix_pair_reload_store, 0 },
        { "pass_minmax_return_score_in_a", pass_minmax_return_score_in_a, 0 },
        { "pass_minmax_elim_label_reload", pass_minmax_elim_label_reload, 0 },
        { "pass_and1_ix_to_bit", pass_and1_ix_to_bit, 0 },
        { "pass_winner_check_dec_a", pass_winner_check_dec_a, 0 },
        { "pass_minmax_pack_frame", pass_minmax_pack_frame, 0 },
        { "pass_minmax_reuse_dead_move_slot", pass_minmax_reuse_dead_move_slot, 0 },
        { "pass_base_index_addr", pass_base_index_addr, 0 },
        { "pass_fold_hl_base_const_offset", pass_fold_hl_base_const_offset, 0 },
        { "pass_fold_hl_label_word_deref", pass_fold_hl_label_word_deref, 0 },
        { "pass_ix_array_word_addr", pass_ix_array_word_addr, 0 },
        { "pass_ix_array_byte_addr", pass_ix_array_byte_addr, 0 },
        { "pass_byte_for_counter_to_reg_c", pass_byte_for_counter_to_reg_c, 0 },
        { "pass_store_word_const_hl", pass_store_word_const_hl, 0 },
        { "pass_remove_unreferenced_labels", pass_remove_unreferenced_labels, 0 },
        { "pass_cond_skip_shortcut", pass_cond_skip_shortcut, 0 },
        { "pass_ix_frame_ptr_load", pass_ix_frame_ptr_load, 0 },
        { "pass_ix_frame_ptr_load_deadd", pass_ix_frame_ptr_load_deadd, 0 },
        { "pass_hoist_index_ptr_to_bc", pass_hoist_index_ptr_to_bc, 0 },
        { "pass_walk_row_cached_float_index", pass_walk_row_cached_float_index, 0 },
        { "pass_elim_ex_de_hl_before_ix_store", pass_elim_ex_de_hl_before_ix_store, 0 },
        { "pass_elim_redundant_pop_push", pass_elim_redundant_pop_push, 0 },
        { "pass_elim_zero_add_hl", pass_elim_zero_add_hl, 0 },
        { "pass_elim_zero_add_via_stack", pass_elim_zero_add_via_stack, 0 },
        { "pass_const_hl_doubles", pass_const_hl_doubles, 0 },
        { "pass_fold_const_sub_via_stack", pass_fold_const_sub_via_stack, 0 },
        { "pass_strlen_byte_counter", pass_strlen_byte_counter, 0 },
        { "pass_ix_pair_load_to_de", pass_ix_pair_load_to_de, 0 },
        { "pass_widen_byte_in_de", pass_widen_byte_in_de, 0 },
        { "pass_bc_pair_load_to_de", pass_bc_pair_load_to_de, 0 },
        { "pass_ix_byte_load_to_de", pass_ix_byte_load_to_de, 0 },
        { "pass_remove_ix_store_reload_hl", pass_remove_ix_store_reload_hl, 0 },
        { "pass_bool_from_cmp", pass_bool_from_cmp, 0 },
        { "pass_elim_dead_ix_stores", pass_elim_dead_ix_stores, 0 },
        { "pass_remove_ix_store_reload_a", pass_remove_ix_store_reload_a, 0 },
        { "pass_a_tracks_ix_byte", pass_a_tracks_ix_byte, 0 },
        { "pass_elim_redundant_ld_h_zero", pass_elim_redundant_ld_h_zero, 0 },
        { "pass_skip_ix_reload_across_label", pass_skip_ix_reload_across_label, 0 },
        { "pass_branch_over_jump", pass_branch_over_jump, 0 },
        { "pass_jump_thread", pass_jump_thread, 0 },
        { "pass_jp_to_plain_ret", pass_jp_to_plain_ret, 0 },
        { "pass_call_to_tail_jp", pass_call_to_tail_jp, 0 },
        { "pass_const_divmod_helpers", pass_const_divmod_helpers, 0 },
        { "pass_mulu_const", pass_mulu_const, 0 },
        { "pass_cache_global_word_field_reload", pass_cache_global_word_field_reload, 0 },
        { "pass_cache_global_word_reload", pass_cache_global_word_reload, 0 },
        { "pass_aggregate_swap_ldir", pass_aggregate_swap_ldir, 0 },
        { "pass_elim_redundant_cache_reload", pass_elim_redundant_cache_reload, 0 },
        { "pass_cache_global_array_word_reload", pass_cache_global_array_word_reload, 0 },
        { "pass_regional_word_loop_var_to_reg_bc", pass_regional_word_loop_var_to_reg_bc, 0 },
        { "pass_udivmod_byte_remainder_spill", pass_udivmod_byte_remainder_spill, 0 },
        { "pass_word_loop_var_to_reg_bc", pass_word_loop_var_to_reg_bc, 0 },
        { "pass_narrow_bc_loop_bound_to_reg_c", pass_narrow_bc_loop_bound_to_reg_c, 0 },
        { "pass_byte_loop_var_to_reg_c", pass_byte_loop_var_to_reg_c, 0 },
        { "pass_elim_redundant_iy_hl_copyback", pass_elim_redundant_iy_hl_copyback, 0 },
        { "pass_elim_redundant_hl_de_stack_shuffle", pass_elim_redundant_hl_de_stack_shuffle, 0 },
        { "pass_ix_zero_store_before_hl_overwrite", pass_ix_zero_store_before_hl_overwrite, 0 },
        { "pass_push_cached_bc_before_hl_overwrite", pass_push_cached_bc_before_hl_overwrite, 0 },
        { "pass_push_iy_call_argument_direct", pass_push_iy_call_argument_direct, 0 },
        { "pass_push_hl_pop_de_to_ex", pass_push_hl_pop_de_to_ex, 0 },
        { "pass_combine_hl_constant_adds", pass_combine_hl_constant_adds, 0 },
        { "pass_ix_offset_word_load_direct", pass_ix_offset_word_load_direct, 0 },
        { "pass_iy_restore_ix_word_direct_de", pass_iy_restore_ix_word_direct_de, 0 },
        { "pass_add_hl_immediate_direct_de", pass_add_hl_immediate_direct_de, 0 },
        { "pass_labels", pass_labels, 0 },
    };
    size_t fixed_pass_count = sizeof(fixed_point_passes) / sizeof(fixed_point_passes[0]);
    size_t pass_index;

    passes = 0;
    do {
        changed = 0;
        for (pass_index = 0; pass_index < fixed_pass_count; ++pass_index) {
            const PeepPass *pass = &fixed_point_passes[pass_index];
            if (run_counted_pass(pass->name, pass->run))
                changed = 1;
        }
        passes++;
        peep_context.stats.iterations = passes;
    } while (changed && passes < 30);

    /* Widen the local-alloc "ld hl,-N / add hl,sp / ld sp,hl" -> N x "dec sp"
     * rewrite to N=3/4 (peep_pass_once.c's pass_once already handles N=1/2
     * inside the fixed-point loop above). This MUST run only after the
     * fixed-point loop has fully converged: function-specific frame-shrink
     * passes inside that loop (pass_shrink_minmax_frame3_after_score_cache,
     * pass_shrink_minmax_frame2_after_loop_ctr_b) look for the exact
     * "ld hl,-4"/"ld hl,-3" text once they have proven the corresponding
     * (ix-N) slot is dead, and each such reduction may only become provable
     * on a later fixed-point iteration than the one where the allocation
     * first appears at that size. Running this widening inside the
     * fixed-point loop (even positioned after those two passes) still let it
     * consume "ld hl,-3" on an iteration where the frame had *just* been
     * shrunk from -4 to -3 but the (ix-3) elimination the -3-to-2 shrink
     * depends on had not yet converged that same iteration, permanently
     * blocking the deeper shrink - confirmed via ttt.c's _MinMax settling at
     * an unnecessary 3-byte frame instead of its true 2-byte minimum. Placed
     * here, after every such shrink opportunity is fully exhausted, it only
     * ever fires on allocations that are already at their true minimum
     * size. */
    RUN_PASS(pass_local_alloc_wide);

    /* General signed-compare constant-bias fold runs once after the main loop
     * converges.  It rewrites a signed 16-bit compare against a constant
     * (ld de,CONST + a 6-instruction xor-80h bias) into the already-biased
     * immediate plus a 3-instruction bias, deleting the constant's runtime
     * bias.  It MUST run after convergence: structural passes such as
     * pass_ldir_memset and pass_stride_loop_to_ptr recognise loops by their
     * canonical biased-compare shape, so folding earlier would hide those
     * loops and block far larger wins.  The fold is purely local (no control
     * flow change), so a single pass suffices; pass_labels tidies up.
     *
     * Time-mode only: under -Os the opt_size stub passes below factor the
     * whole 6-line bias sequence into a shared "call" stub, which is smaller
     * than this inline fold.  Folding here would defeat that, so restrict the
     * fold to -Ot where trading shared code size for fewer inline instructions
     * is the goal. */
    if (!peep_context.options.optimize_size && RUN_PASS(pass_signed_cmp_const_bias_fold))
        RUN_PASS(pass_labels);
    /* MIR-shape counterpart of the fold just above - see that pass's
     * comment for what differs and why neither pattern matches the other's
     * shape. Same placement (once, post-convergence, time-mode only) for
     * the same reason: it must not run before loop-recognizing structural
     * passes have had a chance to see the un-folded comparison. */
    if (!peep_context.options.optimize_size && RUN_PASS(pass_signed_cmp_const_bias_fold_mir))
        RUN_PASS(pass_labels);
    if (!peep_context.options.optimize_size && RUN_PASS(pass_signed_zero_branch))
        RUN_PASS(pass_labels);

    /* pass_defer_global_push_reload runs once here for the same reason as
     * pass_cache_ix_local_word_reload just below (see that pass's own call
     * site comment): both are structural rewrites whose own precondition
     * can be satisfied on an earlier main-loop iteration than a more
     * specific pass's precondition is, so both need to wait until every
     * loop-recognizing pass in the main loop has already fully converged.
     * Placed before pass_cache_ix_local_word_reload rather than after:
     * removing a push/pop pair here can only ever shrink the text between
     * two occurrences of a repeated ix-relative reload, never introduce a
     * new hazard between them (push/pop are not hazards to
     * pass_cache_ix_local_word_reload's own segmentation - see that pass's
     * shared line_clobbers_bc comment), so running first here can only
     * help that pass find a segment it would have found anyway, never hurt
     * it. Purely local (no control flow change, and it only ever removes
     * instructions), so a single pass suffices; pass_labels tidies up. */
    if (RUN_PASS(pass_defer_global_push_reload)) {
        RUN_PASS(pass_push_hl_pop_de_to_ex);
        RUN_PASS(pass_labels);
    }

    /* pass_cache_ix_local_word_reload runs once here, after the main loop
     * converges, for the same reason pass_signed_cmp_const_bias_fold does
     * (see its own comment just above): a structural, loop-recognizing pass
     * - pass_cpir here, rather than pass_ldir_memset/pass_stride_loop_to_ptr
     * - needs to see a loop's canonical, untouched shape, and this pass's
     * own precondition (>= 3 occurrences of a repeated ix-relative reload in
     * one hazard-free span) can already be satisfied on an EARLIER main-loop
     * iteration than pass_cpir's own precondition is, if pass_cpir needs
     * some other pass's change first. Since both ran inside the same shared
     * fixed-point loop, this pass could - and, confirmed as a real, measured
     * regression on tests/tcpirlp.c, did - claim the loop pointer's repeated
     * reload before pass_cpir was ready, permanently blocking pass_cpir from
     * ever replacing the whole loop with a single hardware CPIR instruction,
     * a far bigger win than this pass's own per-reload saving; simply
     * reordering the two calls within the shared loop did not help, since
     * the problem isn't which one runs first on a given iteration but that
     * this pass's own turn can come on an iteration earlier than pass_cpir's
     * first eligible one. Moving it here - after every structural,
     * loop-recognizing pass in the main loop has already fully converged -
     * closes that gap the same way the bias fold's own move here already
     * does for pass_ldir_memset/pass_stride_loop_to_ptr. Purely local (no
     * control flow change), so a single pass suffices; pass_labels tidies
     * up. */
    RUN_PASS(pass_leaf_frame_word_update);
    RUN_PASS(pass_leaf_mirrored_word_cache);
    RUN_PASS(pass_wide_frame_mask_test);
    RUN_PASS(pass_wide_frame_shift_in_place);
    RUN_PASS(pass_cache_leaf_local_word);
    if (RUN_PASS(pass_cache_ix_local_word_reload))
        RUN_PASS(pass_labels);

    /* pass_ix_word_zero_test_via_mem consumes the same "ld l,(ix-N)/ld
     * h,(ix-(N-1))" reload text pass_cache_ix_local_word_reload just above
     * matches for its own, more valuable BC-caching transformation across
     * repeated reloads of the same local - confirmed as a real, measured
     * regression on tests/tvlapk.c when this ran earlier in the shared
     * fixed-point loop (claiming a segment's first reload, the one that
     * would have become the cache's own establishing point, permanently
     * blocking the cache for that local's other reloads in the same
     * segment). Purely local like every other pass in this section, so a
     * single pass suffices with no pass_labels follow-up. */
    RUN_PASS(pass_scalar_word_roundtrips);
    RUN_PASS(pass_cache_leaf_word_argument);
    RUN_PASS(pass_ix_word_zero_test_via_mem);

    RUN_PASS(pass_cache_ix_long_param_reload);
    RUN_PASS(pass_preserve_ix_pointer_compare);

    /* pass_cond_jp_to_cond_ret is deliberately not in the shared fixed-point
     * table above, for the same reason documented on pass_cache_ix_local_
     * word_reload and pass_small_const_incr_carry_skip just above: it fires
     * on almost any "jp/jr cc,LABEL" whose target is a bare ret, so run in
     * that shared loop it claims the pattern pass_preserve_ix_pointer_
     * compare above needs (confirmed as a real, measured regression: it
     * converted "jp nc,L1" straight to "ret nc" before preserve_ix_pointer_
     * compare ever got a chance to see the original jump and swap the
     * compare's operands so the IX-relative pointer survives the compare
     * without a reload - a bigger win this pass would otherwise steal
     * before it exists). Running it here, after every specialized pass in
     * this section that depends on an original conditional-jump shape has
     * already had its turn, still lets it clean up whatever those passes
     * leave behind - including a fresh "jr cc,LABEL" that preserve_ix_
     * pointer_compare's own rewrite just introduced. Unlike pass_labels
     * elsewhere in this file (which only collapses an adjacent-label
     * chain), a label this pass orphans is typically a lone return label
     * with an ordinary instruction - not another label - right after it,
     * so pass_remove_unreferenced_labels is what actually clears it; without
     * that call the orphaned label lingers into a second dccpeep run,
     * breaking the fixture suite's idempotency check even though this run's
     * own output was already correct. Removing that label can also leave a
     * now-unlabeled ret sitting directly after an unconditional jp/jr (the
     * label used to separate them) - genuinely unreachable code that only
     * pass_once's own try_unreachable_after_jump_at check deletes; without
     * re-running it here too, that dead ret also lingers into a second run,
     * the same idempotency problem one step further down. */
    if (RUN_PASS(pass_cond_jp_to_cond_ret)) {
        RUN_PASS(pass_remove_unreferenced_labels);
        RUN_PASS(pass_once);
        RUN_PASS(pass_labels);
    }

    if (RUN_PASS(pass_ix_word_small_eq_chain))
        RUN_PASS(pass_labels);

    /* pass_small_const_incr_carry_skip runs once here, for the same reason
     * as pass_cache_ix_local_word_reload just above (see that pass's own
     * call site comment, and this pass's own for which structural,
     * loop-recognizing pass in the main loop it would otherwise steal a
     * pattern from before that pass is ready): pass_stride_loop_to_ptr
     * looks for the exact same "index reload / add stride / store back"
     * shape this pass rewrites, as part of a larger loop transformation
     * that saves far more than this pass's own per-increment saving would.
     * Placed before frame elimination since an ix-relative local is this
     * pass's whole precondition. Introduces new control flow (a
     * conditional jump and a label) unlike every other pass placed in
     * this post-convergence section, all of which are pure substitutions -
     * still safe to run once here rather than in the main loop's own
     * fixed point, since it only ever shortens the exact span it matches
     * and never changes what any label anywhere else in the file targets;
     * pass_labels tidies up regardless. */
    if (RUN_PASS(pass_small_const_incr_carry_skip))
        RUN_PASS(pass_labels);

    if (!peep_context.options.optimize_size &&
        RUN_PASS(pass_inline_vm_pop_two_helper))
        RUN_PASS(pass_labels);

    if (RUN_PASS(pass_promote_ix_pointer_to_iy)) {
        RUN_PASS(pass_remove_unreferenced_labels);
        RUN_PASS(pass_labels);
    }

    while (RUN_PASS(pass_cache_mutable_ix_pointer_in_iy)) {
        RUN_PASS(pass_remove_unreferenced_labels);
        RUN_PASS(pass_labels);
    }
    RUN_PASS(pass_elim_redundant_iy_hl_copyback);

    RUN_PASS(pass_fold_wide_iy_increment);

    /* This short-span EXX cache runs post-convergence for the same reason as
     * pass_cache_ix_local_word_reload: earlier structural rewrites can expose
     * its store/reload shape. It is purely local, so one pass suffices. */
    if (RUN_PASS(pass_cache_ix_spill_via_exx))
        RUN_PASS(pass_labels);

    /* Run frame elimination after all other passes have converged, then
     * clean up any newly unreferenced labels created by the removal.
     *
     * Important: pass_jp_to_plain_ret() must also run after frame elimination.
     * Before this point, a return label in a frameless helper may still look like:
     *
     *     Lret:
     *         ld sp,ix
     *         pop ix
     *         ret
     *
     * so the earlier main-loop pass correctly refuses to replace jp Lret with
     * ret.  pass_elim_ix_frame() can then collapse that label to a plain ret,
     * creating exactly the pattern jp_to_plain_ret is meant to remove.
     *
     * The same reasoning applies to pass_call_to_tail_jp(): a "call FUNC"
     * that used to be followed by "ld sp,ix / pop ix / ret" can, once frame
     * elimination proves that IX frame unnecessary and collapses the
     * epilogue to a plain ret, become exactly the "call FUNC" / "ret"
     * adjacency that pass turns into a tail call. pass_cond_jp_to_cond_ret()
     * is the same story once more: a conditional jump to that same
     * newly-collapsed label only now looks like a plain "ret" to it. */
    /* First give frame elimination the fewest (ix+d) uses to deal with.
     * Immediate constant stores go first: value reuse would otherwise keep
     * one constant register pair alive across several of them. */
    if (RUN_PASS(pass_frame_values)) {
        RUN_PASS(pass_remove_unreferenced_labels);
        RUN_PASS(pass_labels);
    }
    {
        int frames_removed = RUN_PASS(pass_elim_dead_leaf_allocation);
        frames_removed |= RUN_PASS(pass_elim_ix_frame);

        /* Frames whose only IX uses are parameter reads become SP-relative
         * loads; this needs the final push/pop shape, so it also runs after
         * convergence. */
        frames_removed |= RUN_PASS(pass_leaf_return_argument_without_frame);
        frames_removed |= RUN_PASS(pass_elim_param_only_ix_frame);
        if (frames_removed) {
            RUN_PASS(pass_jp_to_plain_ret);
            RUN_PASS(pass_cond_jp_to_cond_ret);
            RUN_PASS(pass_call_to_tail_jp);
            RUN_PASS(pass_remove_unreferenced_labels);
            RUN_PASS(pass_once);
            RUN_PASS(pass_labels);
        }
    }
    RUN_PASS(pass_forward_byte_through_a);

    /* Runs after every effects-model consumer: `ex` is opaque to that
     * model, so pass_push_hl_pop_de_to_ex emitted a register copy
     * instead and left this final 4 T-state tightening for here. */
    if(RUN_PASS(pass_inline_loop_counter_guard)) {
        RUN_PASS(pass_jp_to_jr);
        RUN_PASS(pass_labels);
    }

    RUN_PASS(pass_scalar_word_roundtrips);
    RUN_PASS(pass_de_copy_before_pop_hl_to_ex);

    /* Convert remaining framed prologues/epilogues to shared stub calls.
     * Runs after frame elimination so only functions that genuinely need IX
     * are transformed.  A follow-up branch/label pass collapses any return
     * labels that now just contain "jp __lve" into direct jumps. */
    if (peep_context.options.optimize_size && RUN_PASS(pass_shared_frame_stubs)) {
        RUN_PASS(pass_branch_over_jump);
        RUN_PASS(pass_labels);
    }

    /* Load-arg stubs and frame-pointer copy stub run last: they remove "ix"
     * text from lines, so they must not run before pass_elim_ix_frame (which
     * uses that text to detect live frame usage). */
    if (peep_context.options.optimize_size) {
        RUN_PASS(pass_larg_stubs);
        RUN_PASS(pass_phix_stub);
        RUN_PASS(pass_lvar_stubs);
        RUN_PASS(pass_svar_stubs);
        /* Generic sequence stubs: run after all other passes so that more
         * specific transforms (pass_e_signed_le_zero, pass_signed_cmp_small_const,
         * pass_once "and1_bool", etc.) have already fired on sub-patterns.
         *
         * Perf/size tradeoffs measured on lzpack with lzcost_t change applied
         * (baseline: 31360 bytes, 3017M cycles on wumpus.com).
         * Each stub adds 27 T-states call/ret overhead per dynamically executed site.
         *
         *   pass_icmp_stub:  -251 bytes, +1.8% perf (52 sites, hot: ~86k exec/site)
         *   pass_sxde_stub:  -130 bytes, ~0%   perf (68 sites, cold)
         *   pass_sxhl_stub:  - 46 bytes, ~0%   perf (51 sites, cold)
         *   pass_wand_stub:  -200 bytes, +5%   perf (69 sites, hot: ~85k exec/site)
         *   pass_ldwl_stub:  -231 bytes, +8%   perf (236 sites, warm: ~40k exec/site)
         */
        /* Fold "ld hl,ADDR / push hl / call __laX/__lvX / ex de,hl / pop hl / store"
         * into "call __laX/__lvX / ld (ADDR),hl" using Z80 direct-store.
         * Must run after larg/lvar stubs have produced the "call __laX" form.
         * Saves 6 bytes per site, no perf cost.  ~10 sites on lzpack. */
        RUN_PASS(pass_larg_direct_store);
        RUN_PASS(pass_icmp_stub);
        RUN_PASS(pass_sxde_stub);
        RUN_PASS(pass_sxhl_stub);
        /* Enable for more size at some perf cost: */
#if 1
        RUN_PASS(pass_wand_stub);    /* -200 bytes, +5% perf */
        RUN_PASS(pass_ldwl_stub);    /* -231 bytes, +8% perf */
#endif
    }

    pass_fix_divmod_extrns();
    pass_fix_mulu_extrn();
    pass_fix_missing_extrns();

    /* Final cleanup: drop dead 16-bit reloads, then relax in-range absolute
     * jumps to relative jumps.  Both run after every structural pass so they
     * only tidy the settled instruction stream; dead-load removal first since
     * it shrinks code and can bring more branches into jr range. */
    RUN_PASS(pass_elim_dup_iy_field_capture);
    RUN_PASS(pass_dup_ix_load_to_reg_copy);
    RUN_PASS(pass_preserve_ix_word_across_signed_range);
    RUN_PASS(pass_fold_const_sign_extend);
    RUN_PASS(pass_narrow_dead_h_constant);
    RUN_PASS(pass_narrow_indirect_byte_store);
    RUN_PASS(pass_narrow_indirect_byte_store_after_exchange);
    do {
        changed = 0;
        if (RUN_PASS(pass_scalar_word_roundtrips))
            changed = 1;
        if (RUN_PASS(pass_add_hl_immediate_direct_de))
            changed = 1;
        if (RUN_PASS(pass_combine_hl_constant_adds))
            changed = 1;
        if (RUN_PASS(pass_elim_dead_register_loads))
            changed = 1;
        if (RUN_PASS(pass_remove_ix_store_reload_hl))
            changed = 1;
    } while (changed);
    RUN_PASS(pass_sink_zero_h_below_byte_branch);
    RUN_PASS(pass_elim_dead_epilogue_cleanup_pops);
    RUN_PASS(pass_elim_redundant_carry_clear);
    RUN_PASS(pass_elim_dead_reg16_reload);
    RUN_PASS(pass_ix_high_byte_copy_reuse);
    RUN_PASS(pass_reuse_spilled_hl_address);
    RUN_PASS(pass_elim_redundant_iy_hl_copyback);
    RUN_PASS(pass_ix_const_store_when_hl_dead);
    if (RUN_PASS(pass_sieve_count_in_iy)) {
        RUN_PASS(pass_remove_unreferenced_labels);
        RUN_PASS(pass_labels);
    }
    RUN_PASS(pass_iy_to_hl_copies);
    RUN_PASS(pass_unused_iy_save);
    /* Before jp_to_jr, which decides each retargeted jump's final form. */
    if (RUN_PASS(pass_loop_edge_skip_reload))
        RUN_PASS(pass_labels);
    /* After everything that recognizes loops, before their jumps are sized. */
    if (!peep_context.options.optimize_size) {
        if (RUN_PASS(pass_small_const_incr_carry_skip))
            RUN_PASS(pass_labels);
        if (RUN_PASS(pass_rotate_loops))
            RUN_PASS(pass_remove_unreferenced_labels);
    }
    RUN_PASS(pass_jp_to_jr);
    /* Deliberately after jp_to_jr: this pass emits a mostly-taken backward
     * conditional loop edge, for which JP cc is 10T versus JR cc's 12T. */
    RUN_PASS(pass_affine_byte_store_loop);
    RUN_PASS(pass_affine_byte_compare_loop);
    RUN_PASS(pass_wide_result_store_through_ix_pointer);
    /* Last of all, so every structural pass has had its chance at a push/pop
     * pair first. The copy is the same size as the pair, so the jr choices
     * made above stay valid; the ex rewrite only shrinks code. */
    if (RUN_PASS(pass_push_hl_pop_pair_to_copy))
        RUN_PASS(pass_de_copy_before_pop_hl_to_ex);
    /* General cleanup of what the shape-matching passes above left behind.
     * It must not run earlier: it would change shapes they look for. */
    do {
        while (RUN_PASS(pass_register_values) && RUN_PASS(pass_frame_values))
            ;
        /* Its two adjacent reloads may only now have come together. */
        changed = RUN_PASS(pass_preserve_ix_word_across_signed_range);
        if (changed)
            RUN_PASS(pass_jp_to_jr);
    } while (changed);
    /* Joined loads show the stages above more. Each round makes the program
     * shorter, and few rounds find anything. */
    while (RUN_PASS(pass_combine_loads) && RUN_PASS(pass_register_values))
        ;
    RUN_PASS(pass_drop_arguments);

    /* Machine-level register-allocation census on the exact final line stream
     * that is about to be written, so reported line numbers correlate with
     * .PRN/profile annotations. Frameless functions have no `(ix+n)` traffic
     * worth analysing anyway. Analysis-only; -fstats prints the summary, and
     * DCCPEEP_FRAME_REPORT additionally prints each candidate endpoint. */
    if (peep_context.options.stats_enabled ||
        getenv("DCCPEEP_FRAME_REPORT") != NULL)
        peep_frame_alloc_analyze();

    write_file(outfile);
    if (peep_context.options.stats_enabled)
        report_stats(passes);
    return 0;
}
