#include <dust/dir.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ------------------------------------------------------------------------- */
/* Small helpers and construction                                            */
/* ------------------------------------------------------------------------- */

static bool grow_insts(DustDirBlock *block, size_t need) {
    size_t cap = block->inst_cap ? block->inst_cap : 4;
    DustDirInst *items;
    if (cap < need) {
        cap = need;
    }
    if (cap == block->inst_cap) {
        return true;
    }
    items = (DustDirInst *)dust_realloc_array(block->insts, cap,
                                              sizeof(*block->insts));
    if (items == NULL) {
        return false;
    }
    block->insts = items;
    block->inst_cap = cap;
    return true;
}

static bool grow_blocks(DustDirFunction *fn, size_t need) {
    size_t cap = fn->block_cap ? fn->block_cap : 4;
    DustDirBlock **items;
    if (cap < need) {
        cap = need;
    }
    if (cap == fn->block_cap) {
        return true;
    }
    items = (DustDirBlock **)dust_realloc_array(fn->blocks, cap,
                                                sizeof(*fn->blocks));
    if (items == NULL) {
        return false;
    }
    fn->blocks = items;
    fn->block_cap = cap;
    return true;
}

static bool grow_values(DustDirFunction *fn, size_t need) {
    size_t cap = fn->value_cap ? fn->value_cap : 8;
    DustDirValue *items;
    if (cap < need) {
        cap = need;
    }
    if (cap == fn->value_cap) {
        return true;
    }
    items = (DustDirValue *)dust_realloc_array(fn->values, cap,
                                               sizeof(*fn->values));
    if (items == NULL) {
        return false;
    }
    fn->values = items;
    fn->value_cap = cap;
    return true;
}

static bool grow_slots(DustDirFunction *fn, size_t need) {
    size_t cap = fn->slot_cap ? fn->slot_cap : 4;
    DustDirLocal *items;
    if (cap < need) {
        cap = need;
    }
    if (cap == fn->slot_cap) {
        return true;
    }
    items = (DustDirLocal *)dust_realloc_array(fn->slots, cap,
                                               sizeof(*fn->slots));
    if (items == NULL) {
        return false;
    }
    fn->slots = items;
    fn->slot_cap = cap;
    return true;
}

static bool grow_params(DustDirFunction *fn, size_t need) {
    size_t cap = fn->param_cap ? fn->param_cap : 4;
    DustDirParam *items;
    if (cap < need) {
        cap = need;
    }
    if (cap == fn->param_cap) {
        return true;
    }
    items = (DustDirParam *)dust_realloc_array(fn->params, cap,
                                               sizeof(*fn->params));
    if (items == NULL) {
        return false;
    }
    fn->params = items;
    fn->param_cap = cap;
    return true;
}

static bool grow_call_args(DustDirInst *inst, size_t need) {
    size_t cap = inst->as.call.arg_cap ? inst->as.call.arg_cap : 4;
    uint32_t *items;
    if (cap < need) {
        cap = need;
    }
    if (cap == inst->as.call.arg_cap) {
        return true;
    }
    items = (uint32_t *)dust_realloc_array(inst->as.call.args, cap,
                                           sizeof(*inst->as.call.args));
    if (items == NULL) {
        return false;
    }
    inst->as.call.args = items;
    inst->as.call.arg_cap = cap;
    return true;
}

static bool grow_array_elements(DustDirInst *inst, size_t need) {
    size_t cap = inst->as.array_lit.cap ? inst->as.array_lit.cap : 4;
    uint32_t *items;
    if (cap < need) {
        cap = need;
    }
    if (cap == inst->as.array_lit.cap) {
        return true;
    }
    items = (uint32_t *)dust_realloc_array(inst->as.array_lit.elements, cap,
                                           sizeof(*inst->as.array_lit.elements));
    if (items == NULL) {
        return false;
    }
    inst->as.array_lit.elements = items;
    inst->as.array_lit.cap = cap;
    return true;
}

DustDirProgram *dust_dir_program_new(void) {
    return (DustDirProgram *)calloc(1, sizeof(DustDirProgram));
}

DustDirFunction *dust_dir_function_new(const char *name, DustSemType ret,
                                       DustSpan span) {
    const char *safe_name = name != NULL ? name : "";
    DustDirFunction *fn = (DustDirFunction *)calloc(1, sizeof(DustDirFunction));
    if (fn == NULL) {
        return NULL;
    }
    fn->name = dust_strndup(safe_name, strlen(safe_name));
    if (fn->name == NULL) {
        free(fn);
        return NULL;
    }
    fn->return_type = ret;
    fn->span = span;
    fn->entry_block = DUST_DIR_NO_BLOCK;
    return fn;
}

bool dust_dir_program_add_function(DustDirProgram *program,
                                   DustDirFunction *fn) {
    if (program == NULL || fn == NULL) {
        return false;
    }
    return dust_ptr_append((void ***)&program->functions, &program->count,
                           &program->cap, fn);
}

DustDirBlock *dust_dir_function_add_block(DustDirFunction *fn, DustSpan span,
                                          bool *ok) {
    DustDirBlock *block;
    size_t index;
    if (ok != NULL) {
        *ok = false;
    }
    if (fn == NULL) {
        return NULL;
    }
    index = fn->block_count;
    if (!grow_blocks(fn, index + 1)) {
        return NULL;
    }
    block = (DustDirBlock *)calloc(1, sizeof(DustDirBlock));
    if (block == NULL) {
        return NULL;
    }
    block->id = (uint32_t)index;
    block->span = span;
    block->term_kind = DUST_DIR_TERM_NONE;
    block->term_value = DUST_DIR_NO_VALUE;
    block->term_target = DUST_DIR_NO_BLOCK;
    block->term_target2 = DUST_DIR_NO_BLOCK;
    fn->blocks[index] = block;
    fn->block_count++;
    if (fn->entry_block == DUST_DIR_NO_BLOCK) {
        fn->entry_block = block->id;
    }
    if (ok != NULL) {
        *ok = true;
    }
    return block;
}

bool dust_dir_function_add_slot(DustDirFunction *fn, const char *name,
                                DustSemType type, bool is_mutable,
                                DustSpan span) {
    const char *safe_name = name != NULL ? name : "";
    DustDirLocal *slot;
    size_t index;
    if (fn == NULL) {
        return false;
    }
    index = fn->slot_count;
    if (!grow_slots(fn, index + 1)) {
        return false;
    }
    slot = &fn->slots[index];
    memset(slot, 0, sizeof(*slot));
    slot->name = dust_strndup(safe_name, strlen(safe_name));
    if (slot->name == NULL) {
        return false;
    }
    slot->type = type;
    slot->is_mutable = is_mutable;
    slot->span = span;
    fn->slot_count++;
    return true;
}

uint32_t dust_dir_function_add_value(DustDirFunction *fn, DustSemType type,
                                     DustSpan span, uint32_t block) {
    DustDirValue *value;
    size_t index;
    if (fn == NULL) {
        return DUST_DIR_NO_VALUE;
    }
    index = fn->value_count;
    if (!grow_values(fn, index + 1)) {
        return DUST_DIR_NO_VALUE;
    }
    value = &fn->values[index];
    memset(value, 0, sizeof(*value));
    value->type = type;
    value->span = span;
    value->block = block;
    value->has_def = false;
    fn->value_count++;
    return (uint32_t)index;
}

uint32_t dust_dir_function_add_param(DustDirFunction *fn, DustSemType type,
                                     DustSpan span) {
    DustDirParam *param;
    uint32_t value;
    size_t index;
    if (fn == NULL || fn->entry_block == DUST_DIR_NO_BLOCK) {
        return DUST_DIR_NO_VALUE;
    }
    value = dust_dir_function_add_value(fn, type, span, fn->entry_block);
    if (value == DUST_DIR_NO_VALUE) {
        return DUST_DIR_NO_VALUE;
    }
    index = fn->param_count;
    if (!grow_params(fn, index + 1)) {
        return DUST_DIR_NO_VALUE;
    }
    param = &fn->params[index];
    param->type = type;
    param->span = span;
    param->value = value;
    fn->param_count++;
    fn->values[value].is_param = true;
    fn->values[value].has_def = true;
    return value;
}

DustDirInst *dust_dir_block_add_inst(DustDirBlock *block,
                                     DustDirInstKind kind, DustSemType type,
                                     DustSpan span, bool *ok) {
    DustDirInst *inst;
    size_t index;
    if (ok != NULL) {
        *ok = false;
    }
    if (block == NULL) {
        return NULL;
    }
    index = block->inst_count;
    if (!grow_insts(block, index + 1)) {
        return NULL;
    }
    inst = &block->insts[index];
    memset(inst, 0, sizeof(*inst));
    inst->kind = kind;
    inst->type = type;
    inst->span = span;
    inst->result = DUST_DIR_NO_VALUE;
    block->inst_count++;
    if (ok != NULL) {
        *ok = true;
    }
    return inst;
}

bool dust_dir_inst_add_call_arg(DustDirInst *inst, uint32_t value) {
    size_t index;
    if (inst == NULL || inst->kind != DUST_DIR_INST_CALL) {
        return false;
    }
    index = inst->as.call.arg_count;
    if (!grow_call_args(inst, index + 1)) {
        return false;
    }
    inst->as.call.args[index] = value;
    inst->as.call.arg_count++;
    return true;
}

bool dust_dir_inst_add_array_element(DustDirInst *inst, uint32_t value) {
    size_t index;
    if (inst == NULL || inst->kind != DUST_DIR_INST_ARRAY_LITERAL) {
        return false;
    }
    index = inst->as.array_lit.count;
    if (!grow_array_elements(inst, index + 1)) {
        return false;
    }
    inst->as.array_lit.elements[index] = value;
    inst->as.array_lit.count++;
    return true;
}

bool dust_dir_inst_add_struct_field(DustDirInst *inst, uint32_t value) {
    uint32_t *next;
    size_t new_cap;
    if (inst == NULL || inst->kind != DUST_DIR_INST_STRUCT_LITERAL) {
        return false;
    }
    if (inst->as.struct_lit.count == inst->as.struct_lit.cap) {
        new_cap = inst->as.struct_lit.cap == 0 ? 4
                                               : inst->as.struct_lit.cap * 2;
        if (new_cap < inst->as.struct_lit.cap) return false;
        next = dust_realloc_array(inst->as.struct_lit.fields, new_cap,
                                  sizeof(*next));
        if (next == NULL) return false;
        inst->as.struct_lit.fields = next;
        inst->as.struct_lit.cap = new_cap;
    }
    inst->as.struct_lit.fields[inst->as.struct_lit.count++] = value;
    return true;
}

bool dust_dir_inst_add_enum_field(DustDirInst *inst, uint32_t value) {
    uint32_t *next;
    size_t new_cap;
    if (inst == NULL || inst->kind != DUST_DIR_INST_ENUM_MAKE) {
        return false;
    }
    if (inst->as.enum_make.count == inst->as.enum_make.cap) {
        new_cap = inst->as.enum_make.cap == 0 ? 4
                                              : inst->as.enum_make.cap * 2;
        if (new_cap < inst->as.enum_make.cap) return false;
        next = dust_realloc_array(inst->as.enum_make.fields, new_cap,
                                  sizeof(*next));
        if (next == NULL) return false;
        inst->as.enum_make.fields = next;
        inst->as.enum_make.cap = new_cap;
    }
    inst->as.enum_make.fields[inst->as.enum_make.count++] = value;
    return true;
}

const DustHirStruct *dust_dir_find_struct(const DustDirProgram *program,
                                          uint32_t struct_id) {
    if (program == NULL || struct_id >= program->struct_count) return NULL;
    return &program->structs[struct_id];
}

const DustHirEnum *dust_dir_find_enum(const DustDirProgram *program,
                                      uint32_t enum_id) {
    if (program == NULL || enum_id >= program->enum_count) return NULL;
    return &program->enums[enum_id];
}

void dust_dir_block_set_return(DustDirBlock *block, uint32_t value,
                               DustSpan span) {
    if (block == NULL) {
        return;
    }
    block->term_kind = DUST_DIR_TERM_RETURN;
    block->term_span = span;
    block->term_traps = DUST_DIR_TRAP_NONE;
    block->term_value = value;
    block->term_target = DUST_DIR_NO_BLOCK;
    block->term_target2 = DUST_DIR_NO_BLOCK;
}

void dust_dir_block_set_branch(DustDirBlock *block, uint32_t condition,
                               uint32_t then_block, uint32_t else_block,
                               DustSpan span) {
    if (block == NULL) {
        return;
    }
    block->term_kind = DUST_DIR_TERM_BRANCH;
    block->term_span = span;
    block->term_traps = DUST_DIR_TRAP_NONE;
    block->term_value = condition;
    block->term_target = then_block;
    block->term_target2 = else_block;
}

void dust_dir_block_set_jump(DustDirBlock *block, uint32_t target,
                             DustSpan span) {
    if (block == NULL) {
        return;
    }
    block->term_kind = DUST_DIR_TERM_JUMP;
    block->term_span = span;
    block->term_traps = DUST_DIR_TRAP_NONE;
    block->term_value = DUST_DIR_NO_VALUE;
    block->term_target = target;
    block->term_target2 = DUST_DIR_NO_BLOCK;
}

void dust_dir_block_set_trap(DustDirBlock *block, uint32_t traps,
                             DustSpan span) {
    if (block == NULL) {
        return;
    }
    block->term_kind = DUST_DIR_TERM_TRAP;
    block->term_span = span;
    block->term_traps = traps;
    block->term_value = DUST_DIR_NO_VALUE;
    block->term_target = DUST_DIR_NO_BLOCK;
    block->term_target2 = DUST_DIR_NO_BLOCK;
}

void dust_dir_block_set_unreachable(DustDirBlock *block, DustSpan span) {
    if (block == NULL) {
        return;
    }
    block->term_kind = DUST_DIR_TERM_UNREACHABLE;
    block->term_span = span;
    block->term_traps = DUST_DIR_TRAP_NONE;
    block->term_value = DUST_DIR_NO_VALUE;
    block->term_target = DUST_DIR_NO_BLOCK;
    block->term_target2 = DUST_DIR_NO_BLOCK;
}

/* ------------------------------------------------------------------------- */
/* Owned cleanup                                                             */
/* ------------------------------------------------------------------------- */

static void dir_inst_free(DustDirInst *inst) {
    if (inst->kind == DUST_DIR_INST_CONST_STR) {
        free(inst->as.const_str.bytes);
    } else if (inst->kind == DUST_DIR_INST_CALL) {
        free(inst->as.call.args);
    } else if (inst->kind == DUST_DIR_INST_ARRAY_LITERAL) {
        free(inst->as.array_lit.elements);
    } else if (inst->kind == DUST_DIR_INST_STRUCT_LITERAL) {
        free(inst->as.struct_lit.fields);
    } else if (inst->kind == DUST_DIR_INST_ENUM_MAKE) {
        free(inst->as.enum_make.fields);
    }
}

static void dir_block_free(DustDirBlock *block) {
    size_t i;
    if (block == NULL) {
        return;
    }
    for (i = 0; i < block->inst_count; i++) {
        dir_inst_free(&block->insts[i]);
    }
    free(block->insts);
    free(block);
}

void dust_dir_function_free(DustDirFunction *fn) {
    size_t i;
    if (fn == NULL) {
        return;
    }
    for (i = 0; i < fn->slot_count; i++) {
        free(fn->slots[i].name);
    }
    for (i = 0; i < fn->block_count; i++) {
        dir_block_free(fn->blocks[i]);
    }
    free(fn->slots);
    free(fn->params);
    free(fn->values);
    free(fn->blocks);
    free(fn->name);
    free(fn);
}

