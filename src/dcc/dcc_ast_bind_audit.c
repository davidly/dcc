/**
 * @file dcc_ast_bind_audit.c
 * @brief Binds nested declarations at AST build, gives each a persistent id and
 *        publishes its install under that id at replay.
 *
 * @par Role
 * The generate pass resolves every block-scope and for-init declarator once
 * while the statement's AST is built (DECL_MODE_BIND through DECL_ENV_BIND),
 * keeps its identity and semantic type in a function-lifetime AstBoundDecl hung
 * off the AST_DECL span, and lets lookups made while binding see the earlier
 * bound declarations of the open blocks (an overlay in front of find_local,
 * never in locals[]). Each record carries a persistent declaration id (monotonic
 * within the function, never reused, resolvable through ast_bind_decl() after
 * the per-statement AST arena reset and the reuse of locals[] slots). The real
 * replay publishes what its install produced (internal name, offset, type,
 * locals[] index) under the id, exactly once; no probe, scan or speculative
 * pass publishes. With DCC_BIND_AUDIT=1 the replay also compares each live
 * result and installed symbol with the record and stops, naming the source line,
 * the declarator and the first differing field; for that audit alone records
 * point at a copy of the struct tags the bind saw, because the table is rewound
 * and every pass files its own entry for a tag it is the first to name, so a
 * struct id means a different entry by the time the replay compares.
 * DCC_BIND_STATS counts S2c2.ids, S2c2.published, S2c2.unpublished_at_function_end
 * and S2c2.double_publish.
 *
 * The first consumer is the identity pass of MIR (S2c2b). An identifier that
 * names an integer-scalar, data-pointer, array, variable-length-array,
 * folded-constant, volatile-scalar, float, struct/union or volatile struct/union
 * local of a nested compound-block
 * declaration or of a for-init, or a block-scope `static` of a nested compound
 * block (a plain, array, struct, union or volatile one; S2e7), gets the
 * record's id in AstNode::decl_id (ast_bind_lookup_ident(): innermost record
 * first, so an excluded declaration or a span the bind gave up on shadows an
 * outer slice declaration), lowering names the instruction `#d<id>` (a load,
 * store, address, `sizeof` operand, member base or aggregate callee, S2e2), and the
 * publish hands the internal name to mir_publish_decl(). Lookup shares the
 * overlay with find_local, which only sees the visible records; function
 * declarators, pruned declarators and give-up barriers ride along invisible.
 * DCC_BIND_AUDIT=1 also checks the identity pass against the legacy M1 pass.
 * The guard withholds the id of a record that hides a symbol the build still
 * sees (a function-scope static or a parameter hidden by a for-init pointer,
 * say) unless it is an integer scalar: the frozen symbol would give its type,
 * opcode or volatility to the local's slot, so a pointer, array, variable-length
 * array, folded constant, volatile, float, struct or union local keeps the
 * name-keyed path (S2e5.guard_visible.* counts the volatile, const and float
 * ones, S2e6.guard_visible.* the struct and volatile struct ones). A static
 * that hid a visible symbol would be withheld too (it is no integer scalar);
 * none did over the S2e7 census and hunts, the hidden symbol not being the
 * one the build froze for the identifier.
 * Function pointers, row pointers, pointee-volatile pointers and volatile arrays
 * are not stamped at all. A struct or union value is stamped by the flags of its
 * record only (never the tag, field list or size); one declared together with
 * its tag, a typedef or a static_assert is a span the bind gives up on (a
 * barrier), so it is not stamped either, except (S2e8a) a span that defines
 * exactly one enum or one named struct or union tag with a plain body: the
 * tags pass proved what it registered (AstBodyProof, dcc_ast_build.c), the
 * bind skips the body without touching a table (g_bind_tag_skip) and the span
 * is stamped like any other. Its records carry legacy_barrier: they look like
 * the old barrier to ast_bind_declares_ident() and hides_enum, so no consumer
 * but the identity pass sees a change. Anonymous tags, nested bodies, an
 * enumerator that names a type, tag-only spans and any doubt keep the barrier.
 * A static is stamped by the flags of its record only too (bind_static_common()),
 * plus one spelling rule: the alias the declaration files is `name#__sl<n>_<k>`
 * truncated to the 63 bytes of a symbol name, so a name whose alias could lose
 * its `#__sl` suffix (bind_static_name_fits(): strlen(name) + 1 + the longest
 * suffix must stay below 64) is never stamped. The static is published before
 * decl_finish_static() files the alias, so mir_publish_decl() cannot know the
 * internal name yet: the slot waits (MirDeclId::await_alias) and the alias note
 * (mir_note_declared_alias -> mir_link_static_alias) completes it, after
 * comparing the published and the noted spelling and internal name; a stamped
 * static that is never linked is fatal in mir_resolve_decl_ids. A static
 * declared at function top level is installed live without a record and never
 * stamped; a function-pointer static, a row-pointer static, a pointee-volatile
 * static and a for-init static stay on M1 (their residue is counted by
 * M1.rewrite.static.*).
 * Two array residues stay on M1: an operand inside the initializer of a later
 * declaration (parsed before the replay), and the `sizeof` forms whose
 * instruction carries the frozen symbol's spelling instead of the identifier
 * (the whole-VLA and index-root forms); so does a member operand spelled like
 * the array (`a->a`), and a field operand spelled like a hiding local (`x.x`).
 * An identifier that no symbol resolves yet but that spells an enumeration
 * constant is marked AstNode::hides_enum when the innermost visible record of
 * the spelling is a nested declaration of any kind (ast_bind_declares_ident()),
 * so no later pass reads the constant for it; that test sees the innermost
 * record whatever its kind, the pointer rule above only withholds the id.
 * The loop-header object merges (MIR_OBJECT_MERGE, S4a0) are stamped the same
 * way: mir_emit_object_merges() asks ast_bound_hider() for the innermost open
 * bound declaration of the merged object's spelling (the records of the open
 * AST_DECL spans, newest first; a function declarator never hides, a pruned
 * object declarator hides for M1 and so counts as a hider without identity)
 * and names the merge `#d<id>` of it. An eligible hider is retargeted by
 * the identity pass; the legacy M1 objmerge branch remains for what carries no
 * identity: a hider that is no eligible record (function pointer, row pointer,
 * pointee-volatile pointer, a pruned declarator, ...; counted by OM.hider_ineligible.*) and a hider
 * in a span the bind gives up on (anonymous tag, multi-tag, typedef or
 * static_assert span; OM.id_unbound). The audit compares each stamped merge
 * with the shadow M1 like any other stamped instruction.
 *
 * @par Key entry points
 * ast_build_stmt_bound(), ast_bind_begin()/ast_bind_end(), ast_bind_record_new(),
 * ast_bind_decl(), ast_bind_replay_enter()/ast_bind_publish()/
 * ast_bind_replay_leave(), ast_bind_function_end().
 *
 * @par Boundary
 * The span walk lives in dcc_ast_build.c (struct DeclSpan is private to it);
 * the live replay loops in dcc_decl.c and dcc_func.c only call the publish
 * hook. A published value is a copy; no record pointer outlives the function.
 */
#include "dcc_ast_internal.h"
#include "dcc_mir.h"

int g_bind_overlay_on;

