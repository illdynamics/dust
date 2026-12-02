#include <dust/ast.h>
#include <dust/diagnostic.h>
#include <dust/lexer.h>
#include <dust/parser.h>
#include <dust/source.h>
#include <dust/token.h>
#include <dust/util.h>

#include "test_harness.h"

#include <stdlib.h>

typedef struct ParseFixture {
    DustSourceManager sources;
    DustDiagnostics diags;
    DustTokenList tokens;
    DustFile *file;
} ParseFixture;

static int parse_init(ParseFixture *pf, const char *text, size_t len) {
    DustSpan span;
    DustSourceError error;
    const DustSourceFile *source;
    dust_source_manager_init(&pf->sources);
    dust_diagnostics_init(&pf->diags);
    dust_token_list_init(&pf->tokens);
    pf->file = NULL;
    if (dust_source_add_bytes(&pf->sources, "parse.dust", text, len, &span,
                              &error) != DUST_SOURCE_OK) {
        return 1;
    }
    source = dust_source_get(&pf->sources, span.file_id);
    if (source == NULL || !dust_lex(source, &pf->tokens, &pf->diags)) {
        return 1;
    }
    if (dust_diagnostics_has_errors(&pf->diags)) {
        return 1;
    }
    return dust_parse(source, &pf->tokens, &pf->diags, &pf->file) ? 0 : 1;
}

static int parse_init_cstr(ParseFixture *pf, const char *text) {
    return parse_init(pf, text, strlen(text));
}

static void parse_free(ParseFixture *pf) {
    dust_file_free(pf->file);
    pf->file = NULL;
    dust_token_list_free(&pf->tokens);
    dust_diagnostics_free(&pf->diags);
    dust_source_manager_free(&pf->sources);
}

static int test_empty_file(void) {
    ParseFixture pf;
    CHECK_INT_EQ(parse_init_cstr(&pf, ""), 0);
    CHECK(!dust_diagnostics_has_errors(&pf.diags));
    CHECK(pf.file != NULL);
    CHECK_SIZE_EQ(pf.file->count, 0);
    CHECK(pf.file->module_name == NULL);
    CHECK_SIZE_EQ(pf.file->span.start, 0);
    CHECK_SIZE_EQ(pf.file->span.end, 0);
    parse_free(&pf);
    return 0;
}

static int test_module_and_items(void) {
    static const char source[] =
        "module m\n"
        "const C: i32 = 1;\n"
        "struct S { a: i32, }\n"
        "enum E { A, B(i32), }\n"
        "fn f(x: i32) -> i32 { return x; }\n";
    ParseFixture pf;
    CHECK_INT_EQ(parse_init_cstr(&pf, source), 0);
    CHECK(!dust_diagnostics_has_errors(&pf.diags));
    CHECK(pf.file != NULL);
    CHECK_STR_EQ(pf.file->module_name, "m");
    CHECK_SIZE_EQ(pf.file->count, 4);
    CHECK_INT_EQ(pf.file->items[0]->kind, DUST_ITEM_CONST);
    CHECK_STR_EQ(pf.file->items[0]->as.const_decl.name, "C");
    CHECK_INT_EQ(pf.file->items[0]->as.const_decl.type->kind, DUST_TYPE_NAMED);
    CHECK_STR_EQ(pf.file->items[0]->as.const_decl.type->name, "i32");
    CHECK_INT_EQ(pf.file->items[1]->kind, DUST_ITEM_STRUCT);
    CHECK_SIZE_EQ(pf.file->items[1]->as.struct_decl.field_count, 1);
    CHECK_STR_EQ(pf.file->items[1]->as.struct_decl.fields[0].name, "a");
    CHECK_INT_EQ(pf.file->items[2]->kind, DUST_ITEM_ENUM);
    CHECK_SIZE_EQ(pf.file->items[2]->as.enum_decl.variant_count, 2);
    CHECK_SIZE_EQ(pf.file->items[2]->as.enum_decl.variants[1].payload_count, 1);
    CHECK_INT_EQ(pf.file->items[3]->kind, DUST_ITEM_FN);
    CHECK_STR_EQ(pf.file->items[3]->as.fn.name, "f");
    CHECK_SIZE_EQ(pf.file->items[3]->as.fn.param_count, 1);
    CHECK(pf.file->items[3]->as.fn.return_type != NULL);
    parse_free(&pf);
    return 0;
}

