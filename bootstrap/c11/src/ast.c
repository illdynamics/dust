#include <dust/ast.h>
#include <dust/util.h>

#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void *node_alloc(size_t size) {
    void *ptr = dust_alloc_array(1, size);
    if (ptr != NULL) {
        memset(ptr, 0, size);
    }
    return ptr;
}

DustType *dust_type_new(DustTypeKind kind, DustSpan span) {
    DustType *type = node_alloc(sizeof(*type));
    if (type != NULL) {
        type->kind = kind;
        type->span = span;
    }
    return type;
}

DustExpr *dust_expr_new(DustExprKind kind, DustSpan span) {
    DustExpr *expr = node_alloc(sizeof(*expr));
    if (expr != NULL) {
        expr->kind = kind;
        expr->span = span;
    }
    return expr;
}

DustStmt *dust_stmt_new(DustStmtKind kind, DustSpan span) {
    DustStmt *stmt = node_alloc(sizeof(*stmt));
    if (stmt != NULL) {
        stmt->kind = kind;
        stmt->span = span;
    }
    return stmt;
}

DustBlock *dust_block_new(DustSpan span) {
    DustBlock *block = node_alloc(sizeof(*block));
    if (block != NULL) {
        block->span = span;
    }
    return block;
}

DustItem *dust_item_new(DustItemKind kind, DustSpan span) {
    DustItem *item = node_alloc(sizeof(*item));
    if (item != NULL) {
        item->kind = kind;
        item->span = span;
    }
    return item;
}

DustFile *dust_file_new(DustSpan span) {
    DustFile *file = node_alloc(sizeof(*file));
    if (file != NULL) {
        file->span = span;
    }
    return file;
}

void dust_type_free(DustType *type) {
    if (type == NULL) {
        return;
    }
    free(type->name);
    dust_type_free(type->elem);
    free(type);
}

void dust_expr_free(DustExpr *expr) {
    size_t i;
    if (expr == NULL) {
        return;
    }
    switch (expr->kind) {
        case DUST_EXPR_INT:
        case DUST_EXPR_BOOL:
            break;
        case DUST_EXPR_FLOAT:
            free(expr->as.float_lit.text);
            break;
        case DUST_EXPR_STRING:
            free(expr->as.string_lit.bytes);
            break;
        case DUST_EXPR_CHAR:
            free(expr->as.char_lit.bytes);
            break;
        case DUST_EXPR_IDENT:
            free(expr->as.ident.name);
            break;
        case DUST_EXPR_UNARY:
            dust_expr_free(expr->as.unary.operand);
            break;
        case DUST_EXPR_BINARY:
            dust_expr_free(expr->as.binary.lhs);
            dust_expr_free(expr->as.binary.rhs);
            break;
        case DUST_EXPR_ASSIGN:
            dust_expr_free(expr->as.assign.target);
            dust_expr_free(expr->as.assign.value);
            break;
        case DUST_EXPR_CALL:
            dust_expr_free(expr->as.call.callee);
            for (i = 0; i < expr->as.call.arg_count; i++) {
                dust_expr_free(expr->as.call.args[i]);
            }
            free(expr->as.call.args);
            break;
        case DUST_EXPR_FIELD:
            dust_expr_free(expr->as.field.base);
            free(expr->as.field.field);
            break;
        case DUST_EXPR_INDEX:
            dust_expr_free(expr->as.index.base);
            dust_expr_free(expr->as.index.index);
            break;
        case DUST_EXPR_SLICE:
            dust_expr_free(expr->as.slice.base);
            dust_expr_free(expr->as.slice.lo);
            dust_expr_free(expr->as.slice.hi);
            break;
        case DUST_EXPR_CAST:
            dust_expr_free(expr->as.cast.operand);
            dust_type_free(expr->as.cast.type);
            break;
        case DUST_EXPR_GROUP:
            dust_expr_free(expr->as.group.inner);
            break;
        case DUST_EXPR_BLOCK:
            dust_block_free(expr->as.block.block);
            break;
        case DUST_EXPR_ARRAY:
            for (i = 0; i < expr->as.array.count; i++) {
                dust_expr_free(expr->as.array.elements[i]);
            }
            free(expr->as.array.elements);
            break;
        case DUST_EXPR_STRUCT_LIT:
            free(expr->as.struct_lit.type_name);
            for (i = 0; i < expr->as.struct_lit.count; i++) {
                free(expr->as.struct_lit.field_names[i]);
                dust_expr_free(expr->as.struct_lit.values[i]);
            }
            free(expr->as.struct_lit.field_names);
            free(expr->as.struct_lit.values);
            break;
        case DUST_EXPR_ENUM_CTOR:
            free(expr->as.enum_ctor.type_name);
            free(expr->as.enum_ctor.variant_name);
            for (i = 0; i < expr->as.enum_ctor.payload_count; i++) {
                dust_expr_free(expr->as.enum_ctor.payload_values[i]);
            }
            free(expr->as.enum_ctor.payload_values);
            break;
        case DUST_EXPR_TRY:
            dust_expr_free(expr->as.try_expr.operand);
            break;
        default:
            break;
    }
    free(expr);
}