static int s_enabled = -1;
static const struct AstArena *s_arena;
static int s_busy;
static int s_scope_mark;
static struct AstBoundDecl *s_all;
static int s_next_id;
static int s_placeholder_id;
static int s_ended;
static struct AstBoundDecl **s_ids;
static int s_ids_cap;
static struct AstBoundDecl **s_overlay;
static int s_overlay_n;
static int s_overlay_cap;
static struct AstBindCursor s_cursor;
/* The record the last install published, for the census of the static note
 * that follows it; cleared at every publish entry and cursor change. */
static const struct AstBoundDecl *s_last_published;

/* Tables a bind pass must leave exactly as it found them. A first mention of a
 * tag (`struct Foo *p;`) registers it in the struct table, which the pass
 * undoes below; the others are only checked, so a table the base-type or
 * declarator parse starts growing shows up as an audit failure. */
struct BindResidue {
    int ntypedefs;
    int nenum_consts;
    int nglobals;
    int ndefs;
    int nstrings;
    int nused_extrns;
    int label_id;
};

/* Everything resolving a declarator can write besides the lexer (restored by
 * the caller) and the symbol tables (the struct table is rewound, the rest
 * checked: see BindResidue). The record-only walk of a rejected statement
 * (ast_scan_rejected_stmt) restores the same set through
 * ast_parser_state_save/_restore. */
struct ParserState {
    DeclState decl;
    FunctionPassState pass;
    int nulabels;
    int errors;
    int diag_errors;
    int suppress_depth;
    int tok_long_suffix;
    int tok_unsigned_suffix;
    int saw_nonobject;
    int elem_size;
    int last_dim_count;
    int last_dims[MAX_ARRAY_DIMS];
    int funcptr_decl_array_len;
    int funcptr_decl_is_array;
    int funcptr_is_funcret_decl;
    int ptr_dim_count;
    int ptr_dims[MAX_ARRAY_DIMS];
    int ptr_elem_size;
    char ptr_stride_name[64];
    int vla_pending;
    long vla_posi;
    long vla_tok_start;
    int vla_line;
    int vla_tok_line;
    struct Token vla_tok;
    int anon_struct_counter;
    int typedef_array_len;
    int typedef_array_dim_count;
    int typedef_array_dims[MAX_ARRAY_DIMS];
    int typedef_base_type;
    int typedef_is_func;
    int proto_has;
    int proto_nargs;
    int proto_variadic;
    int proto_types[MAX_PROTO_PARAMS];
    FrameState frame;
    struct FuncptrProtoSnapshot funcptr;
};

struct BindParserState {
    struct ParserState parser;
    int nstruct_defs;
    int nfield_defs;
    struct BindResidue residue;
};

static struct BindParserState s_saved;

/* The struct table as one bind pass left it, for the audit's tag identity. */
struct BindTag {
    char name[64];
    int is_union;
    int is_complete;
    unsigned sig;
};

struct BindTagSnap {
    struct BindTagSnap *next;
    int n;
    struct BindTag *e;
};

static struct BindTagSnap *s_snaps;
static struct BindTagSnap *s_cur_snap;

int ast_bind_audit_enabled(void)
{
    if (s_enabled < 0) {
        const char *v = getenv("DCC_BIND_AUDIT");

        s_enabled = v != NULL && v[0] != 0 && strcmp(v, "0") != 0;
    }
    return s_enabled;
}

static void bind_internal_error(const char *shape)
{
    char msg[160];

    snprintf(msg, sizeof(msg), "internal error: declaration binding: %s", shape);
    fatal(msg);
}

void ast_bind_function_begin(void)
{
    while (s_all != NULL) {
        struct AstBoundDecl *next = s_all->all;

        free(s_all);
        s_all = next;
    }
    while (s_snaps != NULL) {
        struct BindTagSnap *next = s_snaps->next;

        free(s_snaps->e);
        free(s_snaps);
        s_snaps = next;
    }
    s_cur_snap = NULL;
    s_last_published = NULL;
    s_next_id = 0;
    s_placeholder_id = 0;
    s_ended = 0;
    s_overlay_n = 0;
    s_arena = NULL;
    s_busy = 0;
    g_bind_overlay_on = 0;
}

const struct AstBoundDecl *ast_bind_decl(int decl_id)
{
    if (decl_id <= 0 || decl_id > s_next_id)
        return NULL;
    return s_ids[decl_id - 1];
}

/* Records are kept until the next function begins, so the end of the function
 * only tallies the ones no replay published: declarations of statements that
 * were built but never replayed (dead code without a re-entry label, a build
 * the gate rejected and rebuilt) and the ones a replay skipped. */
void ast_bind_function_end(void)
{
    const struct AstBoundDecl *rec;

    if (s_ended || !bind_stats_enabled())
        return;
    s_ended = 1;
    for (rec = s_all; rec != NULL; rec = rec->all)
        if (rec->is_object && !rec->published)
            bind_stat("S2c2.unpublished_at_function_end");
}

/* Only the statement the generate pass replays right after building it is
 * bound: speculative look-ahead builds use scratch arenas, never this one. */
struct AstNode *ast_build_stmt_bound(struct AstArena *ar)
{
    struct AstNode *n;

    s_arena = ar;
    s_overlay_n = 0;
    n = ast_build_stmt(ar);
    s_arena = NULL;
    s_overlay_n = 0;
    return n;
}

int ast_bind_building(const struct AstArena *ar)
{
    return s_arena != NULL && s_arena == ar && !s_busy;
}

int ast_bind_scope_mark(void)
{
    return s_overlay_n;
}

void ast_bind_scope_release(int mark)
{
    if (s_overlay_n > mark)
        s_overlay_n = mark;
}

struct Sym *ast_bind_overlay_find(const char *name)
{
    int i;

    for (i = s_overlay_n - 1; i >= 0; --i)
        if (s_overlay[i]->visible && !strcmp(s_overlay[i]->view.name, name))
            return &s_overlay[i]->view;
    return NULL;
}

/* The identity-keyed slice: what mir_object_eligible accepts of a local the
 * nested blocks or a for-init of a statement declare (an integer scalar, not
 * static, extern, array, VLA, volatile, folded constant, float, aggregate or
 * pointer). */
static int bind_slice_eligible(const struct AstBoundDecl *rec)
{
    const struct Sym *v = &rec->view;

    return rec->visible && rec->is_object && !rec->is_static &&
           v->storage == SC_LOCAL && !v->is_const_value && !v->is_array &&
           !v->is_vla && !v->is_volatile && !v->is_funcptr &&
           !type_is_struct_object(v->type) && type_ptr_depth(v->type) == 0 &&
           !type_is_float(v->type) && type_size(v->type) >= 1 &&
           type_size(v->type) <= 4;
}

/* The data pointers of the same declarations: a pointer object (any depth,
 * any pointee but a function) with no array, row (`T (*p)[N]` sets dim_count
 * on the pointer, a retained pointee row sets pointee_dim_count), runtime
 * stride or volatile qualification of the pointer or of what it points to. */
static int bind_ptr_eligible(const struct AstBoundDecl *rec)
{
    const struct Sym *v = &rec->view;

    return rec->visible && rec->is_object && !rec->is_static &&
           v->storage == SC_LOCAL && !v->is_const_value && !v->is_array &&
           !v->is_vla && !v->is_volatile && !v->is_funcptr &&
           type_ptr_depth(v->type) > 0 && v->dim_count == 0 &&
           v->pointee_dim_count == 0 && v->runtime_stride_name[0] == 0 &&
           !v->pointee_is_volatile && v->pointee_volatile_mask == 0 &&
           !type_is_struct_object(v->type);
}

