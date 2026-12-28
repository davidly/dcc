/**
 * @file dcc_symbols.c
 * @brief Owns symbol lookup, scopes, linkage bookkeeping, and symbol access.
 *
 * @par Role
 * Allocates globals, locals, parameters, temporaries, and strings; manages
 * block and for-init renames plus VLA scope/fixup state; tracks deferred
 * EXTRNs; and supplies symbol-layout predicates plus sizeof/offsetof parsing.
 *
 * @par Key entry points
 * find_sym(), add_global(), add_local_alloc(), enter_scope(), leave_scope(),
 * record_extern_reference() and sizeof_parse_primary_type().
 *
 * @par Boundary
 * dcc_state.c stores shared tables, dcc_asmname.c maps target spellings, and
 * dcc_types.c owns type construction. VLA scope helpers record MIR metadata,
 * not instructions; MIR alone emits production function bodies.
 */

#include "dcc.h"
#include "dcc_mir.h"

static int block_scope_ids[MAX_SCOPE_DEPTH];
static int block_scope_rename_counts[MAX_SCOPE_DEPTH];
static int block_typedef_bases[MAX_SCOPE_DEPTH];
static int block_enum_bases[MAX_SCOPE_DEPTH];
static int block_enum_scope_bases[MAX_SCOPE_DEPTH];

/*
 * Rename tables grow on demand.  Every name is allocated on its own, so a
 * pointer handed out by enter_*_rename or resolve_local_rename stays valid
 * while the tables grow; slots are reused, never freed, within the compile.
 */
#define RENAME_NAME_SIZE 64

struct RenameNameTable {
    char **names;
    int capacity;
};

struct ForScopeRenames {
    int count;
    struct RenameNameTable from;
    struct RenameNameTable to;
};

static struct RenameNameTable block_rename_names[MAX_SCOPE_DEPTH];
static struct RenameNameTable static_rename_names[MAX_SCOPE_DEPTH];
static struct RenameNameTable forren_from_names;
static struct RenameNameTable forren_to_names;
static struct ForScopeRenames *for_scope_renames;
static int for_scope_capacity;

static char *rename_name_slot(struct RenameNameTable *table, int index)
{
    if (index >= table->capacity) {
        int capacity = table->capacity > 0 ? table->capacity : 16;
        char **grown;

        while (capacity <= index)
            capacity *= 2;
        grown = (char **)realloc(table->names, (size_t)capacity * sizeof(*grown));
        if (grown == NULL)
            fatal("out of memory growing the rename tables");
        memset(grown + table->capacity, 0,
               (size_t)(capacity - table->capacity) * sizeof(*grown));
        table->names = grown;
        table->capacity = capacity;
    }
    if (table->names[index] == NULL) {
        table->names[index] = (char *)calloc(1, RENAME_NAME_SIZE);
        if (table->names[index] == NULL)
            fatal("out of memory growing the rename tables");
    }
    return table->names[index];
}

static struct ForScopeRenames *for_scope_entry(int for_seq)
{
    if (for_seq < 0)
        fatal("bad for-init scope");
    if (for_seq >= for_scope_capacity) {
        int capacity = for_scope_capacity > 0 ? for_scope_capacity : 64;
        struct ForScopeRenames *grown;

        while (capacity <= for_seq)
            capacity *= 2;
        grown = (struct ForScopeRenames *)realloc(
            for_scope_renames, (size_t)capacity * sizeof(*grown));
        if (grown == NULL)
            fatal("out of memory growing the for-init rename table");
        memset(grown + for_scope_capacity, 0,
               (size_t)(capacity - for_scope_capacity) * sizeof(*grown));
        for_scope_renames = grown;
        for_scope_capacity = capacity;
    }
    return &for_scope_renames[for_seq];
}

void for_scope_rename_reset(int for_seq)
{
    for_scope_entry(for_seq)->count = 0;
}

int for_scope_rename_count(int for_seq)
{
    return for_scope_entry(for_seq)->count;
}

const char *for_active_rename_target(int index)
{
    return forren_to_names.names[index];
}

/*
 * C99 for-init renames.  While code generation (or the frame-sizing scan) is
 * inside a for-loop with init declarations, each declared source name is mapped
 * to a unique internal local name.  That gives the variable real C99 loop
 * scope even though dcc's local symbol table is otherwise function-flat.
 * resolve_local_rename applies the innermost active mapping; it is idempotent
 * because the mapped-to names contain '#', which never appears in a source
 * identifier and so never matches a "from" entry.
 */
const char *resolve_local_rename(const char *name)
{
    int k;
    for (k = g_func_pass.forren_n - 1; k >= 0; --k) {
        if (!strcmp(forren_from_names.names[k], name))
            return forren_to_names.names[k];
    }
    return name;
}

void make_for_rename_name(char *dst, int dstsz, const char *from, int for_seq, int rename_index)
{
    char suffix[24];
    int from_len;
    int suffix_len;

    sprintf(suffix, "#%d#%d", for_seq, rename_index);
    suffix_len = (int)strlen(suffix);
    if (dstsz <= suffix_len + 1)
        fatal("for-init rename buffer too small");

    from_len = (int)strlen(from);
    if (from_len > dstsz - suffix_len - 1)
        from_len = dstsz - suffix_len - 1;

    memcpy(dst, from, from_len);
    strcpy(dst + from_len, suffix);
}

void add_for_scope_rename(int for_seq, const char *from)
{
    struct ForScopeRenames *scope = for_scope_entry(for_seq);
    int n = scope->count;
    char *from_slot = rename_name_slot(&scope->from, n);
    char *to_slot = rename_name_slot(&scope->to, n);

    strncpy(from_slot, from, RENAME_NAME_SIZE - 1);
    from_slot[RENAME_NAME_SIZE - 1] = 0;
    make_for_rename_name(to_slot, RENAME_NAME_SIZE, from_slot, for_seq, n);
    scope->count = n + 1;
}

const char *enter_for_decl_rename(const char *name)
{
    struct ForScopeRenames *scope;
    int n;

    if (g_func_pass.for_decl_seq < 0)
        fatal("bad for-init scope");

    n = g_func_pass.for_decl_rename_index;
    if (g_func_pass.for_decl_recording) {
        add_for_scope_rename(g_func_pass.for_decl_seq, name);
    } else if (n >= for_scope_rename_count(g_func_pass.for_decl_seq)) {
        fatal("for-init scope mismatch");
    }

    scope = for_scope_entry(g_func_pass.for_decl_seq);
    push_for_rename(scope->from.names[n], scope->to.names[n]);
    g_func_pass.for_decl_rename_index = n + 1;
    return scope->to.names[n];
}