static int test_bindings_and_assignment(void) {
    static const char source[] =
        "fn f() { let x: i32 = 1; var y: i32 = x; y = y + 1; return y; }";
    ParseFixture pf;
    const DustBlock *body;
    CHECK_INT_EQ(parse_init_cstr(&pf, source), 0);
    CHECK(!dust_diagnostics_has_errors(&pf.diags));
    CHECK_SIZE_EQ(pf.file->count, 1);
    body = pf.file->items[0]->as.fn.body;
    CHECK(body != NULL);
    CHECK_SIZE_EQ(body->count, 4);
    CHECK_INT_EQ(body->items[0]->kind, DUST_STMT_LET);
    CHECK_INT_EQ(body->items[1]->kind, DUST_STMT_VAR);
    CHECK_INT_EQ(body->items[2]->kind, DUST_STMT_EXPR);
    CHECK_INT_EQ(body->items[2]->as.expr.value->kind, DUST_EXPR_ASSIGN);
    CHECK_INT_EQ(body->items[2]->as.expr.value->as.assign.op, DUST_TOK_EQ);
    CHECK_INT_EQ(body->items[3]->kind, DUST_STMT_RETURN);
    parse_free(&pf);
    return 0;
}

static int test_precedence(void) {
    static const char source[] =
        "fn f() -> bool { return 1 + 2 * 3 == 7 && true || false; }";
    ParseFixture pf;
    const DustExpr *expr;
    CHECK_INT_EQ(parse_init_cstr(&pf, source), 0);
    CHECK(!dust_diagnostics_has_errors(&pf.diags));
    expr = pf.file->items[0]->as.fn.body->items[0]->as.ret.value;
    CHECK_INT_EQ(expr->kind, DUST_EXPR_BINARY);
    CHECK_INT_EQ(expr->as.binary.op, DUST_TOK_OROR);
    expr = expr->as.binary.lhs;
    CHECK_INT_EQ(expr->as.binary.op, DUST_TOK_ANDAND);
    expr = expr->as.binary.lhs;
    CHECK_INT_EQ(expr->as.binary.op, DUST_TOK_EQEQ);
    expr = expr->as.binary.lhs;
    CHECK_INT_EQ(expr->as.binary.op, DUST_TOK_PLUS);
    CHECK_INT_EQ(expr->as.binary.rhs->kind, DUST_EXPR_BINARY);
    CHECK_INT_EQ(expr->as.binary.rhs->as.binary.op, DUST_TOK_STAR);
    parse_free(&pf);
    return 0;
}

static int test_assignment_right_associative(void) {
    static const char source[] =
        "fn f() { var a: i32 = 0; var b: i32 = 0; a = b = 1; }";
    ParseFixture pf;
    const DustExpr *expr;
    CHECK_INT_EQ(parse_init_cstr(&pf, source), 0);
    CHECK(!dust_diagnostics_has_errors(&pf.diags));
    expr = pf.file->items[0]->as.fn.body->items[2]->as.expr.value;
    CHECK_INT_EQ(expr->kind, DUST_EXPR_ASSIGN);
    CHECK_STR_EQ(expr->as.assign.target->as.ident.name, "a");
    CHECK_INT_EQ(expr->as.assign.value->kind, DUST_EXPR_ASSIGN);
    CHECK_STR_EQ(expr->as.assign.value->as.assign.target->as.ident.name, "b");
    parse_free(&pf);
    return 0;
}

static int test_postfix_chain(void) {
    static const char source[] =
        "fn f() -> i32 { return obj.field[0](1 + 2).x; }";
    ParseFixture pf;
    const DustExpr *expr;
    CHECK_INT_EQ(parse_init_cstr(&pf, source), 0);
    CHECK(!dust_diagnostics_has_errors(&pf.diags));
    expr = pf.file->items[0]->as.fn.body->items[0]->as.ret.value;
    CHECK_INT_EQ(expr->kind, DUST_EXPR_FIELD);
    CHECK_STR_EQ(expr->as.field.field, "x");
    CHECK_INT_EQ(expr->as.field.base->kind, DUST_EXPR_CALL);
    CHECK_SIZE_EQ(expr->as.field.base->as.call.arg_count, 1);
    CHECK_INT_EQ(expr->as.field.base->as.call.callee->kind, DUST_EXPR_INDEX);
    CHECK_INT_EQ(expr->as.field.base->as.call.callee->as.index.base->kind,
                 DUST_EXPR_FIELD);
    CHECK_STR_EQ(expr->as.field.base->as.call.callee->as.index.base->as.field.field,
                 "field");
    parse_free(&pf);
    return 0;
}