/* What the array, VLA, struct and union value locals share: a visible local
 * object that is neither static, folded, volatile (itself or through its
 * element pointee) nor a function pointer. */
static int bind_aggregate_common(const struct AstBoundDecl *rec)
{
    const struct Sym *v = &rec->view;

    return rec->visible && rec->is_object && !rec->is_static &&
           v->storage == SC_LOCAL && !v->is_const_value && !v->is_volatile &&
           !v->pointee_is_volatile && v->pointee_volatile_mask == 0 &&
           !v->is_funcptr;
}

static int bind_array_eligible(const struct AstBoundDecl *rec)
{
    return bind_aggregate_common(rec) && rec->view.is_array &&
           !rec->view.is_vla;
}

static int bind_vla_eligible(const struct AstBoundDecl *rec)
{
    return bind_aggregate_common(rec) && rec->view.is_vla;
}

/* What the folded-constant, volatile and float locals share: a visible local
 * object that is neither static, array, VLA nor function pointer. */
static int bind_scalar_common(const struct AstBoundDecl *rec)
{
    const struct Sym *v = &rec->view;

    return rec->visible && rec->is_object && !rec->is_static &&
           v->storage == SC_LOCAL && !v->is_array && !v->is_vla &&
           !v->is_funcptr;
}

static int bind_const_eligible(const struct AstBoundDecl *rec)
{
    return bind_scalar_common(rec) && rec->view.is_const_value &&
           !rec->view.is_volatile;
}

/* Volatile data and `T *volatile p` (the pointer itself volatile, what it
 * points to not): the pointee-volatile pointers, row pointers, structs and
 * unions, function pointers and volatile arrays stay on the name-keyed path. */
static int bind_volatile_eligible(const struct AstBoundDecl *rec)
{
    const struct Sym *v = &rec->view;

    return bind_scalar_common(rec) && v->is_volatile && !v->is_const_value &&
           !type_is_struct_object(v->type) && !v->pointee_is_volatile &&
           v->pointee_volatile_mask == 0 && v->dim_count == 0 &&
           v->pointee_dim_count == 0 && v->runtime_stride_name[0] == 0;
}

static int bind_float_eligible(const struct AstBoundDecl *rec)
{
    const struct Sym *v = &rec->view;

    return bind_scalar_common(rec) && !v->is_const_value && !v->is_volatile &&
           type_is_float(v->type) && type_ptr_depth(v->type) == 0;
}

/* Struct and union value locals (anonymous and typedef'd ones too; flags
 * only, never the tag, the field list or the size). A volatile object is the
 * next family's, so this one rejects it; bind_aggregate_common also rejects a
 * volatile pointee, which a struct object never sets. */
static int bind_struct_eligible(const struct AstBoundDecl *rec)
{
    return bind_aggregate_common(rec) &&
           type_is_struct_object(rec->view.type) && !rec->view.is_array &&
           !rec->view.is_vla;
}

/* A volatile struct or union object (the OBJECT's is_volatile; a struct with
 * volatile members but a plain object stays in bind_struct_eligible). */
static int bind_volatile_struct_eligible(const struct AstBoundDecl *rec)
{
    const struct Sym *v = &rec->view;

    return bind_scalar_common(rec) && v->is_volatile && !v->is_const_value &&
           type_is_struct_object(v->type) && v->dim_count == 0 &&
           v->pointee_dim_count == 0 && v->runtime_stride_name[0] == 0;
}

/* Whether the alias name `name#__sl<function>_<seq>` the install gives the
 * static fits the 64-byte rename and MIR name buffers (RENAME_NAME_SIZE,
 * mir_copy_name): a longer one is cut, losing the `#__sl` suffix the census
 * and the alias range logic recognise and the digits that tell two statics of
 * one spelling apart, so such a static stays on M1. The spelling length and
 * the function index are all that is read; the sequence is bounded by six
 * digits. */
static int bind_static_name_fits(const struct AstBoundDecl *rec)
{
    char backing[32];

    snprintf(backing, sizeof(backing), "__sl%d_%d",
             g_func_pass.static_local_func_index, 999999);
    return strlen(rec->r.source_name) + 1 + strlen(backing) < 64;
}

/* What the function-scope static families share: a visible block static that
 * is no for-init and no function pointer, whose local alias is backed by a
 * global (SC_GLOBAL) and is not a row pointer. Flags of the record only. */
static int bind_static_common(const struct AstBoundDecl *rec)
{
    const struct Sym *v = &rec->view;

    return rec->visible && rec->is_object && rec->is_static && !rec->for_init &&
           v->storage == SC_GLOBAL && !v->is_const_value && !v->is_funcptr &&
           (v->is_array || (v->dim_count == 0 && v->pointee_dim_count == 0 &&
                            v->runtime_stride_name[0] == 0)) &&
           bind_static_name_fits(rec);
}

/* Static integer, enum, float and data pointer objects. */
static int bind_static_data_eligible(const struct AstBoundDecl *rec)
{
    const struct Sym *v = &rec->view;

    return bind_static_common(rec) && !v->is_array && !v->is_vla &&
           !v->is_volatile && !v->pointee_is_volatile &&
           v->pointee_volatile_mask == 0 && !type_is_struct_object(v->type);
}

/* Static arrays, structs and unions. */
static int bind_static_agg_eligible(const struct AstBoundDecl *rec)
{
    const struct Sym *v = &rec->view;

    return bind_static_common(rec) && !v->is_volatile &&
           !v->pointee_is_volatile && v->pointee_volatile_mask == 0 &&
           (v->is_array || type_is_struct_object(v->type));
}

/* A static whose object is volatile (any shape). */
static int bind_static_volatile_eligible(const struct AstBoundDecl *rec)
{
    return bind_static_common(rec) && rec->view.is_volatile;
}

static int bind_id_eligible(const struct AstBoundDecl *rec)
{
    return bind_slice_eligible(rec) || bind_ptr_eligible(rec) ||
           bind_vla_eligible(rec) || bind_array_eligible(rec) ||
           bind_const_eligible(rec) || bind_volatile_eligible(rec) ||
           bind_float_eligible(rec) || bind_struct_eligible(rec) ||
           bind_volatile_struct_eligible(rec) || bind_static_data_eligible(rec) ||
           bind_static_agg_eligible(rec) || bind_static_volatile_eligible(rec);
}

/* Which family a stamped declaration belongs to, for the identity counters
 * (0 for an integer scalar). */
static int bind_id_kind(const struct AstBoundDecl *rec)
{
    return bind_ptr_eligible(rec) ? AST_BIND_CENSUS_POINTER
         : bind_array_eligible(rec) ? AST_BIND_CENSUS_ARRAY
         : bind_vla_eligible(rec) ? AST_BIND_CENSUS_VLA
         : bind_const_eligible(rec) ? AST_BIND_CENSUS_CONST
         : bind_volatile_eligible(rec) ? AST_BIND_CENSUS_VOLATILE
         : bind_float_eligible(rec) ? AST_BIND_CENSUS_FLOAT
         : bind_struct_eligible(rec) ? AST_BIND_CENSUS_STRUCT
         : bind_volatile_struct_eligible(rec) ? AST_BIND_CENSUS_VSTRUCT
         : bind_static_data_eligible(rec) ? AST_BIND_CENSUS_STATIC
         : bind_static_agg_eligible(rec) ? AST_BIND_CENSUS_STATIC_AGG
         : bind_static_volatile_eligible(rec) ? AST_BIND_CENSUS_STATIC_VOL : 0;
}