/* Per-function record of the earliest source position at which the generation
 * pass bound an identifier of the body to a file-scope symbol. A later
 * function-body local of the same name starts a new scope; the uses before its
 * declarator stay with the file-scope symbol. The position matters: lookahead
 * probes of an earlier declaration build later statements before the later
 * local exists, so they bind the name to the file-scope symbol without being
 * uses that precede the declarator. */
static unsigned g_outer_use_epoch;
static long g_outer_use_body_start;

void note_outer_use_begin_function(long body_start)
{
    ++g_outer_use_epoch;
    g_outer_use_body_start = body_start;
}

void note_outer_use(struct Sym *symbol, long pos)
{
    if (symbol < globals || symbol >= globals + nglobals ||
        pos < g_outer_use_body_start)
        return;
    if (symbol->outer_use_epoch != g_outer_use_epoch ||
        pos < symbol->outer_use_pos) {
        symbol->outer_use_epoch = g_outer_use_epoch;
        symbol->outer_use_pos = pos;
    }
}

/* The declarator being parsed has just consumed its name, so the current
 * token starts after the name and after every use that precedes it. */
static int outer_use_before_decl(const char *name)
{
    const struct Sym *global = find_global(name);

    return global != NULL && global->outer_use_epoch == g_outer_use_epoch &&
           global->outer_use_pos < g_lex.tok_start_pos;
}

/* Name of a block-scope local renamed to leave the outer symbol alone:
 * name#b<block>#<ordinal>. A name too long for the buffer loses stem
 * characters, not suffix characters, so renames never collapse to one name or
 * to the outer spelling. */
static void make_block_rename_name(char *dst, int dstsz, const char *name,
                                   int block_id, int ordinal)
{
    char suffix[40];
    int suffix_len;
    int stem_len = (int)strlen(name);

    suffix_len = sprintf(suffix, "#b%d#%d", block_id, ordinal);
    if (stem_len > dstsz - suffix_len - 1)
        stem_len = dstsz - suffix_len - 1;
    memcpy(dst, name, stem_len);
    strcpy(dst + stem_len, suffix);
}

const char *enter_block_decl_rename(const char *name)
{
    char *renamed;
    int depth;
    int ordinal;

    if (g_func_pass.scope_depth < 1 || find_local_decl(name) != NULL)
        return name;
    /* A function-body local keeps its spelling unless a use of the name for a
     * file-scope symbol precedes its declarator: its scope starts after the
     * declarator, and the earlier uses must not be keyed to the local. */
    if (g_func_pass.scope_depth == 1 && !outer_use_before_decl(name))
        return name;
    depth = g_func_pass.scope_depth - 1;
    ordinal = block_scope_rename_counts[depth];
    renamed = rename_name_slot(&block_rename_names[depth], ordinal);
    /* A nested name of at most 61 characters keeps its plain spelling even
     * when the block id and ordinal are cut at the end of the buffer: the
     * inliner's global-binding checks (tinlcap5, tinlcap6) are written
     * against it. A longer name would lose "#b" and so turn into the spelling
     * of its outer symbol; it, and every function-body rename, keeps its
     * suffix instead. */
    if (depth > 0 && (int)strlen(name) + 2 <= RENAME_NAME_SIZE - 1)
        snprintf(renamed, RENAME_NAME_SIZE, "%s#b%d#%d", name,
                 block_scope_ids[depth], ordinal);
    else
        make_block_rename_name(renamed, RENAME_NAME_SIZE, name,
                               block_scope_ids[depth], ordinal);
    push_for_rename(name, renamed);
    block_scope_rename_counts[depth] = ordinal + 1;
    return renamed;
}

const char *enter_static_local_rename(const char *name,
                                      const char *backing_name)
{
    char *renamed;
    int depth;
    int ordinal;

    if (g_func_pass.scope_depth <= 0)
        return name;
    depth = g_func_pass.scope_depth - 1;
    ordinal = block_scope_rename_counts[depth];
    renamed = rename_name_slot(&static_rename_names[depth], ordinal);
    snprintf(renamed, RENAME_NAME_SIZE, "%s#%s", name, backing_name);
    push_for_rename(name, renamed);
    block_scope_rename_counts[depth] = ordinal + 1;
    return renamed;
}

void push_for_rename(const char *from, const char *to)
{
    char *from_slot = rename_name_slot(&forren_from_names, g_func_pass.forren_n);
    char *to_slot = rename_name_slot(&forren_to_names, g_func_pass.forren_n);

    strncpy(from_slot, from, RENAME_NAME_SIZE - 1);
    from_slot[RENAME_NAME_SIZE - 1] = 0;
    strncpy(to_slot, to, RENAME_NAME_SIZE - 1);
    to_slot[RENAME_NAME_SIZE - 1] = 0;
    g_func_pass.forren_n++;
}

void pop_for_rename(void)
{
    if (g_func_pass.forren_n > 0)
        g_func_pass.forren_n--;
}

const char *sym_asm_name(struct Sym *s)
{
    if (s && s->link_name[0])
        return s->link_name;
    return s ? s->name : "";
}

void debug_symbol_name(const struct Sym *s, char *name, size_t name_size)
{
    const char *internal = s ? s->name : "";
    const char *suffix = strchr(internal, '#');
    size_t length = suffix ? (size_t)(suffix - internal) : strlen(internal);

    if (s && s->debug_name) {
        internal = s->debug_name;
        length = strlen(internal);
    }
    if (name_size == 0)
        return;
    if (length >= name_size)
        length = name_size - 1;
    memcpy(name, internal, length);
    name[length] = 0;
}

/* A rename that cut stem characters (make_block_rename_name) leaves the debug
 * name, the internal name up to the first '#', shorter than the source name.
 * Keep the exact spelling for those locals; every other symbol keeps the cut. */
void sym_note_debug_name(struct Sym *s, const char *source_name)
{
    const char *hash = strchr(s->name, '#');
    size_t stem = hash ? (size_t)(hash - s->name) : strlen(s->name);
    size_t length = strlen(source_name);
    char *copy;

    if (s->debug_name != NULL ||
        (stem == length && memcmp(s->name, source_name, length) == 0))
        return;
    copy = (char *)malloc(length + 1);
    if (copy == NULL)
        fatal("out of memory");
    memcpy(copy, source_name, length + 1);
    s->debug_name = copy;
}

/*
 * General lexical block scope.  The frame-sizing scan and codegen both bracket
 * every { } block with enter_scope/leave_scope, and both build the locals[]
 * table the same way: a block's locals are truncated away when it closes.
 * Storage (local_size) is monotonic, so a block-local still gets a distinct
 * frame slot and the reserved frame is the sum over all scopes; because codegen
 * rebuilds the table exactly as the scan did, the two passes assign identical
 * offsets and resolve names identically.
 */
