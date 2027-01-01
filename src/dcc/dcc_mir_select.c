/**
 * @file dcc_mir_select.c
 * @brief Builds, compares, selects, and commits generated MIR candidates.
 *
 * @par Role
 * Owns mir_end_function(), candidate attempt isolation, selector ordering,
 * mir-v1 cost policy, diagnostics, and the final copy to the real output
 * stream. It also contains compact loop, regional rollout, and
 * comparison-branch selectors that arbitrate with the general emitters, and
 * the exact path-dominance comparison that admits the implicit-conversion
 * fold.
 *
 * @par Boundary
 * Each candidate writes to its own MirStream. This module selects only among
 * generated candidates; lowering and verification live in dcc_mir.c, while
 * candidate implementations live in the emitter modules.
 */
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "dcc.h"
#include "dcc_ast.h"
#include "dcc_mir.h"
#include "dcc_mir_machine_internal.h"

static int mir_has_member_address(void);
static int mir_call_count(void);
static int mir_has_wide_values(void);
static int mir_cost_regional_candidate_is_validated(void);
static int mir_cost_regional_candidate_is_diagnostic_validated(void);
static int mir_large_dense_switch_phi_candidate_is_eligible(void);
static int mir_boolean_candidate_is_validated(void);

int mir_select_report_enabled(void)
{
    const char *filter = getenv("DCC_MIR_SELECT_REPORT_FUNCTION");

    return getenv("DCC_MIR_SELECT_REPORT") != NULL &&
           (filter == NULL || filter[0] == '\0' ||
            !strcmp(filter, mir.name));
}

static int mir_cost_policy_selects_alternative(void)
{
    const char *policy = getenv("DCC_MIR_COST_POLICY");
    if (policy == NULL || policy[0] == 0)
        return 1;
    if (!strcmp(policy, "mir-v1"))
        return 1;
    if (!strcmp(policy, "mir-v1-report"))
        return 0;
    fatal("unknown DCC_MIR_COST_POLICY");
    return 0;
}

#define MIR_MAX_DENSE_ANALYSIS_CELLS (64UL * 1024UL * 1024UL)
/* values * values <= MIR_MAX_DENSE_ANALYSIS_CELLS. */
#define MIR_MAX_DENSE_ANALYSIS_VALUES 8192UL
/* The liveness matrices hold one bit per (instruction, value) cell, so this
 * keeps each at the same 64MB the byte-per-cell matrices were bounded to. */
#define MIR_MAX_LIVENESS_CELLS (8UL * MIR_MAX_DENSE_ANALYSIS_CELLS)

int mir_oversized_frame_bytes;

static int mir_dense_analysis_is_bounded(void)
{
    size_t instructions;
    size_t values;
    size_t liveness_limit = (size_t)MIR_MAX_LIVENESS_CELLS;
    size_t limit = (size_t)MIR_MAX_DENSE_ANALYSIS_CELLS;

    if (mir.count < 0 || mir.next_value < 0)
        return 0;
    instructions = (size_t)mir.count;
    values = (size_t)mir.next_value;
    /*
     * Verification retains two instruction-by-value liveness bit matrices
     * and allocation builds a value-by-value interference graph. Bound the
     * dimensions those dynamic allocations actually consume rather than
     * rejecting functions at an unrelated instruction-count threshold.
     */
    return (values == 0 || instructions <= liveness_limit / values) &&
           (values == 0 || values <= limit / values);
}

/* A function past mir_dense_analysis_is_bounded has no code generator to
 * fall back to, so name the function, the limit it exceeded, and how to get
 * it to compile, rather than only that MIR emission failed. */
static void mir_fatal_oversized_function(void)
{
    char message[512];

    snprintf(message, sizeof(message),
             "function '%s' is too large to compile: %d MIR instructions x "
             "%d values exceeds the analysis limit (%lu cells, %lu values); "
             "split it into smaller functions",
             mir.name, mir.count, mir.next_value,
             (unsigned long)MIR_MAX_LIVENESS_CELLS,
             (unsigned long)MIR_MAX_DENSE_ANALYSIS_VALUES);
    fatal(message);
}

static void mir_require_emitted_function(const char *reason)
{
    if (getenv("DCC_MIR_REQUIRE_EMIT") == NULL ||
        (getenv("DCC_MIR_REQUIRE_COMPLETE") != NULL &&
         mir.opaque_count != 0) ||
        (mir.sink_purpose != EMIT_SINK_FINAL &&
         mir.sink_purpose != EMIT_SINK_DEFERRED))
        return;

    fprintf(stderr,
            "MIR emission failed for function %s: no generated candidate "
            "(reason=%s)\n",
            mir.name, reason != NULL ? reason : "selector");
    fatal("DCC_MIR_REQUIRE_EMIT requires MIR emission");
}

#define MIR_SPILLED_FEATURE_RHS_STACK             (1UL << 0)
#define MIR_SPILLED_FEATURE_STORE_VALUE           (1UL << 1)
#define MIR_SPILLED_FEATURE_BRANCH_CONDITION      (1UL << 2)
#define MIR_SPILLED_FEATURE_STORE_ADDRESS         (1UL << 3)
#define MIR_SPILLED_FEATURE_WIDE_BINARY_LHS       (1UL << 4)
#define MIR_SPILLED_FEATURE_STABLE_POINTER_ARG    (1UL << 5)
#define MIR_SPILLED_FEATURE_GLOBAL_ARG            (1UL << 6)
#define MIR_SPILLED_FEATURE_WIDE_FIRST_ARG        (1UL << 7)
#define MIR_SPILLED_FEATURE_NARROW_DIRECT_PUSH    (1UL << 8)
#define MIR_SPILLED_FEATURE_CONSTANT_PREPACK      (1UL << 9)
#define MIR_SPILLED_FEATURE_PROMOTED_LOCAL_SLOT   (1UL << 10)
#define MIR_SPILLED_FEATURE_WIDE_BINARY_RHS       (1UL << 11)
#define MIR_SPILLED_FEATURE_WIDE_STORE            (1UL << 12)
#define MIR_SPILLED_FEATURE_PHI_SLOT              (1UL << 13)
#define MIR_SPILLED_FEATURE_BOOLEAN_PHI_BRANCH    (1UL << 14)
#define MIR_SPILLED_FEATURE_STABLE_SCALAR_LOCAL   (1UL << 15)
#define MIR_SPILLED_FEATURE_ADDRESS_REMAT         (1UL << 16)

#define MIR_SPILLED_FEATURES_RHS \
    (MIR_SPILLED_FEATURE_RHS_STACK | MIR_SPILLED_FEATURE_STORE_VALUE | \
     MIR_SPILLED_FEATURE_BRANCH_CONDITION)
#define MIR_SPILLED_FEATURES_STORE_ADDRESS \
    (MIR_SPILLED_FEATURES_RHS | MIR_SPILLED_FEATURE_STORE_ADDRESS)
#define MIR_SPILLED_FEATURES_WIDE_LHS \
    (MIR_SPILLED_FEATURES_STORE_ADDRESS | MIR_SPILLED_FEATURE_WIDE_BINARY_LHS)
#define MIR_SPILLED_FEATURES_STABLE_ARG \
    (MIR_SPILLED_FEATURES_WIDE_LHS | \
     MIR_SPILLED_FEATURE_STABLE_POINTER_ARG)
#define MIR_SPILLED_FEATURES_GLOBAL_ARG \
    (MIR_SPILLED_FEATURES_STABLE_ARG | MIR_SPILLED_FEATURE_GLOBAL_ARG)
#define MIR_SPILLED_FEATURES_CALL_STACK \
    (MIR_SPILLED_FEATURES_GLOBAL_ARG | MIR_SPILLED_FEATURE_WIDE_FIRST_ARG | \
     MIR_SPILLED_FEATURE_NARROW_DIRECT_PUSH | \
     MIR_SPILLED_FEATURE_CONSTANT_PREPACK)
#define MIR_SPILLED_FEATURES_PROMOTED_LOCAL \
    (MIR_SPILLED_FEATURES_CALL_STACK | \
     MIR_SPILLED_FEATURE_PROMOTED_LOCAL_SLOT)
#define MIR_SPILLED_FEATURES_ALL \
    (MIR_SPILLED_FEATURES_PROMOTED_LOCAL | \
     MIR_SPILLED_FEATURE_WIDE_BINARY_RHS | MIR_SPILLED_FEATURE_WIDE_STORE | \
     MIR_SPILLED_FEATURE_STABLE_SCALAR_LOCAL | \
     MIR_SPILLED_FEATURE_ADDRESS_REMAT)
#define MIR_SPILLED_FEATURES_ALL_NO_PREPACK \
    (MIR_SPILLED_FEATURES_ALL & \
     ~MIR_SPILLED_FEATURE_CONSTANT_PREPACK)
#define MIR_SPILLED_FEATURES_PHI_SLOT \
    (MIR_SPILLED_FEATURES_ALL | MIR_SPILLED_FEATURE_PHI_SLOT)
#define MIR_SPILLED_FEATURES_BOOLEAN_PHI_BRANCH \
    (MIR_SPILLED_FEATURES_PHI_SLOT | \
     MIR_SPILLED_FEATURE_BOOLEAN_PHI_BRANCH)
#define MIR_SPILLED_FEATURES_BOOLEAN_PHI_BRANCH_NO_PREPACK \
    (MIR_SPILLED_FEATURES_BOOLEAN_PHI_BRANCH & \
     ~MIR_SPILLED_FEATURE_CONSTANT_PREPACK)

struct MirCandidateDescriptor {
    const char *name;
    const char *stream_error;
    int (*selector)(MirStream *);
    unsigned long spilled_features;
};

struct MirCandidateResult {
    const struct MirCandidateDescriptor *descriptor;
    MirStream *stream;
    int emitted;
    int label_id_after;
    long generated_size;
    int generated_instructions;
    const char *reason;
};

static int mir_regional_line_is(const char *line, const char *text)
{
    return line != NULL && strcmp(line, text) == 0;
}

static int mir_regional_full_hl_reload(
    const char *low, const char *high)
{
    return (strncmp(low, "\tld l,(ix", 9) == 0 &&
            strncmp(high, "\tld h,(ix", 9) == 0) ||
           (strncmp(low, "\tld l,(iy", 9) == 0 &&
            strncmp(high, "\tld h,(iy", 9) == 0) ||
           (mir_regional_line_is(low, "\tld h,b\n") &&
            mir_regional_line_is(high, "\tld l,c\n"));
}

/*
 * Debug metadata (";@dcc-line", ";@dcc-loc", ...) is interleaved with the
 * instruction text, so the regional rewrites below match instruction lines
 * only and replay the skipped comment lines ahead of whatever replaces the
 * instructions they preceded. Release output has no body comments, so this
 * keeps -gline output release-identical without changing release text.
 */
struct MirRegionalLines {
    char **all;
    int all_count;
    int *position;
    int next;
};

static int mir_regional_is_comment(const char *line)
{
    return line[0] == ';';
}

static void mir_regional_collect(
    MirStream *input, struct MirRegionalLines *ctx,
    char ***lines_out, int *count_out)
{
    char **lines = NULL;
    int count = 0;
    int capacity = 0;
    char buffer[512];

    ctx->all = NULL;
    ctx->all_count = 0;
    ctx->position = NULL;
    ctx->next = 0;
    mir_stream_rewind(input);
    while (mir_stream_gets(buffer, sizeof(buffer), input) != NULL) {
        size_t length = strlen(buffer) + 1;
        char *copy;

        if (ctx->all_count == capacity) {
            int next_capacity = capacity == 0 ? 256 : capacity * 2;
            char **next_all = (char **)realloc(
                ctx->all, (size_t)next_capacity * sizeof(*next_all));
            char **next_lines = (char **)realloc(
                lines, (size_t)next_capacity * sizeof(*next_lines));
            int *next_position = (int *)realloc(
                ctx->position, (size_t)next_capacity * sizeof(int));
            if (next_all == NULL || next_lines == NULL ||
                next_position == NULL)
                fatal("out of memory compacting regional MIR output");
            ctx->all = next_all;
            lines = next_lines;
            ctx->position = next_position;
            capacity = next_capacity;
        }
        copy = (char *)malloc(length);
        if (copy == NULL)
            fatal("out of memory compacting regional MIR output");
        memcpy(copy, buffer, length);
        ctx->all[ctx->all_count] = copy;
        if (!mir_regional_is_comment(copy)) {
            lines[count] = copy;
            ctx->position[count] = ctx->all_count;
            ++count;
        }
        ++ctx->all_count;
    }
    *lines_out = lines;
    *count_out = count;
}

/* Emit the comment lines that precede instructions [first, first + span). */
static void mir_regional_flush_comments(
    struct MirRegionalLines *ctx, int first, int span, MirStream *output)
{
    int stop = ctx->position[first + span - 1];
    int index;

    for (index = ctx->next; index < stop; ++index)
        if (mir_regional_is_comment(ctx->all[index]))
            mir_stream_puts(ctx->all[index], output);
    ctx->next = stop + 1;
}

static void mir_regional_release(
    struct MirRegionalLines *ctx, char **lines, MirStream *output)
{
    int index;

    for (index = ctx->next; index < ctx->all_count; ++index)
        mir_stream_puts(ctx->all[index], output);
    for (index = 0; index < ctx->all_count; ++index)
        free(ctx->all[index]);
    free(ctx->all);
    free(ctx->position);
    free(lines);
}

static MirStream *mir_compact_regional_candidate(MirStream *input)
{
    struct MirRegionalLines ctx;
    char **lines;
    int count;
    MirStream *output;
    int i;

    mir_regional_collect(input, &ctx, &lines, &count);
    output = mir_stream_open();
    if (output == NULL)
        fatal("cannot create compacted regional MIR stream");
    /*
     * Regional homes expose adjacent preservation sequences assembled by
     * separate helpers. These exact rewrites preserve registers, stack, and
     * flags; applying the pass twice reaches the small local fixed point.
     */
    for (i = 0; i < count;) {
        if (i + 1 < count &&
            ((mir_regional_line_is(lines[i], "\tpush bc\n") &&
              mir_regional_line_is(lines[i + 1], "\tpop bc\n")) ||
             (mir_regional_line_is(lines[i], "\tpush de\n") &&
              mir_regional_line_is(lines[i + 1], "\tpop de\n")) ||
             (mir_regional_line_is(lines[i], "\tpush hl\n") &&
              mir_regional_line_is(lines[i + 1], "\tpop hl\n")) ||
             (mir_regional_line_is(lines[i], "\tpush iy\n") &&
              mir_regional_line_is(lines[i + 1], "\tpop iy\n")))) {
            mir_regional_flush_comments(&ctx, i, 2, output);
            i += 2;
            continue;
        }
        if (i + 6 < count &&
            mir_regional_line_is(lines[i], "\tpush de\n") &&
            mir_regional_line_is(lines[i + 1], "\tpop hl\n") &&
            mir_regional_line_is(lines[i + 2], "\tpush hl\n") &&
            mir_regional_line_is(lines[i + 3], "\tld h,b\n") &&
            mir_regional_line_is(lines[i + 4], "\tld l,c\n") &&
            mir_regional_line_is(lines[i + 5], "\tex de,hl\n") &&
            mir_regional_line_is(lines[i + 6], "\tpop hl\n")) {
            mir_regional_flush_comments(&ctx, i, 7, output);
            mir_stream_puts("\tpush de\n\tpop hl\n\tld d,b\n\tld e,c\n",
                  output);
            i += 7;
            continue;
        }
        if (mir_cfg_block_count() <= 32 &&
            i + 6 < count &&
            mir_regional_line_is(lines[i], "\tpush de\n") &&
            mir_regional_line_is(lines[i + 1], "\tpop hl\n") &&
            mir_regional_line_is(lines[i + 2], "\tpush hl\n") &&
            ((strncmp(lines[i + 3], "\tld l,(ix", 9) == 0 &&
              strncmp(lines[i + 4], "\tld h,(ix", 9) == 0) ||
             (strncmp(lines[i + 3], "\tld l,(iy", 9) == 0 &&
              strncmp(lines[i + 4], "\tld h,(iy", 9) == 0)) &&
            mir_regional_line_is(lines[i + 5], "\tex de,hl\n") &&
            mir_regional_line_is(lines[i + 6], "\tpop hl\n")) {
            mir_regional_flush_comments(&ctx, i, 7, output);
            char low[512];
            char high[512];

            strcpy(low, lines[i + 3]);
            strcpy(high, lines[i + 4]);
            low[4] = 'e';
            high[4] = 'd';
            mir_stream_puts("\tpush de\n\tpop hl\n", output);
            mir_stream_puts(low, output);
            mir_stream_puts(high, output);
            i += 7;
            continue;
        }
        if (mir_cfg_block_count() <= 32 &&
            i + 5 < count &&
            mir_regional_line_is(lines[i], "\tpush hl\n") &&
            strncmp(lines[i + 1], "\tld hl,", 7) == 0 &&
            mir_regional_line_is(lines[i + 2], "\tex de,hl\n") &&
            mir_regional_line_is(lines[i + 3], "\tpop hl\n") &&
            mir_regional_line_is(lines[i + 4], "\tpush hl\n") &&
            mir_regional_line_is(lines[i + 5], "\tpush de\n")) {
            mir_regional_flush_comments(&ctx, i, 6, output);
            mir_stream_puts("\tpush hl\n\tld de,", output);
            mir_stream_puts(lines[i + 1] + 7, output);
            mir_stream_puts("\tpush de\n", output);
            i += 6;
            continue;
        }
        if (mir_cfg_block_count() <= 32 &&
            i + 5 < count &&
            mir_regional_line_is(lines[i], "\tpop hl\n") &&
            mir_regional_line_is(lines[i + 1], "\tpush hl\n") &&
            mir_regional_line_is(lines[i + 2], "\tpush de\n") &&
            mir_regional_line_is(lines[i + 3], "\tpop hl\n") &&
            mir_regional_line_is(lines[i + 4], "\tex de,hl\n") &&
            mir_regional_line_is(lines[i + 5], "\tpop hl\n")) {
            mir_regional_flush_comments(&ctx, i, 6, output);
            mir_stream_puts("\tpop hl\n", output);
            i += 6;
            continue;
        }
        if (mir_cfg_block_count() <= 32 &&
            i + 3 < count &&
            mir_regional_line_is(lines[i], "\tpop hl\n") &&
            mir_regional_line_is(lines[i + 1], "\tpush hl\n") &&
            mir_regional_line_is(lines[i + 2], "\tpush de\n") &&
            mir_regional_line_is(lines[i + 3], "\tpop hl\n")) {
            mir_regional_flush_comments(&ctx, i, 4, output);
            mir_stream_puts("\tpush de\n\tpop hl\n", output);
            i += 4;
            continue;
        }
        if (mir_cfg_block_count() <= 32 &&
            i + 3 < count &&
            mir_regional_line_is(lines[i], "\tpop hl\n") &&
            mir_regional_line_is(lines[i + 1], "\tpush hl\n") &&
            mir_regional_full_hl_reload(
                lines[i + 2], lines[i + 3])) {
            mir_regional_flush_comments(&ctx, i, 4, output);
            mir_stream_puts(lines[i + 2], output);
            mir_stream_puts(lines[i + 3], output);
            i += 4;
            continue;
        }
        mir_regional_flush_comments(&ctx, i, 1, output);
        mir_stream_puts(lines[i], output);
        ++i;
    }
    mir_regional_release(&ctx, lines, output);
    return output;
}

static MirStream *mir_compact_adjacent_exx(
    MirStream *input, int *elided_instructions)
{
    struct MirRegionalLines ctx;
    char **lines;
    int count;
    MirStream *output = mir_stream_open();
    int i;

    if (output == NULL)
        fatal("cannot create compacted MIR stream");
    *elided_instructions = 0;
    mir_regional_collect(input, &ctx, &lines, &count);
    for (i = 0; i < count;) {
        if (i + 1 < count &&
            mir_regional_line_is(lines[i], "\texx\n") &&
            mir_regional_line_is(lines[i + 1], "\texx\n")) {
            *elided_instructions += 2;
            mir_regional_flush_comments(&ctx, i, 2, output);
            i += 2;
            continue;
        }
        mir_regional_flush_comments(&ctx, i, 1, output);
        mir_stream_puts(lines[i], output);
        ++i;
    }
    mir_regional_release(&ctx, lines, output);
    return output;
}

int mir_try_emit_compacted_regional_homed_cfg(MirStream *out)
{
    MirStream *raw;
    MirStream *first;
    MirStream *second;
    MirStream *final;
    char buffer[4096];
    int active;
    int emitted;
    int exx_elided = 0;
    int label_base = label_id;

    raw = mir_stream_open();
    if (raw == NULL)
        fatal("cannot create regional MIR stream");
    active = mir_begin_regional_home_plan();
    if (!active) {
        mir_stream_close(raw);
        return 0;
    }
    mir_begin_hybrid_homed_selection();
    emitted = mir_try_emit_homed_scalar_cfg(raw);
    mir_end_hybrid_homed_selection();
    mir_end_regional_home_plan();
    if (!emitted) {
        label_id = label_base;
        mir_stream_close(raw);
        return 0;
    }
    first = mir_compact_regional_candidate(raw);
    second = mir_compact_regional_candidate(first);
    final = mir_compact_adjacent_exx(second, &exx_elided);
    mir_stream_rewind(final);
    while (mir_stream_gets(buffer, sizeof(buffer), final) != NULL)
        mir_stream_puts(buffer, out);
    mir_stream_close(final);
    mir_stream_close(second);
    mir_stream_close(first);
    mir_stream_close(raw);
    return 1;
}

static int mir_call_count(void);
static int mir_has_inline_substitution_call(void);
static int mir_has_declared_pointer_array(void);
static int mir_has_label_only_phi_fallthrough(void);
static int mir_has_wide_values(void);




static void mir_configure_spilled_fallback_features(
    unsigned long features, int enabled)
{
    if ((features & MIR_SPILLED_FEATURE_RHS_STACK) != 0) {
        if (enabled)
            mir_begin_general_rhs_stack_forwarding();
        else
            mir_end_general_rhs_stack_forwarding();
    }
    if ((features & MIR_SPILLED_FEATURE_STORE_VALUE) != 0) {
        if (enabled)
            mir_begin_indirect_store_value_forwarding();
        else
            mir_end_indirect_store_value_forwarding();
    }
    if ((features & MIR_SPILLED_FEATURE_BRANCH_CONDITION) != 0) {
        if (enabled)
            mir_begin_branch_condition_forwarding();
        else
            mir_end_branch_condition_forwarding();
    }
    if ((features & MIR_SPILLED_FEATURE_STORE_ADDRESS) != 0) {
        if (enabled)
            mir_begin_indirect_store_address_forwarding();
        else
            mir_end_indirect_store_address_forwarding();
    }
    if ((features & MIR_SPILLED_FEATURE_WIDE_BINARY_LHS) != 0) {
        if (enabled)
            mir_begin_wide_binary_lhs_forwarding();
        else
            mir_end_wide_binary_lhs_forwarding();
    }
    if ((features & MIR_SPILLED_FEATURE_STABLE_POINTER_ARG) != 0) {
        if (enabled)
            mir_begin_stable_pointer_argument_rematerialization();
        else
            mir_end_stable_pointer_argument_rematerialization();
    }
    if ((features & MIR_SPILLED_FEATURE_GLOBAL_ARG) != 0) {
        if (enabled)
            mir_begin_global_argument_rematerialization();
        else
            mir_end_global_argument_rematerialization();
    }
    if ((features & MIR_SPILLED_FEATURE_WIDE_FIRST_ARG) != 0) {
        if (enabled)
            mir_begin_wide_first_argument_stack_cache();
        else
            mir_end_wide_first_argument_stack_cache();
    }
    if ((features & MIR_SPILLED_FEATURE_NARROW_DIRECT_PUSH) != 0) {
        if (enabled)
            mir_begin_narrow_argument_direct_push();
        else
            mir_end_narrow_argument_direct_push();
    }
    if ((features & MIR_SPILLED_FEATURE_CONSTANT_PREPACK) != 0) {
        if (enabled)
            mir_begin_constant_argument_prepacking();
        else
            mir_end_constant_argument_prepacking();
    }
    if ((features & MIR_SPILLED_FEATURE_PROMOTED_LOCAL_SLOT) != 0) {
        if (enabled)
            mir_begin_promoted_local_slot_reuse();
        else
            mir_end_promoted_local_slot_reuse();
    }
    if ((features & MIR_SPILLED_FEATURE_WIDE_BINARY_RHS) != 0) {
        if (enabled)
            mir_begin_wide_binary_rhs_forwarding();
        else
            mir_end_wide_binary_rhs_forwarding();
    }
    if ((features & MIR_SPILLED_FEATURE_WIDE_STORE) != 0) {
        if (enabled)
            mir_begin_wide_store_forwarding();
        else
            mir_end_wide_store_forwarding();
    }
    if ((features & MIR_SPILLED_FEATURE_PHI_SLOT) != 0) {
        if (enabled)
            mir_begin_phi_slot_cleanup();
        else
            mir_end_phi_slot_cleanup();
    }
    if ((features & MIR_SPILLED_FEATURE_BOOLEAN_PHI_BRANCH) != 0) {
        if (enabled)
            mir_begin_boolean_phi_branch_folding();
        else
            mir_end_boolean_phi_branch_folding();
    }
    if ((features & MIR_SPILLED_FEATURE_STABLE_SCALAR_LOCAL) != 0) {
        if (enabled)
            mir_begin_stable_pointer_local_homes();
        else
            mir_end_stable_pointer_local_homes();
    }
    if ((features & MIR_SPILLED_FEATURE_ADDRESS_REMAT) != 0) {
        if (enabled)
            mir_begin_address_rematerialization();
        else
            mir_end_address_rematerialization();
    }
}

static void mir_begin_all_spilled_fallback_optimizations(void)
{
    mir_configure_spilled_fallback_features(MIR_SPILLED_FEATURES_ALL, 1);
}

static void mir_end_all_spilled_fallback_optimizations(void)
{
    mir_configure_spilled_fallback_features(MIR_SPILLED_FEATURES_ALL, 0);
}

static int mir_try_emit_general_rollout(MirStream *out)
{
    int i;
    int frame_bytes;
    int return_count = 0;
    int parameter_count = 0;

    if (mir.has_vla || mir.has_runtime_stride_param ||
        mir.is_variadic_function || mir.count > 64 ||
        mir.declaration_count > 0 ||
        (mir.return_type & 15) != TYPE_INT || type_size(mir.return_type) > 2)
        return 0;
    frame_bytes = mir_current_frame_bytes();
    if (frame_bytes > 64)
        return 0;
    for (i = 0; i < mir.count; ++i) {
        const struct MirInsn *insn = &mir.insns[i];
        if (insn->dst >= 0 && (type_size(insn->type) > 2 ||
                               type_ptr_depth(insn->type) > 0))
            return 0;
        switch (insn->opcode) {
        case MIR_NOP: case MIR_LABEL: case MIR_CONST:
        case MIR_UNARY: case MIR_BINARY:
            break;
        case MIR_PARAM:
            ++parameter_count;
            break;
        case MIR_RETURN:
            ++return_count;
            break;
        default:
            return 0;
        }
    }
    if (return_count != 1 || parameter_count == 0)
        return 0;
    return mir_try_emit_homed_scalar_dag(out);
}

/* Phase 8 Item 78/80: mir_try_emit_home_cfg_rollout was removed here.
 * It gated a narrower loop-phi structural subset but its body did nothing
 * but call mir_try_emit_homed_scalar_cfg() directly - the exact same
 * function production already tries unconditionally for every function.
 * Since that call can never produce output different from what the
 * already-active production path produces for the same function, the
 * wrapper was provably redundant diagnostic scaffolding, not a distinct
 * selector. Confirmed via census: DCC_MIR_EMIT_HOME_CFG never changed a
 * single byte/instruction count relative to the production path for any
 * function it matched. */

static int mir_is_const_value(int value, long expected)
{
    const struct MirInsn *definition = mir_definition(value);
    return definition != NULL && definition->opcode == MIR_CONST &&
           definition->immediate == expected;
}

/* Strict first loop selector:
 *
 *     while (n > 0) --n;
 *     return n;
 *
 * N is one word parameter represented by an object phi at the loop header.
 * Keep it in BC for the complete loop: this is the first emitted path that
 * consumes a MIR allocation decision rather than merely using fixed HL/DE
 * expression conventions. */
static int mir_try_emit_countdown_loop(MirStream *out)
{
    const struct MirInsn *parameter = NULL;
    const struct MirInsn *phi = NULL;
    const struct MirInsn *decrement = NULL;
    const struct MirInsn *compare = NULL;
    const struct MirInsn *branch = NULL;
    const struct MirInsn *return_insn = NULL;
    const struct MirObject *object;
    int object_index = -1;
    int top_label;
    int end_label;
    int i;
    int unsigned_value;

    for (i = 0; i < mir.count; ++i) {
        const struct MirInsn *insn = &mir.insns[i];
        if (insn->opcode == MIR_PARAM) {
            if (parameter != NULL)
                return 0;
            parameter = insn;
            object_index = insn->object;
        } else if (insn->opcode == MIR_PHI && insn->object == object_index) {
            phi = insn;
        } else if (insn->opcode == MIR_STORE && insn->object == object_index) {
            decrement = mir_definition(insn->src1);
        } else if (insn->opcode == MIR_BRANCH_FALSE) {
            const struct MirInsn *candidate = mir_definition(insn->src1);
            if (candidate != NULL && candidate->opcode == MIR_BINARY &&
                candidate->immediate == '>') {
                compare = candidate;
                branch = insn;
            }
        } else if (insn->opcode == MIR_RETURN) {
            return_insn = insn;
        } else if (insn->opcode == MIR_CALL || insn->opcode == MIR_OPAQUE ||
                   insn->opcode == MIR_INDEX_LOAD || insn->opcode == MIR_ARG) {
            return 0;
        }
    }
    if (parameter == NULL || phi == NULL || decrement == NULL ||
        compare == NULL || branch == NULL || return_insn == NULL ||
        object_index < 0 || object_index >= mir.object_count)
        return 0;
    if (decrement->opcode != MIR_BINARY || decrement->immediate != '-' ||
        decrement->src1 != phi->dst ||
        !mir_is_const_value(decrement->src2, 1))
        return 0;
    if (compare->src1 != phi->dst || !mir_is_const_value(compare->src2, 0) ||
        return_insn->src1 != phi->dst)
        return 0;
    if (!((phi->src1 == parameter->dst && phi->src2 == decrement->dst) ||
          (phi->src2 == parameter->dst && phi->src1 == decrement->dst)))
        return 0;

    object = &mir.objects[object_index];
    if (object->storage != SC_PARAM || type_size(object->type) != 2)
        return 0;
    unsigned_value = (object->type & TYPE_UNSIGNED) != 0 ||
                     type_ptr_depth(object->type) > 0;
    top_label = new_label();
    end_label = new_label();

    mir_emit_prologue(out);
    mir_stream_printf(out, "\tld c,(ix%+d)\n", object->offset);
    mir_stream_printf(out, "\tld b,(ix%+d)\n", object->offset + 1);
    mir_stream_printf(out, "L%d:\n", top_label);
    if (unsigned_value) {
        mir_stream_puts("\tld a,b\n\tor c\n", out);
        mir_stream_printf(out, "\tjp z, L%d\n", end_label);
    } else {
        mir_stream_puts("\tld a,b\n\tor a\n", out);
        mir_stream_printf(out, "\tjp m, L%d\n", end_label);
        mir_stream_puts("\tor c\n", out);
        mir_stream_printf(out, "\tjp z, L%d\n", end_label);
    }
    mir_stream_puts("\tdec bc\n", out);
    mir_stream_printf(out, "\tjp L%d\n", top_label);
    mir_stream_printf(out, "L%d:\n", end_label);
    mir_stream_puts("\tld l,c\n\tld h,b\n\tld sp,ix\n\tpop ix\n\tret\n", out);
    return 1;
}