/* Innermost first, as find_local resolves under the overlay. The overlay
 * array also holds what find_local never sees (function declarators, pruned
 * declarators, barriers for spans the bind gave up on), so the first record of
 * the spelling is the declaration the identifier names, slice or not: an
 * excluded one must not let an outer slice declaration answer, and a barrier
 * stops the lookup of a name its span may declare. With old_barriers, a barrier
 * stops every name, and a record of a span
 * that used to be a barrier answers as the barrier did, for the consumers
 * that must see the nesting as it was before such spans were bound. */
static const struct AstBoundDecl *bind_innermost(const char *name, int mark, int old_barriers)
{
    int i;

    if (s_busy)
        return NULL;
    for (i = s_overlay_n - 1; i >= mark; --i) {
        const struct AstBoundDecl *rec = s_overlay[i];

        if (old_barriers && (rec->barrier || rec->legacy_barrier))
            return NULL;
        if (rec->barrier) {
            if (rec->barrier_decl == NULL ||
                ast_decl_unbound_may_declare(rec->barrier_decl, name))
                return NULL;
            continue;
        }
        if (!strcmp(rec->r.source_name, name))
            return rec;
    }
    return NULL;
}

int ast_bind_lookup_ident(const char *name, const struct Sym *visible)
{
    const struct AstBoundDecl *rec = bind_innermost(name, 0, 0);

    if (rec == NULL)
        return 0;
    /* A pointer that hides a symbol the build still sees (a function-scope
     * static, say) keeps the name-keyed path: the frozen symbol would give
     * opcode and type of the hidden one to the pointer's slot. */
    if (visible != NULL && !bind_slice_eligible(rec)) {
        if (bind_stats_enabled()) {
            if (bind_volatile_eligible(rec))
                bind_stat("S2e5.guard_visible.volatile");
            else if (bind_const_eligible(rec))
                bind_stat("S2e5.guard_visible.const");
            else if (bind_float_eligible(rec))
                bind_stat("S2e5.guard_visible.float");
            else if (bind_struct_eligible(rec))
                bind_stat("S2e6.guard_visible.struct");
            else if (bind_volatile_struct_eligible(rec))
                bind_stat("S2e6.guard_visible.vstruct");
        }
        return 0;
    }
    return bind_id_eligible(rec) ? rec->decl_id : 0;
}

int ast_bind_declares_ident(const char *name, int mark)
{
    return bind_innermost(name, mark, 1) != NULL;
}

int ast_bound_hider(const struct AstBoundDecl *head, const char *name, int *kind,
                    int *for_init)
{
    const struct AstBoundDecl *rec;
    const struct AstBoundDecl *hider = NULL;

    for (rec = head; rec != NULL; rec = rec->next)
        if (!rec->barrier && rec->is_object && !strcmp(rec->r.source_name, name))
            hider = rec;
    if (hider == NULL)
        return 0;
    *kind = bind_id_kind(hider);
    *for_init = hider->for_init;
    /* A pruned declarator has no slot and no published id, but M1 still gives
     * it a block alias that hides older ones: it is the hider, without identity. */
    if (!hider->visible)
        return -1;
    return bind_id_eligible(hider) ? hider->decl_id : -1;
}

static int bind_census_bits(const struct AstBoundDecl *rec)
{
    int bits = AST_BIND_CENSUS_BOUND;

    if (rec->for_init)
        bits |= AST_BIND_CENSUS_FOR_INIT;
    if (bind_slice_eligible(rec))
        bits |= AST_BIND_CENSUS_SLICE;
    if (bind_ptr_eligible(rec))
        bits |= AST_BIND_CENSUS_POINTER;
    if (bind_array_eligible(rec))
        bits |= AST_BIND_CENSUS_ARRAY;
    if (bind_vla_eligible(rec))
        bits |= AST_BIND_CENSUS_VLA;
    if (bind_volatile_eligible(rec))
        bits |= AST_BIND_CENSUS_VOLATILE;
    if (bind_float_eligible(rec))
        bits |= AST_BIND_CENSUS_FLOAT;
    if (bind_const_eligible(rec))
        bits |= AST_BIND_CENSUS_CONST;
    if (bind_struct_eligible(rec))
        bits |= AST_BIND_CENSUS_STRUCT;
    if (bind_volatile_struct_eligible(rec))
        bits |= AST_BIND_CENSUS_VSTRUCT;
    if (bind_static_data_eligible(rec))
        bits |= AST_BIND_CENSUS_STATIC;
    if (bind_static_agg_eligible(rec))
        bits |= AST_BIND_CENSUS_STATIC_AGG;
    if (bind_static_volatile_eligible(rec))
        bits |= AST_BIND_CENSUS_STATIC_VOL;
    return bits;
}

int ast_bind_replay_census(void)
{
    const struct AstBoundDecl *rec = s_cursor.next;

    if (!s_cursor.active || scan_mode || s_cursor.state != 1 || rec == NULL)
        return 0;
    return bind_census_bits(rec);
}

int ast_bind_static_census(void)
{
    return s_last_published != NULL ? bind_census_bits(s_last_published) : 0;
}

static void bind_check_residue(const struct BindResidue *r)
{
    const char *table = NULL;

    if (ntypedefs != r->ntypedefs) table = "typedef table";
    else if (nenum_consts != r->nenum_consts) table = "enum constants";
    else if (nglobals != r->nglobals) table = "globals";
    else if (ndefs != r->ndefs) table = "macros";
    else if (nstrings != r->nstrings) table = "string pool";
    else if (nused_extrns != r->nused_extrns) table = "extern list";
    else if (label_id != r->label_id) table = "label ids";
    if (table != NULL) {
        char shape[96];

        snprintf(shape, sizeof(shape), "the bind pass changed the %s", table);
        bind_internal_error(shape);
    }
}

/* The layout of a struct or union as a hash that names no table id: its kind,
 * size, and each member's name, offset, geometry and type, with a member that
 * is itself a struct object hashed by its own layout (a pointer to a struct
 * only by tag name, since the tag may be completed later). Anonymous tags hash
 * without their generated name, which differs between passes. */
#define BIND_SIG_DEPTH 6

static unsigned sig_mix(unsigned h, unsigned long v)
{
    h ^= (unsigned)(v & 0xFFFFFFFFUL);
    return h * 16777619u;
}

static unsigned sig_text(unsigned h, const char *s)
{
    while (*s)
        h = sig_mix(h, (unsigned char)*s++);
    return h;
}

static int tag_is_anonymous(const char *name)
{
    return strncmp(name, "__anon_", 7) == 0;
}