void enter_scope(void)
{
    if (g_func_pass.scope_depth >= MAX_SCOPE_DEPTH)
        fatal("too many nested block scopes");
    block_scope_ids[g_func_pass.scope_depth] = g_func_pass.block_seq++;
    block_scope_rename_counts[g_func_pass.scope_depth] = 0;
    block_typedef_bases[g_func_pass.scope_depth] = enter_typedef_scope();
    /* Enum constants are block-scoped; a block's references were folded to
     * their values when its AST was built. */
    block_enum_bases[g_func_pass.scope_depth] = nenum_consts;
    block_enum_scope_bases[g_func_pass.scope_depth] = enum_scope_base;
    enum_scope_base = nenum_consts;
    g_scope_watermark[g_func_pass.scope_depth++] = g_frame.nlocals;
    /* A freshly opened scope has no VLA save slot yet. */
    if (g_func_pass.scope_depth < MAX_SCOPE_DEPTH)
        g_vla_scope_off[g_func_pass.scope_depth] = 0;
}

/*
 * Ensure the current block scope has a hidden slot in which to save SP before
 * its first VLA is allocated, so the scope's VLAs can be reclaimed when it
 * exits.  Called by BOTH the frame-sizing scan and codegen at the first VLA in
 * a scope, so the two passes reserve the identical slot (local_size is
 * monotonic).  Returns the slot's frame offset, or 0 if the scope already has
 * one / on overflow.
 */
int vla_scope_ensure_save_slot(void)
{
    struct Sym *s;

    if (g_func_pass.scope_depth < 0 || g_func_pass.scope_depth >= MAX_SCOPE_DEPTH)
        return 0;
    if (g_vla_scope_off[g_func_pass.scope_depth] != 0)
        return 0;                       /* already allocated for this scope */
    s = add_local_alloc("#vlasp", TYPE_INT, 2);
    g_vla_scope_off[g_func_pass.scope_depth] = s->offset;
    /* MIR allocation and epilogues must account for dynamic stack storage. */
    current_function_has_vla = 1;
    return s->offset;
}

int vla_active_scope_depth(void)
{
    int d;
    for (d = 1; d <= g_func_pass.scope_depth && d < MAX_SCOPE_DEPTH; ++d)
        if (g_vla_scope_off[d] != 0)
            return d;
    return 0;
}

/* Record the scope's SP save for MIR lowering; sizing passes only reserve it. */
void capture_vla_save_sp(int off)
{
    mir_capture_vla_save(off);
}

/* Record reclamation of the scope's VLAs without emitting instructions. */
void capture_vla_restore_sp(int off)
{
    mir_capture_vla_restore(off);
}

/*
 * Reclaim VLAs when leaving a loop/switch via break or continue.  Restore SP to
 * the outermost active VLA save slot among the scopes being exited (depths
 * greater than floor_depth); restoring an outer slot reclaims every inner
 * scope's VLAs, so only one restore is needed.  Emits nothing when no VLA was
 * declared inside the loop.
 */
void capture_vla_restore_for_flow(int floor_depth)
{
    int d;
    for (d = floor_depth + 1; d <= g_func_pass.scope_depth && d < MAX_SCOPE_DEPTH; ++d) {
        if (g_vla_scope_off[d] != 0) {
            capture_vla_restore_sp(g_vla_scope_off[d]);
            return;
        }
    }
}

/*
 * Snapshot a forward goto's active VLA scopes for target validation and MIR
 * reclamation. Reserve the established metadata label ID even during sizing
 * passes so removing instruction emission does not renumber later labels.
 */
int vla_record_fwd_goto(int label_index, int line)
{
    struct VlaFwdGoto *g;
    int fixup;
    int d, i, same;

    /* Another goto to this label with the identical active-VLA snapshot
     * shares its metadata label (a fresh one is not consumed), but still has
     * its own entry because each goto owns a MIR restore point. */
    fixup = -1;
    for (i = 0; i < g_vla_fwd_ngoto && fixup < 0; ++i) {
        g = &g_vla_fwd_gotos[i];
        if (g->label_index != label_index || g->snap_depth != g_func_pass.scope_depth)
            continue;
        same = 1;
        for (d = 0; d < MAX_SCOPE_DEPTH; ++d) {
            int off = (d <= g_func_pass.scope_depth) ? g_vla_scope_off[d] : 0;
            if (g->snap_off[d] != off) { same = 0; break; }
        }
        if (same)
            fixup = g->fixup_id;
    }
    if (fixup < 0)
        fixup = new_label();
    if (g_vla_fwd_ngoto >= MAX_VLA_FWD_GOTOS) {
        if (asm_suppress_depth == 0)
            fatal("too many forward gotos out of variable-length array scopes");
        return fixup;
    }
    g = &g_vla_fwd_gotos[g_vla_fwd_ngoto++];
    g->label_index = label_index;
    g->fixup_id = fixup;
    g->line = line;
    g->mir_point = mir_flow_replay_point();
    g->snap_depth = g_func_pass.scope_depth;
    for (d = 0; d < MAX_SCOPE_DEPTH; ++d)
        g->snap_off[d] = (d <= g_func_pass.scope_depth) ? g_vla_scope_off[d] : 0;
    return fixup;
}

/* Is frame-slot offset `off` one of the VLA scopes currently active (i.e. an
 * enclosing scope of the point being emitted)?  Offsets are monotonic and never
 * reused, so a matching offset means the very same scope instance. */
static int vla_off_active_now(int off)
{
    int d;
    if (off == 0)
        return 0;
    for (d = 1; d <= g_func_pass.scope_depth && d < MAX_SCOPE_DEPTH; ++d)
        if (g_vla_scope_off[d] == off)
            return 1;
    return 0;
}

static int vla_off_in_label_scope(int label_index, int off)
{
    int d;
    if (off == 0)
        return 0;
    for (d = 1; d <= ulabel_vla_snap_depth[label_index] && d < MAX_SCOPE_DEPTH; ++d)
        if (ulabel_vla_snap_off[label_index][d] == off)
            return 1;
    return 0;
}

void vla_snapshot_user_label(int label_index)
{
    int d;
    if (label_index < 0 || label_index >= MAX_USER_LABELS)
        return;
    ulabel_vla_snap_depth[label_index] = g_func_pass.scope_depth;
    for (d = 0; d < MAX_SCOPE_DEPTH; ++d)
        ulabel_vla_snap_off[label_index][d] = (d <= g_func_pass.scope_depth) ? g_vla_scope_off[d] : 0;
}

int vla_jump_enters_label_scope(int label_index)
{
    int d;
    if (label_index < 0 || label_index >= MAX_USER_LABELS)
        return 0;
    for (d = 1; d <= ulabel_vla_snap_depth[label_index] && d < MAX_SCOPE_DEPTH; ++d) {
        int off = ulabel_vla_snap_off[label_index][d];
        if (off != 0 && !vla_off_active_now(off))
            return 1;
    }
    return 0;
}