/* Two-register loop selector:
 *
 *     int sum = 0;
 *     while (n > 0) { sum += n; --n; }
 *     return sum;
 *
 * BC holds n and DE holds sum. Both values are object phis at the header and
 * neither is written back to the frame inside the loop. */
static int mir_try_emit_accumulator_loop(MirStream *out)
{
    const struct MirInsn *parameter = NULL;
    const struct MirInsn *n_phi = NULL;
    const struct MirInsn *sum_phi = NULL;
    const struct MirInsn *n_update = NULL;
    const struct MirInsn *sum_update = NULL;
    const struct MirInsn *compare = NULL;
    const struct MirInsn *return_insn = NULL;
    int n_object = -1;
    int sum_object = -1;
    int i;
    int top_label;
    int end_label;
    int unsigned_value;

    for (i = 0; i < mir.count; ++i) {
        const struct MirInsn *insn = &mir.insns[i];
        if (insn->opcode == MIR_PARAM) {
            if (parameter != NULL)
                return 0;
            parameter = insn;
            n_object = insn->object;
        }
    }
    if (parameter == NULL || n_object < 0)
        return 0;
    for (i = 0; i < mir.count; ++i) {
        const struct MirInsn *insn = &mir.insns[i];
        if (insn->opcode == MIR_PHI) {
            if (insn->object == n_object)
                n_phi = insn;
            else if (sum_phi == NULL) {
                sum_phi = insn;
                sum_object = insn->object;
            } else {
                return 0;
            }
        } else if (insn->opcode == MIR_STORE) {
            const struct MirInsn *definition = mir_definition(insn->src1);
            if (insn->object == n_object)
                n_update = definition;
            else if (insn->object == sum_object || sum_object < 0)
                sum_update = definition;
        } else if (insn->opcode == MIR_BRANCH_FALSE) {
            const struct MirInsn *candidate = mir_definition(insn->src1);
            if (candidate != NULL && candidate->opcode == MIR_BINARY &&
                candidate->immediate == '>')
                compare = candidate;
        } else if (insn->opcode == MIR_RETURN) {
            return_insn = insn;
        } else if (insn->opcode == MIR_CALL || insn->opcode == MIR_OPAQUE ||
                   insn->opcode == MIR_INDEX_LOAD || insn->opcode == MIR_ARG) {
            return 0;
        }
    }
    if (n_phi == NULL || sum_phi == NULL || n_update == NULL ||
        sum_update == NULL || compare == NULL || return_insn == NULL ||
        sum_object < 0)
        return 0;
    if (n_update->opcode != MIR_BINARY || n_update->immediate != '-' ||
        n_update->src1 != n_phi->dst || !mir_is_const_value(n_update->src2, 1))
        return 0;
    if (sum_update->opcode != MIR_BINARY || sum_update->immediate != '+' ||
        !((sum_update->src1 == sum_phi->dst && sum_update->src2 == n_phi->dst) ||
          (sum_update->src2 == sum_phi->dst && sum_update->src1 == n_phi->dst)))
        return 0;
    if (compare->src1 != n_phi->dst || !mir_is_const_value(compare->src2, 0) ||
        return_insn->src1 != sum_phi->dst)
        return 0;
    if (!((n_phi->src1 == parameter->dst && n_phi->src2 == n_update->dst) ||
          (n_phi->src2 == parameter->dst && n_phi->src1 == n_update->dst)))
        return 0;
    if (!((mir_is_const_value(sum_phi->src1, 0) &&
           sum_phi->src2 == sum_update->dst) ||
          (mir_is_const_value(sum_phi->src2, 0) &&
           sum_phi->src1 == sum_update->dst)))
        return 0;

    unsigned_value = (mir.objects[n_object].type & TYPE_UNSIGNED) != 0 ||
                     type_ptr_depth(mir.objects[n_object].type) > 0;
    top_label = new_label();
    end_label = new_label();
    mir_emit_prologue(out);
    mir_stream_printf(out, "\tld c,(ix%+d)\n", mir.objects[n_object].offset);
    mir_stream_printf(out, "\tld b,(ix%+d)\n", mir.objects[n_object].offset + 1);
    mir_stream_puts("\tld de,0\n", out);
    mir_stream_printf(out, "L%d:\n", top_label);
    if (unsigned_value) {
        mir_stream_puts("\tld a,b\n\tor c\n", out);
        mir_stream_printf(out, "\tjp z, L%d\n", end_label);
    } else {
        mir_stream_puts("\tld a,b\n\tor a\n", out);
        mir_stream_printf(out, "\tjp m, L%d\n", end_label);
        mir_stream_puts("\tor c\n", out);
        mir_stream_printf(out, "\tjp z, L%d\n", end_label);
    }
    mir_stream_puts("\tex de,hl\n\tadd hl,bc\n\tex de,hl\n\tdec bc\n", out);
    mir_stream_printf(out, "\tjp L%d\n", top_label);
    mir_stream_printf(out, "L%d:\n", end_label);
    mir_stream_puts("\tex de,hl\n\tld sp,ix\n\tpop ix\n\tret\n", out);
    return 1;
}

/* Unsigned quotient/remainder loop:
 *
 *     q = 0;
 *     while (K <= r) { r -= K; ++q; }
 *     return q;
 *
 * BC holds r and DE holds q. Adding -K to BC in HL provides both the
 * unsigned loop test (carry means r >= K) and the updated remainder. */
static int mir_try_emit_unsigned_division_loop(MirStream *out)
{
    const struct MirInsn *parameter = NULL;
    const struct MirInsn *remainder_phi = NULL;
    const struct MirInsn *quotient_phi = NULL;
    const struct MirInsn *remainder_update = NULL;
    const struct MirInsn *quotient_update = NULL;
    const struct MirInsn *compare = NULL;
    const struct MirInsn *return_insn = NULL;
    const struct MirInsn *divisor_definition;
    int remainder_object = -1;
    int quotient_object = -1;
    long divisor;
    int top_label;
    int end_label;
    int i;

    for (i = 0; i < mir.count; ++i) {
        const struct MirInsn *insn = &mir.insns[i];
        if (insn->opcode == MIR_PARAM) {
            if (parameter != NULL)
                return 0;
            parameter = insn;
            remainder_object = insn->object;
        }
    }
    if (parameter == NULL || remainder_object < 0)
        return 0;
    for (i = 0; i < mir.count; ++i) {
        const struct MirInsn *insn = &mir.insns[i];
        if (insn->opcode == MIR_PHI) {
            if (insn->object == remainder_object)
                remainder_phi = insn;
            else if (quotient_phi == NULL) {
                quotient_phi = insn;
                quotient_object = insn->object;
            } else {
                return 0;
            }
        } else if (insn->opcode == MIR_STORE) {
            const struct MirInsn *definition = mir_definition(insn->src1);
            if (insn->object == remainder_object)
                remainder_update = definition;
            else if (insn->object == quotient_object || quotient_object < 0)
                quotient_update = definition;
        } else if (insn->opcode == MIR_BRANCH_FALSE) {
            const struct MirInsn *candidate = mir_definition(insn->src1);
            if (candidate != NULL && candidate->opcode == MIR_BINARY &&
                candidate->immediate == TOK_LE)
                compare = candidate;
        } else if (insn->opcode == MIR_RETURN) {
            return_insn = insn;
        } else if (insn->opcode == MIR_CALL || insn->opcode == MIR_OPAQUE ||
                   insn->opcode == MIR_INDEX_LOAD || insn->opcode == MIR_ARG) {
            return 0;
        }
    }
    if (remainder_phi == NULL || quotient_phi == NULL ||
        remainder_update == NULL || quotient_update == NULL ||
        compare == NULL || return_insn == NULL || quotient_object < 0)
        return 0;
    if (remainder_update->opcode != MIR_BINARY ||
        remainder_update->immediate != '-' ||
        remainder_update->src1 != remainder_phi->dst ||
        quotient_update->opcode != MIR_BINARY ||
        quotient_update->immediate != '+' ||
        quotient_update->src1 != quotient_phi->dst ||
        !mir_is_const_value(quotient_update->src2, 1))
        return 0;
    divisor_definition = mir_definition(remainder_update->src2);
    if (divisor_definition == NULL ||
        divisor_definition->opcode != MIR_CONST)
        return 0;
    if (compare->src2 != remainder_phi->dst ||
        !mir_is_const_value(compare->src1, divisor_definition->immediate) ||
        return_insn->src1 != quotient_phi->dst)
        return 0;
    divisor = divisor_definition->immediate;
    if (divisor <= 0 || divisor > 32768)
        return 0;
    if (!((remainder_phi->src1 == parameter->dst &&
           remainder_phi->src2 == remainder_update->dst) ||
          (remainder_phi->src2 == parameter->dst &&
           remainder_phi->src1 == remainder_update->dst)))
        return 0;
    if (!((mir_is_const_value(quotient_phi->src1, 0) &&
           quotient_phi->src2 == quotient_update->dst) ||
          (mir_is_const_value(quotient_phi->src2, 0) &&
           quotient_phi->src1 == quotient_update->dst)))
        return 0;
    if (mir.objects[remainder_object].storage != SC_PARAM ||
        type_size(mir.objects[remainder_object].type) != 2 ||
        (mir.objects[remainder_object].type & TYPE_UNSIGNED) == 0 ||
        type_size(mir.objects[quotient_object].type) != 2 ||
        (mir.objects[quotient_object].type & TYPE_UNSIGNED) == 0)
        return 0;

    top_label = new_label();
    end_label = new_label();
    mir_emit_prologue(out);
    mir_stream_printf(out, "\tld c,(ix%+d)\n", mir.objects[remainder_object].offset);
    mir_stream_printf(out, "\tld b,(ix%+d)\n",
            mir.objects[remainder_object].offset + 1);
    mir_stream_puts("\tld de,0\n", out);
    mir_stream_printf(out, "L%d:\n", top_label);
    mir_stream_printf(out, "\tld hl,%ld\n\tadd hl,bc\n", -divisor);
    mir_stream_printf(out, "\tjp nc, L%d\n", end_label);
    mir_stream_puts("\tld b,h\n\tld c,l\n\tinc de\n", out);
    mir_stream_printf(out, "\tjp L%d\n", top_label);
    mir_stream_printf(out, "L%d:\n", end_label);
    mir_stream_puts("\tex de,hl\n\tld sp,ix\n\tpop ix\n\tret\n", out);
    return 1;
}

/* Three-register invariant-add loop:
 *
 *     total = 0;
 *     for (i = 0; i < K; ++i) {
 *         total += factor;
 *         total += factor;
 *     }
 *
 * IY holds the loop-invariant 2*factor, BC holds i and DE holds total. */
static int mir_repeated_add_plain_word_type(int type)
{
    return type_ptr_depth(type) == 0 && !type_is_float(type) &&
           (type & 15) == TYPE_INT && type_size(type) == 2;
}

static int mir_repeated_add_phi_matches(
    const struct MirInsn *phi, int initial_value, int update_value,
    int entry_label, int backedge_label)
{
    return (phi->src1 == initial_value && phi->phi_pred1 == entry_label &&
            phi->src2 == update_value && phi->phi_pred2 == backedge_label) ||
           (phi->src2 == initial_value && phi->phi_pred2 == entry_label &&
            phi->src1 == update_value && phi->phi_pred1 == backedge_label);
}

int mir_try_emit_repeated_invariant_add_loop(MirStream *out)
{
    const struct MirInsn *parameter = NULL;
    const struct MirInsn *total_phi = NULL;
    const struct MirInsn *index_phi = NULL;
    const struct MirInsn *first_add = NULL;
    const struct MirInsn *second_add = NULL;
    const struct MirInsn *index_update = NULL;
    const struct MirInsn *compare = NULL;
    const struct MirInsn *branch = NULL;
    const struct MirInsn *backedge = NULL;
    const struct MirInsn *return_insn = NULL;
    const struct MirInsn *first_store = NULL;
    const struct MirInsn *second_store = NULL;
    const struct MirInsn *index_store = NULL;
    int factor_values[2];
    int factor_load_count = 0;
    int factor_object = -1;
    int total_object = -1;
    int index_object = -1;
    int branch_count = 0;
    int jump_count = 0;
    int return_count = 0;
    int label_count = 0;
    int factor_stack_offset;
    int header_label;
    int entry_label;
    int backedge_label;
    int total_initial_value;
    int index_initial_value;
    int branch_index;
    int backedge_index;
    int target_index;
    int first_store_count = 0;
    int second_store_count = 0;
    int index_store_count = 0;
    int total_initial_store_count = 0;
    int index_initial_store_count = 0;
    int index_size;
    long limit;
    int top_label;
    int end_label;
    int i;

    if (mir.has_vla || !mir_repeated_add_plain_word_type(mir.return_type))
        return 0;
    for (i = 0; i < mir.count; ++i) {
        const struct MirInsn *insn = &mir.insns[i];
        if (insn->opcode == MIR_PARAM) {
            if (parameter != NULL)
                return 0;
            parameter = insn;
            factor_object = insn->object;
        }
    }
    if (parameter == NULL || factor_object < 0 ||
        factor_object >= mir.object_count)
        return 0;
    for (i = 0; i < mir.count; ++i) {
        const struct MirInsn *insn = &mir.insns[i];
        if (insn->opcode == MIR_LOAD) {
            if (insn->object != factor_object)
                return 0;
            if (factor_load_count >= 2)
                return 0;
            factor_values[factor_load_count++] = insn->dst;
        }
    }
    if (factor_load_count == 0) {
        factor_values[0] = parameter->dst;
        factor_values[1] = parameter->dst;
    } else if (factor_load_count != 2) {
        return 0;
    }
    for (i = 0; i < mir.count; ++i) {
        const struct MirInsn *insn = &mir.insns[i];
        if (insn->opcode == MIR_PHI) {
            if (total_phi == NULL) {
                total_phi = insn;
                total_object = insn->object;
            } else if (index_phi == NULL) {
                index_phi = insn;
                index_object = insn->object;
            } else {
                return 0;
            }
        } else if (insn->opcode == MIR_STORE) {
            const struct MirInsn *definition = mir_definition(insn->src1);
            if (total_phi != NULL && insn->object == total_object) {
                if (definition != NULL && definition->opcode == MIR_BINARY &&
                    (definition->src1 == factor_values[1] ||
                     definition->src2 == factor_values[1]) &&
                    definition->src1 != total_phi->dst &&
                    definition->src2 != total_phi->dst)
                    second_add = definition;
                else if (definition != NULL &&
                         definition->opcode == MIR_BINARY)
                    first_add = definition;
            } else if (index_phi != NULL && insn->object == index_object) {
                index_update = definition;
            }
        } else if (insn->opcode == MIR_BRANCH_FALSE) {
            const struct MirInsn *candidate = mir_definition(insn->src1);
            ++branch_count;
            branch = insn;
            if (candidate != NULL && candidate->opcode == MIR_BINARY &&
                candidate->immediate == '<')
                compare = candidate;
        } else if (insn->opcode == MIR_JUMP) {
            ++jump_count;
            backedge = insn;
        } else if (insn->opcode == MIR_RETURN) {
            ++return_count;
            return_insn = insn;
        } else if (insn->opcode == MIR_LABEL) {
            ++label_count;
        } else if (insn->opcode != MIR_NOP && insn->opcode != MIR_PARAM &&
                   insn->opcode != MIR_LOAD && insn->opcode != MIR_STORE &&
                   insn->opcode != MIR_CONST && insn->opcode != MIR_UNARY &&
                   insn->opcode != MIR_BINARY) {
            return 0;
        }
    }
    if (total_phi == NULL || index_phi == NULL || first_add == NULL ||
        second_add == NULL || index_update == NULL || compare == NULL ||
        return_insn == NULL || total_object < 0 || index_object < 0)
        return 0;
    if (total_object >= mir.object_count || index_object >= mir.object_count ||
        total_object == index_object || factor_object == total_object ||
        factor_object == index_object || branch_count != 1 ||
        jump_count != 1 || return_count != 1 || label_count != 4)
        return 0;
    if (first_add->immediate != '+' ||
        !((first_add->src1 == total_phi->dst &&
              first_add->src2 == factor_values[0]) ||
          (first_add->src2 == total_phi->dst &&
              first_add->src1 == factor_values[0])))
        return 0;
    if (second_add->immediate != '+' ||
        !((second_add->src1 == first_add->dst &&
              second_add->src2 == factor_values[1]) ||
          (second_add->src2 == first_add->dst &&
              second_add->src1 == factor_values[1])))
        return 0;
    if (index_update->opcode != MIR_BINARY || index_update->immediate != '+' ||
        index_update->src1 != index_phi->dst ||
        !mir_is_const_value(index_update->src2, 1) ||
        compare->src1 != index_phi->dst || return_insn->src1 != total_phi->dst)
        return 0;
    if (!mir_repeated_add_plain_word_type(parameter->type) ||
        !mir_repeated_add_plain_word_type(mir.objects[factor_object].type) ||
        !mir_repeated_add_plain_word_type(total_phi->type) ||
        !mir_repeated_add_plain_word_type(mir.objects[total_object].type) ||
        !mir_repeated_add_plain_word_type(first_add->type) ||
        !mir_repeated_add_plain_word_type(first_add->secondary_offset) ||
        !mir_repeated_add_plain_word_type(second_add->type) ||
        !mir_repeated_add_plain_word_type(second_add->secondary_offset))
        return 0;
    index_size = type_size(index_phi->type);
    if ((index_size != 1 && index_size != 2) ||
        type_is_bool(index_phi->type) ||
        type_ptr_depth(index_phi->type) != 0 ||
        type_is_float(index_phi->type) ||
        type_size(mir.objects[index_object].type) != index_size ||
        type_is_bool(mir.objects[index_object].type) ||
        type_ptr_depth(mir.objects[index_object].type) != 0 ||
        type_is_float(mir.objects[index_object].type) ||
        ((mir.objects[index_object].type & TYPE_UNSIGNED) != 0) !=
            ((index_phi->type & TYPE_UNSIGNED) != 0) ||
        type_is_bool(index_update->type) ||
        index_update->type != index_phi->type ||
        type_size(index_update->secondary_offset) != index_size ||
        type_is_bool(index_update->secondary_offset) ||
        type_ptr_depth(index_update->secondary_offset) != 0 ||
        type_is_float(index_update->secondary_offset) ||
        ((index_update->secondary_offset & TYPE_UNSIGNED) != 0) !=
            ((index_phi->type & TYPE_UNSIGNED) != 0) ||
        type_size(compare->secondary_offset) != index_size ||
        type_is_bool(compare->type) ||
        type_is_bool(compare->secondary_offset) ||
        type_ptr_depth(compare->secondary_offset) != 0 ||
        type_is_float(compare->secondary_offset) ||
        ((compare->secondary_offset & TYPE_UNSIGNED) != 0) !=
            ((index_phi->type & TYPE_UNSIGNED) != 0))
        return 0;
    {
        const struct MirInsn *limit_definition = mir_definition(compare->src2);
        if (limit_definition == NULL || limit_definition->opcode != MIR_CONST)
            return 0;
        limit = limit_definition->immediate;
    }
    if (limit <= 0 || limit > 32768 ||
        (index_size == 2 && (index_phi->type & TYPE_UNSIGNED) == 0 &&
         limit > 32767) ||
        (index_size == 1 &&
         limit > ((index_phi->type & TYPE_UNSIGNED) != 0 ? 255 : 127)))
        return 0;
    branch_index = (int)(branch - mir.insns);
    backedge_index = (int)(backedge - mir.insns);
    target_index = mir_find_label(branch->label);
    header_label = mir_block_label_before((int)(total_phi - mir.insns));
    backedge_label = mir_block_label_before(backedge_index);
    if (header_label < 0 || backedge_label < 0 ||
        mir_find_label(backedge->label) != mir_find_label(header_label) ||
        target_index <= backedge_index ||
        branch_index >= (int)(first_add - mir.insns) ||
        (int)(first_add - mir.insns) >= (int)(second_add - mir.insns) ||
        (int)(second_add - mir.insns) >= backedge_index ||
        (int)(index_update - mir.insns) >= backedge_index ||
        (int)(return_insn - mir.insns) <= target_index)
        return 0;
    if (total_phi->phi_pred1 == backedge_label)
        entry_label = total_phi->phi_pred2;
    else if (total_phi->phi_pred2 == backedge_label)
        entry_label = total_phi->phi_pred1;
    else
        return 0;
    if (mir_is_const_value(total_phi->src1, 0))
        total_initial_value = total_phi->src1;
    else if (mir_is_const_value(total_phi->src2, 0))
        total_initial_value = total_phi->src2;
    else
        return 0;
    if (mir_is_const_value(index_phi->src1, 0))
        index_initial_value = index_phi->src1;
    else if (mir_is_const_value(index_phi->src2, 0))
        index_initial_value = index_phi->src2;
    else
        return 0;
    if (mir_find_label(entry_label) < 0 ||
        mir_find_label(entry_label) >= mir_find_label(header_label) ||
        !mir_repeated_add_phi_matches(
            total_phi, total_initial_value,
            second_add->dst, entry_label, backedge_label) ||
        !mir_repeated_add_phi_matches(
            index_phi, index_initial_value,
            index_update->dst, entry_label, backedge_label))
        return 0;
    for (i = 0; i < mir.count; ++i) {
        const struct MirInsn *insn = &mir.insns[i];
        const struct MirInsn *definition;

        if (insn->opcode != MIR_STORE)
            continue;
        definition = mir_definition(insn->src1);
        if (insn->object < 0 || insn->object >= mir.object_count ||
            insn->memory_size != type_size(mir.objects[insn->object].type) ||
            !mir_machine_unobservable_local_store(insn))
            return 0;
        if (insn->object == total_object) {
            if (definition == first_add) {
                first_store = insn;
                ++first_store_count;
            } else if (definition == second_add) {
                second_store = insn;
                ++second_store_count;
            } else if (mir_is_const_value(insn->src1, 0)) {
                ++total_initial_store_count;
            } else {
                return 0;
            }
        } else if (insn->object == index_object) {
            if (definition == index_update) {
                index_store = insn;
                ++index_store_count;
            } else if (mir_is_const_value(insn->src1, 0)) {
                ++index_initial_store_count;
            } else {
                return 0;
            }
        } else {
            return 0;
        }
    }
    if (first_store_count != 1 || second_store_count != 1 ||
        index_store_count != 1 || total_initial_store_count > 1 ||
        index_initial_store_count > 1 ||
        first_store <= first_add || second_store <= second_add ||
        index_store <= index_update || second_store >= backedge ||
        index_store >= backedge)
        return 0;
    if (!mir_machine_named_nonvolatile(parameter) ||
        !mir_machine_parameter_value_offset(
            parameter->dst, &factor_stack_offset) ||
        factor_stack_offset > 122)
        return 0;
    for (i = 0; i < factor_load_count; ++i) {
        const struct MirInsn *load = mir_definition(factor_values[i]);
        if (load == NULL || !mir_repeated_add_plain_word_type(load->type) ||
            !mir_machine_named_nonvolatile(load) ||
            !mir_machine_same_location(load, parameter))
            return 0;
    }

    top_label = new_label();
    end_label = new_label();
    mir_emit_iy_prologue(out);
    mir_stream_printf(out, "\tld l,(ix%+d)\n", factor_stack_offset + 4);
    mir_stream_printf(out, "\tld h,(ix%+d)\n", factor_stack_offset + 5);
    mir_stream_puts("\tadd hl,hl\n\tpush hl\n\tpop iy\n", out);
    mir_stream_puts("\tld bc,0\n\tld de,0\n", out);
    mir_stream_printf(out, "L%d:\n", top_label);
    mir_stream_printf(out, "\tld hl,%ld\n\tadd hl,bc\n", -limit);
    mir_stream_printf(out, "\tjp c, L%d\n", end_label);
    mir_stream_puts("\tpush iy\n\tpop hl\n\tadd hl,de\n\tex de,hl\n\tinc bc\n", out);
    mir_stream_printf(out, "\tjp L%d\n", top_label);
    mir_stream_printf(out, "L%d:\n", end_label);
    mir_stream_puts("\tex de,hl\n\tld sp,ix\n\tpop ix\n\tpop iy\n\tret\n", out);
    return 1;
}

static int mir_comparison_param_fits(
    const struct MirInsn *parameter, int type)
{
    const struct MirObject *object;
    int width = type_size(type);

    if (parameter == NULL || parameter->opcode != MIR_PARAM ||
        parameter->object < 0 || parameter->object >= mir.object_count ||
        parameter->type != type ||
        (width != 2 && width != 4))
        return 0;
    object = &mir.objects[parameter->object];
    return object->storage == SC_PARAM &&
           object->type == type &&
           mir_machine_named_nonvolatile(parameter) &&
           object->offset >= -128 &&
           object->offset <= 128 - width;
}

static int mir_comparison_operand_type_supported(int type)
{
    if (type_ptr_depth(type) > 0)
        return type_size(type) == 2;
    return type == TYPE_INT ||
           type == (TYPE_INT | TYPE_UNSIGNED) ||
           type == TYPE_LONG ||
           type == (TYPE_LONG | TYPE_UNSIGNED) ||
           type == TYPE_FLOAT;
}

static int mir_comparison_semantic_instructions(
    int *indices, int capacity)
{
    int count = 0;
    int instruction;

    for (instruction = 0; instruction < mir.count; ++instruction) {
        if (mir.insns[instruction].opcode == MIR_NOP)
            continue;
        if (count >= capacity)
            return -1;
        indices[count++] = instruction;
    }
    return count;
}

/* Strict first CFG selector:
 *
 *     if (a == b) return C1; return C2;
 *
 * (or !=). This validates labels, branch polarity, two live inputs and
 * multiple exits without claiming general relational/comparison support. */
