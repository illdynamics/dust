#include <dust/hir.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

DustSemType dust_sem_type_make(DustSemTypeKind kind) {
    DustSemType type;
    type.kind = kind;
    type.elem_kind = DUST_STYPE_ERROR;
    type.ref_target_kind = DUST_STYPE_ERROR;
    type.array_len = 0;
    type.struct_id = 0;
    type.enum_id = 0;
    return type;
}

DustSemType dust_sem_type_array(DustSemTypeKind elem_kind, uint32_t len) {
    DustSemType type = dust_sem_type_make(DUST_STYPE_ARRAY);
    type.elem_kind = elem_kind;
    type.array_len = len;
    return type;
}

DustSemType dust_sem_type_struct(uint32_t struct_id) {
    DustSemType type = dust_sem_type_make(DUST_STYPE_STRUCT);
    type.struct_id = struct_id;
    return type;
}

DustSemType dust_sem_type_enum(uint32_t enum_id) {
    DustSemType type = dust_sem_type_make(DUST_STYPE_ENUM);
    type.enum_id = enum_id;
    return type;
}

DustSemType dust_sem_type_slice(DustSemTypeKind elem_kind) {
    DustSemType type = dust_sem_type_make(DUST_STYPE_SLICE);
    type.elem_kind = elem_kind;
    return type;
}

DustSemType dust_sem_type_ref(DustSemType target, bool is_mut) {
    DustSemType type =
        dust_sem_type_make(is_mut ? DUST_STYPE_REF_MUT : DUST_STYPE_REF);
    type.ref_target_kind = target.kind;
    if (target.kind == DUST_STYPE_ARRAY || target.kind == DUST_STYPE_SLICE) {
        type.elem_kind = target.elem_kind;
    }
    type.array_len = target.array_len;
    type.struct_id = target.struct_id;
    type.enum_id = target.enum_id;
    return type;
}

DustSemType dust_sem_type_ref_target(DustSemType type) {
    if (!dust_sem_type_is_ref(type)) {
        return dust_sem_type_make(DUST_STYPE_ERROR);
    }
    switch (type.ref_target_kind) {
        case DUST_STYPE_ARRAY:
            return dust_sem_type_array(type.elem_kind, type.array_len);
        case DUST_STYPE_SLICE:
            return dust_sem_type_slice(type.elem_kind);
        case DUST_STYPE_STRUCT:
            return dust_sem_type_struct(type.struct_id);
        case DUST_STYPE_ENUM:
            return dust_sem_type_enum(type.enum_id);
        default:
            return dust_sem_type_make(type.ref_target_kind);
    }
}

bool dust_sem_type_is_ref(DustSemType type) {
    return type.kind == DUST_STYPE_REF || type.kind == DUST_STYPE_REF_MUT;
}

bool dust_sem_type_is_ref_mut(DustSemType type) {
    return type.kind == DUST_STYPE_REF_MUT;
}

DustSemType dust_sem_type_array_elem(DustSemType type) {
    return dust_sem_type_make(type.kind == DUST_STYPE_ARRAY ? type.elem_kind
                                                            : DUST_STYPE_ERROR);
}

bool dust_sem_type_is_array(DustSemType type) {
    return type.kind == DUST_STYPE_ARRAY;
}

DustSemType dust_sem_type_slice_elem(DustSemType type) {
    return dust_sem_type_make(type.kind == DUST_STYPE_SLICE ? type.elem_kind
                                                             : DUST_STYPE_ERROR);
}

bool dust_sem_type_is_slice(DustSemType type) {
    return type.kind == DUST_STYPE_SLICE;
}

const char *dust_sem_type_name(DustSemType type) {
    static char array_names[8][64];
    static unsigned next_name;
    if (type.kind == DUST_STYPE_ARRAY) {
        char *buf = array_names[next_name++ % 8];
        (void)snprintf(buf, sizeof(array_names[0]), "[%s; %u]",
                       dust_sem_type_name(dust_sem_type_make(type.elem_kind)),
                       type.array_len);
        return buf;
    }
    if (type.kind == DUST_STYPE_SLICE) {
        char *buf = array_names[next_name++ % 8];
        (void)snprintf(buf, sizeof(array_names[0]), "[%s]",
                       dust_sem_type_name(dust_sem_type_make(type.elem_kind)));
        return buf;
    }
    if (type.kind == DUST_STYPE_STRUCT) {
        char *buf = array_names[next_name++ % 8];
        (void)snprintf(buf, sizeof(array_names[0]), "struct#%u",
                       type.struct_id);
        return buf;
    }
    if (type.kind == DUST_STYPE_ENUM) {
        char *buf = array_names[next_name++ % 8];
        (void)snprintf(buf, sizeof(array_names[0]), "enum#%u",
                       type.enum_id);
        return buf;
    }
    if (type.kind == DUST_STYPE_REF || type.kind == DUST_STYPE_REF_MUT) {
        char *buf = array_names[next_name++ % 8];
        (void)snprintf(buf, sizeof(array_names[0]), "%s%s",
                       type.kind == DUST_STYPE_REF_MUT ? "&mut " : "&",
                       dust_sem_type_name(dust_sem_type_ref_target(type)));
        return buf;
    }
    switch (type.kind) {
        case DUST_STYPE_ERROR: return "<error>";
        case DUST_STYPE_UNIT: return "()";
        case DUST_STYPE_BOOL: return "bool";
        case DUST_STYPE_I8: return "i8";
        case DUST_STYPE_I16: return "i16";
        case DUST_STYPE_I32: return "i32";
        case DUST_STYPE_I64: return "i64";
        case DUST_STYPE_U8: return "u8";
        case DUST_STYPE_U16: return "u16";
        case DUST_STYPE_U32: return "u32";
        case DUST_STYPE_U64: return "u64";
        case DUST_STYPE_ISIZE: return "isize";
        case DUST_STYPE_USIZE: return "usize";
        case DUST_STYPE_STR: return "str";
        case DUST_STYPE_BUF: return "Buf";
        case DUST_STYPE_HANDLE: return "Handle";
        case DUST_STYPE_CAP_FS: return "FsCap";
        case DUST_STYPE_CAP_ARGS: return "ArgsCap";
        case DUST_STYPE_ARRAY: return "<array>";
        default: return "<unknown>";
    }
}