static int test_type_forms(void) {
    static const char source[] =
        "struct S { a: [u8; 4], b: &i32, c: (), d: &mut i32, } "
        "fn f(x: [i32; 2]) {}";
    ParseFixture pf;
    const DustStructDecl *decl;
    CHECK_INT_EQ(parse_init_cstr(&pf, source), 0);
    CHECK(!dust_diagnostics_has_errors(&pf.diags));
    CHECK_SIZE_EQ(pf.file->count, 2);
    decl = &pf.file->items[0]->as.struct_decl;
    CHECK_SIZE_EQ(decl->field_count, 4);
    CHECK_INT_EQ(decl->fields[0].type->kind, DUST_TYPE_ARRAY);
    CHECK(decl->fields[0].type->array_len == 4);
    CHECK_INT_EQ(decl->fields[0].type->elem->kind, DUST_TYPE_NAMED);
    CHECK_INT_EQ(decl->fields[1].type->kind, DUST_TYPE_REFERENCE);
    CHECK(!decl->fields[1].type->is_mut);
    CHECK_INT_EQ(decl->fields[2].type->kind, DUST_TYPE_UNIT);
    CHECK_INT_EQ(decl->fields[3].type->kind, DUST_TYPE_REFERENCE);
    CHECK(decl->fields[3].type->is_mut);
    parse_free(&pf);
    return 0;
}

static int test_unsupported_control_flow_recovers(void) {
    static const char source[] =
        "fn a() { for true { return 1; } } fn b() -> i32 { return 2; }";
    ParseFixture pf;
    CHECK_INT_EQ(parse_init_cstr(&pf, source), 0);
    CHECK(dust_diagnostics_has_errors(&pf.diags));
    CHECK(dust_diagnostics_error_count(&pf.diags) >= 1);
    CHECK(pf.file != NULL);
    CHECK_SIZE_EQ(pf.file->count, 2);
    CHECK_STR_EQ(pf.file->items[0]->as.fn.name, "a");
    CHECK_STR_EQ(pf.file->items[1]->as.fn.name, "b");
    parse_free(&pf);
    return 0;
}

static int test_statement_recovery(void) {
    static const char source[] =
        "fn f() { let x = ; let y: i32 = 2; return y; }";
    ParseFixture pf;
    const DustBlock *body;
    CHECK_INT_EQ(parse_init_cstr(&pf, source), 0);
    CHECK(dust_diagnostics_has_errors(&pf.diags));
    CHECK_SIZE_EQ(dust_diagnostics_error_count(&pf.diags), 1);
    body = pf.file->items[0]->as.fn.body;
    CHECK_SIZE_EQ(body->count, 2);
    CHECK_INT_EQ(body->items[0]->kind, DUST_STMT_LET);
    CHECK_STR_EQ(body->items[0]->as.binding.name, "y");
    CHECK_INT_EQ(body->items[1]->kind, DUST_STMT_RETURN);
    parse_free(&pf);
    return 0;
}

static int test_item_recovery(void) {
    static const char source[] =
        "garbage fn good() -> i32 { return 0; }";
    ParseFixture pf;
    CHECK_INT_EQ(parse_init_cstr(&pf, source), 0);
    CHECK(dust_diagnostics_has_errors(&pf.diags));
    CHECK_SIZE_EQ(pf.file->count, 1);
    CHECK_STR_EQ(pf.file->items[0]->as.fn.name, "good");
    parse_free(&pf);
    return 0;
}

static int test_missing_semicolon_recovery(void) {
    static const char source[] = "fn f() { let x = 1 return x; }";
    ParseFixture pf;
    CHECK_INT_EQ(parse_init_cstr(&pf, source), 0);
    CHECK(dust_diagnostics_has_errors(&pf.diags));
    CHECK(pf.file != NULL);
    CHECK_SIZE_EQ(pf.file->count, 1);
    CHECK(pf.file->items[0]->as.fn.body != NULL);
    parse_free(&pf);
    return 0;
}

static int test_missing_brace_does_not_crash(void) {
    static const char source[] = "fn f() {";
    ParseFixture pf;
    CHECK_INT_EQ(parse_init_cstr(&pf, source), 0);
    CHECK(dust_diagnostics_has_errors(&pf.diags));
    CHECK(pf.file != NULL);
    parse_free(&pf);
    return 0;
}

