#include <dust/checker.h>
#include <dust/module.h>
#include <dust/util.h>

#include <limits.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

typedef enum SymbolKind {
    SYM_BUILTIN = 0,
    SYM_FN,
    SYM_CONST,
    SYM_STRUCT,
    SYM_ENUM
} SymbolKind;

typedef struct Symbol {
    char *name;
    SymbolKind kind;
    DustSpan span;
    DustSemType type;          /* function return type or constant type */
    DustSemType *params;
    size_t param_count;
    bool *param_is_own;
    DustBuiltin builtin;
    const DustItem *item;
    size_t hir_index;
    uint32_t struct_id;
    uint32_t enum_id;
    bool signature_valid;
    bool const_evaluated;
    uint64_t const_bits;
    const DustFile *owner; /* NULL for builtins */
} Symbol;

typedef struct Checker {
    const DustFile *file;
    DustDiagnostics *diags;
    Symbol *symbols;
    size_t symbol_count;
    size_t symbol_cap;
    DustHirProgram *program;
    size_t *sym_by_item;
    DustHirFunction **hir_by_item;
    bool oom;
    bool oom_reported;
    bool multi;
    const char *current_module;
    bool current_is_root;
} Checker;

typedef struct ConstValue {
    DustSemType type;
    uint64_t bits;
} ConstValue;

static DustSemType no_expected(void) {
    return dust_sem_type_make(DUST_STYPE_ERROR);
}

static bool has_expected(DustSemType type) {
    return type.kind != DUST_STYPE_ERROR;
}

static void checker_oom(Checker *c, DustSpan span) {
    c->oom = true;
    if (!c->oom_reported) {
        c->oom_reported = true;
        (void)dust_diag_addf(c->diags, DUST_SEV_ERROR, DUST_E_OOM, span,
                             "out of memory during semantic analysis");
    }
}

static void checker_error(Checker *c, DustSpan span, const char *code,
                          const char *fmt, ...) {
    va_list args;
    va_start(args, fmt);
    (void)dust_diag_vaddf(c->diags, DUST_SEV_ERROR, code, span, fmt, args);
    va_end(args);
}

static Symbol *find_symbol_raw(Checker *c, const char *key) {
    size_t i;
    for (i = 0; i < c->symbol_count; i++) {
        if (strcmp(c->symbols[i].name, key) == 0) {
            return &c->symbols[i];
        }
    }
    return NULL;
}

/* Resolves an unqualified source name against the current module's namespace.
 * Builtins are global; every other plain name is only visible to its owner.
 * In single-file mode (multi == false) names are unscoped as before. */
static Symbol *find_symbol(Checker *c, const char *name) {
    Symbol *sym;
    if (c->multi && c->current_module != NULL) {
        char key[512];
        int n = snprintf(key, sizeof(key), "%s$%s", c->current_module, name);
        if (n > 0 && (size_t)n < sizeof(key)) {
            sym = find_symbol_raw(c, key);
            if (sym != NULL) {
                return sym;
            }
        }
    }
    sym = find_symbol_raw(c, name);
    if (sym == NULL) {
        return NULL;
    }
    if (sym->kind == SYM_BUILTIN) {
        return sym;
    }
    if (c->multi && sym->owner != c->file) {
        return NULL;
    }
    return sym;
}

static size_t struct_field_index(const DustHirStruct *st, const char *name) {
    size_t i;
    if (st == NULL) return SIZE_MAX;
    for (i = 0; i < st->field_count; i++) {
        if (strcmp(st->fields[i].name, name) == 0) {
            return i;
        }
    }
    return SIZE_MAX;
}

static size_t enum_variant_index(const DustHirEnum *en, const char *name) {
    size_t i;
    if (en == NULL) return SIZE_MAX;
    for (i = 0; i < en->variant_count; i++) {
        if (strcmp(en->variants[i].name, name) == 0) {
            return i;
        }
    }
    return SIZE_MAX;
}

static size_t add_symbol(Checker *c, const char *name, SymbolKind kind,
                         DustSpan span) {
    Symbol *next;
    Symbol *sym;
    size_t new_cap;
    Symbol *existing = find_symbol_raw(c, name);
    if (existing != NULL) {
        checker_error(c, span, DUST_E_DUPLICATE,
                      "duplicate declaration of '%s'", name);
    }
    if (c->symbol_count == c->symbol_cap) {
        new_cap = c->symbol_cap == 0 ? 16 : c->symbol_cap * 2;
        if (new_cap < c->symbol_cap) {
            checker_oom(c, span);
            return SIZE_MAX;
        }
        next = dust_realloc_array(c->symbols, new_cap, sizeof(*c->symbols));
        if (next == NULL) {
            checker_oom(c, span);
            return SIZE_MAX;
        }
        c->symbols = next;
        c->symbol_cap = new_cap;
    }
    sym = &c->symbols[c->symbol_count];
    memset(sym, 0, sizeof(*sym));
    sym->name = dust_strndup(name, strlen(name));
    if (sym->name == NULL) {
        checker_oom(c, span);
        return SIZE_MAX;
    }
    sym->kind = kind;
    sym->span = span;
    sym->type = no_expected();
    sym->hir_index = SIZE_MAX;
    return c->symbol_count++;
}

static bool set_signature(Checker *c, Symbol *sym, DustSemType return_type,
                          const DustSemType *params, size_t param_count,
                          DustSpan span) {
    if (param_count != 0) {
        sym->params = dust_alloc_array(param_count, sizeof(*sym->params));
        if (sym->params == NULL) {
            checker_oom(c, span);
            return false;
        }
        memcpy(sym->params, params, param_count * sizeof(*sym->params));
    }
    sym->param_count = param_count;
    sym->type = return_type;
    return true;
}

static bool add_builtin_n(Checker *c, const char *name, DustBuiltin builtin,
                          DustSemType return_type, const DustSemType *params,
                          size_t param_count) {
    DustSpan span = { 0, 0, 0 };
    size_t index = add_symbol(c, name, SYM_BUILTIN, span);
    Symbol *sym;
    if (index == SIZE_MAX) {
        return false;
    }
    sym = &c->symbols[index];
    sym->builtin = builtin;
    sym->signature_valid = true;
    return set_signature(c, sym, return_type, params, param_count, span);
}

static bool add_builtin(Checker *c, const char *name, DustBuiltin builtin,
                        DustSemType return_type, DustSemType param_type) {
    DustSemType params[1];
    params[0] = param_type;
    return add_builtin_n(c, name, builtin, return_type, params, 1);
}

static DustSemType resolve_type(Checker *c, const DustType *type) {
    if (type == NULL) {
        return dust_sem_type_make(DUST_STYPE_UNIT);
    }
    switch (type->kind) {
        case DUST_TYPE_UNIT:
            return dust_sem_type_make(DUST_STYPE_UNIT);
        case DUST_TYPE_ARRAY: {
            DustSemType elem = resolve_type(c, type->elem);
            if (elem.kind != DUST_STYPE_ERROR &&
                !dust_sem_type_is_integer(elem) &&
                elem.kind != DUST_STYPE_BOOL) {
                checker_error(c, type->span, DUST_E_UNSUPPORTED_TYPE,
                              "array element type %s is not supported",
                              dust_sem_type_name(elem));
                return no_expected();
            }
            if (type->array_len == 0 || type->array_len > UINT32_MAX) {
                checker_error(c, type->span, DUST_E_UNSUPPORTED_TYPE,
                              "array length must be in 1..%u",
                              UINT32_MAX);
                return no_expected();
            }
            return dust_sem_type_array(elem.kind,
                                       (uint32_t)type->array_len);
        }
        case DUST_TYPE_SLICE: {
            DustSemType elem = resolve_type(c, type->elem);
            if (elem.kind != DUST_STYPE_ERROR &&
                !dust_sem_type_is_integer(elem) &&
                elem.kind != DUST_STYPE_BOOL) {
                checker_error(c, type->span, DUST_E_UNSUPPORTED_TYPE,
                              "slice element type %s is not supported",
                              dust_sem_type_name(elem));
                return no_expected();
            }
            return dust_sem_type_slice(elem.kind);
        }
        case DUST_TYPE_REFERENCE: {
            DustSemType target = resolve_type(c, type->elem);
            if (target.kind == DUST_STYPE_ERROR) {
                return no_expected();
            }
            if (target.kind == DUST_STYPE_BUF ||
                target.kind == DUST_STYPE_CAP_FS ||
                target.kind == DUST_STYPE_CAP_ARGS ||
                target.kind == DUST_STYPE_UNIT) {
                checker_error(c, type->span, DUST_E_UNSUPPORTED_TYPE,
                              "reference to type %s is not supported",
                              dust_sem_type_name(target));
                return no_expected();
            }
            return dust_sem_type_ref(target, type->is_mut);
        }
        case DUST_TYPE_NAMED: {
            const char *name = type->name != NULL ? type->name : "";
            Symbol *sym;
            if (strcmp(name, "bool") == 0) return dust_sem_type_make(DUST_STYPE_BOOL);
            if (strcmp(name, "i8") == 0) return dust_sem_type_make(DUST_STYPE_I8);
            if (strcmp(name, "i16") == 0) return dust_sem_type_make(DUST_STYPE_I16);
            if (strcmp(name, "i32") == 0) return dust_sem_type_make(DUST_STYPE_I32);
            if (strcmp(name, "i64") == 0) return dust_sem_type_make(DUST_STYPE_I64);
            if (strcmp(name, "u8") == 0) return dust_sem_type_make(DUST_STYPE_U8);
            if (strcmp(name, "u16") == 0) return dust_sem_type_make(DUST_STYPE_U16);
            if (strcmp(name, "u32") == 0) return dust_sem_type_make(DUST_STYPE_U32);
            if (strcmp(name, "u64") == 0) return dust_sem_type_make(DUST_STYPE_U64);
            if (strcmp(name, "isize") == 0) return dust_sem_type_make(DUST_STYPE_ISIZE);
            if (strcmp(name, "usize") == 0) return dust_sem_type_make(DUST_STYPE_USIZE);
            if (strcmp(name, "str") == 0) return dust_sem_type_make(DUST_STYPE_STR);
            if (strcmp(name, "Buf") == 0) return dust_sem_type_make(DUST_STYPE_BUF);
            if (strcmp(name, "Handle") == 0) return dust_sem_type_make(DUST_STYPE_HANDLE);
            if (strcmp(name, "FsCap") == 0) return dust_sem_type_make(DUST_STYPE_CAP_FS);
            if (strcmp(name, "ArgsCap") == 0) return dust_sem_type_make(DUST_STYPE_CAP_ARGS);
            sym = find_symbol(c, name);
            if (sym != NULL && sym->kind == SYM_STRUCT) {
                return dust_sem_type_struct(sym->struct_id);
            }
            if (sym != NULL && sym->kind == SYM_ENUM) {
                return dust_sem_type_enum(sym->enum_id);
            }
            {
                checker_error(c, type->span, DUST_E_UNKNOWN_TYPE,
                              "unknown type '%s'", name);
            }
            return no_expected();
        }
        default:
            checker_error(c, type->span, DUST_E_UNKNOWN_TYPE,
                          "unknown type form");
            return no_expected();
    }
}

static uint64_t type_mask(DustSemType type) {
    unsigned bits = dust_sem_type_bits(type);
    if (bits == 0 || bits >= 64) {
        return UINT64_MAX;
    }
    return (UINT64_C(1) << bits) - UINT64_C(1);
}

static uint64_t type_max_positive(DustSemType type) {
    unsigned bits = dust_sem_type_bits(type);
    if (!dust_sem_type_is_integer(type)) {
        return 0;
    }
    if (dust_sem_type_is_signed(type)) {
        if (bits >= 64) {
            return (uint64_t)INT64_MAX;
        }
        return (UINT64_C(1) << (bits - 1)) - UINT64_C(1);
    }
    if (bits >= 64) {
        return UINT64_MAX;
    }
    return (UINT64_C(1) << bits) - UINT64_C(1);
}

static uint64_t type_min_magnitude(DustSemType type) {
    unsigned bits = dust_sem_type_bits(type);
    if (bits >= 64) {
        return UINT64_C(1) << 63;
    }
    return UINT64_C(1) << (bits - 1);
}

static bool positive_literal_fits(DustSemType type, uint64_t value,
                                  bool carried_overflow,
                                  uint64_t magnitude_limit) {
    if (carried_overflow || !dust_sem_type_is_integer(type)) {
        return false;
    }
    return value <= magnitude_limit;
}

static int64_t signed_bits_value(uint64_t bits, DustSemType type) {
    unsigned width = dust_sem_type_bits(type);
    if (width != 0 && width < 64) {
        uint64_t mask = type_mask(type);
        uint64_t sign = UINT64_C(1) << (width - 1);
        bits &= mask;
        if ((bits & sign) != 0) {
            bits |= ~mask;
        }
    }
    return (int64_t)bits;
}

static bool signed_range(DustSemType type, int64_t value) {
    unsigned bits = dust_sem_type_bits(type);
    int64_t min;
    int64_t max;
    if (bits >= 64) {
        min = INT64_MIN;
        max = INT64_MAX;
    } else {
        min = -((int64_t)UINT64_C(1) << (bits - 1));
        max = ((int64_t)UINT64_C(1) << (bits - 1)) - 1;
    }
    return value >= min && value <= max;
}

static bool unsigned_range(DustSemType type, uint64_t value) {
    return value <= type_max_positive(type);
}

static DustHirExpr *error_expr(Checker *c, DustSpan span) {
    DustHirExpr *expr = dust_hir_expr_new(DUST_HIR_INT, no_expected(), span);
    if (expr == NULL) {
        checker_oom(c, span);
    }
    return expr;
}

typedef struct FnScope {
    size_t start;
    size_t end;
} FnScope;

typedef struct MoveSnapshot {
    bool *moved;
    DustSpan *moved_span;
    bool *linear_consumed;
    size_t count;
} MoveSnapshot;

typedef struct Borrow {
    size_t slot;
    bool is_mut;
    int scope_id; /* active scope depth when the borrow was taken */
    DustSpan span;
} Borrow;

typedef struct FnCheck {
    Checker *c;
    DustHirFunction *fn;
    FnScope *scopes;
    size_t scope_count;
    size_t scope_cap;
    unsigned loop_depth;
    MoveSnapshot pre_loop;   /* move state at the innermost loop entry */
    MoveSnapshot break_state;/* accumulated move state for `break` paths */
    bool have_break_state;
    Borrow *borrows;
    size_t borrow_count;
    size_t borrow_cap;
    DustHirBlock *emit_block;      /* current block for injected drops */
    unsigned *loop_scopes;          /* scope depth at each loop entry */
    size_t loop_scope_count;
    size_t loop_scope_cap;
} FnCheck;

static bool fncheck_push_scope(FnCheck *fc) {
    FnScope *next;
    size_t new_cap;
    if (fc->scope_count == fc->scope_cap) {
        new_cap = fc->scope_cap == 0 ? 8 : fc->scope_cap * 2;
        if (new_cap < fc->scope_cap) {
            checker_oom(fc->c, fc->fn->span);
            return false;
        }
        next = dust_realloc_array(fc->scopes, new_cap, sizeof(*fc->scopes));
        if (next == NULL) {
            checker_oom(fc->c, fc->fn->span);
            return false;
        }
        fc->scopes = next;
        fc->scope_cap = new_cap;
    }
    fc->scopes[fc->scope_count].start = fc->fn->local_count;
    fc->scopes[fc->scope_count].end = fc->fn->local_count;
    fc->scope_count++;
    return true;
}

static void fncheck_release_scope_borrows(FnCheck *fc, int scope_id);
static bool fncheck_emit_drops_for_depth(FnCheck *fc, unsigned min_depth);
static bool fncheck_check_linear_for_depth(FnCheck *fc, unsigned min_depth);

static void fncheck_pop_scope(FnCheck *fc) {
    if (fc->scope_count != 0) {
        fncheck_release_scope_borrows(fc, (int)fc->scope_count);
        (void)fncheck_emit_drops_for_depth(fc, (unsigned)fc->scope_count);
        (void)fncheck_check_linear_for_depth(fc, (unsigned)fc->scope_count);
        fc->scopes[fc->scope_count - 1].end = fc->fn->local_count;
        fc->scope_count--;
    }
}

static void fncheck_note_local(FnCheck *fc, size_t slot) {
    (void)slot;
    if (fc->scope_count != 0) {
        fc->scopes[fc->scope_count - 1].end = fc->fn->local_count;
    }
}

static size_t fncheck_lookup_local(FnCheck *fc, const char *name) {
    size_t s;
    if (fc == NULL) return SIZE_MAX;
    for (s = fc->scope_count; s > 0; s--) {
        size_t start = fc->scopes[s - 1].start;
        size_t end = fc->scopes[s - 1].end;
        size_t j;
        for (j = end; j > start; j--) {
            if (strcmp(fc->fn->locals[j - 1].name, name) == 0) {
                return j - 1;
            }
        }
    }
    return SIZE_MAX;
}

static bool fncheck_local_is_moved(FnCheck *fc, size_t slot) {
    return fc != NULL && slot < fc->fn->local_count &&
           fc->fn->locals[slot].moved;
}

static void fncheck_mark_local_moved(FnCheck *fc, size_t slot, DustSpan span) {
    if (fc != NULL && slot < fc->fn->local_count) {
        fc->fn->locals[slot].moved = true;
        fc->fn->locals[slot].moved_span = span;
        if (fc->fn->locals[slot].type.kind == DUST_STYPE_HANDLE) {
            fc->fn->locals[slot].linear_consumed = true;
        }
    }
}

static void fncheck_mark_local_initialized(FnCheck *fc, size_t slot) {
    if (fc != NULL && slot < fc->fn->local_count) {
        fc->fn->locals[slot].moved = false;
        fc->fn->locals[slot].moved_span = (DustSpan){ 0, 0, 0 };
        fc->fn->locals[slot].linear_consumed = false;
    }
}

static bool fncheck_record_borrow(FnCheck *fc, size_t slot, bool is_mut,
                                  DustSpan span) {
    Borrow *next;
    size_t new_cap;
    if (fc->borrow_count == fc->borrow_cap) {
        new_cap = fc->borrow_cap == 0 ? 8 : fc->borrow_cap * 2;
        if (new_cap < fc->borrow_cap) {
            checker_oom(fc->c, span);
            return false;
        }
        next = dust_realloc_array(fc->borrows, new_cap, sizeof(*fc->borrows));
        if (next == NULL) {
            checker_oom(fc->c, span);
            return false;
        }
        fc->borrows = next;
        fc->borrow_cap = new_cap;
    }
    fc->borrows[fc->borrow_count].slot = slot;
    fc->borrows[fc->borrow_count].is_mut = is_mut;
    fc->borrows[fc->borrow_count].scope_id = (int)fc->scope_count;
    fc->borrows[fc->borrow_count].span = span;
    fc->borrow_count++;
    if (!fc->fn->locals[slot].mut_borrowed &&
        fc->fn->locals[slot].shared_borrows == 0) {
        fc->fn->locals[slot].borrow_span = span;
    }
    if (is_mut) {
        fc->fn->locals[slot].mut_borrowed = true;
    } else {
        fc->fn->locals[slot].shared_borrows++;
    }
    return true;
}

static void fncheck_release_borrow_record(FnCheck *fc, size_t index) {
    Borrow *b = &fc->borrows[index];
    DustHirLocal *local;
    if (b->slot >= fc->fn->local_count) {
        b->span = (DustSpan){ 0, 0, 0 };
    } else {
        local = &fc->fn->locals[b->slot];
        if (b->is_mut) {
            local->mut_borrowed = false;
        } else if (local->shared_borrows > 0) {
            local->shared_borrows--;
        }
        if (!local->mut_borrowed && local->shared_borrows == 0) {
            local->borrow_span = (DustSpan){ 0, 0, 0 };
        }
    }
    if (index + 1 < fc->borrow_count) {
        fc->borrows[index] = fc->borrows[fc->borrow_count - 1];
    }
    fc->borrow_count--;
}

static void fncheck_release_scope_borrows(FnCheck *fc, int scope_id) {
    size_t i = 0;
    while (i < fc->borrow_count) {
        if (fc->borrows[i].scope_id == scope_id) {
            fncheck_release_borrow_record(fc, i);
        } else {
            i++;
        }
    }
}