static unsigned struct_sig(int sid, int depth)
{
    const struct StructDef *s;
    unsigned h = 2166136261u;
    int i;

    if (sid <= 0 || sid > nstruct_defs || depth <= 0)
        return h;
    s = &struct_defs[sid - 1];
    h = sig_mix(h, (unsigned long)s->is_union);
    h = sig_mix(h, (unsigned long)s->is_complete);
    if (!tag_is_anonymous(s->name))
        h = sig_text(h, s->name);
    if (!s->is_complete)
        return h;
    h = sig_mix(h, (unsigned long)s->size);
    h = sig_mix(h, (unsigned long)s->field_count);
    for (i = 0; i < s->field_count; ++i) {
        const struct FieldDef *f = &field_defs[s->first_field + i];

        h = sig_text(h, f->name);
        h = sig_mix(h, (unsigned long)f->offset);
        h = sig_mix(h, (unsigned long)f->size);
        h = sig_mix(h, (unsigned long)f->is_array);
        h = sig_mix(h, (unsigned long)f->array_len);
        h = sig_mix(h, (unsigned long)f->dim_count);
        h = sig_mix(h, (unsigned long)f->is_anonymous);
        h = sig_mix(h, (unsigned long)f->is_promoted);
        h = sig_mix(h, (unsigned long)f->bit_width);
        h = sig_mix(h, (unsigned long)f->bit_shift);
        if (f->type & TYPE_STRUCT) {
            int fid = type_struct_id(f->type);

            h = sig_mix(h, (unsigned long)(f->type & ~0xFF00));
            if (fid > 0 && fid <= nstruct_defs) {
                if (type_is_struct_object(f->type))
                    h = sig_mix(h, struct_sig(fid, depth - 1));
                else if (!tag_is_anonymous(struct_defs[fid - 1].name))
                    h = sig_text(h, struct_defs[fid - 1].name);
            }
        } else
            h = sig_mix(h, (unsigned long)f->type);
    }
    return h;
}

static void bind_snapshot_tags(struct BindTagSnap *snap)
{
    int i;

    snap->n = nstruct_defs;
    if (nstruct_defs == 0)
        return;
    snap->e = (struct BindTag *)calloc((size_t)nstruct_defs, sizeof(*snap->e));
    if (snap->e == NULL)
        fatal("out of memory binding declarations");
    for (i = 0; i < nstruct_defs; ++i) {
        memcpy(snap->e[i].name, struct_defs[i].name, sizeof(snap->e[i].name));
        snap->e[i].is_union = struct_defs[i].is_union;
        snap->e[i].is_complete = struct_defs[i].is_complete;
        snap->e[i].sig = struct_sig(i + 1, BIND_SIG_DEPTH);
    }
}

static void parser_state_capture(struct ParserState *st)
{
    st->decl = g_decl;
    st->pass = g_func_pass;
    st->nulabels = nulabels;
    st->errors = errors;
    st->diag_errors = g_diag_error_count;
    st->suppress_depth = asm_suppress_depth;
    st->tok_long_suffix = g_tok_long_suffix;
    st->tok_unsigned_suffix = g_tok_unsigned_suffix;
    st->saw_nonobject = g_for_decl_saw_nonobject;
    st->elem_size = current_field_array_elem_size;
    st->last_dim_count = g_last_array_dim_count;
    memcpy(st->last_dims, g_last_array_dims, sizeof(st->last_dims));
    st->funcptr_decl_array_len = g_funcptr_decl_array_len;
    st->funcptr_decl_is_array = g_funcptr_decl_is_array;
    st->funcptr_is_funcret_decl = g_funcptr_is_funcret_decl;
    st->ptr_dim_count = g_ptr_array_dim_count;
    memcpy(st->ptr_dims, g_ptr_array_dims, sizeof(st->ptr_dims));
    st->ptr_elem_size = g_ptr_array_elem_size;
    memcpy(st->ptr_stride_name, g_ptr_array_runtime_stride_name, sizeof(st->ptr_stride_name));
    st->vla_pending = g_vla_pending;
    st->vla_posi = g_vla_dim_posi;
    st->vla_tok_start = g_vla_dim_tok_start;
    st->vla_line = g_vla_dim_line;
    st->vla_tok_line = g_vla_dim_tok_line;
    st->vla_tok = g_vla_dim_tok;
    st->anon_struct_counter = g_anon_struct_counter;
    st->typedef_array_len = g_typedef_array_len;
    st->typedef_array_dim_count = g_typedef_array_dim_count;
    memcpy(st->typedef_array_dims, g_typedef_array_dims, sizeof(st->typedef_array_dims));
    st->typedef_base_type = g_typedef_base_type;
    st->typedef_is_func = g_typedef_is_func;
    st->proto_has = g_proto_has;
    st->proto_nargs = g_proto_nargs;
    st->proto_variadic = g_proto_variadic;
    memcpy(st->proto_types, g_proto_types, sizeof(st->proto_types));
    st->frame = g_frame;
    funcptr_prototype_snapshot_capture(&st->funcptr);
}

static void parser_state_apply(const struct ParserState *st)
{
    const struct FuncptrProtoSnapshot *fp = &st->funcptr;

    g_decl = st->decl;
    g_func_pass = st->pass;
    nulabels = st->nulabels;
    errors = st->errors;
    g_diag_error_count = st->diag_errors;
    asm_suppress_depth = st->suppress_depth;
    g_tok_long_suffix = st->tok_long_suffix;
    g_tok_unsigned_suffix = st->tok_unsigned_suffix;
    g_for_decl_saw_nonobject = st->saw_nonobject;
    current_field_array_elem_size = st->elem_size;
    g_last_array_dim_count = st->last_dim_count;
    memcpy(g_last_array_dims, st->last_dims, sizeof(st->last_dims));
    g_funcptr_decl_array_len = st->funcptr_decl_array_len;
    g_funcptr_decl_is_array = st->funcptr_decl_is_array;
    g_funcptr_is_funcret_decl = st->funcptr_is_funcret_decl;
    g_ptr_array_dim_count = st->ptr_dim_count;
    memcpy(g_ptr_array_dims, st->ptr_dims, sizeof(st->ptr_dims));
    g_ptr_array_elem_size = st->ptr_elem_size;
    memcpy(g_ptr_array_runtime_stride_name, st->ptr_stride_name, sizeof(st->ptr_stride_name));
    g_vla_pending = st->vla_pending;
    g_vla_dim_posi = st->vla_posi;
    g_vla_dim_tok_start = st->vla_tok_start;
    g_vla_dim_line = st->vla_line;
    g_vla_dim_tok_line = st->vla_tok_line;
    g_vla_dim_tok = st->vla_tok;
    g_anon_struct_counter = st->anon_struct_counter;
    g_typedef_array_len = st->typedef_array_len;
    g_typedef_array_dim_count = st->typedef_array_dim_count;
    memcpy(g_typedef_array_dims, st->typedef_array_dims, sizeof(g_typedef_array_dims));
    g_typedef_base_type = st->typedef_base_type;
    g_typedef_is_func = st->typedef_is_func;
    g_proto_has = st->proto_has;
    g_proto_nargs = st->proto_nargs;
    g_proto_variadic = st->proto_variadic;
    memcpy(g_proto_types, st->proto_types, sizeof(g_proto_types));
    g_frame = st->frame;
    g_funcptr_return_type = fp->direct_return_type;
    g_funcptr_result_prototype = fp->direct_result_prototype;
    g_funcptr_has_proto = fp->direct_has_proto;
    g_funcptr_proto_nargs = fp->direct_nargs;
    g_funcptr_proto_variadic = fp->direct_variadic;
    memcpy(g_funcptr_proto_types, fp->direct_types, sizeof(g_funcptr_proto_types));
    g_typedef_has_proto = fp->typedef_has_proto;
    g_typedef_funcptr_return_type = fp->typedef_return_type;
    g_typedef_funcptr_result_prototype = fp->typedef_result_prototype;
    g_typedef_proto_nargs = fp->typedef_nargs;
    g_typedef_proto_variadic = fp->typedef_variadic;
    memcpy(g_typedef_proto_types, fp->typedef_types, sizeof(g_typedef_proto_types));
}