void dust_dir_program_free(DustDirProgram *program) {
    size_t i;
    if (program == NULL) {
        return;
    }
    for (i = 0; i < program->count; i++) {
        dust_dir_function_free(program->functions[i]);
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

/* ------------------------------------------------------------------------- */
/* Deterministic dump                                                        */
/* ------------------------------------------------------------------------- */

static const char *dir_binop_name(DustTokenKind op) {
    switch (op) {
        case DUST_TOK_PLUS: return "add";
        case DUST_TOK_MINUS: return "sub";
        case DUST_TOK_STAR: return "mul";
        case DUST_TOK_SLASH: return "div";
        case DUST_TOK_PERCENT: return "rem";
        case DUST_TOK_AMP: return "and";
        case DUST_TOK_PIPE: return "or";
        case DUST_TOK_CARET: return "xor";
        case DUST_TOK_SHL: return "shl";
        case DUST_TOK_SHR: return "shr";
        case DUST_TOK_EQEQ: return "eq";
        case DUST_TOK_NE: return "ne";
        case DUST_TOK_LT: return "lt";
        case DUST_TOK_LE: return "le";
        case DUST_TOK_GT: return "gt";
        case DUST_TOK_GE: return "ge";
        case DUST_TOK_ANDAND: return "land";
        case DUST_TOK_OROR: return "lor";
        default: return "op?";
    }
}

static const char *dir_unop_name(DustTokenKind op) {
    switch (op) {
        case DUST_TOK_BANG: return "not";
        case DUST_TOK_MINUS: return "neg";
        case DUST_TOK_TILDE: return "bnot";
        default: return "op?";
    }
}

static const char *dir_inst_name(DustDirInstKind kind) {
    switch (kind) {
        case DUST_DIR_INST_CONST_INT: return "const.int";
        case DUST_DIR_INST_CONST_BOOL: return "const.bool";
        case DUST_DIR_INST_CONST_STR: return "const.str";
        case DUST_DIR_INST_LOAD: return "load";
        case DUST_DIR_INST_STORE: return "store";
        case DUST_DIR_INST_UNARY: return "unary";
        case DUST_DIR_INST_BINARY: return "binary";
        case DUST_DIR_INST_CALL: return "call";
        case DUST_DIR_INST_INDEX_LOAD: return "index.load";
        case DUST_DIR_INST_INDEX_STORE: return "index.store";
        case DUST_DIR_INST_SLICE: return "slice";
        case DUST_DIR_INST_ARRAY_LITERAL: return "array";
        case DUST_DIR_INST_CAST: return "cast";
        case DUST_DIR_INST_STRUCT_LITERAL: return "struct";
        case DUST_DIR_INST_FIELD_LOAD: return "field.load";
        case DUST_DIR_INST_FIELD_STORE: return "field.store";
        case DUST_DIR_INST_ENUM_MAKE: return "enum.make";
        case DUST_DIR_INST_ENUM_TAG: return "enum.tag";
        case DUST_DIR_INST_ENUM_PAYLOAD: return "enum.payload";
        default: return "inst?";
    }
}

static const char *dir_builtin_name(DustBuiltin builtin) {
    switch (builtin) {
        case DUST_BUILTIN_PRINT_I32: return "print_i32";
        case DUST_BUILTIN_PRINT_U32: return "print_u32";
        case DUST_BUILTIN_PRINT_BOOL: return "print_bool";
        case DUST_BUILTIN_PRINT_STR: return "print_str";
        case DUST_BUILTIN_BUF_NEW: return "buf_new";
        case DUST_BUILTIN_BUF_PUSH: return "buf_push";
        case DUST_BUILTIN_BUF_LEN: return "buf_len";
        case DUST_BUILTIN_BUF_GET: return "buf_get";
        case DUST_BUILTIN_BUF_SET: return "buf_set";
        case DUST_BUILTIN_BUF_FREE: return "buf_free";
        case DUST_BUILTIN_BUF_AS_STR: return "buf_as_str";
        case DUST_BUILTIN_BUF_IS_ERR: return "buf_is_err";
        case DUST_BUILTIN_CAP_FS: return "cap_fs";
        case DUST_BUILTIN_CAP_ARGS: return "cap_args";
        case DUST_BUILTIN_FS_READ_PRINT: return "fs_read_print";
        case DUST_BUILTIN_FS_READ: return "fs_read";
        case DUST_BUILTIN_FS_WRITE: return "fs_write";
        case DUST_BUILTIN_ARGS_COUNT: return "args_count";
        case DUST_BUILTIN_ARGS_STR: return "args_str";
        case DUST_BUILTIN_HANDLE_NEW: return "handle_new";
        case DUST_BUILTIN_HANDLE_USE: return "handle_use";
        case DUST_BUILTIN_HANDLE_DISPOSE: return "handle_dispose";
        case DUST_BUILTIN_FORGET: return "forget";
        case DUST_BUILTIN_NONE:
        default: return "none";
    }
}

static bool dir_append_traps(DustStrBuf *out, uint32_t traps) {
    bool first = true;
    static const struct {
        uint32_t flag;
        const char *name;
    } names[] = {
        { DUST_DIR_TRAP_OVERFLOW, "overflow" },
        { DUST_DIR_TRAP_UNDERFLOW, "underflow" },
        { DUST_DIR_TRAP_DIV_ZERO, "div0" },
        { DUST_DIR_TRAP_SHIFT_RANGE, "shift" },
        { DUST_DIR_TRAP_BOUNDS, "bounds" },
        { DUST_DIR_TRAP_EXPLICIT, "explicit" }
    };
    size_t i;
    if (traps == 0) {
        return dust_sb_append_cstr(out, "-");
    }
    for (i = 0; i < sizeof(names) / sizeof(names[0]); i++) {
        if ((traps & names[i].flag) != 0) {
            if (!first && !dust_sb_append_char(out, '|')) {
                return false;
            }
            if (!dust_sb_append_cstr(out, names[i].name)) {
                return false;
            }
            first = false;
        }
    }
    if (first) {
        return dust_sb_appendf(out, "0x%x", (unsigned)traps);
    }
    return true;
}

static bool dir_append_escaped(DustStrBuf *out, const char *bytes, size_t len) {
    size_t i;
    if (!dust_sb_append_char(out, '"')) {
        return false;
    }
    for (i = 0; i < len; i++) {
        unsigned char c = (unsigned char)bytes[i];
        switch (c) {
            case '\\': if (!dust_sb_append_cstr(out, "\\\\")) return false; break;
            case '"': if (!dust_sb_append_cstr(out, "\\\"")) return false; break;
            case '\n': if (!dust_sb_append_cstr(out, "\\n")) return false; break;
            case '\r': if (!dust_sb_append_cstr(out, "\\r")) return false; break;
            case '\t': if (!dust_sb_append_cstr(out, "\\t")) return false; break;
            default:
                if (c >= 0x20 && c < 0x7f) {
                    if (!dust_sb_append_char(out, (char)c)) return false;
                } else if (!dust_sb_appendf(out, "\\x%02x", (unsigned)c)) {
                    return false;
                }
                break;
        }
    }
    return dust_sb_append_char(out, '"');
}

static bool dir_dump_inst(DustStrBuf *out, const DustDirInst *inst) {
    size_t i;
    if (!dust_sb_append_cstr(out, "    ")) {
        return false;
    }
    if (inst->result != DUST_DIR_NO_VALUE) {
        if (!dust_sb_appendf(out, "v%u = ", inst->result)) {
            return false;
        }
    } else if (!dust_sb_append_cstr(out, "       ")) {
        return false;
    }
    if (!dust_sb_append_cstr(out, dir_inst_name(inst->kind))) {
        return false;
    }
    switch (inst->kind) {
        case DUST_DIR_INST_CONST_INT:
            if (!dust_sb_appendf(out, " %llu",
                                 (unsigned long long)inst->as.const_int.bits)) {
                return false;
            }
            break;
        case DUST_DIR_INST_CONST_BOOL:
            if (!dust_sb_append_cstr(out, inst->as.const_bool.value
                                              ? " true" : " false")) {
                return false;
            }
            break;
        case DUST_DIR_INST_CONST_STR:
            if (!dust_sb_append_char(out, ' ') ||
                !dir_append_escaped(out, inst->as.const_str.bytes,
                                    inst->as.const_str.len)) {
                return false;
            }
            break;
        case DUST_DIR_INST_LOAD:
            if (!dust_sb_appendf(out, " s%u", inst->as.load.slot)) {
                return false;
            }
            break;
        case DUST_DIR_INST_STORE:
            if (!dust_sb_appendf(out, " s%u <- v%u", inst->as.store.slot,
                                 inst->as.store.value)) {
                return false;
            }
            break;
        case DUST_DIR_INST_UNARY:
            if (!dust_sb_appendf(out, " %s v%u", dir_unop_name(inst->as.unary.op),
                                 inst->as.unary.operand)) {
                return false;
            }
            break;
        case DUST_DIR_INST_BINARY:
            if (!dust_sb_appendf(out, " %s v%u, v%u",
                                 dir_binop_name(inst->as.binary.op),
                                 inst->as.binary.lhs, inst->as.binary.rhs)) {
                return false;
            }
            break;
        case DUST_DIR_INST_CALL:
            if (inst->as.call.is_builtin) {
                if (!dust_sb_appendf(out, " builtin.%s",
                                     dir_builtin_name(inst->as.call.builtin))) {
                    return false;
                }
            } else if (!dust_sb_appendf(out, " fn%u", inst->as.call.function)) {
                return false;
            }
            if (!dust_sb_append_char(out, '(')) {
                return false;
            }
            for (i = 0; i < inst->as.call.arg_count; i++) {
                if (i != 0 && !dust_sb_append_cstr(out, ", ")) {
                    return false;
                }
                if (!dust_sb_appendf(out, "v%u", inst->as.call.args[i])) {
                    return false;
                }
            }
            if (!dust_sb_append_char(out, ')')) {
                return false;
            }
            break;
        case DUST_DIR_INST_INDEX_LOAD:
            if (!dust_sb_appendf(out, " s%u[v%u] len=%u base=%s",
                                 inst->as.index_load.slot,
                                 inst->as.index_load.index,
                                 inst->as.index_load.array_len,
                                 inst->as.index_load.base_is_slice
                                     ? "slice" : "array")) {
                return false;
            }
            break;
        case DUST_DIR_INST_SLICE:
            if (!dust_sb_appendf(out, " s%u lo=%s", inst->as.slice.slot,
                                 inst->as.slice.lo == DUST_DIR_NO_VALUE
                                     ? "open" : "v")) {
                return false;
            }
            if (inst->as.slice.lo != DUST_DIR_NO_VALUE &&
                !dust_sb_appendf(out, "%u", inst->as.slice.lo)) {
                return false;
            }
            if (!dust_sb_appendf(out, " hi=%s",
                                 inst->as.slice.hi == DUST_DIR_NO_VALUE
                                     ? "open" : "v")) {
                return false;
            }
            if (inst->as.slice.hi != DUST_DIR_NO_VALUE &&
                !dust_sb_appendf(out, "%u", inst->as.slice.hi)) {
                return false;
            }
            if (!dust_sb_appendf(out, " len=%u base=%s",
                                 inst->as.slice.array_len,
                                 inst->as.slice.base_is_slice
                                     ? "slice" : "array")) {
                return false;
            }
            break;
        case DUST_DIR_INST_INDEX_STORE:
            if (!dust_sb_appendf(out, " s%u[v%u] <- v%u len=%u",
                                 inst->as.index_store.slot,
                                 inst->as.index_store.index,
                                 inst->as.index_store.value,
                                 inst->as.index_store.array_len)) {
                return false;
            }
            break;
        case DUST_DIR_INST_CAST:
            if (!dust_sb_appendf(out, " v%u", inst->as.cast.operand)) {
                return false;
            }
            break;
        case DUST_DIR_INST_ARRAY_LITERAL:
            if (!dust_sb_append_char(out, '[')) {
                return false;
            }
            for (i = 0; i < inst->as.array_lit.count; i++) {
                if (i != 0 && !dust_sb_append_cstr(out, ", ")) {
                    return false;
                }
                if (!dust_sb_appendf(out, "v%u", inst->as.array_lit.elements[i])) {
                    return false;
                }
            }
            if (!dust_sb_append_char(out, ']')) {
                return false;
            }
            break;
        case DUST_DIR_INST_STRUCT_LITERAL:
            if (!dust_sb_appendf(out, " #%u [", inst->as.struct_lit.struct_id)) {
                return false;
            }
            for (i = 0; i < inst->as.struct_lit.count; i++) {
                if (i != 0 && !dust_sb_append_cstr(out, ", ")) {
                    return false;
                }
                if (!dust_sb_appendf(out, "v%u",
                                     inst->as.struct_lit.fields[i])) {
                    return false;
                }
            }
            if (!dust_sb_append_char(out, ']')) {
                return false;
            }
            break;
        case DUST_DIR_INST_FIELD_LOAD:
            if (!dust_sb_appendf(out, " s%u field %u",
                                 inst->as.field_load.slot,
                                 inst->as.field_load.field_index)) {
                return false;
            }
            break;
        case DUST_DIR_INST_FIELD_STORE:
            if (!dust_sb_appendf(out, " s%u field %u <- v%u",
                                 inst->as.field_store.slot,
                                 inst->as.field_store.field_index,
                                 inst->as.field_store.value)) {
                return false;
            }
            break;
        case DUST_DIR_INST_ENUM_MAKE:
            if (!dust_sb_appendf(out, " #%u variant %u [",
                                 inst->as.enum_make.enum_id,
                                 inst->as.enum_make.variant_index)) {
                return false;
            }
            for (i = 0; i < inst->as.enum_make.count; i++) {
                if (i != 0 && !dust_sb_append_cstr(out, ", ")) {
                    return false;
                }
                if (!dust_sb_appendf(out, "v%u",
                                     inst->as.enum_make.fields[i])) {
                    return false;
                }
            }
            if (!dust_sb_append_char(out, ']')) {
                return false;
            }
            break;
        case DUST_DIR_INST_ENUM_TAG:
            if (!dust_sb_appendf(out, " v%u", inst->as.enum_tag.operand)) {
                return false;
            }
            break;
        case DUST_DIR_INST_ENUM_PAYLOAD:
            if (!dust_sb_appendf(out, " v%u variant %u field %u",
                                 inst->as.enum_payload.operand,
                                 inst->as.enum_payload.variant_index,
                                 inst->as.enum_payload.field_index)) {
                return false;
            }
            break;
        default:
            break;
    }
    if (!dust_sb_appendf(out, " : %s", dust_sem_type_name(inst->type))) {
        return false;
    }
    if (inst->traps != 0) {
        if (!dust_sb_append_cstr(out, " traps=") ||
            !dir_append_traps(out, inst->traps)) {
            return false;
        }
    }
    return dust_sb_appendf(out, " @%zu..%zu\n", inst->span.start, inst->span.end);
}

static bool dir_dump_terminator(DustStrBuf *out, const DustDirBlock *block) {
    if (!dust_sb_append_cstr(out, "    ")) {
        return false;
    }
    switch (block->term_kind) {
        case DUST_DIR_TERM_RETURN:
            if (!dust_sb_append_cstr(out, "ret")) {
                return false;
            }
            if (block->term_value != DUST_DIR_NO_VALUE &&
                !dust_sb_appendf(out, " v%u", block->term_value)) {
                return false;
            }
            break;
        case DUST_DIR_TERM_BRANCH:
            if (!dust_sb_appendf(out, "br v%u -> b%u, b%u", block->term_value,
                                 block->term_target, block->term_target2)) {
                return false;
            }
            break;
        case DUST_DIR_TERM_JUMP:
            if (!dust_sb_appendf(out, "jmp b%u", block->term_target)) {
                return false;
            }
            break;
        case DUST_DIR_TERM_TRAP:
            if (!dust_sb_append_cstr(out, "trap ") ||
                !dir_append_traps(out, block->term_traps)) {
                return false;
            }
            break;
        case DUST_DIR_TERM_UNREACHABLE:
            if (!dust_sb_append_cstr(out, "unreachable")) {
                return false;
            }
            break;
        case DUST_DIR_TERM_NONE:
        default:
            if (!dust_sb_append_cstr(out, "<no-terminator>")) {
                return false;
            }
            break;
    }
    return dust_sb_appendf(out, " @%zu..%zu\n", block->term_span.start,
                           block->term_span.end);
}

static bool dir_dump_function(DustStrBuf *out, const DustDirFunction *fn) {
    size_t i;
    size_t j;
    if (!dust_sb_appendf(out, "fn %s -> %s @%zu..%zu",
                         fn->name, dust_sem_type_name(fn->return_type),
                         fn->span.start, fn->span.end)) {
        return false;
    }
    if (fn->param_count != 0) {
        if (!dust_sb_append_cstr(out, " params(")) {
            return false;
        }
        for (i = 0; i < fn->param_count; i++) {
            if (i != 0 && !dust_sb_append_cstr(out, ", ")) {
                return false;
            }
            if (!dust_sb_appendf(out, "v%u:%s", fn->params[i].value,
                                 dust_sem_type_name(fn->params[i].type))) {
                return false;
            }
        }
        if (!dust_sb_append_char(out, ')')) {
            return false;
        }
    }
    if (!dust_sb_append_char(out, '\n')) {
        return false;
    }
    for (i = 0; i < fn->slot_count; i++) {
        const DustDirLocal *slot = &fn->slots[i];
        if (!dust_sb_appendf(out, "  slot s%zu %s : %s mut=%s @%zu..%zu\n", i,
                             slot->name, dust_sem_type_name(slot->type),
                             slot->is_mutable ? "yes" : "no",
                             slot->span.start, slot->span.end)) {
            return false;
        }
    }
    for (i = 0; i < fn->value_count; i++) {
        const DustDirValue *value = &fn->values[i];
        if (!dust_sb_appendf(out, "  value v%zu : %s%s", i,
                             dust_sem_type_name(value->type),
                             value->is_param ? " param" : "")) {
            return false;
        }
        if (value->block != DUST_DIR_NO_BLOCK &&
            !dust_sb_appendf(out, " def-b%u", value->block)) {
            return false;
        }
        if (!dust_sb_append_char(out, '\n')) {
            return false;
        }
    }
    for (i = 0; i < fn->block_count; i++) {
        const DustDirBlock *block = fn->blocks[i];
        if (!dust_sb_appendf(out, "  block b%zu @%zu..%zu\n", i,
                             block->span.start, block->span.end)) {
            return false;
        }
        for (j = 0; j < block->inst_count; j++) {
            if (!dir_dump_inst(out, &block->insts[j])) {
                return false;
            }
        }
        if (!dir_dump_terminator(out, block)) {
            return false;
        }
    }
    return true;
}

bool dust_dir_dump_program(const DustDirProgram *program, DustStrBuf *out) {
    size_t i;
    if (program == NULL || out == NULL) {
        return false;
    }
    if (!dust_sb_appendf(out,
                         "dir-program functions=%zu structs=%zu enums=%zu\n",
                         program->count, program->struct_count,
                         program->enum_count)) {
        return false;
    }
    for (i = 0; i < program->struct_count; i++) {
        const DustHirStruct *st = &program->structs[i];
        size_t j;
        if (!dust_sb_appendf(out, "struct #%zu %s fields=%zu\n", i, st->name,
                             st->field_count)) {
            return false;
        }
        for (j = 0; j < st->field_count; j++) {
            if (!dust_sb_appendf(out, "  field %s : %s\n",
                                 st->fields[j].name,
                                 dust_sem_type_name(st->fields[j].type))) {
                return false;
            }
        }
    }
    for (i = 0; i < program->enum_count; i++) {
        const DustHirEnum *en = &program->enums[i];
        size_t j;
        if (!dust_sb_appendf(out, "enum #%zu %s variants=%zu\n", i, en->name,
                             en->variant_count)) {
            return false;
        }
        for (j = 0; j < en->variant_count; j++) {
            size_t k;
            const DustHirEnumVariant *variant = &en->variants[j];
            if (!dust_sb_appendf(out, "  variant %zu %s payload=%zu", j,
                                 variant->name, variant->payload_count)) {
                return false;
            }
            for (k = 0; k < variant->payload_count; k++) {
                if (!dust_sb_appendf(out, " %s",
                                     dust_sem_type_name(variant->payload[k]))) {
                    return false;
                }
            }
            if (!dust_sb_append_char(out, '\n')) {
                return false;
            }
        }
    }
    for (i = 0; i < program->count; i++) {
        if (!dir_dump_function(out, program->functions[i])) {
            return false;
        }
    }
    return true;
}

/* ------------------------------------------------------------------------- */
/* HIR -> DIR lowering                                                       */
/* ------------------------------------------------------------------------- */

#include <stdarg.h>

typedef struct DirLoopFrame {
    uint32_t break_target;
    uint32_t continue_target;
    bool break_used;
} DirLoopFrame;

typedef struct DirLower {
    const DustHirProgram *hir;
    DustDirProgram *program;
    DustDiagnostics *diags;
    const DustHirFunction *hir_fn;
    DustDirFunction *fn;
    DirLoopFrame *loops;
    size_t loop_count;
    size_t loop_cap;
    size_t temp_count;
} DirLower;

typedef struct LowerFlow {
    uint32_t block;
    bool reachable;
} LowerFlow;

static bool lower_add_diag(DirLower *c, DustSpan span, const char *fmt, ...) {
    va_list args;
    va_start(args, fmt);
    (void)dust_diag_vaddf(c->diags, DUST_SEV_ERROR, DUST_E_DIR_LOWER, span,
                          fmt, args);
    va_end(args);
    return false;
}

static bool lower_oom(DirLower *c, DustSpan span) {
    return lower_add_diag(c, span, "out of memory while lowering HIR to DIR");
}

static DustDirBlock *lower_new_block(DirLower *c, DustSpan span) {
    bool ok = false;
    DustDirBlock *block = dust_dir_function_add_block(c->fn, span, &ok);
    if (!ok || block == NULL) {
        (void)lower_oom(c, span);
        return NULL;
    }
    return block;
}

/* Unit-only enums have no payloads and retain the legacy 32-bit tag
 * representation. Enums with at least one payload variant keep nominal enum
 * identity in DIR and lower through explicit enum.make/tag/payload
 * instructions (S08-T04b2). */
static bool lower_enum_is_explicit(const DirLower *c, DustSemType type) {
    const DustHirEnum *en;
    size_t i;
    if (type.kind != DUST_STYPE_ENUM) {
        return false;
    }
    en = dust_hir_find_enum(c->hir, type.enum_id);
    if (en == NULL) {
        return false;
    }
    for (i = 0; i < en->variant_count; i++) {
        if (en->variants[i].payload_count != 0) {
            return true;
        }
    }
    return false;
}

static DustSemType lower_compat_type(DirLower *c, DustSemType type) {
    if (type.kind == DUST_STYPE_ENUM && !lower_enum_is_explicit(c, type)) {
        return dust_sem_type_make(DUST_STYPE_U32);
    }
    return type;
}

static uint32_t lower_new_value(DirLower *c, DustSemType type, DustSpan span,
                                uint32_t block) {
    uint32_t value = dust_dir_function_add_value(
        c->fn, lower_compat_type(c, type), span, block);
    if (value == DUST_DIR_NO_VALUE) {
        (void)lower_oom(c, span);
    }
    return value;
}

static DustDirInst *lower_inst(DirLower *c, uint32_t block, DustDirInstKind kind,
                               DustSemType type, DustSpan span) {
    bool ok = false;
    DustDirInst *inst;
    if (block == DUST_DIR_NO_BLOCK || block >= c->fn->block_count) {
        (void)lower_add_diag(c, span, "internal lowering error: invalid block");
        return NULL;
    }
    inst = dust_dir_block_add_inst(c->fn->blocks[block], kind,
                                   lower_compat_type(c, type), span, &ok);
    if (!ok || inst == NULL) {
        (void)lower_oom(c, span);
        return NULL;
    }
    return inst;
}

static uint32_t lower_value_inst(DirLower *c, uint32_t block,
                                 DustDirInstKind kind, DustSemType type,
                                 DustSpan span) {
    uint32_t value = lower_new_value(c, type, span, block);
    DustDirInst *inst;
    if (value == DUST_DIR_NO_VALUE) {
        return DUST_DIR_NO_VALUE;
    }
    inst = lower_inst(c, block, kind, type, span);
    if (inst == NULL) {
        return DUST_DIR_NO_VALUE;
    }
    inst->result = value;
    c->fn->values[value].has_def = true;
    return value;
}

static bool lower_block_terminated(const DirLower *c, uint32_t block) {
    if (block == DUST_DIR_NO_BLOCK || block >= c->fn->block_count) {
        return true;
    }
    return c->fn->blocks[block]->term_kind != DUST_DIR_TERM_NONE;
}

static void lower_jump_if_open(DirLower *c, uint32_t block, uint32_t target,
                               DustSpan span) {
    if (block != DUST_DIR_NO_BLOCK && block < c->fn->block_count &&
        c->fn->blocks[block]->term_kind == DUST_DIR_TERM_NONE) {
        dust_dir_block_set_jump(c->fn->blocks[block], target, span);
    }
}

static uint32_t lower_binary_traps(DustSemType type, DustTokenKind op) {
    if (!dust_sem_type_is_integer(type)) {
        return DUST_DIR_TRAP_NONE;
    }
    switch (op) {
        case DUST_TOK_PLUS:
        case DUST_TOK_STAR:
            return DUST_DIR_TRAP_OVERFLOW;
        case DUST_TOK_MINUS:
            return DUST_DIR_TRAP_OVERFLOW |
                   (dust_sem_type_is_signed(type) ? 0u
                                                  : (uint32_t)DUST_DIR_TRAP_UNDERFLOW);
        case DUST_TOK_SLASH:
        case DUST_TOK_PERCENT:
            return DUST_DIR_TRAP_DIV_ZERO |
                   (dust_sem_type_is_signed(type)
                        ? (uint32_t)DUST_DIR_TRAP_OVERFLOW
                        : 0u);
        case DUST_TOK_SHL:
        case DUST_TOK_SHR:
            return DUST_DIR_TRAP_SHIFT_RANGE;
        default:
            return DUST_DIR_TRAP_NONE;
    }
}

static uint32_t lower_unary_traps(DustSemType type, DustTokenKind op) {
    if (op == DUST_TOK_MINUS && dust_sem_type_is_integer(type) &&
        dust_sem_type_is_signed(type)) {
        return DUST_DIR_TRAP_OVERFLOW;
    }
    return DUST_DIR_TRAP_NONE;
}

static uint32_t lower_cast_traps(DustSemType src, DustSemType dst) {
    unsigned src_bits = dust_sem_type_bits(src);
    unsigned dst_bits = dust_sem_type_bits(dst);
    if (!dust_sem_type_is_integer(src) || !dust_sem_type_is_integer(dst)) {
        return DUST_DIR_TRAP_NONE;
    }
    if (dust_sem_type_is_signed(src)) {
        if (!dust_sem_type_is_signed(dst)) {
            return DUST_DIR_TRAP_OVERFLOW;
        }
        return dst_bits >= src_bits ? DUST_DIR_TRAP_NONE
                                    : DUST_DIR_TRAP_OVERFLOW;
    }
    if (dust_sem_type_is_signed(dst)) {
        return dst_bits > src_bits ? DUST_DIR_TRAP_NONE
                                   : DUST_DIR_TRAP_OVERFLOW;
    }
    return dst_bits >= src_bits ? DUST_DIR_TRAP_NONE
                                : DUST_DIR_TRAP_OVERFLOW;
}

static DustTokenKind lower_compound_op(DustTokenKind op) {
    switch (op) {
        case DUST_TOK_PLUSEQ: return DUST_TOK_PLUS;
        case DUST_TOK_MINUSEQ: return DUST_TOK_MINUS;
        case DUST_TOK_STAREQ: return DUST_TOK_STAR;
        case DUST_TOK_SLASHEQ: return DUST_TOK_SLASH;
        case DUST_TOK_PERCENTEQ: return DUST_TOK_PERCENT;
        case DUST_TOK_AMPEQ: return DUST_TOK_AMP;
        case DUST_TOK_PIPEEQ: return DUST_TOK_PIPE;
        case DUST_TOK_CARETEQ: return DUST_TOK_CARET;
        case DUST_TOK_SHLEQ: return DUST_TOK_SHL;
        case DUST_TOK_SHREQ: return DUST_TOK_SHR;
        default: return DUST_TOK_EOF;
    }
}

static uint32_t lower_expr(DirLower *c, LowerFlow *flow,
                           const DustHirExpr *expr);

static uint32_t lower_try(DirLower *c, LowerFlow *flow,
                          const DustHirExpr *expr) {
    const DustHirExpr *operand = expr->as.try_expr.operand;
    const DustHirEnum *op_enum;
    const DustHirEnum *ret_enum;
    DustSemType op_type = operand != NULL
                              ? operand->type
                              : dust_sem_type_make(DUST_STYPE_ERROR);
    DustSemType op_slot_type;
    DustSemType ok_type;
    DustSemType ok_slot_type;
    DustSemType err_type;
    DustSemType ret_type = c->hir_fn->return_type;
    uint32_t op_value;
    uint32_t op_slot;
    uint32_t ok_slot;
    DustDirBlock *failure_block;
    DustDirBlock *success_block;
    DustDirBlock *merge_block;
    char op_name[48];
    char ok_name[48];
    DustDirInst *inst;
    uint32_t tag_value;
    uint32_t zero_value;
    uint32_t condition;
    uint32_t load_value;
    uint32_t err_value;
    uint32_t ret_value;
    uint32_t ok_value;
    uint32_t result_value;

    if (operand == NULL) {
        return lower_add_diag(c, expr->span,
                              "internal lowering error: missing try operand");
    }
    op_enum = dust_hir_find_enum(c->hir, op_type.enum_id);
    ret_enum = dust_hir_find_enum(c->hir, ret_type.enum_id);
    if (op_enum == NULL || ret_enum == NULL ||
        op_enum->variant_count != 2 ||
        op_enum->variants[0].payload_count != 1 ||
        op_enum->variants[1].payload_count != 1 ||
        ret_enum->variant_count < 1 ||
        ret_enum->variants[0].payload_count != 1) {
        return lower_add_diag(
            c, expr->span,
            "internal lowering error: invalid try result-enum shape");
    }
    err_type = op_enum->variants[0].payload[0];
    ok_type = op_enum->variants[1].payload[0];
    op_slot_type = lower_compat_type(c, op_type);
    ok_slot_type = lower_compat_type(c, ok_type);

    /* Evaluate the operand in the current block and keep it in a slot so both
     * branch arms can read it without a cross-block temporary. */
    op_value = lower_expr(c, flow, operand);
    if (op_value == DUST_DIR_NO_VALUE) {
        return DUST_DIR_NO_VALUE;
    }
    (void)snprintf(op_name, sizeof(op_name), "$tryop%zu", c->temp_count++);
    op_slot = (uint32_t)c->fn->slot_count;
    if (!dust_dir_function_add_slot(c->fn, op_name, op_slot_type, false,
                                    expr->span)) {
        return lower_oom(c, expr->span);
    }
    inst = lower_inst(c, flow->block, DUST_DIR_INST_STORE, op_slot_type,
                      expr->span);
    if (inst == NULL) {
        return DUST_DIR_NO_VALUE;
    }
    inst->as.store.slot = op_slot;
    inst->as.store.value = op_value;

    /* tag == 0 selects the error arm. */
    tag_value = lower_value_inst(c, flow->block, DUST_DIR_INST_ENUM_TAG,
                                 dust_sem_type_make(DUST_STYPE_U32), expr->span);
    if (tag_value == DUST_DIR_NO_VALUE) {
        return DUST_DIR_NO_VALUE;
    }
    c->fn->blocks[flow->block]
        ->insts[c->fn->blocks[flow->block]->inst_count - 1]
        .as.enum_tag.operand = op_value;
    zero_value = lower_value_inst(c, flow->block, DUST_DIR_INST_CONST_INT,
                                  dust_sem_type_make(DUST_STYPE_U32), expr->span);
    if (zero_value == DUST_DIR_NO_VALUE) {
        return DUST_DIR_NO_VALUE;
    }
    c->fn->blocks[flow->block]
        ->insts[c->fn->blocks[flow->block]->inst_count - 1]
        .as.const_int.bits = 0;
    condition = lower_new_value(c, dust_sem_type_make(DUST_STYPE_BOOL),
                                expr->span, flow->block);
    if (condition == DUST_DIR_NO_VALUE) {
        return DUST_DIR_NO_VALUE;
    }
    inst = lower_inst(c, flow->block, DUST_DIR_INST_BINARY,
                      dust_sem_type_make(DUST_STYPE_BOOL), expr->span);
    if (inst == NULL) {
        return DUST_DIR_NO_VALUE;
    }
    inst->result = condition;
    inst->traps = DUST_DIR_TRAP_NONE;
    inst->as.binary.op = DUST_TOK_EQEQ;
    inst->as.binary.lhs = tag_value;
    inst->as.binary.rhs = zero_value;
    c->fn->values[condition].has_def = true;

    failure_block = lower_new_block(c, expr->span);
    success_block = lower_new_block(c, expr->span);
    merge_block = lower_new_block(c, expr->span);
    if (failure_block == NULL || success_block == NULL || merge_block == NULL) {
        return DUST_DIR_NO_VALUE;
    }
    dust_dir_block_set_branch(c->fn->blocks[flow->block], condition,
                              failure_block->id, success_block->id, expr->span);

    /* Error arm: extract variant-0 payload and return ret_enum::v0(payload). */
    load_value = lower_value_inst(c, failure_block->id, DUST_DIR_INST_LOAD,
                                  op_slot_type, expr->span);
    if (load_value == DUST_DIR_NO_VALUE) {
        return DUST_DIR_NO_VALUE;
    }
    c->fn->blocks[failure_block->id]
        ->insts[c->fn->blocks[failure_block->id]->inst_count - 1]
        .as.load.slot = op_slot;
    err_value = lower_value_inst(c, failure_block->id,
                                 DUST_DIR_INST_ENUM_PAYLOAD, err_type,
                                 expr->span);
    if (err_value == DUST_DIR_NO_VALUE) {
        return DUST_DIR_NO_VALUE;
    }
    c->fn->blocks[failure_block->id]
        ->insts[c->fn->blocks[failure_block->id]->inst_count - 1]
        .as.enum_payload.operand = load_value;
    c->fn->blocks[failure_block->id]
        ->insts[c->fn->blocks[failure_block->id]->inst_count - 1]
        .as.enum_payload.variant_index = 0;
    c->fn->blocks[failure_block->id]
        ->insts[c->fn->blocks[failure_block->id]->inst_count - 1]
        .as.enum_payload.field_index = 0;
    ret_value = lower_new_value(c, ret_type, expr->span, failure_block->id);
    if (ret_value == DUST_DIR_NO_VALUE) {
        return DUST_DIR_NO_VALUE;
    }
    inst = lower_inst(c, failure_block->id, DUST_DIR_INST_ENUM_MAKE, ret_type,
                      expr->span);
    if (inst == NULL) {
        return DUST_DIR_NO_VALUE;
    }
    inst->result = ret_value;
    inst->as.enum_make.enum_id = ret_type.enum_id;
    inst->as.enum_make.variant_index = 0;
    if (!dust_dir_inst_add_enum_field(inst, err_value)) {
        return lower_oom(c, expr->span);
    }
    c->fn->values[ret_value].has_def = true;
    dust_dir_block_set_return(c->fn->blocks[failure_block->id], ret_value,
                              expr->span);

    /* Success arm: extract variant-1 payload into a slot, then join. */
    load_value = lower_value_inst(c, success_block->id, DUST_DIR_INST_LOAD,
                                  op_slot_type, expr->span);
    if (load_value == DUST_DIR_NO_VALUE) {
        return DUST_DIR_NO_VALUE;
    }
    c->fn->blocks[success_block->id]
        ->insts[c->fn->blocks[success_block->id]->inst_count - 1]
        .as.load.slot = op_slot;
    ok_value = lower_value_inst(c, success_block->id,
                                DUST_DIR_INST_ENUM_PAYLOAD, ok_slot_type,
                                expr->span);
    if (ok_value == DUST_DIR_NO_VALUE) {
        return DUST_DIR_NO_VALUE;
    }
    c->fn->blocks[success_block->id]
        ->insts[c->fn->blocks[success_block->id]->inst_count - 1]
        .as.enum_payload.operand = load_value;
    c->fn->blocks[success_block->id]
        ->insts[c->fn->blocks[success_block->id]->inst_count - 1]
        .as.enum_payload.variant_index = 1;
    c->fn->blocks[success_block->id]
        ->insts[c->fn->blocks[success_block->id]->inst_count - 1]
        .as.enum_payload.field_index = 0;
    (void)snprintf(ok_name, sizeof(ok_name), "$tryok%zu", c->temp_count++);
    ok_slot = (uint32_t)c->fn->slot_count;
    if (!dust_dir_function_add_slot(c->fn, ok_name, ok_slot_type, false,
                                    expr->span)) {
        return lower_oom(c, expr->span);
    }
    inst = lower_inst(c, success_block->id, DUST_DIR_INST_STORE, ok_slot_type,
                      expr->span);
    if (inst == NULL) {
        return DUST_DIR_NO_VALUE;
    }
    inst->as.store.slot = ok_slot;
    inst->as.store.value = ok_value;
    dust_dir_block_set_jump(c->fn->blocks[success_block->id], merge_block->id,
                            expr->span);

    /* The try expression's value is the success payload loaded in the join. */
    result_value = lower_value_inst(c, merge_block->id, DUST_DIR_INST_LOAD,
                                    ok_slot_type, expr->span);
    if (result_value == DUST_DIR_NO_VALUE) {
        return DUST_DIR_NO_VALUE;
    }
    c->fn->blocks[merge_block->id]
        ->insts[c->fn->blocks[merge_block->id]->inst_count - 1]
        .as.load.slot = ok_slot;
    flow->block = merge_block->id;
    flow->reachable = true;
    return result_value;
}

static uint32_t lower_expr(DirLower *c, LowerFlow *flow,
                           const DustHirExpr *expr) {
    uint32_t value = DUST_DIR_NO_VALUE;
    DustDirInst *inst;
    if (expr == NULL) {
        (void)lower_add_diag(c, c->hir_fn->span,
                             "internal lowering error: missing expression");
        return DUST_DIR_NO_VALUE;
    }
    switch (expr->kind) {
        case DUST_HIR_TRY:
            return lower_try(c, flow, expr);
        case DUST_HIR_INT:
            value = lower_value_inst(c, flow->block, DUST_DIR_INST_CONST_INT,
                                     expr->type, expr->span);
            if (value == DUST_DIR_NO_VALUE) {
                return DUST_DIR_NO_VALUE;
            }
            c->fn->blocks[flow->block]->insts[c->fn->blocks[flow->block]->inst_count - 1]
                .as.const_int.bits = expr->as.int_lit.bits;
            return value;
        case DUST_HIR_BOOL:
            value = lower_value_inst(c, flow->block, DUST_DIR_INST_CONST_BOOL,
                                     expr->type, expr->span);
            if (value == DUST_DIR_NO_VALUE) {
                return DUST_DIR_NO_VALUE;
            }
            c->fn->blocks[flow->block]->insts[c->fn->blocks[flow->block]->inst_count - 1]
                .as.const_bool.value = expr->as.bool_lit.value;
            return value;
        case DUST_HIR_STRING:
            value = lower_value_inst(c, flow->block, DUST_DIR_INST_CONST_STR,
                                     expr->type, expr->span);
            if (value == DUST_DIR_NO_VALUE) {
                return DUST_DIR_NO_VALUE;
            }
            inst = &c->fn->blocks[flow->block]->insts[c->fn->blocks[flow->block]->inst_count - 1];
            inst->as.const_str.bytes = dust_strndup(
                expr->as.string_lit.bytes != NULL ? expr->as.string_lit.bytes : "",
                expr->as.string_lit.len);
            if (inst->as.const_str.bytes == NULL) {
                (void)lower_oom(c, expr->span);
                return DUST_DIR_NO_VALUE;
            }
            inst->as.const_str.len = expr->as.string_lit.len;
            return value;
        case DUST_HIR_LOCAL:
            if (expr->as.local.slot >= c->fn->slot_count) {
                (void)lower_add_diag(c, expr->span,
                                     "internal lowering error: local slot out of range");
                return DUST_DIR_NO_VALUE;
            }
            value = lower_new_value(c, expr->type, expr->span, flow->block);
            if (value == DUST_DIR_NO_VALUE) {
                return DUST_DIR_NO_VALUE;
            }
            inst = lower_inst(c, flow->block, DUST_DIR_INST_LOAD, expr->type, expr->span);
            if (inst == NULL) {
                return DUST_DIR_NO_VALUE;
            }
            inst->result = value;
            inst->as.load.slot = (uint32_t)expr->as.local.slot;
            c->fn->values[value].has_def = true;
            return value;
        case DUST_HIR_UNARY: {
            uint32_t operand = lower_expr(c, flow, expr->as.unary.operand);
            if (operand == DUST_DIR_NO_VALUE) {
                return DUST_DIR_NO_VALUE;
            }
            value = lower_new_value(c, expr->type, expr->span, flow->block);
            if (value == DUST_DIR_NO_VALUE) {
                return DUST_DIR_NO_VALUE;
            }
            inst = lower_inst(c, flow->block, DUST_DIR_INST_UNARY, expr->type, expr->span);
            if (inst == NULL) {
                return DUST_DIR_NO_VALUE;
            }
            inst->result = value;
            inst->traps = lower_unary_traps(expr->type, expr->as.unary.op);
            inst->as.unary.op = expr->as.unary.op;
            inst->as.unary.operand = operand;
            c->fn->values[value].has_def = true;
            return value;
        }
        case DUST_HIR_BINARY: {
            uint32_t lhs = lower_expr(c, flow, expr->as.binary.lhs);
            uint32_t rhs;
            if (lhs == DUST_DIR_NO_VALUE) {
                return DUST_DIR_NO_VALUE;
            }
            rhs = lower_expr(c, flow, expr->as.binary.rhs);
            if (rhs == DUST_DIR_NO_VALUE) {
                return DUST_DIR_NO_VALUE;
            }
            value = lower_new_value(c, expr->type, expr->span, flow->block);
            if (value == DUST_DIR_NO_VALUE) {
                return DUST_DIR_NO_VALUE;
            }
            inst = lower_inst(c, flow->block, DUST_DIR_INST_BINARY, expr->type,
                              expr->span);
            if (inst == NULL) {
                return DUST_DIR_NO_VALUE;
            }
            inst->result = value;
            inst->traps = lower_binary_traps(expr->type, expr->as.binary.op);
            inst->as.binary.op = expr->as.binary.op;
            inst->as.binary.lhs = lhs;
            inst->as.binary.rhs = rhs;
            c->fn->values[value].has_def = true;
            return value;
        }
        case DUST_HIR_CALL: {
            size_t i;
            uint32_t *arg_values = NULL;
            if (expr->as.call.arg_count != 0) {
                arg_values = (uint32_t *)dust_alloc_array(
                    expr->as.call.arg_count, sizeof(*arg_values));
                if (arg_values == NULL) {
                    (void)lower_oom(c, expr->span);
                    return DUST_DIR_NO_VALUE;
                }
            }
            for (i = 0; i < expr->as.call.arg_count; i++) {
                arg_values[i] = lower_expr(c, flow, expr->as.call.args[i]);
                if (arg_values[i] == DUST_DIR_NO_VALUE) {
                    free(arg_values);
                    return DUST_DIR_NO_VALUE;
                }
            }
            value = lower_new_value(c, expr->type, expr->span, flow->block);
            if (value == DUST_DIR_NO_VALUE) {
                free(arg_values);
                return DUST_DIR_NO_VALUE;
            }
            inst = lower_inst(c, flow->block, DUST_DIR_INST_CALL, expr->type,
                              expr->span);
            if (inst == NULL) {
                free(arg_values);
                return DUST_DIR_NO_VALUE;
            }
            inst->result = value;
            inst->as.call.is_builtin = expr->as.call.is_builtin;
            inst->as.call.function =
                expr->as.call.is_builtin ? DUST_DIR_NO_FUNCTION
                                         : (uint32_t)expr->as.call.function_index;
            inst->as.call.builtin = expr->as.call.builtin;
            for (i = 0; i < expr->as.call.arg_count; i++) {
                if (!dust_dir_inst_add_call_arg(inst, arg_values[i])) {
                    free(arg_values);
                    (void)lower_oom(c, expr->span);
                    return DUST_DIR_NO_VALUE;
                }
            }
            free(arg_values);
            c->fn->values[value].has_def = true;
            return value;
        }
        case DUST_HIR_CAST: {
            uint32_t operand = lower_expr(c, flow, expr->as.cast.operand);
            if (operand == DUST_DIR_NO_VALUE) {
                return DUST_DIR_NO_VALUE;
            }
            value = lower_new_value(c, expr->type, expr->span, flow->block);
            if (value == DUST_DIR_NO_VALUE) {
                return DUST_DIR_NO_VALUE;
            }
            inst = lower_inst(c, flow->block, DUST_DIR_INST_CAST, expr->type,
                              expr->span);
            if (inst == NULL) {
                return DUST_DIR_NO_VALUE;
            }
            inst->result = value;
            inst->traps = lower_cast_traps(expr->as.cast.operand->type,
                                           expr->type);
            inst->as.cast.operand = operand;
            c->fn->values[value].has_def = true;
            return value;
        }
        case DUST_HIR_ARRAY: {
            size_t i;
            uint32_t *values = NULL;
            if (expr->as.array.count != 0) {
                values = (uint32_t *)dust_alloc_array(expr->as.array.count,
                                                      sizeof(*values));
                if (values == NULL) {
                    (void)lower_oom(c, expr->span);
                    return DUST_DIR_NO_VALUE;
                }
            }
            for (i = 0; i < expr->as.array.count; i++) {
                values[i] = lower_expr(c, flow, expr->as.array.elements[i]);
                if (values[i] == DUST_DIR_NO_VALUE) {
                    free(values);
                    return DUST_DIR_NO_VALUE;
                }
            }
            value = lower_new_value(c, expr->type, expr->span, flow->block);
            if (value == DUST_DIR_NO_VALUE) {
                free(values);
                return DUST_DIR_NO_VALUE;
            }
            inst = lower_inst(c, flow->block, DUST_DIR_INST_ARRAY_LITERAL, expr->type,
                              expr->span);
            if (inst == NULL) {
                free(values);
                return DUST_DIR_NO_VALUE;
            }
            inst->result = value;
            for (i = 0; i < expr->as.array.count; i++) {
                if (!dust_dir_inst_add_array_element(inst, values[i])) {
                    free(values);
                    (void)lower_oom(c, expr->span);
                    return DUST_DIR_NO_VALUE;
                }
            }
            free(values);
            c->fn->values[value].has_def = true;
            return value;
        }
        case DUST_HIR_INDEX: {
            uint32_t index = lower_expr(c, flow, expr->as.index.index);
            if (index == DUST_DIR_NO_VALUE) {
                return DUST_DIR_NO_VALUE;
            }
            value = lower_new_value(c, expr->type, expr->span, flow->block);
            if (value == DUST_DIR_NO_VALUE) {
                return DUST_DIR_NO_VALUE;
            }
            inst = lower_inst(c, flow->block, DUST_DIR_INST_INDEX_LOAD, expr->type,
                              expr->span);
            if (inst == NULL) {
                return DUST_DIR_NO_VALUE;
            }
            inst->result = value;
            inst->traps = DUST_DIR_TRAP_BOUNDS;
            inst->as.index_load.slot = (uint32_t)expr->as.index.slot;
            inst->as.index_load.index = index;
            inst->as.index_load.array_len = expr->as.index.array_len;
            inst->as.index_load.base_is_slice = expr->as.index.base_is_slice;
            c->fn->values[value].has_def = true;
            return value;
        }
        case DUST_HIR_SLICE: {
            uint32_t lo = DUST_DIR_NO_VALUE;
            uint32_t hi = DUST_DIR_NO_VALUE;
            if (expr->as.slice.lo != NULL) {
                lo = lower_expr(c, flow, expr->as.slice.lo);
                if (lo == DUST_DIR_NO_VALUE) return DUST_DIR_NO_VALUE;
            }
            if (expr->as.slice.hi != NULL) {
                hi = lower_expr(c, flow, expr->as.slice.hi);
                if (hi == DUST_DIR_NO_VALUE) return DUST_DIR_NO_VALUE;
            }
            value = lower_new_value(c, expr->type, expr->span, flow->block);
            if (value == DUST_DIR_NO_VALUE) return DUST_DIR_NO_VALUE;
            inst = lower_inst(c, flow->block, DUST_DIR_INST_SLICE, expr->type,
                              expr->span);
            if (inst == NULL) return DUST_DIR_NO_VALUE;
            inst->result = value;
            inst->traps = DUST_DIR_TRAP_BOUNDS;
            inst->as.slice.slot = (uint32_t)expr->as.slice.slot;
            inst->as.slice.lo = lo;
            inst->as.slice.hi = hi;
            inst->as.slice.array_len = expr->as.slice.array_len;
            inst->as.slice.base_is_slice = expr->as.slice.base_is_slice;
            c->fn->values[value].has_def = true;
            return value;
        }
        case DUST_HIR_STRUCT_LIT: {
            size_t i;
            uint32_t *values = NULL;
            if (expr->as.struct_lit.count != 0) {
                values = (uint32_t *)dust_alloc_array(
                    expr->as.struct_lit.count, sizeof(*values));
                if (values == NULL) {
                    (void)lower_oom(c, expr->span);
                    return DUST_DIR_NO_VALUE;
                }
            }
            for (i = 0; i < expr->as.struct_lit.count; i++) {
                values[i] = lower_expr(c, flow,
                                       expr->as.struct_lit.values[i]);
                if (values[i] == DUST_DIR_NO_VALUE) {
                    free(values);
                    return DUST_DIR_NO_VALUE;
                }
            }
            value = lower_new_value(c, expr->type, expr->span, flow->block);
            if (value == DUST_DIR_NO_VALUE) {
                free(values);
                return DUST_DIR_NO_VALUE;
            }
            inst = lower_inst(c, flow->block, DUST_DIR_INST_STRUCT_LITERAL,
                              expr->type, expr->span);
            if (inst == NULL) {
                free(values);
                return DUST_DIR_NO_VALUE;
            }
            inst->result = value;
            inst->as.struct_lit.struct_id = expr->as.struct_lit.struct_id;
            for (i = 0; i < expr->as.struct_lit.count; i++) {
                if (!dust_dir_inst_add_struct_field(inst, values[i])) {
                    free(values);
                    (void)lower_oom(c, expr->span);
                    return DUST_DIR_NO_VALUE;
                }
            }
            free(values);
            c->fn->values[value].has_def = true;
            return value;
        }
        case DUST_HIR_ENUM_CTOR: {
            if (!lower_enum_is_explicit(c, expr->type)) {
                if (expr->as.enum_ctor.payload_count != 0) {
                    (void)lower_add_diag(
                        c, expr->span,
                        "internal lowering error: payload on unit-only enum");
                    return DUST_DIR_NO_VALUE;
                }
                value = lower_value_inst(c, flow->block, DUST_DIR_INST_CONST_INT,
                                         expr->type, expr->span);
                if (value == DUST_DIR_NO_VALUE) {
                    return DUST_DIR_NO_VALUE;
                }
                c->fn->blocks[flow->block]
                    ->insts[c->fn->blocks[flow->block]->inst_count - 1]
                    .as.const_int.bits = expr->as.enum_ctor.variant_index;
                return value;
            }
            {
                uint32_t *fields = NULL;
                size_t i;
                if (expr->as.enum_ctor.payload_count != 0) {
                    fields = (uint32_t *)calloc(
                        expr->as.enum_ctor.payload_count, sizeof(*fields));
                    if (fields == NULL) {
                        (void)lower_oom(c, expr->span);
                        return DUST_DIR_NO_VALUE;
                    }
                }
                for (i = 0; i < expr->as.enum_ctor.payload_count; i++) {
                    fields[i] = lower_expr(c, flow,
                                           expr->as.enum_ctor.payload_values[i]);
                    if (fields[i] == DUST_DIR_NO_VALUE) {
                        free(fields);
                        return DUST_DIR_NO_VALUE;
                    }
                }
                value = lower_new_value(c, expr->type, expr->span, flow->block);
                if (value == DUST_DIR_NO_VALUE) {
                    free(fields);
                    return DUST_DIR_NO_VALUE;
                }
                inst = lower_inst(c, flow->block, DUST_DIR_INST_ENUM_MAKE,
                                  expr->type, expr->span);
                if (inst == NULL) {
                    free(fields);
                    return DUST_DIR_NO_VALUE;
                }
                inst->result = value;
                inst->as.enum_make.enum_id = expr->as.enum_ctor.enum_id;
                inst->as.enum_make.variant_index =
                    expr->as.enum_ctor.variant_index;
                for (i = 0; i < expr->as.enum_ctor.payload_count; i++) {
                    if (!dust_dir_inst_add_enum_field(inst, fields[i])) {
                        free(fields);
                        (void)lower_oom(c, expr->span);
                        return DUST_DIR_NO_VALUE;
                    }
                }
                free(fields);
                c->fn->values[value].has_def = true;
                return value;
            }
        }
        case DUST_HIR_FIELD: {
            value = lower_new_value(c, expr->type, expr->span, flow->block);
            if (value == DUST_DIR_NO_VALUE) {
                return DUST_DIR_NO_VALUE;
            }
            inst = lower_inst(c, flow->block, DUST_DIR_INST_FIELD_LOAD, expr->type,
                              expr->span);
            if (inst == NULL) {
                return DUST_DIR_NO_VALUE;
            }
            inst->result = value;
            inst->as.field_load.slot = (uint32_t)expr->as.field.slot;
            inst->as.field_load.field_index = expr->as.field.field_index;
            c->fn->values[value].has_def = true;
            return value;
        }
        default:
            (void)lower_add_diag(c, expr->span,
                                 "internal lowering error: unsupported HIR expression");
            return DUST_DIR_NO_VALUE;
    }
}

static bool lower_seq(DirLower *c, LowerFlow *flow, DustHirStmt *const *items,
                      size_t count);
static bool lower_stmt(DirLower *c, LowerFlow *flow, const DustHirStmt *stmt);

static bool lower_emit_store(DirLower *c, uint32_t block, size_t slot,
                             uint32_t value, DustSemType type, DustSpan span) {
    DustDirInst *inst = lower_inst(c, block, DUST_DIR_INST_STORE, type, span);
    if (inst == NULL) {
        return false;
    }
    inst->as.store.slot = (uint32_t)slot;
    inst->as.store.value = value;
    return true;
}

static bool lower_emit_index_store(DirLower *c, uint32_t block, size_t slot,
                                   uint32_t index, uint32_t value,
                                   uint32_t array_len, DustSemType type,
                                   DustSpan span) {
    DustDirInst *inst = lower_inst(c, block, DUST_DIR_INST_INDEX_STORE, type,
                                   span);
    if (inst == NULL) {
        return false;
    }
    inst->traps = DUST_DIR_TRAP_BOUNDS;
    inst->as.index_store.slot = (uint32_t)slot;
    inst->as.index_store.index = index;
    inst->as.index_store.value = value;
    inst->as.index_store.array_len = array_len;
    return true;
}

static bool lower_emit_field_store(DirLower *c, uint32_t block, size_t slot,
                                   uint32_t field_index, uint32_t value,
                                   DustSemType type, DustSpan span) {
    DustDirInst *inst = lower_inst(c, block, DUST_DIR_INST_FIELD_STORE, type,
                                   span);
    if (inst == NULL) {
        return false;
    }
    inst->as.field_store.slot = (uint32_t)slot;
    inst->as.field_store.field_index = field_index;
    inst->as.field_store.value = value;
    return true;
}

static bool lower_push_loop(DirLower *c, uint32_t break_target,
                            uint32_t continue_target, DustSpan span) {
    DirLoopFrame *items;
    size_t index = c->loop_count;
    if (index == c->loop_cap) {
        size_t cap = c->loop_cap ? c->loop_cap * 2 : 4;
        items = (DirLoopFrame *)dust_realloc_array(c->loops, cap,
                                                   sizeof(*c->loops));
        if (items == NULL) {
            return lower_oom(c, span);
        }
        c->loops = items;
        c->loop_cap = cap;
    }
    c->loops[index].break_target = break_target;
    c->loops[index].continue_target = continue_target;
    c->loops[index].break_used = false;
    c->loop_count++;
    return true;
}

static void lower_pop_loop(DirLower *c) {
    if (c->loop_count != 0) {
        c->loop_count--;
    }
}

static bool lower_if(DirLower *c, LowerFlow *flow, const DustHirStmt *stmt) {
    uint32_t condition;
    DustDirBlock *then_block;
    DustDirBlock *else_block;
    DustDirBlock *merge_block;
    bool then_falls;
    bool else_falls;
    condition = lower_expr(c, flow, stmt->as.if_stmt.condition);
    if (condition == DUST_DIR_NO_VALUE) {
        return false;
    }
    then_block = lower_new_block(c, stmt->span);
    else_block = lower_new_block(c, stmt->span);
    merge_block = lower_new_block(c, stmt->span);
    if (then_block == NULL || else_block == NULL || merge_block == NULL) {
        return false;
    }
    dust_dir_block_set_branch(c->fn->blocks[flow->block], condition,
                              then_block->id, else_block->id, stmt->span);
    flow->reachable = true;
    flow->block = then_block->id;
    if (!lower_seq(c, flow, stmt->as.if_stmt.then_block->items,
                   stmt->as.if_stmt.then_block->count)) {
        return false;
    }
    then_falls = flow->reachable;
    lower_jump_if_open(c, flow->block, merge_block->id, stmt->span);
    flow->block = else_block->id;
    flow->reachable = true;
    if (stmt->as.if_stmt.else_branch != NULL &&
        !lower_stmt(c, flow, stmt->as.if_stmt.else_branch)) {
        return false;
    }
    else_falls = flow->reachable;
    lower_jump_if_open(c, flow->block, merge_block->id, stmt->span);
    flow->block = merge_block->id;
    flow->reachable = then_falls || else_falls;
    return true;
}

static bool lower_match(DirLower *c, LowerFlow *flow,
                        const DustHirStmt *stmt) {
    DustSemType scrutinee_type = stmt->as.match_stmt.scrutinee->type;
    bool explicit_enum = lower_enum_is_explicit(c, scrutinee_type);
    uint32_t scrutinee;
    uint32_t slot;
    DustDirBlock *merge;
    DustDirInst *store;
    DustSemType tag_type = dust_sem_type_make(DUST_STYPE_U32);
    DustSemType bool_type = dust_sem_type_make(DUST_STYPE_BOOL);
    DustSemType slot_type = explicit_enum ? scrutinee_type : tag_type;
    size_t n = stmt->as.match_stmt.arm_count;
    size_t i;
    bool any_falls = false;
    char name[48];

    for (i = 0; i < n; i++) {
        if (!explicit_enum && stmt->as.match_stmt.arms[i].binding_count != 0) {
            (void)lower_add_diag(
                c, stmt->as.match_stmt.arms[i].span,
                "internal lowering error: bindings on a unit-only enum");
            return false;
        }
    }

    scrutinee = lower_expr(c, flow, stmt->as.match_stmt.scrutinee);
    if (scrutinee == DUST_DIR_NO_VALUE) {
        return false;
    }
    (void)snprintf(name, sizeof(name), "$match%zu", c->temp_count++);
    slot = (uint32_t)c->fn->slot_count;
    if (!dust_dir_function_add_slot(c->fn, name, slot_type, false, stmt->span)) {
        return lower_oom(c, stmt->span);
    }
    store = lower_inst(c, flow->block, DUST_DIR_INST_STORE, slot_type,
                       stmt->span);
    if (store == NULL) {
        return false;
    }
    store->as.store.slot = slot;
    store->as.store.value = scrutinee;
    merge = lower_new_block(c, stmt->span);
    if (merge == NULL) {
        return false;
    }
    if (n == 0) {
        lower_jump_if_open(c, flow->block, merge->id, stmt->span);
        flow->block = merge->id;
        flow->reachable = true;
        return true;
    }
    for (i = 0; i < n; i++) {
        const DustHirMatchArm *arm = &stmt->as.match_stmt.arms[i];
        DustDirBlock *arm_block = lower_new_block(c, arm->span);
        DustDirBlock *next_test = NULL;
        if (arm_block == NULL) {
            return false;
        }
        if (i + 1 < n) {
            uint32_t loaded;
            uint32_t tag_value;
            uint32_t rhs;
            uint32_t condition;
            DustDirInst *inst;
            next_test = lower_new_block(c, stmt->span);
            if (next_test == NULL) {
                return false;
            }
            loaded = lower_value_inst(c, flow->block, DUST_DIR_INST_LOAD,
                                      slot_type, arm->span);
            if (loaded == DUST_DIR_NO_VALUE) {
                return false;
            }
            c->fn->blocks[flow->block]
                ->insts[c->fn->blocks[flow->block]->inst_count - 1]
                .as.load.slot = slot;
            if (explicit_enum) {
                tag_value = lower_value_inst(c, flow->block,
                                             DUST_DIR_INST_ENUM_TAG, tag_type,
                                             arm->span);
                if (tag_value == DUST_DIR_NO_VALUE) {
                    return false;
                }
                c->fn->blocks[flow->block]
                    ->insts[c->fn->blocks[flow->block]->inst_count - 1]
                    .as.enum_tag.operand = loaded;
            } else {
                tag_value = loaded;
            }
            rhs = lower_value_inst(c, flow->block, DUST_DIR_INST_CONST_INT,
                                   tag_type, arm->span);
            if (rhs == DUST_DIR_NO_VALUE) {
                return false;
            }
            c->fn->blocks[flow->block]
                ->insts[c->fn->blocks[flow->block]->inst_count - 1]
                .as.const_int.bits = arm->variant_index;
            condition = lower_new_value(c, bool_type, arm->span, flow->block);
            if (condition == DUST_DIR_NO_VALUE) {
                return false;
            }
            inst = lower_inst(c, flow->block, DUST_DIR_INST_BINARY, bool_type,
                              arm->span);
            if (inst == NULL) {
                return false;
            }
            inst->result = condition;
            inst->traps = DUST_DIR_TRAP_NONE;
            inst->as.binary.op = DUST_TOK_EQEQ;
            inst->as.binary.lhs = tag_value;
            inst->as.binary.rhs = rhs;
            c->fn->values[condition].has_def = true;
            dust_dir_block_set_branch(c->fn->blocks[flow->block], condition,
                                      arm_block->id, next_test->id,
                                      stmt->span);
        } else {
            lower_jump_if_open(c, flow->block, arm_block->id, stmt->span);
        }
        flow->block = arm_block->id;
        flow->reachable = true;
        if (explicit_enum && arm->binding_count != 0) {
            size_t j;
            for (j = 0; j < arm->binding_count; j++) {
                uint32_t enum_value;
                uint32_t payload_value;
                DustSemType field_type;
                if (arm->binding_slots == NULL ||
                    arm->binding_slots[j] >= c->fn->slot_count) {
                    (void)lower_add_diag(
                        c, arm->span,
                        "internal lowering error: invalid payload binding slot");
                    return false;
                }
                field_type = c->fn->slots[arm->binding_slots[j]].type;
                enum_value = lower_value_inst(c, arm_block->id, DUST_DIR_INST_LOAD,
                                              slot_type, arm->span);
                if (enum_value == DUST_DIR_NO_VALUE) {
                    return false;
                }
                c->fn->blocks[arm_block->id]
                    ->insts[c->fn->blocks[arm_block->id]->inst_count - 1]
                    .as.load.slot = slot;
                payload_value = lower_value_inst(c, arm_block->id,
                                                 DUST_DIR_INST_ENUM_PAYLOAD,
                                                 field_type, arm->span);
                if (payload_value == DUST_DIR_NO_VALUE) {
                    return false;
                }
                c->fn->blocks[arm_block->id]
                    ->insts[c->fn->blocks[arm_block->id]->inst_count - 1]
                    .as.enum_payload.operand = enum_value;
                c->fn->blocks[arm_block->id]
                    ->insts[c->fn->blocks[arm_block->id]->inst_count - 1]
                    .as.enum_payload.variant_index = arm->variant_index;
                c->fn->blocks[arm_block->id]
                    ->insts[c->fn->blocks[arm_block->id]->inst_count - 1]
                    .as.enum_payload.field_index = (uint32_t)j;
                if (!lower_emit_store(c, arm_block->id,
                                      arm->binding_slots[j], payload_value,
                                      field_type, arm->span)) {
                    return false;
                }
            }
        }
        if (!lower_seq(c, flow, arm->body->items, arm->body->count)) {
            return false;
        }
        if (flow->reachable) {
            any_falls = true;
        }
        /* Terminate the current block even when unreachable so that nested
         * matches/ifs cannot leave an unterminated inner merge block. */
        lower_jump_if_open(c, flow->block, merge->id, stmt->span);
        if (next_test != NULL) {
            flow->block = next_test->id;
            flow->reachable = true;
        }
    }
    flow->block = merge->id;
    flow->reachable = any_falls;
    return true;
}

static bool lower_while(DirLower *c, LowerFlow *flow, const DustHirStmt *stmt) {
    DustDirBlock *body_block;
    DustDirBlock *exit_block;
    DustDirBlock *cond_block;
    uint32_t condition;
    cond_block = lower_new_block(c, stmt->span);
    body_block = lower_new_block(c, stmt->span);
    exit_block = lower_new_block(c, stmt->span);
    if (cond_block == NULL || body_block == NULL || exit_block == NULL) {
        return false;
    }
    lower_jump_if_open(c, flow->block, cond_block->id, stmt->span);
    flow->block = cond_block->id;
    flow->reachable = true;
    condition = lower_expr(c, flow, stmt->as.while_stmt.condition);
    if (condition == DUST_DIR_NO_VALUE) {
        return false;
    }
    dust_dir_block_set_branch(c->fn->blocks[flow->block], condition,
                              body_block->id, exit_block->id, stmt->span);
    if (!lower_push_loop(c, exit_block->id, cond_block->id, stmt->span)) {
        return false;
    }
    flow->block = body_block->id;
    flow->reachable = true;
    if (!lower_seq(c, flow, stmt->as.while_stmt.body->items,
                   stmt->as.while_stmt.body->count)) {
        lower_pop_loop(c);
        return false;
    }
    lower_jump_if_open(c, flow->block, cond_block->id, stmt->span);
    lower_pop_loop(c);
    flow->block = exit_block->id;
    flow->reachable = true;
    return true;
}

static bool lower_loop(DirLower *c, LowerFlow *flow, const DustHirStmt *stmt) {
    DustDirBlock *body_block;
    DustDirBlock *exit_block;
    bool break_used;
    body_block = lower_new_block(c, stmt->span);
    exit_block = lower_new_block(c, stmt->span);
    if (body_block == NULL || exit_block == NULL) {
        return false;
    }
    lower_jump_if_open(c, flow->block, body_block->id, stmt->span);
    if (!lower_push_loop(c, exit_block->id, body_block->id, stmt->span)) {
        return false;
    }
    flow->block = body_block->id;
    flow->reachable = true;
    if (!lower_seq(c, flow, stmt->as.loop_stmt.body->items,
                   stmt->as.loop_stmt.body->count)) {
        lower_pop_loop(c);
        return false;
    }
    lower_jump_if_open(c, flow->block, body_block->id, stmt->span);
    break_used = c->loops[c->loop_count - 1].break_used;
    lower_pop_loop(c);
    flow->block = exit_block->id;
    flow->reachable = break_used;
    return true;
}

static bool lower_stmt(DirLower *c, LowerFlow *flow, const DustHirStmt *stmt) {
    if (stmt == NULL || !flow->reachable) {
        return true;
    }
    switch (stmt->kind) {
        case DUST_HIR_STMT_LET:
        case DUST_HIR_STMT_VAR: {
            uint32_t value;
            size_t slot = stmt->as.binding.slot;
            DustSemType type;
            if (slot >= c->fn->slot_count) {
                return lower_add_diag(c, stmt->span,
                                      "internal lowering error: binding slot out of range");
            }
            type = c->fn->slots[slot].type;
            if (stmt->as.binding.init == NULL) {
                return true;
            }
            value = lower_expr(c, flow, stmt->as.binding.init);
            if (value == DUST_DIR_NO_VALUE) {
                return false;
            }
            return lower_emit_store(c, flow->block, slot, value, type,
                                    stmt->span);
        }
        case DUST_HIR_STMT_ASSIGN: {
            size_t slot = stmt->as.assign.slot;
            DustTokenKind op = stmt->as.assign.op;
            DustSemType slot_type;
            uint32_t value;
            if (slot >= c->fn->slot_count) {
                return lower_add_diag(c, stmt->span,
                                      "internal lowering error: assignment slot out of range");
            }
            slot_type = c->fn->slots[slot].type;
            if (stmt->as.assign.is_field) {
                uint32_t rhs = lower_expr(c, flow, stmt->as.assign.value);
                DustSemType field_type;
                const DustHirStruct *st;
                if (rhs == DUST_DIR_NO_VALUE) {
                    return false;
                }
                if (op != DUST_TOK_EQ) {
                    return lower_add_diag(c, stmt->span,
                                          "internal lowering error: compound field assignment");
                }
                st = dust_dir_find_struct(c->program, slot_type.struct_id);
                if (st == NULL ||
                    stmt->as.assign.field_index >= st->field_count) {
                    return lower_add_diag(c, stmt->span,
                                          "internal lowering error: invalid struct field");
                }
                field_type = st->fields[stmt->as.assign.field_index].type;
                return lower_emit_field_store(
                    c, flow->block, slot, stmt->as.assign.field_index, rhs,
                    field_type, stmt->span);
            }
            if (!stmt->as.assign.is_index) {
                uint32_t rhs = lower_expr(c, flow, stmt->as.assign.value);
                if (rhs == DUST_DIR_NO_VALUE) {
                    return false;
                }
                if (op == DUST_TOK_EQ) {
                    return lower_emit_store(c, flow->block, slot, rhs, slot_type,
                                            stmt->span);
                }
                {
                    DustTokenKind binop = lower_compound_op(op);
                    uint32_t current;
                    DustDirInst *inst;
                    if (binop == DUST_TOK_EOF) {
                        return lower_add_diag(c, stmt->span,
                                              "internal lowering error: unsupported assignment operator");
                    }
                    current = lower_value_inst(c, flow->block, DUST_DIR_INST_LOAD,
                                               slot_type, stmt->span);
                    if (current == DUST_DIR_NO_VALUE) {
                        return false;
                    }
                    inst = &c->fn->blocks[flow->block]
                                ->insts[c->fn->blocks[flow->block]->inst_count - 1];
                    inst->as.load.slot = (uint32_t)slot;
                    value = lower_new_value(c, slot_type, stmt->span,
                                            flow->block);
                    if (value == DUST_DIR_NO_VALUE) {
                        return false;
                    }
                    inst = lower_inst(c, flow->block, DUST_DIR_INST_BINARY,
                                      slot_type, stmt->span);
                    if (inst == NULL) {
                        return false;
                    }
                    inst->result = value;
                    inst->traps = lower_binary_traps(slot_type, binop);
                    inst->as.binary.op = binop;
                    inst->as.binary.lhs = current;
                    inst->as.binary.rhs = rhs;
                    c->fn->values[value].has_def = true;
                    return lower_emit_store(c, flow->block, slot, value,
                                            slot_type, stmt->span);
                }
            } else {
                uint32_t index = lower_expr(c, flow,
                                            stmt->as.assign.index);
                uint32_t rhs;
                DustSemType elem_type;
                uint32_t array_len;
                if (index == DUST_DIR_NO_VALUE) {
                    return false;
                }
                if (!dust_sem_type_is_array(slot_type)) {
                    return lower_add_diag(c, stmt->span,
                                          "internal lowering error: indexed assignment to non-array slot");
                }
                elem_type = dust_sem_type_array_elem(slot_type);
                array_len = slot_type.array_len;
                rhs = lower_expr(c, flow, stmt->as.assign.value);
                if (rhs == DUST_DIR_NO_VALUE) {
                    return false;
                }
                if (op == DUST_TOK_EQ) {
                    return lower_emit_index_store(c, flow->block, slot, index,
                                                  rhs, array_len, elem_type,
                                                  stmt->span);
                }
                {
                    DustTokenKind binop = lower_compound_op(op);
                    uint32_t current;
                    DustDirInst *inst;
                    if (binop == DUST_TOK_EOF) {
                        return lower_add_diag(c, stmt->span,
                                              "internal lowering error: unsupported indexed assignment operator");
                    }
                    current = lower_new_value(c, elem_type, stmt->span,
                                              flow->block);
                    if (current == DUST_DIR_NO_VALUE) {
                        return false;
                    }
                    inst = lower_inst(c, flow->block, DUST_DIR_INST_INDEX_LOAD,
                                      elem_type, stmt->span);
                    if (inst == NULL) {
                        return false;
                    }
                    inst->result = current;
                    inst->traps = DUST_DIR_TRAP_BOUNDS;
                    inst->as.index_load.slot = (uint32_t)slot;
                    inst->as.index_load.index = index;
                    inst->as.index_load.array_len = array_len;
                    c->fn->values[current].has_def = true;
                    value = lower_new_value(c, elem_type, stmt->span,
                                            flow->block);
                    if (value == DUST_DIR_NO_VALUE) {
                        return false;
                    }
                    inst = lower_inst(c, flow->block, DUST_DIR_INST_BINARY,
                                      elem_type, stmt->span);
                    if (inst == NULL) {
                        return false;
                    }
                    inst->result = value;
                    inst->traps = lower_binary_traps(elem_type, binop);
                    inst->as.binary.op = binop;
                    inst->as.binary.lhs = current;
                    inst->as.binary.rhs = rhs;
                    c->fn->values[value].has_def = true;
                    return lower_emit_index_store(c, flow->block, slot, index,
                                                  value, array_len, elem_type,
                                                  stmt->span);
                }
            }
        }
        case DUST_HIR_STMT_RETURN: {
            uint32_t value = DUST_DIR_NO_VALUE;
            if (stmt->as.ret.value != NULL) {
                value = lower_expr(c, flow, stmt->as.ret.value);
                if (value == DUST_DIR_NO_VALUE) {
                    return false;
                }
            }
            dust_dir_block_set_return(c->fn->blocks[flow->block], value,
                                      stmt->span);
            flow->reachable = false;
            return true;
        }
        case DUST_HIR_STMT_EXPR:
            return lower_expr(c, flow, stmt->as.expr.value) !=
                   DUST_DIR_NO_VALUE;
        case DUST_HIR_STMT_IF:
            return lower_if(c, flow, stmt);
        case DUST_HIR_STMT_MATCH:
            return lower_match(c, flow, stmt);
        case DUST_HIR_STMT_WHILE:
            return lower_while(c, flow, stmt);
        case DUST_HIR_STMT_LOOP:
            return lower_loop(c, flow, stmt);
        case DUST_HIR_STMT_BLOCK:
            return lower_seq(c, flow, stmt->as.block_stmt.block->items,
                             stmt->as.block_stmt.block->count);
        case DUST_HIR_STMT_BREAK:
        case DUST_HIR_STMT_CONTINUE: {
            DirLoopFrame *frame;
            if (c->loop_count == 0) {
                return lower_add_diag(c, stmt->span,
                                      "internal lowering error: loop control outside loop");
            }
            frame = &c->loops[c->loop_count - 1];
            dust_dir_block_set_jump(
                c->fn->blocks[flow->block],
                stmt->kind == DUST_HIR_STMT_BREAK ? frame->break_target
                                                  : frame->continue_target,
                stmt->span);
            if (stmt->kind == DUST_HIR_STMT_BREAK) {
                frame->break_used = true;
            }
            flow->reachable = false;
            return true;
        }
        default:
            return lower_add_diag(c, stmt->span,
                                  "internal lowering error: unsupported HIR statement");
    }
}

static bool lower_seq(DirLower *c, LowerFlow *flow, DustHirStmt *const *items,
                      size_t count) {
    size_t i;
    for (i = 0; i < count; i++) {
        if (!flow->reachable) {
            break;
        }
        if (!lower_stmt(c, flow, items[i])) {
            return false;
        }
        if (lower_block_terminated(c, flow->block)) {
            flow->reachable = false;
        }
    }
    return true;
}

static bool lower_function(DirLower *c, const DustHirFunction *hir_fn,
                           DustDirFunction **out_fn) {
    DustDirFunction *fn;
    DustDirBlock *entry;
    LowerFlow flow;
    size_t i;
    *out_fn = NULL;
    fn = dust_dir_function_new(hir_fn->name,
                               lower_compat_type(c, hir_fn->return_type), hir_fn->span);
    if (fn == NULL) {
        return lower_oom(c, hir_fn->span);
    }
    c->hir_fn = hir_fn;
    c->fn = fn;
    c->loop_count = 0;
    for (i = 0; i < hir_fn->local_count; i++) {
        const DustHirLocal *local = &hir_fn->locals[i];
        if (!dust_dir_function_add_slot(fn, local->name,
                                        lower_compat_type(c, local->type),
                                        local->is_mutable, local->span)) {
            dust_dir_function_free(fn);
            return lower_oom(c, hir_fn->span);
        }
    }
    fn->is_export = hir_fn->is_export;
    if (hir_fn->is_extern) {
        fn->is_extern = true;
        fn->param_count = hir_fn->param_count;
        *out_fn = fn;
        return true;
    }
    entry = dust_dir_function_add_block(fn, hir_fn->span, NULL);
    if (entry == NULL) {
        dust_dir_function_free(fn);
        return lower_oom(c, hir_fn->span);
    }
    for (i = 0; i < hir_fn->param_count; i++) {
        uint32_t param_value;
        DustDirInst *store;
        if (i >= fn->slot_count) {
            dust_dir_function_free(fn);
            return lower_add_diag(c, hir_fn->span,
                                  "internal lowering error: parameter has no slot");
        }
        param_value = dust_dir_function_add_param(
            fn, fn->slots[i].type, hir_fn->locals[i].span);
        if (param_value == DUST_DIR_NO_VALUE) {
            dust_dir_function_free(fn);
            return lower_oom(c, hir_fn->span);
        }
        store = dust_dir_block_add_inst(entry, DUST_DIR_INST_STORE,
                                        fn->slots[i].type,
                                        hir_fn->locals[i].span, NULL);
        if (store == NULL) {
            dust_dir_function_free(fn);
            return lower_oom(c, hir_fn->span);
        }
        store->as.store.slot = (uint32_t)i;
        store->as.store.value = param_value;
    }
    flow.block = entry->id;
    flow.reachable = true;
    if (!lower_seq(c, &flow, hir_fn->body, hir_fn->body_count)) {
        dust_dir_function_free(fn);
        return false;
    }
    if (flow.reachable) {
        if (c->fn->return_type.kind == DUST_STYPE_UNIT) {
            dust_dir_block_set_return(c->fn->blocks[flow.block],
                                      DUST_DIR_NO_VALUE, hir_fn->span);
        } else {
            dust_dir_function_free(fn);
            return lower_add_diag(
                c, hir_fn->span,
                "internal lowering error: reachable end of non-unit function '%s'",
                hir_fn->name);
        }
    } else if (flow.block != DUST_DIR_NO_BLOCK &&
               c->fn->blocks[flow.block]->term_kind == DUST_DIR_TERM_NONE) {
        dust_dir_block_set_unreachable(c->fn->blocks[flow.block], hir_fn->span);
    }
    *out_fn = fn;
    return true;
}

DustDirProgram *dust_dir_lower_program(const DustHirProgram *hir,
                                       DustDiagnostics *diags) {
    DustDirProgram *program;
    DirLower lower;
    size_t i;
    if (hir == NULL || diags == NULL) {
        return NULL;
    }
    program = dust_dir_program_new();
    if (program == NULL) {
        (void)dust_diag_addf(diags, DUST_SEV_ERROR, DUST_E_DIR_LOWER,
                             (DustSpan){ 0, 0, 0 },
                             "out of memory while creating DIR program");
        return NULL;
    }
    memset(&lower, 0, sizeof(lower));
    lower.hir = hir;
    lower.program = program;
    lower.diags = diags;
    if (hir->struct_count != 0) {
        program->structs = dust_alloc_array(hir->struct_count,
                                            sizeof(*program->structs));
        if (program->structs == NULL) {
            free(lower.loops);
            dust_dir_program_free(program);
            (void)dust_diag_addf(diags, DUST_SEV_ERROR, DUST_E_DIR_LOWER,
                                 (DustSpan){ 0, 0, 0 },
                                 "out of memory while copying struct table");
            return NULL;
        }
        memset(program->structs, 0,
               hir->struct_count * sizeof(*program->structs));
        program->struct_count = hir->struct_count;
        program->struct_cap = hir->struct_count;
        for (i = 0; i < hir->struct_count; i++) {
            const DustHirStruct *src = &hir->structs[i];
            DustHirStruct *dst = &program->structs[i];
            size_t j;
            memset(dst, 0, sizeof(*dst));
            dst->name = dust_strndup(src->name, strlen(src->name));
            if (dst->name == NULL) {
                free(lower.loops);
                dust_dir_program_free(program);
                (void)dust_diag_addf(diags, DUST_SEV_ERROR, DUST_E_DIR_LOWER,
                                     (DustSpan){ 0, 0, 0 },
                                     "out of memory while copying struct table");
                return NULL;
            }
            for (j = 0; j < src->field_count; j++) {
                if (!dust_hir_struct_add_field(dst, src->fields[j].name,
                                               src->fields[j].type)) {
                    free(lower.loops);
                    dust_dir_program_free(program);
                    (void)dust_diag_addf(diags, DUST_SEV_ERROR,
                                         DUST_E_DIR_LOWER,
                                         (DustSpan){ 0, 0, 0 },
                                         "out of memory while copying struct fields");
                    return NULL;
                }
            }
        }
    }
    if (hir->enum_count != 0) {
        program->enums = dust_alloc_array(hir->enum_count,
                                          sizeof(*program->enums));
        if (program->enums == NULL) {
            free(lower.loops);
            dust_dir_program_free(program);
            (void)dust_diag_addf(diags, DUST_SEV_ERROR, DUST_E_DIR_LOWER,
                                 (DustSpan){ 0, 0, 0 },
                                 "out of memory while copying enum table");
            return NULL;
        }
        memset(program->enums, 0,
               hir->enum_count * sizeof(*program->enums));
        program->enum_count = hir->enum_count;
        program->enum_cap = hir->enum_count;
        for (i = 0; i < hir->enum_count; i++) {
            const DustHirEnum *src = &hir->enums[i];
            DustHirEnum *dst = &program->enums[i];
            size_t j;
            memset(dst, 0, sizeof(*dst));
            dst->name = dust_strndup(src->name, strlen(src->name));
            if (dst->name == NULL) {
                free(lower.loops);
                dust_dir_program_free(program);
                (void)dust_diag_addf(diags, DUST_SEV_ERROR, DUST_E_DIR_LOWER,
                                     (DustSpan){ 0, 0, 0 },
                                     "out of memory while copying enum table");
                return NULL;
            }
            for (j = 0; j < src->variant_count; j++) {
                const DustHirEnumVariant *src_variant = &src->variants[j];
                DustHirEnumVariant *dst_variant;
                size_t k;
                if (!dust_hir_enum_add_variant(dst, src_variant->name)) {
                    free(lower.loops);
                    dust_dir_program_free(program);
                    (void)dust_diag_addf(diags, DUST_SEV_ERROR,
                                         DUST_E_DIR_LOWER,
                                         (DustSpan){ 0, 0, 0 },
                                         "out of memory while copying enum variants");
                    return NULL;
                }
                dst_variant = &dst->variants[dst->variant_count - 1];
                for (k = 0; k < src_variant->payload_count; k++) {
                    if (!dust_hir_enum_variant_add_payload(
                            dst_variant, src_variant->payload[k])) {
                        free(lower.loops);
                        dust_dir_program_free(program);
                        (void)dust_diag_addf(diags, DUST_SEV_ERROR,
                                             DUST_E_DIR_LOWER,
                                             (DustSpan){ 0, 0, 0 },
                                             "out of memory while copying enum payloads");
                        return NULL;
                    }
                }
            }
        }
    }
    for (i = 0; i < hir->count; i++) {
        DustDirFunction *fn = NULL;
        if (!lower_function(&lower, hir->functions[i], &fn)) {
            free(lower.loops);
            dust_dir_program_free(program);
            return NULL;
        }
        if (!dust_dir_program_add_function(program, fn)) {
            dust_dir_function_free(fn);
            free(lower.loops);
            dust_dir_program_free(program);
            (void)dust_diag_addf(diags, DUST_SEV_ERROR, DUST_E_DIR_LOWER,
                                 hir->functions[i]->span,
                                 "out of memory while appending DIR function");
            return NULL;
        }
    }
    free(lower.loops);
    return program;
}

/* ------------------------------------------------------------------------- */
/* DIR verifier                                                              */
/* ------------------------------------------------------------------------- */

typedef struct DirVerify {
    const DustDirProgram *program;
    DustDiagnostics *diags;
} DirVerify;

static bool verify_error(DirVerify *v, DustSpan span, const char *fmt, ...) {
    va_list args;
    va_start(args, fmt);
    (void)dust_diag_vaddf(v->diags, DUST_SEV_ERROR, DUST_E_DIR_VERIFY, span,
                          fmt, args);
    va_end(args);
    return false;
}

static bool dir_type_valid(DustSemType type) {
    switch (type.kind) {
        case DUST_STYPE_ERROR:
            return false;
        case DUST_STYPE_UNIT:
        case DUST_STYPE_BOOL:
        case DUST_STYPE_I8:
        case DUST_STYPE_I16:
        case DUST_STYPE_I32:
        case DUST_STYPE_I64:
        case DUST_STYPE_U8:
        case DUST_STYPE_U16:
        case DUST_STYPE_U32:
        case DUST_STYPE_U64:
        case DUST_STYPE_ISIZE:
        case DUST_STYPE_USIZE:
        case DUST_STYPE_STR:
        case DUST_STYPE_BUF:
        case DUST_STYPE_HANDLE:
        case DUST_STYPE_CAP_FS:
        case DUST_STYPE_CAP_ARGS:
            return true;
        case DUST_STYPE_STRUCT:
            return true;
        case DUST_STYPE_ENUM:
            return true;
        case DUST_STYPE_ARRAY:
            if (type.array_len == 0) {
                return false;
            }
            switch (type.elem_kind) {
                case DUST_STYPE_ERROR:
                case DUST_STYPE_UNIT:
                case DUST_STYPE_ARRAY:
                case DUST_STYPE_SLICE:
                    return false;
                default:
                    return true;
            }
        case DUST_STYPE_SLICE:
            switch (type.elem_kind) {
                case DUST_STYPE_ERROR:
                case DUST_STYPE_UNIT:
                case DUST_STYPE_ARRAY:
                case DUST_STYPE_SLICE:
                    return false;
                default:
                    return true;
            }
        default:
            return false;
    }
}

static bool dir_type_valid_program(const DustDirProgram *program,
                                   DustSemType type) {
    if (!dir_type_valid(type)) {
        return false;
    }
    if (type.kind == DUST_STYPE_ENUM) {
        return program != NULL && program->enums != NULL &&
               type.enum_id < program->enum_count;
    }
    return true;
}

static bool dir_inst_has_result(DustDirInstKind kind) {
    return kind != DUST_DIR_INST_STORE && kind != DUST_DIR_INST_INDEX_STORE &&
           kind != DUST_DIR_INST_FIELD_STORE;
}

static unsigned dir_popcount(uint32_t bits) {
    unsigned count = 0;
    while (bits != 0) {
        count += (unsigned)(bits & 1u);
        bits >>= 1;
    }
    return count;
}

static bool dir_traps_known(uint32_t traps) {
    return (traps & ~DUST_DIR_TRAP_KNOWN) == 0;
}

static bool dir_verify_value_ref(DirVerify *v, const DustDirFunction *fn,
                                 const bool *available, uint32_t value,
                                 DustSpan span, const char *what) {
    if (value == DUST_DIR_NO_VALUE || value >= fn->value_count) {
        return verify_error(v, span, "%s references invalid value v%u", what,
                            value);
    }
    if (!available[value]) {
        return verify_error(v, span,
                            "%s uses v%u before it is defined in this block",
                            what, value);
    }
    return true;
}

static bool dir_verify_slot(DirVerify *v, const DustDirFunction *fn,
                            uint32_t slot, DustSpan span) {
    if (slot >= fn->slot_count) {
        return verify_error(v, span, "instruction references invalid slot s%u",
                            slot);
    }
    return true;
}

static bool dir_verify_result(DirVerify *v, const DustDirFunction *fn,
                              const DustDirBlock *block,
                              const DustDirInst *inst, bool *available,
                              unsigned char *defs) {
    if (!dir_inst_has_result(inst->kind)) {
        if (inst->result != DUST_DIR_NO_VALUE) {
            return verify_error(v, inst->span,
                                "non-producing instruction defines v%u",
                                inst->result);
        }
        return true;
    }
    if (inst->result == DUST_DIR_NO_VALUE || inst->result >= fn->value_count) {
        return verify_error(v, inst->span,
                            "instruction has invalid or missing result value");
    }
    if (defs[inst->result] != 0) {
        return verify_error(v, inst->span,
                            "value v%u is defined more than once", inst->result);
    }
    if (fn->values[inst->result].is_param) {
        return verify_error(v, inst->span,
                            "instruction redefines parameter value v%u",
                            inst->result);
    }
    if (fn->values[inst->result].block != block->id) {
        return verify_error(v, inst->span,
                            "value v%u attributed to block b%u, defined in b%u",
                            inst->result, fn->values[inst->result].block,
                            block->id);
    }
    if (!dust_sem_type_equal(fn->values[inst->result].type, inst->type)) {
        return verify_error(v, inst->span,
                            "result v%u has type %s but instruction type is %s",
                            inst->result,
                            dust_sem_type_name(fn->values[inst->result].type),
                            dust_sem_type_name(inst->type));
    }
    defs[inst->result]++;
    available[inst->result] = true;
    return true;
}

static bool dir_verify_inst(DirVerify *v, const DustDirFunction *fn,
                            const DustDirBlock *block, const DustDirInst *inst,
                            bool *available, unsigned char *defs) {
    if (!dir_type_valid_program(v->program, inst->type)) {
        return verify_error(v, inst->span, "instruction has invalid type %s",
                            dust_sem_type_name(inst->type));
    }
    if (!dir_traps_known(inst->traps)) {
        return verify_error(v, inst->span,
                            "instruction has unknown trap bits 0x%x",
                            inst->traps);
    }
    switch (inst->kind) {
        case DUST_DIR_INST_CONST_INT:
            if (!dust_sem_type_is_integer(inst->type)) {
                return verify_error(v, inst->span,
                                    "integer constant has non-integer type %s",
                                    dust_sem_type_name(inst->type));
            }
            if (inst->traps != 0) {
                return verify_error(v, inst->span,
                                    "constant must not carry traps");
            }
            break;
        case DUST_DIR_INST_CONST_BOOL:
            if (inst->type.kind != DUST_STYPE_BOOL) {
                return verify_error(v, inst->span,
                                    "bool constant has type %s",
                                    dust_sem_type_name(inst->type));
            }
            if (inst->traps != 0) {
                return verify_error(v, inst->span,
                                    "constant must not carry traps");
            }
            break;
        case DUST_DIR_INST_CONST_STR:
            if (inst->type.kind != DUST_STYPE_STR) {
                return verify_error(v, inst->span,
                                    "string constant has type %s",
                                    dust_sem_type_name(inst->type));
            }
            if (inst->as.const_str.len != 0 &&
                inst->as.const_str.bytes == NULL) {
                return verify_error(v, inst->span,
                                    "string constant has no byte storage");
            }
            if (inst->traps != 0) {
                return verify_error(v, inst->span,
                                    "constant must not carry traps");
            }
            break;
        case DUST_DIR_INST_LOAD:
            if (!dir_verify_slot(v, fn, inst->as.load.slot, inst->span)) {
                return false;
            }
            if (!dust_sem_type_equal(inst->type,
                                     fn->slots[inst->as.load.slot].type)) {
                return verify_error(v, inst->span,
                                    "load type %s does not match slot s%u type %s",
                                    dust_sem_type_name(inst->type),
                                    inst->as.load.slot,
                                    dust_sem_type_name(
                                        fn->slots[inst->as.load.slot].type));
            }
            if (inst->traps != 0) {
                return verify_error(v, inst->span, "load must not carry traps");
            }
            break;
        case DUST_DIR_INST_STORE:
            if (!dir_verify_slot(v, fn, inst->as.store.slot, inst->span)) {
                return false;
            }
            if (!dir_verify_value_ref(v, fn, available, inst->as.store.value,
                                      inst->span, "store")) {
                return false;
            }
            if (!dust_sem_type_equal(
                    fn->values[inst->as.store.value].type,
                    fn->slots[inst->as.store.slot].type)) {
                return verify_error(v, inst->span,
                                    "store value type %s does not match slot s%u type %s",
                                    dust_sem_type_name(
                                        fn->values[inst->as.store.value].type),
                                    inst->as.store.slot,
                                    dust_sem_type_name(
                                        fn->slots[inst->as.store.slot].type));
            }
            if (inst->traps != 0) {
                return verify_error(v, inst->span, "store must not carry traps");
            }
            break;
        case DUST_DIR_INST_UNARY: {
            DustSemType operand_type;
            if (!dir_verify_value_ref(v, fn, available, inst->as.unary.operand,
                                      inst->span, "unary operand")) {
                return false;
            }
            operand_type = fn->values[inst->as.unary.operand].type;
            switch (inst->as.unary.op) {
                case DUST_TOK_BANG:
                    if (operand_type.kind != DUST_STYPE_BOOL ||
                        inst->type.kind != DUST_STYPE_BOOL) {
                        return verify_error(v, inst->span,
                                            "logical not requires bool values");
                    }
                    if (inst->traps != 0) {
                        return verify_error(v, inst->span,
                                            "logical not must not trap");
                    }
                    break;
                case DUST_TOK_MINUS:
                    if (!dust_sem_type_is_integer(operand_type) ||
                        !dust_sem_type_is_signed(operand_type) ||
                        !dust_sem_type_equal(operand_type, inst->type)) {
                        return verify_error(v, inst->span,
                                            "unary minus requires matching signed integer types");
                    }
                    if (inst->traps !=
                        lower_unary_traps(operand_type, inst->as.unary.op)) {
                        return verify_error(v, inst->span,
                                            "unary minus trap mask mismatch");
                    }
                    break;
                case DUST_TOK_TILDE:
                    if (!dust_sem_type_is_integer(operand_type) ||
                        !dust_sem_type_equal(operand_type, inst->type)) {
                        return verify_error(v, inst->span,
                                            "bitwise not requires matching integer types");
                    }
                    if (inst->traps != 0) {
                        return verify_error(v, inst->span,
                                            "bitwise not must not trap");
                    }
                    break;
                default:
                    return verify_error(v, inst->span,
                                        "unsupported unary operator");
            }
            break;
        }
        case DUST_DIR_INST_BINARY: {
            DustSemType lhs_type;
            DustSemType rhs_type;
            DustSemType expected;
            uint32_t expected_traps = DUST_DIR_TRAP_NONE;
            bool arithmetic = false;
            bool bitwise = false;
            bool compare = false;
            bool logical = false;
            if (!dir_verify_value_ref(v, fn, available, inst->as.binary.lhs,
                                      inst->span, "binary lhs") ||
                !dir_verify_value_ref(v, fn, available, inst->as.binary.rhs,
                                      inst->span, "binary rhs")) {
                return false;
            }
            lhs_type = fn->values[inst->as.binary.lhs].type;
            rhs_type = fn->values[inst->as.binary.rhs].type;
            if (!dust_sem_type_equal(lhs_type, rhs_type)) {
                return verify_error(v, inst->span,
                                    "binary operand types differ: %s vs %s",
                                    dust_sem_type_name(lhs_type),
                                    dust_sem_type_name(rhs_type));
            }
            switch (inst->as.binary.op) {
                case DUST_TOK_PLUS:
                case DUST_TOK_MINUS:
                case DUST_TOK_STAR:
                case DUST_TOK_SLASH:
                case DUST_TOK_PERCENT:
                case DUST_TOK_SHL:
                case DUST_TOK_SHR:
                    arithmetic = true;
                    expected = lhs_type;
                    expected_traps =
                        lower_binary_traps(lhs_type, inst->as.binary.op);
                    break;
                case DUST_TOK_AMP:
                case DUST_TOK_PIPE:
                case DUST_TOK_CARET:
                    bitwise = true;
                    expected = lhs_type;
                    break;
                case DUST_TOK_EQEQ:
                case DUST_TOK_NE:
                case DUST_TOK_LT:
                case DUST_TOK_LE:
                case DUST_TOK_GT:
                case DUST_TOK_GE:
                    compare = true;
                    expected = dust_sem_type_make(DUST_STYPE_BOOL);
                    break;
                case DUST_TOK_ANDAND:
                case DUST_TOK_OROR:
                    logical = true;
                    expected = dust_sem_type_make(DUST_STYPE_BOOL);
                    break;
                default:
                    return verify_error(v, inst->span,
                                        "unsupported binary operator");
            }
            if (arithmetic || bitwise) {
                if (!dust_sem_type_is_integer(lhs_type)) {
                    return verify_error(v, inst->span,
                                        "arithmetic/bitwise operands must be integers");
                }
            } else if (compare) {
                if (!dust_sem_type_is_integer(lhs_type) &&
                    lhs_type.kind != DUST_STYPE_BOOL) {
                    return verify_error(v, inst->span,
                                        "comparison operands must be integers or bool");
                }
            } else if (logical) {
                if (lhs_type.kind != DUST_STYPE_BOOL) {
                    return verify_error(v, inst->span,
                                        "logical operands must be bool");
                }
            }
            if (!dust_sem_type_equal(inst->type, expected)) {
                return verify_error(v, inst->span,
                                    "binary result type %s does not match expected %s",
                                    dust_sem_type_name(inst->type),
                                    dust_sem_type_name(expected));
            }
            if (inst->traps != expected_traps) {
                return verify_error(v, inst->span,
                                    "binary trap mask 0x%x does not match expected 0x%x",
                                    inst->traps, expected_traps);
            }
            break;
        }
        case DUST_DIR_INST_CALL: {
            size_t i;
            if (inst->as.call.is_builtin) {
                size_t arity = 0;
                DustSemTypeKind want0 = DUST_STYPE_ERROR;
                DustSemTypeKind want1 = DUST_STYPE_ERROR;
                DustSemTypeKind want2 = DUST_STYPE_ERROR;
                DustSemTypeKind result = DUST_STYPE_UNIT;
                if (inst->as.call.builtin == DUST_BUILTIN_NONE) {
                    return verify_error(v, inst->span,
                                        "builtin call has no builtin id");
                }
                if (inst->as.call.function != DUST_DIR_NO_FUNCTION) {
                    return verify_error(v, inst->span,
                                        "builtin call must not name a function");
                }
                switch (inst->as.call.builtin) {
                    case DUST_BUILTIN_PRINT_I32:
                        arity = 1; want0 = DUST_STYPE_I32; result = DUST_STYPE_UNIT;
                        break;
                    case DUST_BUILTIN_PRINT_U32:
                        arity = 1; want0 = DUST_STYPE_U32; result = DUST_STYPE_UNIT;
                        break;
                    case DUST_BUILTIN_PRINT_BOOL:
                        arity = 1; want0 = DUST_STYPE_BOOL; result = DUST_STYPE_UNIT;
                        break;
                    case DUST_BUILTIN_PRINT_STR:
                        arity = 1; want0 = DUST_STYPE_STR; result = DUST_STYPE_UNIT;
                        break;
                    case DUST_BUILTIN_BUF_NEW:
                        arity = 0; result = DUST_STYPE_BUF;
                        break;
                    case DUST_BUILTIN_BUF_PUSH:
                        arity = 2; want0 = DUST_STYPE_BUF; want1 = DUST_STYPE_U8;
                        result = DUST_STYPE_BUF;
                        break;
                    case DUST_BUILTIN_BUF_LEN:
                        arity = 1; want0 = DUST_STYPE_BUF; result = DUST_STYPE_USIZE;
                        break;
                    case DUST_BUILTIN_BUF_GET:
                        arity = 2; want0 = DUST_STYPE_BUF; want1 = DUST_STYPE_USIZE;
                        result = DUST_STYPE_U8;
                        break;
                    case DUST_BUILTIN_BUF_SET:
                        arity = 3; want0 = DUST_STYPE_BUF; want1 = DUST_STYPE_USIZE;
                        want2 = DUST_STYPE_U8; result = DUST_STYPE_BUF;
                        break;
                    case DUST_BUILTIN_BUF_FREE:
                        arity = 1; want0 = DUST_STYPE_BUF; result = DUST_STYPE_UNIT;
                        break;
                    case DUST_BUILTIN_BUF_AS_STR:
                        arity = 1; want0 = DUST_STYPE_BUF; result = DUST_STYPE_STR;
                        break;
                    case DUST_BUILTIN_BUF_IS_ERR:
                        arity = 1; want0 = DUST_STYPE_BUF; result = DUST_STYPE_BOOL;
                        break;
                    case DUST_BUILTIN_CAP_FS:
                        arity = 0; result = DUST_STYPE_CAP_FS;
                        break;
                    case DUST_BUILTIN_CAP_ARGS:
                        arity = 0; result = DUST_STYPE_CAP_ARGS;
                        break;
                    case DUST_BUILTIN_FS_READ_PRINT:
                        arity = 2; want0 = DUST_STYPE_CAP_FS;
                        want1 = DUST_STYPE_STR; result = DUST_STYPE_I32;
                        break;
                    case DUST_BUILTIN_FS_READ:
                        arity = 2; want0 = DUST_STYPE_CAP_FS;
                        want1 = DUST_STYPE_STR; result = DUST_STYPE_BUF;
                        break;
                    case DUST_BUILTIN_FS_WRITE:
                        arity = 3; want0 = DUST_STYPE_CAP_FS;
                        want1 = DUST_STYPE_STR; want2 = DUST_STYPE_STR;
                        result = DUST_STYPE_I32;
                        break;
                    case DUST_BUILTIN_ARGS_COUNT:
                        arity = 1; want0 = DUST_STYPE_CAP_ARGS;
                        result = DUST_STYPE_I32;
                        break;
                    case DUST_BUILTIN_ARGS_STR:
                        arity = 2; want0 = DUST_STYPE_CAP_ARGS;
                        want1 = DUST_STYPE_I32; result = DUST_STYPE_STR;
                        break;
                    case DUST_BUILTIN_HANDLE_NEW:
                        arity = 0; result = DUST_STYPE_HANDLE;
                        break;
                    case DUST_BUILTIN_HANDLE_USE:
                        arity = 1; want0 = DUST_STYPE_HANDLE;
                        result = DUST_STYPE_I32;
                        break;
                    case DUST_BUILTIN_HANDLE_DISPOSE:
                        arity = 1; want0 = DUST_STYPE_HANDLE;
                        result = DUST_STYPE_UNIT;
                        break;
                    case DUST_BUILTIN_FORGET:
                        arity = 1; want0 = DUST_STYPE_HANDLE;
                        result = DUST_STYPE_UNIT;
                        break;
                    case DUST_BUILTIN_NONE:
                    default:
                        return verify_error(v, inst->span,
                                            "unknown builtin call id");
                }
                if (inst->as.call.arg_count != arity) {
                    return verify_error(v, inst->span,
                                        "builtin call expects %zu argument(s), got %zu",
                                        arity, inst->as.call.arg_count);
                }
                for (i = 0; i < inst->as.call.arg_count; i++) {
                    DustSemTypeKind want = i == 0 ? want0 : (i == 1 ? want1 : want2);
                    if (!dir_verify_value_ref(v, fn, available,
                                              inst->as.call.args[i], inst->span,
                                              "call argument")) {
                        return false;
                    }
                    if (fn->values[inst->as.call.args[i]].type.kind != want) {
                        return verify_error(v, inst->span,
                                            "builtin argument %zu has wrong type", i + 1);
                    }
                }
                if (inst->type.kind != result) {
                    return verify_error(v, inst->span,
                                        "builtin call result type mismatch");
                }
            } else {
                const DustDirFunction *callee;
                if (inst->as.call.function == DUST_DIR_NO_FUNCTION ||
                    inst->as.call.function >= v->program->count) {
                    return verify_error(v, inst->span,
                                        "call references invalid function id %u",
                                        inst->as.call.function);
                }
                if (inst->as.call.builtin != DUST_BUILTIN_NONE) {
                    return verify_error(v, inst->span,
                                        "user call must not carry a builtin id");
                }
                callee = v->program->functions[inst->as.call.function];
                if (callee == NULL) {
                    return verify_error(v, inst->span,
                                        "call references null function");
                }
                if (inst->as.call.arg_count != callee->param_count) {
                    return verify_error(v, inst->span,
                                        "call passes %zu argument(s), callee '%s' expects %zu",
                                        inst->as.call.arg_count, callee->name,
                                        callee->param_count);
                }
                for (i = 0; i < inst->as.call.arg_count; i++) {
                    if (!dir_verify_value_ref(v, fn, available,
                                              inst->as.call.args[i], inst->span,
                                              "call argument")) {
                        return false;
                    }
                    {
                        DustSemType want = callee->is_extern
                                                ? callee->slots[i].type
                                                : callee->params[i].type;
                        if (!dust_sem_type_equal(
                                fn->values[inst->as.call.args[i]].type,
                                want)) {
                            return verify_error(
                                v, inst->span,
                                "call argument %zu type %s does not match parameter type %s",
                                i,
                                dust_sem_type_name(
                                    fn->values[inst->as.call.args[i]].type),
                                dust_sem_type_name(want));
                        }
                    }
                }
                if (!dust_sem_type_equal(inst->type, callee->return_type)) {
                    return verify_error(v, inst->span,
                                        "call result type %s does not match callee return type %s",
                                        dust_sem_type_name(inst->type),
                                        dust_sem_type_name(callee->return_type));
                }
            }
            if (inst->traps != 0) {
                return verify_error(v, inst->span, "call must not carry traps");
            }
            break;
        }
        case DUST_DIR_INST_INDEX_LOAD:
        case DUST_DIR_INST_INDEX_STORE: {
            bool is_load = inst->kind == DUST_DIR_INST_INDEX_LOAD;
            uint32_t slot = is_load ? inst->as.index_load.slot
                                    : inst->as.index_store.slot;
            uint32_t index = is_load ? inst->as.index_load.index
                                     : inst->as.index_store.index;
            uint32_t array_len = is_load ? inst->as.index_load.array_len
                                         : inst->as.index_store.array_len;
            bool base_is_slice = is_load && inst->as.index_load.base_is_slice;
            DustSemType slot_type;
            DustSemType elem;
            if (!dir_verify_slot(v, fn, slot, inst->span)) {
                return false;
            }
            slot_type = fn->slots[slot].type;
            if (base_is_slice) {
                if (!dust_sem_type_is_slice(slot_type)) {
                    return verify_error(v, inst->span,
                                        "index.load marks slot s%u as slice, but it is not",
                                        slot);
                }
                if (array_len != 0) {
                    return verify_error(v, inst->span,
                                        "slice index.load must use length 0 (dynamic len)");
                }
                elem = dust_sem_type_slice_elem(slot_type);
            } else {
                if (!dust_sem_type_is_array(slot_type)) {
                    return verify_error(v, inst->span,
                                        "indexed access slot s%u is not an array",
                                        slot);
                }
                if (array_len != slot_type.array_len) {
                    return verify_error(v, inst->span,
                                        "indexed access length %u does not match slot array length %u",
                                        array_len, slot_type.array_len);
                }
                elem = dust_sem_type_array_elem(slot_type);
            }
            if (!dir_verify_value_ref(v, fn, available, index, inst->span,
                                      "index operand")) {
                return false;
            }
            if (!dust_sem_type_is_integer(fn->values[index].type)) {
                return verify_error(v, inst->span,
                                    "index operand must be an integer");
            }
            if (inst->traps != DUST_DIR_TRAP_BOUNDS) {
                return verify_error(v, inst->span,
                                    "indexed access must carry exactly bounds trap");
            }
            if (is_load) {
                if (!dust_sem_type_equal(inst->type, elem)) {
                    return verify_error(v, inst->span,
                                        "index load type %s does not match element type %s",
                                        dust_sem_type_name(inst->type),
                                        dust_sem_type_name(elem));
                }
            } else {
                if (!dir_verify_value_ref(v, fn, available,
                                          inst->as.index_store.value, inst->span,
                                          "index store value")) {
                    return false;
                }
                if (!dust_sem_type_equal(
                        fn->values[inst->as.index_store.value].type, elem)) {
                    return verify_error(v, inst->span,
                                        "index store value type does not match array element type");
                }
            }
            break;
        }
        case DUST_DIR_INST_SLICE: {
            DustSemType slot_type;
            DustSemType elem;
            if (!dir_verify_slot(v, fn, inst->as.slice.slot, inst->span)) {
                return false;
            }
            slot_type = fn->slots[inst->as.slice.slot].type;
            if (!dust_sem_type_is_array(slot_type) &&
                !dust_sem_type_is_slice(slot_type)) {
                return verify_error(v, inst->span,
                                    "slice base slot s%u is not an array or slice",
                                    inst->as.slice.slot);
            }
            if (inst->as.slice.base_is_slice !=
                dust_sem_type_is_slice(slot_type)) {
                return verify_error(v, inst->span,
                                    "slice base flag does not match slot type");
            }
            if (dust_sem_type_is_slice(slot_type)) {
                if (inst->as.slice.array_len != 0) {
                    return verify_error(v, inst->span,
                                        "slice-of-slice must use length 0");
                }
                elem = dust_sem_type_slice_elem(slot_type);
            } else {
                if (inst->as.slice.array_len != slot_type.array_len) {
                    return verify_error(v, inst->span,
                                        "slice length %u does not match base array length %u",
                                        inst->as.slice.array_len,
                                        slot_type.array_len);
                }
                elem = dust_sem_type_array_elem(slot_type);
            }
            if (inst->type.kind != DUST_STYPE_SLICE ||
                !dust_sem_type_equal(inst->type,
                                     dust_sem_type_slice(elem.kind))) {
                return verify_error(v, inst->span,
                                    "slice result type %s does not match element %s",
                                    dust_sem_type_name(inst->type),
                                    dust_sem_type_name(elem));
            }
            if (inst->as.slice.lo != DUST_DIR_NO_VALUE) {
                if (!dir_verify_value_ref(v, fn, available,
                                          inst->as.slice.lo, inst->span,
                                          "slice lo")) {
                    return false;
                }
                if (!dust_sem_type_is_integer(fn->values[inst->as.slice.lo].type)) {
                    return verify_error(v, inst->span,
                                        "slice lo must be an integer");
                }
            }
            if (inst->as.slice.hi != DUST_DIR_NO_VALUE) {
                if (!dir_verify_value_ref(v, fn, available,
                                          inst->as.slice.hi, inst->span,
                                          "slice hi")) {
                    return false;
                }
                if (!dust_sem_type_is_integer(fn->values[inst->as.slice.hi].type)) {
                    return verify_error(v, inst->span,
                                        "slice hi must be an integer");
                }
            }
            if (inst->traps != DUST_DIR_TRAP_BOUNDS) {
                return verify_error(v, inst->span,
                                    "slice must carry exactly bounds trap");
            }
            break;
        }
        case DUST_DIR_INST_CAST: {
            DustSemType operand_type;
            if (!dir_verify_value_ref(v, fn, available, inst->as.cast.operand,
                                      inst->span, "cast operand")) {
                return false;
            }
            operand_type = fn->values[inst->as.cast.operand].type;
            if (!dust_sem_type_is_integer(operand_type) ||
                !dust_sem_type_is_integer(inst->type)) {
                return verify_error(v, inst->span,
                                    "cast requires integer operand and result types");
            }
            if (inst->traps != lower_cast_traps(operand_type, inst->type)) {
                return verify_error(v, inst->span,
                                    "cast trap mask does not match source/target range");
            }
            break;
        }
        case DUST_DIR_INST_ARRAY_LITERAL: {
            size_t i;
            if (!dust_sem_type_is_array(inst->type)) {
                return verify_error(v, inst->span,
                                    "array literal has non-array type %s",
                                    dust_sem_type_name(inst->type));
            }
            if (inst->as.array_lit.count != inst->type.array_len) {
                return verify_error(v, inst->span,
                                    "array literal has %zu element(s), type expects %u",
                                    inst->as.array_lit.count,
                                    inst->type.array_len);
            }
            for (i = 0; i < inst->as.array_lit.count; i++) {
                if (!dir_verify_value_ref(v, fn, available,
                                          inst->as.array_lit.elements[i],
                                          inst->span, "array element")) {
                    return false;
                }
                if (!dust_sem_type_equal(
                        fn->values[inst->as.array_lit.elements[i]].type,
                        dust_sem_type_array_elem(inst->type))) {
                    return verify_error(v, inst->span,
                                        "array element %zu type does not match %s",
                                        i,
                                        dust_sem_type_name(
                                            dust_sem_type_array_elem(inst->type)));
                }
            }
            if (inst->traps != 0) {
                return verify_error(v, inst->span,
                                    "array literal must not carry traps");
            }
            break;
        }
        case DUST_DIR_INST_STRUCT_LITERAL: {
            const DustHirStruct *st;
            size_t i;
            if (inst->type.kind != DUST_STYPE_STRUCT) {
                return verify_error(v, inst->span,
                                    "struct literal has non-struct type %s",
                                    dust_sem_type_name(inst->type));
            }
            st = dust_dir_find_struct(v->program, inst->type.struct_id);
            if (st == NULL) {
                return verify_error(v, inst->span,
                                    "struct literal references invalid struct id %u",
                                    inst->type.struct_id);
            }
            if (inst->as.struct_lit.struct_id != inst->type.struct_id) {
                return verify_error(v, inst->span,
                                    "struct literal id does not match result type");
            }
            if (inst->as.struct_lit.count != st->field_count) {
                return verify_error(v, inst->span,
                                    "struct literal has %zu field(s), struct '%s' expects %zu",
                                    inst->as.struct_lit.count, st->name,
                                    st->field_count);
            }
            for (i = 0; i < inst->as.struct_lit.count; i++) {
                if (!dir_verify_value_ref(v, fn, available,
                                          inst->as.struct_lit.fields[i],
                                          inst->span, "struct field value")) {
                    return false;
                }
                if (!dust_sem_type_equal(
                        fn->values[inst->as.struct_lit.fields[i]].type,
                        st->fields[i].type)) {
                    return verify_error(v, inst->span,
                                        "struct field %zu type does not match field '%s' type %s",
                                        i, st->fields[i].name,
                                        dust_sem_type_name(st->fields[i].type));
                }
            }
            if (inst->traps != 0) {
                return verify_error(v, inst->span,
                                    "struct literal must not carry traps");
            }
            break;
        }
        case DUST_DIR_INST_FIELD_LOAD:
        case DUST_DIR_INST_FIELD_STORE: {
            uint32_t slot = inst->kind == DUST_DIR_INST_FIELD_LOAD
                                ? inst->as.field_load.slot
                                : inst->as.field_store.slot;
            uint32_t field_index = inst->kind == DUST_DIR_INST_FIELD_LOAD
                                       ? inst->as.field_load.field_index
                                       : inst->as.field_store.field_index;
            const DustHirStruct *st;
            if (!dir_verify_slot(v, fn, slot, inst->span)) {
                return false;
            }
            if (fn->slots[slot].type.kind != DUST_STYPE_STRUCT) {
                return verify_error(v, inst->span,
                                    "field access slot s%u is not a struct",
                                    slot);
            }
            st = dust_dir_find_struct(v->program,
                                      fn->slots[slot].type.struct_id);
            if (st == NULL) {
                return verify_error(v, inst->span,
                                    "field access references invalid struct id %u",
                                    fn->slots[slot].type.struct_id);
            }
            if (field_index >= st->field_count) {
                return verify_error(v, inst->span,
                                    "field index %u out of range for struct '%s'",
                                    field_index, st->name);
            }
            if (inst->kind == DUST_DIR_INST_FIELD_LOAD) {
                if (!dust_sem_type_equal(inst->type,
                                         st->fields[field_index].type)) {
                    return verify_error(v, inst->span,
                                        "field load type %s does not match field '%s' type %s",
                                        dust_sem_type_name(inst->type),
                                        st->fields[field_index].name,
                                        dust_sem_type_name(
                                            st->fields[field_index].type));
                }
            } else {
                if (!dir_verify_value_ref(v, fn, available,
                                          inst->as.field_store.value,
                                          inst->span, "field store value")) {
                    return false;
                }
                if (!dust_sem_type_equal(
                        fn->values[inst->as.field_store.value].type,
                        st->fields[field_index].type)) {
                    return verify_error(v, inst->span,
                                        "field store value type does not match field '%s'",
                                        st->fields[field_index].name);
                }
            }
            if (inst->traps != 0) {
                return verify_error(v, inst->span,
                                    "field access must not carry traps");
            }
            break;
        }
        case DUST_DIR_INST_ENUM_MAKE: {
            const DustHirEnum *en =
                dust_dir_find_enum(v->program, inst->as.enum_make.enum_id);
            const DustHirEnumVariant *variant;
            size_t i;
            if (en == NULL) {
                return verify_error(v, inst->span,
                                    "enum.make references invalid enum id %u",
                                    inst->as.enum_make.enum_id);
            }
            if (inst->type.kind != DUST_STYPE_ENUM ||
                inst->type.enum_id != inst->as.enum_make.enum_id) {
                return verify_error(v, inst->span,
                                    "enum.make result type does not match enum id %u",
                                    inst->as.enum_make.enum_id);
            }
            if (inst->as.enum_make.variant_index >= en->variant_count) {
                return verify_error(v, inst->span,
                                    "enum.make variant index %u out of range for enum '%s'",
                                    inst->as.enum_make.variant_index,
                                    en->name);
            }
            variant = &en->variants[inst->as.enum_make.variant_index];
            if (inst->as.enum_make.count != variant->payload_count) {
                return verify_error(v, inst->span,
                                    "enum.make has %zu field(s), variant '%s::%s' expects %zu",
                                    inst->as.enum_make.count, en->name,
                                    variant->name, variant->payload_count);
            }
            for (i = 0; i < inst->as.enum_make.count; i++) {
                if (!dir_verify_value_ref(v, fn, available,
                                          inst->as.enum_make.fields[i],
                                          inst->span, "enum payload field")) {
                    return false;
                }
                if (!dust_sem_type_equal(
                        fn->values[inst->as.enum_make.fields[i]].type,
                        variant->payload[i])) {
                    return verify_error(v, inst->span,
                                        "enum.make field %zu type does not match payload type %s",
                                        i,
                                        dust_sem_type_name(
                                            variant->payload[i]));
                }
            }
            if (inst->traps != 0) {
                return verify_error(v, inst->span,
                                    "enum.make must not carry traps");
            }
            break;
        }
        case DUST_DIR_INST_ENUM_TAG: {
            if (!dir_verify_value_ref(v, fn, available,
                                      inst->as.enum_tag.operand, inst->span,
                                      "enum.tag operand")) {
                return false;
            }
            if (fn->values[inst->as.enum_tag.operand].type.kind !=
                DUST_STYPE_ENUM) {
                return verify_error(v, inst->span,
                                    "enum.tag operand is not an enum value");
            }
            if (inst->type.kind != DUST_STYPE_U32) {
                return verify_error(v, inst->span,
                                    "enum.tag result type must be u32");
            }
            if (inst->traps != 0) {
                return verify_error(v, inst->span,
                                    "enum.tag must not carry traps");
            }
            break;
        }
        case DUST_DIR_INST_ENUM_PAYLOAD: {
            DustSemType enum_type;
            const DustHirEnum *en;
            const DustHirEnumVariant *variant;
            if (!dir_verify_value_ref(v, fn, available,
                                      inst->as.enum_payload.operand,
                                      inst->span, "enum.payload operand")) {
                return false;
            }
            enum_type = fn->values[inst->as.enum_payload.operand].type;
            if (enum_type.kind != DUST_STYPE_ENUM) {
                return verify_error(v, inst->span,
                                    "enum.payload operand is not an enum value");
            }
            en = dust_dir_find_enum(v->program, enum_type.enum_id);
            if (en == NULL) {
                return verify_error(v, inst->span,
                                    "enum.payload references invalid enum id %u",
                                    enum_type.enum_id);
            }
            if (inst->as.enum_payload.variant_index >= en->variant_count) {
                return verify_error(v, inst->span,
                                    "enum.payload variant index %u out of range for enum '%s'",
                                    inst->as.enum_payload.variant_index,
                                    en->name);
            }
            variant = &en->variants[inst->as.enum_payload.variant_index];
            if (inst->as.enum_payload.field_index >= variant->payload_count) {
                return verify_error(v, inst->span,
                                    "enum.payload field index %u out of range for variant '%s::%s'",
                                    inst->as.enum_payload.field_index, en->name,
                                    variant->name);
            }
            if (!dust_sem_type_equal(
                    inst->type,
                    variant->payload[inst->as.enum_payload.field_index])) {
                return verify_error(v, inst->span,
                                    "enum.payload result type %s does not match field type %s",
                                    dust_sem_type_name(inst->type),
                                    dust_sem_type_name(
                                        variant->payload
                                            [inst->as.enum_payload.field_index]));
            }
            if (inst->traps != 0) {
                return verify_error(v, inst->span,
                                    "enum.payload must not carry traps");
            }
            break;
        }
        default:
            return verify_error(v, inst->span, "unknown DIR instruction kind");
    }
    return dir_verify_result(v, fn, block, inst, available, defs);
}

static bool dir_verify_term(DirVerify *v, const DustDirFunction *fn,
                            const DustDirBlock *block, const bool *available) {
    switch (block->term_kind) {
        case DUST_DIR_TERM_RETURN:
            if (fn->return_type.kind == DUST_STYPE_UNIT) {
                if (block->term_value != DUST_DIR_NO_VALUE) {
                    return verify_error(v, block->term_span,
                                        "unit function returns a value");
                }
            } else {
                if (!dir_verify_value_ref(v, fn, available, block->term_value,
                                          block->term_span, "return")) {
                    return false;
                }
                if (!dust_sem_type_equal(
                        fn->values[block->term_value].type,
                        fn->return_type)) {
                    return verify_error(v, block->term_span,
                                        "return type %s does not match function type %s",
                                        dust_sem_type_name(
                                            fn->values[block->term_value].type),
                                        dust_sem_type_name(fn->return_type));
                }
            }
            if (block->term_target != DUST_DIR_NO_BLOCK ||
                block->term_target2 != DUST_DIR_NO_BLOCK ||
                block->term_traps != 0) {
                return verify_error(v, block->term_span,
                                    "return carries invalid targets or traps");
            }
            break;
        case DUST_DIR_TERM_BRANCH:
            if (!dir_verify_value_ref(v, fn, available, block->term_value,
                                      block->term_span, "branch condition")) {
                return false;
            }
            if (fn->values[block->term_value].type.kind != DUST_STYPE_BOOL) {
                return verify_error(v, block->term_span,
                                    "branch condition is not bool");
            }
            if (block->term_target >= fn->block_count ||
                block->term_target2 >= fn->block_count) {
                return verify_error(v, block->term_span,
                                    "branch targets invalid blocks");
            }
            if (block->term_traps != 0) {
                return verify_error(v, block->term_span,
                                    "branch must not carry traps");
            }
            break;
        case DUST_DIR_TERM_JUMP:
            if (block->term_target >= fn->block_count) {
                return verify_error(v, block->term_span,
                                    "jump target invalid block b%u",
                                    block->term_target);
            }
            if (block->term_value != DUST_DIR_NO_VALUE ||
                block->term_target2 != DUST_DIR_NO_BLOCK ||
                block->term_traps != 0) {
                return verify_error(v, block->term_span,
                                    "jump carries invalid value, target2 or traps");
            }
            break;
        case DUST_DIR_TERM_TRAP:
            if (!dir_traps_known(block->term_traps) ||
                dir_popcount(block->term_traps) != 1) {
                return verify_error(v, block->term_span,
                                    "trap terminator must carry exactly one known trap reason");
            }
            if (block->term_value != DUST_DIR_NO_VALUE ||
                block->term_target != DUST_DIR_NO_BLOCK ||
                block->term_target2 != DUST_DIR_NO_BLOCK) {
                return verify_error(v, block->term_span,
                                    "trap terminator carries invalid value or targets");
            }
            break;
        case DUST_DIR_TERM_UNREACHABLE:
            if (block->term_value != DUST_DIR_NO_VALUE ||
                block->term_target != DUST_DIR_NO_BLOCK ||
                block->term_target2 != DUST_DIR_NO_BLOCK ||
                block->term_traps != 0) {
                return verify_error(v, block->term_span,
                                    "unreachable terminator carries operands or traps");
            }
            break;
        case DUST_DIR_TERM_NONE:
        default:
            return verify_error(v, block->term_span,
                                "block b%u has no terminator", block->id);
    }
    return true;
}

static bool dir_verify_function(DirVerify *v, const DustDirFunction *fn) {
    bool *available = NULL;
    unsigned char *defs = NULL;
    size_t i;
    if (fn == NULL) {
        return verify_error(v, (DustSpan){ 0, 0, 0 }, "null DIR function");
    }
    if (fn->name == NULL) {
        return verify_error(v, fn->span, "DIR function has no name");
    }
    if (!dir_type_valid_program(v->program, fn->return_type)) {
        return verify_error(v, fn->span, "function '%s' has invalid return type",
                            fn->name);
    }
    if (fn->is_extern) {
        if (fn->block_count != 0) {
            return verify_error(v, fn->span,
                                "extern function '%s' must not have a body",
                                fn->name);
        }
        if (fn->param_count > fn->slot_count) {
            return verify_error(v, fn->span,
                                "extern function '%s' has %zu parameter(s) but only %zu slot(s)",
                                fn->name, fn->param_count, fn->slot_count);
        }
        for (i = 0; i < fn->slot_count; i++) {
            if (fn->slots[i].name == NULL ||
                !dir_type_valid_program(v->program, fn->slots[i].type)) {
                return verify_error(v, fn->slots[i].span,
                                    "extern function '%s' slot s%zu is malformed",
                                    fn->name, i);
            }
        }
        return true;
    }
    if (fn->block_count == 0 || fn->entry_block != 0) {
        return verify_error(v, fn->span,
                            "function '%s' must have block b0 as entry",
                            fn->name);
    }
    if (fn->param_count > fn->slot_count) {
        return verify_error(v, fn->span,
                            "function '%s' has %zu parameter(s) but only %zu slot(s)",
                            fn->name, fn->param_count, fn->slot_count);
    }
    for (i = 0; i < fn->slot_count; i++) {
        if (fn->slots[i].name == NULL ||
            !dir_type_valid_program(v->program, fn->slots[i].type)) {
            return verify_error(v, fn->slots[i].span,
                                "function '%s' slot s%zu is malformed",
                                fn->name, i);
        }
    }
    for (i = 0; i < fn->param_count; i++) {
        const DustDirParam *param = &fn->params[i];
        if (param->value == DUST_DIR_NO_VALUE ||
            param->value >= fn->value_count) {
            return verify_error(v, param->span,
                                "parameter %zu has invalid value id", i);
        }
        if (!dir_type_valid_program(v->program, param->type) ||
            !dust_sem_type_equal(param->type, fn->slots[i].type)) {
            return verify_error(v, param->span,
                                "parameter %zu type does not match slot s%zu",
                                i, i);
        }
        if (!fn->values[param->value].is_param ||
            fn->values[param->value].block != fn->entry_block ||
            !fn->values[param->value].has_def ||
            !dust_sem_type_equal(fn->values[param->value].type, param->type)) {
            return verify_error(v, param->span,
                                "parameter %zu value metadata is inconsistent", i);
        }
    }
    for (i = 0; i < fn->value_count; i++) {
        if (!dir_type_valid_program(v->program, fn->values[i].type) ||
            (fn->values[i].block != DUST_DIR_NO_BLOCK &&
             fn->values[i].block >= fn->block_count)) {
            return verify_error(v, fn->values[i].span,
                                "value v%zu has invalid type or defining block", i);
        }
        if (fn->values[i].is_param &&
            fn->values[i].block != fn->entry_block) {
            return verify_error(v, fn->values[i].span,
                                "parameter value v%zu is not in the entry block", i);
        }
    }
    available = (bool *)calloc(fn->value_count != 0 ? fn->value_count : 1,
                               sizeof(*available));
    defs = (unsigned char *)calloc(fn->value_count != 0 ? fn->value_count : 1,
                                   sizeof(*defs));
    if (available == NULL || defs == NULL) {
        free(available);
        free(defs);
        return verify_error(v, fn->span,
                            "out of memory while verifying function '%s'",
                            fn->name);
    }
    for (i = 0; i < fn->param_count; i++) {
        uint32_t value = fn->params[i].value;
        if (defs[value] != 0) {
            free(available);
            free(defs);
            return verify_error(v, fn->params[i].span,
                                "duplicate parameter value v%u", value);
        }
        defs[value] = 1;
    }
    for (i = 0; i < fn->block_count; i++) {
        const DustDirBlock *block = fn->blocks[i];
        size_t j;
        if (block == NULL || block->id != i) {
            free(available);
            free(defs);
            return verify_error(v, fn->span,
                                "function '%s' block %zu has invalid identity",
                                fn->name, i);
        }
        memset(available, 0, fn->value_count * sizeof(*available));
        for (j = 0; j < fn->param_count; j++) {
            available[fn->params[j].value] = true;
        }
        for (j = 0; j < block->inst_count; j++) {
            if (!dir_verify_inst(v, fn, block, &block->insts[j], available,
                                 defs)) {
                free(available);
                free(defs);
                return false;
            }
        }
        if (!dir_verify_term(v, fn, block, available)) {
            free(available);
            free(defs);
            return false;
        }
    }
    for (i = 0; i < fn->value_count; i++) {
        if (defs[i] == 0) {
            free(available);
            free(defs);
            return verify_error(v, fn->values[i].span,
                                "value v%zu has no definition", i);
        }
    }
    free(available);
    free(defs);
    return true;
}

static char *dir_mangle_dup(const char *name) {
    DustStrBuf sb;
    size_t i;
    dust_sb_init(&sb);
    for (i = 0; name[i] != '\0'; i++) {
        if (name[i] == '$') {
            if (!dust_sb_append_cstr(&sb, "__")) {
                dust_sb_free(&sb);
                return NULL;
            }
        } else if (!dust_sb_append_char(&sb, name[i])) {
            dust_sb_free(&sb);
            return NULL;
        }
    }
    return dust_sb_detach(&sb);
}

bool dust_dir_verify_program(const DustDirProgram *program,
                             DustDiagnostics *diags) {
    DirVerify v;
    size_t i;
    size_t j;
    if (program == NULL || diags == NULL) {
        return false;
    }
    v.program = program;
    v.diags = diags;
    if (program->count != 0 && program->functions == NULL) {
        return verify_error(&v, (DustSpan){ 0, 0, 0 },
                            "DIR program has functions but no function table");
    }
    if (program->enum_count != 0 && program->enums == NULL) {
        return verify_error(&v, (DustSpan){ 0, 0, 0 },
                            "DIR program has enums but no enum table");
    }
    for (i = 0; i < program->enum_count; i++) {
        const DustHirEnum *en = &program->enums[i];
        size_t j;
        if (en->name == NULL || en->variant_count == 0) {
            return verify_error(&v, (DustSpan){ 0, 0, 0 },
                                "DIR enum #%zu is malformed", i);
        }
        for (j = 0; j < en->variant_count; j++) {
            const DustHirEnumVariant *variant = &en->variants[j];
            size_t k;
            if (variant->name == NULL ||
                (variant->payload_count != 0 && variant->payload == NULL)) {
                return verify_error(&v, (DustSpan){ 0, 0, 0 },
                                    "DIR enum '%s' variant %zu is malformed",
                                    en->name, j);
            }
            for (k = 0; k < variant->payload_count; k++) {
                DustSemType payload = variant->payload[k];
                if (!dust_sem_type_is_integer(payload) &&
                    payload.kind != DUST_STYPE_BOOL &&
                    payload.kind != DUST_STYPE_STR) {
                    return verify_error(
                        &v, (DustSpan){ 0, 0, 0 },
                        "DIR enum '%s::%s' payload %zu has unsupported type %s",
                        en->name, variant->name, k,
                        dust_sem_type_name(payload));
                }
            }
        }
    }
    for (i = 0; i < program->count; i++) {
        if (!dir_verify_function(&v, program->functions[i])) {
            return false;
        }
        for (j = 0; j < i; j++) {
            if (strcmp(program->functions[i]->name,
                       program->functions[j]->name) == 0) {
                return verify_error(&v, program->functions[i]->span,
                                    "duplicate function name '%s'",
                                    program->functions[i]->name);
            }
            {
                char *mi = dir_mangle_dup(program->functions[i]->name);
                char *mj = dir_mangle_dup(program->functions[j]->name);
                bool collide = mi != NULL && mj != NULL &&
                               strcmp(mi, mj) == 0;
                free(mi);
                free(mj);
                if (collide) {
                    return verify_error(
                        &v, program->functions[i]->span,
                        "mangled function names collide: '%s' and '%s'",
                        program->functions[i]->name,
                        program->functions[j]->name);
                }
            }
        }
    }
    return true;
}

/* ------------------------------------------------------------------------- */
/* S07-T04 minimal passes                                                    */
/* ------------------------------------------------------------------------- */

static bool pass_error(DustDiagnostics *diags, DustSpan span, const char *fmt,
                       ...) {
    va_list args;
    va_start(args, fmt);
    (void)dust_diag_vaddf(diags, DUST_SEV_ERROR, DUST_E_DIR_PASS, span, fmt,
                          args);
    va_end(args);
    return false;
}

static uint64_t pass_type_mask(DustSemType type) {
    unsigned bits = dust_sem_type_bits(type);
    if (!dust_sem_type_is_integer(type) || bits == 0 || bits >= 64) {
        return UINT64_MAX;
    }
    return (UINT64_C(1) << bits) - UINT64_C(1);
}

static uint64_t pass_mask(DustSemType type, uint64_t bits) {
    return bits & pass_type_mask(type);
}

static int64_t pass_signed_bits(DustSemType type, uint64_t bits) {
    unsigned width = dust_sem_type_bits(type);
    if (width != 0 && width < 64) {
        uint64_t mask = pass_type_mask(type);
        uint64_t sign = UINT64_C(1) << (width - 1);
        bits &= mask;
        if ((bits & sign) != 0) {
            bits |= ~mask;
        }
    }
    return (int64_t)bits;
}

static int64_t pass_signed_min(DustSemType type) {
    unsigned width = dust_sem_type_bits(type);
    if (width == 64) {
        return INT64_MIN;
    }
    return -((int64_t)UINT64_C(1) << (width - 1));
}

static int64_t pass_signed_max(DustSemType type) {
    unsigned width = dust_sem_type_bits(type);
    if (width == 64) {
        return INT64_MAX;
    }
    return ((int64_t)UINT64_C(1) << (width - 1)) - 1;
}

typedef struct PassConsts {
    uint8_t *kind; /* 0 unknown, 1 integer, 2 bool */
    uint64_t *bits;
} PassConsts;

static void pass_const_set(PassConsts *consts, uint32_t value, uint8_t kind,
                           uint64_t bits) {
    if (value == DUST_DIR_NO_VALUE) {
        return;
    }
    consts->kind[value] = kind;
    consts->bits[value] = bits;
}

static void pass_set_const_int(DustDirInst *inst, uint64_t bits) {
    inst->kind = DUST_DIR_INST_CONST_INT;
    inst->traps = 0;
    memset(&inst->as, 0, sizeof(inst->as));
    inst->as.const_int.bits = bits;
}

static void pass_set_const_bool(DustDirInst *inst, bool value) {
    inst->kind = DUST_DIR_INST_CONST_BOOL;
    inst->traps = 0;
    memset(&inst->as, 0, sizeof(inst->as));
    inst->as.const_bool.value = value;
}

static bool pass_fold_binary(DustSemType type, DustTokenKind op,
                             uint64_t a_bits, uint64_t b_bits,
                             uint64_t *out_bits, bool *out_is_bool,
                             bool *out_ok) {
    bool is_signed = dust_sem_type_is_signed(type);
    uint64_t a = pass_mask(type, a_bits);
    uint64_t b = pass_mask(type, b_bits);
    int64_t sa = pass_signed_bits(type, a);
    int64_t sb = pass_signed_bits(type, b);
    int64_t min = pass_signed_min(type);
    int64_t max = pass_signed_max(type);
    unsigned width = dust_sem_type_bits(type);
    *out_is_bool = false;
    *out_ok = true;
    switch (op) {
        case DUST_TOK_PLUS:
            if (is_signed && ((sb > 0 && sa > max - sb) ||
                              (sb < 0 && sa < min - sb))) {
                *out_ok = false;
                return true;
            }
            if (!is_signed && a > pass_type_mask(type) - b) {
                *out_ok = false;
                return true;
            }
            *out_bits = pass_mask(type, a + b);
            return true;
        case DUST_TOK_MINUS:
            if (is_signed && ((sb < 0 && sa > max + sb) ||
                              (sb > 0 && sa < min + sb))) {
                *out_ok = false;
                return true;
            }
            if (!is_signed && a < b) {
                *out_ok = false;
                return true;
            }
            *out_bits = pass_mask(type, a - b);
            return true;
        case DUST_TOK_STAR:
            if (is_signed) {
                if (sa == 0 || sb == 0) {
                    *out_bits = 0;
                    return true;
                }
                if (sa > 0) {
                    if (sb > 0 ? sa > max / sb : sb < min / sa) {
                        *out_ok = false;
                        return true;
                    }
                } else {
                    if (sb > 0 ? sa < min / sb : sa < max / sb) {
                        *out_ok = false;
                        return true;
                    }
                }
            } else if (a != 0 && b > UINT64_MAX / a) {
                /* Full-width multiply overflow; widths below 64 are checked
                 * against their own mask below. */
                if (width == 64) {
                    *out_ok = false;
                    return true;
                }
            }
            if (!is_signed && width < 64 &&
                a != 0 && b > pass_type_mask(type) / a) {
                *out_ok = false;
                return true;
            }
            *out_bits = pass_mask(type, a * b);
            return true;
        case DUST_TOK_SLASH:
        case DUST_TOK_PERCENT:
            if (b == 0) {
                *out_ok = false;
                return true;
            }
            if (is_signed) {
                if (sa == min && sb == -1) {
                    *out_ok = false;
                    return true;
                }
                *out_bits = pass_mask(
                    type, (uint64_t)(op == DUST_TOK_SLASH ? sa / sb
                                                          : sa % sb));
            } else {
                *out_bits = pass_mask(
                    type, op == DUST_TOK_SLASH ? a / b : a % b);
            }
            return true;
        case DUST_TOK_SHL:
        case DUST_TOK_SHR: {
            unsigned count;
            if (is_signed) {
                if (sb < 0 || (uint64_t)sb >= width) {
                    *out_ok = false;
                    return true;
                }
                count = (unsigned)sb;
            } else {
                if (b >= width) {
                    *out_ok = false;
                    return true;
                }
                count = (unsigned)b;
            }
            if (op == DUST_TOK_SHL) {
                *out_bits = pass_mask(type, a << count);
            } else if (!is_signed) {
                *out_bits = pass_mask(type, a >> count);
            } else {
                uint64_t width_mask = pass_type_mask(type);
                uint64_t shifted = (a & width_mask) >> count;
                uint64_t fill = 0;
                if (pass_signed_bits(type, a) < 0) {
                    fill = width_mask & ~(width_mask >> count);
                }
                *out_bits = pass_mask(type, shifted | fill);
            }
            return true;
        }
        case DUST_TOK_AMP:
            *out_bits = pass_mask(type, a & b);
            return true;
        case DUST_TOK_PIPE:
            *out_bits = pass_mask(type, a | b);
            return true;
        case DUST_TOK_CARET:
            *out_bits = pass_mask(type, a ^ b);
            return true;
        case DUST_TOK_EQEQ:
        case DUST_TOK_NE:
        case DUST_TOK_LT:
        case DUST_TOK_LE:
        case DUST_TOK_GT:
        case DUST_TOK_GE: {
            bool result;
            if (op == DUST_TOK_EQEQ) {
                result = a == b;
            } else if (op == DUST_TOK_NE) {
                result = a != b;
            } else if (is_signed) {
                switch (op) {
                    case DUST_TOK_LT: result = sa < sb; break;
                    case DUST_TOK_LE: result = sa <= sb; break;
                    case DUST_TOK_GT: result = sa > sb; break;
                    default: result = sa >= sb; break;
                }
            } else {
                switch (op) {
                    case DUST_TOK_LT: result = a < b; break;
                    case DUST_TOK_LE: result = a <= b; break;
                    case DUST_TOK_GT: result = a > b; break;
                    default: result = a >= b; break;
                }
            }
            *out_is_bool = true;
            *out_bits = result ? 1u : 0u;
            return true;
        }
        case DUST_TOK_ANDAND:
            *out_is_bool = true;
            *out_bits = (a != 0 && b != 0) ? 1u : 0u;
            return true;
        case DUST_TOK_OROR:
            *out_is_bool = true;
            *out_bits = (a != 0 || b != 0) ? 1u : 0u;
            return true;
        default:
            *out_ok = false;
            return true;
    }
}

static bool pass_fold_unary(DustSemType type, DustTokenKind op,
                            uint64_t a_bits, uint64_t *out_bits,
                            bool *out_is_bool, bool *out_ok) {
    uint64_t a = pass_mask(type, a_bits);
    *out_is_bool = false;
    *out_ok = true;
    switch (op) {
        case DUST_TOK_BANG:
            *out_is_bool = true;
            *out_bits = a == 0 ? 1u : 0u;
            return true;
        case DUST_TOK_MINUS:
            if (pass_signed_bits(type, a) == pass_signed_min(type)) {
                *out_ok = false;
                return true;
            }
            *out_bits = pass_mask(type, UINT64_C(0) - a);
            return true;
        case DUST_TOK_TILDE:
            *out_bits = pass_mask(type, ~a);
            return true;
        default:
            *out_ok = false;
            return true;
    }
}

static bool pass_fold_cast(DustSemType src, DustSemType dst, uint64_t bits,
                           uint64_t *out, bool *ok) {
    *ok = true;
    if (!dust_sem_type_is_integer(src) || !dust_sem_type_is_integer(dst)) {
        *ok = false;
        return true;
    }
    if (dust_sem_type_is_signed(src)) {
        int64_t value = pass_signed_bits(src, bits);
        if (dust_sem_type_is_signed(dst)) {
            if (value < pass_signed_min(dst) || value > pass_signed_max(dst)) {
                *ok = false;
                return true;
            }
            *out = pass_mask(dst, (uint64_t)value);
        } else {
            if (value < 0 || (uint64_t)value > pass_type_mask(dst)) {
                *ok = false;
                return true;
            }
            *out = (uint64_t)value & pass_type_mask(dst);
        }
        return true;
    }
    {
        uint64_t value = pass_mask(src, bits);
        if (dust_sem_type_is_signed(dst)) {
            if (value > (uint64_t)pass_signed_max(dst)) {
                *ok = false;
                return true;
            }
        } else if (value > pass_type_mask(dst)) {
            *ok = false;
            return true;
        }
        *out = pass_mask(dst, value);
        return true;
    }
}

static bool pass_fold_function(DustDirFunction *fn, bool *changed,
                               DustDiagnostics *diags) {
    PassConsts consts;
    size_t b;
    bool any = false;
    size_t n = fn->value_count != 0 ? fn->value_count : 1;
    consts.kind = (uint8_t *)calloc(n, sizeof(*consts.kind));
    consts.bits = (uint64_t *)calloc(n, sizeof(*consts.bits));
    if (consts.kind == NULL || consts.bits == NULL) {
        free(consts.kind);
        free(consts.bits);
        return pass_error(diags, fn->span,
                          "out of memory during constant folding");
    }
    for (b = 0; b < fn->block_count; b++) {
        DustDirBlock *block = fn->blocks[b];
        size_t i;
        memset(consts.kind, 0, n * sizeof(*consts.kind));
        for (i = 0; i < block->inst_count; i++) {
            DustDirInst *inst = &block->insts[i];
            if (inst->kind == DUST_DIR_INST_CONST_INT) {
                uint64_t masked = pass_mask(inst->type,
                                            inst->as.const_int.bits);
                if (masked != inst->as.const_int.bits) {
                    inst->as.const_int.bits = masked;
                    any = true;
                }
                pass_const_set(&consts, inst->result, 1, masked);
            } else if (inst->kind == DUST_DIR_INST_CONST_BOOL) {
                pass_const_set(&consts, inst->result, 2,
                               inst->as.const_bool.value ? 1u : 0u);
            } else if (inst->kind == DUST_DIR_INST_UNARY &&
                       inst->result != DUST_DIR_NO_VALUE &&
                       inst->result < n &&
                       inst->as.unary.operand < n) {
                uint8_t operand_kind = consts.kind[inst->as.unary.operand];
                bool want_bool = inst->as.unary.op == DUST_TOK_BANG;
                bool type_ok = want_bool
                                   ? operand_kind == 2
                                   : (operand_kind == 1 &&
                                      dust_sem_type_is_integer(inst->type));
                if (type_ok) {
                    uint64_t out = 0;
                    bool out_is_bool = false;
                    bool ok = false;
                    if (pass_fold_unary(inst->type, inst->as.unary.op,
                                        consts.bits[inst->as.unary.operand],
                                        &out, &out_is_bool, &ok) &&
                        ok) {
                        if (out_is_bool) {
                            pass_set_const_bool(inst, out != 0);
                        } else {
                            pass_set_const_int(inst, out);
                        }
                        pass_const_set(&consts, inst->result,
                                       out_is_bool ? 2 : 1, out);
                        any = true;
                    }
                }
            } else if (inst->kind == DUST_DIR_INST_BINARY &&
                       inst->result != DUST_DIR_NO_VALUE &&
                       inst->result < n &&
                       inst->as.binary.lhs < n &&
                       inst->as.binary.rhs < n) {
                uint8_t lhs_kind = consts.kind[inst->as.binary.lhs];
                uint8_t rhs_kind = consts.kind[inst->as.binary.rhs];
                DustTokenKind op = inst->as.binary.op;
                bool logical = op == DUST_TOK_ANDAND || op == DUST_TOK_OROR;
                bool compare =
                    op == DUST_TOK_EQEQ || op == DUST_TOK_NE ||
                    op == DUST_TOK_LT || op == DUST_TOK_LE ||
                    op == DUST_TOK_GT || op == DUST_TOK_GE;
                bool type_ok;
                if (logical || compare) {
                    type_ok = lhs_kind != 0 && lhs_kind == rhs_kind;
                } else {
                    type_ok = lhs_kind == 1 && rhs_kind == 1 &&
                              dust_sem_type_is_integer(inst->type);
                }
                if (type_ok) {
                    uint64_t out = 0;
                    bool out_is_bool = false;
                    bool ok = false;
                    if (pass_fold_binary(
                            op == DUST_TOK_ANDAND || op == DUST_TOK_OROR ||
                                    compare
                                ? fn->values[inst->as.binary.lhs].type
                                : inst->type,
                            op, consts.bits[inst->as.binary.lhs],
                            consts.bits[inst->as.binary.rhs], &out,
                            &out_is_bool, &ok) &&
                        ok) {
                        if (out_is_bool) {
                            pass_set_const_bool(inst, out != 0);
                        } else {
                            pass_set_const_int(inst, out);
                        }
                        pass_const_set(&consts, inst->result,
                                       out_is_bool ? 2 : 1, out);
                        any = true;
                    }
                }
            } else if (inst->kind == DUST_DIR_INST_CAST &&
                       inst->result != DUST_DIR_NO_VALUE &&
                       inst->result < n && inst->as.cast.operand < n &&
                       consts.kind[inst->as.cast.operand] == 1) {
                uint64_t out = 0;
                bool ok = false;
                if (pass_fold_cast(fn->values[inst->as.cast.operand].type,
                                   inst->type,
                                   consts.bits[inst->as.cast.operand], &out,
                                   &ok) &&
                    ok) {
                    pass_set_const_int(inst, out);
                    pass_const_set(&consts, inst->result, 1, out);
                    any = true;
                }
            }
        }
    }
    free(consts.kind);
    free(consts.bits);
    if (changed != NULL) {
        *changed = any;
    }
    return true;
}

static bool pass_apply_use(size_t *uses, size_t count, uint32_t value,
                           int delta) {
    if (value == DUST_DIR_NO_VALUE || value >= count) {
        return false;
    }
    if (delta > 0) {
        uses[value] += (size_t)delta;
    } else {
        size_t amount = (size_t)(-delta);
        if (uses[value] < amount) {
            return false;
        }
        uses[value] -= amount;
    }
    return true;
}

static bool pass_adjust_uses(const DustDirInst *inst, size_t *uses,
                             size_t count, int delta) {
    size_t i;
    switch (inst->kind) {
        case DUST_DIR_INST_STORE:
            return pass_apply_use(uses, count, inst->as.store.value, delta);
        case DUST_DIR_INST_UNARY:
            return pass_apply_use(uses, count, inst->as.unary.operand, delta);
        case DUST_DIR_INST_BINARY:
            return pass_apply_use(uses, count, inst->as.binary.lhs, delta) &&
                   pass_apply_use(uses, count, inst->as.binary.rhs, delta);
        case DUST_DIR_INST_CALL:
            for (i = 0; i < inst->as.call.arg_count; i++) {
                if (!pass_apply_use(uses, count, inst->as.call.args[i], delta)) {
                    return false;
                }
            }
            return true;
        case DUST_DIR_INST_INDEX_LOAD:
            return pass_apply_use(uses, count, inst->as.index_load.index,
                                  delta);
        case DUST_DIR_INST_INDEX_STORE:
            return pass_apply_use(uses, count, inst->as.index_store.index,
                                  delta) &&
                   pass_apply_use(uses, count, inst->as.index_store.value,
                                  delta);
        case DUST_DIR_INST_SLICE:
            if (inst->as.slice.lo != DUST_DIR_NO_VALUE &&
                !pass_apply_use(uses, count, inst->as.slice.lo, delta)) {
                return false;
            }
            if (inst->as.slice.hi != DUST_DIR_NO_VALUE &&
                !pass_apply_use(uses, count, inst->as.slice.hi, delta)) {
                return false;
            }
            return true;
        case DUST_DIR_INST_ARRAY_LITERAL:
            for (i = 0; i < inst->as.array_lit.count; i++) {
                if (!pass_apply_use(uses, count,
                                    inst->as.array_lit.elements[i], delta)) {
                    return false;
                }
            }
            return true;
        case DUST_DIR_INST_CAST:
            return pass_apply_use(uses, count, inst->as.cast.operand, delta);
        case DUST_DIR_INST_STRUCT_LITERAL:
            for (i = 0; i < inst->as.struct_lit.count; i++) {
                if (!pass_apply_use(uses, count,
                                    inst->as.struct_lit.fields[i], delta)) {
                    return false;
                }
            }
            return true;
        case DUST_DIR_INST_FIELD_STORE:
            return pass_apply_use(uses, count, inst->as.field_store.value,
                                  delta);
        case DUST_DIR_INST_ENUM_MAKE:
            for (i = 0; i < inst->as.enum_make.count; i++) {
                if (!pass_apply_use(uses, count,
                                    inst->as.enum_make.fields[i], delta)) {
                    return false;
                }
            }
            return true;
        case DUST_DIR_INST_ENUM_TAG:
            return pass_apply_use(uses, count, inst->as.enum_tag.operand,
                                  delta);
        case DUST_DIR_INST_ENUM_PAYLOAD:
            return pass_apply_use(uses, count, inst->as.enum_payload.operand,
                                  delta);
        default:
            return true;
    }
}

static bool pass_remove_inst(DustDirBlock *block, size_t index, size_t *uses,
                             size_t count) {
    DustDirInst *inst = &block->insts[index];
    size_t tail;
    if (!pass_adjust_uses(inst, uses, count, -1)) {
        return false;
    }
    dir_inst_free(inst);
    tail = block->inst_count - index - 1;
    if (tail != 0) {
        memmove(&block->insts[index], &block->insts[index + 1],
                tail * sizeof(*block->insts));
    }
    block->inst_count--;
    memset(&block->insts[block->inst_count], 0, sizeof(DustDirInst));
    return true;
}

static bool pass_inst_removable(const DustDirInst *inst) {
    switch (inst->kind) {
        case DUST_DIR_INST_CONST_INT:
        case DUST_DIR_INST_CONST_BOOL:
        case DUST_DIR_INST_CONST_STR:
        case DUST_DIR_INST_LOAD:
        case DUST_DIR_INST_ARRAY_LITERAL:
        case DUST_DIR_INST_STRUCT_LITERAL:
        case DUST_DIR_INST_FIELD_LOAD:
        case DUST_DIR_INST_ENUM_MAKE:
        case DUST_DIR_INST_ENUM_TAG:
        case DUST_DIR_INST_ENUM_PAYLOAD:
            return true;
        case DUST_DIR_INST_UNARY:
        case DUST_DIR_INST_BINARY:
        case DUST_DIR_INST_CAST:
            return inst->traps == 0;
        default:
            return false;
    }
}

static bool pass_eliminate_redundant_stores(DustDirBlock *block, size_t *uses,
                                            size_t count, bool *changed) {
    size_t i = 0;
    while (i < block->inst_count) {
        DustDirInst *inst = &block->insts[i];
        if (inst->kind == DUST_DIR_INST_STORE) {
            uint32_t value = inst->as.store.value;
            size_t slot = inst->as.store.slot;
            size_t def_index = (size_t)-1;
            size_t j;
            bool clobbered = false;
            for (j = i; j > 0; j--) {
                if (block->insts[j - 1].result == value) {
                    def_index = j - 1;
                    break;
                }
            }
            if (def_index != (size_t)-1) {
                DustDirInst *def = &block->insts[def_index];
                if (def->kind == DUST_DIR_INST_LOAD &&
                    def->as.load.slot == slot) {
                    size_t k;
                    for (k = def_index + 1; k < i; k++) {
                        DustDirInst *mid = &block->insts[k];
                        if ((mid->kind == DUST_DIR_INST_STORE &&
                             mid->as.store.slot == slot) ||
                            (mid->kind == DUST_DIR_INST_INDEX_STORE &&
                             mid->as.index_store.slot == slot) ||
                            (mid->kind == DUST_DIR_INST_FIELD_STORE &&
                             mid->as.field_store.slot == slot)) {
                            clobbered = true;
                            break;
                        }
                    }
                    if (!clobbered) {
                        if (!pass_remove_inst(block, i, uses, count)) {
                            return false;
                        }
                        *changed = true;
                        continue;
                    }
                }
            }
        }
        i++;
    }
    return true;
}

static bool pass_dce_block(DustDirBlock *block, size_t *uses, size_t count,
                           bool *changed) {
    bool again;
    do {
        size_t i;
        again = false;
        for (i = 0; i < block->inst_count;) {
            DustDirInst *inst = &block->insts[i];
            if (inst->result != DUST_DIR_NO_VALUE && inst->result < count &&
                uses[inst->result] == 0 && pass_inst_removable(inst)) {
                if (!pass_remove_inst(block, i, uses, count)) {
                    return false;
                }
                *changed = true;
                again = true;
                continue;
            }
            i++;
        }
    } while (again);
    return true;
}

static bool pass_remap_ref(DustDiagnostics *diags, DustSpan span,
                           uint32_t *ref, const uint32_t *map, size_t count) {
    if (*ref == DUST_DIR_NO_VALUE) {
        return true;
    }
    if (*ref >= count || map[*ref] == DUST_DIR_NO_VALUE) {
        return pass_error(diags, span,
                          "pass removed value v%u that is still referenced",
                          *ref);
    }
    *ref = map[*ref];
    return true;
}

static bool pass_remove_values(DustDirFunction *fn, const bool *keep,
                               bool *changed, DustDiagnostics *diags) {
    uint32_t *map;
    size_t i;
    size_t new_count = 0;
    if (fn->value_count == 0) {
        return true;
    }
    map = (uint32_t *)calloc(fn->value_count, sizeof(*map));
    if (map == NULL) {
        return pass_error(diags, fn->span,
                          "out of memory while compacting DIR values");
    }
    for (i = 0; i < fn->value_count; i++) {
        if (keep[i]) {
            map[i] = (uint32_t)new_count++;
        } else {
            map[i] = DUST_DIR_NO_VALUE;
        }
    }
    if (new_count == fn->value_count) {
        free(map);
        return true;
    }
    for (i = 0; i < fn->param_count; i++) {
        if (!pass_remap_ref(diags, fn->params[i].span, &fn->params[i].value,
                            map, fn->value_count)) {
            free(map);
            return false;
        }
    }
    for (i = 0; i < fn->block_count; i++) {
        DustDirBlock *block = fn->blocks[i];
        size_t j;
        for (j = 0; j < block->inst_count; j++) {
            DustDirInst *inst = &block->insts[j];
            size_t k;
            if (!pass_remap_ref(diags, inst->span, &inst->result, map,
                                fn->value_count)) {
                free(map);
                return false;
            }
            switch (inst->kind) {
                case DUST_DIR_INST_STORE:
                    if (!pass_remap_ref(diags, inst->span,
                                        &inst->as.store.value, map,
                                        fn->value_count)) {
                        free(map);
                        return false;
                    }
                    break;
                case DUST_DIR_INST_UNARY:
                    if (!pass_remap_ref(diags, inst->span,
                                        &inst->as.unary.operand, map,
                                        fn->value_count)) {
                        free(map);
                        return false;
                    }
                    break;
                case DUST_DIR_INST_BINARY:
                    if (!pass_remap_ref(diags, inst->span,
                                        &inst->as.binary.lhs, map,
                                        fn->value_count) ||
                        !pass_remap_ref(diags, inst->span,
                                        &inst->as.binary.rhs, map,
                                        fn->value_count)) {
                        free(map);
                        return false;
                    }
                    break;
                case DUST_DIR_INST_CALL:
                    for (k = 0; k < inst->as.call.arg_count; k++) {
                        if (!pass_remap_ref(diags, inst->span,
                                            &inst->as.call.args[k], map,
                                            fn->value_count)) {
                            free(map);
                            return false;
                        }
                    }
                    break;
                case DUST_DIR_INST_INDEX_LOAD:
                    if (!pass_remap_ref(diags, inst->span,
                                        &inst->as.index_load.index, map,
                                        fn->value_count)) {
                        free(map);
                        return false;
                    }
                    break;
                case DUST_DIR_INST_INDEX_STORE:
                    if (!pass_remap_ref(diags, inst->span,
                                        &inst->as.index_store.index, map,
                                        fn->value_count) ||
                        !pass_remap_ref(diags, inst->span,
                                        &inst->as.index_store.value, map,
                                        fn->value_count)) {
                        free(map);
                        return false;
                    }
                    break;
                case DUST_DIR_INST_SLICE:
                    if (!pass_remap_ref(diags, inst->span,
                                        &inst->as.slice.lo, map,
                                        fn->value_count) ||
                        !pass_remap_ref(diags, inst->span,
                                        &inst->as.slice.hi, map,
                                        fn->value_count)) {
                        free(map);
                        return false;
                    }
                    break;
                case DUST_DIR_INST_ARRAY_LITERAL:
                    for (k = 0; k < inst->as.array_lit.count; k++) {
                        if (!pass_remap_ref(diags, inst->span,
                                            &inst->as.array_lit.elements[k],
                                            map, fn->value_count)) {
                            free(map);
                            return false;
                        }
                    }
                    break;
                case DUST_DIR_INST_CAST:
                    if (!pass_remap_ref(diags, inst->span,
                                        &inst->as.cast.operand, map,
                                        fn->value_count)) {
                        free(map);
                        return false;
                    }
                    break;
                case DUST_DIR_INST_STRUCT_LITERAL:
                    for (k = 0; k < inst->as.struct_lit.count; k++) {
                        if (!pass_remap_ref(diags, inst->span,
                                            &inst->as.struct_lit.fields[k],
                                            map, fn->value_count)) {
                            free(map);
                            return false;
                        }
                    }
                    break;
                case DUST_DIR_INST_FIELD_STORE:
                    if (!pass_remap_ref(diags, inst->span,
                                        &inst->as.field_store.value, map,
                                        fn->value_count)) {
                        free(map);
                        return false;
                    }
                    break;
                case DUST_DIR_INST_ENUM_MAKE:
                    for (k = 0; k < inst->as.enum_make.count; k++) {
                        if (!pass_remap_ref(diags, inst->span,
                                            &inst->as.enum_make.fields[k],
                                            map, fn->value_count)) {
                            free(map);
                            return false;
                        }
                    }
                    break;
                case DUST_DIR_INST_ENUM_TAG:
                    if (!pass_remap_ref(diags, inst->span,
                                        &inst->as.enum_tag.operand, map,
                                        fn->value_count)) {
                        free(map);
                        return false;
                    }
                    break;
                case DUST_DIR_INST_ENUM_PAYLOAD:
                    if (!pass_remap_ref(diags, inst->span,
                                        &inst->as.enum_payload.operand, map,
                                        fn->value_count)) {
                        free(map);
                        return false;
                    }
                    break;
                default:
                    break;
            }
        }
        if (!pass_remap_ref(diags, block->term_span, &block->term_value, map,
                            fn->value_count)) {
            free(map);
            return false;
        }
    }
    new_count = 0;
    for (i = 0; i < fn->value_count; i++) {
        if (keep[i]) {
            fn->values[new_count++] = fn->values[i];
        }
    }
    fn->value_count = new_count;
    free(map);
    if (changed != NULL) {
        *changed = true;
    }
    return true;
}

static bool pass_dce_function(DustDirFunction *fn, bool *changed,
                              DustDiagnostics *diags) {
    size_t n = fn->value_count != 0 ? fn->value_count : 1;
    size_t *uses = (size_t *)calloc(n, sizeof(*uses));
    bool *keep = (bool *)calloc(n, sizeof(*keep));
    size_t i;
    bool any = false;
    if (uses == NULL || keep == NULL) {
        free(uses);
        free(keep);
        return pass_error(diags, fn->span,
                          "out of memory during dead-code elimination");
    }
    for (i = 0; i < fn->block_count; i++) {
        DustDirBlock *block = fn->blocks[i];
        size_t j;
        for (j = 0; j < block->inst_count; j++) {
            if (!pass_adjust_uses(&block->insts[j], uses, n, 1)) {
                free(uses);
                free(keep);
                return pass_error(diags, block->insts[j].span,
                                  "invalid value reference during DCE");
            }
        }
        if ((block->term_kind == DUST_DIR_TERM_RETURN ||
             block->term_kind == DUST_DIR_TERM_BRANCH) &&
            block->term_value != DUST_DIR_NO_VALUE) {
            if (!pass_apply_use(uses, n, block->term_value, 1)) {
                free(uses);
                free(keep);
                return pass_error(diags, block->term_span,
                                  "invalid terminator value during DCE");
            }
        }
    }
    for (i = 0; i < fn->block_count; i++) {
        if (!pass_eliminate_redundant_stores(fn->blocks[i], uses, n, &any)) {
            free(uses);
            free(keep);
            return pass_error(diags, fn->span,
                              "failed to remove redundant self-store");
        }
    }
    for (i = 0; i < fn->block_count; i++) {
        if (!pass_dce_block(fn->blocks[i], uses, n, &any)) {
            free(uses);
            free(keep);
            return pass_error(diags, fn->span,
                              "failed to eliminate dead instructions");
        }
    }
    for (i = 0; i < fn->param_count; i++) {
        if (fn->params[i].value < n) {
            keep[fn->params[i].value] = true;
        }
    }
    for (i = 0; i < fn->block_count; i++) {
        DustDirBlock *block = fn->blocks[i];
        size_t j;
        for (j = 0; j < block->inst_count; j++) {
            uint32_t result = block->insts[j].result;
            if (result != DUST_DIR_NO_VALUE && result < n) {
                keep[result] = true;
            }
        }
    }
    free(uses);
    if (!pass_remove_values(fn, keep, &any, diags)) {
        free(keep);
        return false;
    }
    free(keep);
    if (changed != NULL) {
        *changed = any;
    }
    return true;
}

static bool pass_remove_unreachable_function(DustDirFunction *fn,
                                             bool *changed,
                                             DustDiagnostics *diags) {
    bool *reach;
    bool *keep_values;
    bool *keep_blocks;
    uint32_t *block_map;
    uint32_t *stack;
    size_t stack_count = 0;
    size_t i;
    size_t new_count = 0;
    bool any = false;
    if (fn->block_count == 0) {
        return true;
    }
    reach = (bool *)calloc(fn->block_count, sizeof(*reach));
    keep_blocks = (bool *)calloc(fn->block_count, sizeof(*keep_blocks));
    block_map = (uint32_t *)calloc(fn->block_count, sizeof(*block_map));
    stack = (uint32_t *)calloc(fn->block_count, sizeof(*stack));
    if (reach == NULL || keep_blocks == NULL || block_map == NULL ||
        stack == NULL) {
        free(reach);
        free(keep_blocks);
        free(block_map);
        free(stack);
        return pass_error(diags, fn->span,
                          "out of memory during unreachable-block removal");
    }
    reach[0] = true;
    stack[stack_count++] = 0;
    while (stack_count != 0) {
        uint32_t id = stack[--stack_count];
        DustDirBlock *block = fn->blocks[id];
        uint32_t targets[2];
        size_t target_count = 0;
        switch (block->term_kind) {
            case DUST_DIR_TERM_JUMP:
                targets[target_count++] = block->term_target;
                break;
            case DUST_DIR_TERM_BRANCH:
                targets[target_count++] = block->term_target;
                targets[target_count++] = block->term_target2;
                break;
            default:
                break;
        }
        for (i = 0; i < target_count; i++) {
            if (targets[i] >= fn->block_count) {
                free(reach);
                free(keep_blocks);
                free(block_map);
                free(stack);
                return pass_error(diags, block->term_span,
                                  "block b%u targets invalid block b%u",
                                  id, targets[i]);
            }
            if (!reach[targets[i]]) {
                reach[targets[i]] = true;
                stack[stack_count++] = targets[i];
            }
        }
    }
    for (i = 0; i < fn->block_count; i++) {
        if (reach[i]) {
            block_map[i] = (uint32_t)new_count;
            keep_blocks[i] = true;
            new_count++;
        } else {
            block_map[i] = DUST_DIR_NO_BLOCK;
            any = true;
        }
    }
    if (!any) {
        free(reach);
        free(keep_blocks);
        free(block_map);
        free(stack);
        if (changed != NULL) {
            *changed = false;
        }
        return true;
    }
    for (i = 0; i < fn->block_count; i++) {
        if (!reach[i]) {
            continue;
        }
        fn->blocks[i]->id = block_map[i];
        if (fn->blocks[i]->term_kind == DUST_DIR_TERM_JUMP) {
            fn->blocks[i]->term_target =
                block_map[fn->blocks[i]->term_target];
        } else if (fn->blocks[i]->term_kind == DUST_DIR_TERM_BRANCH) {
            fn->blocks[i]->term_target =
                block_map[fn->blocks[i]->term_target];
            fn->blocks[i]->term_target2 =
                block_map[fn->blocks[i]->term_target2];
        }
    }
    keep_values = (bool *)calloc(fn->value_count != 0 ? fn->value_count : 1,
                                 sizeof(*keep_values));
    if (keep_values == NULL) {
        free(reach);
        free(keep_blocks);
        free(block_map);
        free(stack);
        return pass_error(diags, fn->span,
                          "out of memory while pruning DIR values");
    }
    for (i = 0; i < fn->value_count; i++) {
        if (fn->values[i].block != DUST_DIR_NO_BLOCK &&
            fn->values[i].block < fn->block_count &&
            reach[fn->values[i].block]) {
            keep_values[i] = true;
            fn->values[i].block = block_map[fn->values[i].block];
        }
    }
    new_count = 0;
    for (i = 0; i < fn->block_count; i++) {
        if (reach[i]) {
            fn->blocks[new_count++] = fn->blocks[i];
        } else {
            dir_block_free(fn->blocks[i]);
        }
    }
    fn->block_count = new_count;
    free(reach);
    free(keep_blocks);
    free(block_map);
    free(stack);
    if (!pass_remove_values(fn, keep_values, &any, diags)) {
        free(keep_values);
        return false;
    }
    free(keep_values);
    if (changed != NULL) {
        *changed = any;
    }
    return true;
}

static bool pass_for_program(DustDirProgram *program, bool *changed,
                             DustDiagnostics *diags,
                             bool (*pass)(DustDirFunction *, bool *,
                                          DustDiagnostics *)) {
    size_t i;
    bool any = false;
    if (program == NULL || diags == NULL) {
        return false;
    }
    for (i = 0; i < program->count; i++) {
        bool fn_changed = false;
        if (program->functions[i]->is_extern) {
            continue;
        }
        if (!pass(program->functions[i], &fn_changed, diags)) {
            return false;
        }
        any = any || fn_changed;
    }
    if (changed != NULL) {
        *changed = any;
    }
    return true;
}

bool dust_dir_fold_constants(DustDirProgram *program, bool *changed,
                             DustDiagnostics *diags) {
    return pass_for_program(program, changed, diags, pass_fold_function);
}

bool dust_dir_remove_unreachable_blocks(DustDirProgram *program, bool *changed,
                                        DustDiagnostics *diags) {
    return pass_for_program(program, changed, diags,
                            pass_remove_unreachable_function);
}

bool dust_dir_eliminate_dead_code(DustDirProgram *program, bool *changed,
                                  DustDiagnostics *diags) {
    return pass_for_program(program, changed, diags, pass_dce_function);
}

bool dust_dir_run_passes(DustDirProgram *program, DustDiagnostics *diags) {
    static bool (*const passes[])(DustDirProgram *, bool *,
                                  DustDiagnostics *) = {
        dust_dir_fold_constants,
        dust_dir_remove_unreachable_blocks,
        dust_dir_eliminate_dead_code
    };
    size_t i;
    bool changed = false;
    if (program == NULL || diags == NULL) {
        return false;
    }
    if (!dust_dir_verify_program(program, diags)) {
        return false;
    }
    for (i = 0; i < sizeof(passes) / sizeof(passes[0]); i++) {
        if (!passes[i](program, &changed, diags)) {
            return false;
        }
        if (!dust_dir_verify_program(program, diags)) {
            return false;
        }
    }
    return true;
}