bool dust_sem_type_equal(DustSemType a, DustSemType b) {
    if (a.kind != b.kind) return false;
    if (a.kind == DUST_STYPE_ARRAY) {
        return a.elem_kind == b.elem_kind && a.array_len == b.array_len;
    }
    if (a.kind == DUST_STYPE_SLICE) {
        return a.elem_kind == b.elem_kind;
    }
    if (a.kind == DUST_STYPE_STRUCT) {
        return a.struct_id == b.struct_id;
    }
    if (a.kind == DUST_STYPE_ENUM) {
        return a.enum_id == b.enum_id;
    }
    if (a.kind == DUST_STYPE_REF || a.kind == DUST_STYPE_REF_MUT) {
        return dust_sem_type_equal(dust_sem_type_ref_target(a),
                                   dust_sem_type_ref_target(b));
    }
    return true;
}

bool dust_sem_type_is_integer(DustSemType type) {
    return type.kind >= DUST_STYPE_I8 && type.kind <= DUST_STYPE_USIZE;
}

bool dust_sem_type_is_signed(DustSemType type) {
    switch (type.kind) {
        case DUST_STYPE_I8:
        case DUST_STYPE_I16:
        case DUST_STYPE_I32:
        case DUST_STYPE_I64:
        case DUST_STYPE_ISIZE:
            return true;
        default:
            return false;
    }
}

unsigned dust_sem_type_bits(DustSemType type) {
    switch (type.kind) {
        case DUST_STYPE_I8:
        case DUST_STYPE_U8: return 8;
        case DUST_STYPE_I16:
        case DUST_STYPE_U16: return 16;
        case DUST_STYPE_I32:
        case DUST_STYPE_U32: return 32;
        case DUST_STYPE_I64:
        case DUST_STYPE_U64: return 64;
        case DUST_STYPE_ISIZE:
        case DUST_STYPE_USIZE: return (unsigned)(sizeof(void *) * 8);
        case DUST_STYPE_BOOL: return 1;
        case DUST_STYPE_ENUM: return 32;
        default: return 0;
    }
}

bool dust_sem_type_is_copy(DustSemType type) {
    /* Only owning byte buffers are non-Copy in the current subset. Everything
     * else (scalars, static str views, fixed arrays, structs/enums with scalar
     * fields, and non-owning slices) duplicates its bits without an ownership
     * obligation. S06 later refines this as non-Copy aggregates are added. */
    return type.kind != DUST_STYPE_ERROR && type.kind != DUST_STYPE_BUF &&
           type.kind != DUST_STYPE_HANDLE;
}

static void *hir_alloc(size_t size) {
    void *ptr = dust_alloc_array(1, size);
    if (ptr != NULL) {
        memset(ptr, 0, size);
    }
    return ptr;
}

DustHirExpr *dust_hir_expr_new(DustHirExprKind kind, DustSemType type,
                               DustSpan span) {
    DustHirExpr *expr = hir_alloc(sizeof(*expr));
    if (expr != NULL) {
        expr->kind = kind;
        expr->type = type;
        expr->span = span;
        expr->region_depth = 0;
    }
    return expr;
}

DustHirStmt *dust_hir_stmt_new(DustHirStmtKind kind, DustSpan span) {
    DustHirStmt *stmt = hir_alloc(sizeof(*stmt));
    if (stmt != NULL) {
        stmt->kind = kind;
        stmt->span = span;
    }
    return stmt;
}

DustHirBlock *dust_hir_block_new(DustSpan span) {
    DustHirBlock *block = hir_alloc(sizeof(*block));
    if (block != NULL) {
        block->span = span;
    }
    return block;
}

DustHirFunction *dust_hir_function_new(const char *name, DustSemType return_type,
                                       DustSpan span) {
    DustHirFunction *fn = hir_alloc(sizeof(*fn));
    if (fn == NULL) {
        return NULL;
    }
    fn->name = dust_strndup(name, strlen(name));
    if (fn->name == NULL) {
        free(fn);
        return NULL;
    }
    fn->return_type = return_type;
    fn->span = span;
    return fn;
}

DustHirProgram *dust_hir_program_new(void) {
    return hir_alloc(sizeof(DustHirProgram));
}