static int test_nesting_limit(void) {
    ParseFixture pf;
    DustStrBuf source;
    size_t i;
    dust_sb_init(&source);
    CHECK(dust_sb_append_cstr(&source, "fn f() { return "));
    for (i = 0; i < 300; i++) {
        CHECK(dust_sb_append_char(&source, '('));
    }
    CHECK(dust_sb_append_char(&source, '1'));
    for (i = 0; i < 300; i++) {
        CHECK(dust_sb_append_char(&source, ')'));
    }
    CHECK(dust_sb_append_cstr(&source, "; }"));
    CHECK_INT_EQ(parse_init(&pf, source.data, source.len), 0);
    CHECK(dust_diagnostics_has_errors(&pf.diags));
    CHECK(pf.file != NULL);
    parse_free(&pf);
    dust_sb_free(&source);
    return 0;
}

static int test_ast_dump_deterministic(void) {
    static const char source[] =
        "module m; fn add(a: i32, b: i32) -> i32 { return a + b; }";
    ParseFixture pf;
    DustStrBuf first;
    DustStrBuf second;
    CHECK_INT_EQ(parse_init_cstr(&pf, source), 0);
    CHECK(!dust_diagnostics_has_errors(&pf.diags));
    dust_sb_init(&first);
    dust_sb_init(&second);
    CHECK(dust_ast_dump_file(pf.file, &first));
    CHECK(dust_ast_dump_file(pf.file, &second));
    CHECK_STR_EQ(first.data, second.data);
    CHECK(strstr(first.data, "file module=m @0..") != NULL);
    CHECK(strstr(first.data, "fn add pub=no") != NULL);
    CHECK(strstr(first.data, "binary PLUS") != NULL);
    dust_sb_free(&first);
    dust_sb_free(&second);
    parse_free(&pf);
    return 0;
}


static int test_control_flow_ast(void) {
    static const char source[] =
        "fn f() -> i32 { var i: i32 = 0; while i < 3 { i += 1; } "
        "if i == 3 { return 1; } else if i == 2 { return 2; } else { return 3; } }";
    ParseFixture pf;
    const DustBlock *body;
    CHECK_INT_EQ(parse_init_cstr(&pf, source), 0);
    CHECK(!dust_diagnostics_has_errors(&pf.diags));
    body = pf.file->items[0]->as.fn.body;
    CHECK_SIZE_EQ(body->count, 3);
    CHECK_INT_EQ(body->items[1]->kind, DUST_STMT_WHILE);
    CHECK_INT_EQ(body->items[2]->kind, DUST_STMT_IF);
    CHECK(body->items[2]->as.if_stmt.else_branch != NULL);
    CHECK_INT_EQ(body->items[2]->as.if_stmt.else_branch->kind, DUST_STMT_IF);
    parse_free(&pf);
    return 0;
}

static int test_loop_control_ast(void) {
    static const char source[] =
        "fn f() { loop { if true { continue; } break; } }";
    ParseFixture pf;
    CHECK_INT_EQ(parse_init_cstr(&pf, source), 0);
    CHECK(!dust_diagnostics_has_errors(&pf.diags));
    parse_free(&pf);
    return 0;
}


static int test_array_literal_and_index(void) {
    static const char source[] =
        "fn f() -> i32 { let xs: [i32; 3] = [1, 2, 3]; xs[0] = 4; return xs[0]; }";
    ParseFixture pf;
    const DustBlock *body;
    CHECK_INT_EQ(parse_init_cstr(&pf, source), 0);
    CHECK(!dust_diagnostics_has_errors(&pf.diags));
    body = pf.file->items[0]->as.fn.body;
    CHECK_INT_EQ(body->items[0]->as.binding.type->kind, DUST_TYPE_ARRAY);
    CHECK_INT_EQ(body->items[0]->as.binding.init->kind, DUST_EXPR_ARRAY);
    CHECK_SIZE_EQ(body->items[0]->as.binding.init->as.array.count, 3);
    CHECK_INT_EQ(body->items[1]->as.expr.value->kind, DUST_EXPR_ASSIGN);
    CHECK_INT_EQ(body->items[1]->as.expr.value->as.assign.target->kind,
                 DUST_EXPR_INDEX);
    parse_free(&pf);
    return 0;
}