void dust_stmt_free(DustStmt *stmt) {
    if (stmt == NULL) {
        return;
    }
    switch (stmt->kind) {
        case DUST_STMT_LET:
        case DUST_STMT_VAR:
            free(stmt->as.binding.name);
            dust_type_free(stmt->as.binding.type);
            dust_expr_free(stmt->as.binding.init);
            break;
        case DUST_STMT_RETURN:
            dust_expr_free(stmt->as.ret.value);
            break;
        case DUST_STMT_EXPR:
            dust_expr_free(stmt->as.expr.value);
            break;
        case DUST_STMT_IF:
            dust_expr_free(stmt->as.if_stmt.condition);
            dust_block_free(stmt->as.if_stmt.then_block);
            dust_stmt_free(stmt->as.if_stmt.else_branch);
            break;
        case DUST_STMT_WHILE:
            dust_expr_free(stmt->as.while_stmt.condition);
            dust_block_free(stmt->as.while_stmt.body);
            break;
        case DUST_STMT_LOOP:
            dust_block_free(stmt->as.loop_stmt.body);
            break;
        case DUST_STMT_BLOCK:
            dust_block_free(stmt->as.block_stmt.block);
            break;
        case DUST_STMT_BREAK:
        case DUST_STMT_CONTINUE:
        case DUST_STMT_EMPTY:
            break;
        case DUST_STMT_MATCH: {
            size_t i;
            dust_expr_free(stmt->as.match_stmt.scrutinee);
            for (i = 0; i < stmt->as.match_stmt.arm_count; i++) {
                DustMatchArm *arm = &stmt->as.match_stmt.arms[i];
                size_t j;
                free(arm->enum_name);
                free(arm->variant_name);
                for (j = 0; j < arm->binding_count; j++) {
                    free(arm->binding_names[j]);
                }
                free(arm->binding_names);
                dust_block_free(arm->body);
            }
            free(stmt->as.match_stmt.arms);
            break;
        }
        default:
            break;
    }
    free(stmt);
}

void dust_block_free(DustBlock *block) {
    size_t i;
    if (block == NULL) {
        return;
    }
    for (i = 0; i < block->count; i++) {
        dust_stmt_free(block->items[i]);
    }
    free(block->items);
    free(block);
}

static void free_variant(DustVariant *variant) {
    size_t i;
    free(variant->name);
    for (i = 0; i < variant->payload_count; i++) {
        dust_type_free(variant->payload[i]);
    }
    free(variant->payload);
}

void dust_item_free(DustItem *item) {
    size_t i;
    if (item == NULL) {
        return;
    }
    switch (item->kind) {
        case DUST_ITEM_FN:
        case DUST_ITEM_EXTERN:
            free(item->as.fn.name);
            for (i = 0; i < item->as.fn.param_count; i++) {
                free(item->as.fn.params[i].name);
                dust_type_free(item->as.fn.params[i].type);
            }
            free(item->as.fn.params);
            dust_type_free(item->as.fn.return_type);
            dust_block_free(item->as.fn.body);
            break;
        case DUST_ITEM_STRUCT:
            free(item->as.struct_decl.name);
            for (i = 0; i < item->as.struct_decl.field_count; i++) {
                free(item->as.struct_decl.fields[i].name);
                dust_type_free(item->as.struct_decl.fields[i].type);
            }
            free(item->as.struct_decl.fields);
            break;
        case DUST_ITEM_ENUM:
            free(item->as.enum_decl.name);
            for (i = 0; i < item->as.enum_decl.variant_count; i++) {
                free_variant(&item->as.enum_decl.variants[i]);
            }
            free(item->as.enum_decl.variants);
            break;
        case DUST_ITEM_CONST:
            free(item->as.const_decl.name);
            dust_type_free(item->as.const_decl.type);
            dust_expr_free(item->as.const_decl.value);
            break;
        case DUST_ITEM_EFFECT:
            free(item->as.effect_decl.name);
            break;
        default:
            break;
    }
    free(item);
}