size_t dust_hir_add_local(DustHirFunction *fn, const char *name,
                          DustSemType type, bool is_mutable, DustSpan span,
                          bool *ok) {
    DustHirLocal *next;
    char *copy;
    size_t new_cap;
    if (fn->local_count == fn->local_cap) {
        new_cap = fn->local_cap == 0 ? 8 : fn->local_cap * 2;
        if (new_cap < fn->local_cap) {
            if (ok != NULL) *ok = false;
            return SIZE_MAX;
        }
        next = dust_realloc_array(fn->locals, new_cap, sizeof(*fn->locals));
        if (next == NULL) {
            if (ok != NULL) *ok = false;
            return SIZE_MAX;
        }
        fn->locals = next;
        fn->local_cap = new_cap;
    }
    copy = dust_strndup(name, strlen(name));
    if (copy == NULL) {
        if (ok != NULL) *ok = false;
        return SIZE_MAX;
    }
    fn->locals[fn->local_count].name = copy;
    fn->locals[fn->local_count].type = type;
    fn->locals[fn->local_count].is_mutable = is_mutable;
    fn->locals[fn->local_count].span = span;
    fn->locals[fn->local_count].moved = false;
    fn->locals[fn->local_count].moved_span = (DustSpan){ 0, 0, 0 };
    fn->locals[fn->local_count].scope_depth = 0;
    fn->locals[fn->local_count].mut_borrowed = false;
    fn->locals[fn->local_count].shared_borrows = 0;
    fn->locals[fn->local_count].borrow_span = (DustSpan){ 0, 0, 0 };
    fn->locals[fn->local_count].is_owned = false;
    fn->locals[fn->local_count].linear_consumed = false;
    fn->locals[fn->local_count].linear_checked = false;
    if (ok != NULL) *ok = true;
    return fn->local_count++;
}

bool dust_hir_add_stmt(DustHirFunction *fn, DustHirStmt *stmt) {
    DustHirStmt **next;
    size_t new_cap;
    if (fn->body_count == fn->body_cap) {
        new_cap = fn->body_cap == 0 ? 8 : fn->body_cap * 2;
        if (new_cap < fn->body_cap) {
            return false;
        }
        next = dust_realloc_array(fn->body, new_cap, sizeof(*fn->body));
        if (next == NULL) {
            return false;
        }
        fn->body = next;
        fn->body_cap = new_cap;
    }
    fn->body[fn->body_count++] = stmt;
    return true;
}

bool dust_hir_block_add(DustHirBlock *block, DustHirStmt *stmt) {
    DustHirStmt **next;
    size_t new_cap;
    if (block->count == block->cap) {
        new_cap = block->cap == 0 ? 8 : block->cap * 2;
        if (new_cap < block->cap) {
            return false;
        }
        next = dust_realloc_array(block->items, new_cap, sizeof(*block->items));
        if (next == NULL) {
            return false;
        }
        block->items = next;
        block->cap = new_cap;
    }
    block->items[block->count++] = stmt;
    return true;
}

bool dust_hir_add_function(DustHirProgram *program, DustHirFunction *fn) {
    DustHirFunction **next;
    size_t new_cap;
    if (program->count == program->cap) {
        new_cap = program->cap == 0 ? 4 : program->cap * 2;
        if (new_cap < program->cap) {
            return false;
        }
        next = dust_realloc_array(program->functions, new_cap,
                                  sizeof(*program->functions));
        if (next == NULL) {
            return false;
        }
        program->functions = next;
        program->cap = new_cap;
    }
    program->functions[program->count++] = fn;
    return true;
}

bool dust_hir_call_add_arg(DustHirExpr *call, DustHirExpr *arg) {
    DustHirExpr **next;
    size_t new_cap;
    if (call == NULL || call->kind != DUST_HIR_CALL) {
        return false;
    }
    if (call->as.call.arg_count == call->as.call.arg_cap) {
        new_cap = call->as.call.arg_cap == 0 ? 4 : call->as.call.arg_cap * 2;
        if (new_cap < call->as.call.arg_cap) {
            return false;
        }
        next = dust_realloc_array(call->as.call.args, new_cap,
                                  sizeof(*call->as.call.args));
        if (next == NULL) {
            return false;
        }
        call->as.call.args = next;
        call->as.call.arg_cap = new_cap;
    }
    call->as.call.args[call->as.call.arg_count++] = arg;
    return true;
}

bool dust_hir_array_add(DustHirExpr *array, DustHirExpr *element) {
    DustHirExpr **next;
    size_t new_cap;
    if (array == NULL || array->kind != DUST_HIR_ARRAY) {
        return false;
    }
    if (array->as.array.count == array->as.array.cap) {
        new_cap = array->as.array.cap == 0 ? 4 : array->as.array.cap * 2;
        if (new_cap < array->as.array.cap) return false;
        next = dust_realloc_array(array->as.array.elements, new_cap,
                                  sizeof(*array->as.array.elements));
        if (next == NULL) return false;
        array->as.array.elements = next;
        array->as.array.cap = new_cap;
    }
    array->as.array.elements[array->as.array.count++] = element;
    return true;
}