/* Emits a diagnostic and returns false when the local cannot be read. */
static bool fncheck_check_read(FnCheck *fc, size_t slot, DustSpan span) {
    Checker *c = fc->c;
    const DustHirLocal *local = &fc->fn->locals[slot];
    if (local->mut_borrowed) {
        checker_error(c, span, DUST_E_BORROW_CONFLICT,
                      "cannot use '%s' while it is exclusively borrowed",
                      local->name);
        return false;
    }
    if (local->shared_borrows > 0 && !dust_sem_type_is_copy(local->type)) {
        checker_error(c, span, DUST_E_BORROW_CONFLICT,
                      "cannot read or move non-Copy '%s' while it is shared-borrowed",
                      local->name);
        return false;
    }
    return true;
}

/* Emits a diagnostic and returns false when the local cannot be mutated. */
static bool fncheck_check_mutation(FnCheck *fc, size_t slot, DustSpan span) {
    Checker *c = fc->c;
    const DustHirLocal *local = &fc->fn->locals[slot];
    if (local->mut_borrowed) {
        checker_error(c, span, DUST_E_BORROW_CONFLICT,
                      "cannot mutate '%s' while it is exclusively borrowed",
                      local->name);
        return false;
    }
    if (local->shared_borrows > 0) {
        checker_error(c, span, DUST_E_BORROW_CONFLICT,
                      "cannot mutate '%s' while it is shared-borrowed",
                      local->name);
        return false;
    }
    return true;
}

/* Records a shared or exclusive borrow against a local after validating
 * aliasing and mutability. Returns false when a diagnostic was emitted. */
static bool fncheck_take_borrow(FnCheck *fc, size_t slot, bool is_mut,
                                DustSpan span) {
    Checker *c = fc->c;
    DustHirLocal *local;
    if (slot >= fc->fn->local_count) {
        return false;
    }
    local = &fc->fn->locals[slot];
    if (fncheck_local_is_moved(fc, slot) && !dust_sem_type_is_copy(local->type)) {
        checker_error(c, span, DUST_E_USE_AFTER_MOVE,
                      "value of '%s' was moved and cannot be borrowed",
                      local->name);
        return false;
    }
    if (is_mut && !local->is_mutable) {
        checker_error(c, span, DUST_E_BORROW_MUT,
                      "cannot mutably borrow immutable binding '%s'",
                      local->name);
        return false;
    }
    if (is_mut) {
        if (local->mut_borrowed || local->shared_borrows > 0) {
            checker_error(c, span, DUST_E_BORROW_CONFLICT,
                          "cannot mutably borrow '%s' while another borrow is active",
                          local->name);
            return false;
        }
    } else if (local->mut_borrowed) {
        checker_error(c, span, DUST_E_BORROW_CONFLICT,
                      "cannot shared-borrow '%s' while it is exclusively borrowed",
                      local->name);
        return false;
    }
    return fncheck_record_borrow(fc, slot, is_mut, span);
}

static MoveSnapshot fncheck_snapshot_moves(FnCheck *fc) {
    MoveSnapshot snap = { NULL, NULL, NULL, 0 };
    size_t i;
    if (fc == NULL || fc->fn == NULL) return snap;
    snap.count = fc->fn->local_count;
    if (snap.count == 0) return snap;
    snap.moved = dust_alloc_array(snap.count, sizeof(*snap.moved));
    if (snap.moved == NULL) {
        snap.count = 0;
        return snap;
    }
    snap.moved_span = dust_alloc_array(snap.count, sizeof(*snap.moved_span));
    if (snap.moved_span == NULL) {
        free(snap.moved);
        snap.moved = NULL;
        snap.count = 0;
        return snap;
    }
    snap.linear_consumed = dust_alloc_array(snap.count, sizeof(*snap.linear_consumed));
    if (snap.linear_consumed == NULL) {
        free(snap.moved);
        free(snap.moved_span);
        snap.moved = NULL;
        snap.moved_span = NULL;
        snap.count = 0;
        return snap;
    }
    for (i = 0; i < snap.count; i++) {
        snap.moved[i] = fc->fn->locals[i].moved;
        snap.moved_span[i] = fc->fn->locals[i].moved_span;
        snap.linear_consumed[i] = fc->fn->locals[i].linear_consumed;
    }
    return snap;
}

static void fncheck_restore_moves(FnCheck *fc, const MoveSnapshot *snap) {
    size_t i;
    if (fc == NULL || fc->fn == NULL || snap->moved == NULL) return;
    for (i = 0; i < snap->count && i < fc->fn->local_count; i++) {
        fc->fn->locals[i].moved = snap->moved[i];
        fc->fn->locals[i].moved_span = snap->moved_span[i];
        fc->fn->locals[i].linear_consumed = snap->linear_consumed[i];
    }
}

static void fncheck_free_snapshot(MoveSnapshot *snap) {
    free(snap->moved);
    free(snap->moved_span);
    free(snap->linear_consumed);
    snap->moved = NULL;
    snap->moved_span = NULL;
    snap->linear_consumed = NULL;
    snap->count = 0;
}

/* Conservative join: a local is moved after a join if it is moved on any path.
 * Copy-typed locals are ignored because they never carry a move state. */
static void fncheck_merge_moves(FnCheck *fc, const MoveSnapshot *a,
                                const MoveSnapshot *b) {
    size_t i;
    size_t n = fc->fn->local_count;
    for (i = 0; i < n; i++) {
        bool am = i < a->count && a->moved[i];
        bool bm = i < b->count && b->moved[i];
        if (dust_sem_type_is_copy(fc->fn->locals[i].type)) {
            continue;
        }
        if (am || bm) {
            fc->fn->locals[i].moved = true;
            if (am) {
                fc->fn->locals[i].moved_span = a->moved_span[i];
            } else {
                fc->fn->locals[i].moved_span = b->moved_span[i];
            }
        }
        if (fc->fn->locals[i].type.kind == DUST_STYPE_HANDLE) {
            bool in_a = i < a->count;
            bool in_b = i < b->count;
            if (in_a && in_b) {
                fc->fn->locals[i].linear_consumed =
                    a->linear_consumed[i] && b->linear_consumed[i];
            } else if (in_a) {
                fc->fn->locals[i].linear_consumed = a->linear_consumed[i];
            } else if (in_b) {
                fc->fn->locals[i].linear_consumed = b->linear_consumed[i];
            }
        }
    }
}

static bool fncheck_duplicate_in_current_scope(FnCheck *fc, const char *name) {
    size_t start;
    size_t end;
    size_t j;
    if (fc == NULL || fc->scope_count == 0) return false;
    start = fc->scopes[fc->scope_count - 1].start;
    end = fc->scopes[fc->scope_count - 1].end;
    for (j = start; j < end; j++) {
        if (strcmp(fc->fn->locals[j].name, name) == 0) {
            return true;
        }
    }
    return false;
}

/* Emits a diagnostic when a non-Copy local cannot be moved because it is a
 * borrowed view (for example a plain `Buf` parameter). Owned locals move. */
static bool fncheck_require_moveable(FnCheck *fc, size_t slot,
                                     DustSpan span) {
    Checker *c = fc->c;
    const DustHirLocal *local = &fc->fn->locals[slot];
    if (!local->is_owned && !dust_sem_type_is_copy(local->type)) {
        checker_error(c, span, DUST_E_BORROW_MOVE,
                      "cannot move out of borrowed value '%s'",
                      local->name);
        return false;
    }
    return true;
}

/* Builds a synthetic `buf_free(local)` HIR statement and appends it to the
 * current emit block. Only owned, still-initialized Buf locals are dropped. */
static bool fncheck_emit_drop(FnCheck *fc, size_t slot) {
    Checker *c = fc->c;
    const DustHirLocal *local = &fc->fn->locals[slot];
    DustHirExpr *arg;
    DustHirExpr *call;
    DustHirStmt *stmt;
    if (!local->is_owned || local->type.kind != DUST_STYPE_BUF ||
        local->moved) {
        return true;
    }
    if (fc->emit_block == NULL) {
        return true;
    }
    arg = dust_hir_expr_new(DUST_HIR_LOCAL, local->type, local->span);
    if (arg == NULL) {
        checker_oom(c, local->span);
        return false;
    }
    arg->as.local.slot = slot;
    arg->as.local.name = dust_strndup(local->name, strlen(local->name));
    if (arg->as.local.name == NULL) {
        dust_hir_expr_free(arg);
        checker_oom(c, local->span);
        return false;
    }
    call = dust_hir_expr_new(DUST_HIR_CALL,
                             dust_sem_type_make(DUST_STYPE_UNIT),
                             local->span);
    if (call == NULL) {
        dust_hir_expr_free(arg);
        checker_oom(c, local->span);
        return false;
    }
    call->as.call.is_builtin = true;
    call->as.call.function_index = 0;
    call->as.call.builtin = DUST_BUILTIN_BUF_FREE;
    if (!dust_hir_call_add_arg(call, arg)) {
        dust_hir_expr_free(call);
        checker_oom(c, local->span);
        return false;
    }
    stmt = dust_hir_stmt_new(DUST_HIR_STMT_EXPR, local->span);
    if (stmt == NULL) {
        dust_hir_expr_free(call);
        checker_oom(c, local->span);
        return false;
    }
    stmt->as.expr.value = call;
    if (!dust_hir_block_add(fc->emit_block, stmt)) {
        dust_hir_stmt_free(stmt);
        checker_oom(c, local->span);
        return false;
    }
    fncheck_mark_local_moved(fc, slot, local->span);
    return true;
}

/* Emits drops for all initialized owned Buf locals whose declaration depth is
 * >= min_depth, in reverse declaration order. */
static bool fncheck_emit_drops_for_depth(FnCheck *fc, unsigned min_depth) {
    size_t i = fc->fn->local_count;
    while (i > 0) {
        i--;
        if (fc->fn->locals[i].is_owned &&
            fc->fn->locals[i].type.kind == DUST_STYPE_BUF &&
            !fc->fn->locals[i].moved &&
            fc->fn->locals[i].scope_depth >= min_depth) {
            if (!fncheck_emit_drop(fc, i)) {
                return false;
            }
        }
    }
    return true;
}

/* Emits E3040 for every owned, still-alive linear local whose declaration
 * depth is >= min_depth. Linear values are never auto-dropped; the checker
 * requires an explicit consuming call or forget() at every exit. */
static bool fncheck_check_linear_for_depth(FnCheck *fc, unsigned min_depth) {
    size_t i = fc->fn->local_count;
    while (i > 0) {
        i--;
        DustHirLocal *local = &fc->fn->locals[i];
        if (local->is_owned && local->type.kind == DUST_STYPE_HANDLE &&
            !local->linear_consumed && !local->linear_checked &&
            local->scope_depth >= min_depth) {
            checker_error(fc->c, local->span, DUST_E_MISSING_LINEAR,
                          "linear value '%s' must be consumed exactly once at every exit; use a disposing call or forget()",
                          local->name);
            local->linear_checked = true;
        }
    }
    return true;
}

static bool fncheck_push_loop_scope(FnCheck *fc, unsigned depth) {
    unsigned *next;
    size_t new_cap;
    if (fc->loop_scope_count == fc->loop_scope_cap) {
        new_cap = fc->loop_scope_cap == 0 ? 4 : fc->loop_scope_cap * 2;
        if (new_cap < fc->loop_scope_cap) {
            checker_oom(fc->c, fc->fn->span);
            return false;
        }
        next = dust_realloc_array(fc->loop_scopes, new_cap,
                                  sizeof(*fc->loop_scopes));
        if (next == NULL) {
            checker_oom(fc->c, fc->fn->span);
            return false;
        }
        fc->loop_scopes = next;
        fc->loop_scope_cap = new_cap;
    }
    fc->loop_scopes[fc->loop_scope_count++] = depth;
    return true;
}

static void fncheck_pop_loop_scope(FnCheck *fc) {
    if (fc->loop_scope_count != 0) {
        fc->loop_scope_count--;
    }
}

static unsigned fncheck_current_loop_scope(FnCheck *fc) {
    if (fc->loop_scope_count != 0) {
        return fc->loop_scopes[fc->loop_scope_count - 1];
    }
    return 0;
}

static DustHirExpr *check_expr(Checker *c, FnCheck *fc,
                               const DustExpr *expr, DustSemType expected);

static bool is_int_literal(const DustExpr *expr) {
    return expr != NULL && expr->kind == DUST_EXPR_INT;
}

static DustHirExpr *make_int_expr(Checker *c, DustSemType type, uint64_t bits,
                                  DustSpan span) {
    DustHirExpr *expr = dust_hir_expr_new(DUST_HIR_INT, type, span);
    if (expr == NULL) {
        checker_oom(c, span);
        return NULL;
    }
    expr->as.int_lit.bits = bits & type_mask(type);
    return expr;
}

static DustHirExpr *check_int_literal(Checker *c, DustSemType expected,
                                      const DustExpr *expr) {
    DustSemType type;
    if (expected.kind == DUST_STYPE_ERROR) {
        type = dust_sem_type_make(DUST_STYPE_I32);
    } else if (dust_sem_type_is_integer(expected)) {
        type = expected;
    } else {
        checker_error(c, expr->span, DUST_E_TYPE_MISMATCH,
                      "integer literal is not compatible with type %s",
                      dust_sem_type_name(expected));
        type = dust_sem_type_make(DUST_STYPE_I32);
    }
    if (!positive_literal_fits(type, expr->as.int_lit.value,
                               expr->as.int_lit.overflow,
                               type_max_positive(type))) {
        checker_error(c, expr->span, DUST_E_LITERAL_RANGE,
                      "integer literal does not fit in %s",
                      dust_sem_type_name(type));
    }
    return make_int_expr(c, type, expr->as.int_lit.value, expr->span);
}

/* Resolve a borrowable lvalue (local, array element, or struct field) to its
 * base local slot and value type. Only these lvalue shapes are supported. */
static DustSemType borrow_lvalue(Checker *c, FnCheck *fc,
                                 const DustExpr *target, size_t *base_slot) {
    size_t slot;
    const char *name;
    *base_slot = SIZE_MAX;
    if (target == NULL) {
        checker_error(c, (DustSpan){ 0, 0, 0 }, DUST_E_BAD_ASSIGN,
                      "borrow target is missing");
        return no_expected();
    }
    if (target->kind == DUST_EXPR_IDENT) {
        name = target->as.ident.name;
        slot = fncheck_lookup_local(fc, name);
        if (slot == SIZE_MAX) {
            checker_error(c, target->span, DUST_E_UNRESOLVED,
                          "unresolved borrow target '%s'", name);
            return no_expected();
        }
        *base_slot = slot;
        return fc->fn->locals[slot].type;
    }
    if (target->kind == DUST_EXPR_INDEX &&
        target->as.index.base != NULL &&
        target->as.index.base->kind == DUST_EXPR_IDENT) {
        name = target->as.index.base->as.ident.name;
        slot = fncheck_lookup_local(fc, name);
        if (slot == SIZE_MAX) {
            checker_error(c, target->as.index.base->span, DUST_E_UNRESOLVED,
                          "unresolved borrow target '%s'", name);
            return no_expected();
        }
        {
            DustSemType base = fc->fn->locals[slot].type;
            if (!dust_sem_type_is_array(base) && !dust_sem_type_is_slice(base)) {
                checker_error(c, target->span, DUST_E_TYPE_MISMATCH,
                              "'%s' is not an array or slice", name);
                return no_expected();
            }
            *base_slot = slot;
            return dust_sem_type_is_array(base) ? dust_sem_type_array_elem(base)
                                                : dust_sem_type_slice_elem(base);
        }
    }
    if (target->kind == DUST_EXPR_FIELD &&
        target->as.field.base != NULL &&
        target->as.field.base->kind == DUST_EXPR_IDENT) {
        name = target->as.field.base->as.ident.name;
        slot = fncheck_lookup_local(fc, name);
        if (slot == SIZE_MAX) {
            checker_error(c, target->as.field.base->span, DUST_E_UNRESOLVED,
                          "unresolved borrow target '%s'", name);
            return no_expected();
        }
        {
            DustSemType base = fc->fn->locals[slot].type;
            const DustHirStruct *st;
            size_t fi;
            if (base.kind != DUST_STYPE_STRUCT) {
                checker_error(c, target->span, DUST_E_TYPE_MISMATCH,
                              "'%s' is not a struct", name);
                return no_expected();
            }
            st = dust_hir_find_struct(c->program, base.struct_id);
            if (st == NULL) {
                checker_error(c, target->span, DUST_E_TYPE_MISMATCH,
                              "unknown struct identity");
                return no_expected();
            }
            fi = struct_field_index(st, target->as.field.field);
            if (fi == SIZE_MAX) {
                checker_error(c, target->span, DUST_E_TYPE_MISMATCH,
                              "struct has no field '%s'",
                              target->as.field.field);
                return no_expected();
            }
            *base_slot = slot;
            return st->fields[fi].type;
        }
    }
    checker_error(c, target->span, DUST_E_BAD_ASSIGN,
                  "borrow target must be a local, array element, or struct field");
    return no_expected();
}

static DustHirExpr *check_unary(Checker *c, FnCheck *fc,
                                const DustExpr *expr, DustSemType expected) {
    DustTokenKind op = expr->as.unary.op;
    const DustExpr *operand_ast = expr->as.unary.operand;
    if (op == DUST_TOK_AMP) {
        bool is_mut = expr->as.unary.is_mut;
        size_t slot = SIZE_MAX;
        DustSemType target_type = borrow_lvalue(c, fc, operand_ast, &slot);
        DustHirExpr *result;
        (void)expected;
        if (target_type.kind == DUST_STYPE_ERROR) {
            return error_expr(c, expr->span);
        }
        if (target_type.kind == DUST_STYPE_BUF ||
            target_type.kind == DUST_STYPE_CAP_FS ||
            target_type.kind == DUST_STYPE_CAP_ARGS ||
            target_type.kind == DUST_STYPE_UNIT) {
            checker_error(c, operand_ast->span, DUST_E_UNSUPPORTED_TYPE,
                          "reference to type %s is not supported",
                          dust_sem_type_name(target_type));
            return error_expr(c, expr->span);
        }
        if (!fncheck_take_borrow(fc, slot, is_mut, expr->span)) {
            return error_expr(c, expr->span);
        }
        result = dust_hir_expr_new(DUST_HIR_UNARY,
                                   dust_sem_type_ref(target_type, is_mut),
                                   expr->span);
        if (result == NULL) {
            checker_oom(c, expr->span);
            return NULL;
        }
        {
            /* Store a checker-only operand so HIR dump/lowering never sees a
             * NULL child. The backend still rejects reference values. */
            const DustHirLocal *base = &fc->fn->locals[slot];
            DustHirExpr *operand = dust_hir_expr_new(
                DUST_HIR_LOCAL, base->type, operand_ast->span);
            if (operand == NULL) {
                dust_hir_expr_free(result);
                checker_oom(c, expr->span);
                return NULL;
            }
            operand->as.local.slot = slot;
            operand->as.local.name =
                dust_strndup(base->name, strlen(base->name));
            if (operand->as.local.name == NULL) {
                dust_hir_expr_free(operand);
                dust_hir_expr_free(result);
                checker_oom(c, expr->span);
                return NULL;
            }
            result->as.unary.op = op;
            result->as.unary.operand = operand;
            result->as.unary.is_mut = is_mut;
            result->region_depth = fc->scope_count;
        }
        return result;
    }
    if (op == DUST_TOK_STAR) {
        checker_error(c, expr->span, DUST_E_UNSUPPORTED_TYPE,
                      "dereference expressions are not supported by this subset");
        return error_expr(c, expr->span);
    }
    if (op == DUST_TOK_BANG) {
        DustHirExpr *operand = check_expr(c, fc, operand_ast,
                                          dust_sem_type_make(DUST_STYPE_BOOL));
        DustHirExpr *result;
        if (operand == NULL) return NULL;
        if (operand->type.kind != DUST_STYPE_BOOL &&
            operand->type.kind != DUST_STYPE_ERROR) {
            checker_error(c, operand_ast->span, DUST_E_TYPE_MISMATCH,
                          "operator ! requires bool, found %s",
                          dust_sem_type_name(operand->type));
        }
        result = dust_hir_expr_new(DUST_HIR_UNARY,
                                   dust_sem_type_make(DUST_STYPE_BOOL),
                                   expr->span);
        if (result == NULL) {
            dust_hir_expr_free(operand);
            checker_oom(c, expr->span);
            return NULL;
        }
        result->as.unary.op = op;
        result->as.unary.operand = operand;
        return result;
    }
    if (op == DUST_TOK_MINUS && is_int_literal(operand_ast)) {
        DustSemType type;
        uint64_t magnitude = operand_ast->as.int_lit.value;
        if (expected.kind == DUST_STYPE_ERROR) {
            type = dust_sem_type_make(DUST_STYPE_I32);
        } else if (dust_sem_type_is_integer(expected) &&
                   dust_sem_type_is_signed(expected)) {
            type = expected;
        } else {
            checker_error(c, expr->span, DUST_E_BAD_OPERATOR,
                          "unary - requires a signed integer type");
            return error_expr(c, expr->span);
        }
        if (!positive_literal_fits(type, magnitude,
                                   operand_ast->as.int_lit.overflow,
                                   type_min_magnitude(type))) {
            checker_error(c, operand_ast->span, DUST_E_LITERAL_RANGE,
                          "negative literal does not fit in %s",
                          dust_sem_type_name(type));
        }
        return make_int_expr(c, type, (uint64_t)0 - magnitude, expr->span);
    }
    if (op == DUST_TOK_MINUS || op == DUST_TOK_TILDE) {
        DustSemType operand_expected = no_expected();
        DustSemType result_type;
        DustHirExpr *operand;
        DustHirExpr *result;
        if (dust_sem_type_is_integer(expected)) {
            operand_expected = expected;
        }
        operand = check_expr(c, fc, operand_ast, operand_expected);
        if (operand == NULL) return NULL;
        result_type = operand->type;
        if (!dust_sem_type_is_integer(result_type) &&
            result_type.kind != DUST_STYPE_ERROR) {
            checker_error(c, operand_ast->span, DUST_E_BAD_OPERATOR,
                          "operator %s requires an integer operand",
                          dust_token_kind_name(op));
        }
        if (op == DUST_TOK_MINUS &&
            dust_sem_type_is_integer(result_type) &&
            !dust_sem_type_is_signed(result_type)) {
            checker_error(c, operand_ast->span, DUST_E_BAD_OPERATOR,
                          "unary - requires a signed integer type");
        }
        result = dust_hir_expr_new(DUST_HIR_UNARY, result_type, expr->span);
        if (result == NULL) {
            dust_hir_expr_free(operand);
            checker_oom(c, expr->span);
            return NULL;
        }
        result->as.unary.op = op;
        result->as.unary.operand = operand;
        return result;
    }
    checker_error(c, expr->span, DUST_E_BAD_OPERATOR,
                  "unsupported unary operator");
    return error_expr(c, expr->span);
}