void capture_vla_restore_to_label_scope(int label_index)
{
    int d;
    if (label_index < 0 || label_index >= MAX_USER_LABELS)
        return;
    for (d = 1; d <= g_func_pass.scope_depth && d < MAX_SCOPE_DEPTH; ++d) {
        int off = g_vla_scope_off[d];
        if (off != 0 && !vla_off_in_label_scope(label_index, off)) {
            capture_vla_restore_sp(off);
            return;
        }
    }
}

/*
 * Resolve forward-goto scope snapshots at their target. Reject jumps into VLA
 * scopes and record restoration of the scopes being left through MIR replay.
 * Sizing/metadata passes validate the same constraints without emitting code.
 */
void vla_resolve_fwd_gotos(int label_index)
{
    int i, d, k;
    int any;
    int bad;

    any = 0;
    for (i = 0; i < g_vla_fwd_ngoto; ++i)
        if (g_vla_fwd_gotos[i].label_index == label_index) { any = 1; break; }
    if (!any)
        return;

    for (i = 0; i < g_vla_fwd_ngoto; ++i) {
        struct VlaFwdGoto *g = &g_vla_fwd_gotos[i];
        if (g->label_index != label_index)
            continue;

        /* Jump-into check: each VLA scope active at the label must be one that
         * was also active at the goto (same frame slot). */
        bad = 0;
        for (d = 1; d <= g_func_pass.scope_depth && d < MAX_SCOPE_DEPTH; ++d) {
            int off = g_vla_scope_off[d];
            int seen = 0;
            if (off == 0)
                continue;
            for (k = 1; k <= g->snap_depth && k < MAX_SCOPE_DEPTH; ++k)
                if (g->snap_off[k] == off) { seen = 1; break; }
            if (!seen) {
                dcc_error_at(g_lex.tok.file[0] ? g_lex.tok.file :
                                 (input_name ? input_name : "<input>"),
                             g->line, -1,
                             "goto into a variable-length array scope is not supported",
                             NULL);
                bad = 1;
                break;
            }
        }
        if (bad)
            continue;

        /* Reclaim the goto's inner VLA scopes the label is not within: restore
         * the outermost such slot (which reclaims it and every deeper scope). */
        for (k = 1; k <= g->snap_depth && k < MAX_SCOPE_DEPTH; ++k) {
            int off = g->snap_off[k];
            if (off != 0 && !vla_off_active_now(off)) {
                mir_capture_vla_restore_at(g->mir_point, off);
                break;
            }
        }
    }
}

void leave_scope(void)
{
    int first;
    int i;
    if (g_func_pass.scope_depth <= 0)
        return;
    for (i = nstruct_defs - 1; i >= 0; --i) {
        if (struct_defs[i].scope_depth == g_func_pass.scope_depth)
            struct_defs[i].scope_depth = -1;
    }
    /* Block-local names leave scope.  local_size is intentionally left alone:
     * storage is monotonic (slots are never reused), so the frame size still
     * equals the sum over every scope. */
    --g_func_pass.scope_depth;
    leave_typedef_scope(block_typedef_bases[g_func_pass.scope_depth]);
    nenum_consts = block_enum_bases[g_func_pass.scope_depth];
    enum_scope_base = block_enum_scope_bases[g_func_pass.scope_depth];
    while (block_scope_rename_counts[g_func_pass.scope_depth] > 0) {
        pop_for_rename();
        --block_scope_rename_counts[g_func_pass.scope_depth];
    }
    first = g_scope_watermark[g_func_pass.scope_depth];
    for (i = first; i < g_frame.nlocals; ++i)
        emit_debug_variable_end(&locals[i]);
    g_frame.nlocals = first;
}

/* Lookup used while DECLARING a local: only the innermost open block is
 * considered, and for-init renames are ignored.  This lets an inner block (or a
 * for body) declare a name that shadows an outer local, a parameter, or an
 * active for-init loop variable instead of binding to it. */
struct Sym *find_local_decl(const char *name)
{
    int i, base;
    base = g_func_pass.scope_depth > 0 ? g_scope_watermark[g_func_pass.scope_depth - 1] : 0;
    for (i = g_frame.nlocals - 1; i >= base; --i)
        if (!strcmp(locals[i].name, name)) return &locals[i];
    return NULL;
}

struct Sym *find_local(const char *name)
{
    int i;
    const char *rn;
    int plain_idx;
    int ren_idx;

    if (g_bind_overlay_on) {
        struct Sym *bound = ast_bind_overlay_find(name);

        if (bound != NULL)
            return bound;
    }

    /* Two backward searches over the in-scope locals (nlocals is truncated on
     * block exit, so out-of-scope names are excluded): one for the original
     * spelling (block locals and ordinary locals) and one for an active
     * for-init rename (the loop variable lives under a unique internal name).
     * The higher index wins because declaration order equals scope depth, so
     * the innermost binding is selected.  This makes a for-init variable shadow
     * an outer same-named local, and an inner block redeclaration shadow the
     * for-init variable, both correctly. */
    plain_idx = -1;
    for (i = g_frame.nlocals - 1; i >= 0; --i)
        if (!strcmp(locals[i].name, name)) { plain_idx = i; break; }

    ren_idx = -1;
    rn = resolve_local_rename(name);
    if (rn != name) {
        for (i = g_frame.nlocals - 1; i >= 0; --i)
            if (!strcmp(locals[i].name, rn)) { ren_idx = i; break; }
    }

    if (ren_idx > plain_idx) return &locals[ren_idx];
    if (plain_idx >= 0) return &locals[plain_idx];
    return NULL;
}

/* Hash index over globals[], keyed by name. add_global (the sole inserter -
 * globals[] is otherwise append-only for the whole compile: nglobals never
 * resets or decrements) is the only place that needs to update this, since
 * every other reference to globals[] is a lookup through find_global.
 *
 * Buckets/chain links store (index + 1), 0 meaning empty/end-of-chain, so
 * the static arrays' default zero-initialization already leaves the table
 * empty - no explicit init pass needed for a process that compiles exactly
 * one translation unit before exiting. */
#define GLOBAL_HASH_BUCKETS 2048
static int global_hash_buckets[GLOBAL_HASH_BUCKETS];
static int global_hash_next[MAX_SYMS];

static unsigned global_name_hash(const char *name)
{
    unsigned h = 0;
    while (*name)
        h = h * 131u + (unsigned char)*name++;
    return h & (GLOBAL_HASH_BUCKETS - 1);
}

static void global_hash_insert(int index)
{
    unsigned h = global_name_hash(globals[index].name);
    global_hash_next[index] = global_hash_buckets[h];
    global_hash_buckets[h] = index + 1;
}