size_t dust_hir_add_struct(DustHirProgram *program, const char *name, bool *ok) {
    DustHirStruct *next;
    DustHirStruct *st;
    size_t new_cap;
    char *copy;
    if (ok != NULL) *ok = false;
    if (program == NULL) return SIZE_MAX;
    if (program->struct_count == program->struct_cap) {
        new_cap = program->struct_cap == 0 ? 4 : program->struct_cap * 2;
        if (new_cap < program->struct_cap) return SIZE_MAX;
        next = dust_realloc_array(program->structs, new_cap,
                                  sizeof(*program->structs));
        if (next == NULL) return SIZE_MAX;
        program->structs = next;
        program->struct_cap = new_cap;
    }
    st = &program->structs[program->struct_count];
    memset(st, 0, sizeof(*st));
    copy = dust_strndup(name, strlen(name));
    if (copy == NULL) return SIZE_MAX;
    st->name = copy;
    if (ok != NULL) *ok = true;
    return program->struct_count++;
}

bool dust_hir_struct_add_field(DustHirStruct *st, const char *name,
                               DustSemType type) {
    DustHirStructField *next;
    size_t new_cap;
    char *copy;
    if (st == NULL) return false;
    if (st->field_count == st->field_cap) {
        new_cap = st->field_cap == 0 ? 4 : st->field_cap * 2;
        if (new_cap < st->field_cap) return false;
        next = dust_realloc_array(st->fields, new_cap, sizeof(*st->fields));
        if (next == NULL) return false;
        st->fields = next;
        st->field_cap = new_cap;
    }
    copy = dust_strndup(name, strlen(name));
    if (copy == NULL) return false;
    st->fields[st->field_count].name = copy;
    st->fields[st->field_count].type = type;
    st->field_count++;
    return true;
}

bool dust_hir_struct_lit_add(DustHirExpr *lit, DustHirExpr *value) {
    DustHirExpr **next;
    size_t new_cap;
    if (lit == NULL || lit->kind != DUST_HIR_STRUCT_LIT) return false;
    if (lit->as.struct_lit.count == lit->as.struct_lit.cap) {
        new_cap = lit->as.struct_lit.cap == 0 ? 4
                                              : lit->as.struct_lit.cap * 2;
        if (new_cap < lit->as.struct_lit.cap) return false;
        next = dust_realloc_array(lit->as.struct_lit.values, new_cap,
                                  sizeof(*lit->as.struct_lit.values));
        if (next == NULL) return false;
        lit->as.struct_lit.values = next;
        lit->as.struct_lit.cap = new_cap;
    }
    lit->as.struct_lit.values[lit->as.struct_lit.count++] = value;
    return true;
}

const DustHirStruct *dust_hir_find_struct(const DustHirProgram *program,
                                          uint32_t struct_id) {
    if (program == NULL || struct_id >= program->struct_count) return NULL;
    return &program->structs[struct_id];
}

size_t dust_hir_add_enum(DustHirProgram *program, const char *name, bool *ok) {
    DustHirEnum *next;
    DustHirEnum *en;
    size_t new_cap;
    char *copy;
    if (ok != NULL) *ok = false;
    if (program == NULL) return SIZE_MAX;
    if (program->enum_count == program->enum_cap) {
        new_cap = program->enum_cap == 0 ? 4 : program->enum_cap * 2;
        if (new_cap < program->enum_cap) return SIZE_MAX;
        next = dust_realloc_array(program->enums, new_cap,
                                  sizeof(*program->enums));
        if (next == NULL) return SIZE_MAX;
        program->enums = next;
        program->enum_cap = new_cap;
    }
    en = &program->enums[program->enum_count];
    memset(en, 0, sizeof(*en));
    copy = dust_strndup(name, strlen(name));
    if (copy == NULL) return SIZE_MAX;
    en->name = copy;
    if (ok != NULL) *ok = true;
    return program->enum_count++;
}

bool dust_hir_enum_add_variant(DustHirEnum *en, const char *name) {
    DustHirEnumVariant *next;
    size_t new_cap;
    char *copy;
    if (en == NULL) return false;
    if (en->variant_count == en->variant_cap) {
        new_cap = en->variant_cap == 0 ? 4 : en->variant_cap * 2;
        if (new_cap < en->variant_cap) return false;
        next = dust_realloc_array(en->variants, new_cap,
                                  sizeof(*en->variants));
        if (next == NULL) return false;
        en->variants = next;
        en->variant_cap = new_cap;
    }
    copy = dust_strndup(name, strlen(name));
    if (copy == NULL) return false;
    memset(&en->variants[en->variant_count], 0,
           sizeof(en->variants[en->variant_count]));
    en->variants[en->variant_count].name = copy;
    en->variant_count++;
    return true;
}

bool dust_hir_enum_variant_add_payload(DustHirEnumVariant *variant,
                                       DustSemType type) {
    DustSemType *next;
    size_t new_cap;
    if (variant == NULL) return false;
    if (variant->payload_count == variant->payload_cap) {
        new_cap = variant->payload_cap == 0 ? 4 : variant->payload_cap * 2;
        if (new_cap < variant->payload_cap) return false;
        next = dust_realloc_array(variant->payload, new_cap,
                                  sizeof(*variant->payload));
        if (next == NULL) return false;
        variant->payload = next;
        variant->payload_cap = new_cap;
    }
    variant->payload[variant->payload_count++] = type;
    return true;
}

const DustHirEnum *dust_hir_find_enum(const DustHirProgram *program,
                                      uint32_t enum_id) {
    if (program == NULL || enum_id >= program->enum_count) return NULL;
    return &program->enums[enum_id];
}