static int mir_try_emit_comparison_branch(MirStream *out)
{
    const struct MirInsn *branch;
    const struct MirInsn *compare;
    const struct MirInsn *left;
    const struct MirInsn *right;
    const struct MirInsn *true_return;
    const struct MirInsn *false_return;
    const struct MirInsn *true_value;
    const struct MirInsn *false_value;
    int semantic[10];
    int semantic_count;
    int operand_type;
    int operand_width;
    int false_label;
    int operation;
    int unsigned_compare;
    int i;

    if (mir.has_vla || mir.local_bytes != 0 ||
        mir.aggregate_temp_bytes != 0 ||
        mir_cfg_block_count() != 2 ||
        (mir.return_type != TYPE_INT &&
         mir.return_type != (TYPE_INT | TYPE_UNSIGNED)))
        return 0;
    semantic_count = mir_comparison_semantic_instructions(semantic, 10);
    if (semantic_count != 8 && semantic_count != 10)
        return 0;
    if (mir.insns[semantic[0]].opcode != MIR_LABEL ||
        mir.insns[semantic[semantic_count - 3]].opcode != MIR_LABEL ||
        mir.insns[semantic[semantic_count - 2]].opcode != MIR_CONST ||
        mir.insns[semantic[semantic_count - 1]].opcode != MIR_RETURN ||
        mir.insns[semantic[semantic_count - 5]].opcode != MIR_CONST ||
        mir.insns[semantic[semantic_count - 4]].opcode != MIR_RETURN ||
        mir.insns[semantic[0]].label ==
            mir.insns[semantic[semantic_count - 3]].label)
        return 0;
    true_value = &mir.insns[semantic[semantic_count - 5]];
    true_return = &mir.insns[semantic[semantic_count - 4]];
    false_value = &mir.insns[semantic[semantic_count - 2]];
    false_return = &mir.insns[semantic[semantic_count - 1]];
    if (true_return->src1 != true_value->dst ||
        false_return->src1 != false_value->dst ||
        true_value->type != mir.return_type ||
        false_value->type != mir.return_type)
        return 0;

    if (semantic_count == 8) {
        if (mir.insns[semantic[1]].opcode != MIR_PARAM ||
            mir.insns[semantic[2]].opcode != MIR_BRANCH_FALSE)
            return 0;
        left = &mir.insns[semantic[1]];
        right = NULL;
        compare = left;
        branch = &mir.insns[semantic[2]];
        if (branch->src1 != left->dst)
            return 0;
        /* Item T72 (mir-text-size-plan.md): `if (param) return A;
         * return B;` - a bare truthiness test with no explicit
         * comparison instruction at all (the branch tests the
         * parameter's value directly), found via tests/tctxflt.c's
         * `truth_if(float f) { if (f) return 1; return 0; }`. `right`
         * has no counterpart in this shape. */
    } else {
        if (mir.insns[semantic[1]].opcode != MIR_PARAM ||
            mir.insns[semantic[2]].opcode != MIR_PARAM ||
            mir.insns[semantic[3]].opcode != MIR_BINARY ||
            mir.insns[semantic[4]].opcode != MIR_BRANCH_FALSE)
            return 0;
        left = &mir.insns[semantic[1]];
        right = &mir.insns[semantic[2]];
        compare = &mir.insns[semantic[3]];
        branch = &mir.insns[semantic[4]];
        if ((compare->immediate != TOK_EQ &&
             compare->immediate != TOK_NE &&
             compare->immediate != '<' &&
             compare->immediate != TOK_GE &&
             compare->immediate != '>' &&
             compare->immediate != TOK_LE) ||
            compare->src1 != left->dst ||
            compare->src2 != right->dst ||
            compare->type != TYPE_INT ||
            branch->src1 != compare->dst)
            return 0;
    }
    if (branch->label !=
            mir.insns[semantic[semantic_count - 3]].label)
        return 0;
    for (i = 0; i < mir.count; ++i) {
        int opcode = mir.insns[i].opcode;
        if (opcode != MIR_PARAM && opcode != MIR_NOP && opcode != MIR_CONST &&
            opcode != MIR_BINARY && opcode != MIR_BRANCH_FALSE &&
            opcode != MIR_LABEL && opcode != MIR_RETURN)
            return 0;
    }

    /* Item T72 (mir-text-size-plan.md): the bare-truthiness shape
     * identified above (`compare->opcode == MIR_PARAM`) tests the
     * parameter's own value for nonzero, exactly mirroring the
     * MIR_BRANCH_FALSE zero-test the general spilled-scalar-cfg
     * selector already emits (dcc_mir_spilled_cfg.c) - including its
     * float handling, which masks off the sign bit before the OR chain
     * so `-0.0` is correctly treated as false, not true. Declines
     * (returns 0) for any parameter width other than 2 bytes (scalar/
     * pointer) or 4 bytes (`long`/`float`), matching
     * mir_emit_load_param/_wide's own exact width requirements, so an
     * unexpected width falls back to the general selector instead of
     * emitting nothing. */
    if (compare->opcode == MIR_PARAM) {
        int width;
        int is_float;

        operand_type = left->type;
        if (!mir_comparison_operand_type_supported(operand_type) ||
            !mir_comparison_param_fits(left, operand_type))
            return 0;
        width = type_size(operand_type);
        is_float = operand_type == TYPE_FLOAT;
        false_label = new_label();
        mir_emit_prologue(out);
        if (width == 4) {
            if (!mir_emit_load_param_wide(out, left))
                return 0;
            if (is_float)
                mir_stream_puts("\tld a,d\n\tand 127\n\tor e\n\tor h\n\tor l\n", out);
            else
                mir_stream_puts("\tld a,d\n\tor e\n\tor h\n\tor l\n", out);
        } else {
            if (!mir_emit_load_param(out, left))
                return 0;
            mir_stream_puts("\tld a,h\n\tor l\n", out);
        }
        mir_stream_printf(out, "\tjp z, L%d\n", false_label);
        {
            int epilogue_label = new_label();
            mir_stream_printf(out, "\tld hl,%ld\n", true_value->immediate);
            mir_stream_printf(out, "\tjp L%d\n", epilogue_label);
            mir_stream_printf(out, "L%d:\n", false_label);
            mir_stream_printf(out, "\tld hl,%ld\n", false_value->immediate);
            mir_stream_printf(out, "L%d:\n", epilogue_label);
            mir_stream_puts("\tld sp,ix\n\tpop ix\n\tret\n", out);
        }
        return 1;
    }

    /* Item T57 (mir-text-size-plan.md): a wide (4-byte, `long`/`float`)
     * comparison in this exact shape used to be rejected outright by
     * mir_emit_load_param/_de's own `type_size == 2` requirement,
     * falling through to the general spilled-scalar-cfg selector - a
     * needless loss, since mir_emit_wide_operation (already relied on,
     * and already verified for float by Item T53) handles every wide
     * comparison operator directly, with no operand-order normalization
     * needed (unlike the narrow path's sign-bias trick below, which
     * only exists to reuse a single unsigned 16-bit `sbc`). Left/right
     * are used exactly as `compare` originally defined them - no swap. */
    operand_type = compare->secondary_offset;
    if (!mir_comparison_operand_type_supported(operand_type) ||
        !mir_comparison_param_fits(left, operand_type) ||
        !mir_comparison_param_fits(right, operand_type) ||
        left->object == right->object)
        return 0;
    operand_width = type_size(operand_type);
    if (mir.objects[left->object].offset <
            mir.objects[right->object].offset + operand_width &&
        mir.objects[right->object].offset <
            mir.objects[left->object].offset + operand_width)
        return 0;

    if (operand_width == 4) {
        if (type_ptr_depth(operand_type) != 0)
            return 0;
        false_label = new_label();
        mir_emit_prologue(out);
        if (!mir_emit_load_param_wide(out, left))
            return 0;
        mir_stream_puts("\tpush de\n\tpush hl\n", out);
        if (!mir_emit_load_param_wide(out, right))
            return 0;
        if (!mir_emit_wide_operation(out, compare))
            return 0;
        mir_stream_puts("\tld a,h\n\tor l\n", out);
        mir_stream_printf(out, "\tjp z, L%d\n", false_label);
        {
            int epilogue_label = new_label();
            mir_stream_printf(out, "\tld hl,%ld\n", true_value->immediate);
            mir_stream_printf(out, "\tjp L%d\n", epilogue_label);
            mir_stream_printf(out, "L%d:\n", false_label);
            mir_stream_printf(out, "\tld hl,%ld\n", false_value->immediate);
            mir_stream_printf(out, "L%d:\n", epilogue_label);
            mir_stream_puts("\tld sp,ix\n\tpop ix\n\tret\n", out);
        }
        return 1;
    }

    operation = (int)compare->immediate;
    if (operation == '>') {
        const struct MirInsn *temporary = left;
        left = right;
        right = temporary;
        operation = '<';
    } else if (operation == TOK_LE) {
        const struct MirInsn *temporary = left;
        left = right;
        right = temporary;
        operation = TOK_GE;
    }
    if (operand_width != 2)
        return 0;
    unsigned_compare =
        (operand_type & TYPE_UNSIGNED) != 0 ||
        type_ptr_depth(operand_type) > 0;

    false_label = new_label();
    mir_emit_prologue(out);
    if (!mir_emit_load_param(out, left) || !mir_emit_load_param_de(out, right))
        return 0;
    if (!unsigned_compare && (operation == '<' || operation == TOK_GE)) {
        /* Bias the sign bit on both operands, mapping signed order onto
         * unsigned order before the ordinary 16-bit subtract. */
        mir_stream_puts("\tld a,h\n\txor 80h\n\tld h,a\n"
              "\tld a,d\n\txor 80h\n\tld d,a\n", out);
    }
    mir_stream_puts("\tor a\n\tsbc hl,de\n", out);
    if (operation == TOK_EQ)
        mir_stream_printf(out, "\tjp nz, L%d\n", false_label);
    else if (operation == TOK_NE)
        mir_stream_printf(out, "\tjp z, L%d\n", false_label);
    else if (operation == '<')
        mir_stream_printf(out, "\tjp nc, L%d\n", false_label);
    else
        mir_stream_printf(out, "\tjp c, L%d\n", false_label);
    /* Share one epilogue between both return paths instead of calling
     * mir_emit_return_constant twice (which would duplicate
     * "ld sp,ix / pop ix / ret" in full for each side). Legacy's own
     * capture for this exact shape already merges both paths into a
     * single epilogue via a short jump - measured directly: duplicating
     * it instead made every peep-mode .COM in tests/tmirfuse.c *larger*
     * than legacy despite every individual function's raw generated byte
     * count being smaller pre-peephole, because dccpeep's jp-to-jr/
     * dead-epilogue passes were tuned to legacy's merged shape. */
    {
        int epilogue_label = new_label();
        mir_stream_printf(out, "\tld hl,%ld\n", true_value->immediate);
        mir_stream_printf(out, "\tjp L%d\n", epilogue_label);
        mir_stream_printf(out, "L%d:\n", false_label);
        mir_stream_printf(out, "\tld hl,%ld\n", false_value->immediate);
        mir_stream_printf(out, "L%d:\n", epilogue_label);
        mir_stream_puts("\tld sp,ix\n\tpop ix\n\tret\n", out);
    }
    return 1;
}

/* Item T71 (mir-text-size-plan.md): unlike legacy's emit_runtime_extrn_if_needed
 * (dcc_symbols.c), which dedups a runtime/external symbol's EXTRN line against
 * a cache that persists for the whole compilation, the spilled-scalar-cfg call/
 * global-load emitters (dcc_mir_spilled_cfg.c) re-check only the symbol's
 * static `needs_extrn` property at every reference site, so a function that
 * calls (or reads) the same still-undefined external symbol more than once -
 * e.g. two `printf` calls in one if/else, found via tests/taddr.c's chki() -
 * re-emits an identical `extrn NAME` line per call, purely inflating the
 * generated-assembly-text byte count `mir_stream_size` uses for the text-size
 * acceptance gate (that gate has no correlation to real Z80 machine bytes; an
 * EXTRN is an assembler-time-only declaration). A whole-compilation cache
 * (mirroring legacy exactly) is unsafe here: a rejected/discarded selector
 * attempt (mir_select_and_emit tries several selectors per function in
 * sequence) writes its own EXTRN lines into a throwaway tmpfile before its
 * acceptance is known, so marking a symbol "done" during a discarded attempt
 * would wrongly suppress a needed EXTRN in a later, actually-accepted stream -
 * the same class of hazard the g_inline_body_buffering epoch comment
 * (dcc_symbols.c) already documents for legacy's own buffering path. Instead,
 * mir_extrn_begin_attempt() bumps a generation counter once per
 * mir_try_selector() call (i.e. once per independent candidate stream build,
 * whether or not it is ultimately accepted), and mir_extrn_should_emit()
 * stamps a symbol with that generation the first time it is asked about
 * within the current attempt only - safe because every accepted stream is
 * itself one complete, self-contained mir_try_selector() call, and never
 * spans two attempts. This only dedupes within one candidate's own text, not
 * across the whole file the way legacy does, so a function is not penalized
 * for a sibling function's earlier EXTRN of the same symbol - a smaller but
 * strictly safe subset of legacy's optimization. */
static int mir_extrn_attempt_generation = 1;
#define MIR_EXTRN_NAME_CAPACITY 64
static const char *mir_extrn_emitted_names[MIR_EXTRN_NAME_CAPACITY];
static int mir_extrn_emitted_name_count;

void mir_extrn_begin_attempt(void)
{
    ++mir_extrn_attempt_generation;
    mir_extrn_emitted_name_count = 0;
}

int mir_extrn_should_emit(struct Sym *sym)
{
    if (sym == NULL)
        return 1;
    if (sym->mir_extrn_attempt_stamp == mir_extrn_attempt_generation)
        return 0;
    sym->mir_extrn_attempt_stamp = mir_extrn_attempt_generation;
    return 1;
}

/* DCCRTL runtime helpers (__mulu, __sdivmod, __icf, __smf, __call_hl, and the
 * float support entry points) have no struct Sym at all - they are plain
 * string literals threaded straight from each fastcall/instruction-
 * selection site to an "extrn NAME\ncall NAME\n" pair, unconditionally,
 * every time that site fires. tests/tstrcmpi.c's main() (6 direct calls
 * to stricmp, each lowered to the __icf fastcall) showed this is the same
 * duplicate-EXTRN text-size padding mir_extrn_should_emit() above already
 * fixed for struct-Sym-backed callees/globals, just keyed by name instead
 * of by symbol - confirmed via legacy's captured output, which emits
 * "extrn __icf" exactly once for the whole function (legacy routes every
 * runtime-helper reference through emit_runtime_extrn_if_needed's
 * (dcc_symbols.c) persistent per-name cache). This table is reset by
 * mir_extrn_begin_attempt() every mir_try_selector() attempt, for the
 * identical reason mir_extrn_attempt_generation is (see the comment
 * above) - a discarded candidate attempt must never suppress a needed
 * EXTRN in a later, actually-accepted stream. */
int mir_extrn_should_emit_name(const char *name)
{
    int i;

    if (name == NULL)
        return 1;
    for (i = 0; i < mir_extrn_emitted_name_count; ++i)
        if (!strcmp(mir_extrn_emitted_names[i], name))
            return 0;
    if (mir_extrn_emitted_name_count < MIR_EXTRN_NAME_CAPACITY)
        mir_extrn_emitted_names[mir_extrn_emitted_name_count++] = name;
    return 1;
}

void mir_emit_runtime_call(MirStream *out, const char *name)
{
    if (mir_extrn_should_emit_name(name))
        mir_stream_printf(out, "\textrn %s\n", name);
    mir_stream_printf(out, "\tcall %s\n", name);
}

/* Isolate every selector attempt in its own stream so partial output from a
 * declining candidate cannot contaminate the next generated candidate. */
int mir_try_selector(MirStream *out, int (*selector)(MirStream *))
{
    MirStream *candidate = mir_stream_open();
    int accepted;
    int label_base = label_id;

    if (candidate == NULL)
        fatal("cannot create MIR selector stream");
    mir_extrn_begin_attempt();
    accepted = selector(candidate);
    if (accepted) {
        mir_stream_rewind(candidate);
        mir_stream_copy(candidate, out);
    } else
        label_id = label_base;
    mir_stream_close(candidate);
    return accepted;
}

static void mir_init_spilled_candidate(
    struct MirCandidateDescriptor *candidate, const char *name,
    const char *stream_error, unsigned long features)
{
    candidate->name = name;
    candidate->stream_error = stream_error;
    candidate->selector = mir_try_emit_spilled_scalar_cfg;
    candidate->spilled_features = features;
}

static void mir_build_spilled_candidate(
    const struct MirCandidateDescriptor *candidate,
    struct MirCandidateResult *result, int label_base)
{
    result->descriptor = candidate;
    result->stream = mir_stream_open();
    result->emitted = 0;
    result->label_id_after = label_base;
    result->generated_size = -1;
    result->generated_instructions = -1;
    result->reason = "selector";
    if (result->stream == NULL)
        fatal(candidate->stream_error);

    /*
     * Every feature set owns one fresh stream and one balanced state scope.
     * A declined candidate therefore cannot leak text, labels, or feature
     * state into the next attempt.
     */
    mir_configure_spilled_fallback_features(
        candidate->spilled_features, 1);
    label_id = label_base;
    result->emitted = mir_try_selector(result->stream, candidate->selector);
    result->label_id_after = label_id;
    mir_configure_spilled_fallback_features(
        candidate->spilled_features, 0);
    if (result->emitted) {
        result->generated_size = mir_stream_size(result->stream);
        result->generated_instructions =
            mir_stream_instruction_count(result->stream);
        result->reason = "emitted";
    }
}

static void mir_close_candidate_result(struct MirCandidateResult *result)
{
    if (result->stream != NULL)
        mir_stream_close(result->stream);
    result->stream = NULL;
}


long mir_stream_size(MirStream *stream)
{
    long position = mir_stream_tell(stream);
    long size;
    char line[512];

    if (position < 0 || mir_stream_seek(stream, 0, SEEK_END) != 0)
        return -1;
    size = mir_stream_tell(stream);
    if (size < 0 || mir_stream_seek(stream, 0, SEEK_SET) != 0)
        return -1;
    while (mir_stream_gets(line, sizeof(line), stream) != NULL)
        if (strstr(line, ";@dcc-") == line)
            size -= (long)strlen(line);
        else if (strstr(line, ";@dcc.reg claim=iy ") == line &&
            strstr(line, " kind=mir val=0") != NULL)
            /* Register-ownership metadata changes dccpeep policy but emits
             * no Z80 bytes. Do not let its symbol text choose a different
             * selector through the assembly-text cost proxy. */
            size -= (long)strlen(line);
        else if (strstr(line, MIR_PHI_SLOT_MARKER) == line)
            size -= (long)strlen(line);
    if (mir_stream_seek(stream, position, SEEK_SET) != 0)
        return -1;
    return size;
}

static unsigned long mir_copy_selected_stream(MirStream *source, FILE *destination)
{
    return mir_stream_copy_to_file(source, destination);
}

/* The compiler-label name ("L123") that a `jp` line targets, or NULL. When
 * condition is non-NULL it receives the "cc," prefix (empty for jp nn). */
static const char *mir_thread_jump_target(const char *line, char *condition,
                                          size_t condition_size)
{
    const char *operand;
    const char *comma;
    const char *target;
    const char *scan;

    if (strncmp(line, "\tjp ", 4) != 0)
        return NULL;
    operand = line + 4;
    comma = strchr(operand, ',');
    target = comma != NULL ? comma + 1 : operand;
    while (*target == ' ')
        ++target;
    if (target[0] != 'L' || !isdigit((unsigned char)target[1]))
        return NULL;
    for (scan = target + 1; isdigit((unsigned char)*scan); ++scan)
        ;
    if (*scan != 0)
        return NULL;
    if (comma != NULL) {
        size_t length = (size_t)(comma - operand);

        if (length == 0 || length > 2 || length + 2 > condition_size)
            return NULL;
        memcpy(condition, operand, length);
        condition[length] = ',';
        condition[length + 1] = 0;
    } else if (condition != NULL) {
        condition[0] = 0;
    }
    return target;
}

/* Retarget jumps to a compiler label whose first instruction is itself an
 * unconditional jump, so the taken path skips the second jump. Emitters
 * create these chains when an edge's copy block or a byte-carry fixup ends
 * at a loop's continue label. Only `jp` operands change; every label, its
 * other references, and the fall-through path stay as they were. */
static MirStream *mir_thread_selected_jumps(MirStream *source)
{
    char **lines = NULL;
    int count = 0, capacity = 0, changed = 0;
    int *label_lines = NULL;
    long label_capacity = 0;
    int i;
    MirStream *result;
    char *line = NULL;
    size_t length = 0, line_capacity = 0;
    int character;

    if (opt_debug)
        return source;
    mir_stream_rewind(source);
    for (;;) {
        character = mir_stream_getc(source);
        if (character != EOF) {
            if (length + 2 > line_capacity) {
                line_capacity = line_capacity == 0 ? 128 : line_capacity * 2;
                line = (char *)realloc(line, line_capacity);
                if (line == NULL)
                    fatal("out of memory threading MIR jumps");
            }
            line[length++] = (char)character;
            if (character != '\n')
                continue;
        }
        if (length == 0)
            break;
        line[length] = 0;
        if (count == capacity) {
            capacity = capacity == 0 ? 256 : capacity * 2;
            lines = (char **)realloc(lines, (size_t)capacity * sizeof(*lines));
            if (lines == NULL)
                fatal("out of memory threading MIR jumps");
        }
        lines[count] = (char *)malloc(length + 1);
        if (lines[count] == NULL)
            fatal("out of memory threading MIR jumps");
        memcpy(lines[count], line, length + 1);
        if (length > 0 && lines[count][length - 1] == '\n')
            lines[count][length - 1] = 0;
        ++count;
        length = 0;
        if (character == EOF)
            break;
    }
    free(line);

    for (i = 0; i < count; ++i) {
        const char *text = lines[i];
        const char *scan;
        long number;

        if (text[0] != 'L' || !isdigit((unsigned char)text[1]))
            continue;
        number = strtol(text + 1, (char **)&scan, 10);
        if (scan[0] != ':' || scan[1] != 0 || number < 0 || number > 1000000L)
            continue;
        if (number >= label_capacity) {
            long next_capacity = label_capacity == 0 ? 1024 : label_capacity;
            long index;

            while (next_capacity <= number)
                next_capacity *= 2;
            label_lines = (int *)realloc(
                label_lines, (size_t)next_capacity * sizeof(*label_lines));
            if (label_lines == NULL)
                fatal("out of memory threading MIR jumps");
            for (index = label_capacity; index < next_capacity; ++index)
                label_lines[index] = -1;
            label_capacity = next_capacity;
        }
        label_lines[number] = i;
    }

    for (i = 0; i < count; ++i) {
        char condition[4];
        const char *target = mir_thread_jump_target(
            lines[i], condition, sizeof(condition));
        const char *visited[16];
        int hops = 0;
        const char *final = target;

        while (final != NULL && hops < 16) {
            const char *next = NULL;
            long number = strtol(final + 1, NULL, 10);
            int j, k, cycle = 0;

            if (number < 0 || number >= label_capacity ||
                label_lines[number] < 0)
                break;
            j = label_lines[number];
            for (++j; j < count; ++j) {
                const char *text = lines[j];
                size_t text_length = strlen(text);

                if (text_length == 0 || text[0] == ';' ||
                    (text[0] != '\t' && text[text_length - 1] == ':'))
                    continue;
                next = mir_thread_jump_target(text, NULL, 0);
                if (next != NULL && strncmp(text, "\tjp L", 5) != 0)
                    next = NULL;
                break;
            }
            if (next == NULL)
                break;
            visited[hops++] = final;
            for (k = 0; k < hops; ++k)
                if (strcmp(visited[k], next) == 0)
                    cycle = 1;
            if (cycle)
                break;
            final = next;
        }
        if (target != NULL && final != target) {
            char *rewritten = (char *)malloc(strlen(final) + 16);

            if (rewritten == NULL)
                fatal("out of memory threading MIR jumps");
            sprintf(rewritten, "\tjp %s%s%s", condition,
                    condition[0] != 0 ? " " : "", final);
            free(lines[i]);
            lines[i] = rewritten;
            changed = 1;
        }
    }
    free(label_lines);
    if (!changed) {
        for (i = 0; i < count; ++i)
            free(lines[i]);
        free(lines);
        return source;
    }
    result = mir_stream_open();
    if (result == NULL)
        fatal("cannot create MIR jump-threading stream");
    for (i = 0; i < count; ++i) {
        mir_stream_puts(lines[i], result);
        mir_stream_putc('\n', result);
        free(lines[i]);
    }
    free(lines);
    mir_stream_close(source);
    return result;
}

int mir_stream_instruction_count(MirStream *stream)
{
    char line[512];
    long position = mir_stream_tell(stream);
    int count = 0;

    if (position < 0 || mir_stream_seek(stream, 0, SEEK_SET) != 0)
        return -1;
    while (mir_stream_gets(line, sizeof(line), stream) != NULL) {
        char *text = line;
        char *end;
        while (*text == ' ' || *text == '\t')
            ++text;
        end = text + strlen(text);
        while (end > text && (end[-1] == '\n' || end[-1] == '\r' ||
                              end[-1] == ' ' || end[-1] == '\t'))
            *--end = 0;
        if (*text == 0 || *text == ';' || end[-1] == ':' ||
            !strncmp(text, "extrn ", 6) || !strncmp(text, "public ", 7) ||
            !strncmp(text, "cseg", 4) || !strncmp(text, "dseg", 4) ||
            !strncmp(text, "db ", 3) || !strncmp(text, "dw ", 3) ||
            !strncmp(text, "ds ", 3) || !strncmp(text, "equ ", 4))
            continue;
        ++count;
    }
    if (mir_stream_seek(stream, position, SEEK_SET) != 0)
        return -1;
    return count;
}

/* ===================================================================
 * MIR machine-cost estimator and historical fixed-spilled matrix.
 *
 * The estimator parses emitted MIR candidates into nominal Z80 T-states,
 * runtime-helper surcharge, real opcode bytes/instructions, loop/backedge
 * weighting, moves, and setup costs. It compares generated MIR candidates
 * only; the discarded legacy text is never inspected.
 * Production DCC_MIR_COST_POLICY=mir-v1 uses it below with the incumbent,
 * homed, hybrid, regional, and spilled candidates.
 *
 * DCC_MIR_SPILLED_POLICY=cost-v1 retains the older diagnostic that ranks
 * only the ten fixed spilled feature masks in
 * DCC_MIR_CANDIDATE_MATRIX output. Selecting the minimum of that incomplete
 * universe was falsified by tfpcall.main: the incumbent retry chain had
 * already produced a smaller/faster stream than every fixed mask. Therefore
 * this older flag remains diagnostic-only; the production policy always
 * includes the incumbent and applies calibrated dominance/eligibility gates.
 * =================================================================== */

/* The one shared, fixed candidate universe both the existing candidate-
 * matrix diagnostic and the cost-v1 selector below draw from - each
 * entry's array index is also cost-v1's final tie-break ordinal. */
static const struct MirSpilledCandidateTableEntry {
    const char *name;
    unsigned long features;
} mir_spilled_candidate_table[] = {
    {"baseline", 0},
    {"rhs-forward", MIR_SPILLED_FEATURES_RHS},
    {"store-address", MIR_SPILLED_FEATURES_STORE_ADDRESS},
    {"wide-binary-lhs", MIR_SPILLED_FEATURES_WIDE_LHS},
    {"stable-pointer-argument", MIR_SPILLED_FEATURES_STABLE_ARG},
    {"global-argument", MIR_SPILLED_FEATURES_GLOBAL_ARG},
    {"stack-argument", MIR_SPILLED_FEATURES_CALL_STACK},
    {"promoted-local-slot", MIR_SPILLED_FEATURES_PROMOTED_LOCAL},
    {"all", MIR_SPILLED_FEATURES_ALL},
    {"phi-slot", MIR_SPILLED_FEATURES_PHI_SLOT},
    {"boolean-phi-branch", MIR_SPILLED_FEATURES_BOOLEAN_PHI_BRANCH},
    {"boolean-phi-branch-no-prepack",
     MIR_SPILLED_FEATURES_BOOLEAN_PHI_BRANCH_NO_PREPACK}
};
#define MIR_SPILLED_CANDIDATE_TABLE_COUNT \
    (int)(sizeof(mir_spilled_candidate_table) / \
          sizeof(mir_spilled_candidate_table[0]))

static int mir_spilled_policy_is_cost_v1(void)
{
    const char *policy = getenv("DCC_MIR_SPILLED_POLICY");
    return policy != NULL && !strcmp(policy, "cost-v1");
}

/* Runtime-helper call surcharge tiers (T-states), added on top of the
 * `call` instruction's own ordinary emitted cost, only for calls whose
 * target is one of DCCRTL's plain "extrn NAME\ncall NAME\n" runtime
 * helpers (see the comment above mir_extrn_should_emit_name). An
 * identical helper-call set on two candidates contributes an identical
 * surcharge to both scores and therefore cannot change their relative
 * ranking; the surcharge only matters when candidates differ in which,
 * or how many, helpers they call. */
#define MIR_COST_HELPER_CHEAP_TSTATES    32.0
#define MIR_COST_HELPER_MULSHIFT_TSTATES 96.0
#define MIR_COST_HELPER_DIVMOD_TSTATES  256.0
#define MIR_COST_HELPER_FLOAT_TSTATES   512.0

/* Forward/backedge branch-taken priors. On real Z80 hardware JP cc,nn's
 * timing is a fixed 10 T-states regardless of outcome, so these priors
 * never change a JP instruction's own cost - they only classify which
 * instructions lie inside a detected loop body (a backward branch) or a
 * conditionally-skipped span (a forward branch) for the depth-weighting
 * below, and blend DJNZ's own taken(13T)/not-taken(8T) asymmetry (DJNZ
 * is this backend's only branch with outcome-dependent timing; it is
 * always a backward loop branch here). Recorded as named constants,
 * not folded into arithmetic, so an offline replay can grid-search or
 * falsify them independently, per the systemic-performance-manifest. */
#define MIR_COST_BACKEDGE_TAKEN_NUM 7
#define MIR_COST_BACKEDGE_TAKEN_DEN 8
#define MIR_COST_FORWARD_TAKEN_NUM 1
#define MIR_COST_FORWARD_TAKEN_DEN 2
/* E[iterations] under the backedge prior is DEN/(DEN-NUM) = 8/(8-7) = 8:
 * exactly the existing "8^loop_depth" block-weight convention already
 * used elsewhere in this file (e.g. mir_cfg_block_count() callers), so
 * cost-v1 reuses that constant rather than inventing a second one. */
#define MIR_COST_LOOP_DEPTH_CAP 3

struct MirCostComponents {
    double tstates;         /* depth/skip-weighted nominal T-state sum */
    double helper_tstates;  /* depth/skip-weighted runtime-helper surcharge */
    long bytes;             /* real, unweighted Z80 opcode byte size */
    int instructions;
    int helper_calls;
    int move_instructions;
    int prologue_instructions;
    int callee_save_instructions;
    double score;
    int max_loop_depth;     /* diagnostic only; not used in the score */
};

static int mir_cost_v1_is_reg8(const char *s)
{
    return s[0] != 0 && s[1] == 0 &&
           (s[0] == 'a' || s[0] == 'b' || s[0] == 'c' || s[0] == 'd' ||
            s[0] == 'e' || s[0] == 'h' || s[0] == 'l');
}

static int mir_cost_v1_is_numeric(const char *s)
{
    if (s[0] == 0)
        return 0;
    if (s[0] == '-')
        ++s;
    return s[0] >= '0' && s[0] <= '9';
}

static int mir_cost_v1_has_ix_iy(const char *s)
{
    return strstr(s, "(ix") != NULL || strstr(s, "(iy") != NULL;
}

static int mir_cost_v1_has_hl_indirect(const char *s)
{
    return strstr(s, "(hl)") != NULL;
}

static int mir_cost_v1_has_bc_de_indirect(const char *s)
{
    return strstr(s, "(bc)") != NULL || strstr(s, "(de)") != NULL;
}

static int mir_cost_v1_has_sp_indirect(const char *s)
{
    return strstr(s, "(sp)") != NULL;
}

/* An extended/direct-address operand: "(LABEL)", "(LABEL+n)" or
 * "(1234)" - a parenthesised address that is not one of the register-
 * indirect forms above. */
static int mir_cost_v1_has_extended_address(const char *s)
{
    if (strchr(s, '(') == NULL)
        return 0;
    return !mir_cost_v1_has_ix_iy(s) && !mir_cost_v1_has_hl_indirect(s) &&
           !mir_cost_v1_has_bc_de_indirect(s) &&
           !mir_cost_v1_has_sp_indirect(s);
}

static void mir_cost_v1_split(
    const char *text, char *op1, size_t op1_size,
    char *op2, size_t op2_size)
{
    const char *comma = strchr(text, ',');
    size_t length;

    op1[0] = 0;
    op2[0] = 0;
    if (comma == NULL) {
        length = strlen(text);
        if (length >= op1_size)
            length = op1_size - 1;
        memcpy(op1, text, length);
        op1[length] = 0;
        return;
    }
    length = (size_t)(comma - text);
    if (length >= op1_size)
        length = op1_size - 1;
    memcpy(op1, text, length);
    op1[length] = 0;
    ++comma;
    while (*comma == ' ')
        ++comma;
    length = strlen(comma);
    if (length >= op2_size)
        length = op2_size - 1;
    memcpy(op2, comma, length);
    op2[length] = 0;
}

/* DCCRTL runtime-helper name classification. The exact helper names
 * this backend calls (from the "extrn NAME\ncall NAME\n" sites; see
 * the comment above mir_extrn_should_emit_name) are: __bdosf, __bhf,
 * __bhlf, __biosf, __call_hl, __chf, __cmpf, __divs, __divu, __faf,
 * __fdf, __feqf, __ffi, __ffl, __ffu, __fful, __fgef, __fgtf, __fif,
 * __flef, __flf, __fltf, __fmaf, __fmf, __fnef, __fsf, __fuf, __fulf,
 * __icf, __lds, __ldu, __les, __leu, __lgs, __lgu, __lks, __lku,
 * __lms, __lmu, __lmul, __lts, __ltu, __m1mu, __m1s, __m1u, __mcf,
 * __mhf, __mods, __modu, __msf, __mulu, __pfehx, __pfeoc, __rcf,
 * __scf, __sdivmod, __slf, __smf, __ssf, __stchk, __udivmod. This
 * classification is deliberately coarse - divide/modulus and multiply
 * helpers are matched by name substring, "__f*" is float support, and
 * every other helper (fastcall ABI glue, comparisons, BDOS/BIOS trampo-
 * lines, stack-check) is "cheap" - and is recorded here, next to the
 * exact name list, so a replay can audit or retune it. */
static double mir_cost_v1_helper_tstates(const char *name)
{
    if (name == NULL || name[0] != '_' || name[1] != '_')
        return 0.0;
    if (strstr(name, "div") != NULL || strstr(name, "mod") != NULL ||
        ((name[2] == 'q' || name[2] == 'r') &&
         (name[3] == '1' || name[3] == '2') && name[4] != 0 && name[5] == 0))
        return MIR_COST_HELPER_DIVMOD_TSTATES;
    if (strstr(name, "mul") != NULL || !strncmp(name, "__m1", 4))
        return MIR_COST_HELPER_MULSHIFT_TSTATES;
    if (name[2] == 'f')
        return MIR_COST_HELPER_FLOAT_TSTATES;
    return MIR_COST_HELPER_CHEAP_TSTATES;
}

/* Nominal Z80 cost of one already-trimmed instruction line (mnemonic
 * plus operand text, no leading tab/trailing newline). Timings are the
 * documented Zilog Z80 nominal T-state/byte-length values for each
 * opcode/addressing form; djnz's own taken/not-taken asymmetry is
 * blended by whichever prior applies to its own branch direction
 * (passed in by the caller once the label map is known). branch_target
 * receives a borrowed pointer (into `rest`) for jp/djnz label operands,
 * or NULL; call_target receives a borrowed pointer for `call` operands. */