/* "#G<index>" never collides with a source name and always fits MirInsn.name,
 * unlike a spelling-based qualification, which a 56..63-character global
 * overflows. */
static struct Sym *bound_global_by_name(const char *name)
{
    long index = 0;
    const char *digit;

    if (name[0] != '#' || name[1] != 'G' || name[2] == 0)
        return NULL;
    for (digit = name + 2; *digit != 0; ++digit) {
        if (*digit < '0' || *digit > '9' || index >= MAX_SYMS)
            return NULL;
        index = index * 10 + (*digit - '0');
    }
    return index < nglobals ? &globals[index] : NULL;
}

int global_bound_name(const struct Sym *symbol, char *out, size_t size)
{
    if (symbol < globals || symbol >= globals + nglobals)
        return 0;
    snprintf(out, size, "#G%d", (int)(symbol - globals));
    return 1;
}

struct Sym *find_global(const char *name)
{
    unsigned h;
    int slot;
    /* Compiler-only qualification used by inlined callee global references. */
    if (name[0] == '#' && name[1] == 'G')
        return bound_global_by_name(name);
    h = global_name_hash(name);
    slot = global_hash_buckets[h];

    while (slot) {
        int index = slot - 1;
        if (!strcmp(globals[index].name, name))
            return &globals[index];
        slot = global_hash_next[index];
    }
    return NULL;
}

struct Sym *find_sym(const char *name)
{
    struct Sym *s;
    s = find_local(name);
    if (s) return s;
    return find_global(name);
}


int is_global_char_array_sym(struct Sym *s)
{
    if (!s) return 0;
    if (s->storage != SC_GLOBAL) return 0;
    if (!s->is_array) return 0;
    if ((s->type & 15) != TYPE_CHAR) return 0;
    if (type_ptr_depth(s->type) != 0) return 0;
    return 1;
}

static struct SymTablesSave *g_sym_save_top;
static void sym_claim_init_buffers(const struct Sym *s);

struct Sym *add_global(const char *name, int type, int storage)
{
    struct Sym *s;
    s = find_global(name);
    if (s) {
        if (g_sym_save_top != NULL)
            sym_claim_init_buffers(s);
        if (storage == SC_FUNC) s->storage = SC_FUNC;
        return s;
    }

    if (nglobals >= MAX_SYMS) fatal("too many globals");

    s = &globals[nglobals++];
    memset(s, 0, sizeof(*s));
    snprintf(s->name, sizeof(s->name), "%s", name);
    s->type = type;
    s->storage = storage;
    s->size = type_size(type);
    global_hash_insert(nglobals - 1);
    return s;
}

/* Forget the globals added since the table held `first` entries (newest
 * first, so each is still the head of its hash chain). */
void drop_globals_from(int first)
{
    while (nglobals > first) {
        int index = --nglobals;
        global_hash_buckets[global_name_hash(globals[index].name)] =
            global_hash_next[index];
        free(globals[index].init_labels);
        free(globals[index].init_sizes);
        globals[index].init_labels = NULL;
        globals[index].init_sizes = NULL;
    }
}

/* The symbols the table held when a record-only walk started. The Sym entries
 * are copied whole (scalars and the two buffer pointers), which is O(globals).
 * The initializer buffers behind them are not: only the walk's parse of a
 * block static or compound literal writes them, and it reaches the entry
 * through add_global, so add_global claims the buffers of an existing entry
 * (sym_claim_init_buffers) before anything is written, and only claimed
 * buffers are copied. An entry that is never claimed keeps its buffers
 * untouched, so the pointers saved in the Sym copy stay valid for it; for a
 * claimed one the saved pointer is never used again (the walk may have
 * reallocated and so freed it) and the claim's own copy replaces whatever the
 * entry owns at the end. A new writer of init_labels/init_sizes that does not
 * get its Sym from add_global must claim first. */
struct SymClaim {
    int index;
    char (*labels)[64];
    int *sizes;
};

struct SymTablesSave {
    struct SymTablesSave *prev;
    int nglobals;
    int nlocals;
    struct Sym *globals;
    struct Sym *locals;
    unsigned char *claimed;
    struct SymClaim *claims;
    int nclaims;
    int cap_claims;
};

struct SymTablesSave *sym_tables_save(void)
{
    struct SymTablesSave *s = (struct SymTablesSave *)calloc(1, sizeof(*s));

    if (s == NULL)
        fatal("out of memory");
    s->nglobals = nglobals;
    s->nlocals = g_frame.nlocals;
    s->globals = (struct Sym *)malloc((size_t)(nglobals + 1) * sizeof(struct Sym));
    s->locals = (struct Sym *)malloc((size_t)(g_frame.nlocals + 1) * sizeof(struct Sym));
    s->claimed = (unsigned char *)calloc((size_t)nglobals + 1, 1);
    if (s->globals == NULL || s->locals == NULL || s->claimed == NULL)
        fatal("out of memory");
    memcpy(s->globals, globals, (size_t)nglobals * sizeof(struct Sym));
    memcpy(s->locals, locals, (size_t)g_frame.nlocals * sizeof(struct Sym));
    s->prev = g_sym_save_top;
    g_sym_save_top = s;
    return s;
}

/* Called by add_global for an entry that already exists, in every walk that
 * is open: copy the initializer the entry holds now, once per walk. */
static void sym_claim_init_buffers(const struct Sym *sym)
{
    int index = (int)(sym - globals);
    struct SymTablesSave *s;

    for (s = g_sym_save_top; s != NULL; s = s->prev) {
        const struct Sym *saved;
        struct SymClaim *claim;
        int count;

        if (index >= s->nglobals || s->claimed[index])
            continue;
        s->claimed[index] = 1;
        if (s->nclaims == s->cap_claims) {
            s->cap_claims = s->cap_claims ? s->cap_claims * 2 : 4;
            s->claims = (struct SymClaim *)realloc(s->claims,
                                                   (size_t)s->cap_claims * sizeof(s->claims[0]));
            if (s->claims == NULL)
                fatal("out of memory");
        }
        claim = &s->claims[s->nclaims++];
        claim->index = index;
        claim->labels = NULL;
        claim->sizes = NULL;
        saved = &s->globals[index];
        count = saved->init_count;
        if (saved->init_labels != NULL && saved->init_sizes != NULL && saved->init_cap > 0) {
            claim->labels = (char (*)[64])malloc((size_t)saved->init_cap * sizeof(claim->labels[0]));
            claim->sizes = (int *)malloc((size_t)saved->init_cap * sizeof(claim->sizes[0]));
            if (claim->labels == NULL || claim->sizes == NULL)
                fatal("out of memory");
            memcpy(claim->labels, saved->init_labels, (size_t)count * sizeof(claim->labels[0]));
            memcpy(claim->sizes, saved->init_sizes, (size_t)count * sizeof(claim->sizes[0]));
        }
    }
}