static int test_struct_literal_ast(void) {
    static const char source[] =
    "fn f() { let p: P = P { y: 2, x: 1 }; let a: i32 = p.x; }";
    static const char if_source[] =
    "fn g(x: bool) -> i32 { if x { return 1; } return 0; }";
    ParseFixture pf;
    DustStmt *stmt;
    DustStmt *if_stmt;
    CHECK_INT_EQ(parse_init_cstr(&pf, source), 0);
    CHECK(!dust_diagnostics_has_errors(&pf.diags));
    stmt = pf.file->items[0]->as.fn.body->items[0];
    CHECK_INT_EQ(stmt->kind, DUST_STMT_LET);
    CHECK_INT_EQ(stmt->as.binding.init->kind, DUST_EXPR_STRUCT_LIT);
    CHECK_STR_EQ(stmt->as.binding.init->as.struct_lit.type_name, "P");
    CHECK_SIZE_EQ(stmt->as.binding.init->as.struct_lit.count, 2);
    CHECK_STR_EQ(stmt->as.binding.init->as.struct_lit.field_names[0], "y");
    CHECK_STR_EQ(stmt->as.binding.init->as.struct_lit.field_names[1], "x");
    stmt = pf.file->items[0]->as.fn.body->items[1];
    CHECK_INT_EQ(stmt->as.binding.init->kind, DUST_EXPR_FIELD);
    CHECK_STR_EQ(stmt->as.binding.init->as.field.field, "x");
    parse_free(&pf);

    CHECK_INT_EQ(parse_init_cstr(&pf, if_source), 0);
    CHECK(!dust_diagnostics_has_errors(&pf.diags));
    if_stmt = pf.file->items[0]->as.fn.body->items[0];
    CHECK_INT_EQ(if_stmt->kind, DUST_STMT_IF);
    CHECK_INT_EQ(if_stmt->as.if_stmt.condition->kind, DUST_EXPR_IDENT);
    parse_free(&pf);
    return 0;
}

static int test_enum_match_ast(void) {
    static const char source[] =
        "fn f(c: C) -> i32 { let x: C = C::B; "
        "match c { C::A => { return 1; } C::B => { return 2; }, } return 0; }";
    ParseFixture pf;
    DustStmt *let_stmt;
    DustStmt *match_stmt;
    CHECK_INT_EQ(parse_init_cstr(&pf, source), 0);
    CHECK(!dust_diagnostics_has_errors(&pf.diags));
    let_stmt = pf.file->items[0]->as.fn.body->items[0];
    CHECK_INT_EQ(let_stmt->kind, DUST_STMT_LET);
    CHECK_INT_EQ(let_stmt->as.binding.init->kind, DUST_EXPR_ENUM_CTOR);
    CHECK_STR_EQ(let_stmt->as.binding.init->as.enum_ctor.type_name, "C");
    CHECK_STR_EQ(let_stmt->as.binding.init->as.enum_ctor.variant_name, "B");
    match_stmt = pf.file->items[0]->as.fn.body->items[1];
    CHECK_INT_EQ(match_stmt->kind, DUST_STMT_MATCH);
    CHECK_INT_EQ(match_stmt->as.match_stmt.scrutinee->kind, DUST_EXPR_IDENT);
    CHECK_SIZE_EQ(match_stmt->as.match_stmt.arm_count, 2);
    CHECK_STR_EQ(match_stmt->as.match_stmt.arms[0].enum_name, "C");
    CHECK_STR_EQ(match_stmt->as.match_stmt.arms[0].variant_name, "A");
    CHECK_STR_EQ(match_stmt->as.match_stmt.arms[1].variant_name, "B");
    parse_free(&pf);
    return 0;
}

static int test_enum_payload_ctor_ast(void) {
    static const char source[] =
        "fn f() -> S { return S::C(1 + 2, 3); }";
    ParseFixture pf;
    const DustExpr *ctor;
    CHECK_INT_EQ(parse_init_cstr(&pf, source), 0);
    CHECK(!dust_diagnostics_has_errors(&pf.diags));
    ctor = pf.file->items[0]->as.fn.body->items[0]->as.ret.value;
    CHECK_INT_EQ(ctor->kind, DUST_EXPR_ENUM_CTOR);
    CHECK_STR_EQ(ctor->as.enum_ctor.type_name, "S");
    CHECK_STR_EQ(ctor->as.enum_ctor.variant_name, "C");
    CHECK_SIZE_EQ(ctor->as.enum_ctor.payload_count, 2);
    CHECK_INT_EQ(ctor->as.enum_ctor.payload_values[0]->kind, DUST_EXPR_BINARY);
    CHECK_INT_EQ(ctor->as.enum_ctor.payload_values[1]->kind, DUST_EXPR_INT);
    parse_free(&pf);
    return 0;
}