void dust_file_free(DustFile *file) {
    size_t i;
    if (file == NULL) {
        return;
    }
    free(file->module_name);
    for (i = 0; i < file->import_count; i++) {
        if (file->imports[i] != NULL) {
            free(file->imports[i]->name);
            free(file->imports[i]);
        }
    }
    free(file->imports);
    for (i = 0; i < file->count; i++) {
        dust_item_free(file->items[i]);
    }
    free(file->items);
    free(file);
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

static bool append_span(DustStrBuf *out, DustSpan span) {
    return dust_sb_appendf(out, " @%zu..%zu", span.start, span.end);
}

static bool dump_bytes(DustStrBuf *out, const char *bytes, size_t len) {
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
                if (c < 0x20U || c >= 0x7FU) {
                    if (!dust_sb_appendf(out, "\\x%02X", (unsigned)c)) return false;
                } else if (!dust_sb_append_char(out, (char)c)) {
                    return false;
                }
                break;
        }
    }
    return dust_sb_append_char(out, '"');
}

static bool dump_type_inner(DustStrBuf *out, const DustType *type) {
    if (type == NULL) {
        return dust_sb_append_cstr(out, "()");
    }
    switch (type->kind) {
        case DUST_TYPE_UNIT:
            return dust_sb_append_cstr(out, "()");
        case DUST_TYPE_NAMED:
            return dust_sb_append_cstr(out, type->name != NULL ? type->name : "?");
        case DUST_TYPE_ARRAY:
            if (!dust_sb_append_char(out, '[') ||
                !dump_type_inner(out, type->elem) ||
                !dust_sb_appendf(out, "; %" PRIu64 "]", type->array_len)) {
                return false;
            }
            return true;
        case DUST_TYPE_SLICE:
            return dust_sb_append_char(out, '[') &&
                   dump_type_inner(out, type->elem) &&
                   dust_sb_append_char(out, ']');
        case DUST_TYPE_REFERENCE:
            return dust_sb_append_cstr(out, type->is_mut ? "&mut " : "&") &&
                   dump_type_inner(out, type->elem);
        default:
            return dust_sb_append_cstr(out, "?");
    }
}

bool dust_ast_dump_type(const DustType *type, DustStrBuf *out) {
    return dump_type_inner(out, type);
}

static bool dump_expr(const DustExpr *expr, size_t depth, DustStrBuf *out);
static bool dump_block(const DustBlock *block, size_t depth, DustStrBuf *out);