static bool is_comparison_op(DustTokenKind op) {
    return op == DUST_TOK_EQEQ || op == DUST_TOK_NE || op == DUST_TOK_LT ||
           op == DUST_TOK_LE || op == DUST_TOK_GT || op == DUST_TOK_GE;
}

static bool is_logical_op(DustTokenKind op) {
    return op == DUST_TOK_ANDAND || op == DUST_TOK_OROR;
}

static bool is_arithmetic_op(DustTokenKind op) {
    return op == DUST_TOK_PLUS || op == DUST_TOK_MINUS ||
           op == DUST_TOK_STAR || op == DUST_TOK_SLASH ||
           op == DUST_TOK_PERCENT;
}

static bool is_bitwise_op(DustTokenKind op) {
    return op == DUST_TOK_AMP || op == DUST_TOK_PIPE ||
           op == DUST_TOK_CARET || op == DUST_TOK_SHL || op == DUST_TOK_SHR;
}

static DustHirExpr *make_binary(Checker *c, DustTokenKind op,
                                DustSemType type, DustHirExpr *lhs,
                                DustHirExpr *rhs, DustSpan span) {
    DustHirExpr *result = dust_hir_expr_new(DUST_HIR_BINARY, type, span);
    if (result == NULL) {
        dust_hir_expr_free(lhs);
        dust_hir_expr_free(rhs);
        checker_oom(c, span);
        return NULL;
    }
    result->as.binary.op = op;
    result->as.binary.lhs = lhs;
    result->as.binary.rhs = rhs;
    return result;
}

static DustHirExpr *check_binary(Checker *c, FnCheck *fc,
                                 const DustExpr *expr, DustSemType expected) {
    DustTokenKind op = expr->as.binary.op;
    const DustExpr *lhs_ast = expr->as.binary.lhs;
    const DustExpr *rhs_ast = expr->as.binary.rhs;
    DustHirExpr *lhs;
    DustHirExpr *rhs;
    DustSemType result_type;
    if (is_logical_op(op)) {
        lhs = check_expr(c, fc, lhs_ast, dust_sem_type_make(DUST_STYPE_BOOL));
        rhs = check_expr(c, fc, rhs_ast, dust_sem_type_make(DUST_STYPE_BOOL));
        if (lhs == NULL || rhs == NULL) {
            dust_hir_expr_free(lhs);
            dust_hir_expr_free(rhs);
            return NULL;
        }
        if ((lhs->type.kind != DUST_STYPE_BOOL &&
             lhs->type.kind != DUST_STYPE_ERROR) ||
            (rhs->type.kind != DUST_STYPE_BOOL &&
             rhs->type.kind != DUST_STYPE_ERROR)) {
            checker_error(c, expr->span, DUST_E_BAD_OPERATOR,
                          "logical operator requires bool operands");
        }
        return make_binary(c, op, dust_sem_type_make(DUST_STYPE_BOOL),
                           lhs, rhs, expr->span);
    }
    if (is_comparison_op(op)) {
        if (is_int_literal(lhs_ast) && !is_int_literal(rhs_ast)) {
            rhs = check_expr(c, fc, rhs_ast, no_expected());
            lhs = check_expr(c, fc, lhs_ast, rhs != NULL ? rhs->type
                                                         : no_expected());
        } else {
            lhs = check_expr(c, fc, lhs_ast, no_expected());
            rhs = check_expr(c, fc, rhs_ast, lhs != NULL ? lhs->type
                                                         : no_expected());
        }
        if (lhs == NULL || rhs == NULL) {
            dust_hir_expr_free(lhs);
            dust_hir_expr_free(rhs);
            return NULL;
        }
        if (!dust_sem_type_equal(lhs->type, rhs->type) &&
            lhs->type.kind != DUST_STYPE_ERROR &&
            rhs->type.kind != DUST_STYPE_ERROR) {
            checker_error(c, expr->span, DUST_E_TYPE_MISMATCH,
                          "comparison operands have different types: %s and %s",
                          dust_sem_type_name(lhs->type),
                          dust_sem_type_name(rhs->type));
        }
        if (lhs->type.kind == DUST_STYPE_STR &&
            rhs->type.kind == DUST_STYPE_STR) {
            checker_error(c, expr->span, DUST_E_BAD_OPERATOR,
                          "string comparison is not supported by the typed subset");
        }
        if (dust_sem_type_is_array(lhs->type) ||
            dust_sem_type_is_array(rhs->type) ||
            dust_sem_type_is_slice(lhs->type) ||
            dust_sem_type_is_slice(rhs->type)) {
            checker_error(c, expr->span, DUST_E_BAD_OPERATOR,
                          "array/slice comparison is not supported by the typed subset");
        }
        if (op != DUST_TOK_EQEQ && op != DUST_TOK_NE) {
            if (!dust_sem_type_is_integer(lhs->type) &&
                lhs->type.kind != DUST_STYPE_ERROR) {
                checker_error(c, expr->span, DUST_E_BAD_OPERATOR,
                              "ordering comparison requires integer operands");
            }
        }
        return make_binary(c, op, dust_sem_type_make(DUST_STYPE_BOOL),
                           lhs, rhs, expr->span);
    }
    if (is_arithmetic_op(op) || is_bitwise_op(op)) {
        DustSemType operand_expected = no_expected();
        if (dust_sem_type_is_integer(expected)) {
            operand_expected = expected;
        }
        if (operand_expected.kind == DUST_STYPE_ERROR &&
            is_int_literal(lhs_ast) && !is_int_literal(rhs_ast)) {
            rhs = check_expr(c, fc, rhs_ast, no_expected());
            if (rhs != NULL && dust_sem_type_is_integer(rhs->type)) {
                operand_expected = rhs->type;
            }
            lhs = check_expr(c, fc, lhs_ast, operand_expected);
        } else {
            lhs = check_expr(c, fc, lhs_ast, operand_expected);
            rhs = check_expr(c, fc, rhs_ast,
                             lhs != NULL && dust_sem_type_is_integer(lhs->type)
                                 ? lhs->type
                                 : no_expected());
        }
        if (lhs == NULL || rhs == NULL) {
            dust_hir_expr_free(lhs);
            dust_hir_expr_free(rhs);
            return NULL;
        }
        result_type = lhs->type;
        if ((!dust_sem_type_is_integer(lhs->type) &&
             lhs->type.kind != DUST_STYPE_ERROR) ||
            (!dust_sem_type_is_integer(rhs->type) &&
             rhs->type.kind != DUST_STYPE_ERROR)) {
            checker_error(c, expr->span, DUST_E_BAD_OPERATOR,
                          "operator %s requires integer operands",
                          dust_token_kind_name(op));
        }
        if (!dust_sem_type_equal(lhs->type, rhs->type) &&
            lhs->type.kind != DUST_STYPE_ERROR &&
            rhs->type.kind != DUST_STYPE_ERROR) {
            checker_error(c, expr->span, DUST_E_TYPE_MISMATCH,
                          "operator operands have different types: %s and %s",
                          dust_sem_type_name(lhs->type),
                          dust_sem_type_name(rhs->type));
        }
        if ((op == DUST_TOK_SLASH || op == DUST_TOK_PERCENT) &&
            is_int_literal(rhs_ast) && rhs_ast->as.int_lit.value == 0) {
            checker_error(c, rhs_ast->span, DUST_E_DIV_ZERO,
                          "division by zero in constant operand");
        }
        if ((op == DUST_TOK_SHL || op == DUST_TOK_SHR) &&
            is_int_literal(rhs_ast) &&
            dust_sem_type_is_integer(result_type) &&
            rhs_ast->as.int_lit.value >= dust_sem_type_bits(result_type)) {
            checker_error(c, rhs_ast->span, DUST_E_BAD_OPERATOR,
                          "shift count exceeds %u-bit operand width",
                          dust_sem_type_bits(result_type));
        }
        return make_binary(c, op, result_type, lhs, rhs, expr->span);
    }
    checker_error(c, expr->span, DUST_E_BAD_OPERATOR,
                  "unsupported binary operator");
    return error_expr(c, expr->span);
}

static bool file_imports_module(const DustFile *file, const char *name) {
    size_t i;
    if (file == NULL) {
        return false;
    }
    for (i = 0; i < file->import_count; i++) {
        if (strcmp(file->imports[i]->name, name) == 0) {
            return true;
        }
    }
    return false;
}

/* Resolves a qualified `module.item` reference through the export table.
 * Visibility is enforced here: only items marked `pub` in their defining
 * module are reachable from another module. */
static Symbol *resolve_module_member(Checker *c, const char *module_name,
                                     const char *item_name, DustSpan module_span,
                                     DustSpan ref_span) {
    char key[512];
    Symbol *sym;
    int n;
    if (!c->multi || c->current_module == NULL) {
        checker_error(c, ref_span, DUST_E_UNSUPPORTED_TYPE,
                      "qualified module references require module loading");
        return NULL;
    }
    if (!file_imports_module(c->file, module_name)) {
        checker_error(c, module_span, DUST_E_MODULE_MISSING,
                      "module '%s' is not imported", module_name);
        return NULL;
    }
    n = snprintf(key, sizeof(key), "%s$%s", module_name, item_name);
    if (n <= 0 || (size_t)n >= sizeof(key)) {
        checker_error(c, ref_span, DUST_E_INTERNAL,
                      "module reference name is too long");
        return NULL;
    }
    sym = find_symbol_raw(c, key);
    if (sym == NULL) {
        checker_error(c, ref_span, DUST_E_UNRESOLVED,
                      "module '%s' has no item '%s'", module_name, item_name);
        return NULL;
    }
    if (sym->item != NULL && !sym->item->is_pub) {
        checker_error(c, ref_span, DUST_E_MODULE_PRIVATE,
                      "'%s.%s' is private to module '%s'", module_name,
                      item_name, module_name);
        return NULL;
    }
    return sym;
}

/* S06-T02 initial subset: only owning byte buffers move. The consuming
 * builtins (buf_push, buf_free) transfer ownership of their Buf argument;
 * every other builtin and user function keeps the current by-value/borrow
 * convention for Buf in this subset. */
static bool builtin_consumes_arg(DustBuiltin builtin, size_t arg_index) {
    return arg_index == 0 &&
           (builtin == DUST_BUILTIN_BUF_PUSH ||
            builtin == DUST_BUILTIN_BUF_FREE ||
            builtin == DUST_BUILTIN_HANDLE_DISPOSE ||
            builtin == DUST_BUILTIN_FORGET);
}

static DustHirExpr *check_call(Checker *c, FnCheck *fc,
                               const DustExpr *expr) {
    const DustExpr *callee = expr->as.call.callee;
    Symbol *sym;
    DustHirExpr *call;
    const char *callee_name;
    size_t i;
    if (callee == NULL) {
        checker_error(c, expr->span, DUST_E_UNSUPPORTED_TYPE,
                      "only direct calls to named functions are supported");
        return error_expr(c, expr->span);
    }
    if (callee->kind == DUST_EXPR_IDENT) {
        callee_name = callee->as.ident.name;
        sym = find_symbol(c, callee_name);
        if (sym == NULL) {
            checker_error(c, callee->span, DUST_E_UNRESOLVED,
                          "unresolved function '%s'", callee_name);
            return error_expr(c, expr->span);
        }
    } else if (callee->kind == DUST_EXPR_FIELD &&
               callee->as.field.base != NULL &&
               callee->as.field.base->kind == DUST_EXPR_IDENT) {
        callee_name = callee->as.field.field;
        sym = resolve_module_member(c, callee->as.field.base->as.ident.name,
                                    callee_name, callee->as.field.base->span,
                                    callee->span);
        if (sym == NULL) {
            return error_expr(c, expr->span);
        }
    } else {
        checker_error(c, expr->span, DUST_E_UNSUPPORTED_TYPE,
                      "only direct calls to named functions are supported");
        return error_expr(c, expr->span);
    }
    if (sym->kind != SYM_FN && sym->kind != SYM_BUILTIN) {
        checker_error(c, callee->span, DUST_E_CALL_TARGET,
                      "'%s' is not a function", callee_name);
        return error_expr(c, expr->span);
    }
    call = dust_hir_expr_new(DUST_HIR_CALL, sym->type, expr->span);
    if (call == NULL) {
        checker_oom(c, expr->span);
        return NULL;
    }
    call->as.call.is_builtin = sym->kind == SYM_BUILTIN;
    call->as.call.function_index = sym->hir_index;
    call->as.call.builtin = sym->builtin;
    if (expr->as.call.arg_count != sym->param_count) {
        checker_error(c, expr->span, DUST_E_ARG_COUNT,
                      "call to '%s' expects %zu argument(s), found %zu",
                      sym->name, sym->param_count, expr->as.call.arg_count);
    }
    for (i = 0; i < expr->as.call.arg_count; i++) {
        DustSemType expected = i < sym->param_count ? sym->params[i]
                                                    : no_expected();
        DustHirExpr *arg = check_expr(c, fc, expr->as.call.args[i], expected);
        if (arg == NULL) {
            dust_hir_expr_free(call);
            return NULL;
        }
        if (i < sym->param_count &&
            !dust_sem_type_equal(arg->type, sym->params[i]) &&
            arg->type.kind != DUST_STYPE_ERROR) {
            checker_error(c, arg->span, DUST_E_TYPE_MISMATCH,
                          "argument %zu of '%s' expects %s, found %s",
                          i + 1, sym->name,
                          dust_sem_type_name(sym->params[i]),
                          dust_sem_type_name(arg->type));
        }
        if (sym->kind == SYM_BUILTIN && sym->builtin == DUST_BUILTIN_FORGET &&
            arg->type.kind != DUST_STYPE_HANDLE &&
            arg->type.kind != DUST_STYPE_ERROR) {
            checker_error(c, arg->span, DUST_E_LINEAR_FORGET,
                          "'forget' requires a linear value, found %s",
                          dust_sem_type_name(arg->type));
        }
        if (arg->kind == DUST_HIR_LOCAL &&
            !dust_sem_type_is_copy(arg->type)) {
            bool consumes =
                (sym->kind == SYM_BUILTIN &&
                 builtin_consumes_arg(sym->builtin, i)) ||
                (sym->kind == SYM_FN && i < sym->param_count &&
                 sym->param_is_own != NULL && sym->param_is_own[i]);
            if (consumes &&
                fncheck_require_moveable(fc, arg->as.local.slot, arg->span)) {
                fncheck_mark_local_moved(fc, arg->as.local.slot, arg->span);
            }
        }
        if (!dust_hir_call_add_arg(call, arg)) {
            dust_hir_expr_free(arg);
            dust_hir_expr_free(call);
            checker_oom(c, expr->span);
            return NULL;
        }
    }
    if (!sym->signature_valid) {
        call->type = no_expected();
    }
    return call;
}