static int test_enum_payload_pattern_ast(void) {
    static const char source[] =
        "fn f(x: S) { match x { S::C(a, b) => { return; } "
        "S::P => { return; } } }";
    ParseFixture pf;
    const DustStmt *match_stmt;
    CHECK_INT_EQ(parse_init_cstr(&pf, source), 0);
    CHECK(!dust_diagnostics_has_errors(&pf.diags));
    match_stmt = pf.file->items[0]->as.fn.body->items[0];
    CHECK_INT_EQ(match_stmt->kind, DUST_STMT_MATCH);
    CHECK_SIZE_EQ(match_stmt->as.match_stmt.arm_count, 2);
    CHECK_SIZE_EQ(match_stmt->as.match_stmt.arms[0].binding_count, 2);
    CHECK_STR_EQ(match_stmt->as.match_stmt.arms[0].binding_names[0], "a");
    CHECK_STR_EQ(match_stmt->as.match_stmt.arms[0].binding_names[1], "b");
    CHECK_SIZE_EQ(match_stmt->as.match_stmt.arms[1].binding_count, 0);
    parse_free(&pf);
    return 0;
}

static int test_enum_payload_malformed(void) {
    static const char ctor_source[] =
        "fn f() -> S { return S::C(1, 2; }";
    static const char pattern_source[] =
        "fn f(x: S) { match x { S::C(1) => { return; } } }";
    ParseFixture pf;
    CHECK_INT_EQ(parse_init_cstr(&pf, ctor_source), 0);
    CHECK(dust_diagnostics_has_errors(&pf.diags));
    parse_free(&pf);
    CHECK_INT_EQ(parse_init_cstr(&pf, pattern_source), 0);
    CHECK(dust_diagnostics_has_errors(&pf.diags));
    parse_free(&pf);
    return 0;
}

static int test_slice_ast(void) {
    static const char source[] =
        "fn f(xs: [i32]) -> i32 { let a: [i32] = xs[1..3]; "
        "let b: [i32] = xs[..2]; let c: [i32] = xs[1..]; "
        "let d: [i32] = xs[..]; return a[0]; }";
    ParseFixture pf;
    const DustBlock *body;
    const DustExpr *sl;
    CHECK_INT_EQ(parse_init_cstr(&pf, source), 0);
    CHECK(!dust_diagnostics_has_errors(&pf.diags));
    CHECK_INT_EQ(pf.file->items[0]->as.fn.param_count, 1);
    CHECK_INT_EQ(pf.file->items[0]->as.fn.params[0].type->kind,
                 DUST_TYPE_SLICE);
    body = pf.file->items[0]->as.fn.body;
    /* a = xs[1..3] */
    sl = body->items[0]->as.binding.init;
    CHECK_INT_EQ(sl->kind, DUST_EXPR_SLICE);
    CHECK(sl->as.slice.lo != NULL);
    CHECK(sl->as.slice.hi != NULL);
    /* b = xs[..2] */
    sl = body->items[1]->as.binding.init;
    CHECK_INT_EQ(sl->kind, DUST_EXPR_SLICE);
    CHECK(sl->as.slice.lo == NULL);
    CHECK(sl->as.slice.hi != NULL);
    /* c = xs[1..] */
    sl = body->items[2]->as.binding.init;
    CHECK_INT_EQ(sl->kind, DUST_EXPR_SLICE);
    CHECK(sl->as.slice.lo != NULL);
    CHECK(sl->as.slice.hi == NULL);
    /* d = xs[..] */
    sl = body->items[3]->as.binding.init;
    CHECK_INT_EQ(sl->kind, DUST_EXPR_SLICE);
    CHECK(sl->as.slice.lo == NULL);
    CHECK(sl->as.slice.hi == NULL);
    parse_free(&pf);
    return 0;
}

static int test_slice_malformed(void) {
    static const char missing_dotdot[] =
        "fn f(xs: [i32]) { let a: [i32] = xs[1 2]; }";
    static const char missing_bracket[] =
        "fn f(xs: [i32]) { let a: [i32] = xs[1..2; }";
    static const char empty_bracket[] =
        "fn f(xs: [i32]) { let a: [i32] = xs[]; }";
    ParseFixture pf;
    CHECK_INT_EQ(parse_init_cstr(&pf, missing_dotdot), 0);
    CHECK(dust_diagnostics_has_errors(&pf.diags));
    parse_free(&pf);
    CHECK_INT_EQ(parse_init_cstr(&pf, missing_bracket), 0);
    CHECK(dust_diagnostics_has_errors(&pf.diags));
    parse_free(&pf);
    CHECK_INT_EQ(parse_init_cstr(&pf, empty_bracket), 0);
    CHECK(dust_diagnostics_has_errors(&pf.diags));
    parse_free(&pf);
    return 0;
}