void sym_tables_restore(struct SymTablesSave *s)
{
    int i;

    g_sym_save_top = s->prev;
    drop_globals_from(s->nglobals);
    for (i = 0; i < s->nclaims; ++i) {
        struct Sym *live = &globals[s->claims[i].index];

        free(live->init_labels);
        free(live->init_sizes);
    }
    memcpy(globals, s->globals, (size_t)s->nglobals * sizeof(struct Sym));
    for (i = 0; i < s->nclaims; ++i) {
        struct Sym *live = &globals[s->claims[i].index];

        live->init_labels = s->claims[i].labels;
        live->init_sizes = s->claims[i].sizes;
    }
    memcpy(locals, s->locals, (size_t)s->nlocals * sizeof(struct Sym));
    free(s->globals);
    free(s->locals);
    free(s->claimed);
    free(s->claims);
    free(s);
}

/* Per-depth scratch of the block scopes: enter_scope writes every entry before
 * anything reads it, but a declaration walk that leaves a scope open at its
 * own depth must not disturb the entries of the scopes it ran inside. */
struct ScopeTables {
    int ids[MAX_SCOPE_DEPTH];
    int rename_counts[MAX_SCOPE_DEPTH];
    int typedef_bases[MAX_SCOPE_DEPTH];
    int enum_bases[MAX_SCOPE_DEPTH];
    int enum_scope_bases[MAX_SCOPE_DEPTH];
    int watermark[MAX_SCOPE_DEPTH];
    int vla_off[MAX_SCOPE_DEPTH];
};

struct ScopeTables *scope_tables_save(void)
{
    struct ScopeTables *t = (struct ScopeTables *)malloc(sizeof(*t));

    if (t == NULL)
        fatal("out of memory");
    memcpy(t->ids, block_scope_ids, sizeof(t->ids));
    memcpy(t->rename_counts, block_scope_rename_counts, sizeof(t->rename_counts));
    memcpy(t->typedef_bases, block_typedef_bases, sizeof(t->typedef_bases));
    memcpy(t->enum_bases, block_enum_bases, sizeof(t->enum_bases));
    memcpy(t->enum_scope_bases, block_enum_scope_bases, sizeof(t->enum_scope_bases));
    memcpy(t->watermark, g_scope_watermark, sizeof(t->watermark));
    memcpy(t->vla_off, g_vla_scope_off, sizeof(t->vla_off));
    return t;
}

void scope_tables_restore(struct ScopeTables *t)
{
    memcpy(block_scope_ids, t->ids, sizeof(t->ids));
    memcpy(block_scope_rename_counts, t->rename_counts, sizeof(t->rename_counts));
    memcpy(block_typedef_bases, t->typedef_bases, sizeof(t->typedef_bases));
    memcpy(block_enum_bases, t->enum_bases, sizeof(t->enum_bases));
    memcpy(block_enum_scope_bases, t->enum_scope_bases, sizeof(t->enum_scope_bases));
    memcpy(g_scope_watermark, t->watermark, sizeof(t->watermark));
    memcpy(g_vla_scope_off, t->vla_off, sizeof(t->vla_off));
    free(t);
}

struct Sym *add_local_known(const char *name, int type, int storage,
                                   int offset, int bytes)
{
    struct Sym *s;

    if (g_frame.nlocals >= MAX_LOCALS) fatal("too many locals");

    note_local_name_declared(name);
    note_typedef_hider(name);
    s = &locals[g_frame.nlocals++];
    memset(s, 0, sizeof(*s));
    snprintf(s->name, sizeof(s->name), "%s", name);
    s->type = type;
    s->storage = storage;
    s->offset = offset;
    s->size = bytes;
    return s;
}

/* A block-scope extern introduces a lexical alias for an object with external
 * linkage; it does not reserve automatic storage. */
struct Sym *add_block_extern_alias(const char *name, const char *link_name,
                                   int type, int bytes)
{
    struct Sym *global = find_global(link_name);
    struct Sym *local;

    if (global == NULL)
        global = add_global(link_name, type, SC_EXTERN);
    local = add_local_known(name, type, global->storage, 0, bytes);
    strncpy(local->link_name, link_name, sizeof(local->link_name) - 1);
    local->link_name[sizeof(local->link_name) - 1] = 0;
    local->needs_extrn = global->needs_extrn;
    local->is_defined = global->is_defined;
    return local;
}

struct Sym *add_local_alloc(const char *name, int type, int bytes)
{
    struct Sym *s;
    g_frame.local_size += bytes;
    s = add_local_known(name, type, SC_LOCAL, -g_frame.local_size, bytes);
    return s;
}

struct Sym *add_compound_literal_local(int type, int size, const int *dims,
                                       int dim_count)
{
    char name[64];
    struct Sym *s;

    sprintf(name, "#clit%d", g_func_pass.compound_literal_seq++);
    s = add_local_alloc(name, type, size > 0 ? size : 2);
    if (dim_count > 0) {
        int i;
        s->is_array = 1;
        s->array_len = dims[0];
        for (i = 1; i < dim_count; ++i)
            s->array_len *= dims[i];
        s->elem_size = size / dims[0];
        s->dim_count = dim_count;
        memcpy(s->dims, dims, dim_count * sizeof(*dims));
    }
    return s;
}

struct Sym *add_param_alloc(const char *name, int type)
{
    struct Sym *s;
    int sz = type_size(type);
    if (sz < 2) sz = 2;
    s = add_local_known(name, type, SC_PARAM, g_frame.param_offset, sz);
    g_frame.param_offset += sz;
    return s;
}

int add_string_ex(const char *s, int len, int is_wide)
{
    int i;
    char *copy;
    is_wide = is_wide ? 1 : 0;
    for (i = 0; i < nstrings; i++)
        if (string_wide[i] == is_wide && string_len[i] == len &&
            memcmp(strings[i], s, (size_t)len) == 0)
            return i;
    if (nstrings >= MAX_STRINGS) fatal("too many strings");
    copy = (char *)xmalloc((size_t)len + 1);
    memcpy(copy, s, (size_t)len);
    copy[len] = 0;
    strings[nstrings] = copy;
    string_wide[nstrings] = is_wide;
    string_len[nstrings] = len;
    return nstrings++;
}

/* Forget the pooled strings added since the pool held `first` entries. */
void drop_strings_from(int first)
{
    while (nstrings > first) {
        int index = --nstrings;

        free(strings[index]);
        strings[index] = NULL;
        string_wide[index] = 0;
        string_len[index] = 0;
    }
}