static DustHirExpr *check_expr(Checker *c, FnCheck *fc,
                               const DustExpr *expr, DustSemType expected) {
    if (expr == NULL) {
        return error_expr(c, (DustSpan){ 0, 0, 0 });
    }
    switch (expr->kind) {
        case DUST_EXPR_INT:
            return check_int_literal(c, expected, expr);
        case DUST_EXPR_BOOL: {
            DustHirExpr *result;
            if (has_expected(expected) &&
                expected.kind != DUST_STYPE_BOOL) {
                checker_error(c, expr->span, DUST_E_TYPE_MISMATCH,
                              "bool literal is not compatible with type %s",
                              dust_sem_type_name(expected));
            }
            result = dust_hir_expr_new(DUST_HIR_BOOL,
                                       dust_sem_type_make(DUST_STYPE_BOOL),
                                       expr->span);
            if (result == NULL) {
                checker_oom(c, expr->span);
                return NULL;
            }
            result->as.bool_lit.value = expr->as.bool_lit.value;
            return result;
        }
        case DUST_EXPR_STRING: {
            DustHirExpr *result;
            if (has_expected(expected) && expected.kind != DUST_STYPE_STR) {
                checker_error(c, expr->span, DUST_E_TYPE_MISMATCH,
                              "string literal is not compatible with type %s",
                              dust_sem_type_name(expected));
            }
            result = dust_hir_expr_new(DUST_HIR_STRING,
                                       dust_sem_type_make(DUST_STYPE_STR),
                                       expr->span);
            if (result == NULL) {
                checker_oom(c, expr->span);
                return NULL;
            }
            result->as.string_lit.bytes = dust_strndup(
                expr->as.string_lit.bytes, expr->as.string_lit.len);
            if (result->as.string_lit.bytes == NULL) {
                dust_hir_expr_free(result);
                checker_oom(c, expr->span);
                return NULL;
            }
            result->as.string_lit.len = expr->as.string_lit.len;
            return result;
        }
        case DUST_EXPR_IDENT: {
            const char *name = expr->as.ident.name;
            size_t slot = fncheck_lookup_local(fc, name);
            Symbol *sym;
            if (slot != SIZE_MAX) {
                const DustHirLocal *local = &fc->fn->locals[slot];
                DustHirExpr *result;
                if (fncheck_local_is_moved(fc, slot) && !dust_sem_type_is_copy(local->type)) {
                    checker_error(c, expr->span, DUST_E_USE_AFTER_MOVE,
                                  "value of '%s' was moved and cannot be used again",
                                  name);
                    if (c->diags->count != 0 &&
                        (local->moved_span.start != 0 ||
                         local->moved_span.end != 0 ||
                         local->moved_span.file_id != 0)) {
                        (void)dust_diag_note(
                            &c->diags->items[c->diags->count - 1],
                            "value moved here");
                    }
                    return error_expr(c, expr->span);
                }
                if (!fncheck_check_read(fc, slot, expr->span)) {
                    return error_expr(c, expr->span);
                }
                result = dust_hir_expr_new(
                    DUST_HIR_LOCAL, local->type, expr->span);
                if (result == NULL) {
                    checker_oom(c, expr->span);
                    return NULL;
                }
                result->as.local.slot = slot;
                result->as.local.name = dust_strndup(name, strlen(name));
                if (result->as.local.name == NULL) {
                    dust_hir_expr_free(result);
                    checker_oom(c, expr->span);
                    return NULL;
                }
                return result;
            }
            sym = find_symbol(c, name);
            if (sym != NULL && sym->kind == SYM_CONST) {
                DustHirExpr *result;
                if (!sym->const_evaluated) {
                    checker_error(c, expr->span, DUST_E_CONST_EVAL,
                                  "constant '%s' is used before it is defined",
                                  name);
                    return error_expr(c, expr->span);
                }
                if (sym->type.kind == DUST_STYPE_BOOL) {
                    result = dust_hir_expr_new(DUST_HIR_BOOL, sym->type,
                                               expr->span);
                    if (result == NULL) {
                        checker_oom(c, expr->span);
                        return NULL;
                    }
                    result->as.bool_lit.value = sym->const_bits != 0;
                    return result;
                }
                return make_int_expr(c, sym->type, sym->const_bits, expr->span);
            }
            checker_error(c, expr->span, DUST_E_UNRESOLVED,
                          "unresolved name '%s'", name);
            return error_expr(c, expr->span);
        }
        case DUST_EXPR_UNARY:
            return check_unary(c, fc, expr, expected);
        case DUST_EXPR_BINARY:
            return check_binary(c, fc, expr, expected);
        case DUST_EXPR_CALL:
            return check_call(c, fc, expr);
        case DUST_EXPR_GROUP:
            return check_expr(c, fc, expr->as.group.inner, expected);
        case DUST_EXPR_ASSIGN:
            checker_error(c, expr->span, DUST_E_BAD_ASSIGN,
                          "assignment is only supported as a statement in the typed subset");
            return error_expr(c, expr->span);
        case DUST_EXPR_FLOAT:
            checker_error(c, expr->span, DUST_E_UNSUPPORTED_TYPE,
                          "floating-point literals are not supported by the typed subset");
            return error_expr(c, expr->span);
        case DUST_EXPR_CHAR:
            checker_error(c, expr->span, DUST_E_UNSUPPORTED_TYPE,
                          "character literals are not supported by the typed subset");
            return error_expr(c, expr->span);
        case DUST_EXPR_ARRAY: {
            DustSemType elem_type = no_expected();
            DustHirExpr *array;
            size_t i;
            if (expr->as.array.count == 0) {
                checker_error(c, expr->span, DUST_E_UNSUPPORTED_TYPE,
                              "empty array literals are not supported");
                return error_expr(c, expr->span);
            }
            if (expr->as.array.count > UINT32_MAX) {
                checker_error(c, expr->span, DUST_E_UNSUPPORTED_TYPE,
                              "array literal is too long");
                return error_expr(c, expr->span);
            }
            if (has_expected(expected)) {
                if (!dust_sem_type_is_array(expected)) {
                    checker_error(c, expr->span, DUST_E_TYPE_MISMATCH,
                                  "array literal is not compatible with type %s",
                                  dust_sem_type_name(expected));
                    return error_expr(c, expr->span);
                }
                elem_type = dust_sem_type_array_elem(expected);
                if (expected.array_len != expr->as.array.count) {
                    checker_error(c, expr->span, DUST_E_TYPE_MISMATCH,
                                  "array literal has %zu elements, expected %u",
                                  expr->as.array.count, expected.array_len);
                }
            }
            array = dust_hir_expr_new(DUST_HIR_ARRAY,
                                      dust_sem_type_array(
                                          elem_type.kind,
                                          (uint32_t)expr->as.array.count),
                                      expr->span);
            if (array == NULL) {
                checker_oom(c, expr->span);
                return NULL;
            }
            for (i = 0; i < expr->as.array.count; i++) {
                DustHirExpr *element = check_expr(c, fc,
                                                  expr->as.array.elements[i],
                                                  elem_type);
                if (element == NULL) {
                    dust_hir_expr_free(array);
                    return NULL;
                }
                if (elem_type.kind == DUST_STYPE_ERROR) {
                    elem_type = element->type;
                    if (!dust_sem_type_is_integer(elem_type) &&
                        elem_type.kind != DUST_STYPE_BOOL) {
                        checker_error(c, element->span,
                                      DUST_E_UNSUPPORTED_TYPE,
                                      "array element type %s is not supported",
                                      dust_sem_type_name(elem_type));
                        elem_type = no_expected();
                    }
                    array->type = dust_sem_type_array(
                        elem_type.kind, (uint32_t)expr->as.array.count);
                } else if (!dust_sem_type_equal(element->type, elem_type) &&
                           element->type.kind != DUST_STYPE_ERROR) {
                    checker_error(c, element->span, DUST_E_TYPE_MISMATCH,
                                  "array element expects %s, found %s",
                                  dust_sem_type_name(elem_type),
                                  dust_sem_type_name(element->type));
                }
                if (!dust_hir_array_add(array, element)) {
                    dust_hir_expr_free(element);
                    dust_hir_expr_free(array);
                    checker_oom(c, expr->span);
                    return NULL;
                }
            }
            return array;
        }
        case DUST_EXPR_INDEX: {
            const DustExpr *base = expr->as.index.base;
            size_t slot;
            DustSemType base_type;
            DustSemType elem_type;
            DustHirExpr *index;
            DustHirExpr *result;
            if (base == NULL || base->kind != DUST_EXPR_IDENT) {
                checker_error(c, expr->span, DUST_E_UNSUPPORTED_TYPE,
                              "indexing is supported only on array locals");
                return error_expr(c, expr->span);
            }
            slot = fncheck_lookup_local(fc, base->as.ident.name);
            if (slot == SIZE_MAX) {
                checker_error(c, base->span, DUST_E_UNRESOLVED,
                              "unresolved array local '%s'",
                              base->as.ident.name);
                return error_expr(c, expr->span);
            }
            base_type = fc->fn->locals[slot].type;
            if (!dust_sem_type_is_array(base_type) &&
                !dust_sem_type_is_slice(base_type)) {
                checker_error(c, base->span, DUST_E_TYPE_MISMATCH,
                              "'%s' is not an array or slice", base->as.ident.name);
                return error_expr(c, expr->span);
            }
            index = check_expr(c, fc, expr->as.index.index, no_expected());
            if (index == NULL) return NULL;
            if (!dust_sem_type_is_integer(index->type) &&
                index->type.kind != DUST_STYPE_ERROR) {
                checker_error(c, expr->as.index.index->span,
                              DUST_E_TYPE_MISMATCH,
                              "array index must be an integer, found %s",
                              dust_sem_type_name(index->type));
            }
            if (dust_sem_type_is_slice(base_type)) {
                elem_type = dust_sem_type_slice_elem(base_type);
            } else {
                elem_type = dust_sem_type_array_elem(base_type);
            }
            result = dust_hir_expr_new(DUST_HIR_INDEX, elem_type, expr->span);
            if (result == NULL) {
                dust_hir_expr_free(index);
                checker_oom(c, expr->span);
                return NULL;
            }
            result->as.index.slot = slot;
            result->as.index.base_is_slice = dust_sem_type_is_slice(base_type);
            result->as.index.array_len = result->as.index.base_is_slice
                                              ? 0
                                              : base_type.array_len;
            result->as.index.index = index;
            return result;
        }
        case DUST_EXPR_SLICE: {
            const DustExpr *base = expr->as.slice.base;
            size_t slot;
            DustSemType base_type;
            DustSemType elem_type;
            DustHirExpr *lo = NULL;
            DustHirExpr *hi = NULL;
            DustHirExpr *result;
            if (base == NULL || base->kind != DUST_EXPR_IDENT) {
                checker_error(c, expr->span, DUST_E_UNSUPPORTED_TYPE,
                              "slicing is supported only on array/slice locals");
                return error_expr(c, expr->span);
            }
            slot = fncheck_lookup_local(fc, base->as.ident.name);
            if (slot == SIZE_MAX) {
                checker_error(c, base->span, DUST_E_UNRESOLVED,
                              "unresolved slice base '%s'",
                              base->as.ident.name);
                return error_expr(c, expr->span);
            }
            base_type = fc->fn->locals[slot].type;
            if (!dust_sem_type_is_array(base_type) &&
                !dust_sem_type_is_slice(base_type)) {
                checker_error(c, base->span, DUST_E_TYPE_MISMATCH,
                              "'%s' is not an array or slice",
                              base->as.ident.name);
                return error_expr(c, expr->span);
            }
            if (expr->as.slice.lo != NULL) {
                lo = check_expr(c, fc, expr->as.slice.lo, no_expected());
                if (lo == NULL) return NULL;
                if (!dust_sem_type_is_integer(lo->type) &&
                    lo->type.kind != DUST_STYPE_ERROR) {
                    checker_error(c, expr->as.slice.lo->span,
                                  DUST_E_TYPE_MISMATCH,
                                  "slice lower bound must be an integer, found %s",
                                  dust_sem_type_name(lo->type));
                }
            }
            if (expr->as.slice.hi != NULL) {
                hi = check_expr(c, fc, expr->as.slice.hi, no_expected());
                if (hi == NULL) {
                    dust_hir_expr_free(lo);
                    return NULL;
                }
                if (!dust_sem_type_is_integer(hi->type) &&
                    hi->type.kind != DUST_STYPE_ERROR) {
                    checker_error(c, expr->as.slice.hi->span,
                                  DUST_E_TYPE_MISMATCH,
                                  "slice upper bound must be an integer, found %s",
                                  dust_sem_type_name(hi->type));
                }
            }
            elem_type = dust_sem_type_is_slice(base_type)
                            ? dust_sem_type_slice_elem(base_type)
                            : dust_sem_type_array_elem(base_type);
            result = dust_hir_expr_new(DUST_HIR_SLICE,
                                       dust_sem_type_slice(elem_type.kind),
                                       expr->span);
            if (result == NULL) {
                dust_hir_expr_free(lo);
                dust_hir_expr_free(hi);
                checker_oom(c, expr->span);
                return NULL;
            }
            result->as.slice.slot = slot;
            result->as.slice.base_is_slice = dust_sem_type_is_slice(base_type);
            result->as.slice.array_len = result->as.slice.base_is_slice
                                             ? 0
                                             : base_type.array_len;
            result->as.slice.lo = lo;
            result->as.slice.hi = hi;
            return result;
        }
        case DUST_EXPR_CAST: {
            DustSemType target = resolve_type(c, expr->as.cast.type);
            DustHirExpr *operand = check_expr(c, fc, expr->as.cast.operand,
                                              no_expected());
            DustHirExpr *cast;
            if (operand == NULL) {
                return NULL;
            }
            if (target.kind == DUST_STYPE_ERROR ||
                !dust_sem_type_is_integer(target)) {
                if (target.kind != DUST_STYPE_ERROR) {
                    checker_error(c, expr->span, DUST_E_BAD_OPERATOR,
                                  "cast target must be an integer type");
                }
                dust_hir_expr_free(operand);
                return error_expr(c, expr->span);
            }
            if (!dust_sem_type_is_integer(operand->type) &&
                operand->type.kind != DUST_STYPE_ERROR) {
                checker_error(c, expr->span, DUST_E_BAD_OPERATOR,
                              "cast requires an integer operand, found %s",
                              dust_sem_type_name(operand->type));
            }
            cast = dust_hir_expr_new(DUST_HIR_CAST, target, expr->span);
            if (cast == NULL) {
                dust_hir_expr_free(operand);
                checker_oom(c, expr->span);
                return NULL;
            }
            cast->as.cast.operand = operand;
            return cast;
        }
        case DUST_EXPR_FIELD: {
            const DustExpr *base = expr->as.field.base;
            const char *field_name = expr->as.field.field;
            size_t slot;
            DustSemType base_type;
            const DustHirStruct *st;
            size_t field_index;
            DustHirExpr *result;
            if (base == NULL || base->kind != DUST_EXPR_IDENT) {
                checker_error(c, expr->span, DUST_E_UNSUPPORTED_TYPE,
                              "field access is supported only on struct locals");
                return error_expr(c, expr->span);
            }
            slot = fncheck_lookup_local(fc, base->as.ident.name);
            if (slot == SIZE_MAX) {
                checker_error(c, base->span, DUST_E_UNRESOLVED,
                              "unresolved struct local '%s'",
                              base->as.ident.name);
                return error_expr(c, expr->span);
            }
            base_type = fc->fn->locals[slot].type;
            if (base_type.kind != DUST_STYPE_STRUCT) {
                checker_error(c, base->span, DUST_E_TYPE_MISMATCH,
                              "'%s' is not a struct", base->as.ident.name);
                return error_expr(c, expr->span);
            }
            st = dust_hir_find_struct(c->program, base_type.struct_id);
            if (st == NULL) {
                checker_error(c, expr->span, DUST_E_TYPE_MISMATCH,
                              "unknown struct identity");
                return error_expr(c, expr->span);
            }
            field_index = struct_field_index(st, field_name);
            if (field_index == SIZE_MAX) {
                checker_error(c, expr->span, DUST_E_TYPE_MISMATCH,
                              "struct has no field '%s'", field_name);
                return error_expr(c, expr->span);
            }
            result = dust_hir_expr_new(DUST_HIR_FIELD,
                                       st->fields[field_index].type,
                                       expr->span);
            if (result == NULL) {
                checker_oom(c, expr->span);
                return NULL;
            }
            result->as.field.slot = slot;
            result->as.field.field_index = (uint32_t)field_index;
            return result;
        }
        case DUST_EXPR_ENUM_CTOR: {
            Symbol *sym = find_symbol(c, expr->as.enum_ctor.type_name);
            const DustHirEnum *en;
            DustSemType etype;
            size_t vi;
            size_t i;
            DustHirExpr *result;
            if (sym == NULL || sym->kind != SYM_ENUM) {
                checker_error(c, expr->span, DUST_E_UNKNOWN_TYPE,
                              "unknown enum type '%s'",
                              expr->as.enum_ctor.type_name != NULL
                                  ? expr->as.enum_ctor.type_name
                                  : "");
                return error_expr(c, expr->span);
            }
            en = dust_hir_find_enum(c->program, sym->enum_id);
            if (en == NULL) {
                checker_error(c, expr->span, DUST_E_INTERNAL,
                              "unknown enum identity");
                return error_expr(c, expr->span);
            }
            vi = enum_variant_index(en, expr->as.enum_ctor.variant_name);
            if (vi == SIZE_MAX) {
                checker_error(c, expr->span, DUST_E_MATCH_ARM,
                              "enum '%s' has no variant '%s'",
                              expr->as.enum_ctor.type_name,
                              expr->as.enum_ctor.variant_name);
                return error_expr(c, expr->span);
            }
            etype = dust_sem_type_enum(sym->enum_id);
            if (has_expected(expected) &&
                !dust_sem_type_equal(expected, etype)) {
                checker_error(c, expr->span, DUST_E_TYPE_MISMATCH,
                              "enum value has type %s, expected %s",
                              dust_sem_type_name(etype),
                              dust_sem_type_name(expected));
            }
            if (expr->as.enum_ctor.payload_count !=
                en->variants[vi].payload_count) {
                checker_error(c, expr->span, DUST_E_ARG_COUNT,
                              "enum variant '%s::%s' expects %zu payload value(s), found %zu",
                              expr->as.enum_ctor.type_name,
                              expr->as.enum_ctor.variant_name,
                              en->variants[vi].payload_count,
                              expr->as.enum_ctor.payload_count);
            }
            result = dust_hir_expr_new(DUST_HIR_ENUM_CTOR, etype, expr->span);
            if (result == NULL) {
                checker_oom(c, expr->span);
                return NULL;
            }
            result->as.enum_ctor.enum_id = sym->enum_id;
            result->as.enum_ctor.variant_index = (uint32_t)vi;
            for (i = 0; i < expr->as.enum_ctor.payload_count; i++) {
                DustSemType payload_expected =
                    i < en->variants[vi].payload_count
                        ? en->variants[vi].payload[i]
                        : no_expected();
                DustHirExpr *payload_value =
                    check_expr(c, fc, expr->as.enum_ctor.payload_values[i],
                               payload_expected);
                DustSpan payload_span =
                    expr->as.enum_ctor.payload_values[i]->span;
                if (payload_value == NULL) {
                    dust_hir_expr_free(result);
                    return NULL;
                }
                if (!dust_ptr_append(
                        (void ***)&result->as.enum_ctor.payload_values,
                        &result->as.enum_ctor.payload_count,
                        &result->as.enum_ctor.payload_cap, payload_value)) {
                    dust_hir_expr_free(payload_value);
                    dust_hir_expr_free(result);
                    checker_oom(c, payload_span);
                    return NULL;
                }
            }
            return result;
        }
        case DUST_EXPR_TRY: {
            DustHirExpr *operand;
            const DustHirEnum *op_enum;
            const DustHirEnum *ret_enum;
            DustSemType ret_type;
            DustSemType err_type;
            DustSemType ok_type;
            DustHirExpr *result;

            if (fc == NULL) {
                checker_error(c, expr->span, DUST_E_BAD_TRY,
                              "`?` is not allowed in a constant expression");
                return error_expr(c, expr->span);
            }
            operand = check_expr(c, fc, expr->as.try_expr.operand,
                                 no_expected());
            if (operand == NULL) {
                return NULL;
            }
            if (operand->type.kind != DUST_STYPE_ENUM) {
                checker_error(c, expr->span, DUST_E_BAD_TRY,
                              "`?` requires an enum operand, found %s",
                              dust_sem_type_name(operand->type));
                dust_hir_expr_free(operand);
                return error_expr(c, expr->span);
            }
            op_enum = dust_hir_find_enum(c->program, operand->type.enum_id);
            if (op_enum == NULL || op_enum->variant_count != 2) {
                checker_error(c, expr->span, DUST_E_BAD_TRY,
                              "`?` requires a two-variant result enum");
                dust_hir_expr_free(operand);
                return error_expr(c, expr->span);
            }
            if (op_enum->variants[0].payload_count != 1 ||
                op_enum->variants[1].payload_count != 1) {
                checker_error(c, expr->span, DUST_E_BAD_TRY,
                              "`?` requires both variants to have exactly one payload (Ok/Err style)");
                dust_hir_expr_free(operand);
                return error_expr(c, expr->span);
            }
            err_type = op_enum->variants[0].payload[0];
            ok_type = op_enum->variants[1].payload[0];

            ret_type = fc->fn->return_type;
            if (ret_type.kind != DUST_STYPE_ENUM) {
                checker_error(c, expr->span, DUST_E_BAD_TRY,
                              "`?` is only allowed in a function returning a result enum");
                dust_hir_expr_free(operand);
                return error_expr(c, expr->span);
            }
            ret_enum = dust_hir_find_enum(c->program, ret_type.enum_id);
            if (ret_enum == NULL || ret_enum->variant_count < 1 ||
                ret_enum->variants[0].payload_count != 1 ||
                !dust_sem_type_equal(ret_enum->variants[0].payload[0],
                                     err_type)) {
                checker_error(c, expr->span, DUST_E_BAD_TRY,
                              "function return enum error variant does not match operand error type %s",
                              dust_sem_type_name(err_type));
                dust_hir_expr_free(operand);
                return error_expr(c, expr->span);
            }
            if (has_expected(expected) &&
                !dust_sem_type_equal(expected, ok_type) &&
                ok_type.kind != DUST_STYPE_ERROR) {
                checker_error(c, expr->span, DUST_E_TYPE_MISMATCH,
                              "`?` yields %s, expected %s",
                              dust_sem_type_name(ok_type),
                              dust_sem_type_name(expected));
            }
            result = dust_hir_expr_new(DUST_HIR_TRY, ok_type, expr->span);
            if (result == NULL) {
                dust_hir_expr_free(operand);
                checker_oom(c, expr->span);
                return NULL;
            }
            result->as.try_expr.operand = operand;
            return result;
        }
        case DUST_EXPR_STRUCT_LIT: {
            Symbol *sym = find_symbol(c, expr->as.struct_lit.type_name);
            const DustHirStruct *st;
            DustHirExpr **ordered = NULL;
            DustHirExpr *result;
            DustSemType struct_type;
            size_t i;
            bool bad = false;
            if (sym == NULL || sym->kind != SYM_STRUCT) {
                checker_error(c, expr->span, DUST_E_UNKNOWN_TYPE,
                              "unknown struct type '%s'",
                              expr->as.struct_lit.type_name != NULL
                                  ? expr->as.struct_lit.type_name
                                  : "?");
                return error_expr(c, expr->span);
            }
            st = dust_hir_find_struct(c->program, sym->struct_id);
            if (st == NULL) {
                checker_error(c, expr->span, DUST_E_TYPE_MISMATCH,
                              "unknown struct identity");
                return error_expr(c, expr->span);
            }
            struct_type = dust_sem_type_struct(sym->struct_id);
            if (has_expected(expected) &&
                expected.kind != DUST_STYPE_ERROR &&
                !dust_sem_type_equal(expected, struct_type)) {
                checker_error(c, expr->span, DUST_E_TYPE_MISMATCH,
                              "struct literal has type %s, expected %s",
                              dust_sem_type_name(struct_type),
                              dust_sem_type_name(expected));
            }
            if (st->field_count != 0) {
                ordered = dust_alloc_array(st->field_count, sizeof(*ordered));
                if (ordered == NULL) {
                    checker_oom(c, expr->span);
                    return NULL;
                }
            }
            for (i = 0; i < st->field_count; i++) {
                ordered[i] = NULL;
            }
            for (i = 0; i < expr->as.struct_lit.count; i++) {
                const char *field_name = expr->as.struct_lit.field_names[i];
                size_t field_index = struct_field_index(st, field_name);
                DustHirExpr *value;
                if (field_index == SIZE_MAX) {
                    checker_error(c,
                                  expr->as.struct_lit.values[i]->span,
                                  DUST_E_TYPE_MISMATCH,
                                  "struct '%s' has no field '%s'",
                                  st->name, field_name);
                    bad = true;
                    continue;
                }
                if (ordered[field_index] != NULL) {
                    checker_error(c,
                                  expr->as.struct_lit.values[i]->span,
                                  DUST_E_DUP_FIELD,
                                  "field '%s' initialized more than once",
                                  field_name);
                    bad = true;
                    continue;
                }
                value = check_expr(c, fc, expr->as.struct_lit.values[i],
                                   st->fields[field_index].type);
                if (value == NULL) {
                    size_t k;
                    for (k = 0; k < st->field_count; k++) {
                        dust_hir_expr_free(ordered[k]);
                    }
                    free(ordered);
                    return NULL;
                }
                ordered[field_index] = value;
            }
            for (i = 0; i < st->field_count; i++) {
                if (ordered[i] == NULL) {
                    checker_error(c, expr->span, DUST_E_TYPE_MISMATCH,
                                  "missing initializer for field '%s'",
                                  st->fields[i].name);
                    bad = true;
                }
            }
            if (bad) {
                size_t k;
                for (k = 0; k < st->field_count; k++) {
                    dust_hir_expr_free(ordered[k]);
                }
                free(ordered);
                return error_expr(c, expr->span);
            }
            result = dust_hir_expr_new(DUST_HIR_STRUCT_LIT, struct_type,
                                       expr->span);
            if (result == NULL) {
                size_t k;
                for (k = 0; k < st->field_count; k++) {
                    dust_hir_expr_free(ordered[k]);
                }
                free(ordered);
                checker_oom(c, expr->span);
                return NULL;
            }
            result->as.struct_lit.struct_id = sym->struct_id;
            for (i = 0; i < st->field_count; i++) {
                if (!dust_hir_struct_lit_add(result, ordered[i])) {
                    size_t k;
                    dust_hir_expr_free(ordered[i]);
                    for (k = i + 1; k < st->field_count; k++) {
                        dust_hir_expr_free(ordered[k]);
                    }
                    free(ordered);
                    dust_hir_expr_free(result);
                    checker_oom(c, expr->span);
                    return NULL;
                }
            }
            free(ordered);
            return result;
        }
        case DUST_EXPR_BLOCK:
            checker_error(c, expr->span, DUST_E_UNSUPPORTED_TYPE,
                          "block expressions are not supported by the typed subset");
            return error_expr(c, expr->span);
        default:
            checker_error(c, expr->span, DUST_E_UNSUPPORTED_TYPE,
                          "unsupported expression");
            return error_expr(c, expr->span);
    }
}