void dust_hir_expr_free(DustHirExpr *expr) {
    size_t i;
    if (expr == NULL) {
        return;
    }
    switch (expr->kind) {
        case DUST_HIR_STRING:
            free(expr->as.string_lit.bytes);
            break;
        case DUST_HIR_LOCAL:
            free(expr->as.local.name);
            break;
        case DUST_HIR_UNARY:
            dust_hir_expr_free(expr->as.unary.operand);
            break;
        case DUST_HIR_BINARY:
            dust_hir_expr_free(expr->as.binary.lhs);
            dust_hir_expr_free(expr->as.binary.rhs);
            break;
        case DUST_HIR_CALL:
            for (i = 0; i < expr->as.call.arg_count; i++) {
                dust_hir_expr_free(expr->as.call.args[i]);
            }
            free(expr->as.call.args);
            break;
        case DUST_HIR_ARRAY:
            for (i = 0; i < expr->as.array.count; i++) {
                dust_hir_expr_free(expr->as.array.elements[i]);
            }
            free(expr->as.array.elements);
            break;
        case DUST_HIR_INDEX:
            dust_hir_expr_free(expr->as.index.index);
            break;
        case DUST_HIR_SLICE:
            dust_hir_expr_free(expr->as.slice.lo);
            dust_hir_expr_free(expr->as.slice.hi);
            break;
        case DUST_HIR_CAST:
            dust_hir_expr_free(expr->as.cast.operand);
            break;
        case DUST_HIR_STRUCT_LIT:
            for (i = 0; i < expr->as.struct_lit.count; i++) {
                dust_hir_expr_free(expr->as.struct_lit.values[i]);
            }
            free(expr->as.struct_lit.values);
            break;
        case DUST_HIR_ENUM_CTOR:
            for (i = 0; i < expr->as.enum_ctor.payload_count; i++) {
                dust_hir_expr_free(expr->as.enum_ctor.payload_values[i]);
            }
            free(expr->as.enum_ctor.payload_values);
            break;
        case DUST_HIR_TRY:
            dust_hir_expr_free(expr->as.try_expr.operand);
            break;
        default:
            break;
    }
    free(expr);
}

void dust_hir_stmt_free(DustHirStmt *stmt) {
    if (stmt == NULL) {
        return;
    }
    switch (stmt->kind) {
        case DUST_HIR_STMT_LET:
        case DUST_HIR_STMT_VAR:
            dust_hir_expr_free(stmt->as.binding.init);
            break;
        case DUST_HIR_STMT_ASSIGN:
            dust_hir_expr_free(stmt->as.assign.index);
            dust_hir_expr_free(stmt->as.assign.value);
            break;
        case DUST_HIR_STMT_RETURN:
            dust_hir_expr_free(stmt->as.ret.value);
            break;
        case DUST_HIR_STMT_EXPR:
            dust_hir_expr_free(stmt->as.expr.value);
            break;
        case DUST_HIR_STMT_IF:
            dust_hir_expr_free(stmt->as.if_stmt.condition);
            dust_hir_block_free(stmt->as.if_stmt.then_block);
            dust_hir_stmt_free(stmt->as.if_stmt.else_branch);
            break;
        case DUST_HIR_STMT_WHILE:
            dust_hir_expr_free(stmt->as.while_stmt.condition);
            dust_hir_block_free(stmt->as.while_stmt.body);
            break;
        case DUST_HIR_STMT_LOOP:
            dust_hir_block_free(stmt->as.loop_stmt.body);
            break;
        case DUST_HIR_STMT_BLOCK:
            dust_hir_block_free(stmt->as.block_stmt.block);
            break;
        case DUST_HIR_STMT_BREAK:
        case DUST_HIR_STMT_CONTINUE:
            break;
        case DUST_HIR_STMT_MATCH: {
            size_t i;
            dust_hir_expr_free(stmt->as.match_stmt.scrutinee);
            for (i = 0; i < stmt->as.match_stmt.arm_count; i++) {
                free(stmt->as.match_stmt.arms[i].binding_slots);
                dust_hir_block_free(stmt->as.match_stmt.arms[i].body);
            }
            free(stmt->as.match_stmt.arms);
            break;
        }
        default:
            break;
    }
    free(stmt);
}

void dust_hir_block_free(DustHirBlock *block) {
    size_t i;
    if (block == NULL) {
        return;
    }
    for (i = 0; i < block->count; i++) {
        dust_hir_stmt_free(block->items[i]);
    }
    free(block->items);
    free(block);
}

void dust_hir_function_free(DustHirFunction *fn) {
    size_t i;
    if (fn == NULL) {
        return;
    }
    free(fn->name);
    for (i = 0; i < fn->local_count; i++) {
        free(fn->locals[i].name);
    }
    free(fn->locals);
    for (i = 0; i < fn->body_count; i++) {
        dust_hir_stmt_free(fn->body[i]);
    }
    free(fn->body);
    free(fn);
}

void dust_hir_program_free(DustHirProgram *program) {
    size_t i;
    if (program == NULL) {
        return;
    }
    for (i = 0; i < program->count; i++) {
        dust_hir_function_free(program->functions[i]);
    }
    free(program->functions);
    for (i = 0; i < program->struct_count; i++) {
        size_t j;
        free(program->structs[i].name);
        for (j = 0; j < program->structs[i].field_count; j++) {
            free(program->structs[i].fields[j].name);
        }
        free(program->structs[i].fields);
    }
    free(program->structs);
    for (i = 0; i < program->enum_count; i++) {
        size_t j;
        free(program->enums[i].name);
        for (j = 0; j < program->enums[i].variant_count; j++) {
            free(program->enums[i].variants[j].name);
            free(program->enums[i].variants[j].payload);
        }
        free(program->enums[i].variants);
    }
    free(program->enums);
    free(program);
}