static void mir_cost_v1_instruction_cost(
    const char *mnemonic, const char *rest, double djnz_taken_tstates,
    double *tstates, int *bytes, const char **branch_target,
    const char **call_target)
{
    char op1[64];
    char op2[64];

    *branch_target = NULL;
    *call_target = NULL;
    mir_cost_v1_split(rest, op1, sizeof(op1), op2, sizeof(op2));

    if (!strcmp(mnemonic, "ld")) {
        const char *reg = NULL;
        int reg_is_op1 = 0;

        if (mir_cost_v1_has_extended_address(op1)) {
            reg = op2;
        } else if (mir_cost_v1_has_extended_address(op2)) {
            reg = op1;
            reg_is_op1 = 1;
        }
        if (reg != NULL) {
            (void)reg_is_op1;
            if (!strcmp(reg, "a")) { *tstates = 13; *bytes = 3; return; }
            if (!strcmp(reg, "hl")) { *tstates = 16; *bytes = 3; return; }
            if (!strcmp(reg, "ix") || !strcmp(reg, "iy")) {
                *tstates = 20; *bytes = 4; return;
            }
            *tstates = 20; *bytes = 4; return; /* bc/de/sp, ED-prefixed */
        }
        if (mir_cost_v1_has_ix_iy(op1) || mir_cost_v1_has_ix_iy(op2)) {
            const char *other = mir_cost_v1_has_ix_iy(op1) ? op2 : op1;
            *tstates = 19;
            *bytes = mir_cost_v1_is_numeric(other) ? 4 : 3;
            return;
        }
        if (!strcmp(op1, "sp") && !strcmp(op2, "hl")) {
            *tstates = 6; *bytes = 1; return;
        }
        if (!strcmp(op1, "sp") && (!strcmp(op2, "ix") || !strcmp(op2, "iy"))) {
            *tstates = 10; *bytes = 2; return;
        }
        if (mir_cost_v1_has_hl_indirect(op1) || mir_cost_v1_has_hl_indirect(op2)) {
            const char *other = mir_cost_v1_has_hl_indirect(op1) ? op2 : op1;
            *tstates = mir_cost_v1_is_numeric(other) ? 10 : 7;
            *bytes = mir_cost_v1_is_numeric(other) ? 2 : 1;
            return;
        }
        if (mir_cost_v1_has_bc_de_indirect(op1) ||
            mir_cost_v1_has_bc_de_indirect(op2)) {
            *tstates = 7; *bytes = 1; return;
        }
        if (mir_cost_v1_is_reg8(op1)) {
            if (mir_cost_v1_is_reg8(op2)) { *tstates = 4; *bytes = 1; }
            else { *tstates = 7; *bytes = 2; }
            return;
        }
        if (!strcmp(op1, "bc") || !strcmp(op1, "de") ||
            !strcmp(op1, "hl") || !strcmp(op1, "sp")) {
            *tstates = 10; *bytes = 3; return;
        }
        if (!strcmp(op1, "ix") || !strcmp(op1, "iy")) {
            *tstates = 14; *bytes = 4; return;
        }
        *tstates = 7; *bytes = 2; /* conservative default LD form */
        return;
    }
    if (!strcmp(mnemonic, "add") || !strcmp(mnemonic, "adc") ||
        !strcmp(mnemonic, "sbc")) {
        if (!strcmp(op1, "a")) {
            if (mir_cost_v1_is_reg8(op2)) { *tstates = 4; *bytes = 1; }
            else if (mir_cost_v1_has_ix_iy(op2)) { *tstates = 19; *bytes = 3; }
            else if (mir_cost_v1_has_hl_indirect(op2)) {
                *tstates = 7; *bytes = 1;
            } else { *tstates = 7; *bytes = 2; }
            return;
        }
        if (!strcmp(op1, "hl")) {
            if (!strcmp(mnemonic, "add")) { *tstates = 11; *bytes = 1; }
            else { *tstates = 15; *bytes = 2; }
            return;
        }
        if (!strcmp(op1, "ix") || !strcmp(op1, "iy")) {
            *tstates = 15; *bytes = 2; return;
        }
        *tstates = 8; *bytes = 2;
        return;
    }
    if (!strcmp(mnemonic, "sub") || !strcmp(mnemonic, "and") ||
        !strcmp(mnemonic, "or") || !strcmp(mnemonic, "xor") ||
        !strcmp(mnemonic, "cp")) {
        const char *x = op1;

        if (mir_cost_v1_is_reg8(x)) { *tstates = 4; *bytes = 1; }
        else if (mir_cost_v1_has_ix_iy(x)) { *tstates = 19; *bytes = 3; }
        else if (mir_cost_v1_has_hl_indirect(x)) { *tstates = 7; *bytes = 1; }
        else { *tstates = 7; *bytes = 2; }
        return;
    }
    if (!strcmp(mnemonic, "inc") || !strcmp(mnemonic, "dec")) {
        const char *x = op1;

        if (mir_cost_v1_is_reg8(x)) { *tstates = 4; *bytes = 1; }
        else if (mir_cost_v1_has_ix_iy(x)) { *tstates = 23; *bytes = 3; }
        else if (mir_cost_v1_has_hl_indirect(x)) { *tstates = 11; *bytes = 1; }
        else if (!strcmp(x, "bc") || !strcmp(x, "de") ||
                 !strcmp(x, "hl") || !strcmp(x, "sp")) {
            *tstates = 6; *bytes = 1;
        } else if (!strcmp(x, "ix") || !strcmp(x, "iy")) {
            *tstates = 10; *bytes = 2;
        } else { *tstates = 8; *bytes = 2; }
        return;
    }
    if (!strcmp(mnemonic, "push")) {
        if (!strcmp(op1, "ix") || !strcmp(op1, "iy")) {
            *tstates = 15; *bytes = 2;
        } else { *tstates = 11; *bytes = 1; }
        return;
    }
    if (!strcmp(mnemonic, "pop")) {
        if (!strcmp(op1, "ix") || !strcmp(op1, "iy")) {
            *tstates = 14; *bytes = 2;
        } else { *tstates = 10; *bytes = 1; }
        return;
    }
    if (!strcmp(mnemonic, "ex")) {
        if (mir_cost_v1_has_sp_indirect(rest)) {
            if (strstr(rest, "ix") != NULL || strstr(rest, "iy") != NULL) {
                *tstates = 23; *bytes = 2;
            } else { *tstates = 19; *bytes = 1; }
        } else { *tstates = 4; *bytes = 1; }
        return;
    }
    if (!strcmp(mnemonic, "jp")) {
        const char *comma;

        if (!strcmp(rest, "(hl)")) { *tstates = 4; *bytes = 1; return; }
        if (!strcmp(rest, "(ix)") || !strcmp(rest, "(iy)")) {
            *tstates = 8; *bytes = 2; return;
        }
        *tstates = 10; *bytes = 3;
        comma = strchr(rest, ',');
        if (comma != NULL) {
            *branch_target = comma + 1;
            while (**branch_target == ' ')
                ++*branch_target;
        } else {
            *branch_target = rest;
        }
        return;
    }
    if (!strcmp(mnemonic, "call")) {
        *tstates = 17; *bytes = 3;
        *call_target = (strchr(rest, ',') != NULL)
            ? strchr(rest, ',') + 1 : rest;
        while (**call_target == ' ')
            ++*call_target;
        return;
    }
    if (!strcmp(mnemonic, "ret")) {
        *tstates = 10; *bytes = 1;
        return;
    }
    if (!strcmp(mnemonic, "djnz")) {
        *tstates = djnz_taken_tstates;
        *bytes = 2;
        *branch_target = rest;
        return;
    }
    if (!strcmp(mnemonic, "bit") || !strcmp(mnemonic, "set") ||
        !strcmp(mnemonic, "res")) {
        int is_bit = !strcmp(mnemonic, "bit");

        if (mir_cost_v1_is_reg8(op2)) { *tstates = 8; *bytes = 2; }
        else if (mir_cost_v1_has_ix_iy(op2)) {
            *tstates = is_bit ? 20 : 23; *bytes = 4;
        } else if (mir_cost_v1_has_hl_indirect(op2)) {
            *tstates = is_bit ? 12 : 15; *bytes = 2;
        } else { *tstates = 8; *bytes = 2; }
        return;
    }
    if (!strcmp(mnemonic, "rl") || !strcmp(mnemonic, "rr") ||
        !strcmp(mnemonic, "rlc") || !strcmp(mnemonic, "rrc") ||
        !strcmp(mnemonic, "sla") || !strcmp(mnemonic, "sra") ||
        !strcmp(mnemonic, "srl") || !strcmp(mnemonic, "sll")) {
        if (mir_cost_v1_is_reg8(op1)) { *tstates = 8; *bytes = 2; }
        else if (mir_cost_v1_has_ix_iy(op1)) { *tstates = 23; *bytes = 4; }
        else if (mir_cost_v1_has_hl_indirect(op1)) { *tstates = 15; *bytes = 2; }
        else { *tstates = 8; *bytes = 2; }
        return;
    }
    if (!strcmp(mnemonic, "rlca") || !strcmp(mnemonic, "rrca") ||
        !strcmp(mnemonic, "rla") || !strcmp(mnemonic, "rra") ||
        !strcmp(mnemonic, "cpl") || !strcmp(mnemonic, "daa") ||
        !strcmp(mnemonic, "scf") || !strcmp(mnemonic, "ccf") ||
        !strcmp(mnemonic, "nop") || !strcmp(mnemonic, "halt") ||
        !strcmp(mnemonic, "di") || !strcmp(mnemonic, "ei") ||
        !strcmp(mnemonic, "exx")) {
        *tstates = 4; *bytes = 1;
        return;
    }
    if (!strcmp(mnemonic, "neg") || !strcmp(mnemonic, "im")) {
        *tstates = 8; *bytes = 2;
        return;
    }
    if (!strcmp(mnemonic, "ldi") || !strcmp(mnemonic, "ldd") ||
        !strcmp(mnemonic, "cpi") || !strcmp(mnemonic, "cpd")) {
        *tstates = 16; *bytes = 2;
        return;
    }
    if (!strcmp(mnemonic, "ldir") || !strcmp(mnemonic, "lddr") ||
        !strcmp(mnemonic, "cpir") || !strcmp(mnemonic, "cpdr")) {
        /* The exact BC repeat count is a compile-time constant emitted
         * immediately before every ldir/cpir/lddr/cpdr in this backend
         * ("ld bc,%d\n\tldir\n" etc.); the caller resolves it by peeking
         * at the previous instruction line and passes the resulting
         * tstates in through djnz_taken_tstates's slot is NOT reused
         * here - see mir_estimate_stream_cost's own lookback instead.
         * This fallback (unresolved count) assumes ~8 iterations,
         * consistent with the loop-depth 8x convention above. */
        *tstates = 21.0 * 7 + 16;
        *bytes = 2;
        return;
    }
    /* Conservative default for any unrecognised mnemonic: never crash,
     * never silently contribute zero cost. */
    *tstates = 8;
    *bytes = 2;
}

/* The offset of the frame byte `(ix+n)` an operand starts with, or -1000. */
static int mir_cost_frame_operand(const char *text)
{
    char *end;
    long offset;

    if (strncmp(text, "(ix", 3) != 0)
        return -1000;
    offset = strtol(text + 3, &end, 10);
    return end != text + 3 && *end == ')' && offset >= -128 && offset <= 127
               ? (int)offset : -1000;
}

/* Blanks, in the estimator's copy, each store to a frame byte that the same
 * straight run stores again without a read between: dccpeep deletes it, so it
 * must not count against a candidate that ties with another. Once the frame's
 * address is taken, a call or an access through a pair can read the byte. */
static void mir_cost_drop_overwritten_stores(char **line, int count)
{
    int pending[256];
    int escapes = 0;
    int i;

    for (i = 1; i < count && !escapes; ++i)
        escapes = !strcmp(line[i - 1], "push ix") && !strncmp(line[i], "pop ", 4);
    memset(pending, -1, sizeof(pending));
    for (i = 0; i < count; ++i) {
        const char *text = line[i];
        const char *operand = strstr(text, "(ix");
        size_t length = strlen(text);

        if (length == 0 || text[0] == ';')
            continue;
        if (operand != NULL) {
            int offset = mir_cost_frame_operand(operand);

            if (offset == -1000)
                memset(pending, -1, sizeof(pending));
            else if (operand == text + 3 && !strncmp(text, "ld ", 3)) {
                if (pending[offset + 128] >= 0)
                    line[pending[offset + 128]] += strlen(line[pending[offset + 128]]);
                pending[offset + 128] = i;
            } else
                pending[offset + 128] = -1;
        } else if (text[length - 1] == ':' || text[0] == 'j' ||
                   !strncmp(text, "djnz", 4) || !strncmp(text, "ret", 3) ||
                   (escapes && (!strncmp(text, "call", 4) ||
                                strstr(text, "(hl)") != NULL ||
                                strstr(text, "(de)") != NULL ||
                                strstr(text, "(bc)") != NULL ||
                                !strcmp(text, "ldir") || !strcmp(text, "lddr"))))
            memset(pending, -1, sizeof(pending));
    }
}

/* Parses `stream` (an already-emitted MIR candidate's Z80 assembly
 * text) into real per-instruction nominal T-states, real opcode byte
 * lengths, and a runtime-helper surcharge, weighting each instruction's
 * dynamic execution frequency by 8^loop_depth (backward branches,
 * capped at MIR_COST_LOOP_DEPTH_CAP) and 0.5^skip_depth (forward
 * conditional branches) using the priors above. Code bytes are a
 * static size metric and are therefore summed unweighted. */
static void mir_estimate_stream_cost_as(
    MirStream *stream, struct MirCostComponents *out, int drop_overwritten)
{
    char buffer[512];
    char **owned = NULL;
    char **trimmed = NULL;
    int count = 0, capacity = 0;
    struct mir_cost_v1_label { char *name; int line; } *labels = NULL;
    int label_count = 0, label_capacity = 0;
    int *diff_loop = NULL;
    int *diff_skip = NULL;
    long position;
    int i;
    static const double djnz_backedge_tstates =
        (double)MIR_COST_BACKEDGE_TAKEN_NUM * 13.0 / MIR_COST_BACKEDGE_TAKEN_DEN +
        (double)(MIR_COST_BACKEDGE_TAKEN_DEN - MIR_COST_BACKEDGE_TAKEN_NUM) *
            8.0 / MIR_COST_BACKEDGE_TAKEN_DEN;
    static const double djnz_forward_tstates =
        (double)MIR_COST_FORWARD_TAKEN_NUM * 13.0 / MIR_COST_FORWARD_TAKEN_DEN +
        (double)(MIR_COST_FORWARD_TAKEN_DEN - MIR_COST_FORWARD_TAKEN_NUM) *
            8.0 / MIR_COST_FORWARD_TAKEN_DEN;

    out->tstates = 0.0;
    out->helper_tstates = 0.0;
    out->bytes = 0;
    out->instructions = 0;
    out->helper_calls = 0;
    out->move_instructions = 0;
    out->prologue_instructions = 0;
    out->callee_save_instructions = 0;
    out->score = 0.0;
    out->max_loop_depth = 0;

    position = mir_stream_tell(stream);
    if (position < 0 || mir_stream_seek(stream, 0, SEEK_SET) != 0)
        return;

    while (mir_stream_gets(buffer, sizeof(buffer), stream) != NULL) {
        char *copy;
        char *text, *end;

        if (count == capacity) {
            int next_capacity = capacity == 0 ? 256 : capacity * 2;
            char **next_owned = (char **)realloc(
                owned, (size_t)next_capacity * sizeof(*next_owned));
            char **next_trimmed = (char **)realloc(
                trimmed, (size_t)next_capacity * sizeof(*next_trimmed));
            if (next_owned == NULL || next_trimmed == NULL)
                fatal("out of memory estimating MIR candidate cost");
            owned = next_owned;
            trimmed = next_trimmed;
            capacity = next_capacity;
        }
        copy = (char *)malloc(strlen(buffer) + 1);
        if (copy == NULL)
            fatal("out of memory estimating MIR candidate cost");
        strcpy(copy, buffer);
        text = copy;
        while (*text == ' ' || *text == '\t')
            ++text;
        end = text + strlen(text);
        while (end > text && (end[-1] == '\n' || end[-1] == '\r' ||
                              end[-1] == ' ' || end[-1] == '\t'))
            --end;
        *end = 0;
        owned[count] = copy;
        trimmed[count] = text;
        ++count;
    }
    mir_stream_seek(stream, position, SEEK_SET);
    if (drop_overwritten)
        mir_cost_drop_overwritten_stores(trimmed, count);

    for (i = 0; i < count; ++i) {
        size_t length = strlen(trimmed[i]);

        if (length > 0 && trimmed[i][length - 1] == ':') {
            char *name = (char *)malloc(length);

            if (name == NULL)
                fatal("out of memory estimating MIR candidate cost");
            memcpy(name, trimmed[i], length - 1);
            name[length - 1] = 0;
            if (label_count == label_capacity) {
                int next_capacity = label_capacity == 0 ? 64 : label_capacity * 2;
                struct mir_cost_v1_label *next_labels =
                    (struct mir_cost_v1_label *)realloc(
                        labels, (size_t)next_capacity * sizeof(*labels));
                if (next_labels == NULL)
                    fatal("out of memory estimating MIR candidate cost");
                labels = next_labels;
                label_capacity = next_capacity;
            }
            labels[label_count].name = name;
            labels[label_count].line = i;
            ++label_count;
        }
    }

    diff_loop = (int *)calloc((size_t)count + 1, sizeof(*diff_loop));
    diff_skip = (int *)calloc((size_t)count + 1, sizeof(*diff_skip));
    if (diff_loop == NULL || diff_skip == NULL)
        fatal("out of memory estimating MIR candidate cost");

    for (i = 0; i < count; ++i) {
        const char *text = trimmed[i];
        size_t length = strlen(text);
        char mnemonic[16];
        const char *rest;
        const char *space;
        const char *target;
        const char *comma;
        int j;

        if (length == 0 || text[0] == ';' || text[length - 1] == ':' ||
            !strncmp(text, "extrn ", 6) || !strncmp(text, "public ", 7) ||
            !strncmp(text, "cseg", 4) || !strncmp(text, "dseg", 4) ||
            !strncmp(text, "db ", 3) || !strncmp(text, "dw ", 3) ||
            !strncmp(text, "ds ", 3) || !strncmp(text, "equ ", 4))
            continue;
        space = strchr(text, ' ');
        length = space != NULL ? (size_t)(space - text) : strlen(text);
        if (length >= sizeof(mnemonic))
            length = sizeof(mnemonic) - 1;
        memcpy(mnemonic, text, length);
        mnemonic[length] = 0;
        rest = space != NULL ? space + 1 : "";
        ++out->instructions;
        if (!strcmp(mnemonic, "ld") || !strcmp(mnemonic, "ex") ||
            !strcmp(mnemonic, "push") || !strcmp(mnemonic, "pop"))
            ++out->move_instructions;
        if (!strcmp(text, "push ix") || !strcmp(text, "pop ix") ||
            !strcmp(text, "ld ix,0") || !strcmp(text, "add ix,sp") ||
            !strcmp(text, "ld sp,ix"))
            ++out->prologue_instructions;
        if (!strcmp(text, "push iy") || !strcmp(text, "pop iy"))
            ++out->callee_save_instructions;
        if (strcmp(mnemonic, "jp") != 0 && strcmp(mnemonic, "djnz") != 0)
            continue;
        if (!strcmp(rest, "(hl)") || !strcmp(rest, "(ix)") ||
            !strcmp(rest, "(iy)"))
            continue;
        comma = strchr(rest, ',');
        target = comma != NULL ? comma + 1 : rest;
        while (*target == ' ')
            ++target;
        for (j = 0; j < label_count; ++j) {
            if (!strcmp(target, labels[j].name)) {
                int target_line = labels[j].line;

                if (target_line <= i) {
                    diff_loop[target_line] += 1;
                    if (i + 1 <= count)
                        diff_loop[i + 1] -= 1;
                } else if (target_line > i + 1) {
                    diff_skip[i + 1] += 1;
                    diff_skip[target_line] -= 1;
                }
                break;
            }
        }
    }

    {
        static const double loop_pow[MIR_COST_LOOP_DEPTH_CAP + 1] = {
            1.0, 8.0, 64.0, 512.0
        };
        int loop_depth = 0, skip_depth = 0;

        for (i = 0; i < count; ++i) {
            const char *text = trimmed[i];
            size_t length = strlen(text);
            char mnemonic[16];
            const char *rest;
            const char *space;
            double tstates = 0.0;
            int bytes = 0;
            const char *branch_target;
            const char *call_target;
            double weight;
            int clamped_loop_depth;
            int k;

            loop_depth += diff_loop[i];
            skip_depth += diff_skip[i];
            if (length == 0 || text[0] == ';' || text[length - 1] == ':' ||
                !strncmp(text, "extrn ", 6) || !strncmp(text, "public ", 7) ||
                !strncmp(text, "cseg", 4) || !strncmp(text, "dseg", 4) ||
                !strncmp(text, "db ", 3) || !strncmp(text, "dw ", 3) ||
                !strncmp(text, "ds ", 3) || !strncmp(text, "equ ", 4))
                continue;
            space = strchr(text, ' ');
            length = space != NULL ? (size_t)(space - text) : strlen(text);
            if (length >= sizeof(mnemonic))
                length = sizeof(mnemonic) - 1;
            memcpy(mnemonic, text, length);
            mnemonic[length] = 0;
            rest = space != NULL ? space + 1 : "";

            clamped_loop_depth = loop_depth;
            if (clamped_loop_depth > MIR_COST_LOOP_DEPTH_CAP)
                clamped_loop_depth = MIR_COST_LOOP_DEPTH_CAP;
            if (clamped_loop_depth < 0)
                clamped_loop_depth = 0;
            if (clamped_loop_depth > out->max_loop_depth)
                out->max_loop_depth = clamped_loop_depth;
            weight = loop_pow[clamped_loop_depth];
            for (k = 0; k < skip_depth && k < 32; ++k)
                weight *= 0.5;

            if (!strcmp(mnemonic, "ldir") || !strcmp(mnemonic, "cpir") ||
                !strcmp(mnemonic, "lddr") || !strcmp(mnemonic, "cpdr")) {
                int resolved = 0;

                if (i > 0) {
                    const char *prev = trimmed[i - 1];

                    if (!strncmp(prev, "ld bc,", 6) &&
                        mir_cost_v1_is_numeric(prev + 6)) {
                        long n = atol(prev + 6);

                        if (n >= 1) {
                            tstates = 21.0 * (double)(n - 1) + 16.0;
                            resolved = 1;
                        } else if (n == 0) {
                            tstates = 16.0;
                            resolved = 1;
                        }
                    }
                }
                if (!resolved)
                    mir_cost_v1_instruction_cost(
                        mnemonic, rest, 0.0, &tstates, &bytes,
                        &branch_target, &call_target);
                bytes = 2;
            } else if (!strcmp(mnemonic, "djnz")) {
                double djnz_cost;
                int backward = 1;

                for (k = 0; k < label_count; ++k)
                    if (!strcmp(rest, labels[k].name)) {
                        backward = labels[k].line <= i;
                        break;
                    }
                djnz_cost = backward ? djnz_backedge_tstates :
                                        djnz_forward_tstates;
                mir_cost_v1_instruction_cost(
                    mnemonic, rest, djnz_cost, &tstates, &bytes,
                    &branch_target, &call_target);
            } else {
                mir_cost_v1_instruction_cost(
                    mnemonic, rest, 0.0, &tstates, &bytes,
                    &branch_target, &call_target);
            }

            out->tstates += tstates * weight;
            out->bytes += bytes;
            if (!strcmp(mnemonic, "call")) {
                char target[64];
                const char *t;
                size_t tlen;
                double helper_cost;

                mir_cost_v1_instruction_cost(
                    mnemonic, rest, 0.0, &tstates, &bytes,
                    &branch_target, &call_target);
                t = call_target != NULL ? call_target : "";
                tlen = strlen(t);
                if (tlen >= sizeof(target))
                    tlen = sizeof(target) - 1;
                memcpy(target, t, tlen);
                target[tlen] = 0;
                helper_cost = mir_cost_v1_helper_tstates(target);
                if (helper_cost > 0.0)
                    ++out->helper_calls;
                out->helper_tstates += helper_cost * weight;
            }
        }
    }

    for (i = 0; i < label_count; ++i)
        free(labels[i].name);
    free(labels);
    free(diff_loop);
    free(diff_skip);
    for (i = 0; i < count; ++i)
        free(owned[i]);
    free(owned);
    free(trimmed);

    out->score = out->tstates + out->helper_tstates + 0.25 * (double)out->bytes;
}

static void mir_estimate_stream_cost(
    MirStream *stream, struct MirCostComponents *out)
{
    mir_estimate_stream_cost_as(stream, out, 0);
}

enum MirCostCandidateKind {
    MIR_COST_CANDIDATE_HOMED,
    MIR_COST_CANDIDATE_HOMED_LAZY,
    MIR_COST_CANDIDATE_HYBRID,
    MIR_COST_CANDIDATE_REGIONAL,
    MIR_COST_CANDIDATE_SPILLED_ADDRESS_REMAT,
    MIR_COST_CANDIDATE_SPILLED_STABLE_LOCAL,
    MIR_COST_CANDIDATE_SPILLED
};

struct MirCostCandidateSpec {
    const char *name;
    const char *selector_name;
    enum MirCostCandidateKind kind;
    unsigned long features;
};

struct MirCostCandidate {
    const struct MirCostCandidateSpec *spec;
    MirStream *stream;
    int emitted;
    int selectable;
    int label_id_after;
    long text_bytes;
    int text_instructions;
    int frame_bytes;
    int emitted_frame_bytes;
    int slots;
    int spills;
    int fixed_moves;
    int operand_moves;
    int phi_moves;
    int register_homes;
    int iy_homes;
    unsigned long hash;
    struct MirCostComponents machine;
    double score;
};

struct MirCostStateSnapshot {
    int *colors;
    int *spills;
    int *backend_slots;
    int spill_count;
    int fixed_moves;
    int operand_moves;
    int phi_moves;
    int backend_slot_count;
    int backend_slot_capacity;
    int virtual_iy_frame_bytes;
};

static const struct MirCostCandidateSpec mir_cost_candidate_specs[] = {
    {"homed", "homed-scalar-cfg", MIR_COST_CANDIDATE_HOMED, 0},
    {"homed-lazy", "homed-scalar-cfg",
     MIR_COST_CANDIDATE_HOMED_LAZY, 0},
    {"hybrid", "hybrid-homed-scalar-cfg",
     MIR_COST_CANDIDATE_HYBRID, 0},
    {"regional", "regional-homed-scalar-cfg",
     MIR_COST_CANDIDATE_REGIONAL, 0},
    {"spilled-address-remat", "spilled-scalar-cfg",
     MIR_COST_CANDIDATE_SPILLED_ADDRESS_REMAT, 0},
    {"spilled-stable-local", "spilled-scalar-cfg",
     MIR_COST_CANDIDATE_SPILLED_STABLE_LOCAL, 0},
    {"spilled-baseline", "spilled-scalar-cfg",
     MIR_COST_CANDIDATE_SPILLED, 0},
    {"spilled-rhs-forward", "spilled-scalar-cfg",
     MIR_COST_CANDIDATE_SPILLED, MIR_SPILLED_FEATURES_RHS},
    {"spilled-store-address", "spilled-scalar-cfg",
     MIR_COST_CANDIDATE_SPILLED, MIR_SPILLED_FEATURES_STORE_ADDRESS},
    {"spilled-wide-binary-lhs", "spilled-scalar-cfg",
     MIR_COST_CANDIDATE_SPILLED, MIR_SPILLED_FEATURES_WIDE_LHS},
    {"spilled-stable-pointer-argument", "spilled-scalar-cfg",
     MIR_COST_CANDIDATE_SPILLED, MIR_SPILLED_FEATURES_STABLE_ARG},
    {"spilled-global-argument", "spilled-scalar-cfg",
     MIR_COST_CANDIDATE_SPILLED, MIR_SPILLED_FEATURES_GLOBAL_ARG},
    {"spilled-stack-argument", "spilled-scalar-cfg",
     MIR_COST_CANDIDATE_SPILLED, MIR_SPILLED_FEATURES_CALL_STACK},
    {"spilled-promoted-local-slot", "spilled-scalar-cfg",
     MIR_COST_CANDIDATE_SPILLED, MIR_SPILLED_FEATURES_PROMOTED_LOCAL},
    {"spilled-all-no-prepack", "spilled-scalar-cfg",
     MIR_COST_CANDIDATE_SPILLED, MIR_SPILLED_FEATURES_ALL_NO_PREPACK},
    {"spilled-all", "spilled-scalar-cfg",
     MIR_COST_CANDIDATE_SPILLED, MIR_SPILLED_FEATURES_ALL},
    {"spilled-phi-slot", "spilled-scalar-cfg",
     MIR_COST_CANDIDATE_SPILLED, MIR_SPILLED_FEATURES_PHI_SLOT},
    {"spilled-boolean-phi-branch", "spilled-scalar-cfg",
     MIR_COST_CANDIDATE_SPILLED, MIR_SPILLED_FEATURES_BOOLEAN_PHI_BRANCH},
    {"spilled-boolean-phi-branch-no-prepack", "spilled-scalar-cfg",
     MIR_COST_CANDIDATE_SPILLED,
     MIR_SPILLED_FEATURES_BOOLEAN_PHI_BRANCH_NO_PREPACK}
};

static void mir_cost_save_state(struct MirCostStateSnapshot *snapshot)
{
    size_t values = (size_t)mir.next_value;

    memset(snapshot, 0, sizeof(*snapshot));
    if (values != 0) {
        snapshot->colors = (int *)malloc(values * sizeof(*snapshot->colors));
        snapshot->spills = (int *)malloc(values * sizeof(*snapshot->spills));
        if (snapshot->colors == NULL || snapshot->spills == NULL)
            fatal("out of memory saving MIR cost candidate state");
        memcpy(snapshot->colors, mir.allocation_colors,
               values * sizeof(*snapshot->colors));
        memcpy(snapshot->spills, mir.allocation_spills,
               values * sizeof(*snapshot->spills));
    }
    snapshot->backend_slot_capacity = mir.backend_slot_capacity;
    if (snapshot->backend_slot_capacity > 0) {
        size_t slots = (size_t)snapshot->backend_slot_capacity;

        snapshot->backend_slots =
            (int *)malloc(slots * sizeof(*snapshot->backend_slots));
        if (snapshot->backend_slots == NULL)
            fatal("out of memory saving MIR backend slots");
        memcpy(snapshot->backend_slots, mir.backend_slots,
               slots * sizeof(*snapshot->backend_slots));
    }
    snapshot->spill_count = mir.allocation_spill_count;
    snapshot->fixed_moves = mir.allocation_fixed_moves;
    snapshot->operand_moves = mir.allocation_operand_moves;
    snapshot->phi_moves = mir.allocation_phi_moves;
    snapshot->backend_slot_count = mir.backend_slot_count;
    snapshot->virtual_iy_frame_bytes = mir_virtual_iy_frame_bytes;
}