static bool check_assignment_stmt(FnCheck *fc, const DustExpr *assign,
                                  DustHirStmt **out) {
    Checker *c = fc->c;
    const DustExpr *target = assign->as.assign.target;
    DustTokenKind op = assign->as.assign.op;
    size_t slot;
    DustHirExpr *value;
    DustHirStmt *stmt;
    bool is_index = false;
    bool is_field = false;
    uint32_t field_index = 0;
    DustHirExpr *index_expr = NULL;
    DustSemType target_type;
    const char *target_name;
    if (target == NULL) {
        checker_error(c, assign->span, DUST_E_BAD_ASSIGN,
                      "assignment target is missing");
        return false;
    }
    if (target->kind == DUST_EXPR_IDENT) {
        target_name = target->as.ident.name;
        slot = fncheck_lookup_local(fc, target_name);
    } else if (target->kind == DUST_EXPR_INDEX &&
               target->as.index.base != NULL &&
               target->as.index.base->kind == DUST_EXPR_IDENT) {
        target_name = target->as.index.base->as.ident.name;
        slot = fncheck_lookup_local(fc, target_name);
        is_index = true;
    } else if (target->kind == DUST_EXPR_FIELD &&
               target->as.field.base != NULL &&
               target->as.field.base->kind == DUST_EXPR_IDENT) {
        target_name = target->as.field.base->as.ident.name;
        slot = fncheck_lookup_local(fc, target_name);
        is_field = true;
    } else {
        checker_error(c, assign->span, DUST_E_BAD_ASSIGN,
                      "assignment target must be a local, indexed array local, or struct field");
        return false;
    }
    if (slot == SIZE_MAX) {
        checker_error(c, target->span, DUST_E_UNRESOLVED,
                      "unresolved assignment target '%s'", target_name);
        return false;
    }
    if (!fc->fn->locals[slot].is_mutable) {
        checker_error(c, target->span, DUST_E_IMMUTABLE,
                      "cannot assign to immutable binding '%s'", target_name);
    }
    if (!fncheck_check_mutation(fc, slot, target->span)) {
        return false;
    }
    target_type = fc->fn->locals[slot].type;
    if (is_index) {
        if (!dust_sem_type_is_array(target_type)) {
            checker_error(c, target->span, DUST_E_TYPE_MISMATCH,
                          "'%s' is not an array", target_name);
            return false;
        }
        index_expr = check_expr(c, fc, target->as.index.index, no_expected());
        if (index_expr == NULL) return false;
        if (!dust_sem_type_is_integer(index_expr->type) &&
            index_expr->type.kind != DUST_STYPE_ERROR) {
            checker_error(c, target->as.index.index->span,
                          DUST_E_TYPE_MISMATCH,
                          "array index must be an integer, found %s",
                          dust_sem_type_name(index_expr->type));
        }
        target_type = dust_sem_type_array_elem(target_type);
    } else if (is_field) {
        const DustHirStruct *st;
        size_t fi;
        if (target_type.kind != DUST_STYPE_STRUCT) {
            checker_error(c, target->span, DUST_E_TYPE_MISMATCH,
                          "'%s' is not a struct", target_name);
            return false;
        }
        st = dust_hir_find_struct(c->program, target_type.struct_id);
        if (st == NULL) {
            checker_error(c, target->span, DUST_E_TYPE_MISMATCH,
                          "unknown struct identity");
            return false;
        }
        fi = struct_field_index(st, target->as.field.field);
        if (fi == SIZE_MAX) {
            checker_error(c, target->span, DUST_E_TYPE_MISMATCH,
                          "struct has no field '%s'", target->as.field.field);
            return false;
        }
        if (op != DUST_TOK_EQ) {
            checker_error(c, assign->span, DUST_E_BAD_OPERATOR,
                          "compound assignment to struct fields is not supported");
        }
        field_index = (uint32_t)fi;
        target_type = st->fields[fi].type;
    }
    if (op != DUST_TOK_EQ && !dust_sem_type_is_integer(target_type)) {
        checker_error(c, assign->span, DUST_E_BAD_OPERATOR,
                      "compound assignment requires an integer target");
    }
    value = check_expr(c, fc, assign->as.assign.value, target_type);
    if (value == NULL) {
        return false;
    }
    if (value->kind == DUST_HIR_LOCAL &&
        !dust_sem_type_is_copy(value->type) &&
        fncheck_require_moveable(fc, value->as.local.slot, value->span)) {
        fncheck_mark_local_moved(fc, value->as.local.slot, value->span);
    }
    if (!dust_sem_type_equal(value->type, target_type) &&
        value->type.kind != DUST_STYPE_ERROR &&
        target_type.kind != DUST_STYPE_ERROR) {
        checker_error(c, assign->as.assign.value->span, DUST_E_TYPE_MISMATCH,
                      "assignment expects %s, found %s",
                      dust_sem_type_name(target_type),
                      dust_sem_type_name(value->type));
    }
    /* Plain `=` to a non-Copy local reinitializes it (e.g. `b = buf_push(b, x)`). */
    if (op == DUST_TOK_EQ && !is_index && !is_field &&
        !dust_sem_type_is_copy(target_type)) {
        fncheck_mark_local_initialized(fc, slot);
    }
    stmt = dust_hir_stmt_new(DUST_HIR_STMT_ASSIGN, assign->span);
    if (stmt == NULL) {
        dust_hir_expr_free(index_expr);
        dust_hir_expr_free(value);
        checker_oom(c, assign->span);
        return false;
    }
    stmt->as.assign.slot = slot;
    stmt->as.assign.is_index = is_index;
    stmt->as.assign.is_field = is_field;
    stmt->as.assign.field_index = field_index;
    stmt->as.assign.index = index_expr;
    stmt->as.assign.op = op;
    stmt->as.assign.value = value;
    *out = stmt;
    return true;
}

static bool check_block_items(FnCheck *fc, const DustBlock *ast_block,
                              DustHirBlock *hir_block, bool *out_returns);

static bool check_match_stmt(FnCheck *fc, const DustStmt *stmt,
                             DustHirStmt **out, bool *out_returns) {
    Checker *c = fc->c;
    DustHirExpr *scrutinee;
    const DustHirEnum *en = NULL;
    bool *covered = NULL;
    DustHirStmt *hir = NULL;
    size_t i;
    size_t arm_count = stmt->as.match_stmt.arm_count;
    bool all_return = arm_count != 0;
    bool exhaustive = true;
    *out = NULL;
    *out_returns = false;
    scrutinee = check_expr(c, fc, stmt->as.match_stmt.scrutinee, no_expected());
    if (scrutinee == NULL) return false;
    if (scrutinee->type.kind != DUST_STYPE_ENUM &&
        scrutinee->type.kind != DUST_STYPE_ERROR) {
        checker_error(c, stmt->as.match_stmt.scrutinee->span,
                      DUST_E_TYPE_MISMATCH,
                      "match scrutinee must be an enum, found %s",
                      dust_sem_type_name(scrutinee->type));
    } else if (scrutinee->type.kind == DUST_STYPE_ENUM) {
        en = dust_hir_find_enum(c->program, scrutinee->type.enum_id);
        if (en == NULL) {
            checker_error(c, stmt->span, DUST_E_INTERNAL,
                          "unknown enum identity in match");
        } else if (en->variant_count != 0) {
            covered = (bool *)calloc(en->variant_count, sizeof(*covered));
            if (covered == NULL) {
                dust_hir_expr_free(scrutinee);
                checker_oom(c, stmt->span);
                return false;
            }
        }
    }
    hir = dust_hir_stmt_new(DUST_HIR_STMT_MATCH, stmt->span);
    if (hir == NULL) {
        free(covered);
        dust_hir_expr_free(scrutinee);
        checker_oom(c, stmt->span);
        return false;
    }
    hir->as.match_stmt.scrutinee = scrutinee;
    if (arm_count != 0) {
        hir->as.match_stmt.arms = (DustHirMatchArm *)calloc(
            arm_count, sizeof(*hir->as.match_stmt.arms));
        if (hir->as.match_stmt.arms == NULL) {
            free(covered);
            hir->as.match_stmt.scrutinee = NULL;
            dust_hir_stmt_free(hir);
            checker_oom(c, stmt->span);
            return false;
        }
        hir->as.match_stmt.arm_cap = arm_count;
    }
    for (i = 0; i < arm_count; i++) {
        const DustMatchArm *arm = &stmt->as.match_stmt.arms[i];
        DustHirMatchArm *h = &hir->as.match_stmt.arms[i];
        Symbol *sym = arm->enum_name != NULL ? find_symbol(c, arm->enum_name)
                                             : NULL;
        const DustHirEnum *pat_en = NULL;
        const DustHirEnumVariant *variant = NULL;
        size_t vi = SIZE_MAX;
        size_t j;
        DustHirBlock *body;
        bool body_returns = false;
        h->span = arm->span;
        if (sym == NULL || sym->kind != SYM_ENUM) {
            checker_error(c, arm->span, DUST_E_MATCH_ARM,
                          "match pattern names unknown enum type '%s'",
                          arm->enum_name != NULL ? arm->enum_name : "?");
        } else {
            if (en != NULL && sym->enum_id != scrutinee->type.enum_id) {
                checker_error(c, arm->span, DUST_E_MATCH_ARM,
                              "pattern enum '%s' does not match scrutinee enum %s",
                              arm->enum_name, dust_sem_type_name(scrutinee->type));
            }
            pat_en = dust_hir_find_enum(c->program, sym->enum_id);
            vi = enum_variant_index(pat_en, arm->variant_name);
            if (vi == SIZE_MAX) {
                checker_error(c, arm->span, DUST_E_MATCH_ARM,
                              "enum '%s' has no variant '%s'",
                              arm->enum_name,
                              arm->variant_name != NULL ? arm->variant_name : "?");
            } else if (covered != NULL && en != NULL &&
                       sym->enum_id == scrutinee->type.enum_id) {
                if (covered[vi]) {
                    checker_error(c, arm->span, DUST_E_MATCH_ARM,
                                  "duplicate match arm for variant '%s'",
                                  arm->variant_name);
                }
                covered[vi] = true;
            }
        }
        if (vi != SIZE_MAX && pat_en != NULL) {
            variant = &pat_en->variants[vi];
        }
        h->variant_index = vi != SIZE_MAX ? (uint32_t)vi : 0;
        if (variant != NULL &&
            arm->binding_count != variant->payload_count) {
            checker_error(c, arm->span, DUST_E_ARG_COUNT,
                          "match pattern '%s::%s' binds %zu field(s), variant has %zu payload field(s)",
                          arm->enum_name != NULL ? arm->enum_name : "?",
                          arm->variant_name != NULL ? arm->variant_name : "?",
                          arm->binding_count, variant->payload_count);
        }
        if (arm->binding_count != 0) {
            h->binding_slots = (size_t *)calloc(arm->binding_count,
                                                sizeof(*h->binding_slots));
            if (h->binding_slots == NULL) {
                free(covered);
                dust_hir_stmt_free(hir);
                checker_oom(c, arm->span);
                return false;
            }
            h->binding_count = arm->binding_count;
        }
        body = dust_hir_block_new(arm->body != NULL ? arm->body->span : arm->span);
        if (body == NULL) {
            free(covered);
            dust_hir_stmt_free(hir);
            checker_oom(c, stmt->span);
            return false;
        }
        if (arm->body != NULL) {
            DustHirBlock *prev_emit = fc->emit_block;
            if (!fncheck_push_scope(fc)) {
                free(covered);
                dust_hir_block_free(body);
                dust_hir_stmt_free(hir);
                return false;
            }
            fc->emit_block = body;
            for (j = 0; j < arm->binding_count; j++) {
                DustSemType binding_type =
                    variant != NULL && j < variant->payload_count
                        ? variant->payload[j]
                        : no_expected();
                bool local_ok = false;
                size_t slot;
                if (fncheck_duplicate_in_current_scope(fc,
                                                       arm->binding_names[j])) {
                    checker_error(c, arm->span, DUST_E_DUP_LOCAL,
                                  "duplicate payload binding '%s' in match pattern",
                                  arm->binding_names[j]);
                }
                slot = dust_hir_add_local(fc->fn, arm->binding_names[j],
                                          binding_type, false, arm->span,
                                          &local_ok);
                if (!local_ok) {
                    fncheck_pop_scope(fc);
                    fc->emit_block = prev_emit;
                    free(covered);
                    dust_hir_block_free(body);
                    dust_hir_stmt_free(hir);
                    checker_oom(c, arm->span);
                    return false;
                }
                h->binding_slots[j] = slot;
                fncheck_note_local(fc, slot);
            }
            if (!check_block_items(fc, arm->body, body, &body_returns)) {
                fncheck_pop_scope(fc);
                fc->emit_block = prev_emit;
                free(covered);
                dust_hir_block_free(body);
                dust_hir_stmt_free(hir);
                return false;
            }
            fncheck_pop_scope(fc);
            fc->emit_block = prev_emit;
        }
        h->body = body;
        hir->as.match_stmt.arm_count++;
        if (!body_returns) all_return = false;
    }
    if (covered != NULL) {
        for (i = 0; i < en->variant_count; i++) {
            if (!covered[i]) {
                checker_error(c, stmt->span, DUST_E_NONEXHAUSTIVE,
                              "non-exhaustive match: missing variant '%s'",
                              en->variants[i].name);
                exhaustive = false;
                break;
            }
        }
    }
    free(covered);
    *out = hir;
    *out_returns = exhaustive && all_return;
    return true;
}