static bool append_indent(DustStrBuf *out, size_t depth) {
    size_t i;
    for (i = 0; i < depth * 2; i++) {
        if (!dust_sb_append_char(out, ' ')) {
            return false;
        }
    }
    return true;
}

static const char *builtin_name(DustBuiltin builtin) {
    switch (builtin) {
        case DUST_BUILTIN_PRINT_I32: return "print_i32";
        case DUST_BUILTIN_PRINT_U32: return "print_u32";
        case DUST_BUILTIN_PRINT_BOOL: return "print_bool";
        case DUST_BUILTIN_PRINT_STR: return "print_str";
        case DUST_BUILTIN_HANDLE_NEW: return "handle_new";
        case DUST_BUILTIN_HANDLE_USE: return "handle_use";
        case DUST_BUILTIN_HANDLE_DISPOSE: return "handle_dispose";
        case DUST_BUILTIN_FORGET: return "forget";
        default: return "<none>";
    }
}

static bool dump_bytes(DustStrBuf *out, const char *bytes, size_t len) {
    size_t i;
    if (!dust_sb_append_char(out, '"')) {
        return false;
    }
    for (i = 0; i < len; i++) {
        unsigned char c = (unsigned char)bytes[i];
        if (c >= 0x20U && c < 0x7FU && c != '"' && c != '\\') {
            if (!dust_sb_append_char(out, (char)c)) {
                return false;
            }
        } else if (!dust_sb_appendf(out, "\\x%02X", (unsigned)c)) {
            return false;
        }
    }
    return dust_sb_append_char(out, '"');
}