char *read_adjacent_string_literals_ex(int *is_widep, int *lenp)
{
    char *buf;
    int cap;
    int len;
    int is_wide;

    cap = 256;
    len = 0;
    is_wide = 0;
    buf = (char *)xmalloc((size_t)cap);
    buf[0] = 0;

    while (g_lex.tok.kind == TOK_STR || g_lex.tok.kind == TOK_WSTR) {
        int slen;
        if (g_lex.tok.kind == TOK_WSTR)
            is_wide = 1;

        /*
         * Use the lexer's recorded length, not strlen(tok.text): a literal
         * containing a \0 escape has real bytes past that point, which
         * strlen() would silently discard.
         */
        slen = g_lex.tok.text_len;
        if (len + slen + 1 > cap) {
            char *nbuf;
            int ncap;
            ncap = cap;
            while (len + slen + 1 > ncap)
                ncap *= 2;
            nbuf = (char *)xmalloc((size_t)ncap);
            memcpy(nbuf, buf, (size_t)len);
            free(buf);
            buf = nbuf;
            cap = ncap;
        }
        memcpy(buf + len, g_lex.tok.text, (size_t)slen);
        len += slen;
        buf[len] = 0;
        next_token();
    }

    if (is_widep)
        *is_widep = is_wide;
    if (lenp)
        *lenp = len;
    return buf;
}

/**
 * @brief Reads a string literal that initializes a char array (or one row of it).
 *
 * C99 6.7.8p14 lets the literal (adjacent literals concatenate) stand alone or
 * sit in braces with an optional trailing comma: `char s[5] = {"abcd"}`.  A wide
 * literal is returned too so the caller can diagnose it.  When the initializer
 * is neither, nothing is consumed.
 *
 * @param allow_brace Nonzero when a `{` can only open this array: the array
 *                    has one dimension, or the caller is at its innermost row.
 * @param is_widep    Receives whether a wide literal took part.
 * @param lenp        Receives the byte count, excluding the terminator.
 * @return Malloc'd bytes, or NULL when the initializer is not a string.
 */
char *read_char_array_string_initializer(int allow_brace, int *is_widep, int *lenp)
{
    LexState saved;
    char *lit;

    if (g_lex.tok.kind == TOK_STR || g_lex.tok.kind == TOK_WSTR)
        return read_adjacent_string_literals_ex(is_widep, lenp);
    if (!allow_brace || g_lex.tok.kind != '{')
        return NULL;
    saved = lex_save();
    next_token();
    if (g_lex.tok.kind == TOK_STR || g_lex.tok.kind == TOK_WSTR) {
        lit = read_adjacent_string_literals_ex(is_widep, lenp);
        (void)accept(',');
        if (g_lex.tok.kind == '}') {
            next_token();
            return lit;
        }
        free(lit);
    }
    lex_restore(&saved);
    return NULL;
}

/* If an extern symbol had its extrn deferred, emit it now (once). */
void record_extern_reference(struct Sym *s)
{
    int i;

    /*
     * Do not emit M80 EXTRN at the reference site.  C file-scope function
     * declarations are external by default, but the same function may still be
     * defined later in this translation unit.  Emitting EXTRN eagerly can then
     * create duplicate EXTRN/PUBLIC trouble.  Instead, remember that code used
     * the symbol and flush only still-undefined symbols at end of assembly.
     */
    if (!s || !s->needs_extrn || s->is_defined)
        return;

    /*
     * Defer all EXTRNs to emit_deferred_extrns() at the end of the file.
     * M80 resolves externals in two passes, so EXTRN can appear after the
     * first reference.  Deferring avoids emitting EXTRN for symbols that are
     * later defined in the same translation unit (e.g. an extern declaration
     * in a header followed by a definition in an #included .c file), which
     * would otherwise cause an EXTRN/PUBLIC conflict in M80.
     */
    for (i = 0; i < nused_extrns; ++i)
        if (used_extrns[i] == s)
            return;

    if (nused_extrns >= MAX_USED_EXTRNS)
        fatal("too many used externs");

    used_extrns[nused_extrns++] = s;
}

void emit_deferred_extrns(void)
{
    int i;

    for (i = 0; i < nused_extrns; ++i) {
        struct Sym *s;
        s = used_extrns[i];
        if (s && s->needs_extrn && !s->is_defined && !asm_name_is_internal_public(s->name))
            fprintf(g_emit_sink.stream, "\textrn %s\n", asm_name_for(sym_asm_name(s)));
    }
}


int sym_can_ix_direct(struct Sym *s)
{
    int sz;
    if (!s) return 0;
    if (s->storage != SC_LOCAL && s->storage != SC_PARAM) return 0;
    if (s->is_array) return 0;
    sz = type_size(s->type);
    if (sz < 1) sz = 1;
    if (s->offset < -128 || s->offset + sz - 1 > 127) return 0;
    return 1;
}

/* True for global/extern 16-bit non-array variables that support direct word load/store. */
int is_global_word_sym(struct Sym *s)
{
    if (!s) return 0;
    if (s->storage != SC_GLOBAL && s->storage != SC_EXTERN) return 0;
    if (s->is_array) return 0;
    return type_size(s->type) == 2;
}


int base_struct_id_from_type(int type)
{
    if (type & TYPE_STRUCT)
        return type_struct_id(type);
    return 0;
}

void skip_balanced_bracket(int open_ch, int close_ch)
{
    int depth;

    depth = 1;
    next_token();

    while (g_lex.tok.kind != TOK_EOF && depth > 0) {
        if (g_lex.tok.kind == open_ch) {
            depth++;
        } else if (g_lex.tok.kind == close_ch) {
            depth--;
        }

        next_token();
    }
}

int parse_offsetof_value(void)
{
    int t;
    int sz;
    int sid;
    int off;
    struct FieldDef *fd;

    if (g_lex.tok.kind != TOK_ID || strcmp(g_lex.tok.text, "__offsetof") != 0) {
        error_here("__offsetof expected");
        return 0;
    }
    next_token();
    expect('(');
    parse_type_name_decl(&t, &sz);
    (void)sz;
    expect(',');

    sid = base_struct_id_from_type(t);
    if (sid <= 0) {
        error_here("offsetof needs struct/union type");
        sid = 0;
    }

    off = 0;
    for (;;) {
        if (g_lex.tok.kind != TOK_ID) {
            error_here("field name expected in offsetof");
            while (g_lex.tok.kind != TOK_EOF && g_lex.tok.kind != ')')
                next_token();
            break;
        }

        fd = find_field_def(sid, g_lex.tok.text);
        if (!fd) {
            error_here("unknown field in offsetof");
            next_token();
            break;
        }
        next_token();

        off += fd->offset;
        t = fd->is_array ? fd->elem_type : fd->type;

        while (g_lex.tok.kind == '[') {
            int idx;
            int elem;
            next_token();
            idx = parse_typed_const_int_expr();
            expect(']');
            elem = fd->is_array ? fd->elem_size : type_size(t);
            if (elem <= 0)
                elem = 1;
            off += idx * elem;
            t = fd->elem_type ? fd->elem_type : t;
        }

        if (g_lex.tok.kind != '.')
            break;
        next_token();
        sid = base_struct_id_from_type(t);
        if (sid <= 0) {
            error_here("nested offsetof field is not struct/union");
            while (g_lex.tok.kind != TOK_EOF && g_lex.tok.kind != ')')
                next_token();
            break;
        }
    }

    expect(')');
    return off;
}