struct ParserState *ast_parser_state_save(void)
{
    struct ParserState *st = (struct ParserState *)malloc(sizeof(*st));

    if (st == NULL)
        fatal("out of memory");
    parser_state_capture(st);
    return st;
}

void ast_parser_state_restore(struct ParserState *st)
{
    parser_state_apply(st);
    free(st);
}

void ast_bind_begin(int scope_mark)
{
    struct BindParserState *st = &s_saved;

    parser_state_capture(&st->parser);
    s_cur_snap = NULL;
    if (ast_bind_audit_enabled()) {
        s_cur_snap = (struct BindTagSnap *)calloc(1, sizeof(*s_cur_snap));
        if (s_cur_snap == NULL)
            fatal("out of memory binding declarations");
        s_cur_snap->next = s_snaps;
        s_snaps = s_cur_snap;
    }
    st->nstruct_defs = nstruct_defs;
    st->nfield_defs = nfield_defs;
    st->residue.ntypedefs = ntypedefs;
    st->residue.nenum_consts = nenum_consts;
    st->residue.nglobals = nglobals;
    st->residue.ndefs = ndefs;
    st->residue.nstrings = nstrings;
    st->residue.nused_extrns = nused_extrns;
    st->residue.label_id = label_id;

    s_busy = 1;
    s_scope_mark = scope_mark;
    g_bind_overlay_on = 1;
    s_placeholder_id = 0;
    asm_suppress_depth++;
}

void ast_bind_end(void)
{
    struct BindParserState *st = &s_saved;

    g_bind_overlay_on = 0;
    s_busy = 0;
    parser_state_apply(&st->parser);
    if (s_cur_snap != NULL)
        bind_snapshot_tags(s_cur_snap);
    nstruct_defs = st->nstruct_defs;
    nfield_defs = st->nfield_defs;
    bind_check_residue(&st->residue);
}

/* ---- DECL_ENV_BIND ------------------------------------------------------ */

static char s_placeholder[32];

/* Every name resolve hands out is unique and contains '#', as a live internal
 * name does, so the same-scope lookup on it finds nothing, as it does live. Its
 * number is the declaration id the record being resolved will get. */
static const char *bind_placeholder(void)
{
    s_placeholder_id = s_next_id + 1;
    snprintf(s_placeholder, sizeof(s_placeholder), "#bind%d", s_placeholder_id);
    return s_placeholder;
}

static struct Sym *bind_find_local(const char *name)
{
    int i;

    for (i = s_overlay_n - 1; i >= s_scope_mark; --i)
        if (s_overlay[i]->visible && !strcmp(s_overlay[i]->view.name, name))
            return &s_overlay[i]->view;
    return NULL;
}

static const char *bind_rename_local(const char *name)
{
    (void)name;
    return bind_placeholder();
}

static const char *bind_rename_static(const char *name, const char *backing_name)
{
    (void)name;
    (void)backing_name;
    return bind_placeholder();
}

static void bind_static_backing_name(char *buf, size_t size)
{
    snprintf(buf, size, "#bindbacking%d", s_next_id + 1);
}

static void bind_declare_function(const char *name, int type, int is_funcret)
{
    (void)name;
    (void)type;
    (void)is_funcret;
}

const struct DeclEnv DECL_ENV_BIND = {
    bind_find_local,
    bind_rename_local,
    bind_rename_static,
    bind_static_backing_name,
    decide_const_fold_local,
    try_narrow_local_int_array,
    try_narrow_register_scalar,
    try_narrow_for_counter,
    bind_declare_function
};

/* ---- records ------------------------------------------------------------ */

/* Every record of the statement being built, in declaration order. Only the
 * visible ones (object declarators that are not pruned) are what find_local
 * sees; the others only shadow, for ast_bind_lookup_ident. */
static void bind_overlay_push(struct AstBoundDecl *rec)
{
    if (s_overlay_n >= s_overlay_cap) {
        int cap = s_overlay_cap > 0 ? s_overlay_cap * 2 : 64;
        struct AstBoundDecl **grown =
            (struct AstBoundDecl **)realloc((void *)s_overlay, (size_t)cap * sizeof(*grown));

        if (grown == NULL)
            fatal("out of memory binding declarations");
        s_overlay = grown;
        s_overlay_cap = cap;
    }
    s_overlay[s_overlay_n++] = rec;
}

struct AstBoundDecl *ast_bind_record_new(int declarator, const struct LocalDeclResult *r,
                                         enum DeclResolveStatus status, int is_static,
                                         int for_init)
{
    struct AstBoundDecl *rec = (struct AstBoundDecl *)calloc(1, sizeof(*rec));

    if (rec == NULL)
        fatal("out of memory binding declarations");
    if (s_placeholder_id != 0 && s_placeholder_id != s_next_id + 1)
        bind_internal_error("a placeholder name and its declaration id differ");
    s_placeholder_id = 0;
    if (s_next_id >= s_ids_cap) {
        int cap = s_ids_cap > 0 ? s_ids_cap * 2 : 64;
        struct AstBoundDecl **grown =
            (struct AstBoundDecl **)realloc((void *)s_ids, (size_t)cap * sizeof(*grown));

        if (grown == NULL)
            fatal("out of memory binding declarations");
        s_ids = grown;
        s_ids_cap = cap;
    }
    rec->all = s_all;
    s_all = rec;
    rec->decl_id = ++s_next_id;
    s_ids[rec->decl_id - 1] = rec;
    bind_stat("S2c2.ids");
    rec->declarator = declarator;
    rec->tags = s_cur_snap;
    rec->is_static = is_static;
    rec->for_init = for_init;
    rec->is_object = status == DECL_RESOLVE_OBJECT;
    rec->r = *r;
    if (rec->is_object)
        decl_fill_sym_view(&rec->view, &rec->r);
    rec->visible = rec->is_object && !rec->r.pruned;
    bind_overlay_push(rec);
    rec->r.name[0] = 0;
    rec->r.backing_name[0] = 0;
    rec->r.existing = NULL;
    rec->r.global = NULL;
    return rec;
}

/* A span the bind gave up on declares names it could not resolve: until the
 * block closes none of them may be tied to an outer declaration. */
void ast_bind_barrier(const struct AstNode *decl)
{
    struct AstBoundDecl *rec = (struct AstBoundDecl *)calloc(1, sizeof(*rec));

    if (rec == NULL)
        fatal("out of memory binding declarations");
    rec->all = s_all;
    s_all = rec;
    rec->barrier = 1;
    rec->barrier_decl = decl;
    bind_overlay_push(rec);
}