static bool dump_expr(const DustHirExpr *expr, size_t depth, DustStrBuf *out) {
    size_t i;
    if (!append_indent(out, depth)) {
        return false;
    }
    switch (expr->kind) {
        case DUST_HIR_INT:
            if (!dust_sb_appendf(out, "int %llu : %s @%zu..%zu\n",
                                 (unsigned long long)expr->as.int_lit.bits,
                                 dust_sem_type_name(expr->type),
                                 expr->span.start, expr->span.end)) {
                return false;
            }
            break;
        case DUST_HIR_BOOL:
            if (!dust_sb_appendf(out, "bool %s : %s @%zu..%zu\n",
                                 expr->as.bool_lit.value ? "true" : "false",
                                 dust_sem_type_name(expr->type),
                                 expr->span.start, expr->span.end)) {
                return false;
            }
            break;
        case DUST_HIR_STRING:
            if (!dust_sb_append_cstr(out, "string ") ||
                !dump_bytes(out, expr->as.string_lit.bytes,
                            expr->as.string_lit.len) ||
                !dust_sb_appendf(out, " : %s @%zu..%zu\n",
                                 dust_sem_type_name(expr->type),
                                 expr->span.start, expr->span.end)) {
                return false;
            }
            break;
        case DUST_HIR_LOCAL:
            if (!dust_sb_appendf(out, "local %zu %s : %s @%zu..%zu\n",
                                 expr->as.local.slot, expr->as.local.name,
                                 dust_sem_type_name(expr->type),
                                 expr->span.start, expr->span.end)) {
                return false;
            }
            break;
        case DUST_HIR_UNARY:
            if (!dust_sb_appendf(out, "unary %s : %s @%zu..%zu\n",
                                 dust_token_kind_name(expr->as.unary.op),
                                 dust_sem_type_name(expr->type),
                                 expr->span.start, expr->span.end)) {
                return false;
            }
            break;
        case DUST_HIR_BINARY:
            if (!dust_sb_appendf(out, "binary %s : %s @%zu..%zu\n",
                                 dust_token_kind_name(expr->as.binary.op),
                                 dust_sem_type_name(expr->type),
                                 expr->span.start, expr->span.end)) {
                return false;
            }
            break;
        case DUST_HIR_CALL:
            if (expr->as.call.is_builtin) {
                if (!dust_sb_appendf(out, "call builtin %s : %s @%zu..%zu\n",
                                     builtin_name(expr->as.call.builtin),
                                     dust_sem_type_name(expr->type),
                                     expr->span.start, expr->span.end)) {
                    return false;
                }
            } else if (!dust_sb_appendf(out, "call fn#%zu : %s @%zu..%zu\n",
                                        expr->as.call.function_index,
                                        dust_sem_type_name(expr->type),
                                        expr->span.start, expr->span.end)) {
                return false;
            }
            break;
        case DUST_HIR_CAST:
            if (!dust_sb_appendf(out, "cast : %s @%zu..%zu\n",
                                 dust_sem_type_name(expr->type),
                                 expr->span.start, expr->span.end)) {
                return false;
            }
            break;
        case DUST_HIR_ARRAY:
            if (!dust_sb_appendf(out, "array : %s @%zu..%zu\n",
                                 dust_sem_type_name(expr->type),
                                 expr->span.start, expr->span.end)) {
                return false;
            }
            break;
        case DUST_HIR_INDEX:
            if (!dust_sb_appendf(out,
                                 "index local %zu len %u base %s : %s @%zu..%zu\n",
                                 expr->as.index.slot,
                                 expr->as.index.array_len,
                                 expr->as.index.base_is_slice ? "slice" : "array",
                                 dust_sem_type_name(expr->type),
                                 expr->span.start, expr->span.end)) {
                return false;
            }
            break;
        case DUST_HIR_SLICE:
            if (!dust_sb_appendf(out,
                                 "slice local %zu base %s lo %s hi %s : %s @%zu..%zu\n",
                                 expr->as.slice.slot,
                                 expr->as.slice.base_is_slice ? "slice" : "array",
                                 expr->as.slice.lo != NULL ? "yes" : "open",
                                 expr->as.slice.hi != NULL ? "yes" : "open",
                                 dust_sem_type_name(expr->type),
                                 expr->span.start, expr->span.end)) {
                return false;
            }
            break;
        case DUST_HIR_STRUCT_LIT:
            if (!dust_sb_appendf(out,
                                 "struct-lit #%u fields %zu : %s @%zu..%zu\n",
                                 expr->as.struct_lit.struct_id,
                                 expr->as.struct_lit.count,
                                 dust_sem_type_name(expr->type),
                                 expr->span.start, expr->span.end)) {
                return false;
            }
            break;
        case DUST_HIR_FIELD:
            if (!dust_sb_appendf(out,
                                 "field local %zu index %u : %s @%zu..%zu\n",
                                 expr->as.field.slot,
                                 expr->as.field.field_index,
                                 dust_sem_type_name(expr->type),
                                 expr->span.start, expr->span.end)) {
                return false;
            }
            break;
        case DUST_HIR_ENUM_CTOR:
            if (!dust_sb_appendf(out,
                                 "enum-ctor enum#%u variant %u payloads %zu : %s @%zu..%zu\n",
                                 expr->as.enum_ctor.enum_id,
                                 expr->as.enum_ctor.variant_index,
                                 expr->as.enum_ctor.payload_count,
                                 dust_sem_type_name(expr->type),
                                 expr->span.start, expr->span.end)) {
                return false;
            }
            break;
        case DUST_HIR_TRY:
            if (!dust_sb_appendf(out, "try : %s @%zu..%zu\n",
                                 dust_sem_type_name(expr->type),
                                 expr->span.start, expr->span.end)) {
                return false;
            }
            break;
        default:
            if (!dust_sb_append_cstr(out, "<unknown-expr>\n")) {
                return false;
            }
            break;
    }
    switch (expr->kind) {
        case DUST_HIR_UNARY:
            return dump_expr(expr->as.unary.operand, depth + 1, out);
        case DUST_HIR_BINARY:
            return dump_expr(expr->as.binary.lhs, depth + 1, out) &&
                   dump_expr(expr->as.binary.rhs, depth + 1, out);
        case DUST_HIR_CALL:
            for (i = 0; i < expr->as.call.arg_count; i++) {
                if (!dump_expr(expr->as.call.args[i], depth + 1, out)) {
                    return false;
                }
            }
            return true;
        case DUST_HIR_ARRAY:
            for (i = 0; i < expr->as.array.count; i++) {
                if (!dump_expr(expr->as.array.elements[i], depth + 1, out)) {
                    return false;
                }
            }
            return true;
        case DUST_HIR_INDEX:
            return dump_expr(expr->as.index.index, depth + 1, out);
        case DUST_HIR_SLICE:
            if (expr->as.slice.lo != NULL &&
                !dump_expr(expr->as.slice.lo, depth + 1, out)) {
                return false;
            }
            if (expr->as.slice.hi != NULL &&
                !dump_expr(expr->as.slice.hi, depth + 1, out)) {
                return false;
            }
            return true;
        case DUST_HIR_STRUCT_LIT:
            for (i = 0; i < expr->as.struct_lit.count; i++) {
                if (!dump_expr(expr->as.struct_lit.values[i], depth + 1, out)) {
                    return false;
                }
            }
            return true;
        case DUST_HIR_TRY:
            return dump_expr(expr->as.try_expr.operand, depth + 1, out);
        default:
            return true;
    }
}

static bool dump_block(const DustHirBlock *block, size_t depth, DustStrBuf *out);