static bool dump_expr(const DustExpr *expr, size_t depth, DustStrBuf *out) {
    size_t i;
    if (!append_indent(out, depth)) {
        return false;
    }
    if (expr == NULL) {
        return dust_sb_append_cstr(out, "<null>\n");
    }
    switch (expr->kind) {
        case DUST_EXPR_INT:
            if (!dust_sb_appendf(out, "int %" PRIu64 " radix=%u",
                                 expr->as.int_lit.value,
                                 expr->as.int_lit.radix)) {
                return false;
            }
            break;
        case DUST_EXPR_FLOAT:
            if (!dust_sb_appendf(out, "float %s",
                                 expr->as.float_lit.text != NULL
                                     ? expr->as.float_lit.text
                                     : "?")) {
                return false;
            }
            break;
        case DUST_EXPR_STRING:
            if (!dust_sb_append_cstr(out, "string ") ||
                !dump_bytes(out, expr->as.string_lit.bytes,
                            expr->as.string_lit.len)) {
                return false;
            }
            break;
        case DUST_EXPR_CHAR:
            if (!dust_sb_append_cstr(out, "char ") ||
                !dump_bytes(out, expr->as.char_lit.bytes,
                            expr->as.char_lit.len)) {
                return false;
            }
            break;
        case DUST_EXPR_BOOL:
            if (!dust_sb_appendf(out, "bool %s",
                                 expr->as.bool_lit.value ? "true" : "false")) {
                return false;
            }
            break;
        case DUST_EXPR_IDENT:
            if (!dust_sb_appendf(out, "ident %s", expr->as.ident.name)) {
                return false;
            }
            break;
        case DUST_EXPR_UNARY:
            if (!dust_sb_appendf(out, "unary %s%s",
                                 expr->as.unary.is_mut ? "mut " : "",
                                 dust_token_kind_name(expr->as.unary.op))) {
                return false;
            }
            break;
        case DUST_EXPR_BINARY:
            if (!dust_sb_appendf(out, "binary %s",
                                 dust_token_kind_name(expr->as.binary.op))) {
                return false;
            }
            break;
        case DUST_EXPR_ASSIGN:
            if (!dust_sb_appendf(out, "assign %s",
                                 dust_token_kind_name(expr->as.assign.op))) {
                return false;
            }
            break;
        case DUST_EXPR_CALL:
            if (!dust_sb_append_cstr(out, "call")) {
                return false;
            }
            break;
        case DUST_EXPR_FIELD:
            if (!dust_sb_appendf(out, "field %s", expr->as.field.field)) {
                return false;
            }
            break;
        case DUST_EXPR_INDEX:
            if (!dust_sb_append_cstr(out, "index")) {
                return false;
            }
            break;
        case DUST_EXPR_SLICE:
            if (!dust_sb_appendf(out, "slice lo=%s hi=%s",
                                 expr->as.slice.lo != NULL ? "yes" : "open",
                                 expr->as.slice.hi != NULL ? "yes" : "open")) {
                return false;
            }
            break;
        case DUST_EXPR_CAST:
            if (!dust_sb_append_cstr(out, "cast")) {
                return false;
            }
            break;
        case DUST_EXPR_GROUP:
            if (!dust_sb_append_cstr(out, "group")) {
                return false;
            }
            break;
        case DUST_EXPR_BLOCK:
            if (!dust_sb_append_cstr(out, "block-expression")) {
                return false;
            }
            break;
        case DUST_EXPR_ARRAY:
            if (!dust_sb_append_cstr(out, "array-literal")) {
                return false;
            }
            break;
        case DUST_EXPR_STRUCT_LIT:
            if (!dust_sb_appendf(out, "struct-literal %s fields=%zu",
                                 expr->as.struct_lit.type_name != NULL
                                     ? expr->as.struct_lit.type_name
                                     : "?",
                                 expr->as.struct_lit.count)) {
                return false;
            }
            break;
        case DUST_EXPR_ENUM_CTOR:
            if (!dust_sb_appendf(out, "enum-ctor %s::%s payloads=%zu",
                                 expr->as.enum_ctor.type_name != NULL
                                     ? expr->as.enum_ctor.type_name
                                     : "?",
                                 expr->as.enum_ctor.variant_name != NULL
                                     ? expr->as.enum_ctor.variant_name
                                     : "?",
                                 expr->as.enum_ctor.payload_count)) {
                return false;
            }
            break;
        case DUST_EXPR_TRY:
            if (!dust_sb_append_cstr(out, "try")) {
                return false;
            }
            break;
        default:
            if (!dust_sb_append_cstr(out, "<unknown-expr>")) {
                return false;
            }
            break;
    }
    if (!append_span(out, expr->span) || !dust_sb_append_char(out, '\n')) {
        return false;
    }
    switch (expr->kind) {
        case DUST_EXPR_UNARY:
            return dump_expr(expr->as.unary.operand, depth + 1, out);
        case DUST_EXPR_BINARY:
            return dump_expr(expr->as.binary.lhs, depth + 1, out) &&
                   dump_expr(expr->as.binary.rhs, depth + 1, out);
        case DUST_EXPR_ASSIGN:
            return dump_expr(expr->as.assign.target, depth + 1, out) &&
                   dump_expr(expr->as.assign.value, depth + 1, out);
        case DUST_EXPR_CALL:
            if (!dump_expr(expr->as.call.callee, depth + 1, out)) {
                return false;
            }
            for (i = 0; i < expr->as.call.arg_count; i++) {
                if (!dump_expr(expr->as.call.args[i], depth + 1, out)) {
                    return false;
                }
            }
            return true;
        case DUST_EXPR_FIELD:
            return dump_expr(expr->as.field.base, depth + 1, out);
        case DUST_EXPR_INDEX:
            return dump_expr(expr->as.index.base, depth + 1, out) &&
                   dump_expr(expr->as.index.index, depth + 1, out);
        case DUST_EXPR_SLICE:
            if (!dump_expr(expr->as.slice.base, depth + 1, out)) {
                return false;
            }
            if (expr->as.slice.lo != NULL &&
                !dump_expr(expr->as.slice.lo, depth + 1, out)) {
                return false;
            }
            if (expr->as.slice.hi != NULL &&
                !dump_expr(expr->as.slice.hi, depth + 1, out)) {
                return false;
            }
            return true;
        case DUST_EXPR_CAST:
            return dump_expr(expr->as.cast.operand, depth + 1, out);
        case DUST_EXPR_TRY:
            return dump_expr(expr->as.try_expr.operand, depth + 1, out);
        case DUST_EXPR_GROUP:
            return dump_expr(expr->as.group.inner, depth + 1, out);
        case DUST_EXPR_BLOCK:
            return dump_block(expr->as.block.block, depth + 1, out);
        case DUST_EXPR_ARRAY:
            for (i = 0; i < expr->as.array.count; i++) {
                if (!dump_expr(expr->as.array.elements[i], depth + 1, out)) {
                    return false;
                }
            }
            return true;
        case DUST_EXPR_STRUCT_LIT:
            for (i = 0; i < expr->as.struct_lit.count; i++) {
                if (!append_indent(out, depth + 1) ||
                    !dust_sb_appendf(out, "field %s\n",
                                     expr->as.struct_lit.field_names[i] != NULL
                                         ? expr->as.struct_lit.field_names[i]
                                         : "?") ||
                    !dump_expr(expr->as.struct_lit.values[i], depth + 2, out)) {
                    return false;
                }
            }
            return true;
        default:
            return true;
    }
}