static bool check_stmt(FnCheck *fc, const DustStmt *stmt,
                       DustHirStmt **out, bool *out_returns) {
    Checker *c = fc->c;
    DustHirStmt *hir = NULL;
    bool returns = false;
    *out = NULL;
    *out_returns = false;
    if (stmt->kind == DUST_STMT_EMPTY) {
        return true;
    }
    if (stmt->kind == DUST_STMT_LET || stmt->kind == DUST_STMT_VAR) {
        DustSemType declared = no_expected();
        DustSemType inferred;
        DustHirExpr *init;
        bool immutable = stmt->kind == DUST_STMT_LET;
        size_t slot;
        bool local_ok = false;
        if (stmt->as.binding.type != NULL) {
            declared = resolve_type(c, stmt->as.binding.type);
        }
        init = check_expr(c, fc, stmt->as.binding.init, declared);
        if (init == NULL) return false;
        if (init->kind == DUST_HIR_LOCAL &&
            !dust_sem_type_is_copy(init->type) &&
            fncheck_require_moveable(fc, init->as.local.slot, init->span)) {
            fncheck_mark_local_moved(fc, init->as.local.slot, init->span);
        }
        inferred = init->type;
        if (declared.kind == DUST_STYPE_ERROR) {
            declared = inferred;
        }
        if (declared.kind == DUST_STYPE_UNIT) {
            checker_error(c, stmt->span, DUST_E_UNSUPPORTED_TYPE,
                          "unit-typed local bindings are not supported");
        } else if (!dust_sem_type_equal(declared, inferred) &&
                   inferred.kind != DUST_STYPE_ERROR &&
                   declared.kind != DUST_STYPE_ERROR) {
            checker_error(c, stmt->as.binding.init->span, DUST_E_TYPE_MISMATCH,
                          "binding expects %s, found %s",
                          dust_sem_type_name(declared),
                          dust_sem_type_name(inferred));
        }
        if (fncheck_duplicate_in_current_scope(fc, stmt->as.binding.name)) {
            checker_error(c, stmt->span, DUST_E_DUP_LOCAL,
                          "duplicate local binding '%s'",
                          stmt->as.binding.name);
        }
        slot = dust_hir_add_local(fc->fn, stmt->as.binding.name, declared,
                                  !immutable, stmt->span, &local_ok);
        if (!local_ok) {
            dust_hir_expr_free(init);
            checker_oom(c, stmt->span);
            return false;
        }
        fncheck_note_local(fc, slot);
        fncheck_mark_local_initialized(fc, slot);
        fc->fn->locals[slot].scope_depth = (unsigned)fc->scope_count;
        fc->fn->locals[slot].is_owned = !dust_sem_type_is_copy(declared);
        if (dust_sem_type_is_ref(init->type) &&
            init->region_depth > fc->scope_count) {
            checker_error(c, stmt->as.binding.init->span,
                          DUST_E_BORROW_ESCAPE,
                          "borrowed value may not escape its block");
        }
        hir = dust_hir_stmt_new(immutable ? DUST_HIR_STMT_LET
                                          : DUST_HIR_STMT_VAR,
                                stmt->span);
        if (hir == NULL) {
            dust_hir_expr_free(init);
            checker_oom(c, stmt->span);
            return false;
        }
        hir->as.binding.slot = slot;
        hir->as.binding.init = init;
    } else if (stmt->kind == DUST_STMT_RETURN) {
        DustHirExpr *value = NULL;
        DustSemType expected = fc->fn->return_type;
        if (stmt->as.ret.value != NULL) {
            value = check_expr(c, fc, stmt->as.ret.value, expected);
            if (value == NULL) return false;
            if (!dust_sem_type_equal(value->type, expected) &&
                value->type.kind != DUST_STYPE_ERROR &&
                expected.kind != DUST_STYPE_ERROR) {
                checker_error(c, stmt->as.ret.value->span,
                              DUST_E_RETURN_TYPE,
                              "return expects %s, found %s",
                              dust_sem_type_name(expected),
                              dust_sem_type_name(value->type));
            }
            if (dust_sem_type_is_slice(value->type)) {
                checker_error(c, stmt->as.ret.value->span,
                              DUST_E_UNSUPPORTED_TYPE,
                              "slice value may not escape the function");
            }
            if (value->type.kind == DUST_STYPE_STR &&
                value->kind != DUST_HIR_STRING) {
                checker_error(c, stmt->as.ret.value->span,
                              DUST_E_UNSUPPORTED_TYPE,
                              "string view may not escape the function; only string literals may be returned in this subset");
            }
            if (dust_sem_type_is_ref(value->type)) {
                checker_error(c, stmt->as.ret.value->span,
                              DUST_E_BORROW_ESCAPE,
                              "reference value may not be returned in this subset");
            }
            if (value->kind == DUST_HIR_LOCAL &&
                !dust_sem_type_is_copy(value->type) &&
                fncheck_require_moveable(fc, value->as.local.slot, value->span)) {
                fncheck_mark_local_moved(fc, value->as.local.slot, value->span);
            }
        } else if (expected.kind != DUST_STYPE_UNIT &&
                   expected.kind != DUST_STYPE_ERROR) {
            checker_error(c, stmt->span, DUST_E_RETURN_TYPE,
                          "function returning %s requires a value",
                          dust_sem_type_name(expected));
        }
        if (!fncheck_emit_drops_for_depth(fc, 1)) {
            return false;
        }
        (void)fncheck_check_linear_for_depth(fc, 1);
        hir = dust_hir_stmt_new(DUST_HIR_STMT_RETURN, stmt->span);
        if (hir == NULL) {
            dust_hir_expr_free(value);
            checker_oom(c, stmt->span);
            return false;
        }
        hir->as.ret.value = value;
        returns = true;
    } else if (stmt->kind == DUST_STMT_EXPR) {
        DustExpr *ast_expr = stmt->as.expr.value;
        if (ast_expr != NULL && ast_expr->kind == DUST_EXPR_ASSIGN) {
            if (!check_assignment_stmt(fc, ast_expr, &hir)) {
                return !c->oom;
            }
        } else {
            DustHirExpr *value = check_expr(c, fc, ast_expr, no_expected());
            if (value == NULL) return false;
            hir = dust_hir_stmt_new(DUST_HIR_STMT_EXPR, stmt->span);
            if (hir == NULL) {
                dust_hir_expr_free(value);
                checker_oom(c, stmt->span);
                return false;
            }
            hir->as.expr.value = value;
        }
    } else if (stmt->kind == DUST_STMT_IF) {
        DustHirExpr *condition = check_expr(
            c, fc, stmt->as.if_stmt.condition,
            dust_sem_type_make(DUST_STYPE_BOOL));
        DustHirBlock *then_block;
        DustHirStmt *else_branch = NULL;
        bool then_returns = false;
        bool else_returns = false;
        MoveSnapshot pre_if = fncheck_snapshot_moves(fc);
        MoveSnapshot post_then = pre_if;
        MoveSnapshot post_else = pre_if;
        if (condition == NULL) { fncheck_free_snapshot(&pre_if); return false; }
        if (condition->type.kind != DUST_STYPE_BOOL &&
            condition->type.kind != DUST_STYPE_ERROR) {
            checker_error(c, stmt->as.if_stmt.condition->span,
                          DUST_E_TYPE_MISMATCH,
                          "if condition must be bool, found %s",
                          dust_sem_type_name(condition->type));
        }
        then_block = dust_hir_block_new(stmt->as.if_stmt.then_block->span);
        if (then_block == NULL) {
            fncheck_free_snapshot(&pre_if);
            dust_hir_expr_free(condition);
            checker_oom(c, stmt->span);
            return false;
        }
        if (!fncheck_push_scope(fc)) {
            fncheck_free_snapshot(&pre_if);
            dust_hir_expr_free(condition);
            dust_hir_block_free(then_block);
            return false;
        }
        {
            DustHirBlock *prev_emit = fc->emit_block;
            fc->emit_block = then_block;
            if (!check_block_items(fc, stmt->as.if_stmt.then_block, then_block,
                                   &then_returns)) {
                fncheck_pop_scope(fc);
                fc->emit_block = prev_emit;
                fncheck_free_snapshot(&pre_if);
                dust_hir_expr_free(condition);
                dust_hir_block_free(then_block);
                return false;
            }
            fncheck_pop_scope(fc);
            fc->emit_block = prev_emit;
        }
        post_then = fncheck_snapshot_moves(fc);
        fncheck_restore_moves(fc, &pre_if);
        if (stmt->as.if_stmt.else_branch != NULL) {
            if (!check_stmt(fc, stmt->as.if_stmt.else_branch, &else_branch,
                            &else_returns)) {
                fncheck_free_snapshot(&pre_if);
                fncheck_free_snapshot(&post_then);
                dust_hir_expr_free(condition);
                dust_hir_block_free(then_block);
                return false;
            }
        }
        post_else = fncheck_snapshot_moves(fc);
        /* A branch that always returns/breaks/continues does not fall through
         * to the join point, so its moves must not poison the join state. */
        if (then_returns && (stmt->as.if_stmt.else_branch == NULL ||
                             else_returns)) {
            /* Both paths return: no join state reaches the following code. */
            fncheck_restore_moves(fc, &post_else);
        } else if (then_returns) {
            fncheck_restore_moves(fc, &post_else);
        } else if (stmt->as.if_stmt.else_branch != NULL && else_returns) {
            fncheck_restore_moves(fc, &post_then);
        } else {
            fncheck_merge_moves(fc, &post_then, &post_else);
        }
        fncheck_free_snapshot(&pre_if);
        fncheck_free_snapshot(&post_then);
        fncheck_free_snapshot(&post_else);
        hir = dust_hir_stmt_new(DUST_HIR_STMT_IF, stmt->span);
        if (hir == NULL) {
            dust_hir_expr_free(condition);
            dust_hir_block_free(then_block);
            dust_hir_stmt_free(else_branch);
            checker_oom(c, stmt->span);
            return false;
        }
        hir->as.if_stmt.condition = condition;
        hir->as.if_stmt.then_block = then_block;
        hir->as.if_stmt.else_branch = else_branch;
        returns = then_returns && else_branch != NULL && else_returns;
    } else if (stmt->kind == DUST_STMT_WHILE || stmt->kind == DUST_STMT_LOOP) {
        bool is_while = stmt->kind == DUST_STMT_WHILE;
        DustHirExpr *condition = NULL;
        DustHirBlock *body;
        bool body_returns = false;
        MoveSnapshot pre_loop = fncheck_snapshot_moves(fc);
        MoveSnapshot prev_pre_loop = fc->pre_loop;
        MoveSnapshot prev_break_state = fc->break_state;
        bool prev_have_break_state = fc->have_break_state;
        if (is_while) {
            condition = check_expr(c, fc, stmt->as.while_stmt.condition,
                                   dust_sem_type_make(DUST_STYPE_BOOL));
            if (condition == NULL) { fncheck_free_snapshot(&pre_loop); return false; }
            if (condition->type.kind != DUST_STYPE_BOOL &&
                condition->type.kind != DUST_STYPE_ERROR) {
                checker_error(c, stmt->as.while_stmt.condition->span,
                              DUST_E_TYPE_MISMATCH,
                              "while condition must be bool, found %s",
                              dust_sem_type_name(condition->type));
            }
        }
        if (!fncheck_push_scope(fc)) {
            fncheck_free_snapshot(&pre_loop);
            dust_hir_expr_free(condition);
            return false;
        }
        fc->loop_depth++;
        if (!fncheck_push_loop_scope(fc, (unsigned)fc->scope_count)) {
            fc->loop_depth--;
            fncheck_pop_scope(fc);
            fncheck_free_snapshot(&pre_loop);
            dust_hir_expr_free(condition);
            return false;
        }
        fc->pre_loop = fncheck_snapshot_moves(fc);
        fc->break_state = (MoveSnapshot){ NULL, NULL, NULL, 0 };
        fc->have_break_state = false;
        body = dust_hir_block_new(
            is_while ? stmt->as.while_stmt.body->span
                     : stmt->as.loop_stmt.body->span);
        if (body == NULL) {
            fc->loop_depth--;
            fncheck_pop_loop_scope(fc);
            fncheck_pop_scope(fc);
            fncheck_free_snapshot(&fc->pre_loop);
            if (fc->have_break_state) fncheck_free_snapshot(&fc->break_state);
            fncheck_free_snapshot(&pre_loop);
            fc->pre_loop = prev_pre_loop;
            fc->break_state = prev_break_state;
            fc->have_break_state = prev_have_break_state;
            dust_hir_expr_free(condition);
            checker_oom(c, stmt->span);
            return false;
        }
        {
            DustHirBlock *prev_emit = fc->emit_block;
            fc->emit_block = body;
            if (!check_block_items(fc,
                                   is_while ? stmt->as.while_stmt.body
                                            : stmt->as.loop_stmt.body,
                                   body, &body_returns)) {
                fc->loop_depth--;
                fncheck_pop_loop_scope(fc);
                fncheck_pop_scope(fc);
                fc->emit_block = prev_emit;
                fncheck_free_snapshot(&fc->pre_loop);
                if (fc->have_break_state) fncheck_free_snapshot(&fc->break_state);
                fncheck_free_snapshot(&pre_loop);
                fc->pre_loop = prev_pre_loop;
                fc->break_state = prev_break_state;
                fc->have_break_state = prev_have_break_state;
                dust_hir_expr_free(condition);
                dust_hir_block_free(body);
                return false;
            }
            fc->loop_depth--;
            fncheck_pop_loop_scope(fc);
            fncheck_pop_scope(fc);
            fc->emit_block = prev_emit;
        }
        {
            MoveSnapshot post_loop = fncheck_snapshot_moves(fc);
            if (fc->have_break_state) {
                fncheck_merge_moves(fc, &post_loop, &fc->break_state);
            }
            fncheck_merge_moves(fc, &pre_loop, &post_loop);
            fncheck_free_snapshot(&post_loop);
        }
        fncheck_free_snapshot(&pre_loop);
        if (fc->have_break_state) {
            fncheck_free_snapshot(&fc->break_state);
            fc->have_break_state = false;
        }
        fncheck_free_snapshot(&fc->pre_loop);
        fc->pre_loop = prev_pre_loop;
        fc->break_state = prev_break_state;
        fc->have_break_state = prev_have_break_state;
        if (is_while) {
            hir = dust_hir_stmt_new(DUST_HIR_STMT_WHILE, stmt->span);
            if (hir != NULL) {
                hir->as.while_stmt.condition = condition;
                hir->as.while_stmt.body = body;
            }
        } else {
            hir = dust_hir_stmt_new(DUST_HIR_STMT_LOOP, stmt->span);
            if (hir != NULL) {
                hir->as.loop_stmt.body = body;
            }
        }
        if (hir == NULL) {
            dust_hir_expr_free(condition);
            dust_hir_block_free(body);
            checker_oom(c, stmt->span);
            return false;
        }
        (void)body_returns;
        returns = false;
    } else if (stmt->kind == DUST_STMT_BLOCK) {
        DustHirBlock *block;
        DustHirBlock *prev_emit = fc->emit_block;
        bool block_returns = false;
        if (!fncheck_push_scope(fc)) return false;
        block = dust_hir_block_new(stmt->as.block_stmt.block->span);
        if (block == NULL) {
            fncheck_pop_scope(fc);
            checker_oom(c, stmt->span);
            return false;
        }
        fc->emit_block = block;
        if (!check_block_items(fc, stmt->as.block_stmt.block, block,
                               &block_returns)) {
            fncheck_pop_scope(fc);
            fc->emit_block = prev_emit;
            dust_hir_block_free(block);
            return false;
        }
        fncheck_pop_scope(fc);
        fc->emit_block = prev_emit;
        hir = dust_hir_stmt_new(DUST_HIR_STMT_BLOCK, stmt->span);
        if (hir == NULL) {
            dust_hir_block_free(block);
            checker_oom(c, stmt->span);
            return false;
        }
        hir->as.block_stmt.block = block;
        returns = block_returns;
    } else if (stmt->kind == DUST_STMT_BREAK ||
               stmt->kind == DUST_STMT_CONTINUE) {
        bool is_break = stmt->kind == DUST_STMT_BREAK;
        if (fc->loop_depth == 0) {
            checker_error(c, stmt->span, DUST_E_LOOP_CONTROL,
                          "%s is only allowed inside a loop",
                          is_break ? "break" : "continue");
        } else {
            if (!fncheck_emit_drops_for_depth(
                    fc, fncheck_current_loop_scope(fc))) {
                return false;
            }
            (void)fncheck_check_linear_for_depth(
                fc, fncheck_current_loop_scope(fc));
            if (is_break) {
                MoveSnapshot here = fncheck_snapshot_moves(fc);
                if (fc->have_break_state) {
                    fncheck_merge_moves(fc, &fc->break_state, &here);
                    fncheck_free_snapshot(&here);
                } else {
                    fc->break_state = here;
                    fc->have_break_state = true;
                }
            } else {
                fncheck_restore_moves(fc, &fc->pre_loop);
            }
        }
        hir = dust_hir_stmt_new(is_break ? DUST_HIR_STMT_BREAK
                                         : DUST_HIR_STMT_CONTINUE,
                                stmt->span);
        if (hir == NULL) {
            checker_oom(c, stmt->span);
            return false;
        }
    } else if (stmt->kind == DUST_STMT_MATCH) {
        return check_match_stmt(fc, stmt, out, out_returns);
    } else {
        checker_error(c, stmt->span, DUST_E_UNSUPPORTED_TYPE,
                      "unsupported statement");
        return true;
    }
    *out = hir;
    *out_returns = returns;
    return true;
}

static bool check_block_items(FnCheck *fc, const DustBlock *ast_block,
                              DustHirBlock *hir_block, bool *out_returns) {
    size_t i;
    bool returns = false;
    for (i = 0; i < ast_block->count; i++) {
        DustHirStmt *stmt = NULL;
        bool stmt_returns = false;
        if (!check_stmt(fc, ast_block->items[i], &stmt, &stmt_returns)) {
            return false;
        }
        if (stmt != NULL) {
            if (!dust_hir_block_add(hir_block, stmt)) {
                dust_hir_stmt_free(stmt);
                checker_oom(fc->c, ast_block->items[i]->span);
                return false;
            }
        }
        if (stmt_returns) returns = true;
    }
    *out_returns = returns;
    return true;
}

static bool predeclare_builtins(Checker *c) {
    if (!add_builtin(c, "print_i32", DUST_BUILTIN_PRINT_I32,
                     dust_sem_type_make(DUST_STYPE_UNIT),
                     dust_sem_type_make(DUST_STYPE_I32))) return false;
    if (!add_builtin(c, "print_u32", DUST_BUILTIN_PRINT_U32,
                     dust_sem_type_make(DUST_STYPE_UNIT),
                     dust_sem_type_make(DUST_STYPE_U32))) return false;
    if (!add_builtin(c, "print_bool", DUST_BUILTIN_PRINT_BOOL,
                     dust_sem_type_make(DUST_STYPE_UNIT),
                     dust_sem_type_make(DUST_STYPE_BOOL))) return false;
    if (!add_builtin(c, "print_str", DUST_BUILTIN_PRINT_STR,
                     dust_sem_type_make(DUST_STYPE_UNIT),
                     dust_sem_type_make(DUST_STYPE_STR))) return false;
    {
        DustSemType buf = dust_sem_type_make(DUST_STYPE_BUF);
        DustSemType u8 = dust_sem_type_make(DUST_STYPE_U8);
        DustSemType usize = dust_sem_type_make(DUST_STYPE_USIZE);
        DustSemType str = dust_sem_type_make(DUST_STYPE_STR);
        DustSemType unit = dust_sem_type_make(DUST_STYPE_UNIT);
        DustSemType bool_type = dust_sem_type_make(DUST_STYPE_BOOL);
        DustSemType push_params[2];
        DustSemType get_params[2];
        DustSemType set_params[3];
        push_params[0] = buf;
        push_params[1] = u8;
        get_params[0] = buf;
        get_params[1] = usize;
        set_params[0] = buf;
        set_params[1] = usize;
        set_params[2] = u8;
        if (!add_builtin_n(c, "buf_new", DUST_BUILTIN_BUF_NEW, buf,
                           NULL, 0)) return false;
        if (!add_builtin_n(c, "buf_push", DUST_BUILTIN_BUF_PUSH, buf,
                           push_params, 2)) return false;
        if (!add_builtin(c, "buf_len", DUST_BUILTIN_BUF_LEN, usize, buf))
            return false;
        if (!add_builtin_n(c, "buf_get", DUST_BUILTIN_BUF_GET, u8,
                           get_params, 2)) return false;
        if (!add_builtin_n(c, "buf_set", DUST_BUILTIN_BUF_SET, buf,
                           set_params, 3)) return false;
        if (!add_builtin(c, "buf_free", DUST_BUILTIN_BUF_FREE, unit, buf))
            return false;
        if (!add_builtin(c, "buf_as_str", DUST_BUILTIN_BUF_AS_STR, str, buf))
            return false;
        if (!add_builtin(c, "buf_is_err", DUST_BUILTIN_BUF_IS_ERR, bool_type,
                         buf)) return false;
    }
    {
        DustSemType handle = dust_sem_type_make(DUST_STYPE_HANDLE);
        DustSemType i32 = dust_sem_type_make(DUST_STYPE_I32);
        DustSemType unit = dust_sem_type_make(DUST_STYPE_UNIT);
        if (!add_builtin_n(c, "handle_new", DUST_BUILTIN_HANDLE_NEW, handle,
                           NULL, 0)) return false;
        if (!add_builtin(c, "handle_use", DUST_BUILTIN_HANDLE_USE, i32,
                         handle)) return false;
        if (!add_builtin(c, "handle_dispose", DUST_BUILTIN_HANDLE_DISPOSE,
                         unit, handle)) return false;
        if (!add_builtin(c, "forget", DUST_BUILTIN_FORGET, unit, handle))
            return false;
    }
    {
        DustSemType fs_cap = dust_sem_type_make(DUST_STYPE_CAP_FS);
        DustSemType args_cap = dust_sem_type_make(DUST_STYPE_CAP_ARGS);
        DustSemType i32 = dust_sem_type_make(DUST_STYPE_I32);
        DustSemType str = dust_sem_type_make(DUST_STYPE_STR);
        DustSemType buf = dust_sem_type_make(DUST_STYPE_BUF);
        DustSemType read_params[2];
        DustSemType read_buf_params[2];
        DustSemType write_params[3];
        DustSemType arg_params[2];
        read_params[0] = fs_cap;
        read_params[1] = str;
        read_buf_params[0] = fs_cap;
        read_buf_params[1] = str;
        write_params[0] = fs_cap;
        write_params[1] = str;
        write_params[2] = str;
        arg_params[0] = args_cap;
        arg_params[1] = i32;
        if (!add_builtin_n(c, "cap_fs", DUST_BUILTIN_CAP_FS, fs_cap,
                           NULL, 0)) return false;
        if (!add_builtin_n(c, "cap_args", DUST_BUILTIN_CAP_ARGS, args_cap,
                           NULL, 0)) return false;
        if (!add_builtin_n(c, "fs_read_print", DUST_BUILTIN_FS_READ_PRINT,
                           i32, read_params, 2)) return false;
        if (!add_builtin_n(c, "fs_read", DUST_BUILTIN_FS_READ,
                           buf, read_buf_params, 2)) return false;
        if (!add_builtin_n(c, "fs_write", DUST_BUILTIN_FS_WRITE, i32,
                           write_params, 3)) return false;
        if (!add_builtin(c, "args_count", DUST_BUILTIN_ARGS_COUNT, i32,
                         args_cap)) return false;
        if (!add_builtin_n(c, "args_str", DUST_BUILTIN_ARGS_STR, str,
                           arg_params, 2)) return false;
    }
    return true;
}