/* The span bound at overlay index pre onward declares what a barrier there
 * used to hide: the barrier goes below its records, and they keep answering
 * as the barrier did to what asks about the nesting rather than for an id. */
void ast_bind_span_commit(int pre, const struct AstNode *decl)
{
    int i;

    ast_bind_barrier(decl);
    for (i = s_overlay_n - 1; i > pre; --i) {
        struct AstBoundDecl *rec = s_overlay[i - 1];

        s_overlay[i - 1] = s_overlay[i];
        s_overlay[i] = rec;
    }
    for (i = pre + 1; i < s_overlay_n; ++i)
        s_overlay[i]->legacy_barrier = 1;
}

/* The records stay on the function's lists, as those of any span the bind
 * gave up on, but nothing looks them up. */
void ast_bind_span_abandon(int pre, const struct AstNode *decl)
{
    ast_bind_scope_release(pre);
    ast_bind_barrier(decl);
}

unsigned long ast_bind_tables_digest(void)
{
    unsigned long h = 1469598103UL;
    const unsigned char *p;
    size_t i;
    size_t n;

    p = (const unsigned char *)struct_defs;
    n = (size_t)nstruct_defs * sizeof(struct_defs[0]);
    for (i = 0; i < n; ++i)
        h = (h ^ p[i]) * 16777619UL;
    p = (const unsigned char *)field_defs;
    n = (size_t)nfield_defs * sizeof(field_defs[0]);
    for (i = 0; i < n; ++i)
        h = (h ^ p[i]) * 16777619UL;
    p = (const unsigned char *)enum_const_names;
    n = (size_t)nenum_consts * sizeof(enum_const_names[0]);
    for (i = 0; i < n; ++i)
        h = (h ^ p[i]) * 16777619UL;
    p = (const unsigned char *)enum_const_values;
    n = (size_t)nenum_consts * sizeof(enum_const_values[0]);
    for (i = 0; i < n; ++i)
        h = (h ^ p[i]) * 16777619UL;
    h = (h ^ (unsigned long)nstruct_defs) * 16777619UL;
    h = (h ^ (unsigned long)nfield_defs) * 16777619UL;
    h = (h ^ (unsigned long)nenum_consts) * 16777619UL;
    h = (h ^ (unsigned long)g_anon_struct_counter) * 16777619UL;
    return h;
}

/* ---- replay: publish and audit ------------------------------------------ */

void ast_bind_replay_enter(struct AstBindCursor *save, const struct AstBoundDecl *head,
                           int state, int line)
{
    if (scan_mode || s_busy)
        bind_internal_error("replay cursor opened by a scan, probe or bind pass");
    *save = s_cursor;
    s_last_published = NULL;
    s_cursor.next = head;
    s_cursor.state = state;
    s_cursor.line = line;
    s_cursor.index = 0;
    s_cursor.active = 1;
}

void ast_bind_replay_leave(const struct AstBindCursor *save)
{
    s_cursor = *save;
    s_last_published = NULL;
}

/* A published record's fields stay what the first install gave them. */
static int publish_same(const struct AstBoundDecl *rec, const char *name, const struct Sym *s)
{
    return strcmp(rec->internal_name, name) == 0 &&
           (s == NULL || (rec->offset == s->offset && rec->installed_type == s->type));
}

/* Fills the record with what the real install of the declarator produced. The
 * cursor only exists inside a non-scan replay of the span, so a gate probe,
 * a frame-sizing scan or a speculative build cannot reach this. */
static void bind_publish(struct AstBoundDecl *rec, const struct LocalDeclResult *live,
                         const struct Sym *s)
{
    const char *name = s != NULL ? s->name : live->name;

    if (scan_mode || s_busy || !s_cursor.active)
        bind_internal_error("publish outside a real replay");
    if (ast_bind_decl(rec->decl_id) != rec)
        bind_internal_error("publish of a declaration id that is not live");
    if (rec->published) {
        bind_stat("S2c2.double_publish");
        if (!publish_same(rec, name, s))
            bind_internal_error("a declaration id published twice with different data");
        return;
    }
    snprintf(rec->internal_name, sizeof(rec->internal_name), "%s", name);
    if (s != NULL) {
        rec->offset = s->offset;
        rec->installed_type = s->type;
    } else {
        rec->installed_type = live->type;
    }
    rec->published = 1;
    s_last_published = rec;
    if (rec->is_static && rec->visible && !rec->for_init && !bind_static_name_fits(rec))
        bind_stat("S2e7.static_name_long");
    bind_stat("S2c2.published");
    mir_publish_decl(rec->decl_id, rec->r.source_name, rec->internal_name,
                     rec->for_init, bind_id_eligible(rec) ? bind_id_kind(rec) : 0,
                     rec->is_static);
}

static void audit_fail(const char *source, const char *field, long bound, long live)
{
    char msg[256];

    snprintf(msg, sizeof(msg),
             "bind audit: line %d declarator %d '%s': %s bound=%ld live=%ld",
             s_cursor.line, s_cursor.index - 1, source, field, bound, live);
    fatal(msg);
}