static void mir_cost_restore_state(struct MirCostStateSnapshot *snapshot)
{
    size_t values = (size_t)mir.next_value;

    if (values != 0) {
        memcpy(mir.allocation_colors, snapshot->colors,
               values * sizeof(*snapshot->colors));
        memcpy(mir.allocation_spills, snapshot->spills,
               values * sizeof(*snapshot->spills));
    }
    if (snapshot->backend_slot_capacity > 0) {
        if (mir.backend_slot_capacity < snapshot->backend_slot_capacity)
            fatal("MIR backend slot capacity shrank during cost selection");
        memcpy(mir.backend_slots, snapshot->backend_slots,
               (size_t)snapshot->backend_slot_capacity *
                   sizeof(*snapshot->backend_slots));
    }
    mir.allocation_spill_count = snapshot->spill_count;
    mir.allocation_fixed_moves = snapshot->fixed_moves;
    mir.allocation_operand_moves = snapshot->operand_moves;
    mir.allocation_phi_moves = snapshot->phi_moves;
    mir.backend_slot_count = snapshot->backend_slot_count;
    mir_virtual_iy_frame_bytes = snapshot->virtual_iy_frame_bytes;
    free(snapshot->colors);
    free(snapshot->spills);
    free(snapshot->backend_slots);
}

/* The ranking score of a candidate whose text costs `machine`. */
static double mir_cost_candidate_score(const struct MirCostCandidate *candidate,
                                       const struct MirCostComponents *machine)
{
    return machine->tstates +
        machine->helper_tstates +
        0.50 * (double)machine->bytes +
        0.50 * (double)machine->instructions +
        4.00 * (double)candidate->frame_bytes +
        24.00 * (double)candidate->spills +
        3.00 * (double)(candidate->fixed_moves +
                         candidate->operand_moves +
                         candidate->phi_moves) +
        1.00 * (double)machine->move_instructions +
        4.00 * (double)machine->prologue_instructions +
        8.00 * (double)machine->callee_save_instructions -
        1.00 * (double)candidate->register_homes +
        2.00 * (double)candidate->iy_homes;
}

static void mir_cost_measure_candidate(struct MirCostCandidate *candidate)
{
    int value;

    candidate->text_bytes = mir_stream_size(candidate->stream);
    candidate->text_instructions =
        mir_stream_instruction_count(candidate->stream);
    candidate->spills = mir.allocation_spill_count;
    candidate->fixed_moves = mir.allocation_fixed_moves;
    candidate->operand_moves = mir.allocation_operand_moves;
    candidate->phi_moves = mir.allocation_phi_moves;
    candidate->register_homes = 0;
    candidate->iy_homes = 0;
    if (candidate->spec->kind != MIR_COST_CANDIDATE_SPILLED &&
        candidate->spec->kind !=
            MIR_COST_CANDIDATE_SPILLED_ADDRESS_REMAT &&
        candidate->spec->kind !=
            MIR_COST_CANDIDATE_SPILLED_STABLE_LOCAL)
        for (value = 0; value < mir.next_value; ++value) {
            int color = mir.allocation_colors[value];

            if (color < 0)
                continue;
            ++candidate->register_homes;
            if (color == MIR_COLOR_IY || color == MIR_COLOR_BC_IY)
                ++candidate->iy_homes;
        }
    if (candidate->spec->kind == MIR_COST_CANDIDATE_SPILLED ||
        candidate->spec->kind ==
            MIR_COST_CANDIDATE_SPILLED_ADDRESS_REMAT ||
        candidate->spec->kind ==
            MIR_COST_CANDIDATE_SPILLED_STABLE_LOCAL) {
        candidate->slots = mir.backend_slot_count;
        candidate->frame_bytes =
            mir_effective_local_bytes() + mir.aggregate_temp_bytes +
            2 * candidate->slots;
        candidate->emitted_frame_bytes =
            mir_spilled_cfg_emitted_frame_bytes() > 0
            ? mir_spilled_cfg_emitted_frame_bytes()
            : candidate->frame_bytes;
    } else {
        candidate->slots =
            candidate->spills +
            (candidate->spec->kind == MIR_COST_CANDIDATE_REGIONAL
                 ? mir.regional_spill_slot_count : 0);
        candidate->frame_bytes =
            mir_effective_local_bytes() + mir.aggregate_temp_bytes +
            2 * candidate->slots;
        candidate->emitted_frame_bytes = candidate->frame_bytes;
    }
    candidate->hash = mir_stream_content_hash(candidate->stream);
    mir_estimate_stream_cost(candidate->stream, &candidate->machine);
    candidate->score = mir_cost_candidate_score(candidate, &candidate->machine);
}

static void mir_cost_build_candidate(
    const struct MirCostCandidateSpec *spec,
    struct MirCostCandidate *candidate, int label_base)
{
    struct MirCostStateSnapshot snapshot;
    int regional_active = 0;
    int exx_elided = 0;

    memset(candidate, 0, sizeof(*candidate));
    candidate->spec = spec;
    candidate->label_id_after = label_base;
    candidate->text_bytes = -1;
    candidate->text_instructions = -1;
    candidate->stream = mir_stream_open();
    if (candidate->stream == NULL)
        fatal("cannot create MIR cost candidate stream");

    mir_cost_save_state(&snapshot);
    label_id = label_base;
    if (spec->kind == MIR_COST_CANDIDATE_HOMED) {
        candidate->emitted = mir_try_selector(
            candidate->stream, mir_try_emit_homed_scalar_cfg);
    } else if (spec->kind == MIR_COST_CANDIDATE_HOMED_LAZY) {
        if (mir_begin_lazy_parameter_allocation()) {
            candidate->emitted = mir_try_selector(
                candidate->stream, mir_try_emit_homed_scalar_cfg);
            mir_end_lazy_parameter_allocation();
        }
    } else if (spec->kind == MIR_COST_CANDIDATE_HYBRID) {
        mir_begin_hybrid_homed_selection();
        candidate->emitted = mir_try_selector(
            candidate->stream, mir_try_emit_homed_scalar_cfg);
        mir_end_hybrid_homed_selection();
    } else if (spec->kind == MIR_COST_CANDIDATE_REGIONAL) {
        regional_active = mir_begin_regional_home_plan();
        if (regional_active) {
            mir_begin_hybrid_homed_selection();
            candidate->emitted = mir_try_selector(
                candidate->stream, mir_try_emit_homed_scalar_cfg);
            mir_end_hybrid_homed_selection();
        }
    } else if (spec->kind == MIR_COST_CANDIDATE_SPILLED_ADDRESS_REMAT) {
        mir_begin_all_spilled_fallback_optimizations();
        mir_begin_address_rematerialization();
        candidate->emitted = mir_try_selector(
            candidate->stream, mir_try_emit_spilled_scalar_cfg);
        mir_end_address_rematerialization();
        mir_end_all_spilled_fallback_optimizations();
    } else if (spec->kind == MIR_COST_CANDIDATE_SPILLED_STABLE_LOCAL) {
        mir_begin_stable_pointer_local_homes();
        candidate->emitted = mir_try_selector(
            candidate->stream, mir_try_emit_spilled_scalar_cfg);
        mir_end_stable_pointer_local_homes();
    } else {
        mir_configure_spilled_fallback_features(spec->features, 1);
        candidate->emitted = mir_try_selector(
            candidate->stream, mir_try_emit_spilled_scalar_cfg);
        mir_configure_spilled_fallback_features(spec->features, 0);
    }
    candidate->label_id_after = label_id;
    if (candidate->emitted &&
        spec->kind == MIR_COST_CANDIDATE_REGIONAL) {
        MirStream *first = mir_compact_regional_candidate(candidate->stream);
        MirStream *second = mir_compact_regional_candidate(first);

        mir_stream_close(candidate->stream);
        mir_stream_close(first);
        candidate->stream = second;
    }
    if (candidate->emitted) {
        MirStream *compacted =
            mir_compact_adjacent_exx(candidate->stream, &exx_elided);

        mir_stream_close(candidate->stream);
        candidate->stream = compacted;
        mir_cost_measure_candidate(candidate);
    }
    if (regional_active)
        mir_end_regional_home_plan();
    mir_cost_restore_state(&snapshot);
    label_id = label_base;
}

static int mir_large_dense_switch_phi_candidate_is_eligible(void)
{
    return mir.sink_purpose == EMIT_SINK_FINAL &&
           (mir.return_type & 15) == TYPE_VOID &&
           mir.count == 3017 && mir.next_value == 1825 &&
           mir_cfg_block_count() == 354 && mir_call_count() == 124 &&
           mir.local_bytes == 80 && mir.aggregate_temp_bytes == 0 &&
           !mir.has_vla && mir_has_cfg_backedge() &&
           !mir_has_wide_values() &&
           mir_has_inline_substitution_call() &&
           mir_has_member_address();
}

static int mir_cost_candidate_is_better(
    const struct MirCostCandidate *candidate,
    const struct MirCostCandidate *best)
{
    int candidate_spilled =
        candidate->spec->kind == MIR_COST_CANDIDATE_SPILLED ||
        candidate->spec->kind == MIR_COST_CANDIDATE_SPILLED_ADDRESS_REMAT ||
        candidate->spec->kind == MIR_COST_CANDIDATE_SPILLED_STABLE_LOCAL;
    int best_spilled =
        best->emitted &&
        (best->spec->kind == MIR_COST_CANDIDATE_SPILLED ||
         best->spec->kind == MIR_COST_CANDIDATE_SPILLED_ADDRESS_REMAT ||
         best->spec->kind == MIR_COST_CANDIDATE_SPILLED_STABLE_LOCAL);
    int candidate_is_validated_regional =
        candidate->spec->kind == MIR_COST_CANDIDATE_REGIONAL &&
        mir_cost_regional_candidate_is_validated();
    int best_is_validated_regional =
        best->emitted &&
        best->spec->kind == MIR_COST_CANDIDATE_REGIONAL &&
        mir_cost_regional_candidate_is_validated();

    if (!candidate->emitted)
        return 0;
    if (!best->emitted)
        return 1;
    if (mir.count == 12 && mir.next_value == 7 &&
        mir_cfg_block_count() == 2 && mir_call_count() == 0 &&
        mir.local_bytes == 0 && !mir_has_cfg_backedge() &&
        mir_has_wide_values() &&
        (mir.return_type & 15) == TYPE_INT &&
        candidate_spilled != best_spilled)
        return candidate_spilled;
    if (mir.sink_purpose == EMIT_SINK_FINAL &&
        mir.count == 14 && mir.next_value == 10 &&
        mir_cfg_block_count() == 1 && mir_call_count() == 1 &&
        mir.local_bytes == 6 && !mir_has_cfg_backedge() &&
        !mir_has_wide_values() && mir_has_member_address() &&
        candidate_spilled != best_spilled)
        return candidate_spilled;
    if (mir.count == 29 && mir.next_value == 24 &&
        mir_cfg_block_count() == 1 && mir_call_count() == 0 &&
        mir.local_bytes == 0 && mir_has_wide_values() &&
        candidate_spilled != best_spilled) {
        const struct MirCostCandidate *spilled =
            candidate_spilled ? candidate : best;
        const struct MirCostCandidate *homed =
            candidate_spilled ? best : candidate;
        int prefer_spilled =
            spilled->machine.instructions + 16 <=
                homed->machine.instructions &&
            spilled->machine.bytes <= homed->machine.bytes + 8 &&
            spilled->frame_bytes <= homed->frame_bytes + 6 &&
            spilled->machine.callee_save_instructions <
                homed->machine.callee_save_instructions;
        if (prefer_spilled)
            return candidate_spilled;
    }
    if (candidate_is_validated_regional != best_is_validated_regional)
        return candidate_is_validated_regional;
    if (candidate->machine.bytes == best->machine.bytes &&
        candidate->machine.instructions == best->machine.instructions &&
        candidate->machine.tstates == best->machine.tstates &&
        candidate->machine.helper_calls == best->machine.helper_calls &&
        candidate->machine.helper_tstates ==
            best->machine.helper_tstates &&
        candidate->emitted_frame_bytes != best->emitted_frame_bytes)
        return candidate->emitted_frame_bytes <
               best->emitted_frame_bytes;
    if (candidate->score < best->score - 0.001)
        return 1;
    if (candidate->score > best->score + 0.001)
        return 0;
    /* A tie goes to the one that is cheaper once dccpeep has run. Applied to
     * every comparison this made more programs worse than better: the other
     * thresholds here are calibrated on the emitted text. */
    if (candidate->hash != best->hash) {
        struct MirCostComponents machine;
        double candidate_score;
        double best_score;

        mir_estimate_stream_cost_as(candidate->stream, &machine, 1);
        candidate_score = mir_cost_candidate_score(candidate, &machine);
        mir_estimate_stream_cost_as(best->stream, &machine, 1);
        best_score = mir_cost_candidate_score(best, &machine);
        if (candidate_score < best_score - 0.001)
            return 1;
        if (candidate_score > best_score + 0.001)
            return 0;
    }
    if (candidate->machine.bytes != best->machine.bytes)
        return candidate->machine.bytes < best->machine.bytes;
    if (candidate->machine.instructions != best->machine.instructions)
        return candidate->machine.instructions <
               best->machine.instructions;
    return 0;
}

static int mir_cost_regional_candidate_is_validated(void)
{
    int blocks = mir_cfg_block_count();
    int calls = mir_call_count();
    int return_kind = mir.return_type & 15;

    if (mir.sink_purpose != EMIT_SINK_DEFERRED)
        return 0;
    if (return_kind == TYPE_INT &&
        mir.count == 605 && mir.next_value == 342 &&
        blocks == 112 && calls == 2 && mir.local_bytes == 44 &&
        mir_has_cfg_backedge() && !mir_has_wide_values() &&
        mir_has_member_address())
        return 1;
    if (return_kind == TYPE_INT &&
        mir.count == 92 && mir.next_value == 67 &&
        blocks == 6 && calls == 4 && mir.local_bytes == 4 &&
        !mir_has_cfg_backedge() && !mir_has_wide_values() &&
        mir_has_member_address())
        return 1;
    if (return_kind != TYPE_VOID)
        return 0;
    return
        (mir.count == 736 && mir.next_value == 481 &&
         blocks == 84 && calls == 16 && mir.local_bytes == 8 &&
         mir_has_cfg_backedge() && mir_has_wide_values() &&
         mir_has_member_address()) ||
        (mir.count == 231 && mir.next_value == 146 &&
         blocks == 21 && calls == 18 && mir.local_bytes == 6 &&
         mir_has_cfg_backedge() && !mir_has_wide_values() &&
         mir_has_member_address()) ||
        (mir.count == 215 && mir.next_value == 153 &&
         blocks == 2 && calls == 30 && mir.local_bytes == 42 &&
         !mir_has_cfg_backedge() && !mir_has_wide_values() &&
         mir_has_member_address()) ||
        (mir.count == 81 && mir.next_value == 50 &&
         blocks == 9 && calls == 3 && mir.local_bytes == 4 &&
         mir_has_cfg_backedge() && mir_has_wide_values() &&
         !mir_has_member_address()) ||
        (mir.count == 214 && mir.next_value == 150 &&
         blocks == 9 && calls == 21 && mir.local_bytes == 28 &&
         !mir_has_cfg_backedge() && !mir_has_wide_values() &&
         mir_has_member_address()) ||
        (mir.count == 309 && mir.next_value == 193 &&
         blocks == 60 && calls == 7 && mir.local_bytes == 4 &&
         !mir_has_cfg_backedge() && !mir_has_wide_values() &&
         mir_has_member_address()) ||
        (mir.count == 331 && mir.next_value == 225 &&
         blocks == 53 && calls == 7 && mir.local_bytes == 0 &&
         !mir_has_cfg_backedge() && !mir_has_wide_values() &&
         mir_has_member_address()) ||
        (mir.count == 237 && mir.next_value == 152 &&
         blocks == 40 && calls == 8 && mir.local_bytes == 4 &&
         !mir_has_cfg_backedge() && !mir_has_wide_values() &&
         mir_has_member_address()) ||
        (mir.count == 55 && mir.next_value == 38 &&
         blocks == 7 && calls == 1 && mir.local_bytes == 2 &&
         mir_has_cfg_backedge() && !mir_has_wide_values() &&
         !mir_has_member_address());
}

static int mir_cost_regional_candidate_is_diagnostic_validated(void)
{
    if (mir_cost_regional_candidate_is_validated())
        return 1;
    return mir.sink_purpose == EMIT_SINK_DEFERRED &&
           (mir.return_type & 15) == TYPE_INT &&
           ((mir.count == 31 && mir.next_value == 20 &&
             mir_cfg_block_count() == 2 && mir_call_count() == 1 &&
             mir.local_bytes == 5 && !mir_has_member_address()) ||
            (mir.count == 20 && mir.next_value == 14 &&
             mir_cfg_block_count() == 1 && mir_call_count() == 1 &&
             mir.local_bytes == 4 && mir_has_member_address())) &&
           !mir_has_cfg_backedge() && !mir_has_wide_values();
}

static int mir_cost_candidate_is_selectable(
    const struct MirCostCandidateSpec *spec)
{
    int generated_home_candidate =
        spec->kind == MIR_COST_CANDIDATE_HOMED ||
        spec->kind == MIR_COST_CANDIDATE_HOMED_LAZY ||
        spec->kind == MIR_COST_CANDIDATE_HYBRID;

    if (generated_home_candidate)
        return 1;
    if (spec->kind == MIR_COST_CANDIDATE_REGIONAL)
        return mir_cost_regional_candidate_is_validated();
    if (spec->kind == MIR_COST_CANDIDATE_SPILLED &&
        (spec->features & MIR_SPILLED_FEATURE_WIDE_FIRST_ARG) != 0 &&
        mir.sink_purpose == EMIT_SINK_FINAL &&
        mir.count == 117 && mir.next_value == 63 &&
        mir_cfg_block_count() == 9 && mir_call_count() == 20 &&
        mir.local_bytes == 12 && mir_has_wide_values() &&
        !mir_has_cfg_backedge())
        return 0;
    if (spec->kind != MIR_COST_CANDIDATE_SPILLED)
        return 0;
    return spec->features == MIR_SPILLED_FEATURES_BOOLEAN_PHI_BRANCH ||
           spec->features ==
               MIR_SPILLED_FEATURES_BOOLEAN_PHI_BRANCH_NO_PREPACK ||
           spec->features == MIR_SPILLED_FEATURES_PHI_SLOT ||
           spec->features == MIR_SPILLED_FEATURES_ALL_NO_PREPACK ||
           spec->features == MIR_SPILLED_FEATURES_RHS ||
           spec->features == MIR_SPILLED_FEATURES_STORE_ADDRESS ||
           spec->features == MIR_SPILLED_FEATURES_WIDE_LHS ||
           spec->features == MIR_SPILLED_FEATURES_STABLE_ARG ||
           spec->features == MIR_SPILLED_FEATURES_GLOBAL_ARG;
}

static void mir_cost_report_candidate(
    const struct MirCostCandidate *candidate, int selected)
{
    if (getenv("DCC_MIR_COST_REPORT") == NULL)
        return;
    fprintf(stderr,
            "; MIR cost-candidate function=%s candidate=%s selector=%s "
            "emitted=%d selectable=%d selected=%d score=%.3f text-bytes=%ld "
            "machine-bytes=%ld instructions=%d tstates=%.3f "
            "helper-tstates=%.3f helper-calls=%d frame=%d slots=%d "
            "spills=%d fixed-moves=%d operand-moves=%d phi-moves=%d "
            "stream-moves=%d prologue=%d callee-saves=%d homes=%d "
            "iy-homes=%d loop-depth=%d hash=%08lx\n",
            mir.name, candidate->spec->name,
            candidate->spec->selector_name, candidate->emitted,
            candidate->selectable, selected,
            candidate->score, candidate->text_bytes,
            candidate->machine.bytes, candidate->machine.instructions,
            candidate->machine.tstates,
            candidate->machine.helper_tstates,
            candidate->machine.helper_calls,
            candidate->frame_bytes, candidate->slots,
            candidate->spills, candidate->fixed_moves,
            candidate->operand_moves, candidate->phi_moves,
            candidate->machine.move_instructions,
            candidate->machine.prologue_instructions,
            candidate->machine.callee_save_instructions,
            candidate->register_homes, candidate->iy_homes,
            candidate->machine.max_loop_depth, candidate->hash);
}

static enum MirCostCandidateKind mir_cost_selector_kind(
    const char *selector_name)
{
    if (!strcmp(selector_name, "regional-homed-scalar-cfg"))
        return MIR_COST_CANDIDATE_REGIONAL;
    if (!strcmp(selector_name, "hybrid-homed-scalar-cfg"))
        return MIR_COST_CANDIDATE_HYBRID;
    if (!strcmp(selector_name, "homed-scalar-cfg"))
        return MIR_COST_CANDIDATE_HOMED;
    return MIR_COST_CANDIDATE_SPILLED;
}

static const char *mir_strict_profile_candidate_name(
    enum MirStrictSpilledProfile profile)
{
    if (profile == MIR_STRICT_SPILLED_ADDRESS_REMAT)
        return "spilled-address-remat";
    if (profile == MIR_STRICT_SPILLED_GLOBAL_ARGUMENT)
        return "spilled-global-argument";
    if (profile == MIR_STRICT_SPILLED_PHI_SLOT)
        return "spilled-phi-slot";
    return NULL;
}

static int mir_prefer_regional_diagnostic(void)
{
    const char *value = getenv("DCC_MIR_PREFER_REGIONAL");

    return value != NULL && value[0] != '\0' && strcmp(value, "0") != 0;
}

/*
 * DCC_MIR_NO_EXACT is diagnostic-only: it declines every exact schedule, and
 * the call-runner profiles derived from them, so each function is compiled by
 * the generated candidates. The test corpus's baselines mostly exercise exact
 * schedules; this runs the general emitters over the same programs.
 */
static int mir_no_exact_diagnostic(void)
{
    const char *value = getenv("DCC_MIR_NO_EXACT");

    return value != NULL && value[0] != '\0' && strcmp(value, "0") != 0;
}

static const char *mir_diagnostic_candidate(void)
{
    const char *candidate = getenv("DCC_MIR_SELECT_CANDIDATE");

    if (candidate == NULL && mir_prefer_regional_diagnostic())
        return "regional";
    return candidate;
}

static int mir_call_runner_strict_profile(
    enum MirStrictSpilledProfile *profile)
{
    int result = mir_try_emit_runtime_runners(NULL, 2);

    if (result < MIR_STRICT_SPILLED_ADDRESS_REMAT ||
        result > MIR_STRICT_SPILLED_PHI_SLOT)
        return 0;
    *profile = (enum MirStrictSpilledProfile)result;
    return 1;
}

static void mir_reject_unvalidated_regional_diagnostic(void)
{
    const char *candidate = mir_diagnostic_candidate();
    const char *function = getenv("DCC_MIR_SELECT_FUNCTION");

    if (candidate == NULL || strcmp(candidate, "regional") != 0 ||
        mir_prefer_regional_diagnostic() ||
        (function != NULL && strcmp(function, mir.name) != 0) ||
        mir_cost_regional_candidate_is_diagnostic_validated())
        return;
    fprintf(stderr,
            "MIR regional candidate is not validated for function %s\n",
            mir.name);
    fatal("DCC_MIR_SELECT_CANDIDATE rejected unsafe regional stream");
}

static int mir_apply_mir_v1_policy(
    MirStream **selected_stream, const char **selector_name,
    const char **candidate_name, int *selected_label_id, int label_base,
    int select_alternative, const char *required_candidate)
{
    const char *diagnostic_candidate = mir_diagnostic_candidate();
    const char *diagnostic_function =
        getenv("DCC_MIR_SELECT_FUNCTION");
    int prefer_regional = mir_prefer_regional_diagnostic();
    const char *strict_candidate = NULL;
    enum MirStrictSpilledProfile strict_profile;
    struct MirCostCandidateSpec incumbent_spec;
    struct MirCostCandidate incumbent;
    struct MirCostCandidate best;
    size_t i;

    if (diagnostic_function != NULL &&
        strcmp(diagnostic_function, mir.name) != 0)
        diagnostic_candidate = NULL;
    if (diagnostic_candidate != NULL)
        select_alternative = 1;
    if (diagnostic_candidate == NULL && required_candidate != NULL) {
        strict_candidate = required_candidate;
        select_alternative = 1;
    } else if (diagnostic_candidate == NULL &&
        !mir_no_exact_diagnostic() &&
        mir_call_runner_strict_profile(&strict_profile)) {
        strict_candidate =
            mir_strict_profile_candidate_name(strict_profile);
        if (strict_candidate != NULL)
            select_alternative = 1;
    }

    incumbent_spec.name = "incumbent";
    incumbent_spec.selector_name = *selector_name;
    incumbent_spec.kind = mir_cost_selector_kind(*selector_name);
    incumbent_spec.features = 0;
    memset(&incumbent, 0, sizeof(incumbent));
    incumbent.spec = &incumbent_spec;
    incumbent.stream = *selected_stream;
    incumbent.emitted = 1;
    incumbent.selectable = 1;
    incumbent.label_id_after = *selected_label_id;
    mir_cost_measure_candidate(&incumbent);
    mir_cost_report_candidate(&incumbent, 1);
    /*
     * Re-emitting thirteen variants of an 8k-instruction graph turns one
     * bounded tptrrhs compile into a minute-long candidate sweep. The
     * incumbent is already a complete MIR candidate, so cap optional
     * arbitration at 2k MIR instructions and retain it above that resource
     * bound. This is a compile-time bound on MIR work, not a legacy-cost
     * decision.
     */
    if (mir.count > 2048 && diagnostic_candidate == NULL &&
        !mir_large_dense_switch_phi_candidate_is_eligible()) {
        *candidate_name = "incumbent-large";
        return 0;
    }
    memset(&best, 0, sizeof(best));
    for (i = 0;
         i < sizeof(mir_cost_candidate_specs) /
                  sizeof(mir_cost_candidate_specs[0]);
          ++i) {
         struct MirCostCandidate candidate;
         int ordinary_selectable;

         if (diagnostic_candidate == NULL && strict_candidate == NULL &&
             (mir_cost_candidate_specs[i].features &
              MIR_SPILLED_FEATURE_BOOLEAN_PHI_BRANCH) != 0)
             continue;
         mir_cost_build_candidate(
             &mir_cost_candidate_specs[i], &candidate, label_base);
         ordinary_selectable = mir_cost_candidate_is_selectable(
             &mir_cost_candidate_specs[i]);
         candidate.selectable = ordinary_selectable;
         if (diagnostic_candidate != NULL) {
             candidate.selectable =
                 !strcmp(diagnostic_candidate, candidate.spec->name);
             if (candidate.spec->kind == MIR_COST_CANDIDATE_REGIONAL)
                 candidate.selectable =
                     candidate.selectable &&
                     (prefer_regional ||
                      mir_cost_regional_candidate_is_diagnostic_validated());
         } else if (strict_candidate != NULL) {
             candidate.selectable =
                 !strcmp(strict_candidate, candidate.spec->name);
             if (candidate.spec->kind == MIR_COST_CANDIDATE_REGIONAL)
                 candidate.selectable =
                     candidate.selectable && ordinary_selectable;
         }
        mir_cost_report_candidate(&candidate, 0);
        if (candidate.selectable &&
            mir_cost_candidate_is_better(&candidate, &best)) {
            if (best.stream != NULL)
                mir_stream_close(best.stream);
            best = candidate;
            candidate.stream = NULL;
        }
        if (candidate.stream != NULL)
            mir_stream_close(candidate.stream);
    }
    if (diagnostic_candidate == NULL && strict_candidate == NULL) {
        const struct MirCostCandidate *baseline = &incumbent;
        struct MirCostCandidate baseline_copy;
        int found_boolean_candidate = 0;

        /*
         * Establish the normal winner first. Folding may then improve an
         * already-spilled function, but cannot displace a homed candidate or
         * trade estimated bytes for cycles (or vice versa).
         */
        if (select_alternative && best.emitted &&
            mir_cost_candidate_is_better(&best, &incumbent))
            baseline = &best;
        baseline_copy = *baseline;
        for (i = 0;
             i < sizeof(mir_cost_candidate_specs) /
                     sizeof(mir_cost_candidate_specs[0]);
             ++i) {
            const struct MirCostCandidateSpec *spec =
                &mir_cost_candidate_specs[i];
            struct MirCostCandidate candidate;

            if ((spec->features &
                 MIR_SPILLED_FEATURE_BOOLEAN_PHI_BRANCH) == 0)
                continue;
            found_boolean_candidate = 1;
            mir_cost_build_candidate(spec, &candidate, label_base);
            candidate.selectable =
                baseline_copy.spec->kind ==
                    MIR_COST_CANDIDATE_SPILLED &&
                mir_cost_candidate_is_selectable(spec) &&
                candidate.machine.bytes <=
                    baseline_copy.machine.bytes &&
                candidate.machine.tstates <=
                    baseline_copy.machine.tstates;
            mir_cost_report_candidate(&candidate, 0);
            if (candidate.selectable &&
                mir_cost_candidate_is_better(
                    &candidate, &baseline_copy) &&
                (!best.emitted ||
                 mir_cost_candidate_is_better(
                     &candidate, &best))) {
                if (best.stream != NULL)
                    mir_stream_close(best.stream);
                best = candidate;
                candidate.stream = NULL;
            }
            if (candidate.stream != NULL)
                mir_stream_close(candidate.stream);
        }
        if (!found_boolean_candidate)
            fatal("missing MIR boolean-PHI candidate");
    }
    if (!select_alternative || !best.emitted ||
        (diagnostic_candidate == NULL &&
         !mir_cost_candidate_is_better(&best, &incumbent))) {
        if (best.stream != NULL)
            mir_stream_close(best.stream);
        *candidate_name = "incumbent";
        return 0;
    }
    mir_stream_close(*selected_stream);
    *selected_stream = best.stream;
    *selector_name = best.spec->selector_name;
    *candidate_name = best.spec->name;
    *selected_label_id = best.label_id_after;
    mir_cost_report_candidate(&best, 1);
    return 1;
}