/* ------------------------------------------------------------------------- */
/* S09-T04: explicit C ABI inventory for extern declarations.                */
/*                                                                           */
/* Foreign calls are allowed only through a closed, audited signature list.  */
/* This is deliberately not a generic "declare any C symbol" escape hatch:   */
/* the checker rejects unknown names and ABI/type mismatches with E3025.     */
/* ------------------------------------------------------------------------- */

typedef struct FfiEntry {
    const char *name;
    DustSemTypeKind return_kind;
    DustSemTypeKind param_kinds[4];
    size_t param_count;
} FfiEntry;

static const FfiEntry ffi_inventory[] = {
    { "c_add",     DUST_STYPE_I32, { DUST_STYPE_I32, DUST_STYPE_I32 }, 2 },
    { "c_abs",     DUST_STYPE_I32, { DUST_STYPE_I32 }, 1 },
    { "c_min",     DUST_STYPE_I32, { DUST_STYPE_I32, DUST_STYPE_I32 }, 2 },
    { "c_putchar", DUST_STYPE_I32, { DUST_STYPE_I32 }, 1 }
};

static const FfiEntry *ffi_lookup(const char *name) {
    size_t i;
    for (i = 0; i < sizeof(ffi_inventory) / sizeof(ffi_inventory[0]); i++) {
        if (strcmp(ffi_inventory[i].name, name) == 0) {
            return &ffi_inventory[i];
        }
    }
    return NULL;
}

static bool ffi_validate(Checker *c, const DustItem *item, DustSemType ret,
                         const DustSemType *params, size_t param_count) {
    const FfiEntry *entry = ffi_lookup(item->as.fn.name);
    size_t i;
    if (entry == NULL) {
        checker_error(c, item->span, DUST_E_FFI_ABI,
                      "extern function '%s' is not in the audited C ABI inventory",
                      item->as.fn.name);
        return false;
    }
    if (param_count != entry->param_count) {
        checker_error(c, item->span, DUST_E_FFI_ABI,
                      "extern '%s' expects %zu parameter(s) in the C ABI inventory, found %zu",
                      entry->name, entry->param_count, param_count);
        return false;
    }
    for (i = 0; i < param_count; i++) {
        DustSemType want = dust_sem_type_make(entry->param_kinds[i]);
        if (!dust_sem_type_equal(params[i], want)) {
            checker_error(c, item->as.fn.params[i].span, DUST_E_FFI_ABI,
                          "extern '%s' parameter %zu must be %s, found %s",
                          entry->name, i + 1, dust_sem_type_name(want),
                          dust_sem_type_name(params[i]));
            return false;
        }
    }
    {
        DustSemType want_ret = dust_sem_type_make(entry->return_kind);
        if (!dust_sem_type_equal(ret, want_ret)) {
            checker_error(c, item->span, DUST_E_FFI_ABI,
                          "extern '%s' must return %s, found %s",
                          entry->name, dust_sem_type_name(want_ret),
                          dust_sem_type_name(ret));
            return false;
        }
    }
    return true;
}

static bool export_abi_scalar(DustSemType type) {
    return type.kind == DUST_STYPE_BOOL || dust_sem_type_is_integer(type);
}

/* Audited initial C export inventory: scalar parameters/return only, no ABI
 * structs/slices/strings, and no names that can collide with the generated
 * runtime or the C entry point. Broader ABI support is a later task. */
static bool export_validate(Checker *c, const DustItem *item,
                            DustSemType ret, const DustSemType *params,
                            size_t param_count) {
    const DustFunction *fn = &item->as.fn;
    bool ok = true;
    size_t i;
    if (strcmp(fn->name, "main") == 0) {
        checker_error(c, item->span, DUST_E_EXPORT_ABI,
                      "exported function may not be named 'main'");
        ok = false;
    }
    if (strncmp(fn->name, "dust_", 5) == 0) {
        checker_error(c, item->span, DUST_E_EXPORT_ABI,
                      "exported name '%s' uses the reserved 'dust_' prefix",
                      fn->name);
        ok = false;
    }
    for (i = 0; i < param_count; i++) {
        if (!export_abi_scalar(params[i])) {
            checker_error(c, item->span, DUST_E_EXPORT_ABI,
                          "exported function '%s' parameter %zu has type %s; "
                          "the C export ABI supports only bool and integer "
                          "scalars",
                          fn->name, i + 1, dust_sem_type_name(params[i]));
            ok = false;
        }
    }
    if (ret.kind != DUST_STYPE_UNIT && !export_abi_scalar(ret)) {
        checker_error(c, item->span, DUST_E_EXPORT_ABI,
                      "exported function '%s' returns %s; the C export ABI "
                      "supports only unit, bool and integer scalars",
                      fn->name, dust_sem_type_name(ret));
        ok = false;
    }
    return ok;
}

/* Internal namespaced key for a declaration. Externs and C exports keep their
 * exact source name; the root entry point stays plain "main". */
static const char *decl_key(Checker *c, const DustItem *item, const char *name,
                            char *buf, size_t bufsz) {
    int n;
    if (!c->multi || c->current_module == NULL) {
        return name;
    }
    if (item->kind == DUST_ITEM_EXTERN) {
        return name;
    }
    if (item->is_export) {
        return name;
    }
    if (c->current_is_root && strcmp(name, "main") == 0) {
        return name;
    }
    n = snprintf(buf, bufsz, "%s$%s", c->current_module, name);
    if (n <= 0 || (size_t)n >= bufsz) {
        return name;
    }
    return buf;
}

static bool predeclare_function(Checker *c, const DustItem *item,
                                size_t item_index) {
    const DustFunction *fn = &item->as.fn;
    char keybuf[512];
    const char *key = decl_key(c, item, fn->name, keybuf, sizeof(keybuf));
    size_t sym_index = add_symbol(c, key, SYM_FN, item->span);
    Symbol *sym;
    DustHirFunction *hir;
    DustSemType return_type;
    DustSemType *params = NULL;
    size_t i;
    bool valid = true;
    if (sym_index == SIZE_MAX) return false;
    sym = &c->symbols[sym_index];
    sym->item = item;
    sym->owner = c->file;
    if (c->multi && !c->current_is_root && strcmp(fn->name, "main") == 0 &&
        (item->is_pub || item->is_export)) {
        checker_error(c, item->span, DUST_E_MAIN,
                      "an imported module may not export 'main'");
    }
    hir = dust_hir_function_new(key, no_expected(), item->span);
    if (hir != NULL) {
        hir->is_extern = item->kind == DUST_ITEM_EXTERN;
        hir->is_export = item->is_export;
    }
    if (hir == NULL) {
        checker_oom(c, item->span);
        return false;
    }
    sym->hir_index = c->program->count;
    if (!dust_hir_add_function(c->program, hir)) {
        dust_hir_function_free(hir);
        checker_oom(c, item->span);
        return false;
    }
    c->hir_by_item[item_index] = hir;
    c->sym_by_item[item_index] = sym_index;
    if (fn->param_count != 0) {
        params = dust_alloc_array(fn->param_count, sizeof(*params));
        if (params == NULL) {
            checker_oom(c, item->span);
            return false;
        }
    }
    for (i = 0; i < fn->param_count; i++) {
        DustSemType param_type = resolve_type(c, fn->params[i].type);
        bool local_ok = false;
        size_t j;
        for (j = 0; j < i; j++) {
            if (strcmp(fn->params[j].name, fn->params[i].name) == 0) {
                checker_error(c, fn->params[i].span, DUST_E_DUP_PARAM,
                              "duplicate parameter '%s'", fn->params[i].name);
            }
        }
        if (fn->params[i].is_own && param_type.kind != DUST_STYPE_ERROR &&
            dust_sem_type_is_copy(param_type)) {
            checker_error(c, fn->params[i].span, DUST_E_UNSUPPORTED_TYPE,
                          "'own' is only valid for non-Copy parameter types, found %s",
                          dust_sem_type_name(param_type));
        }
        params[i] = param_type;
        if (param_type.kind == DUST_STYPE_ERROR) valid = false;
        (void)dust_hir_add_local(hir, fn->params[i].name, param_type,
                                 fn->params[i].is_own,
                                 fn->params[i].span, &local_ok);
        if (!local_ok) {
            free(params);
            checker_oom(c, fn->params[i].span);
            return false;
        }
        hir->locals[hir->local_count - 1].scope_depth = 1;
        hir->locals[hir->local_count - 1].is_owned = fn->params[i].is_own;
        hir->param_count++;
    }
    if (fn->param_count != 0) {
        sym->param_is_own = dust_alloc_array(fn->param_count, sizeof(bool));
        if (sym->param_is_own == NULL) {
            free(params);
            checker_oom(c, item->span);
            return false;
        }
        for (i = 0; i < fn->param_count; i++) {
            sym->param_is_own[i] = fn->params[i].is_own;
        }
    }
    return_type = resolve_type(c, fn->return_type);
    if (return_type.kind == DUST_STYPE_ERROR) valid = false;
    hir->return_type = return_type;
    if (item->kind == DUST_ITEM_EXTERN) {
        if (!ffi_validate(c, item, return_type, params, fn->param_count)) {
            valid = false;
        }
    }
    if (item->is_export) {
        if (!export_validate(c, item, return_type, params, fn->param_count)) {
            valid = false;
        }
    }
    sym->signature_valid = valid;
    if (!set_signature(c, sym, return_type, params, fn->param_count,
                       item->span)) {
        free(params);
        return false;
    }
    free(params);
    return true;
}

static bool predeclare_struct(Checker *c, const DustItem *item,
                              size_t item_index) {
    const DustStructDecl *decl = &item->as.struct_decl;
    char keybuf[512];
    const char *key = decl_key(c, item, decl->name, keybuf, sizeof(keybuf));
    size_t sym_index = add_symbol(c, key, SYM_STRUCT, item->span);
    Symbol *sym;
    size_t i;
    size_t j;
    size_t struct_id;
    bool ok = false;
    if (sym_index == SIZE_MAX) return false;
    sym = &c->symbols[sym_index];
    sym->item = item;
    sym->owner = c->file;
    c->sym_by_item[item_index] = sym_index;
    struct_id = dust_hir_add_struct(c->program, key, &ok);
    if (!ok) {
        checker_oom(c, item->span);
        return false;
    }
    sym->struct_id = (uint32_t)struct_id;
    for (i = 0; i < decl->field_count; i++) {
        DustSemType field_type;
        for (j = 0; j < i; j++) {
            if (strcmp(decl->fields[j].name, decl->fields[i].name) == 0) {
                checker_error(c, decl->fields[i].span, DUST_E_DUP_FIELD,
                              "duplicate field '%s'", decl->fields[i].name);
            }
        }
        field_type = resolve_type(c, decl->fields[i].type);
        if (field_type.kind != DUST_STYPE_ERROR &&
            !dust_sem_type_is_integer(field_type) &&
            field_type.kind != DUST_STYPE_BOOL &&
            field_type.kind != DUST_STYPE_STR) {
            checker_error(c, decl->fields[i].span, DUST_E_UNSUPPORTED_TYPE,
                          "struct field '%s' type %s is not a supported scalar",
                          decl->fields[i].name,
                          dust_sem_type_name(field_type));
            field_type = no_expected();
        }
        if (!dust_hir_struct_add_field(&c->program->structs[struct_id],
                                       decl->fields[i].name, field_type)) {
            checker_oom(c, decl->fields[i].span);
            return false;
        }
    }
    return true;
}

static bool predeclare_enum(Checker *c, const DustItem *item,
                            size_t item_index) {
    const DustEnumDecl *decl = &item->as.enum_decl;
    char keybuf[512];
    const char *key = decl_key(c, item, decl->name, keybuf, sizeof(keybuf));
    size_t sym_index = add_symbol(c, key, SYM_ENUM, item->span);
    Symbol *sym;
    DustHirEnum *en;
    size_t enum_id;
    size_t i;
    size_t j;
    size_t k;
    bool ok = false;
    if (sym_index == SIZE_MAX) return false;
    sym = &c->symbols[sym_index];
    sym->item = item;
    sym->owner = c->file;
    c->sym_by_item[item_index] = sym_index;
    enum_id = dust_hir_add_enum(c->program, key, &ok);
    if (!ok) {
        checker_oom(c, item->span);
        return false;
    }
    sym->enum_id = (uint32_t)enum_id;
    en = &c->program->enums[enum_id];
    for (i = 0; i < decl->variant_count; i++) {
        for (j = 0; j < i; j++) {
            if (strcmp(decl->variants[j].name, decl->variants[i].name) == 0) {
                checker_error(c, decl->variants[i].span, DUST_E_DUP_FIELD,
                              "duplicate enum variant '%s'",
                              decl->variants[i].name);
            }
        }
        if (!dust_hir_enum_add_variant(en, decl->variants[i].name)) {
            checker_oom(c, decl->variants[i].span);
            return false;
        }
        for (k = 0; k < decl->variants[i].payload_count; k++) {
            DustHirEnumVariant *variant =
                &en->variants[en->variant_count - 1];
            DustSemType payload_type =
                resolve_type(c, decl->variants[i].payload[k]);
            if (payload_type.kind != DUST_STYPE_ERROR &&
                !dust_sem_type_is_integer(payload_type) &&
                payload_type.kind != DUST_STYPE_BOOL &&
                payload_type.kind != DUST_STYPE_STR) {
                checker_error(c, decl->variants[i].payload[k]->span,
                              DUST_E_UNSUPPORTED_TYPE,
                              "enum payload field %zu of variant '%s' has type %s; "
                              "only scalar payloads are supported",
                              k, decl->variants[i].name,
                              dust_sem_type_name(payload_type));
                payload_type = no_expected();
            }
            if (!dust_hir_enum_variant_add_payload(variant, payload_type)) {
                checker_oom(c, decl->variants[i].payload[k]->span);
                return false;
            }
        }
    }
    return true;
}

static bool predeclare_const(Checker *c, const DustItem *item,
                             size_t item_index) {
    const DustConstDecl *decl = &item->as.const_decl;
    char keybuf[512];
    const char *key = decl_key(c, item, decl->name, keybuf, sizeof(keybuf));
    size_t sym_index = add_symbol(c, key, SYM_CONST, item->span);
    Symbol *sym;
    DustSemType type;
    if (sym_index == SIZE_MAX) return false;
    sym = &c->symbols[sym_index];
    sym->item = item;
    sym->owner = c->file;
    c->sym_by_item[item_index] = sym_index;
    type = resolve_type(c, decl->type);
    if (type.kind != DUST_STYPE_ERROR &&
        type.kind != DUST_STYPE_BOOL &&
        !dust_sem_type_is_integer(type)) {
        checker_error(c, decl->type->span, DUST_E_UNSUPPORTED_TYPE,
                      "constant type %s is not supported by the typed subset",
                      dust_sem_type_name(type));
        type = no_expected();
    }
    sym->type = type;
    sym->signature_valid = type.kind != DUST_STYPE_ERROR;
    return true;
}

static bool i64_add_overflow(int64_t a, int64_t b, int64_t *out) {
    if ((b > 0 && a > INT64_MAX - b) || (b < 0 && a < INT64_MIN - b)) {
        return true;
    }
    *out = a + b;
    return false;
}

static bool i64_sub_overflow(int64_t a, int64_t b, int64_t *out) {
    if ((b < 0 && a > INT64_MAX + b) || (b > 0 && a < INT64_MIN + b)) {
        return true;
    }
    *out = a - b;
    return false;
}

static bool i64_mul_overflow(int64_t a, int64_t b, int64_t *out) {
    int64_t result;
    if (a == 0 || b == 0) {
        *out = 0;
        return false;
    }
    if (a == -1 && b == INT64_MIN) return true;
    if (b == -1 && a == INT64_MIN) return true;
    if (a > 0) {
        if (b > 0) {
            if (a > INT64_MAX / b) return true;
        } else {
            if (b < INT64_MIN / a) return true;
        }
    } else {
        if (b > 0) {
            if (a < INT64_MIN / b) return true;
        } else {
            if (a != 0 && b < INT64_MAX / a) return true;
        }
    }
    result = a * b;
    *out = result;
    return false;
}

static bool fold_const_expr(Checker *c, const DustHirExpr *expr,
                            ConstValue *out);