static int test_try_ast(void) {
    static const char source[] =
        "enum R { Err(i32), Ok(i32) }\n"
        "fn f(r: R) -> i32 { let x: i32 = r?; return x; }\n";
    ParseFixture pf;
    DustExpr *init;
    CHECK_INT_EQ(parse_init_cstr(&pf, source), 0);
    CHECK(!dust_diagnostics_has_errors(&pf.diags));
    CHECK(pf.file != NULL);
    CHECK_SIZE_EQ(pf.file->count, 2);
    init = pf.file->items[1]->as.fn.body->items[0]->as.binding.init;
    CHECK(init != NULL);
    CHECK_INT_EQ(init->kind, DUST_EXPR_TRY);
    CHECK(init->as.try_expr.operand != NULL);
    CHECK_INT_EQ(init->as.try_expr.operand->kind, DUST_EXPR_IDENT);
    parse_free(&pf);
    return 0;
}

static int test_extern_ast(void) {
    static const char source[] =
        "extern fn c_add(a: i32, b: i32) -> i32;\n"
        "fn main() -> i32 { return 0; }\n";
    ParseFixture pf;
    CHECK_INT_EQ(parse_init_cstr(&pf, source), 0);
    CHECK(!dust_diagnostics_has_errors(&pf.diags));
    CHECK(pf.file != NULL);
    CHECK_SIZE_EQ(pf.file->count, 2);
    CHECK_INT_EQ(pf.file->items[0]->kind, DUST_ITEM_EXTERN);
    CHECK_STR_EQ(pf.file->items[0]->as.fn.name, "c_add");
    CHECK_SIZE_EQ(pf.file->items[0]->as.fn.param_count, 2);
    CHECK_STR_EQ(pf.file->items[0]->as.fn.params[0].name, "a");
    CHECK(pf.file->items[0]->as.fn.return_type != NULL);
    CHECK_INT_EQ(pf.file->items[0]->as.fn.return_type->kind, DUST_TYPE_NAMED);
    CHECK_STR_EQ(pf.file->items[0]->as.fn.return_type->name, "i32");
    CHECK(pf.file->items[0]->as.fn.body == NULL);
    CHECK_INT_EQ(pf.file->items[1]->kind, DUST_ITEM_FN);
    parse_free(&pf);
    return 0;
}

static int test_extern_missing_semicolon(void) {
    static const char source[] =
        "extern fn c_add(a: i32, b: i32) -> i32\n"
        "fn main() -> i32 { return 0; }\n";
    ParseFixture pf;
    CHECK_INT_EQ(parse_init_cstr(&pf, source), 0);
    CHECK(dust_diagnostics_has_errors(&pf.diags));
    parse_free(&pf);
    return 0;
}

static int test_export_fn_ast(void) {
    static const char source[] =
        "export fn c_add(a: i32, b: i32) -> i32 { return a + b; }\n";
    ParseFixture pf;
    CHECK_INT_EQ(parse_init_cstr(&pf, source), 0);
    CHECK(!dust_diagnostics_has_errors(&pf.diags));
    CHECK_SIZE_EQ(pf.file->count, 1);
    CHECK_INT_EQ(pf.file->items[0]->kind, DUST_ITEM_FN);
    CHECK(pf.file->items[0]->is_export);
    CHECK(!pf.file->items[0]->is_pub);
    CHECK_STR_EQ(pf.file->items[0]->as.fn.name, "c_add");
    parse_free(&pf);
    return 0;
}

static int test_export_non_fn_rejected(void) {
    static const char source[] = "export struct S { a: i32 }\n";
    ParseFixture pf;
    CHECK_INT_EQ(parse_init_cstr(&pf, source), 0);
    CHECK(dust_diagnostics_has_errors(&pf.diags));
    CHECK_SIZE_EQ(pf.file->count, 0);
    parse_free(&pf);
    return 0;
}