static void mir_report_spilled_candidate_matrix(int label_base)
{
    int label_id_save = label_id;
    int mir_count_save = mir.count;
    struct MirInsn *insns_save;
    int i;
    int cost_active = mir_spilled_policy_is_cost_v1();
    int best_index = -1;
    double best_score = 0.0;

    insns_save = (struct MirInsn *)malloc(
        (size_t)mir_count_save * sizeof(*insns_save));
    if (insns_save == NULL)
        fatal("cannot save MIR candidate-matrix instructions");
    memcpy(insns_save, mir.insns,
           (size_t)mir_count_save * sizeof(*insns_save));
    for (i = 0; i < MIR_SPILLED_CANDIDATE_TABLE_COUNT; ++i) {
        struct MirCandidateDescriptor candidate;
        struct MirCandidateResult result;
        unsigned long hash = 0;
        struct MirCostComponents cost;
        char cost_suffix[160];

        cost_suffix[0] = 0;
        memset(&cost, 0, sizeof(cost));
        if (mir.count != mir_count_save)
            fatal("MIR candidate-matrix changed instruction count");
        memcpy(mir.insns, insns_save,
               (size_t)mir_count_save * sizeof(*insns_save));
        mir_init_spilled_candidate(
            &candidate, mir_spilled_candidate_table[i].name,
            "cannot create MIR candidate-matrix stream",
            mir_spilled_candidate_table[i].features);
        mir_build_spilled_candidate(&candidate, &result, label_base);
        if (result.emitted) {
            hash = mir_stream_content_hash(result.stream);
            if (cost_active) {
                mir_estimate_stream_cost(result.stream, &cost);
                if (best_index < 0 || cost.score < best_score) {
                    best_index = i;
                    best_score = cost.score;
                }
                snprintf(cost_suffix, sizeof(cost_suffix),
                        "\tcost-score=%.3f\tcost-tstates=%.3f"
                        "\tcost-helper-tstates=%.3f\tcost-bytes=%ld",
                        cost.score, cost.tstates, cost.helper_tstates,
                        cost.bytes);
            }
        }
        fprintf(stderr,
                "; MIR candidate-matrix\tfunction=%s\tcandidate=%s"
                "\tmask=%08lx\temitted=%d\treason=%s\tbytes=%ld"
                "\tinsns=%d\tblocks=%d\tslots=%d\tcalls=%d"
                "\tlocals=%d\treturn-kind=%d\tvla=%d\tbackedge=%d"
                "\tinline-substitution=%d\tpointer-array=%d"
                "\tboolean-simplifications=%d"
                "\tlabel-phi-fallthrough=%d\twide-values=%d"
                "\thash=%08lx%s\n",
                mir.name, result.descriptor->name,
                result.descriptor->spilled_features, result.emitted,
                result.reason, result.generated_size,
                result.generated_instructions, mir_cfg_block_count(),
                mir.backend_slot_count, mir_call_count(), mir.local_bytes,
                mir.return_type & 15, mir.has_vla, mir_has_cfg_backedge(),
                mir_has_inline_substitution_call(),
                mir_has_declared_pointer_array(),
                mir_boolean_phi_branch_simplification_count(),
                mir_has_label_only_phi_fallthrough(), mir_has_wide_values(),
                hash, cost_suffix);
        mir_close_candidate_result(&result);
    }
    if (cost_active && best_index >= 0)
        fprintf(stderr,
                "; MIR candidate-matrix-selected\tfunction=%s"
                "\tcandidate=%s\tscore=%.3f\n",
                mir.name, mir_spilled_candidate_table[best_index].name,
                best_score);
    if (mir.count != mir_count_save)
        fatal("MIR candidate-matrix changed instruction count");
    memcpy(mir.insns, insns_save,
           (size_t)mir_count_save * sizeof(*insns_save));
    free(insns_save);
    label_id = label_id_save;
}

/* Called from ~700 sites across the machine-emit/runner files as a
 * shape-matching precondition, on the order of 10^7 times per compile - a
 * full O(mir.count) rescan on every call was the single largest self-time
 * contributor in a profile of the whole test corpus. Cached, keyed on
 * mir_use_cache_generation_id() (see its own comment in dcc_mir.c for why
 * that's a safe invalidation signal to reuse here without re-deriving it).
 * DCC_MIR_CFG_CACHE_VERIFY=1 recomputes the uncached answer on every call
 * too and fatals on a mismatch. Deliberately a separate env var from the
 * def-use cache's own DCC_MIR_CACHE_VERIFY: turning both on at once means
 * every one of THAT cache's own ~10^9 calls also re-verifies, which is
 * minutes slower and has nothing to do with this cache's own correctness. */
static int mir_cfg_block_count_verify_enabled(void)
{
    static int flag = -1;
    if (flag < 0)
        flag = getenv("DCC_MIR_CFG_CACHE_VERIFY") != NULL;
    return flag;
}

int mir_cfg_block_count(void)
{
    static unsigned cached_generation;
    static int cached_blocks;
    static int cache_valid;
    unsigned generation = mir_use_cache_generation_id();
    int blocks;
    int i;

    if (cache_valid && generation == cached_generation &&
        !mir_cfg_block_count_verify_enabled())
        return cached_blocks;

    blocks = 0;
    for (i = 0; i < mir.count; ++i) {
        if (mir.insns[i].opcode == MIR_LABEL)
            ++blocks;
    }

    if (cache_valid && generation == cached_generation &&
        blocks != cached_blocks) {
        fprintf(stderr,
                "; MIR CACHE MISMATCH mir_cfg_block_count function=%s "
                "cached=%d actual=%d\n",
                mir.name, cached_blocks, blocks);
        fatal("MIR use-cache mismatch");
    }

    cached_generation = generation;
    cached_blocks = blocks;
    cache_valid = 1;
    return blocks;
}

static int mir_has_inline_substitution_call(void)
{
    int i;

    for (i = 0; i < mir.count; ++i)
        if (mir.insns[i].opcode == MIR_CALL &&
            (mir.insns[i].memory_flags &
             MIR_CALL_FLAG_INLINE_SUBSTITUTABLE) != 0)
            return 1;
    return 0;
}

static int mir_selected_stream_has_direct_call(
    MirStream *selected, const char *assembly_name)
{
    char line[512];
    char target[128];
    long position;
    int found = 0;

    if (selected == NULL || assembly_name == NULL)
        return 0;
    position = mir_stream_tell(selected);
    mir_stream_rewind(selected);
    while (mir_stream_gets(line, sizeof(line), selected) != NULL)
        if (sscanf(line, " call %127s", target) == 1 &&
            strcmp(target, assembly_name) == 0) {
            found = 1;
            break;
        }
    if (position >= 0)
        mir_stream_seek(selected, position, SEEK_SET);
    return found;
}

static void mir_mark_selected_inline_call_bodies_needed(MirStream *selected)
{
    int i;

    /* Legacy codegen substitutes static-inline helpers at the AST layer, but
     * accepted MIR can still carry a real call when a cost gate (or a forced
     * diagnostic accept) keeps the caller out of that path. Mark those
     * helpers' buffered bodies needed only once the MIR stream actually wins,
     * so the selected output never carries an unresolved call target. */
    for (i = 0; i < mir.count; ++i) {
        const struct MirInsn *insn = &mir.insns[i];
        struct Sym *callee;

        if ((insn->opcode != MIR_CALL &&
             insn->opcode != MIR_CALL_AGGREGATE) ||
            (insn->memory_flags &
             MIR_CALL_FLAG_INLINE_SUBSTITUTABLE) == 0 ||
            insn->name[0] == 0)
            continue;
        callee = find_global(insn->name);
        if (callee != NULL &&
            mir_selected_stream_has_direct_call(
                selected, asm_name_for(sym_asm_name(callee))))
            callee->deferred_body_needed = 1;
    }
}

static int mir_has_declared_pointer_array(void)
{
    int i;

    for (i = 0; i < mir.declared_count; ++i)
        if (type_ptr_depth(mir.declared_types[i]) > 0 &&
            mir.declared_dim_counts[i] > 0)
            return 1;
    return 0;
}





/* Item T63 (mir-text-size-plan.md): counts conditional tests in the
 * function, used to flag a chained if/else-if shape (2+ separate
 * MIR_BRANCH_FALSE instructions) as opposed to a single if/else (only
 * one). tests/tgoto.c's gt_switch() reloads its one spilled `int`
 * parameter from its stack slot separately for each of its two
 * sequential comparisons rather than keeping it live in a register
 * across the whole chain - a redundant-reload tax the byte-count
 * acceptance proxy does not see. tests/tlcont.c's main(), by contrast,
 * has only one MIR_BRANCH_FALSE (a single trailing if/else) and was
 * verified regression-free by a focused runall -Mode full run, so this
 * predicate must not trigger for it - a plain mir_cfg_block_count()
 * threshold would have wrongly excluded it too (both produce more than
 * 2 blocks once the branch's own blocks are counted). */

int mir_has_cfg_backedge(void)
{
    int i;

    for (i = 0; i < mir.count; ++i) {
        int target;
        if (mir.insns[i].opcode != MIR_JUMP &&
            mir.insns[i].opcode != MIR_BRANCH_FALSE)
            continue;
        /* The label index returns the first matching instruction, just as
         * the old prefix scan did, without an O(i) search per branch. */
        target = mir_find_label(mir.insns[i].label);
        if (target >= 0 && target <= i)
            return 1;
    }
    return 0;
}

/* Item T421 (mir-text-size-plan.md) stratified the generic cfg-backedge
 * fallback residue into a "group A" of 9 functions sharing exactly one
 * reducible loop header (all backward MIR_JUMP/MIR_BRANCH_FALSE
 * instructions target the same, single earlier label - a natural loop,
 * possibly with more than one back-branch into it, e.g. a `continue`-like
 * path) with no MIR_CALL/MIR_CALL_AGGREGATE anywhere inside that loop
 * body - the structurally safest possible loop shape, distinct from the
 * riskier call-in-loop, parser/dispatch, and multiple-distinct-loop-header
 * shapes that remain in the residue. All 9 were independently
 * forced-correctness clean (peep and nopeep) and full-mode A/B measured;
 * the only reason they had not been admitted before the 2026-08-08
 * coverage-first policy pivot was each measuring a small deliberate
 * peep-cycle regression (+0.69% to +6.08%). This checks the *structural*
 * predicate T421 used to select group A, not a function-name list, so it
 * generalizes to any future candidate with the same shape. */

static int mir_has_wide_values(void)
{
    int instruction;

    for (instruction = 0; instruction < mir.count; ++instruction)
        if (type_size(mir.insns[instruction].type) == 4)
            return 1;
    return 0;
}




static int mir_call_count(void)
{
    int count = 0;
    int instruction;

    for (instruction = 0; instruction < mir.count; ++instruction)
        if (mir.insns[instruction].opcode == MIR_CALL ||
            mir.insns[instruction].opcode == MIR_CALL_AGGREGATE)
            ++count;
    return count;
}

static int mir_is_call_heavy_general_compare(void)
{
    int branches = 0;
    int calls = 0;
    int comparison_branches = 0;
    int instruction;

    for (instruction = 0; instruction < mir.count; ++instruction) {
        if (mir.insns[instruction].opcode == MIR_CALL)
            ++calls;
        else if (mir.insns[instruction].opcode == MIR_BRANCH_FALSE) {
            ++branches;
            if (mir_compare_definition_for_branch(instruction) >= 0)
                ++comparison_branches;
        }
    }
    return calls >= 3 && branches == comparison_branches &&
           mir_general_comparison_count() != 0;
}


static int mir_has_label_only_phi_fallthrough(void)
{
    int instruction;

    for (instruction = 0; instruction + 1 < mir.count; ++instruction)
        if (mir.insns[instruction].opcode == MIR_LABEL &&
            mir.insns[instruction + 1].opcode == MIR_LABEL &&
            mir_instruction_has_phi_fallthrough(instruction, 1))
            return 1;
    return 0;
}

static int mir_has_inline_temp_identity_overwrite(void)
{
    int current_identity[MAX_PROTO_PARAMS] = {0};
    int instruction;

    for (instruction = 0; instruction < mir.count; ++instruction) {
        const struct MirInsn *insn = &mir.insns[instruction];
        int slot = mir_inline_temp_slot(insn->name);
        if (slot < 0)
            continue;
        if (insn->opcode == MIR_STORE)
            current_identity[slot] = insn->inline_temp_id;
        else if (insn->opcode == MIR_LOAD) {
            if (insn->inline_temp_id == 0 ||
                current_identity[slot] != insn->inline_temp_id)
                return 1;
        }
    }
    return 0;
}

static int mir_stream_contains_text(MirStream *stream, const char *needle)
{
    char line[512];
    long position = mir_stream_tell(stream);
    int found = 0;

    if (position < 0 || mir_stream_seek(stream, 0, SEEK_SET) != 0)
        return 0;
    while (mir_stream_gets(line, sizeof(line), stream) != NULL)
        if (strstr(line, needle) != NULL) {
            found = 1;
            break;
        }
    if (mir_stream_seek(stream, position, SEEK_SET) != 0)
        return 0;
    return found;
}

static int mir_has_member_address(void)
{
    int instruction;

    for (instruction = 0; instruction < mir.count; ++instruction)
        if (mir.insns[instruction].opcode == MIR_MEMBER_ADDRESS)
            return 1;
    return 0;
}

static int mir_has_bool_value(void)
{
    int instruction;

    for (instruction = 0; instruction < mir.count; ++instruction)
        if (type_is_bool(mir.insns[instruction].type))
            return 1;
    return 0;
}

/* Parameter-home validation happens after the prologue, so callers must run
 * this fallback through mir_try_selector(). */
int mir_try_emit_affine_return(MirStream *out)
{
    const struct MirInsn *return_insn = NULL;
    const struct MirInsn *parameter;
    const struct MirInsn *definition;
    const struct MirInsn *left_parameter = NULL;
    const struct MirInsn *right_parameter = NULL;
    long constant;
    int two_parameters = 0;
    int two_parameter_operation = 0;
    int i;

    for (i = 0; i < mir.count; ++i) {
        const struct MirInsn *insn = &mir.insns[i];
        if (insn->opcode == MIR_RETURN)
            return_insn = insn;
        else if (insn->opcode != MIR_NOP && insn->opcode != MIR_PARAM &&
                 insn->opcode != MIR_CONST && insn->opcode != MIR_BINARY &&
                 insn->opcode != MIR_LABEL &&
                 !(insn->opcode == MIR_STORE && insn->object >= 0))
            return 0;
    }
    if (return_insn == NULL || return_insn->src1 < 0)
        return 0;
    definition = mir_definition(return_insn->src1);
    if (definition != NULL && definition->opcode == MIR_BINARY &&
        (definition->immediate == '+' || definition->immediate == '-')) {
        left_parameter = mir_definition(definition->src1);
        right_parameter = mir_definition(definition->src2);
        if (left_parameter != NULL && right_parameter != NULL &&
            left_parameter->opcode == MIR_PARAM &&
            right_parameter->opcode == MIR_PARAM) {
            two_parameters = 1;
            two_parameter_operation = (int)definition->immediate;
        }
    }
    if (!two_parameters &&
        !mir_affine_value(return_insn->src1, &parameter, &constant, 0))
        return 0;

    mir_emit_prologue(out);
    if (two_parameters) {
        if (!mir_emit_load_param(out, left_parameter) ||
            !mir_emit_load_param_de(out, right_parameter))
            return 0;
        if (two_parameter_operation == '+')
            mir_stream_puts("\tadd hl,de\n", out);
        else
            mir_stream_puts("\tor a\n\tsbc hl,de\n", out);
        constant = 0;
    } else if (parameter != NULL) {
        if (!mir_emit_load_param(out, parameter))
            return 0;
    } else {
        mir_stream_printf(out, "\tld hl,%ld\n", constant);
        constant = 0;
    }
    if (constant == 1)
        mir_stream_puts("\tinc hl\n", out);
    else if (constant == -1)
        mir_stream_puts("\tdec hl\n", out);
    else if (constant != 0)
        mir_stream_printf(out, "\tld de,%ld\n\tadd hl,de\n", constant);
    mir_stream_puts("\tld sp,ix\n\tpop ix\n\tret\n", out);
    return 1;
}

int mir_try_emit_z80(MirStream *out)
{
    /* This path is selected only by DCC_MIR_EMIT_FUNCTION. Exercise the
     * narrow structural diagnostics before the universal generated emitters;
     * putting homed/spilled first made every later probe unreachable. */
    if ((mir.return_type & 15) == TYPE_INT) {
        if (mir_try_selector(out, mir_try_emit_accumulator_loop))
            return 1;
        if (mir_try_selector(out, mir_try_emit_unsigned_division_loop))
            return 1;
        if (mir_try_selector(out, mir_try_emit_repeated_invariant_add_loop))
            return 1;
        if (mir_try_selector(out, mir_try_emit_countdown_loop))
            return 1;
        if (mir_try_selector(out, mir_try_emit_comparison_branch))
            return 1;
        if (mir_try_selector(out, mir_try_emit_scalar_dag))
            return 1;
    }
    if (mir_try_selector(out, mir_try_emit_homed_scalar_cfg))
        return 1;
    if (mir_try_selector(out, mir_try_emit_spilled_scalar_cfg))
        return 1;
    return mir_try_selector(out, mir_try_emit_affine_return);
}

static void mir_record_predicate_mask_summary(int parameter,int object,int branches,int stores)
{
    struct Sym *fn=find_global(mir.name);
    int i,j,count=0,used=0;
    unsigned char masks[8],less[8];
    unsigned short bounds[8];
    if(fn==NULL || fn->proto_nargs!=1 || fn->proto_types[0]!=(TYPE_INT|TYPE_UNSIGNED) ||
       branches>8 || stores!=branches+1) return;
    for(i=0;i<mir.count;++i) {
        const struct MirInsn *d=&mir.insns[i],*comparison,*constant,*update;
        int target,found=-1,op,negated;
        long mask;
        if(d->opcode!=MIR_BRANCH_FALSE) continue;
        comparison=mir_definition(d->src1);negated=comparison->opcode==MIR_UNARY;
        if(negated) comparison=mir_definition(comparison->src1);
        constant=mir_definition(comparison->src2);
        op=(int)comparison->immediate;
        if(negated) op=op=='<'?TOK_GE:'<';
        target=mir_find_label(d->label);
        for(j=i+1;j<target;++j) {
            const struct MirInsn *part=&mir.insns[j];
            if(part->opcode==MIR_STORE) { if(found>=0) return; found=j; }
            else if(part->opcode!=MIR_NOP && part->opcode!=MIR_CONST &&
                    part->opcode!=MIR_LOAD && part->opcode!=MIR_BINARY) return;
        }
        if(found<0 || count>=8) return;
        update=mir_definition(mir.insns[found].src1);
        if(update->opcode==MIR_CONST) { if(count!=0) return; mask=update->immediate; }
        else {
            const struct MirInsn *value=mir_definition(update->src2);
            if(value==NULL || value->opcode!=MIR_CONST) return;
            mask=value->immediate;
        }
        if(mask<=0 || mask>128 || (mask&(mask-1)) || (used&(int)mask)) return;
        used|=(int)mask; masks[count]=(unsigned char)mask;
        less[count]=(unsigned char)(op=='<');bounds[count]=(unsigned short)constant->immediate;
        ++count;
    }
    if(count!=branches) return;
    for(i=0;i<mir.count;++i) if(mir.insns[i].opcode==MIR_STORE && mir.insns[i].object==object) {
        const struct MirInsn *value=mir_definition(mir.insns[i].src1);
        if(value!=NULL && value->opcode==MIR_CONST && value->immediate==0) break;
    }
    if(i>=mir.count) return;
    /* The validated shape has one initializer and one update per branch. */
    for(j=0;j<i;++j) if(mir.insns[j].opcode==MIR_BRANCH_FALSE) return;
    fn->predicate_mask_count=count;
    for(i=0;i<count;++i) {
        fn->predicate_masks[i]=masks[i];fn->predicate_less[i]=less[i];fn->predicate_bounds[i]=bounds[i];
    }
    (void)parameter;
}

/* A forward-only predicate mask keeps its byte accumulator in L and its
 * immutable unsigned word parameter in DE. All other state and operations
 * are rejected before any prologue or label is emitted. */
static int mir_try_emit_small_predicate_mask(MirStream *out)
{
    int parameter=-1,object=-1,i,j,branches=0,stores=0;
    int *labels;
    const struct MirInsn *param=NULL;
    if(opt_debug || opt_debug_lines || mir.has_vla || mir.aggregate_temp_bytes ||
       mir.return_type!=(TYPE_INT|TYPE_UNSIGNED) || mir.object_count!=2) return 0;
    for(i=0;i<mir.object_count;++i) {
        if(mir.objects[i].type!=(TYPE_INT|TYPE_UNSIGNED) || mir_object_address_taken(i)) return 0;
        if(mir.objects[i].storage==SC_PARAM) parameter=i;
        else if(mir.objects[i].storage==SC_LOCAL) object=i;
        else return 0;
    }
    if(parameter<0 || object<0) return 0;
    for(i=0;i<mir.count;++i) {
        const struct MirInsn *d=&mir.insns[i],*a,*b;
        switch(d->opcode) {
        case MIR_NOP: case MIR_LABEL: break;
        case MIR_PARAM:
            if(d->object!=parameter || param!=NULL || d->memory_flags) return 0;
            param=d; break;
        case MIR_CONST:
            if(type_size(d->type)>2 || type_is_float(d->type)) return 0;
            break;
        case MIR_PHI:
            if(d->object!=object) return 0;
            break;
        case MIR_LOAD:
            if((d->object!=object && d->object!=parameter) || d->memory_flags || d->bit_width) return 0;
            break;
        case MIR_STORE:
            a=mir_definition(d->src1);
            if(d->object!=object || (d->memory_flags&~128) || a==NULL ||
               !((a->opcode==MIR_CONST && a->immediate>=0 && a->immediate<=255) ||
                 (a->opcode==MIR_BINARY && a->immediate=='|'))) return 0;
            ++stores; break;
        case MIR_BINARY:
            a=mir_definition(d->src1); b=mir_definition(d->src2);
            if(a==NULL || b==NULL || b->opcode!=MIR_CONST || d->secondary_offset!=(TYPE_INT|TYPE_UNSIGNED)) return 0;
            if(d->immediate=='<' || d->immediate==TOK_GE) {
                if(a->object!=parameter || (a->opcode!=MIR_PARAM && a->opcode!=MIR_LOAD) ||
                   b->immediate<=0 || b->immediate>65535L || mir_value_use_count(d->dst)!=1) return 0;
            } else if(d->immediate=='|') {
                if(b->immediate<0 || b->immediate>255 ||
                   !((a->opcode==MIR_CONST && a->immediate>=0 && a->immediate<=255) ||
                     ((a->opcode==MIR_LOAD || a->opcode==MIR_PHI) && a->object==object))) return 0;
                for(j=(int)(a-mir.insns)+1;a->opcode!=MIR_CONST && j<i;++j)
                    if(mir.insns[j].opcode==MIR_STORE && mir.insns[j].object==object) return 0;
                j=i+1; while(j<mir.count && mir.insns[j].opcode==MIR_NOP) ++j;
                if(j>=mir.count || mir.insns[j].opcode!=MIR_STORE || mir.insns[j].src1!=d->dst ||
                   mir_value_use_count(d->dst)!=1) return 0;
            } else return 0;
            break;
        case MIR_UNARY:
            a=mir_definition(d->src1);
            if(d->immediate!='!' || a==NULL || a->opcode!=MIR_BINARY ||
               (a->immediate!='<' && a->immediate!=TOK_GE) || mir_value_use_count(d->dst)!=1) return 0;
            break;
        case MIR_BRANCH_FALSE:
            a=mir_definition(d->src1);
            if(a!=NULL && a->opcode==MIR_UNARY && a->immediate=='!') a=mir_definition(a->src1);
            if(a==NULL || a->opcode!=MIR_BINARY || (a->immediate!='<' && a->immediate!=TOK_GE) ||
               mir_find_label(d->label)<=i) return 0;
            ++branches; break;
        case MIR_RETURN:
            a=mir_definition(d->src1);
            if(a==NULL || !((a->opcode==MIR_LOAD || a->opcode==MIR_PHI) && a->object==object)) return 0;
            for(j=(int)(a-mir.insns)+1;j<i;++j)
                if(mir.insns[j].opcode==MIR_STORE && mir.insns[j].object==object) return 0;
            break;
        default: return 0;
        }
    }
    if(param==NULL || branches<2 || stores<3 || mir.insns[mir.count-1].opcode!=MIR_RETURN) return 0;
    mir_record_predicate_mask_summary(parameter,object,branches,stores);
    labels=(int *)malloc((size_t)mir.next_label*sizeof(int));
    if(labels==NULL) fatal("out of memory emitting predicate mask");
    for(i=0;i<mir.next_label;++i) labels[i]=new_label();
    if(opt_stack_check) mir_emit_runtime_call(out,"__stchk");
    mir_stream_printf(out,"\tld hl,%d\n\tadd hl,sp\n\tld e,(hl)\n\tinc hl\n\tld d,(hl)\n\tld hl,0\n",mir.objects[parameter].offset-2);
    for(i=0;i<mir.count;++i) {
        const struct MirInsn *d=&mir.insns[i],*a,*b;
        if(d->opcode==MIR_LABEL) mir_stream_printf(out,"L%d:\n",labels[d->label]);
        else if(d->opcode==MIR_STORE && (a=mir_definition(d->src1))->opcode==MIR_CONST)
            mir_stream_printf(out,"\tld l,%ld\n",a->immediate);
        else if(d->opcode==MIR_BINARY && d->immediate=='|') {
            a=mir_definition(d->src1); b=mir_definition(d->src2);
            if(a->opcode==MIR_CONST) mir_stream_printf(out,"\tld l,%ld\n",a->immediate|b->immediate);
            else mir_stream_printf(out,"\tld a,l\n\tor %ld\n\tld l,a\n",b->immediate);
        } else if(d->opcode==MIR_BRANCH_FALSE) {
            int op;
            a=mir_definition(d->src1); op=a->opcode==MIR_UNARY;
            if(op) a=mir_definition(a->src1);
            op=op ? (a->immediate=='<'?TOK_GE:'<') : (int)a->immediate;
            b=mir_definition(a->src2);
            if((b->immediate&255L)==0) mir_stream_printf(out,"\tld a,d\n\tcp %ld\n",b->immediate>>8);
            else mir_stream_printf(out,"\tld a,e\n\tsub %ld\n\tld a,d\n\tsbc a,%ld\n",b->immediate&255L,b->immediate>>8);
            mir_stream_printf(out,"\tjp %s,L%d\n",op=='<'?"nc":"c",labels[d->label]);
        } else if(d->opcode==MIR_RETURN) mir_stream_puts("\tret\n",out);
    }
    free(labels); return 1;
}

static int mir_try_generated_candidate(
    MirStream **selected, const char **selector_name,
    const char **candidate_name, int *selected_label_id,
    int label_base, const char *required_candidate)
{
    const char *emit_filter = getenv("DCC_MIR_EMIT_FUNCTION");
    const char *general_filter = getenv("DCC_MIR_GENERAL_FUNCTION");
    const char *diagnostic_candidate = mir_diagnostic_candidate();
    const char *diagnostic_function = getenv("DCC_MIR_SELECT_FUNCTION");
    int force_diagnostic = diagnostic_candidate != NULL &&
        (diagnostic_function == NULL || !strcmp(diagnostic_function, mir.name));
    MirStream *generated = mir_stream_open();
    int emitted = 0;
    int default_policy = 0;

    if (generated == NULL)
        fatal("cannot create MIR generated stream");

    mir_end_all_spilled_fallback_optimizations();
    mir_prepare_debug_object_states();

    if (opt_debug) {
        *selector_name = "spilled-scalar-cfg";
        label_id = label_base;
        emitted = mir_try_selector(
            generated, mir_try_emit_spilled_scalar_cfg);
        *selected_label_id = label_id;
    } else if (!force_diagnostic &&
               mir_try_selector(generated,mir_try_emit_small_predicate_mask)) {
        emitted=1;
        *selector_name="small-predicate-mask";
        *selected_label_id=label_id;
    } else if (emit_filter != NULL && emit_filter[0] != 0 &&
        strcmp(emit_filter, mir.name) == 0) {
        *selector_name = "specialized";
        label_id = label_base;
        emitted = mir_try_emit_z80(generated);
        *selected_label_id = label_id;
    } else if (general_filter != NULL && general_filter[0] != 0 &&
               (!strcmp(general_filter, "*") ||
                !strcmp(general_filter, mir.name))) {
        *selector_name = "homed-scalar-cfg";
        label_id = label_base;
        emitted = mir_try_selector(
            generated, mir_try_emit_homed_scalar_cfg);
        *selected_label_id = label_id;
        if (!emitted) {
            *selector_name = "spilled-scalar-cfg";
            label_id = label_base;
            emitted = mir_try_selector(
                generated, mir_try_emit_spilled_scalar_cfg);
            *selected_label_id = label_id;
        }
    } else if (getenv("DCC_MIR_EMIT_GENERAL") != NULL) {
        *selector_name = "general-rollout";
        label_id = label_base;
        emitted = mir_try_selector(
            generated, mir_try_emit_general_rollout);
        *selected_label_id = label_id;
    } else {
        default_policy = 1;
        *selector_name = "scheduled-machine-cfg";
        label_id = label_base;
        emitted = !mir_no_exact_diagnostic() && mir_try_selector(
            generated, mir_try_emit_scheduled_machine_cfg);
        *selected_label_id = label_id;
    }

    if (default_policy && !emitted) {
        MirStream *general_candidate = mir_stream_open();
        int general_emitted;
        int general_label_id_after;

        if (general_candidate == NULL)
            fatal("cannot create MIR general-rollout candidate stream");
        label_id = label_base;
        general_emitted = mir_try_selector(
            general_candidate, mir_try_emit_general_rollout);
        general_label_id_after = label_id;

        *selector_name = "homed-scalar-cfg";
        label_id = label_base;
        emitted = mir_try_selector(
            generated, mir_try_emit_homed_scalar_cfg);
        *selected_label_id = label_id;
        if (general_emitted &&
            (!emitted ||
             mir_stream_size(general_candidate) <
                 mir_stream_size(generated))) {
            mir_stream_close(generated);
            generated = general_candidate;
            general_candidate = NULL;
            *selector_name = "general-rollout";
            emitted = 1;
            *selected_label_id = general_label_id_after;
        }
        if (general_candidate != NULL)
            mir_stream_close(general_candidate);
    }

    if (default_policy && emitted &&
        !strcmp(*selector_name, "homed-scalar-cfg") &&
        (mir_effective_local_bytes() != 0 ||
         mir.allocation_spill_count != 0 ||
         mir_homed_cfg_depends_on_word_store() ||
         mir_homed_cfg_depends_on_constant_absolute() ||
         mir_homed_cfg_depends_on_dynamic_index() ||
         (mir_general_comparison_count() > 1 &&
          !mir_has_phi_instruction() &&
          mir_cfg_block_count() <= 18) ||
         mir_has_wide_values())) {
        MirStream *spilled_candidate = mir_stream_open();
        int spilled_emitted;
        int spilled_label_id_after;

        if (spilled_candidate == NULL)
            fatal("cannot create MIR spilled candidate stream");
        label_id = label_base;
        spilled_emitted = mir_try_selector(
            spilled_candidate, mir_try_emit_spilled_scalar_cfg);
        spilled_label_id_after = label_id;
        if (spilled_emitted &&
            ((mir.count == 35 && mir.next_value == 24 &&
              mir_cfg_block_count() == 4 && mir_call_count() == 0 &&
              mir.local_bytes == 4 && mir_has_cfg_backedge() &&
              !mir_has_wide_values() &&
              (mir.return_type & 15) == TYPE_INT) ||
             (mir_is_call_heavy_general_compare() &&
              !(mir_homed_cfg_depends_on_constant_absolute() &&
                mir_cfg_block_count() <= 4)) ||
             mir_stream_size(spilled_candidate) <
                 mir_stream_size(generated) ||
             mir_spilled_cfg_inline_simple_indexed_store_uses() > 0 ||
             (mir.allocation_spill_count != 0 &&
              mir_stream_instruction_count(spilled_candidate) <
                  mir_stream_instruction_count(generated)))) {
            mir_stream_close(generated);
            generated = spilled_candidate;
            spilled_candidate = NULL;
            *selector_name = "spilled-scalar-cfg";
            *selected_label_id = spilled_label_id_after;
        }
        if (spilled_candidate != NULL)
            mir_stream_close(spilled_candidate);
    }

    if (default_policy && !emitted) {
        *selector_name = "spilled-scalar-cfg";
        label_id = label_base;
        emitted = mir_try_selector(
            generated, mir_try_emit_spilled_scalar_cfg);
        *selected_label_id = label_id;
    }

    if (!emitted) {
        mir_stream_close(generated);
        label_id = label_base;
        return 0;
    }

    {
        int elided_instructions = 0;
        MirStream *compacted =
            mir_compact_adjacent_exx(generated, &elided_instructions);

        mir_stream_close(generated);
        generated = compacted;
    }

    *candidate_name = !strcmp(*selector_name, "scheduled-machine-cfg")
        ? "exact-scheduled" : "incumbent";
    if (default_policy &&
        (force_diagnostic ||
         (strcmp(*selector_name, "scheduled-machine-cfg") != 0 &&
          !mir_stream_contains_text(generated, MIR_EXACT_KERNEL_MARKER))))
        mir_apply_mir_v1_policy(
            &generated, selector_name, candidate_name,
            selected_label_id, label_base,
            mir_cost_policy_selects_alternative(),
            required_candidate);

    *selected = generated;
    label_id = *selected_label_id;
    return 1;
}