static bool fold_const_expr(Checker *c, const DustHirExpr *expr,
                            ConstValue *out) {
    if (expr == NULL) {
        return false;
    }
    switch (expr->kind) {
        case DUST_HIR_INT:
            out->type = expr->type;
            out->bits = expr->as.int_lit.bits & type_mask(expr->type);
            return true;
        case DUST_HIR_BOOL:
            out->type = expr->type;
            out->bits = expr->as.bool_lit.value ? 1 : 0;
            return true;
        case DUST_HIR_UNARY: {
            ConstValue operand;
            if (!fold_const_expr(c, expr->as.unary.operand, &operand)) {
                return false;
            }
            out->type = expr->type;
            if (expr->as.unary.op == DUST_TOK_BANG) {
                if (operand.type.kind != DUST_STYPE_BOOL) {
                    checker_error(c, expr->span, DUST_E_CONST_EVAL,
                                  "constant ! requires bool");
                    return false;
                }
                out->bits = operand.bits == 0 ? 1 : 0;
                return true;
            }
            if (!dust_sem_type_is_integer(operand.type)) {
                checker_error(c, expr->span, DUST_E_CONST_EVAL,
                              "constant unary operator requires an integer");
                return false;
            }
            if (expr->as.unary.op == DUST_TOK_TILDE) {
                out->bits = (~operand.bits) & type_mask(operand.type);
                return true;
            }
            if (expr->as.unary.op == DUST_TOK_MINUS) {
                int64_t value = signed_bits_value(operand.bits, operand.type);
                unsigned bits = dust_sem_type_bits(operand.type);
                int64_t min = bits >= 64 ? INT64_MIN
                                         : -((int64_t)UINT64_C(1) << (bits - 1));
                if (value == min) {
                    checker_error(c, expr->span, DUST_E_CONST_EVAL,
                                  "constant negation overflows %s",
                                  dust_sem_type_name(operand.type));
                    return false;
                }
                out->bits = (uint64_t)(-value) & type_mask(operand.type);
                return true;
            }
            checker_error(c, expr->span, DUST_E_CONST_EVAL,
                          "unsupported constant unary operator");
            return false;
        }
        case DUST_HIR_BINARY: {
            ConstValue left;
            ConstValue right;
            DustTokenKind op = expr->as.binary.op;
            DustSemType type;
            if (!fold_const_expr(c, expr->as.binary.lhs, &left) ||
                !fold_const_expr(c, expr->as.binary.rhs, &right)) {
                return false;
            }
            if (is_logical_op(op)) {
                if (left.type.kind != DUST_STYPE_BOOL ||
                    right.type.kind != DUST_STYPE_BOOL) {
                    checker_error(c, expr->span, DUST_E_CONST_EVAL,
                                  "constant logical operator requires bool");
                    return false;
                }
                out->type = dust_sem_type_make(DUST_STYPE_BOOL);
                if (op == DUST_TOK_ANDAND) {
                    out->bits = (left.bits != 0 && right.bits != 0) ? 1 : 0;
                } else {
                    out->bits = (left.bits != 0 || right.bits != 0) ? 1 : 0;
                }
                return true;
            }
            if (is_comparison_op(op)) {
                bool equal = left.bits == right.bits;
                bool result = false;
                if (left.type.kind != right.type.kind) {
                    checker_error(c, expr->span, DUST_E_CONST_EVAL,
                                  "constant comparison type mismatch");
                    return false;
                }
                switch (op) {
                    case DUST_TOK_EQEQ: result = equal; break;
                    case DUST_TOK_NE: result = !equal; break;
                    default:
                        if (!dust_sem_type_is_integer(left.type)) {
                            checker_error(c, expr->span, DUST_E_CONST_EVAL,
                                          "constant ordering comparison requires integers");
                            return false;
                        }
                        if (dust_sem_type_is_signed(left.type)) {
                            int64_t a = signed_bits_value(left.bits, left.type);
                            int64_t b = signed_bits_value(right.bits, right.type);
                            if (op == DUST_TOK_LT) result = a < b;
                            else if (op == DUST_TOK_LE) result = a <= b;
                            else if (op == DUST_TOK_GT) result = a > b;
                            else result = a >= b;
                        } else {
                            if (op == DUST_TOK_LT) result = left.bits < right.bits;
                            else if (op == DUST_TOK_LE) result = left.bits <= right.bits;
                            else if (op == DUST_TOK_GT) result = left.bits > right.bits;
                            else result = left.bits >= right.bits;
                        }
                        break;
                }
                out->type = dust_sem_type_make(DUST_STYPE_BOOL);
                out->bits = result ? 1 : 0;
                return true;
            }
            if (!dust_sem_type_is_integer(left.type) ||
                !dust_sem_type_equal(left.type, right.type)) {
                checker_error(c, expr->span, DUST_E_CONST_EVAL,
                              "constant arithmetic requires matching integer types");
                return false;
            }
            type = left.type;
            out->type = type;
            if (op == DUST_TOK_SHL || op == DUST_TOK_SHR) {
                unsigned width = dust_sem_type_bits(type);
                uint64_t count = right.bits;
                if (count >= width) {
                    checker_error(c, expr->span, DUST_E_CONST_EVAL,
                                  "constant shift count out of range");
                    return false;
                }
                if (op == DUST_TOK_SHL) {
                    out->bits = (left.bits << count) & type_mask(type);
                } else if (dust_sem_type_is_signed(type)) {
                    int64_t value = signed_bits_value(left.bits, type);
                    out->bits = ((uint64_t)(value >> count)) & type_mask(type);
                } else {
                    out->bits = (left.bits >> count) & type_mask(type);
                }
                return true;
            }
            if (op == DUST_TOK_AMP || op == DUST_TOK_PIPE || op == DUST_TOK_CARET) {
                if (op == DUST_TOK_AMP) out->bits = left.bits & right.bits;
                else if (op == DUST_TOK_PIPE) out->bits = left.bits | right.bits;
                else out->bits = left.bits ^ right.bits;
                out->bits &= type_mask(type);
                return true;
            }
            if (dust_sem_type_is_signed(type)) {
                int64_t a = signed_bits_value(left.bits, type);
                int64_t b = signed_bits_value(right.bits, type);
                int64_t result = 0;
                bool overflow = false;
                if (op == DUST_TOK_PLUS) overflow = i64_add_overflow(a, b, &result);
                else if (op == DUST_TOK_MINUS) overflow = i64_sub_overflow(a, b, &result);
                else if (op == DUST_TOK_STAR) overflow = i64_mul_overflow(a, b, &result);
                else if (op == DUST_TOK_SLASH || op == DUST_TOK_PERCENT) {
                    unsigned bits = dust_sem_type_bits(type);
                    int64_t min = bits >= 64 ? INT64_MIN
                                             : -((int64_t)UINT64_C(1) << (bits - 1));
                    if (b == 0) {
                        checker_error(c, expr->span, DUST_E_DIV_ZERO,
                                      "constant division by zero");
                        return false;
                    }
                    if (a == min && b == -1) {
                        overflow = true;
                    } else {
                        result = op == DUST_TOK_SLASH ? a / b : a % b;
                    }
                } else {
                    checker_error(c, expr->span, DUST_E_CONST_EVAL,
                                  "unsupported constant arithmetic operator");
                    return false;
                }
                if (overflow || !signed_range(type, result)) {
                    checker_error(c, expr->span, DUST_E_CONST_EVAL,
                                  "constant arithmetic overflows %s",
                                  dust_sem_type_name(type));
                    return false;
                }
                out->bits = (uint64_t)result & type_mask(type);
                return true;
            }
            {
                uint64_t a = left.bits & type_mask(type);
                uint64_t b = right.bits & type_mask(type);
                uint64_t result = 0;
                uint64_t max = type_max_positive(type);
                if (op == DUST_TOK_PLUS) {
                    if (a > max - b) goto const_overflow;
                    result = a + b;
                } else if (op == DUST_TOK_MINUS) {
                    if (a < b) goto const_overflow;
                    result = a - b;
                } else if (op == DUST_TOK_STAR) {
                    if (a != 0 && b > max / a) goto const_overflow;
                    result = a * b;
                } else if (op == DUST_TOK_SLASH || op == DUST_TOK_PERCENT) {
                    if (b == 0) {
                        checker_error(c, expr->span, DUST_E_DIV_ZERO,
                                      "constant division by zero");
                        return false;
                    }
                    result = op == DUST_TOK_SLASH ? a / b : a % b;
                } else {
                    checker_error(c, expr->span, DUST_E_CONST_EVAL,
                                  "unsupported constant arithmetic operator");
                    return false;
                }
                if (!unsigned_range(type, result)) {
                    goto const_overflow;
                }
                out->bits = result & type_mask(type);
                return true;
const_overflow:
                checker_error(c, expr->span, DUST_E_CONST_EVAL,
                              "constant arithmetic overflows %s",
                              dust_sem_type_name(type));
                return false;
            }
        }
        case DUST_HIR_CAST: {
            ConstValue operand;
            if (!fold_const_expr(c, expr->as.cast.operand, &operand)) {
                return false;
            }
            if (!dust_sem_type_is_integer(operand.type) ||
                !dust_sem_type_is_integer(expr->type)) {
                checker_error(c, expr->span, DUST_E_CONST_EVAL,
                              "constant cast requires integer types");
                return false;
            }
            out->type = expr->type;
            if (!dust_sem_type_is_signed(operand.type)) {
                uint64_t value = operand.bits & type_mask(operand.type);
                if (dust_sem_type_is_signed(expr->type)) {
                    if (value > type_max_positive(expr->type)) {
                        checker_error(c, expr->span, DUST_E_CONST_EVAL,
                                      "constant cast overflows %s",
                                      dust_sem_type_name(expr->type));
                        return false;
                    }
                    out->bits = value & type_mask(expr->type);
                } else {
                    if (!unsigned_range(expr->type, value)) {
                        checker_error(c, expr->span, DUST_E_CONST_EVAL,
                                      "constant cast overflows %s",
                                      dust_sem_type_name(expr->type));
                        return false;
                    }
                    out->bits = value & type_mask(expr->type);
                }
                return true;
            }
            {
                int64_t value = signed_bits_value(operand.bits, operand.type);
                if (dust_sem_type_is_signed(expr->type)) {
                    if (!signed_range(expr->type, value)) {
                        checker_error(c, expr->span, DUST_E_CONST_EVAL,
                                      "constant cast overflows %s",
                                      dust_sem_type_name(expr->type));
                        return false;
                    }
                } else if (value < 0 ||
                           !unsigned_range(expr->type, (uint64_t)value)) {
                    checker_error(c, expr->span, DUST_E_CONST_EVAL,
                                  "constant cast to %s cannot represent negative or out-of-range value",
                                  dust_sem_type_name(expr->type));
                    return false;
                }
                out->bits = (uint64_t)value & type_mask(expr->type);
                return true;
            }
        }
        default:
            checker_error(c, expr->span, DUST_E_CONST_EVAL,
                          "expression is not a supported constant expression");
            return false;
    }
}

static bool evaluate_const(Checker *c, size_t item_index) {
    const DustItem *item = c->file->items[item_index];
    const DustConstDecl *decl = &item->as.const_decl;
    Symbol *sym;
    DustHirExpr *expr;
    ConstValue value;
    if (item_index >= c->file->count || c->sym_by_item[item_index] == SIZE_MAX) {
        return true;
    }
    sym = &c->symbols[c->sym_by_item[item_index]];
    if (!sym->signature_valid) {
        return true;
    }
    expr = check_expr(c, NULL, decl->value, sym->type);
    if (expr == NULL) {
        return false;
    }
    if (!dust_sem_type_equal(expr->type, sym->type) &&
        expr->type.kind != DUST_STYPE_ERROR) {
        checker_error(c, decl->value->span, DUST_E_TYPE_MISMATCH,
                      "constant '%s' expects %s, found %s", decl->name,
                      dust_sem_type_name(sym->type),
                      dust_sem_type_name(expr->type));
    }
    if (fold_const_expr(c, expr, &value)) {
        sym->const_bits = value.bits;
        sym->const_evaluated = true;
    }
    dust_hir_expr_free(expr);
    return true;
}

static bool check_function_item(Checker *c, size_t item_index) {
    const DustItem *item = c->file->items[item_index];
    DustHirFunction *fn = c->hir_by_item[item_index];
    FnCheck fc;
    DustHirBlock top;
    bool returns = false;
    if (fn == NULL) {
        return true;
    }
    memset(&fc, 0, sizeof(fc));
    fc.c = c;
    fc.fn = fn;
    top.items = NULL;
    top.count = 0;
    top.cap = 0;
    top.span = item->as.fn.body->span;
    if (!fncheck_push_scope(&fc)) {
        free(fc.scopes);
        return false;
    }
    fc.scopes[0].start = 0; /* params and top-level body locals share one scope */
    fc.scopes[0].end = fn->local_count;
    fc.emit_block = &top;
    if (!check_block_items(&fc, item->as.fn.body, &top, &returns)) {
        fncheck_pop_scope(&fc);
        fncheck_free_snapshot(&fc.pre_loop);
        if (fc.have_break_state) fncheck_free_snapshot(&fc.break_state);
        free(fc.scopes);
        free(fc.borrows);
        free(fc.loop_scopes);
        dust_hir_block_free(&top);
        return false;
    }
    fncheck_pop_scope(&fc);
    free(fc.scopes);
    free(fc.borrows);
    free(fc.loop_scopes);
    fn->body = top.items;
    fn->body_count = top.count;
    fn->body_cap = top.cap;
    if (fn->return_type.kind != DUST_STYPE_UNIT &&
        fn->return_type.kind != DUST_STYPE_ERROR && !returns) {
        checker_error(c, item->span, DUST_E_MISSING_RETURN,
                      "function '%s' must return a value of type %s on all paths",
                      fn->name, dust_sem_type_name(fn->return_type));
    }
    return true;
}

static bool check_main(Checker *c) {
    size_t i;
    Symbol *main_symbol = NULL;
    size_t main_count = 0;
    for (i = 0; i < c->symbol_count; i++) {
        if (c->symbols[i].kind == SYM_FN &&
            strcmp(c->symbols[i].name, "main") == 0) {
            main_symbol = &c->symbols[i];
            main_count++;
        }
    }
    if (main_count == 0) {
        checker_error(c, c->file->span, DUST_E_MAIN,
                      "build requires a function named 'main'");
        return true;
    }
    if (main_count > 1) {
        checker_error(c, c->file->span, DUST_E_MAIN,
                      "build requires exactly one 'main' function; found %zu",
                      main_count);
    }
    if (main_symbol != NULL) {
        bool valid_return = main_symbol->type.kind == DUST_STYPE_I32 ||
                            main_symbol->type.kind == DUST_STYPE_UNIT;
        if (!valid_return) {
            checker_error(c, main_symbol->span, DUST_E_MAIN,
                          "'main' must return i32 or (), found %s",
                          dust_sem_type_name(main_symbol->type));
        }
        if (main_symbol->param_count != 0) {
            checker_error(c, main_symbol->span, DUST_E_MAIN,
                          "'main' must not take parameters");
        }
    }
    return true;
}

typedef struct CheckInput {
    const DustFile *file;
    const char *module_name; /* NULL in single-file mode */
    bool is_root;
} CheckInput;

static void free_check_arrays(size_t **sym_arrays,
                              DustHirFunction ***hir_arrays,
                              const CheckInput *inputs, size_t input_count) {
    size_t m;
    if (sym_arrays != NULL) {
        for (m = 0; m < input_count; m++) {
            free(sym_arrays[m]);
        }
        free(sym_arrays);
    }
    if (hir_arrays != NULL) {
        for (m = 0; m < input_count; m++) {
            free(hir_arrays[m]);
        }
        free(hir_arrays);
    }
    (void)inputs;
}

static bool check_inputs(const CheckInput *inputs, size_t input_count,
                         bool multi, bool require_main, DustDiagnostics *diags,
                         DustHirProgram **out_program) {
    Checker c;
    size_t i;
    size_t m;
    DustHirProgram *program;
    size_t **sym_arrays = NULL;
    DustHirFunction ***hir_arrays = NULL;
    memset(&c, 0, sizeof(c));
    c.diags = diags;
    c.multi = multi;
    *out_program = NULL;
    program = dust_hir_program_new();
    if (program == NULL) {
        DustSpan span = input_count != 0 ? inputs[0].file->span
                                         : (DustSpan){ 0, 0, 0 };
        (void)dust_diag_addf(diags, DUST_SEV_ERROR, DUST_E_OOM, span,
                             "out of memory while creating HIR");
        return false;
    }
    c.program = program;
    if (input_count != 0) {
        sym_arrays = dust_alloc_array(input_count, sizeof(*sym_arrays));
        hir_arrays = dust_alloc_array(input_count, sizeof(*hir_arrays));
        if (sym_arrays == NULL || hir_arrays == NULL) {
            free(sym_arrays);
            free(hir_arrays);
            dust_hir_program_free(program);
            (void)dust_diag_addf(diags, DUST_SEV_ERROR, DUST_E_OOM,
                                 inputs[0].file->span,
                                 "out of memory while creating symbol tables");
            return false;
        }
        memset(sym_arrays, 0, input_count * sizeof(*sym_arrays));
        memset(hir_arrays, 0, input_count * sizeof(*hir_arrays));
        for (m = 0; m < input_count; m++) {
            const DustFile *file = inputs[m].file;
            if (file->count == 0) {
                continue;
            }
            sym_arrays[m] = dust_alloc_array(file->count, sizeof(size_t));
            hir_arrays[m] = dust_alloc_array(file->count,
                                             sizeof(DustHirFunction *));
            if (sym_arrays[m] == NULL || hir_arrays[m] == NULL) {
                free_check_arrays(sym_arrays, hir_arrays, inputs, input_count);
                dust_hir_program_free(program);
                (void)dust_diag_addf(diags, DUST_SEV_ERROR, DUST_E_OOM,
                                     file->span,
                                     "out of memory while creating symbol tables");
                return false;
            }
            for (i = 0; i < file->count; i++) {
                sym_arrays[m][i] = SIZE_MAX;
            }
            memset(hir_arrays[m], 0,
                   file->count * sizeof(DustHirFunction *));
        }
    }
    if (!predeclare_builtins(&c)) {
        goto fail;
    }
    /* Type declarations first so any function signature may name them. */
    for (m = 0; m < input_count; m++) {
        const DustFile *file = inputs[m].file;
        c.file = file;
        c.current_module = inputs[m].module_name;
        c.current_is_root = inputs[m].is_root;
        c.sym_by_item = sym_arrays != NULL ? sym_arrays[m] : NULL;
        c.hir_by_item = hir_arrays != NULL ? hir_arrays[m] : NULL;
        for (i = 0; i < file->count; i++) {
            const DustItem *item = file->items[i];
            bool ok = true;
            switch (item->kind) {
                case DUST_ITEM_STRUCT: ok = predeclare_struct(&c, item, i); break;
                case DUST_ITEM_ENUM: ok = predeclare_enum(&c, item, i); break;
                default: break;
            }
            if (!ok || c.oom) {
                goto fail;
            }
        }
    }
    for (m = 0; m < input_count; m++) {
        const DustFile *file = inputs[m].file;
        c.file = file;
        c.current_module = inputs[m].module_name;
        c.current_is_root = inputs[m].is_root;
        c.sym_by_item = sym_arrays != NULL ? sym_arrays[m] : NULL;
        c.hir_by_item = hir_arrays != NULL ? hir_arrays[m] : NULL;
        for (i = 0; i < file->count; i++) {
            const DustItem *item = file->items[i];
            bool ok = true;
            switch (item->kind) {
                case DUST_ITEM_FN:
                case DUST_ITEM_EXTERN:
                    ok = predeclare_function(&c, item, i);
                    break;
                case DUST_ITEM_CONST:
                    ok = predeclare_const(&c, item, i);
                    break;
                default: break;
            }
            if (!ok || c.oom) {
                goto fail;
            }
        }
    }
    for (m = 0; m < input_count; m++) {
        const DustFile *file = inputs[m].file;
        c.file = file;
        c.current_module = inputs[m].module_name;
        c.current_is_root = inputs[m].is_root;
        c.sym_by_item = sym_arrays != NULL ? sym_arrays[m] : NULL;
        c.hir_by_item = hir_arrays != NULL ? hir_arrays[m] : NULL;
        for (i = 0; i < file->count; i++) {
            if (file->items[i]->kind == DUST_ITEM_CONST) {
                if (!evaluate_const(&c, i) || c.oom) {
                    goto fail;
                }
            }
        }
    }
    for (m = 0; m < input_count; m++) {
        const DustFile *file = inputs[m].file;
        c.file = file;
        c.current_module = inputs[m].module_name;
        c.current_is_root = inputs[m].is_root;
        c.sym_by_item = sym_arrays != NULL ? sym_arrays[m] : NULL;
        c.hir_by_item = hir_arrays != NULL ? hir_arrays[m] : NULL;
        for (i = 0; i < file->count; i++) {
            if (file->items[i]->kind == DUST_ITEM_FN) {
                if (!check_function_item(&c, i) || c.oom) {
                    goto fail;
                }
            }
        }
    }
    if (require_main) {
        for (m = 0; m < input_count; m++) {
            if (inputs[m].is_root) {
                c.file = inputs[m].file;
                c.current_module = inputs[m].module_name;
                c.current_is_root = true;
                break;
            }
        }
        (void)check_main(&c);
    }
    if (c.oom) {
        goto fail;
    }
    for (i = 0; i < c.symbol_count; i++) {
        free(c.symbols[i].name);
        free(c.symbols[i].params);
        free(c.symbols[i].param_is_own);
    }
    free(c.symbols);
    free_check_arrays(sym_arrays, hir_arrays, inputs, input_count);
    *out_program = program;
    return true;

fail:
    for (i = 0; i < c.symbol_count; i++) {
        free(c.symbols[i].name);
        free(c.symbols[i].params);
        free(c.symbols[i].param_is_own);
    }
    free(c.symbols);
    free_check_arrays(sym_arrays, hir_arrays, inputs, input_count);
    dust_hir_program_free(program);
    return !c.oom;
}

bool dust_check_program(const DustFile *file, bool require_main,
                        DustDiagnostics *diags, DustHirProgram **out_program) {
    CheckInput input;
    input.file = file;
    input.module_name = NULL;
    input.is_root = true;
    return check_inputs(&input, 1, false, require_main, diags, out_program);
}

bool dust_check_modules(const DustModuleSet *set, bool require_main,
                        DustDiagnostics *diags, DustHirProgram **out_program) {
    CheckInput *inputs;
    size_t i;
    bool ok;
    *out_program = NULL;
    if (set == NULL || set->count == 0) {
        DustSpan span = { 0, 0, 0 };
        (void)dust_diag_addf(diags, DUST_SEV_ERROR, DUST_E_INTERNAL, span,
                             "no modules were loaded");
        return false;
    }
    inputs = dust_alloc_array(set->count, sizeof(*inputs));
    if (inputs == NULL) {
        (void)dust_diag_addf(diags, DUST_SEV_ERROR, DUST_E_OOM,
                             set->modules[0].ast->span,
                             "out of memory while listing modules");
        return false;
    }
    for (i = 0; i < set->count; i++) {
        inputs[i].file = set->modules[i].ast;
        inputs[i].module_name = set->modules[i].name;
        inputs[i].is_root = set->modules[i].is_root;
    }
    ok = check_inputs(inputs, set->count, true, require_main, diags,
                      out_program);
    free(inputs);
    return ok;
}