#define AUDIT_EQ(a, b, field) \
    do { if ((a)->field != (b)->field) audit_fail(src, #field, (long)(a)->field, (long)(b)->field); } while (0)

/* The id of a struct tag names an entry of the table as one pass saw it, and
 * every pass files its own entry for a tag it is the first to name or define
 * (a definition in an expression, an anonymous aggregate): the build's span
 * capture, the bind, the frame-sizing scan and the replay each got a different
 * id, and a different generated name, for the same tag. Two struct types are
 * therefore the same when they differ only in the struct id and the tags
 * behind the ids agree without looking at either id: the same kind, and
 * either both anonymous with the same layout, or the same name and either one
 * incomplete (the replay does not keep a tag defined inside an expression, so
 * a later mention may be incomplete live and complete bound, or the reverse
 * for a definition that follows the mention) or both with the same layout. */
static int types_match(int a, const struct BindTagSnap *snap, int b)
{
    const struct BindTag *ea;
    const struct StructDef *eb;
    int sa, sb, anon_a, anon_b;

    if (!(a & TYPE_STRUCT) || !(b & TYPE_STRUCT))
        return a == b;
    if (((a ^ b) & ~0xFF00) != 0)
        return 0;
    sa = type_struct_id(a);
    sb = type_struct_id(b);
    if (sa <= 0 || sb <= 0 || sa > snap->n || sb > nstruct_defs)
        return sa == sb;
    ea = &snap->e[sa - 1];
    eb = &struct_defs[sb - 1];
    if (ea->is_union != eb->is_union)
        return 0;
    anon_a = tag_is_anonymous(ea->name);
    anon_b = tag_is_anonymous(eb->name);
    if (anon_a != anon_b)
        return 0;
    if (!anon_a && strcmp(ea->name, eb->name) != 0)
        return 0;
    if (!anon_a && (!ea->is_complete || !eb->is_complete))
        return 1;
    return ea->sig == struct_sig(sb, BIND_SIG_DEPTH);
}

#define AUDIT_TYPE(a, b, field, snap) \
    do { if (!types_match((a)->field, snap, (b)->field)) \
        audit_fail(src, #field, (long)(a)->field, (long)(b)->field); } while (0)

static void audit_result(const struct LocalDeclResult *a, const struct LocalDeclResult *b,
                         const struct BindTagSnap *snap)
{
    const char *src = b->source_name;
    int i;

    if (strcmp(a->source_name, b->source_name) != 0)
        audit_fail(src, "source_name", 0, 0);
    AUDIT_TYPE(a, b, type, snap);
    AUDIT_EQ(a, b, direct_funcptr);
    AUDIT_EQ(a, b, arrlen);
    AUDIT_EQ(a, b, total_elems);
    AUDIT_EQ(a, b, bytes);
    AUDIT_EQ(a, b, narrowed_as_counter);
    AUDIT_EQ(a, b, narrow_kind);
    AUDIT_EQ(a, b, is_const_folded);
    if (a->is_const_folded)
        AUDIT_EQ(a, b, const_value);
    AUDIT_EQ(a, b, pruned);
    AUDIT_EQ(a, b, elem_stride);
    AUDIT_EQ(a, b, dim_count);
    for (i = 0; i < a->dim_count && i < MAX_ARRAY_DIMS; ++i)
        if (a->dims[i] != b->dims[i])
            audit_fail(src, "dims", a->dims[i], b->dims[i]);
    AUDIT_EQ(a, b, ptr_dim_count);
    AUDIT_EQ(a, b, ptr_elem_size);
    for (i = 0; i < a->ptr_dim_count && i < MAX_ARRAY_DIMS; ++i)
        if (a->ptr_dims[i] != b->ptr_dims[i])
            audit_fail(src, "ptr_dims", a->ptr_dims[i], b->ptr_dims[i]);
    AUDIT_EQ(a, b, vla_pending);
    AUDIT_EQ(a, b, is_extern);
    AUDIT_EQ(a, b, is_register);
    AUDIT_EQ(a, b, is_volatile);
    AUDIT_EQ(a, b, pointee_is_volatile);
    AUDIT_EQ(a, b, pointee_volatile_mask);
    AUDIT_TYPE(&a->funcptr, &b->funcptr, direct_return_type, snap);
    AUDIT_EQ(&a->funcptr, &b->funcptr, direct_has_proto);
    AUDIT_EQ(&a->funcptr, &b->funcptr, direct_nargs);
    AUDIT_EQ(&a->funcptr, &b->funcptr, direct_variadic);
    for (i = 0; i < a->funcptr.direct_nargs && i < MAX_PROTO_PARAMS; ++i)
        if (!types_match(a->funcptr.direct_types[i], snap, b->funcptr.direct_types[i]))
            audit_fail(src, "funcptr.direct_types", a->funcptr.direct_types[i],
                       b->funcptr.direct_types[i]);
    AUDIT_EQ(&a->funcptr, &b->funcptr, typedef_has_proto);
    AUDIT_TYPE(&a->funcptr, &b->funcptr, typedef_return_type, snap);
    AUDIT_EQ(&a->funcptr, &b->funcptr, typedef_nargs);
    AUDIT_EQ(&a->funcptr, &b->funcptr, typedef_variadic);
    for (i = 0; i < a->funcptr.typedef_nargs && i < MAX_PROTO_PARAMS; ++i)
        if (!types_match(a->funcptr.typedef_types[i], snap, b->funcptr.typedef_types[i]))
            audit_fail(src, "funcptr.typedef_types", a->funcptr.typedef_types[i],
                       b->funcptr.typedef_types[i]);
}

/* What a build-time lookup returns against what the install produced. The
 * storage class is compared as local or not: an extern alias reads the global
 * table, which the replay may have grown. */
static void audit_symbol(const struct Sym *a, const struct Sym *b, const char *src,
                         const struct BindTagSnap *snap)
{
    int i;

    if ((a->storage == SC_LOCAL) != (b->storage == SC_LOCAL))
        audit_fail(src, "storage", a->storage, b->storage);
    AUDIT_TYPE(a, b, type, snap);
    AUDIT_EQ(a, b, size);
    AUDIT_EQ(a, b, is_const_value);
    if (a->is_const_value) {
        AUDIT_EQ(a, b, const_value);
        return;
    }
    AUDIT_EQ(a, b, is_array);
    AUDIT_EQ(a, b, array_len);
    AUDIT_EQ(a, b, elem_size);
    AUDIT_EQ(a, b, dim_count);
    for (i = 0; i < a->dim_count && i < MAX_ARRAY_DIMS; ++i)
        if (a->dims[i] != b->dims[i])
            audit_fail(src, "sym.dims", a->dims[i], b->dims[i]);
    AUDIT_EQ(a, b, is_vla);
    AUDIT_EQ(a, b, is_volatile);
    AUDIT_EQ(a, b, pointee_is_volatile);
    AUDIT_EQ(a, b, pointee_volatile_mask);
    AUDIT_EQ(a, b, is_register);
    AUDIT_EQ(a, b, is_narrowed_for_counter);
    AUDIT_EQ(a, b, is_funcptr);
}

/* The record and the replay disagree about the shape of the span: a bind
 * driver or replay loop bug, never a property of the source. */
static void replay_mismatch(const struct LocalDeclResult *live, const char *what)
{
    char shape[200];

    snprintf(shape, sizeof(shape), "line %d declarator %d '%s': %s", s_cursor.line,
             s_cursor.index - 1, live->source_name, what);
    bind_internal_error(shape);
}

void ast_bind_publish(const struct LocalDeclResult *live, const struct Sym *s,
                      enum DeclResolveStatus status, int is_static)
{
    struct AstBoundDecl *rec;
    int audit = ast_bind_audit_enabled();

    if (!s_cursor.active) {
        if (is_static && !scan_mode)
            bind_stat("S2e7.static_live");
        return;
    }
    if (scan_mode)
        bind_internal_error("declarator installed by a scan or probe inside a real replay");
    s_last_published = NULL;
    s_cursor.index++;
    if (s_cursor.state == 0) {
        if (audit)
            bind_stat("S2c1.audit_unbound");
        if (is_static)
            bind_stat("S2e7.static_replay_unbound");
        return;
    }
    if (s_cursor.state != 1 || errors > 0) {
        if (audit)
            bind_stat("S2c1.audit_skipped");
        if (is_static)
            bind_stat("S2e7.static_replay_unbound");
        return;
    }
    rec = (struct AstBoundDecl *)s_cursor.next;
    if (rec == NULL)
        replay_mismatch(live, "no bound declarator left");
    s_cursor.next = rec->next;
    if (status == DECL_RESOLVE_FUNCTION) {
        if (rec->is_object)
            replay_mismatch(live, "a function declarator bound as an object");
        if (audit)
            bind_stat("S2c1.audit_functions");
        return;
    }
    if (rec->declarator != s_cursor.index - 1)
        replay_mismatch(live, "declarator index differs from the bound record");
    if (!rec->is_object)
        replay_mismatch(live, "an object declarator bound as a function");
    if (rec->is_static != is_static)
        replay_mismatch(live, "storage class differs from the bound record");
    if (live->existing != NULL) {
        if (audit)
            bind_stat("S2c1.audit_skipped");
        if (is_static)
            bind_stat("S2e7.static_publish_skipped");
        return;
    }
    bind_publish(rec, live, s);
    if (!audit)
        return;
    audit_result(&rec->r, live, rec->tags);
    if (s != NULL)
        audit_symbol(&rec->view, s, live->source_name, rec->tags);
    bind_stat("S2c1.audit_decls");
}