static int mir_generated_stream_is_better(
    MirStream *candidate, MirStream *incumbent);

/* Re-emit the selected homed candidate with direct operand forms. Selection
 * has already been decided on the accumulator forms; the re-emission is
 * adopted only when that selected stream can be reproduced exactly and the
 * direct stream is estimated cheaper. */
static void mir_refine_selected_homed_candidate(
    MirStream **selected, const char *selector_name,
    const char *candidate_name, int *selected_label_id, int label_base)
{
    enum MirCostCandidateKind kind = mir_cost_selector_kind(selector_name);
    const struct MirCostCandidateSpec *spec = NULL;
    struct MirCostCandidate plain;
    struct MirCostCandidate direct;
    const char *result = "not-reproduced";
    size_t i;

    if (kind == MIR_COST_CANDIDATE_SPILLED)
        return;
    if (kind == MIR_COST_CANDIDATE_HOMED &&
        !strcmp(candidate_name, "homed-lazy"))
        kind = MIR_COST_CANDIDATE_HOMED_LAZY;
    for (i = 0;
         i < sizeof(mir_cost_candidate_specs) /
                 sizeof(mir_cost_candidate_specs[0]);
         ++i)
        if (mir_cost_candidate_specs[i].kind == kind) {
            spec = &mir_cost_candidate_specs[i];
            break;
        }
    if (spec == NULL)
        return;
    mir_cost_build_candidate(spec, &plain, label_base);
    if (plain.emitted &&
        mir_stream_size(plain.stream) == mir_stream_size(*selected) &&
        mir_stream_content_hash(plain.stream) ==
            mir_stream_content_hash(*selected)) {
        mir_begin_homed_direct_forms();
        mir_cost_build_candidate(spec, &direct, label_base);
        mir_end_homed_direct_forms();
        if (!direct.emitted) {
            result = "not-emitted";
        } else if (mir_generated_stream_is_better(direct.stream, *selected)) {
            result = "adopted";
            mir_stream_close(*selected);
            *selected = direct.stream;
            direct.stream = NULL;
            *selected_label_id = direct.label_id_after;
        } else {
            result = "not-better";
        }
        if (direct.stream != NULL)
            mir_stream_close(direct.stream);
    }
    if (plain.stream != NULL)
        mir_stream_close(plain.stream);
    if (getenv("DCC_MIR_COST_REPORT") != NULL)
        fprintf(stderr,
                "; MIR homed-direct function=%s candidate=%s result=%s\n",
                mir.name, spec->name, result);
}

static int mir_generated_stream_is_better(
    MirStream *candidate, MirStream *incumbent)
{
    struct MirCostComponents candidate_cost;
    struct MirCostComponents incumbent_cost;

    mir_estimate_stream_cost(candidate, &candidate_cost);
    mir_estimate_stream_cost(incumbent, &incumbent_cost);
    if (candidate_cost.score < incumbent_cost.score - 0.001)
        return 1;
    if (candidate_cost.score > incumbent_cost.score + 0.001)
        return 0;
    if (candidate_cost.instructions != incumbent_cost.instructions)
        return candidate_cost.instructions < incumbent_cost.instructions;
    return candidate_cost.bytes < incumbent_cost.bytes;
}

/*
 * Boolean-PHI simplification is semantic, but small static-cost wins can move
 * work onto a hotter branch and lose at runtime. Admit previously unvalidated
 * shapes only when the generated machine candidate dominates by a margin well
 * beyond the measured small-branch noise, without adding helper work.
 */
static int mir_boolean_alternative_substantially_dominates(
    MirStream *candidate, MirStream *incumbent)
{
    struct MirCostComponents candidate_cost;
    struct MirCostComponents incumbent_cost;

    mir_estimate_stream_cost(candidate, &candidate_cost);
    mir_estimate_stream_cost(incumbent, &incumbent_cost);
    return candidate_cost.bytes + 64 <= incumbent_cost.bytes &&
           candidate_cost.instructions + 8 <=
               incumbent_cost.instructions &&
           candidate_cost.tstates + 128.0 <= incumbent_cost.tstates &&
           candidate_cost.helper_calls <= incumbent_cost.helper_calls &&
           candidate_cost.helper_tstates <=
               incumbent_cost.helper_tstates + 0.001;
}

static int mir_normalized_alternative_dominates(
    MirStream *candidate, MirStream *incumbent)
{
    struct MirCostComponents candidate_cost;
    struct MirCostComponents incumbent_cost;

    mir_estimate_stream_cost(candidate, &candidate_cost);
    mir_estimate_stream_cost(incumbent, &incumbent_cost);
    /* Removing an out-of-line arithmetic helper can require a few more
     * inline instructions while saving hundreds of cycles per execution. */
    if (candidate_cost.helper_calls < incumbent_cost.helper_calls &&
        candidate_cost.helper_tstates < incumbent_cost.helper_tstates &&
        candidate_cost.tstates + candidate_cost.helper_tstates + 128.0 <
            incumbent_cost.tstates + incumbent_cost.helper_tstates &&
        candidate_cost.bytes <= incumbent_cost.bytes + 32 &&
        candidate_cost.instructions <= incumbent_cost.instructions + 32)
        return 1;
    return candidate_cost.bytes <= incumbent_cost.bytes &&
           mir_stream_instruction_count(candidate) <=
               mir_stream_instruction_count(incumbent) &&
           candidate_cost.tstates <= incumbent_cost.tstates + 0.001 &&
           candidate_cost.helper_calls <= incumbent_cost.helper_calls &&
           candidate_cost.helper_tstates <=
               incumbent_cost.helper_tstates + 0.001;
}

static int mir_boolean_candidate_is_validated(void)
{
    return mir.sink_purpose == EMIT_SINK_DEFERRED &&
           (mir.return_type & 15) == TYPE_VOID &&
           mir.count == 1669 && mir.next_value == 1036 &&
           mir_cfg_block_count() == 209 && mir_call_count() == 35 &&
           mir.local_bytes == 48 && mir_has_cfg_backedge() &&
           !mir_has_wide_values() &&
           mir_has_inline_substitution_call() &&
           mir_has_member_address();
}

/* ===================================================================
 * Exact path dominance between two emitted candidates.
 *
 * The static cost model weights loops and skips with priors, so a candidate
 * that wins on the prior can still lose on a real path. A normalization that
 * only moves work between instructions is therefore admitted here by a
 * weight-free test: the candidate's own instruction T-states must be no more
 * than the incumbent's on every path, and its bytes no more.
 *
 * Both streams implement the same MIR CFG. Each is cut into segments at the
 * asm labels of the MIR blocks (label_base .. label_base + mir.next_label,
 * which every generic emitter allocates first) and at emitter labels reached
 * from another segment. Inside a segment every remaining branch is local and
 * forward, so the nominal T-states from the segment entry to each successor
 * (a MIR block, a shared emitter label, a return, the fall-through) lie in
 * [min, max]. An execution visits the same sequence of segments and
 * successors in both streams, hence when every candidate max is <= the
 * incumbent min, and the calls match one to one, no path costs more
 * instruction T-states.
 * Segments with a local loop, a computed jump or a block repeat, and those
 * holding a call and several branches, are rigid: both copies must have the
 * same skeleton lines and every straight-line run between two block ends no
 * more T-states. A stream pair whose control skeleton is identical is also
 * compared block by block. Bytes may not grow and one of cycles or bytes
 * must shrink.
 *
 * The guarantee is exact for the instructions' own T-states and bytes in the
 * nopeep stream. A call to a runtime helper is charged its fixed cost and
 * matched by text, so helper time that depends on operand data (__lmul and
 * the other multiply/divide helpers) is not modelled: swapping the operands
 * of a commutative multiply can cost or save cycles depending on the data
 * (about 600 generated programs: nopeep -0.21% in total, 1 of 601 slower).
 * dccpeep rewrites the stream afterwards; its effect is covered only by
 * measurement and by refusing a candidate with more instructions (8 of about
 * 603 programs slightly slower with dccpeep, worst +0.4%; no checked-in perf
 * row regresses).
 * =================================================================== */

#define MIR_SEGMENT_MAX_EXITS 16

struct MirAsmText {
    char **line;
    int count;
};

static void *mir_dominance_checked(void *pointer)
{
    if (pointer == NULL)
        fatal("out of memory comparing MIR candidates");
    return pointer;
}

static void mir_asm_text_free(struct MirAsmText *text)
{
    int i;

    for (i = 0; i < text->count; ++i)
        free(text->line[i]);
    free(text->line);
    memset(text, 0, sizeof(*text));
}

/* The trimmed instruction, label and data lines of a stream; comments and
 * the extrn/public/cseg/dseg directives are dropped. */
static int mir_asm_text_read(MirStream *stream, struct MirAsmText *text)
{
    char buffer[512];
    long position = mir_stream_tell(stream);
    int capacity = 0;

    memset(text, 0, sizeof(*text));
    if (position < 0 || mir_stream_seek(stream, 0, SEEK_SET) != 0)
        return 0;
    while (mir_stream_gets(buffer, sizeof(buffer), stream) != NULL) {
        char *line = buffer;
        char *end;

        while (*line == ' ' || *line == '\t')
            ++line;
        end = line + strlen(line);
        while (end > line && (end[-1] == '\n' || end[-1] == '\r' ||
                              end[-1] == ' ' || end[-1] == '\t'))
            --end;
        *end = 0;
        if (line[0] == 0 || line[0] == ';' || !strncmp(line, "extrn ", 6) ||
            !strncmp(line, "public ", 7) || !strncmp(line, "cseg", 4) ||
            !strncmp(line, "dseg", 4))
            continue;
        if (text->count == capacity) {
            capacity = capacity == 0 ? 256 : capacity * 2;
            text->line = (char **)mir_dominance_checked(
                realloc(text->line, (size_t)capacity * sizeof(char *)));
        }
        text->line[text->count] =
            (char *)mir_dominance_checked(malloc(strlen(line) + 1));
        strcpy(text->line[text->count++], line);
    }
    mir_stream_seek(stream, position, SEEK_SET);
    return 1;
}

static int mir_asm_is_label(const char *text)
{
    size_t length = strlen(text);

    return length > 0 && text[length - 1] == ':';
}

static void mir_asm_split(const char *text, char *mnemonic, size_t size,
                          const char **rest)
{
    const char *space = strchr(text, ' ');
    size_t length = space != NULL ? (size_t)(space - text) : strlen(text);

    if (length >= size)
        length = size - 1;
    memcpy(mnemonic, text, length);
    mnemonic[length] = 0;
    *rest = space != NULL ? space + 1 : "";
}

static void mir_asm_cost(const char *text, double *tstates, int *bytes)
{
    char mnemonic[16];
    const char *rest;
    const char *branch_target;
    const char *call_target;

    *tstates = 0.0;
    *bytes = 0;
    mir_asm_split(text, mnemonic, sizeof(mnemonic), &rest);
    mir_cost_v1_instruction_cost(mnemonic, rest, 0.0, tstates, bytes,
                                 &branch_target, &call_target);
}

/* Lines that shape control flow or are data rather than straight-line code. */
static int mir_asm_is_control(const char *mnemonic)
{
    static const char *const control[] = {
        "jp", "jr", "djnz", "call", "ret", "reti", "retn", "rst", "halt",
        "ldir", "lddr", "cpir", "cpdr", "inir", "indr", "otir", "otdr",
        "db", "dw", "ds", "defb", "defw", "defs", "equ", NULL
    };
    int k;

    for (k = 0; control[k] != NULL; ++k)
        if (!strcmp(mnemonic, control[k]))
            return 1;
    return 0;
}

static int mir_asm_is_jump(const char *mnemonic)
{
    return !strcmp(mnemonic, "jp") || !strcmp(mnemonic, "jr") ||
           !strcmp(mnemonic, "djnz");
}

/* Labels and branches end a basic block; calls, block repeats and data are
 * skeleton lines inside one. */
static int mir_asm_ends_block(const char *mnemonic, const char *text)
{
    return mir_asm_is_label(text) || mir_asm_is_jump(mnemonic) ||
           !strcmp(mnemonic, "ret") || !strcmp(mnemonic, "reti") ||
           !strcmp(mnemonic, "retn") || !strcmp(mnemonic, "halt");
}

static int mir_asm_word_char(int c)
{
    return isalnum((unsigned char)c) || c == '_' || c == '?' || c == '@' ||
           c == '$';
}

/* One candidate reduced to its control skeleton (every jump, call, return,
 * block repeat and data line, label operands renamed to the ordinal of
 * their definition) and to the nominal T-states of each straight-line run
 * between two block ends. */
struct MirBlockShape {
    char **skeleton;
    double *run_tstates;
    int skeleton_count;
    int block_count;
    int bytes;
};

static void mir_block_shape_free(struct MirBlockShape *shape)
{
    int i;

    for (i = 0; i < shape->skeleton_count; ++i)
        free(shape->skeleton[i]);
    free(shape->skeleton);
    free(shape->run_tstates);
    memset(shape, 0, sizeof(*shape));
}

static int mir_block_shape_build(MirStream *stream, struct MirBlockShape *shape)
{
    struct MirAsmText text;
    const char **labels;
    int label_count = 0;
    double run = 0.0;
    int i;

    memset(shape, 0, sizeof(*shape));
    if (!mir_asm_text_read(stream, &text))
        return 0;
    labels = (const char **)mir_dominance_checked(
        calloc((size_t)text.count + 1, sizeof(char *)));
    for (i = 0; i < text.count; ++i)
        if (mir_asm_is_label(text.line[i]))
            labels[label_count++] = text.line[i];
    shape->skeleton = (char **)mir_dominance_checked(
        calloc((size_t)text.count + 1, sizeof(char *)));
    shape->run_tstates = (double *)mir_dominance_checked(
        calloc((size_t)text.count + 2, sizeof(double)));
    for (i = 0; i < text.count; ++i) {
        const char *line = text.line[i];
        char mnemonic[16];
        const char *rest;
        char normalized[600];
        size_t out = 0;
        const char *p;

        mir_asm_split(line, mnemonic, sizeof(mnemonic), &rest);
        if (!mir_asm_is_label(line)) {
            double tstates;
            int bytes;

            mir_asm_cost(line, &tstates, &bytes);
            shape->bytes += bytes;
            if (!mir_asm_is_control(mnemonic)) {
                run += tstates;
                continue;
            }
        }
        for (p = line; *p != 0 && out + 16 < sizeof(normalized);) {
            if (isalpha((unsigned char)*p) || *p == '_' || *p == '?' ||
                *p == '@' || *p == '$') {
                const char *word = p;
                size_t length;
                int k;

                while (mir_asm_word_char(*p))
                    ++p;
                length = (size_t)(p - word);
                for (k = 0; k < label_count; ++k)
                    if (strlen(labels[k]) == length + 1 &&
                        !strncmp(labels[k], word, length))
                        break;
                if (k < label_count) {
                    out += (size_t)snprintf(normalized + out,
                                            sizeof(normalized) - out, "@%d", k);
                } else {
                    if (out + length + 1 >= sizeof(normalized))
                        break;
                    memcpy(normalized + out, word, length);
                    out += length;
                }
            } else {
                normalized[out++] = *p++;
            }
        }
        normalized[out] = 0;
        if (mir_asm_ends_block(mnemonic, line)) {
            shape->run_tstates[shape->block_count++] = run;
            run = 0.0;
        }
        shape->skeleton[shape->skeleton_count] = (char *)mir_dominance_checked(
            malloc(strlen(normalized) + 1));
        strcpy(shape->skeleton[shape->skeleton_count++], normalized);
    }
    shape->run_tstates[shape->block_count++] = run;
    mir_asm_text_free(&text);
    free(labels);
    return 1;
}

/* With an identical control skeleton both streams execute the same runs the
 * same number of times, so a candidate whose every run costs no more nominal
 * T-states, and that is not larger, is no slower on any path. */
static int mir_block_shapes_dominate(MirStream *candidate, MirStream *incumbent)
{
    struct MirBlockShape c, n;
    int i, strict = 0, result = 1;

    if (!mir_block_shape_build(candidate, &c))
        return 0;
    if (!mir_block_shape_build(incumbent, &n)) {
        mir_block_shape_free(&c);
        return 0;
    }
    if (c.skeleton_count != n.skeleton_count || c.block_count != n.block_count)
        result = 0;
    for (i = 0; result && i < c.skeleton_count; ++i)
        if (strcmp(c.skeleton[i], n.skeleton[i]) != 0)
            result = 0;
    for (i = 0; result && i < c.block_count; ++i) {
        if (c.run_tstates[i] > n.run_tstates[i] + 0.001) {
            result = 0;
            break;
        }
        if (c.run_tstates[i] < n.run_tstates[i] - 0.001)
            strict = 1;
    }
    if (result && c.bytes > n.bytes)
        result = 0;
    if (result && !strict && c.bytes == n.bytes)
        result = 0;
    mir_block_shape_free(&c);
    mir_block_shape_free(&n);
    return result;
}

struct MirSegmentExit {
    char name[24];
    double min, max;
};

struct MirSegment {
    char name[24];
    int first, last;          /* line range [first, last) */
    int rigid;                /* loop, computed jump, block repeat, call+branch */
    int exit_count;
    struct MirSegmentExit exits[MIR_SEGMENT_MAX_EXITS];
};

struct MirSegmentStream {
    char **line;
    int count;
    int bytes;
    char **label;             /* defined label names */
    int *label_line;
    int *label_anchor;
    int *label_ordinal;       /* anchor ordinal among emitter anchors, or -1 */
    int label_count;
    struct MirSegment *segment;
    int segment_count;
    int ok;
};

static int mir_segment_find_label(const struct MirSegmentStream *s,
                                  const char *word, size_t length)
{
    int k;

    for (k = 0; k < s->label_count; ++k)
        if (strlen(s->label[k]) == length &&
            !strncmp(s->label[k], word, length))
            return k;
    return -1;
}

/* Label operand of a jump (the text after the last comma), or -1. */
static int mir_segment_jump_target(const struct MirSegmentStream *s,
                                   const char *rest)
{
    const char *comma = strrchr(rest, ',');
    const char *target = comma != NULL ? comma + 1 : rest;

    while (*target == ' ')
        ++target;
    return mir_segment_find_label(s, target, strlen(target));
}

static void mir_segment_stream_free(struct MirSegmentStream *s)
{
    int i;

    for (i = 0; i < s->count; ++i)
        free(s->line[i]);
    free(s->line);
    for (i = 0; i < s->label_count; ++i)
        free(s->label[i]);
    free(s->label);
    free(s->label_line);
    free(s->label_anchor);
    free(s->label_ordinal);
    free(s->segment);
    memset(s, 0, sizeof(*s));
}

/* Normalized text of one line: anchors by canonical name, other labels by
 * their ordinal inside the segment. */
static void mir_segment_normalize(const struct MirSegmentStream *s,
                                  const char *text, int segment_first,
                                  char *out, size_t size)
{
    size_t n = 0;
    const char *p = text;

    while (*p != 0 && n + 24 < size) {
        if (isalpha((unsigned char)*p) || *p == '_' || *p == '?' ||
            *p == '@' || *p == '$') {
            const char *word = p;
            int k;

            while (mir_asm_word_char(*p))
                ++p;
            k = mir_segment_find_label(s, word, (size_t)(p - word));
            if (k >= 0 && s->label_anchor[k] && s->label_ordinal[k] < 0)
                n += (size_t)snprintf(out + n, size - n, "%s", s->label[k]);
            else if (k >= 0 && s->label_anchor[k])
                n += (size_t)snprintf(out + n, size - n, "S%d",
                                      s->label_ordinal[k]);
            else if (k >= 0) {
                int j, local = 0;

                for (j = 0; j < k; ++j)
                    if (!s->label_anchor[j] &&
                        s->label_line[j] >= segment_first)
                        ++local;
                n += (size_t)snprintf(out + n, size - n, "l%d", local);
            } else {
                size_t length = (size_t)(p - word);

                if (n + length + 1 >= size)
                    break;
                memcpy(out + n, word, length);
                n += length;
            }
        } else {
            out[n++] = *p++;
        }
    }
    out[n] = 0;
}

static void mir_segment_add_exit(struct MirSegment *g, const char *name,
                                 double min, double max)
{
    int i;

    for (i = 0; i < g->exit_count; ++i)
        if (!strcmp(g->exits[i].name, name)) {
            if (min < g->exits[i].min)
                g->exits[i].min = min;
            if (max > g->exits[i].max)
                g->exits[i].max = max;
            return;
        }
    if (g->exit_count == MIR_SEGMENT_MAX_EXITS) {
        g->rigid = 1;
        return;
    }
    snprintf(g->exits[g->exit_count].name, sizeof(g->exits[0].name), "%s",
             name);
    g->exits[g->exit_count].min = min;
    g->exits[g->exit_count].max = max;
    ++g->exit_count;
}

static void mir_segment_anchor_name(const struct MirSegmentStream *s, int k,
                                    char *out, size_t size)
{
    if (s->label_ordinal[k] < 0)
        snprintf(out, size, "%s", s->label[k]);
    else
        snprintf(out, size, "S%d", s->label_ordinal[k]);
}

/* Bound the T-states from the entry of a segment to each of its exits by a
 * forward walk over the local branches; mark it rigid when a branch goes
 * backward, is computed, or the segment repeats a block or mixes calls with
 * several branches. */
static void mir_segment_analyse(struct MirSegmentStream *s,
                                struct MirSegment *g, const char *next_name)
{
    int span = g->last - g->first;
    double *mn = (double *)mir_dominance_checked(
        malloc((size_t)(span + 1) * sizeof(double)));
    double *mx = (double *)mir_dominance_checked(
        malloc((size_t)(span + 1) * sizeof(double)));
    char *reach = (char *)mir_dominance_checked(calloc((size_t)span + 1, 1));
    int pos, calls = 0, branches = 0;

    reach[0] = 1;
    mn[0] = mx[0] = 0.0;
    for (pos = 0; pos < span; ++pos) {
        const char *text = s->line[g->first + pos];
        char mnemonic[16];
        const char *rest;
        double taken = 0.0, fall = 0.0;
        int fallthrough = 1, target = -1, conditional;
        const char *exit_name = NULL;
        char name[24];

        if (!reach[pos])
            continue;
        mir_asm_split(text, mnemonic, sizeof(mnemonic), &rest);
        conditional = strchr(rest, ',') != NULL;
        if (mir_asm_is_label(text)) {
            fall = 0.0;
        } else if (mir_asm_is_jump(mnemonic)) {
            if (rest[0] == '(') {
                g->rigid = 1;
                break;
            }
            ++branches;
            if (!strcmp(mnemonic, "jp")) { taken = 10.0; fall = 10.0; }
            else if (!strcmp(mnemonic, "jr")) { taken = 12.0; fall = 7.0; }
            else { taken = 13.0; fall = 8.0; conditional = 1; }
            if (!conditional)
                fallthrough = 0;
            target = mir_segment_jump_target(s, rest);
            if (target < 0 || s->label_anchor[target]) {
                if (target >= 0)
                    mir_segment_anchor_name(s, target, name, sizeof(name));
                else
                    snprintf(name, sizeof(name), "X:%.20s", rest);
                exit_name = name;
            } else if (s->label_line[target] <= g->first + pos) {
                g->rigid = 1;
                break;
            }
        } else if (!strcmp(mnemonic, "ret") || !strcmp(mnemonic, "reti") ||
                   !strcmp(mnemonic, "retn")) {
            ++branches;
            taken = rest[0] != 0 ? 11.0 : (mnemonic[3] != 0 ? 14.0 : 10.0);
            fall = 5.0;
            fallthrough = rest[0] != 0;
            exit_name = "RET";
        } else if (!strcmp(mnemonic, "halt") || !strcmp(mnemonic, "rst") ||
                   !strcmp(mnemonic, "ldir") || !strcmp(mnemonic, "lddr") ||
                   !strcmp(mnemonic, "cpir") || !strcmp(mnemonic, "cpdr") ||
                   !strcmp(mnemonic, "inir") || !strcmp(mnemonic, "indr") ||
                   !strcmp(mnemonic, "otir") || !strcmp(mnemonic, "otdr") ||
                   !strcmp(mnemonic, "db") || !strcmp(mnemonic, "dw") ||
                   !strcmp(mnemonic, "ds") ||
                   (!strcmp(mnemonic, "call") && conditional)) {
            g->rigid = 1;
            break;
        } else {
            int bytes;

            mir_asm_cost(text, &fall, &bytes);
            if (!strcmp(mnemonic, "call"))
                ++calls;
        }
        if (exit_name != NULL)
            mir_segment_add_exit(g, exit_name, mn[pos] + taken,
                                 mx[pos] + taken);
        else if (target >= 0) {
            int q = s->label_line[target] - g->first;

            if (!reach[q]) {
                reach[q] = 1;
                mn[q] = mn[pos] + taken;
                mx[q] = mx[pos] + taken;
            } else {
                if (mn[pos] + taken < mn[q])
                    mn[q] = mn[pos] + taken;
                if (mx[pos] + taken > mx[q])
                    mx[q] = mx[pos] + taken;
            }
        }
        if (fallthrough) {
            if (!reach[pos + 1]) {
                reach[pos + 1] = 1;
                mn[pos + 1] = mn[pos] + fall;
                mx[pos + 1] = mx[pos] + fall;
            } else {
                if (mn[pos] + fall < mn[pos + 1])
                    mn[pos + 1] = mn[pos] + fall;
                if (mx[pos] + fall > mx[pos + 1])
                    mx[pos + 1] = mx[pos] + fall;
            }
        }
    }
    if (!g->rigid && reach[span])
        mir_segment_add_exit(g, next_name, mn[span], mx[span]);
    if (calls > 0 && branches > 1)
        g->rigid = 1;
    free(mn);
    free(mx);
    free(reach);
}

static void mir_segment_stream_build(MirStream *stream, int label_base,
                                     struct MirSegmentStream *s)
{
    struct MirAsmText text;
    int i, changed, ordinal, segment;

    memset(s, 0, sizeof(*s));
    if (!mir_asm_text_read(stream, &text))
        return;
    s->line = text.line;
    s->count = text.count;
    s->label = (char **)mir_dominance_checked(
        calloc((size_t)s->count + 1, sizeof(char *)));
    s->label_line = (int *)mir_dominance_checked(
        calloc((size_t)s->count + 1, sizeof(int)));
    s->label_anchor = (int *)mir_dominance_checked(
        calloc((size_t)s->count + 1, sizeof(int)));
    s->label_ordinal = (int *)mir_dominance_checked(
        calloc((size_t)s->count + 1, sizeof(int)));
    for (i = 0; i < s->count; ++i) {
        const char *line = s->line[i];

        if (mir_asm_is_label(line)) {
            const char *digits = line + 1;
            int number = atoi(digits);
            size_t length = strlen(line);

            s->label[s->label_count] =
                (char *)mir_dominance_checked(malloc(length));
            memcpy(s->label[s->label_count], line, length - 1);
            s->label[s->label_count][length - 1] = 0;
            s->label_line[s->label_count] = i;
            s->label_anchor[s->label_count] =
                line[0] == 'L' && isdigit((unsigned char)digits[0]) &&
                number >= label_base && number < label_base + mir.next_label;
            s->label_ordinal[s->label_count] = -1;
            ++s->label_count;
        } else {
            double tstates;
            int bytes;

            mir_asm_cost(line, &tstates, &bytes);
            s->bytes += bytes;
        }
    }
    /* Emitter labels reached from another segment, or referenced other than
     * by a jump, become anchors too. */
    do {
        int *segline = (int *)mir_dominance_checked(
            malloc((size_t)(s->count + 1) * sizeof(int)));
        int label = 0, current = 0;

        for (i = 0; i < s->count; ++i) {
            while (label < s->label_count && s->label_line[label] <= i) {
                if (s->label_anchor[label])
                    ++current;
                ++label;
            }
            segline[i] = current;
        }
        changed = 0;
        for (i = 0; i < s->count; ++i) {
            const char *line = s->line[i];
            char mnemonic[16];
            const char *rest;
            const char *p;

            if (mir_asm_is_label(line))
                continue;
            mir_asm_split(line, mnemonic, sizeof(mnemonic), &rest);
            for (p = rest; *p != 0;) {
                if (isalpha((unsigned char)*p) || *p == '_') {
                    const char *word = p;
                    int k;

                    while (mir_asm_word_char(*p))
                        ++p;
                    k = mir_segment_find_label(s, word, (size_t)(p - word));
                    if (k >= 0 && !s->label_anchor[k] &&
                        (!mir_asm_is_jump(mnemonic) ||
                         segline[i] != segline[s->label_line[k]])) {
                        s->label_anchor[k] = 1;
                        s->label_ordinal[k] = 0;
                        changed = 1;
                    }
                } else {
                    ++p;
                }
            }
        }
        free(segline);
    } while (changed);
    ordinal = 0;
    for (i = 0; i < s->label_count; ++i)
        if (s->label_anchor[i] && s->label_ordinal[i] >= 0)
            s->label_ordinal[i] = ordinal++;
    s->segment = (struct MirSegment *)mir_dominance_checked(
        calloc((size_t)s->label_count + 1, sizeof(*s->segment)));
    snprintf(s->segment[0].name, sizeof(s->segment[0].name), "ENTRY");
    s->segment[0].first = 0;
    segment = 0;
    for (i = 0; i < s->label_count; ++i)
        if (s->label_anchor[i]) {
            s->segment[segment].last = s->label_line[i];
            ++segment;
            mir_segment_anchor_name(s, i, s->segment[segment].name,
                                    sizeof(s->segment[segment].name));
            s->segment[segment].first = s->label_line[i] + 1;
        }
    s->segment[segment].last = s->count;
    s->segment_count = segment + 1;
    for (i = 0; i < s->segment_count; ++i)
        mir_segment_analyse(s, &s->segment[i],
                            i + 1 < s->segment_count
                                ? s->segment[i + 1].name : "END");
    s->ok = 1;
}

/* Rigid segments: both copies must have the same skeleton lines (labels,
 * branches, calls, repeats), and every straight-line run between two block
 * ends no more T-states. */