static int test_effect_ast(void) {
    static const char source[] =
        "effect IO;\n"
        "effect FS;\n"
        "fn f() { return; }\n";
    ParseFixture pf;
    CHECK_INT_EQ(parse_init_cstr(&pf, source), 0);
    CHECK(!dust_diagnostics_has_errors(&pf.diags));
    CHECK(pf.file != NULL);
    CHECK_SIZE_EQ(pf.file->count, 3);
    CHECK_INT_EQ(pf.file->items[0]->kind, DUST_ITEM_EFFECT);
    CHECK_STR_EQ(pf.file->items[0]->as.effect_decl.name, "IO");
    CHECK(!pf.file->items[0]->is_pub);
    CHECK_INT_EQ(pf.file->items[1]->kind, DUST_ITEM_EFFECT);
    CHECK_STR_EQ(pf.file->items[1]->as.effect_decl.name, "FS");
    CHECK_INT_EQ(pf.file->items[2]->kind, DUST_ITEM_FN);
    parse_free(&pf);
    return 0;
}

static int test_effect_missing_semicolon(void) {
    static const char source[] = "effect IO\nfn f() { return; }\n";
    ParseFixture pf;
    CHECK_INT_EQ(parse_init_cstr(&pf, source), 0);
    CHECK(dust_diagnostics_has_errors(&pf.diags));
    /* The bad effect is dropped; recovery still parses the following fn. */
    CHECK_SIZE_EQ(pf.file->count, 1);
    CHECK_INT_EQ(pf.file->items[0]->kind, DUST_ITEM_FN);
    parse_free(&pf);
    return 0;
}

static int test_effect_missing_name(void) {
    static const char source[] = "effect ;\n";
    ParseFixture pf;
    CHECK_INT_EQ(parse_init_cstr(&pf, source), 0);
    CHECK(dust_diagnostics_has_errors(&pf.diags));
    CHECK_SIZE_EQ(pf.file->count, 0);
    parse_free(&pf);
    return 0;
}

static int test_effect_pub_rejected(void) {
    static const char source[] = "pub effect IO;\nfn f() { return; }\n";
    ParseFixture pf;
    CHECK_INT_EQ(parse_init_cstr(&pf, source), 0);
    CHECK(dust_diagnostics_has_errors(&pf.diags));
    /* The pub effect is rejected; the following fn still parses. */
    CHECK_SIZE_EQ(pf.file->count, 1);
    CHECK_INT_EQ(pf.file->items[0]->kind, DUST_ITEM_FN);
    parse_free(&pf);
    return 0;
}

int main(void) {
static const DustTestCase tests[] = {
        { "empty_file", test_empty_file },
        { "module_and_items", test_module_and_items },
        { "bindings_and_assignment", test_bindings_and_assignment },
        { "precedence", test_precedence },
        { "assignment_right_associative", test_assignment_right_associative },
        { "postfix_chain", test_postfix_chain },
        { "type_forms", test_type_forms },
        { "unsupported_control_flow_recovers", test_unsupported_control_flow_recovers },
        { "statement_recovery", test_statement_recovery },
        { "item_recovery", test_item_recovery },
        { "missing_semicolon_recovery", test_missing_semicolon_recovery },
        { "missing_brace_does_not_crash", test_missing_brace_does_not_crash },
        { "nesting_limit", test_nesting_limit },
        { "ast_dump_deterministic", test_ast_dump_deterministic },
        { "control_flow_ast", test_control_flow_ast },
        { "loop_control_ast", test_loop_control_ast },
        { "array_literal_and_index", test_array_literal_and_index },
        { "struct_literal_ast", test_struct_literal_ast },
        { "enum_match_ast", test_enum_match_ast },
        { "enum_payload_ctor_ast", test_enum_payload_ctor_ast },
        { "enum_payload_pattern_ast", test_enum_payload_pattern_ast },
        { "enum_payload_malformed", test_enum_payload_malformed },
        { "try_ast", test_try_ast },
        { "slice_ast", test_slice_ast },
        { "slice_malformed", test_slice_malformed },
        { "extern_ast", test_extern_ast },
        { "export_fn_ast", test_export_fn_ast },
        { "export_non_fn_rejected", test_export_non_fn_rejected },
        { "extern_missing_semicolon", test_extern_missing_semicolon },
        { "effect_ast", test_effect_ast },
        { "effect_missing_semicolon", test_effect_missing_semicolon },
        { "effect_missing_name", test_effect_missing_name },
        { "effect_pub_rejected", test_effect_pub_rejected }
    };
    return dust_run_tests("test_parser", tests,
                          sizeof(tests) / sizeof(tests[0]));
}