static bool dump_stmt(const DustStmt *stmt, size_t depth, DustStrBuf *out) {
    if (!append_indent(out, depth)) {
        return false;
    }
    switch (stmt->kind) {
        case DUST_STMT_LET:
        case DUST_STMT_VAR:
            if (!dust_sb_append_cstr(out, stmt->kind == DUST_STMT_LET ? "let " : "var ") ||
                !dust_sb_append_cstr(out, stmt->as.binding.name)) {
                return false;
            }
            if (stmt->as.binding.type != NULL) {
                if (!dust_sb_append_cstr(out, ": ") ||
                    !dump_type_inner(out, stmt->as.binding.type)) {
                    return false;
                }
            }
            if (!append_span(out, stmt->span) || !dust_sb_append_char(out, '\n')) {
                return false;
            }
            return dump_expr(stmt->as.binding.init, depth + 1, out);
        case DUST_STMT_RETURN:
            if (!dust_sb_append_cstr(out, "return") ||
                !append_span(out, stmt->span) ||
                !dust_sb_append_char(out, '\n')) {
                return false;
            }
            if (stmt->as.ret.value != NULL) {
                return dump_expr(stmt->as.ret.value, depth + 1, out);
            }
            return true;
        case DUST_STMT_EXPR:
            if (!dust_sb_append_cstr(out, "expr-stmt") ||
                !append_span(out, stmt->span) ||
                !dust_sb_append_char(out, '\n')) {
                return false;
            }
            return dump_expr(stmt->as.expr.value, depth + 1, out);
        case DUST_STMT_IF:
            if (!dust_sb_append_cstr(out, "if") ||
                !append_span(out, stmt->span) || !dust_sb_append_char(out, '\n')) {
                return false;
            }
            if (!dump_expr(stmt->as.if_stmt.condition, depth + 1, out) ||
                !dump_block(stmt->as.if_stmt.then_block, depth + 1, out)) {
                return false;
            }
            if (stmt->as.if_stmt.else_branch != NULL) {
                return dump_stmt(stmt->as.if_stmt.else_branch, depth + 1, out);
            }
            return true;
        case DUST_STMT_WHILE:
            if (!dust_sb_append_cstr(out, "while") ||
                !append_span(out, stmt->span) || !dust_sb_append_char(out, '\n')) {
                return false;
            }
            return dump_expr(stmt->as.while_stmt.condition, depth + 1, out) &&
                   dump_block(stmt->as.while_stmt.body, depth + 1, out);
        case DUST_STMT_LOOP:
            if (!dust_sb_append_cstr(out, "loop") ||
                !append_span(out, stmt->span) || !dust_sb_append_char(out, '\n')) {
                return false;
            }
            return dump_block(stmt->as.loop_stmt.body, depth + 1, out);
        case DUST_STMT_BLOCK:
            if (!dust_sb_append_cstr(out, "block-stmt") ||
                !append_span(out, stmt->span) || !dust_sb_append_char(out, '\n')) {
                return false;
            }
            return dump_block(stmt->as.block_stmt.block, depth + 1, out);
        case DUST_STMT_BREAK:
            return dust_sb_append_cstr(out, "break") && append_span(out, stmt->span) &&
                   dust_sb_append_char(out, '\n');
        case DUST_STMT_CONTINUE:
            return dust_sb_append_cstr(out, "continue") && append_span(out, stmt->span) &&
                   dust_sb_append_char(out, '\n');
        case DUST_STMT_EMPTY:
            return dust_sb_append_cstr(out, "empty") && append_span(out, stmt->span) &&
                   dust_sb_append_char(out, '\n');
        case DUST_STMT_MATCH: {
            size_t i;
            if (!dust_sb_append_cstr(out, "match") ||
                !append_span(out, stmt->span) ||
                !dust_sb_append_char(out, '\n')) {
                return false;
            }
            if (!dump_expr(stmt->as.match_stmt.scrutinee, depth + 1, out)) {
                return false;
            }
            for (i = 0; i < stmt->as.match_stmt.arm_count; i++) {
                const DustMatchArm *arm = &stmt->as.match_stmt.arms[i];
                size_t j;
                if (!append_indent(out, depth + 1) ||
                    !dust_sb_appendf(out, "arm %s::%s bindings=%zu\n",
                                     arm->enum_name != NULL ? arm->enum_name : "?",
                                     arm->variant_name != NULL ? arm->variant_name : "?",
                                     arm->binding_count)) {
                    return false;
                }
                for (j = 0; j < arm->binding_count; j++) {
                    if (!append_indent(out, depth + 2) ||
                        !dust_sb_appendf(out, "bind %s\n",
                                         arm->binding_names[j] != NULL
                                             ? arm->binding_names[j]
                                             : "?")) {
                        return false;
                    }
                }
                if (!dump_block(arm->body, depth + 2, out)) {
                    return false;
                }
            }
            return true;
        }
        default:
            return dust_sb_append_cstr(out, "<unknown-stmt>\n");
    }
}