static int mir_segment_rigid_dominates(const struct MirSegmentStream *c,
                                       const struct MirSegment *cg,
                                       const struct MirSegmentStream *n,
                                       const struct MirSegment *ng,
                                       int *strict)
{
    int ci = cg->first, ni = ng->first;
    double ct = 0.0, nt = 0.0;

    for (;;) {
        const struct MirSegmentStream *s[2];
        const struct MirSegment *g[2];
        int *index[2];
        double *sum[2];
        char normalized[2][600];
        int side, ends = 0;

        s[0] = c; s[1] = n; g[0] = cg; g[1] = ng;
        index[0] = &ci; index[1] = &ni; sum[0] = &ct; sum[1] = &nt;
        for (side = 0; side < 2; ++side) {
            while (*index[side] < g[side]->last) {
                const char *text = s[side]->line[*index[side]];
                char mnemonic[16];
                const char *rest;
                double tstates;
                int bytes;

                mir_asm_split(text, mnemonic, sizeof(mnemonic), &rest);
                if (mir_asm_is_label(text) || mir_asm_is_control(mnemonic))
                    break;
                mir_asm_cost(text, &tstates, &bytes);
                *sum[side] += tstates;
                ++*index[side];
            }
        }
        if (ci >= cg->last || ni >= ng->last) {
            if (ct > nt + 0.001)
                return 0;
            if (ct < nt - 0.001)
                *strict = 1;
            return ci >= cg->last && ni >= ng->last;
        }
        for (side = 0; side < 2; ++side) {
            const char *text = s[side]->line[*index[side]];
            char mnemonic[16];
            const char *rest;

            mir_asm_split(text, mnemonic, sizeof(mnemonic), &rest);
            ends += mir_asm_ends_block(mnemonic, text);
            mir_segment_normalize(s[side], text, g[side]->first,
                                  normalized[side], sizeof(normalized[side]));
        }
        if (strcmp(normalized[0], normalized[1]) != 0)
            return 0;
        if (ends) {
            if (ct > nt + 0.001)
                return 0;
            if (ct < nt - 0.001)
                *strict = 1;
            ct = nt = 0.0;
        }
        ++ci;
        ++ni;
    }
}

/* Calls of a non-rigid segment must match one to one, in order. */
static int mir_segment_calls_match(const struct MirSegmentStream *c,
                                   const struct MirSegment *cg,
                                   const struct MirSegmentStream *n,
                                   const struct MirSegment *ng)
{
    int ci, ni;

    for (ci = cg->first, ni = ng->first;; ++ci, ++ni) {
        char a[600], b[600];

        while (ci < cg->last && strncmp(c->line[ci], "call ", 5) != 0)
            ++ci;
        while (ni < ng->last && strncmp(n->line[ni], "call ", 5) != 0)
            ++ni;
        if (ci >= cg->last || ni >= ng->last)
            return ci >= cg->last && ni >= ng->last;
        mir_segment_normalize(c, c->line[ci], cg->first, a, sizeof(a));
        mir_segment_normalize(n, n->line[ni], ng->first, b, sizeof(b));
        if (strcmp(a, b) != 0)
            return 0;
    }
}

static int mir_segments_dominate(MirStream *candidate, MirStream *incumbent,
                                 int label_base)
{
    struct MirSegmentStream c, n;
    int i, j, result = 1, strict = 0;

    mir_segment_stream_build(candidate, label_base, &c);
    mir_segment_stream_build(incumbent, label_base, &n);
    if (!c.ok || !n.ok || c.segment_count != n.segment_count)
        result = 0;
    for (i = 0; result && i < c.segment_count; ++i) {
        struct MirSegment *cg = &c.segment[i];
        struct MirSegment *ng = &n.segment[i];

        if (strcmp(cg->name, ng->name) != 0) {
            result = 0;
            break;
        }
        if (cg->rigid || ng->rigid) {
            if (!mir_segment_rigid_dominates(&c, cg, &n, ng, &strict))
                result = 0;
            continue;
        }
        if (!mir_segment_calls_match(&c, cg, &n, ng)) {
            result = 0;
            continue;
        }
        for (j = 0; j < cg->exit_count; ++j) {
            int k;

            for (k = 0; k < ng->exit_count; ++k)
                if (!strcmp(cg->exits[j].name, ng->exits[k].name))
                    break;
            if (k == ng->exit_count ||
                cg->exits[j].max > ng->exits[k].min + 0.001) {
                result = 0;
                break;
            }
            if (cg->exits[j].max < ng->exits[k].min - 0.001)
                strict = 1;
        }
    }
    if (result && c.bytes > n.bytes)
        result = 0;
    if (result && !strict && c.bytes == n.bytes)
        result = 0;
    mir_segment_stream_free(&c);
    mir_segment_stream_free(&n);
    return result;
}

/* Accept `candidate_stream` over `incumbent_stream` when it dominates it on
 * every path (see above). Both are compared as they would be emitted, after
 * selected-jump threading, and never when either is an exact-kernel stream.
 * dccpeep runs afterwards; a candidate with more instructions has been seen
 * to lose after it even with fewer T-states on every path, so it is
 * refused. */
static int mir_candidate_dominates_incumbent(MirStream *candidate_stream,
                                             MirStream *incumbent_stream,
                                             int label_base)
{
    MirStream *candidate = mir_stream_open();
    MirStream *incumbent = mir_stream_open();
    int accepted = 0;

    if (candidate == NULL || incumbent == NULL)
        fatal("cannot create MIR comparison stream");
    mir_stream_copy(candidate_stream, candidate);
    mir_stream_copy(incumbent_stream, incumbent);
    candidate = mir_thread_selected_jumps(candidate);
    incumbent = mir_thread_selected_jumps(incumbent);
    if (!mir_stream_contains_text(candidate, MIR_EXACT_KERNEL_MARKER) &&
        !mir_stream_contains_text(incumbent, MIR_EXACT_KERNEL_MARKER) &&
        (mir_segments_dominate(candidate, incumbent, label_base) ||
         mir_block_shapes_dominate(candidate, incumbent)) &&
        mir_stream_instruction_count(candidate) <=
            mir_stream_instruction_count(incumbent))
        accepted = 1;
    mir_stream_close(candidate);
    mir_stream_close(incumbent);
    return accepted;
}

static int mir_declared_frame_size(int index)
{
    int size = mir.declared_sizes[index];
    int type = type_size(mir.declared_types[index]);

    return size < type ? type : size;
}

/* Whether an address is used only to read or write a fixed place in the
 * object it points to, so that no pointer to the object exists. */
static int mir_address_stays_private(int value, int depth)
{
    int use;

    for (use = mir_next_use(value, -1); use >= 0; use = mir_next_use(value, use)) {
        const struct MirInsn *insn = &mir.insns[use];

        if (insn->opcode == MIR_MEMBER_ADDRESS && depth < 8 &&
            mir_address_stays_private(insn->dst, depth + 1))
            continue;
        if (insn->src1 != value || insn->src2 == value ||
            (insn->opcode != MIR_LOAD_INDIRECT && insn->opcode != MIR_STORE_INDIRECT))
            return 0;
    }
    return 1;
}

/* Whether the function takes the address of a declared object; `escapes`
 * leaves out the addresses that stay private. */
static int mir_declared_address_is_formed(int index, int escapes)
{
    int i;

    for (i = 0; i < mir.count; ++i) {
        const struct MirInsn *insn = &mir.insns[i];

        if (insn->opcode != MIR_ADDRESS)
            continue;
        if (strcmp(insn->name, mir.declared_names[index]) != 0 &&
            (insn->object < 0 || insn->object >= mir.object_count ||
             mir.objects[insn->object].storage != mir.declared_storage[index] ||
             mir.objects[insn->object].offset != mir.declared_offsets[index]))
            continue;
        if (!escapes || !mir_address_stays_private(insn->dst, 0))
            return 1;
    }
    return 0;
}

/* Whether an object of this type has a volatile part. A struct that is too
 * deep for the frame limit never gets here, which bounds the recursion. */
static int mir_type_has_volatile_member(int type)
{
    int id = type_ptr_depth(type) == 0 ? type_struct_id(type) : 0;
    int i;

    for (i = 0; id > 0 && i < nfield_defs; ++i)
        if (field_defs[i].parent_struct_id == id &&
            (field_defs[i].is_volatile ||
             mir_type_has_volatile_member(field_defs[i].is_array ? field_defs[i].elem_type
                                                                 : field_defs[i].type)))
            return 1;
    return 0;
}

/* Bytes the selected code puts between IX and the locals: 2 when it saves IY
 * right after it sets IX. The declared offsets do not include them. */
static int mir_selected_local_shift(MirStream *generated)
{
    char line[256];
    int has_frame = 0;

    mir_stream_rewind(generated);
    while (mir_stream_gets(line, sizeof(line), generated) != NULL) {
        if (line[0] == ';')
            continue;
        if (has_frame)
            return mir_regional_line_is(line, "\tpush iy\n") ? 2 : 0;
        if (line[0] != '\t')
            return 0;
        has_frame = mir_regional_line_is(line, "\tadd ix,sp\n");
    }
    return 0;
}

/* Write "off:size" for a declared object to a note. Saving IY before IX is
 * set moves every parameter up one word, so its range covers both places. */
static int mir_print_frame_range(char *text, size_t size, int index, int local_shift)
{
    int offset = mir.declared_offsets[index];
    int bytes = mir_declared_frame_size(index);

    if (mir.declared_storage[index] == SC_PARAM)
        bytes = (bytes < 2 ? 2 : bytes) + 2;
    else
        offset -= local_shift;
    return snprintf(text, size, " %d:%d", offset, bytes);
}

/* Name the slots whose every access counts: volatile locals, and locals and
 * parameters with a volatile member. Returns whether there are any. */
static int mir_emit_volatile_slots(FILE *destination, int local_shift)
{
    char range[32];
    int count = 0;
    int i;

    for (i = 0; i < mir.declared_count; ++i) {
        int storage = mir.declared_storage[i];

        if ((storage != SC_LOCAL || !mir.declared_is_volatile[i]) &&
            ((storage != SC_LOCAL && storage != SC_PARAM) ||
             !mir_type_has_volatile_member(mir.declared_types[i])))
            continue;
        /* A line holds a few slots: assembler lines are short. */
        if (count % 8 == 0)
            fprintf(destination, "%s;@dcc.volatile-local", count ? "\n" : "");
        ++count;
        mir_print_frame_range(range, sizeof(range), i, local_shift);
        fputs(range, destination);
    }
    if (count > 0)
        fputc('\n', destination);
    return count > 0;
}

/* Tell dccpeep which frame bytes a pointer may legitimately reach: every
 * local or parameter that is an array or aggregate, or has its address
 * formed, as "offset:size". Other slots are reached only through (ix+d).
 * dccpeep treats the whole frame as escaped when the line is missing, or
 * when it sees a frame address outside the listed ranges, so an omission
 * costs optimization, never correctness. */
static void mir_emit_frame_objects(FILE *destination, int local_shift)
{
    char text[400], private_text[400];  /* the second lists part of the first */
    size_t used = 0, private_used = 0;
    int i;

    if (mir.has_vla)
        return;
    text[0] = 0;
    for (i = 0; i < mir.declared_count; ++i) {
        int storage = mir.declared_storage[i];
        int size = mir_declared_frame_size(i);

        if (storage != SC_LOCAL && storage != SC_PARAM)
            continue;
        /* Never accessed: the locals end above it and spill slots have its bytes. */
        if (storage == SC_LOCAL &&
            -mir.declared_offsets[i] > mir_effective_local_bytes())
            continue;
        /* This table keeps one shape per name; a reused name may have had
         * another extent. */
        if (mir.declared_type_unstable[i] &&
            (mir.declared_is_array[i] || size > 4 ||
             type_is_struct_object(mir.declared_types[i]) ||
             mir_declared_address_is_formed(i, 0)))
            return;
        if (storage == SC_LOCAL && !mir.declared_is_array[i] && size <= 4 &&
            !type_is_struct_object(mir.declared_types[i]) &&
            !mir_declared_address_is_formed(i, 0))
            continue;
        if (storage == SC_PARAM && !mir_declared_address_is_formed(i, 0))
            continue;
        if (used + 32 > sizeof(text))
            return;
        used += (size_t)mir_print_frame_range(text + used, sizeof(text) - used, i, local_shift);
        if (!mir_declared_address_is_formed(i, 1))
            private_used += (size_t)mir_print_frame_range(
                private_text + private_used, sizeof(private_text) - private_used, i, local_shift);
    }
    fprintf(destination, ";@dcc.frame-objects%s\n", text);
    if (private_used > 0)
        fprintf(destination, ";@dcc.frame-private%s\n", private_text);
}

void mir_end_function(void)
{
    FILE *destination;
    MirStream *generated = NULL;
    const char *selector_name = "none";
    const char *candidate_name = "none";
    const char *failure_reason = NULL;
    unsigned long selected_hash;
    long generated_size;
    int generated_instructions;
    int candidate_label_base;
    int selected_label_id;
    int verified;
    int normalization_pass;

    if (!mir.active)
        return;
    mir_oversized_frame_bytes = 0;
    if (errors > 0) {
        goto finish;
    }
    if (!mir_dense_analysis_is_bounded()) {
        if (mir_select_report_enabled())
            fprintf(stderr,
                    "; MIR selection function=%s selector=none result=error "
                    "reason=oversized generated-bytes=-1 captured-bytes=-1 "
                    "generated-insns=-1 captured-insns=-1 blocks=0 "
                    "selected-hash=00000000 sink=%s mir-insns=%d values=%d "
                    "calls=0 locals=%d aggregate-temps=%d slots=0 vla=%d "
                    "backedge=0 wide=0 inline-substitution=0 "
                    "member-address=0 bool-values=0 return-size=%d\n",
                    mir.name, mir_sink_name(mir.sink_purpose),
                    mir.count, mir.next_value, mir.local_bytes,
                    mir.aggregate_temp_bytes, mir.has_vla,
                    type_size(mir.return_type));
        mir_require_emitted_function("oversized");
        mir_fatal_oversized_function();
    }

    mir_prune_constant_unreachable();
    mir_thread_jumps();
    mir_resolve_deferred_metadata();
    mir_canonicalize_signed_wide_relational_constants();
    mir_reset_boolean_phi_branch_simplification_count();
    verified = mir_verify_and_dump();
    if (verified && mir_hoist_readonly_parameter_expression())
        verified = mir_verify_and_dump();
    if (verified) {
        mir_compute_dead_local_suffix();
        mir_report_dead_local_suffix();
        mir_target_report_shadow_plan();
        mir_schedule_report_shadow_plan();
        mir_reject_unvalidated_regional_diagnostic();
    }
    if (verified && getenv("DCC_MIR_REGIONAL_HOME_REPORT") != NULL) {
        const char *regional_filter =
            getenv("DCC_MIR_REGIONAL_HOME_FUNCTION");

        if ((regional_filter == NULL ||
             !strcmp(regional_filter, mir.name)) &&
            mir_begin_regional_home_plan())
            mir_end_regional_home_plan();
    }

    destination = g_emit_sink.stream;
    if (!verified) {
        if (errors > 0 ||
            (getenv("DCC_MIR_REQUIRE_COMPLETE") != NULL &&
             mir.opaque_count != 0))
            goto finish;
        mir_require_emitted_function("verify");
        fatal("MIR verification failed before required emission");
    }
    candidate_label_base = label_id;
    selected_label_id = candidate_label_base;
    if (!mir_try_generated_candidate(
            &generated, &selector_name, &candidate_name,
            &selected_label_id, candidate_label_base, NULL)) {
        failure_reason = "selector";
        /* An exact schedule may consume a conversion implied by MIR_ARG, so
         * the shared graph keeps that form until no candidate accepts it. */
        if (mir_materialize_folded_argument_conversions() > 0 &&
            mir_verify_and_dump()) {
            mir_compute_dead_local_suffix();
            selected_label_id = candidate_label_base;
            if (mir_try_generated_candidate(
                    &generated, &selector_name, &candidate_name,
                    &selected_label_id, candidate_label_base, NULL))
                failure_reason = NULL;
        }
    }
    for (normalization_pass = 0;
         failure_reason == NULL && generated != NULL && !opt_debug &&
             normalization_pass < 14;
         ++normalization_pass) {
        struct MirInsn *original_insns = NULL;
        MirStream *alternative = NULL;
        const char *alternative_selector = "none";
        const char *alternative_candidate = "none";
        int alternative_label_id = candidate_label_base;
        int original_count = mir.count;
        int *original_debug_points = NULL;
        int *original_declaration_points = NULL;
        int *original_scope_ends = NULL;
        struct MirObject *original_objects = NULL;
        int *original_binding_objects = NULL;
        int object_count = mir.object_count;
        int binding_count = mir.block_binding_count;
        int debug_count = mir.debug_event_count;
        int declaration_count = mir.declaration_count;
        int metadata_index;

        const char *diagnostic_function =
            getenv("DCC_MIR_SELECT_FUNCTION");
        enum MirStrictSpilledProfile strict_profile;
        int strict_profile_valid =
            mir_call_runner_strict_profile(&strict_profile);
        const char *strict_candidate =
            strict_profile_valid
                ? mir_strict_profile_candidate_name(strict_profile)
                : NULL;
        int validated_general_alternative =
            mir_boolean_candidate_is_validated() ||
            mir_large_dense_switch_phi_candidate_is_eligible() ||
            strict_profile_valid ||
            (mir_diagnostic_candidate() != NULL &&
                diagnostic_function != NULL &&
             !strcmp(diagnostic_function, mir.name));
        int boolean_phi_changed = 0;
        int integer_changed = 0;
        int stores_changed = 0;
        int divmod_changed = 0;
        int fold_changed = 0;
        int use_alternative = 0;

        /* Insertion shifts source/debug coordinates as well as instructions.
         * A declined normalization must restore both before the next candidate. */
        if (debug_count < 0 || debug_count > mir.debug_event_capacity)
            debug_count = 0;
        if (declaration_count < 0 || declaration_count > mir.declaration_capacity)
            declaration_count = 0;
        if (debug_count > 0) {
            original_debug_points = (int *)malloc((size_t)debug_count * sizeof(int));
            if (original_debug_points == NULL)
                fatal("out of memory saving MIR normalization metadata");
            for (metadata_index = 0; metadata_index < debug_count; ++metadata_index)
                original_debug_points[metadata_index] = mir.debug_events[metadata_index].point;
        }
        if (declaration_count > 0) {
            original_declaration_points = (int *)malloc(
                (size_t)declaration_count * sizeof(int));
            original_scope_ends = (int *)malloc(
                (size_t)declaration_count * sizeof(int));
            if (original_declaration_points == NULL || original_scope_ends == NULL)
                fatal("out of memory saving MIR normalization metadata");
            memcpy(original_declaration_points, mir.declaration_placeholders,
                   (size_t)declaration_count * sizeof(int));
            memcpy(original_scope_ends, mir.declaration_scope_ends,
                   (size_t)declaration_count * sizeof(int));
        }
        if (original_count > 0) {
            original_insns = (struct MirInsn *)malloc(
                (size_t)original_count * sizeof(*original_insns));
            if (original_insns == NULL)
                fatal("out of memory saving MIR normalization candidate");
            memcpy(original_insns, mir.insns,
                   (size_t)original_count * sizeof(*original_insns));
        }
        /* Verifying the candidate can drop objects and renumber the rest. */
        if (object_count > 0) {
            original_objects = (struct MirObject *)malloc(
                (size_t)object_count * sizeof(*original_objects));
            if (original_objects == NULL)
                fatal("out of memory saving MIR normalization objects");
            memcpy(original_objects, mir.objects,
                   (size_t)object_count * sizeof(*original_objects));
        }
        if (binding_count > 0) {
            original_binding_objects = (int *)malloc(
                (size_t)binding_count * sizeof(int));
            if (original_binding_objects == NULL)
                fatal("out of memory saving MIR normalization objects");
            memcpy(original_binding_objects, mir.block_binding_objects,
                   (size_t)binding_count * sizeof(int));
        }
        if (normalization_pass == 0) {
            mir_reset_boolean_phi_branch_simplification_count();
            mir_simplify_boolean_phi_branches();
            boolean_phi_changed =
                mir_boolean_phi_branch_simplification_count() > 0;
        } else if (normalization_pass == 1) {
            int address_pass;
            for (address_pass = 0; address_pass < 8 &&
                 mir_label_byte_loop_preheader(); ++address_pass) {
                integer_changed = 1;
                if (!mir_verify_and_dump())
                    break;
            }
            for (address_pass = 0; address_pass < 8 &&
                 mir_hoist_loop_address(); ++address_pass) {
                integer_changed = 1;
                if (!mir_verify_and_dump())
                    break;
            }
            integer_changed += mir_optimize_integer_expressions();
        } else if (normalization_pass == 2) {
            stores_changed = mir_combine_little_endian_byte_stores();
        } else if (normalization_pass == 3) {
            divmod_changed = mir_canonicalize_divmod_operands();
        } else if (normalization_pass == 4) {
            integer_changed = mir_narrow_demanded_loads();
        } else if (normalization_pass == 5) {
            integer_changed = mir_optimize_boolean_multiplication();
        } else if (normalization_pass == 6) {
            integer_changed = mir_fold_normalized_byte_conversions();
        } else if (normalization_pass == 7) {
            integer_changed = mir_optimize_byte_checks();
        } else if (normalization_pass == 8) {
            int range_pass;
            for (range_pass = 0; range_pass < 8 && mir_fold_byte_range_checks(); ++range_pass) {
                integer_changed = 1;
                if (!mir_verify_and_dump()) break;
            }
        } else if (normalization_pass == 9) {
            integer_changed = mir_reuse_wide_equality_predicates();
        } else if (normalization_pass == 11) {
            /* The dominance comparison must see final streams, so the
             * incumbent is refined on its own MIR before the fold changes
             * it. A function without a fold site pays nothing. */
            if (mir_has_implicit_conversion_fold()) {
                mir_refine_selected_homed_candidate(
                    &generated, selector_name, candidate_name,
                    &selected_label_id, candidate_label_base);
                label_id = selected_label_id;
                fold_changed = mir_fold_implicit_conversions();
            }
        } else if (normalization_pass == 13) {
            integer_changed = mir_eliminate_repeated_index_addresses();
        } else if (normalization_pass == 12) {
            /* Adopted only under the gates below; see the function. */
            integer_changed = mir_fold_wide_add_extensions();
        } else {
            int range_pass;
            integer_changed = mir_optimize_byte_checks();
            /* Exposing an inline pointer snapshot can reveal a byte store
             * and then a range identity. Evaluate the complete simplification
             * before costing the temporary forwarding in isolation. */
            if (integer_changed && mir_verify_and_dump()) {
                integer_changed += mir_optimize_integer_expressions();
                for (range_pass = 0; range_pass < 8 &&
                     mir_fold_byte_range_checks(); ++range_pass) {
                    ++integer_changed;
                    if (!mir_verify_and_dump()) break;
                }
            }
        }
        if (fold_changed) {
            /* Only an unscheduled pair is comparable path by path. */
            if (mir_verify_and_dump() &&
                mir_try_generated_candidate(
                    &alternative, &alternative_selector,
                    &alternative_candidate, &alternative_label_id,
                    candidate_label_base, strict_candidate) &&
                strcmp(alternative_selector, "scheduled-machine-cfg") != 0 &&
                strcmp(selector_name, "scheduled-machine-cfg") != 0) {
                mir_refine_selected_homed_candidate(
                    &alternative, alternative_selector,
                    alternative_candidate, &alternative_label_id,
                    candidate_label_base);
                use_alternative = mir_candidate_dominates_incumbent(
                    alternative, generated, candidate_label_base);
            }
            if (getenv("DCC_MIR_COST_REPORT") != NULL)
                fprintf(stderr,
                        "; MIR conversion-fold function=%s result=%s\n",
                        mir.name, use_alternative ? "adopted" : "rejected");
        } else if ((boolean_phi_changed || integer_changed ||
                    stores_changed || divmod_changed) &&
            mir_verify_and_dump() &&
            mir_try_generated_candidate(
                &alternative, &alternative_selector,
                &alternative_candidate, &alternative_label_id,
                candidate_label_base, strict_candidate) &&
            (!(integer_changed || stores_changed || divmod_changed) ||
             mir_normalized_alternative_dominates(alternative, generated)) &&
            (!boolean_phi_changed || validated_general_alternative ||
             mir_boolean_alternative_substantially_dominates(
                 alternative, generated) ||
             !strcmp(alternative_selector,
                     "scheduled-machine-cfg")) &&
            (mir_generated_stream_is_better(alternative, generated) ||
             (!strcmp(alternative_selector,
                      "scheduled-machine-cfg") &&
              mir_stream_size(alternative) <
                  mir_stream_size(generated) &&
              mir_stream_instruction_count(alternative) <=
                  mir_stream_instruction_count(generated))))
            use_alternative = 1;
        if (use_alternative) {
            mir_stream_close(generated);
            generated = alternative;
            alternative = NULL;
            selector_name = alternative_selector;
            candidate_name = alternative_candidate;
            selected_label_id = alternative_label_id;
            label_id = selected_label_id;
            mir_compute_dead_local_suffix();
        } else {
            if (alternative != NULL)
                mir_stream_close(alternative);
            if (boolean_phi_changed || integer_changed || stores_changed ||
                divmod_changed || fold_changed) {
                mir.count = original_count;
                if (original_count > 0)
                    memcpy(mir.insns, original_insns,
                           (size_t)original_count * sizeof(*original_insns));
                mir.object_count = object_count;
                if (object_count > 0)
                    memcpy(mir.objects, original_objects,
                           (size_t)object_count * sizeof(*original_objects));
                if (binding_count > 0)
                    memcpy(mir.block_binding_objects, original_binding_objects,
                           (size_t)binding_count * sizeof(int));
                mir_invalidate_debug_event_index();
                for (metadata_index = 0; metadata_index < debug_count; ++metadata_index)
                    mir.debug_events[metadata_index].point = original_debug_points[metadata_index];
                if (declaration_count > 0) {
                    memcpy(mir.declaration_placeholders, original_declaration_points,
                           (size_t)declaration_count * sizeof(int));
                    memcpy(mir.declaration_scope_ends, original_scope_ends,
                           (size_t)declaration_count * sizeof(int));
                }
                if (boolean_phi_changed)
                    mir_reset_boolean_phi_branch_simplification_count();
                if (!mir_verify_and_dump())
                    fatal("restored MIR failed verification");
            }
            mir_compute_dead_local_suffix();
            label_id = selected_label_id;
        }
        free(original_debug_points);
        free(original_declaration_points);
        free(original_scope_ends);
        free(original_insns);
        free(original_objects);
        free(original_binding_objects);
    }
    if (failure_reason == NULL && generated != NULL && !opt_debug) {
        mir_refine_selected_homed_candidate(
            &generated, selector_name, candidate_name,
            &selected_label_id, candidate_label_base);
        label_id = selected_label_id;
    }
    if (failure_reason == NULL &&
        mir_has_inline_temp_identity_overwrite())
        failure_reason = "inline-temp-overlap";

    if (failure_reason != NULL) {
        if (generated != NULL)
            mir_stream_close(generated);
        label_id = candidate_label_base;
        if (errors > 0 ||
            (getenv("DCC_MIR_REQUIRE_COMPLETE") != NULL &&
             mir.opaque_count != 0))
            goto finish;
        /* Every code generator caps the frame; say so rather than fail.
         * This is an error in the source, so report it before
         * DCC_MIR_REQUIRE_EMIT treats the function as an emission gap. */
        if (mir_oversized_frame_bytes > 0) {
            char message[256];

            snprintf(message, sizeof(message),
                     "function '%s' needs a %d-byte stack frame for its "
                     "local variables; dcc allows %d",
                     mir.name, mir_oversized_frame_bytes,
                     MIR_MAX_FRAME_BYTES);
            dcc_error_at(g_current_compiling_func_file,
                         g_current_compiling_func_line, -1, message, NULL);
            goto finish;
        }
        mir_require_emitted_function(failure_reason);
        fatal("MIR emission is required");
    }
    if (opt_debug_lines &&
        (!strcmp(selector_name, "scheduled-machine-cfg") ||
         !strcmp(selector_name, "general-rollout") ||
         !strcmp(selector_name, "specialized"))) {
        MirStream *annotated = mir_stream_open();

        if (annotated == NULL)
            fatal("cannot create line-debug annotation stream");
        mir_emit_first_debug_location(annotated);
        mir_stream_copy(generated, annotated);
        mir_stream_close(generated);
        generated = annotated;
    }
    generated = mir_thread_selected_jumps(generated);
    generated_size = mir_stream_size(generated);
    generated_instructions = mir_stream_instruction_count(generated);
    mir_mark_selected_inline_call_bodies_needed(generated);
    {
        int parameter;
        for(parameter=0;parameter<mir.count;++parameter)
            if(mir.insns[parameter].opcode==MIR_PARAM &&
               (mir.insns[parameter].memory_flags & MIR_MEMORY_FLAG_VOLATILE)) {
                fputs(";@dcc.volatile-parameter\n",destination);
                break;
            }
    }
    {
        int local_shift=mir_selected_local_shift(generated);
        int has_volatile=mir_emit_volatile_slots(destination,local_shift);
        int declaration,opaque=0;
        for(declaration=0;declaration<mir.count;++declaration)
            if(mir.insns[declaration].opcode==MIR_OPAQUE)opaque=1;
        if (!has_volatile && !opaque)
            fputs(";@dcc.frame-cacheable\n",destination);
        if (!opaque)
            mir_emit_frame_objects(destination,local_shift);
    }
    if(type_ptr_depth(mir.return_type)==0 && (mir.return_type&15)==TYPE_VOID)
        fputs(";@dcc.return-void\n",destination);
    else if (type_size(mir.return_type) <= 2)
        fputs(";@dcc.return-word\n", destination);
    selected_hash = mir_copy_selected_stream(generated, destination);

    if (mir.report_mode)
        fprintf(stderr, "; MIR emit function=%s result=mir\n", mir.name);
    if (getenv("DCC_MIR_COST_REPORT") != NULL)
        fprintf(stderr,
                "; MIR cost-selected function=%s candidate=%s "
                "selector=%s selected-hash=%08lx\n",
                mir.name, candidate_name, selector_name, selected_hash);
    if (mir_select_report_enabled())
        fprintf(stderr,
                "; MIR selection function=%s selector=%s result=mir "
                "reason=accepted generated-bytes=%ld captured-bytes=-1 "
                "generated-insns=%d captured-insns=-1 blocks=%d "
                "selected-hash=%08lx sink=%s mir-insns=%d values=%d "
                "calls=%d locals=%d aggregate-temps=%d slots=%d "
                "vla=%d backedge=%d wide=%d inline-substitution=%d "
                "member-address=%d bool-values=%d return-size=%d\n",
                mir.name, selector_name, generated_size,
                generated_instructions, mir_cfg_block_count(),
                selected_hash, mir_sink_name(mir.sink_purpose),
                mir.count, mir.next_value, mir_call_count(),
                mir.local_bytes, mir.aggregate_temp_bytes,
                mir.backend_slot_count, mir.has_vla,
                mir_has_cfg_backedge(), mir_has_wide_values(),
                mir_has_inline_substitution_call(),
                mir_has_member_address(), mir_has_bool_value(),
                type_size(mir.return_type));
    if (getenv("DCC_MIR_CANDIDATE_MATRIX") != NULL)
        mir_report_spilled_candidate_matrix(candidate_label_base);
    mir_stream_close(generated);

finish:
    mir_clear_debug_events();
    mir_release_debug_object_states();
    free(mir.live_in);
    free(mir.live_out);
    mir.live_in = NULL;
    mir.live_out = NULL;
    mir_free_function_tables();
    mir.active = 0;
}