static bool dump_stmt(const DustHirStmt *stmt, size_t depth, DustStrBuf *out) {
    if (!append_indent(out, depth)) {
        return false;
    }
    switch (stmt->kind) {
        case DUST_HIR_STMT_LET:
        case DUST_HIR_STMT_VAR:
            if (!dust_sb_appendf(out, "%s slot %zu @%zu..%zu\n",
                                 stmt->kind == DUST_HIR_STMT_LET ? "let" : "var",
                                 stmt->as.binding.slot, stmt->span.start,
                                 stmt->span.end)) {
                return false;
            }
            return dump_expr(stmt->as.binding.init, depth + 1, out);
        case DUST_HIR_STMT_ASSIGN:
            if (!dust_sb_appendf(out, "assign slot %zu%s%s op %s @%zu..%zu\n",
                                 stmt->as.assign.slot,
                                 stmt->as.assign.is_index ? "[index]" : "",
                                 stmt->as.assign.is_field ? "[field]" : "",
                                 dust_token_kind_name(stmt->as.assign.op),
                                 stmt->span.start, stmt->span.end)) {
                return false;
            }
            if (stmt->as.assign.is_index &&
                !dump_expr(stmt->as.assign.index, depth + 1, out)) {
                return false;
            }
            return dump_expr(stmt->as.assign.value, depth + 1, out);
        case DUST_HIR_STMT_RETURN:
            if (!dust_sb_appendf(out, "return @%zu..%zu\n", stmt->span.start,
                                 stmt->span.end)) {
                return false;
            }
            return stmt->as.ret.value != NULL
                       ? dump_expr(stmt->as.ret.value, depth + 1, out)
                       : true;
        case DUST_HIR_STMT_EXPR:
            if (!dust_sb_appendf(out, "expr-stmt @%zu..%zu\n", stmt->span.start,
                                 stmt->span.end)) {
                return false;
            }
            return dump_expr(stmt->as.expr.value, depth + 1, out);
        case DUST_HIR_STMT_IF:
            if (!dust_sb_appendf(out, "if @%zu..%zu\n", stmt->span.start,
                                 stmt->span.end) ||
                !dump_expr(stmt->as.if_stmt.condition, depth + 1, out) ||
                !dump_block(stmt->as.if_stmt.then_block, depth + 1, out)) {
                return false;
            }
            if (stmt->as.if_stmt.else_branch != NULL) {
                return dump_stmt(stmt->as.if_stmt.else_branch, depth + 1, out);
            }
            return true;
        case DUST_HIR_STMT_WHILE:
            if (!dust_sb_appendf(out, "while @%zu..%zu\n", stmt->span.start,
                                 stmt->span.end) ||
                !dump_expr(stmt->as.while_stmt.condition, depth + 1, out)) {
                return false;
            }
            return dump_block(stmt->as.while_stmt.body, depth + 1, out);
        case DUST_HIR_STMT_LOOP:
            if (!dust_sb_appendf(out, "loop @%zu..%zu\n", stmt->span.start,
                                 stmt->span.end)) {
                return false;
            }
            return dump_block(stmt->as.loop_stmt.body, depth + 1, out);
        case DUST_HIR_STMT_BLOCK:
            if (!dust_sb_appendf(out, "block-stmt @%zu..%zu\n", stmt->span.start,
                                 stmt->span.end)) {
                return false;
            }
            return dump_block(stmt->as.block_stmt.block, depth + 1, out);
        case DUST_HIR_STMT_BREAK:
            return dust_sb_appendf(out, "break @%zu..%zu\n", stmt->span.start,
                                   stmt->span.end);
        case DUST_HIR_STMT_CONTINUE:
            return dust_sb_appendf(out, "continue @%zu..%zu\n", stmt->span.start,
                                   stmt->span.end);
        case DUST_HIR_STMT_MATCH: {
            size_t i;
            if (!dust_sb_appendf(out, "match @%zu..%zu\n", stmt->span.start,
                                 stmt->span.end) ||
                !dump_expr(stmt->as.match_stmt.scrutinee, depth + 1, out)) {
                return false;
            }
            for (i = 0; i < stmt->as.match_stmt.arm_count; i++) {
                if (!append_indent(out, depth + 1) ||
                    !dust_sb_appendf(out,
                                     "arm variant %u bindings %zu @%zu..%zu\n",
                                     stmt->as.match_stmt.arms[i].variant_index,
                                     stmt->as.match_stmt.arms[i].binding_count,
                                     stmt->as.match_stmt.arms[i].span.start,
                                     stmt->as.match_stmt.arms[i].span.end) ||
                    !dump_block(stmt->as.match_stmt.arms[i].body, depth + 2,
                                out)) {
                    return false;
                }
            }
            return true;
        }
        default:
            return dust_sb_append_cstr(out, "<unknown-stmt>\n");
    }
}

static bool dump_block(const DustHirBlock *block, size_t depth, DustStrBuf *out) {
    size_t i;
    if (!append_indent(out, depth) ||
        !dust_sb_appendf(out, "block @%zu..%zu\n", block->span.start,
                         block->span.end)) {
        return false;
    }
    for (i = 0; i < block->count; i++) {
        if (!dump_stmt(block->items[i], depth + 1, out)) {
            return false;
        }
    }
    return true;
}

bool dust_hir_dump_function(const DustHirFunction *fn, DustStrBuf *out) {
    size_t i;
    if (!dust_sb_appendf(out, "%sfn %s -> %s @%zu..%zu\n",
                         fn->is_extern ? "extern " : "", fn->name,
                         dust_sem_type_name(fn->return_type), fn->span.start,
                         fn->span.end)) {
        return false;
    }
    for (i = 0; i < fn->local_count; i++) {
        if (!append_indent(out, 1) ||
            !dust_sb_appendf(out, "local %zu %s: %s mut=%s\n", i,
                             fn->locals[i].name,
                             dust_sem_type_name(fn->locals[i].type),
                             fn->locals[i].is_mutable ? "yes" : "no")) {
            return false;
        }
    }
    for (i = 0; i < fn->body_count; i++) {
        if (!dump_stmt(fn->body[i], 1, out)) {
            return false;
        }
    }
    return true;
}

bool dust_hir_dump_program(const DustHirProgram *program, DustStrBuf *out) {
    size_t i;
    if (!dust_sb_appendf(out, "hir-program functions=%zu\n", program->count)) {
        return false;
    }
    for (i = 0; i < program->count; i++) {
        if (!dust_hir_dump_function(program->functions[i], out)) {
            return false;
        }
    }
    return true;
}