static bool dump_block(const DustBlock *block, size_t depth, DustStrBuf *out) {
    size_t i;
    if (!append_indent(out, depth)) {
        return false;
    }
    if (!dust_sb_append_cstr(out, "block") || !append_span(out, block->span) ||
        !dust_sb_append_char(out, '\n')) {
        return false;
    }
    for (i = 0; i < block->count; i++) {
        if (!dump_stmt(block->items[i], depth + 1, out)) {
            return false;
        }
    }
    return true;
}

static bool dump_item(const DustItem *item, size_t depth, DustStrBuf *out) {
    size_t i;
    if (!append_indent(out, depth)) {
        return false;
    }
    switch (item->kind) {
        case DUST_ITEM_FN:
            if (!dust_sb_appendf(out, "%s %s pub=%s",
                                 item->kind == DUST_ITEM_EXTERN ? "extern fn"
                                                                : "fn",
                                 item->as.fn.name,
                                 item->is_pub ? "yes" : "no") ||
                !append_span(out, item->span) ||
                !dust_sb_append_char(out, '\n')) {
                return false;
            }
            for (i = 0; i < item->as.fn.param_count; i++) {
                const DustParam *param = &item->as.fn.params[i];
                if (!append_indent(out, depth + 1) ||
                    !dust_sb_appendf(out, "param %s: %s", param->name,
                                     param->is_own ? "own " : "") ||
                    !dump_type_inner(out, param->type) ||
                    !append_span(out, param->span) ||
                    !dust_sb_append_char(out, '\n')) {
                    return false;
                }
            }
            if (!append_indent(out, depth + 1) ||
                !dust_sb_append_cstr(out, "return ") ||
                !dump_type_inner(out, item->as.fn.return_type) ||
                !dust_sb_append_char(out, '\n')) {
                return false;
            }
            if (item->kind == DUST_ITEM_EXTERN) {
                return true;
            }
            return dump_block(item->as.fn.body, depth + 1, out);
        case DUST_ITEM_STRUCT:
            if (!dust_sb_appendf(out, "struct %s pub=%s",
                                 item->as.struct_decl.name,
                                 item->is_pub ? "yes" : "no") ||
                !append_span(out, item->span) ||
                !dust_sb_append_char(out, '\n')) {
                return false;
            }
            for (i = 0; i < item->as.struct_decl.field_count; i++) {
                const DustField *field = &item->as.struct_decl.fields[i];
                if (!append_indent(out, depth + 1) ||
                    !dust_sb_appendf(out, "field %s: ", field->name) ||
                    !dump_type_inner(out, field->type) ||
                    !append_span(out, field->span) ||
                    !dust_sb_append_char(out, '\n')) {
                    return false;
                }
            }
            return true;
        case DUST_ITEM_ENUM:
            if (!dust_sb_appendf(out, "enum %s pub=%s",
                                 item->as.enum_decl.name,
                                 item->is_pub ? "yes" : "no") ||
                !append_span(out, item->span) ||
                !dust_sb_append_char(out, '\n')) {
                return false;
            }
            for (i = 0; i < item->as.enum_decl.variant_count; i++) {
                const DustVariant *variant = &item->as.enum_decl.variants[i];
                size_t j;
                if (!append_indent(out, depth + 1) ||
                    !dust_sb_appendf(out, "variant %s", variant->name) ||
                    !append_span(out, variant->span)) {
                    return false;
                }
                for (j = 0; j < variant->payload_count; j++) {
                    if (!dust_sb_append_char(out, ' ') ||
                        !dump_type_inner(out, variant->payload[j])) {
                        return false;
                    }
                }
                if (!dust_sb_append_char(out, '\n')) {
                    return false;
                }
            }
            return true;
        case DUST_ITEM_CONST:
            if (!dust_sb_appendf(out, "const %s pub=%s",
                                 item->as.const_decl.name,
                                 item->is_pub ? "yes" : "no") ||
                !append_span(out, item->span) ||
                !dust_sb_append_char(out, '\n')) {
                return false;
            }
            if (!append_indent(out, depth + 1) ||
                !dust_sb_append_cstr(out, "type ") ||
                !dump_type_inner(out, item->as.const_decl.type) ||
                !dust_sb_append_char(out, '\n')) {
                return false;
            }
            return dump_expr(item->as.const_decl.value, depth + 1, out);
        case DUST_ITEM_EFFECT:
            if (!dust_sb_appendf(out, "effect %s pub=%s",
                                 item->as.effect_decl.name,
                                 item->is_pub ? "yes" : "no") ||
                !append_span(out, item->span) ||
                !dust_sb_append_char(out, '\n')) {
                return false;
            }
            return true;
        default:
            return dust_sb_append_cstr(out, "<unknown-item>\n");
    }
}

bool dust_ast_dump_file(const DustFile *file, DustStrBuf *out) {
    size_t i;
    if (!append_indent(out, 0) || !dust_sb_append_cstr(out, "file")) {
        return false;
    }
    if (file->module_name != NULL) {
        if (!dust_sb_appendf(out, " module=%s", file->module_name)) {
            return false;
        }
    }
    if (!append_span(out, file->span) || !dust_sb_append_char(out, '\n')) {
        return false;
    }
    for (i = 0; i < file->count; i++) {
        if (!dump_item(file->items[i], 1, out)) {
            return false;
        }
    }
    return true;
}