int parse_sizeof_expr_operand(void);

int sizeof_common_type(int a, int b, int op)
{
    int au;
    int bu;

    /* Comparisons and logical operators have int result. */
    if (op == TOK_EQ || op == TOK_NE || op == TOK_LE || op == TOK_GE ||
        op == '<' || op == '>' || op == TOK_ANDAND || op == TOK_OROR)
        return TYPE_INT;

    if (type_is_long(a) || type_is_long(b)) {
        if ((a & TYPE_UNSIGNED) || (b & TYPE_UNSIGNED))
            return TYPE_LONG | TYPE_UNSIGNED;
        return TYPE_LONG;
    }

    au = a & TYPE_UNSIGNED;
    bu = b & TYPE_UNSIGNED;
    if (au || bu)
        return TYPE_INT | TYPE_UNSIGNED;

    return TYPE_INT;
}

int sizeof_parse_primary_type(int *typep, int *sizep)
{
    struct Sym *s;
    struct FieldDef *fd;
    int type;
    int sz;
    int is_arr;
    int elem_size;
    int sid;
    int i;

    if (g_lex.tok.kind == '*') {
        next_token();
        if (!sizeof_parse_primary_type(&type, &sz)) {
            *typep = TYPE_INT;
            *sizep = 2;
            return 0;
        }
        type = type_decay_ptr(type);
        sz = type_size(type);
        if (sz <= 0) sz = 1;
        *typep = type;
        *sizep = sz;
        return 1;
    }

    if (g_lex.tok.kind == '&') {
        next_token();
        if (!sizeof_parse_primary_type(&type, &sz)) {
            *typep = TYPE_INT | TYPE_PTR;
            *sizep = 2;
            return 0;
        }
        *typep = type_add_ptr(type);
        *sizep = 2;
        return 1;
    }

    if (g_lex.tok.kind == TOK_NUM) {
        type = g_tok_long_suffix ? TYPE_LONG : TYPE_INT;
        if (g_tok_unsigned_suffix)
            type |= TYPE_UNSIGNED;
        next_token();
        *typep = type;
        *sizep = type_size(type);
        return 1;
    }

    if (g_lex.tok.kind == TOK_CHARLIT) {
        next_token();
        *typep = TYPE_INT;
        *sizep = 2;
        return 1;
    }

    if (g_lex.tok.kind == TOK_STR || g_lex.tok.kind == TOK_WSTR) {
        char *lit;
        int is_wide;
        int litlen;
        lit = read_adjacent_string_literals_ex(&is_wide, &litlen);
        sz = litlen + 1;
        if (is_wide)
            sz *= 2;
        free(lit);
        *typep = (is_wide ? TYPE_INT : TYPE_CHAR) | TYPE_PTR;
        *sizep = sz;
        return 1;
    }

    if (g_lex.tok.kind == '(') {
        next_token();
        if (starts_type()) {
            sz = sizeof_parse_type_operand(&type);
            *typep = type;
            *sizep = sz;
            return 1;
        }

        sz = parse_sizeof_expr_operand();
        expect(')');
        *typep = TYPE_INT;
        *sizep = sz;
        return 1;
    }

    if (g_lex.tok.kind != TOK_ID) {
        error_here("unsupported sizeof expression");
        *typep = TYPE_INT;
        *sizep = 2;
        return 0;
    }

    s = find_sym(g_lex.tok.text);
    if (!s) {
        /* enum constants behave like int; unknown identifiers are diagnosed. */
        for (i = 0; i < nenum_consts; ++i) {
            if (!strcmp(enum_const_names[i], g_lex.tok.text)) {
                next_token();
                *typep = TYPE_INT;
                *sizep = 2;
                return 1;
            }
        }
        {
            char msg[MAX_TOK_TEXT + 64];
            sprintf(msg, "use of undeclared identifier '%s'", g_lex.tok.text);
            error_here(msg);
        }
        next_token();
        *typep = TYPE_INT;
        *sizep = 2;
        return 0;
    }

    type = s->type;
    is_arr = s->is_array;
    sz = is_arr ? s->size : type_size(type);
    elem_size = s->elem_size ? s->elem_size : type_size(type);
    if (elem_size <= 0) elem_size = 1;
    {
        /* sizeof of a whole VLA needs its runtime byte size, which is not a
         * compile-time constant; reject rather than silently use the pointer
         * slot size.  Indexing/field access below reduces to a constant-size
         * subobject, so only the bare VLA operand is diagnosed (checked after
         * the postfix loop via vla_whole). */
        int vla_whole = s->is_vla;
        next_token();

        for (;;) {
            if (g_lex.tok.kind == '[') {
                skip_balanced_bracket('[', ']');
                vla_whole = 0;
                if (is_arr) {
                    sz = elem_size;
                    is_arr = 0;
                } else {
                    type = type_decay_ptr(type);
                    sz = type_size(type);
                    if (sz <= 0) sz = 1;
                }
            } else if (g_lex.tok.kind == '(') {
                /* Function call expression: sizeof uses the function return
                 * type.  Arguments are not evaluated; just skip the list. */
                skip_balanced_bracket('(', ')');
                is_arr = 0;
                vla_whole = 0;
                sz = type_size(type);
                if (sz <= 0) sz = 2;
            } else if (g_lex.tok.kind == '.' || g_lex.tok.kind == TOK_ARROW) {
                int arrow;

                arrow = g_lex.tok.kind == TOK_ARROW;
                vla_whole = 0;
                next_token();

                if (g_lex.tok.kind != TOK_ID) {
                    error_here("field name expected");
                    break;
                }

                if (arrow)
                    sid = base_struct_id_from_type(type_decay_ptr(type));
                else
                    sid = base_struct_id_from_type(type);

                fd = find_field_def(sid, g_lex.tok.text);
                if (!fd) {
                    error_here("unknown struct field");
                    next_token();
                    break;
                }

                next_token();

                type = fd->is_array ? fd->elem_type : fd->type;
                sz = fd->is_array ? fd->size : fd->size;
                is_arr = fd->is_array;
                elem_size = fd->elem_size ? fd->elem_size : type_size(type);
                if (elem_size <= 0) elem_size = 1;
            } else {
                break;
            }
        }

        if (vla_whole)
            error_here("sizeof applied to a variable-length array is not supported");
    }

    *typep = type;
    *sizep = sz;
    return 1;
}
