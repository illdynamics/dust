#include <dust/ast.h>
#include <dust/checker.h>
#include <dust/diagnostic.h>
#include <dust/hir.h>
#include <dust/lexer.h>
#include <dust/parser.h>
#include <dust/source.h>
#include <dust/token.h>
#include <dust/util.h>

#include "test_harness.h"

typedef struct CheckFixture {
    DustSourceManager sources;
    DustDiagnostics diags;
    DustTokenList tokens;
    DustFile *ast;
    DustHirProgram *hir;
} CheckFixture;

static int check_init(CheckFixture *cf, const char *text, bool require_main) {
    DustSpan span;
    DustSourceError error;
    const DustSourceFile *source;
    dust_source_manager_init(&cf->sources);
    dust_diagnostics_init(&cf->diags);
    dust_token_list_init(&cf->tokens);
    cf->ast = NULL;
    cf->hir = NULL;
    if (dust_source_add_bytes(&cf->sources, "check.dust", text, strlen(text),
                              &span, &error) != DUST_SOURCE_OK) {
        return 1;
    }
    source = dust_source_get(&cf->sources, span.file_id);
    if (source == NULL || !dust_lex(source, &cf->tokens, &cf->diags)) {
        return 1;
    }
    if (dust_diagnostics_has_errors(&cf->diags)) {
        return 1;
    }
    if (!dust_parse(source, &cf->tokens, &cf->diags, &cf->ast)) {
        return 1;
    }
    if (dust_diagnostics_has_errors(&cf->diags)) {
        return 1;
    }
    return dust_check_program(cf->ast, require_main, &cf->diags, &cf->hir) ? 0 : 1;
}

static void check_free(CheckFixture *cf) {
    dust_hir_program_free(cf->hir);
    cf->hir = NULL;
    dust_file_free(cf->ast);
    cf->ast = NULL;
    dust_token_list_free(&cf->tokens);
    dust_diagnostics_free(&cf->diags);
    dust_source_manager_free(&cf->sources);
}

static int has_code(const CheckFixture *cf, const char *code) {
    size_t i;
    for (i = 0; i < cf->diags.count; i++) {
        if (strcmp(cf->diags.items[i].code, code) == 0) {
            return 1;
        }
    }
    return 0;
}

static int test_valid_scalar_program(void) {
    static const char source[] =
        "fn add(a: i32, b: i32) -> i32 { return a + b; }\n"
        "fn main() -> i32 { let x: i32 = 40; var y: i32 = x + 2; "
        "y += 1; return y - 1; }\n";
    CheckFixture cf;
    DustStrBuf dump;
    CHECK_INT_EQ(check_init(&cf, source, true), 0);
    CHECK(!dust_diagnostics_has_errors(&cf.diags));
    CHECK(cf.hir != NULL);
    CHECK_SIZE_EQ(cf.hir->count, 2);
    CHECK_STR_EQ(cf.hir->functions[0]->name, "add");
    CHECK_SIZE_EQ(cf.hir->functions[0]->param_count, 2);
    CHECK_SIZE_EQ(cf.hir->functions[1]->body_count, 4);
    dust_sb_init(&dump);
    CHECK(dust_hir_dump_program(cf.hir, &dump));
    CHECK(strstr(dump.data, "binary PLUS : i32") != NULL);
    CHECK(strstr(dump.data, "assign slot") != NULL);
    dust_sb_free(&dump);
    check_free(&cf);
    return 0;
}

static int test_inference_and_context_literals(void) {
    static const char source[] =
        "fn f() -> u32 { let x: u32 = 42; return x; }\n"
        "fn g() -> i8 { return -128; }\n";
    CheckFixture cf;
    CHECK_INT_EQ(check_init(&cf, source, false), 0);
    CHECK(!dust_diagnostics_has_errors(&cf.diags));
    CHECK_INT_EQ(cf.hir->functions[0]->locals[0].type.kind, DUST_STYPE_U32);
    CHECK_INT_EQ(cf.hir->functions[1]->body[0]->as.ret.value->type.kind,
                 DUST_STYPE_I8);
    check_free(&cf);
    return 0;
}

static int test_type_mismatch_and_unknown_type(void) {
    static const char source[] =
        "fn f() -> i32 { let x: u32 = 1; return x; }\n"
        "fn g(x: nope) -> i32 { return 0; }\n";
    CheckFixture cf;
    CHECK_INT_EQ(check_init(&cf, source, false), 0);
    CHECK(dust_diagnostics_has_errors(&cf.diags));
    CHECK(has_code(&cf, DUST_E_RETURN_TYPE));
    CHECK(has_code(&cf, DUST_E_UNKNOWN_TYPE));
    check_free(&cf);
    return 0;
}

static int test_unresolved_and_duplicate_local(void) {
    static const char source[] =
        "fn f() -> i32 { let x: i32 = 1; let x: i32 = 2; return nope; }\n";
    CheckFixture cf;
    CHECK_INT_EQ(check_init(&cf, source, false), 0);
    CHECK(has_code(&cf, DUST_E_DUP_LOCAL));
    CHECK(has_code(&cf, DUST_E_UNRESOLVED));
    check_free(&cf);
    return 0;
}

static int test_immutable_assignment(void) {
    static const char source[] =
        "fn f() -> i32 { let x: i32 = 1; x = 2; return x; }\n";
    CheckFixture cf;
    CHECK_INT_EQ(check_init(&cf, source, false), 0);
    CHECK(has_code(&cf, DUST_E_IMMUTABLE));
    check_free(&cf);
    return 0;
}

static int test_missing_return(void) {
    static const char source[] = "fn f() -> i32 { let x: i32 = 1; }\n";
    CheckFixture cf;
    CHECK_INT_EQ(check_init(&cf, source, false), 0);
    CHECK(has_code(&cf, DUST_E_MISSING_RETURN));
    check_free(&cf);
    return 0;
}

static int test_literal_range(void) {
    static const char source[] =
        "fn a() -> u8 { return 256; }\n"
        "fn b() -> i8 { return -129; }\n"
        "fn c() -> u8 { return -1; }\n";
    CheckFixture cf;
    CHECK_INT_EQ(check_init(&cf, source, false), 0);
    CHECK(dust_diagnostics_has_errors(&cf.diags));
    CHECK(has_code(&cf, DUST_E_LITERAL_RANGE));
    CHECK(has_code(&cf, DUST_E_BAD_OPERATOR));
    check_free(&cf);
    return 0;
}

static int test_bad_operator_and_division_zero(void) {
    static const char source[] =
        "fn f() -> i32 { let b: bool = true; return b + 1; }\n"
        "fn g() -> i32 { return 10 / 0; }\n";
    CheckFixture cf;
    CHECK_INT_EQ(check_init(&cf, source, false), 0);
    CHECK(has_code(&cf, DUST_E_BAD_OPERATOR));
    CHECK(has_code(&cf, DUST_E_DIV_ZERO));
    check_free(&cf);
    return 0;
}

static int test_call_arity_and_forward_call(void) {
    static const char source[] =
        "fn main() -> i32 { return later(1); }\n"
        "fn later(x: i32) -> i32 { return x; }\n";
    CheckFixture cf;
    CHECK_INT_EQ(check_init(&cf, source, true), 0);
    CHECK(!dust_diagnostics_has_errors(&cf.diags));
    check_free(&cf);

    CHECK_INT_EQ(check_init(&cf,
        "fn f() -> i32 { return g(1, 2); }\n"
        "fn g(x: i32) -> i32 { return x; }\n", false), 0);
    CHECK(has_code(&cf, DUST_E_ARG_COUNT));
    check_free(&cf);
    return 0;
}

static int test_main_requirements(void) {
    CheckFixture cf;
    CHECK_INT_EQ(check_init(&cf, "fn f() -> i32 { return 0; }\n", true), 0);
    CHECK(has_code(&cf, DUST_E_MAIN));
    check_free(&cf);

    CHECK_INT_EQ(check_init(&cf, "fn main(x: i32) -> i32 { return x; }\n",
                            true), 0);
    CHECK(has_code(&cf, DUST_E_MAIN));
    check_free(&cf);

    CHECK_INT_EQ(check_init(&cf, "fn main() -> u32 { return 0; }\n", true), 0);
    CHECK(has_code(&cf, DUST_E_MAIN));
    check_free(&cf);
    return 0;
}

static int test_builtins_and_strings(void) {
    static const char source[] =
        "fn main() -> i32 { print_str(\"hi\\n\"); print_i32(42); "
        "print_u32(7); print_bool(true); return 0; }\n";
    CheckFixture cf;
    CHECK_INT_EQ(check_init(&cf, source, true), 0);
    CHECK(!dust_diagnostics_has_errors(&cf.diags));
    CHECK(cf.hir->functions[0]->body[0]->as.expr.value->kind == DUST_HIR_CALL);
    check_free(&cf);
    return 0;
}

static int test_constants(void) {
    static const char source[] =
        "const N: i32 = 40 + 2;\n"
        "fn main() -> i32 { return N; }\n";
    CheckFixture cf;
    const DustHirExpr *ret;
    CHECK_INT_EQ(check_init(&cf, source, true), 0);
    CHECK(!dust_diagnostics_has_errors(&cf.diags));
    ret = cf.hir->functions[0]->body[0]->as.ret.value;
    CHECK_INT_EQ(ret->kind, DUST_HIR_INT);
    CHECK(ret->as.int_lit.bits == 42);
    check_free(&cf);

    CHECK_INT_EQ(check_init(&cf,
        "const N: u8 = 250 + 10;\nfn main() -> i32 { return 0; }\n",
        true), 0);
    CHECK(has_code(&cf, DUST_E_CONST_EVAL));
    check_free(&cf);
    return 0;
}

static int test_duplicate_declarations_and_params(void) {
    static const char source[] =
        "fn f(x: i32, x: i32) -> i32 { return x; }\n"
        "fn f() -> i32 { return 0; }\n"
        "const f: i32 = 1;\n";
    CheckFixture cf;
    CHECK_INT_EQ(check_init(&cf, source, false), 0);
    CHECK(has_code(&cf, DUST_E_DUP_PARAM));
    CHECK(has_code(&cf, DUST_E_DUPLICATE));
    check_free(&cf);
    return 0;
}

static int test_struct_enum_declarations(void) {
    static const char source[] =
        "struct S { a: i32, a: u8, }\n"
        "enum E { A, A, B(i32), }\n"
        "fn main() -> i32 { return 0; }\n";
    CheckFixture cf;
    CHECK_INT_EQ(check_init(&cf, source, true), 0);
    CHECK(has_code(&cf, DUST_E_DUP_FIELD));
    check_free(&cf);
    return 0;
}

static int test_unsupported_aggregate_use(void) {
    static const char source[] =
        "struct S { a: [i32; 2], }\n"
        "fn main() -> i32 { return 0; }\n";
    CheckFixture cf;
    CHECK_INT_EQ(check_init(&cf, source, false), 0);
    CHECK(has_code(&cf, DUST_E_UNSUPPORTED_TYPE));
    check_free(&cf);
    return 0;
}

static int test_struct_construction_and_fields(void) {
    static const char source[] =
        "struct Point { x: i32, y: i32 }\n"
        "fn sum(p: Point) -> i32 { return p.x + p.y; }\n"
        "fn main() -> i32 { let p: Point = Point { y: 22, x: 20 }; "
        "var q: Point = Point { x: 1, y: 2 }; q.y = 3; "
        "return sum(p) + q.x + q.y; }\n";
    CheckFixture cf;
    CHECK_INT_EQ(check_init(&cf, source, true), 0);
    CHECK(!dust_diagnostics_has_errors(&cf.diags));
    CHECK(cf.hir != NULL);
    CHECK_SIZE_EQ(cf.hir->struct_count, 1);
    CHECK_STR_EQ(cf.hir->structs[0].name, "Point");
    CHECK_SIZE_EQ(cf.hir->structs[0].field_count, 2);
    CHECK_STR_EQ(cf.hir->structs[0].fields[0].name, "x");
    CHECK_STR_EQ(cf.hir->structs[0].fields[1].name, "y");
    check_free(&cf);
    return 0;
}

static int test_struct_errors(void) {
    CheckFixture cf;
    CHECK_INT_EQ(check_init(&cf,
        "struct P { x: i32, y: i32 }\n"
        "fn main() -> i32 { let p: P = P { x: 1 }; return 0; }\n",
        false), 0);
    CHECK(has_code(&cf, DUST_E_TYPE_MISMATCH));
    check_free(&cf);

    CHECK_INT_EQ(check_init(&cf,
        "struct P { x: i32 }\n"
        "fn main() -> i32 { let p: P = P { x: 1, x: 2 }; return 0; }\n",
        false), 0);
    CHECK(has_code(&cf, DUST_E_DUP_FIELD));
    check_free(&cf);

    CHECK_INT_EQ(check_init(&cf,
        "struct P { x: i32 }\n"
        "fn main() -> i32 { let p: P = P { x: 1 }; return p.y; }\n",
        false), 0);
    CHECK(has_code(&cf, DUST_E_TYPE_MISMATCH));
    check_free(&cf);

    CHECK_INT_EQ(check_init(&cf,
        "struct P { x: i32 }\n"
        "fn main() -> i32 { let p: P = P { x: 1 }; p.x = 2; return p.x; }\n",
        false), 0);
    CHECK(has_code(&cf, DUST_E_IMMUTABLE));
    check_free(&cf);

    CHECK_INT_EQ(check_init(&cf,
        "fn main() -> i32 { let x: i32 = 1; return x.y; }\n",
        false), 0);
    CHECK(has_code(&cf, DUST_E_TYPE_MISMATCH));
    check_free(&cf);

    CHECK_INT_EQ(check_init(&cf,
        "fn main() -> i32 { let p: Nope = Nope { x: 1 }; return 0; }\n",
        false), 0);
    CHECK(has_code(&cf, DUST_E_UNKNOWN_TYPE));
    check_free(&cf);
    return 0;
}

static int test_nested_assignment_rejected(void) {
    static const char source[] =
        "fn f() -> i32 { var a: i32 = 0; var b: i32 = 0; a = b = 1; return a; }\n";
    CheckFixture cf;
    CHECK_INT_EQ(check_init(&cf, source, false), 0);
    CHECK(has_code(&cf, DUST_E_BAD_ASSIGN));
    check_free(&cf);
    return 0;
}

static int test_shift_count_and_compound_mutability(void) {
    static const char source[] =
        "fn f() -> i32 { return 1 << 32; }\n"
        "fn g() -> i32 { let x: i32 = 1; x += 1; return x; }\n";
    CheckFixture cf;
    CHECK_INT_EQ(check_init(&cf, source, false), 0);
    CHECK(has_code(&cf, DUST_E_BAD_OPERATOR));
    CHECK(has_code(&cf, DUST_E_IMMUTABLE));
    check_free(&cf);
    return 0;
}


static int test_string_comparison_rejected(void) {
    static const char source[] =
        "fn f() -> bool { let a: str = \"x\"; let b: str = \"y\"; return a == b; }\n";
    CheckFixture cf;
    CHECK_INT_EQ(check_init(&cf, source, false), 0);
    CHECK(has_code(&cf, DUST_E_BAD_OPERATOR));
    check_free(&cf);
    return 0;
}


static int test_control_flow_and_scopes(void) {
    static const char source[] =
        "fn main() -> i32 { var i: i32 = 0; while i < 3 { i += 1; } "
        "if i == 3 { print_str(\"ok\"); } else { print_str(\"bad\"); } "
        "loop { break; } return 0; }\n";
    CheckFixture cf;
    CHECK_INT_EQ(check_init(&cf, source, true), 0);
    CHECK(!dust_diagnostics_has_errors(&cf.diags));
    CHECK_INT_EQ(cf.hir->functions[0]->body[1]->kind, DUST_HIR_STMT_WHILE);
    CHECK_INT_EQ(cf.hir->functions[0]->body[2]->kind, DUST_HIR_STMT_IF);
    CHECK_INT_EQ(cf.hir->functions[0]->body[3]->kind, DUST_HIR_STMT_LOOP);
    check_free(&cf);
    return 0;
}

static int test_if_both_branches_return(void) {
    static const char source[] =
        "fn f(x: bool) -> i32 { if x { return 1; } else { return 2; } }\n";
    CheckFixture cf;
    CHECK_INT_EQ(check_init(&cf, source, false), 0);
    CHECK(!dust_diagnostics_has_errors(&cf.diags));
    check_free(&cf);

    CHECK_INT_EQ(check_init(&cf,
        "fn f(x: bool) -> i32 { if x { return 1; } }\n", false), 0);
    CHECK(has_code(&cf, DUST_E_MISSING_RETURN));
    check_free(&cf);
    return 0;
}

static int test_branch_scope_and_shadowing(void) {
    static const char source[] =
        "fn f() -> i32 { let x: i32 = 1; if true { let x: i32 = 2; print_i32(x); } "
        "print_i32(x); return x; }\n";
    CheckFixture cf;
    CHECK_INT_EQ(check_init(&cf, source, false), 0);
    CHECK(!dust_diagnostics_has_errors(&cf.diags));
    check_free(&cf);

    CHECK_INT_EQ(check_init(&cf,
        "fn f() -> i32 { if true { let y: i32 = 1; } return y; }\n", false), 0);
    CHECK(has_code(&cf, DUST_E_UNRESOLVED));
    check_free(&cf);
    return 0;
}

static int test_loop_control_and_condition_types(void) {
    static const char source[] =
        "fn a() -> i32 { break; return 0; }\n"
        "fn b() -> i32 { if 1 { return 0; } return 1; }\n"
        "fn c() -> i32 { while 1 { break; } return 0; }\n";
    CheckFixture cf;
    CHECK_INT_EQ(check_init(&cf, source, false), 0);
    CHECK(has_code(&cf, DUST_E_LOOP_CONTROL));
    CHECK(has_code(&cf, DUST_E_TYPE_MISMATCH));
    check_free(&cf);
    return 0;
}


static int test_arrays_and_bounds_types(void) {
    static const char source[] =
        "fn sum3(xs: [i32; 3]) -> i32 { return xs[0] + xs[1] + xs[2]; }\n"
        "fn make3() -> [i32; 3] { return [1, 2, 3]; }\n"
        "fn main() -> i32 { let xs: [i32; 3] = make3(); var ys: [i32; 3] = [4, 5, 6]; "
        "ys[0] = xs[2]; ys[1] += 1; let zs: [i32; 3] = ys; return sum3(zs); }\n";
    CheckFixture cf;
    CHECK_INT_EQ(check_init(&cf, source, true), 0);
    CHECK(!dust_diagnostics_has_errors(&cf.diags));
    CHECK_INT_EQ(cf.hir->functions[0]->locals[0].type.kind, DUST_STYPE_ARRAY);
    CHECK_INT_EQ(cf.hir->functions[0]->locals[0].type.array_len, 3);
    CHECK_INT_EQ(cf.hir->functions[1]->return_type.kind, DUST_STYPE_ARRAY);
    check_free(&cf);
    return 0;
}

static int test_array_errors(void) {
    static const char source[] =
        "fn a() -> i32 { let xs: [i32; 2] = [1, 2, 3]; return 0; }\n"
        "fn b() -> i32 { let xs: [i32; 2] = [1, 2]; return xs[true]; }\n"
        "fn c() -> i32 { let xs: [i32; 2] = [1, 2]; return xs == xs; }\n"
        "fn d() -> i32 { let xs: [i32; 2] = []; return 0; }\n";
    CheckFixture cf;
    CHECK_INT_EQ(check_init(&cf, source, false), 0);
    CHECK(has_code(&cf, DUST_E_TYPE_MISMATCH));
    CHECK(has_code(&cf, DUST_E_BAD_OPERATOR));
    CHECK(has_code(&cf, DUST_E_UNSUPPORTED_TYPE));
    check_free(&cf);
    return 0;
}

static int test_array_element_assignment_requires_mutable(void) {
    static const char source[] =
        "fn f() -> i32 { let xs: [i32; 2] = [1, 2]; xs[0] = 3; return xs[0]; }\n";
    CheckFixture cf;
    CHECK_INT_EQ(check_init(&cf, source, false), 0);
    CHECK(has_code(&cf, DUST_E_IMMUTABLE));
    check_free(&cf);
    return 0;
}

static int test_integer_casts(void) {
    static const char source[] =
        "fn f(x: i32) -> u8 { return x as u8; }\n"
        "fn main() -> i32 { return f(200) as i32; }\n";
    CheckFixture cf;
    CHECK_INT_EQ(check_init(&cf, source, false), 0);
    check_free(&cf);
    return 0;
}

static int test_cast_type_errors(void) {
    static const char source[] =
        "fn f(x: bool) -> i32 { return x as i32; }\n"
        "fn g(x: i32) -> bool { return x as bool; }\n";
    CheckFixture cf;
    CHECK_INT_EQ(check_init(&cf, source, false), 0);
    CHECK(dust_diagnostics_has_errors(&cf.diags));
    CHECK(has_code(&cf, DUST_E_BAD_OPERATOR));
    check_free(&cf);
    return 0;
}

static int test_enum_match_types(void) {
    static const char source[] =
        "enum Color { Red, Green, Blue }\n"
        "fn name(c: Color) -> i32 {\n"
        "  match c {\n"
        "    Color::Red => { return 10; }\n"
        "    Color::Green => { return 20; }\n"
        "    Color::Blue => { return 30; }\n"
        "  }\n"
        "  return 0;\n"
        "}\n"
        "fn main() -> i32 { let a: Color = Color::Green; return name(a); }\n";
    CheckFixture cf;
    CHECK_INT_EQ(check_init(&cf, source, true), 0);
    CHECK(!dust_diagnostics_has_errors(&cf.diags));
    CHECK_SIZE_EQ(cf.hir->enum_count, 1);
    CHECK_STR_EQ(cf.hir->enums[0].name, "Color");
    CHECK_SIZE_EQ(cf.hir->enums[0].variant_count, 3);
    CHECK_STR_EQ(cf.hir->enums[0].variants[0].name, "Red");
    CHECK_STR_EQ(cf.hir->enums[0].variants[2].name, "Blue");
    CHECK_INT_EQ(cf.hir->functions[0]->body[0]->kind, DUST_HIR_STMT_MATCH);
    CHECK_SIZE_EQ(cf.hir->functions[0]->body[0]->as.match_stmt.arm_count, 3);
    CHECK_INT_EQ(cf.hir->functions[1]->body[0]->as.binding.init->kind,
                 DUST_HIR_ENUM_CTOR);
    check_free(&cf);
    return 0;
}

static int test_enum_match_errors(void) {
    CheckFixture cf;
    /* Non-exhaustive match. */
    CHECK_INT_EQ(check_init(&cf,
        "enum E { A, B, C }\n"
        "fn main() -> i32 { let e: E = E::A; "
        "match e { E::A => { return 1; } E::B => { return 2; } } return 0; }\n",
        false), 0);
    CHECK(has_code(&cf, DUST_E_NONEXHAUSTIVE));
    check_free(&cf);

    /* Unknown variant in construction. */
    CHECK_INT_EQ(check_init(&cf,
        "enum E { A }\n"
        "fn main() -> i32 { let e: E = E::Z; return 0; }\n",
        false), 0);
    CHECK(has_code(&cf, DUST_E_MATCH_ARM));
    check_free(&cf);

    /* Duplicate match arm. */
    CHECK_INT_EQ(check_init(&cf,
        "enum E { A, B }\n"
        "fn main() -> i32 { let e: E = E::A; "
        "match e { E::A => { return 1; } E::A => { return 2; } } return 0; }\n",
        false), 0);
    CHECK(has_code(&cf, DUST_E_MATCH_ARM));
    CHECK(has_code(&cf, DUST_E_NONEXHAUSTIVE));
    check_free(&cf);

    /* Pattern from a different enum type. */
    CHECK_INT_EQ(check_init(&cf,
        "enum E { A }\n"
        "enum F { A }\n"
        "fn main() -> i32 { let e: E = E::A; "
        "match e { F::A => { return 1; } } return 0; }\n",
        false), 0);
    CHECK(has_code(&cf, DUST_E_MATCH_ARM));
    check_free(&cf);

    /* Non-enum scrutinee. */
    CHECK_INT_EQ(check_init(&cf,
        "fn main() -> i32 { match 1 { } return 0; }\n",
        false), 0);
    CHECK(has_code(&cf, DUST_E_TYPE_MISMATCH));
    check_free(&cf);

    return 0;
}

static int test_enum_payload_types(void) {
    static const char source[] =
        "enum Shape { Point, Circle(i32), Rect(i32, i32) }\n"
        "fn area(s: Shape) -> i32 {\n"
        "  match s {\n"
        "    Shape::Point => { return 0; }\n"
        "    Shape::Circle(r) => { return r * r * 3; }\n"
        "    Shape::Rect(w, h) => { return w * h; }\n"
        "  }\n"
        "  return 0;\n"
        "}\n"
        "fn main() -> i32 { let c: Shape = Shape::Circle(4); return area(c); }\n";
    CheckFixture cf;
    const DustHirEnum *shape;
    const DustHirExpr *ctor;
    const DustHirStmt *match_stmt;
    CHECK_INT_EQ(check_init(&cf, source, true), 0);
    CHECK(!dust_diagnostics_has_errors(&cf.diags));
    shape = &cf.hir->enums[0];
    CHECK_SIZE_EQ(shape->variant_count, 3);
    CHECK_SIZE_EQ(shape->variants[0].payload_count, 0);
    CHECK_SIZE_EQ(shape->variants[1].payload_count, 1);
    CHECK_INT_EQ(shape->variants[1].payload[0].kind, DUST_STYPE_I32);
    CHECK_SIZE_EQ(shape->variants[2].payload_count, 2);
    CHECK_INT_EQ(shape->variants[2].payload[1].kind, DUST_STYPE_I32);
    ctor = cf.hir->functions[1]->body[0]->as.binding.init;
    CHECK_INT_EQ(ctor->kind, DUST_HIR_ENUM_CTOR);
    CHECK_SIZE_EQ(ctor->as.enum_ctor.payload_count, 1);
    CHECK_INT_EQ(ctor->as.enum_ctor.payload_values[0]->type.kind,
                 DUST_STYPE_I32);
    match_stmt = cf.hir->functions[0]->body[0];
    CHECK_INT_EQ(match_stmt->kind, DUST_HIR_STMT_MATCH);
    CHECK_SIZE_EQ(match_stmt->as.match_stmt.arms[0].binding_count, 0);
    CHECK_SIZE_EQ(match_stmt->as.match_stmt.arms[1].binding_count, 1);
    CHECK_SIZE_EQ(match_stmt->as.match_stmt.arms[2].binding_count, 2);
    CHECK_SIZE_EQ(cf.hir->functions[0]
                      ->locals[match_stmt->as.match_stmt.arms[2].binding_slots[1]]
                      .type.kind,
                  DUST_STYPE_I32);
    check_free(&cf);

    /* Static string payloads are within the scalar payload subset. */
    CHECK_INT_EQ(check_init(&cf,
        "enum E { S(str) }\n"
        "fn f(e: E) { match e { E::S(s) => { print_str(s); } } }\n"
        "fn main() -> i32 { f(E::S(\"hi\")); return 0; }\n",
        false), 0);
    CHECK(!dust_diagnostics_has_errors(&cf.diags));
    CHECK_INT_EQ(cf.hir->enums[0].variants[0].payload[0].kind,
                 DUST_STYPE_STR);
    check_free(&cf);
    return 0;
}

static int test_enum_payload_errors(void) {
    CheckFixture cf;
    /* Constructor arity mismatch. */
    CHECK_INT_EQ(check_init(&cf,
        "enum E { A, C(u32) }\n"
        "fn main() -> i32 { let e: E = E::C(); return 0; }\n",
        false), 0);
    CHECK(has_code(&cf, DUST_E_ARG_COUNT));
    check_free(&cf);

    /* Constructor payload type mismatch. */
    CHECK_INT_EQ(check_init(&cf,
        "enum E { C(u32) }\n"
        "fn main() -> i32 { let e: E = E::C(true); return 0; }\n",
        false), 0);
    CHECK(has_code(&cf, DUST_E_TYPE_MISMATCH));
    check_free(&cf);

    /* Pattern binding arity mismatch. */
    CHECK_INT_EQ(check_init(&cf,
        "enum E { C(u32) }\n"
        "fn f(e: E) -> i32 { match e { E::C() => { return 1; } } return 0; }\n"
        "fn main() -> i32 { return 0; }\n",
        false), 0);
    CHECK(has_code(&cf, DUST_E_ARG_COUNT));
    check_free(&cf);

    /* Duplicate payload binding names. */
    CHECK_INT_EQ(check_init(&cf,
        "enum E { R(u32, u32) }\n"
        "fn f(e: E) -> i32 { match e { E::R(a, a) => { return 1; } } return 0; }\n"
        "fn main() -> i32 { return 0; }\n",
        false), 0);
    CHECK(has_code(&cf, DUST_E_DUP_LOCAL));
    check_free(&cf);

    /* Unsupported payload field type. */
    CHECK_INT_EQ(check_init(&cf,
        "enum E { A([i32; 2]) }\n"
        "fn main() -> i32 { return 0; }\n",
        false), 0);
    CHECK(has_code(&cf, DUST_E_UNSUPPORTED_TYPE));
    check_free(&cf);
    return 0;
}

static int test_slice_types(void) {
    static const char source[] =
        "fn f(xs: [i32; 3]) -> i32 {\n"
        "  let s: [i32] = xs[1..3];\n"
        "  let t: [i32] = s[0..1];\n"
        "  let u: [i32] = xs[..];\n"
        "  return s[0] + t[0] + u[0];\n"
        "}\n"
        "fn g(xs: [i32]) -> i32 { let z: [i32] = xs[1..]; return z[0]; }\n";
    CheckFixture cf;
    CHECK_INT_EQ(check_init(&cf, source, false), 0);
    CHECK(!dust_diagnostics_has_errors(&cf.diags));
    CHECK(cf.hir != NULL);
    check_free(&cf);
    return 0;
}

static int test_slice_errors(void) {
    static const char escape_source[] =
        "fn f(xs: [i32; 3]) -> [i32] { return xs[1..3]; }\n";
    static const char bound_source[] =
        "fn f(xs: [i32; 3]) -> i32 { let s: [i32] = xs[true..3]; return s[0]; }\n";
    static const char elem_mismatch_source[] =
        "fn f(xs: [i32; 3]) -> i32 { let s: [u8] = xs[1..3]; return 0; }\n";
    static const char index_bound_source[] =
        "fn f(xs: [i32; 3]) -> i32 { let s: [i32] = xs[1..3]; return s[true]; }\n";
    static const char non_local_source[] =
        "fn f(xs: [i32; 3]) -> i32 { let s: [i32] = (xs)[1..3]; return 0; }\n";
    CheckFixture cf;
    CHECK_INT_EQ(check_init(&cf, escape_source, false), 0);
    CHECK(has_code(&cf, DUST_E_UNSUPPORTED_TYPE));
    check_free(&cf);
    CHECK_INT_EQ(check_init(&cf, bound_source, false), 0);
    CHECK(has_code(&cf, DUST_E_TYPE_MISMATCH));
    check_free(&cf);
    CHECK_INT_EQ(check_init(&cf, elem_mismatch_source, false), 0);
    CHECK(has_code(&cf, DUST_E_TYPE_MISMATCH));
    check_free(&cf);
    CHECK_INT_EQ(check_init(&cf, index_bound_source, false), 0);
    CHECK(has_code(&cf, DUST_E_TYPE_MISMATCH));
    check_free(&cf);
    CHECK_INT_EQ(check_init(&cf, non_local_source, false), 0);
    CHECK(has_code(&cf, DUST_E_UNSUPPORTED_TYPE));
    check_free(&cf);
    return 0;
}

static int test_buffer_types(void) {
    static const char source[] =
        "fn main() -> i32 {\n"
        "  var b: Buf = buf_new();\n"
        "  b = buf_push(b, 65);\n"
        "  let n: usize = buf_len(b);\n"
        "  let v: u8 = buf_get(b, 0);\n"
        "  let s: str = buf_as_str(b);\n"
        "  print_str(s);\n"
        "  print_u32(n as u32);\n"
        "  print_u32(v as u32);\n"
        "  buf_free(b);\n"
        "  return 0;\n"
        "}\n";
    CheckFixture cf;
    CHECK_INT_EQ(check_init(&cf, source, true), 0);
    CHECK(!dust_diagnostics_has_errors(&cf.diags));
    CHECK(cf.hir != NULL);
    check_free(&cf);
    return 0;
}

static int test_buffer_errors(void) {
    static const char bad_value[] =
        "fn main() -> i32 {\n"
        "  var b: Buf = buf_new();\n"
        "  let x: i32 = 5;\n"
        "  b = buf_push(b, x);\n"
        "  return 0;\n"
        "}\n";
    static const char bad_index[] =
        "fn main() -> i32 {\n"
        "  var b: Buf = buf_new();\n"
        "  let v: u8 = buf_get(b, true);\n"
        "  return 0;\n"
        "}\n";
    static const char bad_binding[] =
        "fn main() -> i32 {\n"
        "  var b: Buf = buf_new();\n"
        "  let s: str = b;\n"
        "  return 0;\n"
        "}\n";
    static const char bad_arity[] =
        "fn main() -> i32 {\n"
        "  var b: Buf = buf_new();\n"
        "  b = buf_push(b);\n"
        "  return 0;\n"
        "}\n";
    CheckFixture cf;
    CHECK_INT_EQ(check_init(&cf, bad_value, true), 0);
    CHECK(has_code(&cf, DUST_E_TYPE_MISMATCH));
    check_free(&cf);
    CHECK_INT_EQ(check_init(&cf, bad_index, true), 0);
    CHECK(has_code(&cf, DUST_E_TYPE_MISMATCH));
    check_free(&cf);
    CHECK_INT_EQ(check_init(&cf, bad_binding, true), 0);
    CHECK(has_code(&cf, DUST_E_TYPE_MISMATCH));
    check_free(&cf);
    CHECK_INT_EQ(check_init(&cf, bad_arity, true), 0);
    CHECK(has_code(&cf, DUST_E_ARG_COUNT));
    check_free(&cf);
    return 0;
}

static int test_move_semantics(void) {
    static const char use_after_free[] =
        "fn main() -> i32 {\n"
        "  var b: Buf = buf_new();\n"
        "  buf_free(b);\n"
        "  print_u32(buf_len(b) as u32);\n"
        "  return 0;\n"
        "}\n";
    static const char use_after_push_no_reassign[] =
        "fn main() -> i32 {\n"
        "  var b: Buf = buf_new();\n"
        "  buf_push(b, 65);\n"
        "  print_u32(buf_len(b) as u32);\n"
        "  return 0;\n"
        "}\n";
    static const char ok_push_reassign[] =
        "fn main() -> i32 {\n"
        "  var b: Buf = buf_new();\n"
        "  b = buf_push(b, 65);\n"
        "  print_u32(buf_len(b) as u32);\n"
        "  buf_free(b);\n"
        "  return 0;\n"
        "}\n";
    static const char ok_branch_early_return[] =
        "fn main() -> i32 {\n"
        "  let b: Buf = fs_read(cap_fs(), \"nope\");\n"
        "  if buf_is_err(b) {\n"
        "    buf_free(b);\n"
        "    return 2;\n"
        "  }\n"
        "  print_u32(buf_len(b) as u32);\n"
        "  buf_free(b);\n"
        "  return 0;\n"
        "}\n";
    CheckFixture cf;
    CHECK_INT_EQ(check_init(&cf, use_after_free, true), 0);
    CHECK(has_code(&cf, DUST_E_USE_AFTER_MOVE));
    check_free(&cf);
    CHECK_INT_EQ(check_init(&cf, use_after_push_no_reassign, true), 0);
    CHECK(has_code(&cf, DUST_E_USE_AFTER_MOVE));
    check_free(&cf);
    CHECK_INT_EQ(check_init(&cf, ok_push_reassign, true), 0);
    CHECK(!dust_diagnostics_has_errors(&cf.diags));
    check_free(&cf);
    CHECK_INT_EQ(check_init(&cf, ok_branch_early_return, true), 0);
    CHECK(!dust_diagnostics_has_errors(&cf.diags));
    check_free(&cf);
    return 0;
}

static int test_user_buf_move(void) {
    static const char valid_pass_through[] =
        "fn mirror(b: own Buf) -> Buf { return b; }\n"
        "fn main() -> i32 {\n"
        "  var b: Buf = buf_new();\n"
        "  b = mirror(b);\n"
        "  buf_free(b);\n"
        "  return 0;\n"
        "}\n";
    static const char use_after_user_move[] =
        "fn consume(b: own Buf) -> () { buf_free(b); }\n"
        "fn main() -> i32 {\n"
        "  var b: Buf = buf_new();\n"
        "  consume(b);\n"
        "  print_u32(buf_len(b) as u32);\n"
        "  return 0;\n"
        "}\n";
    static const char make_return[] =
        "fn make() -> Buf { return buf_new(); }\n"
        "fn main() -> i32 {\n"
        "  let b: Buf = make();\n"
        "  buf_free(b);\n"
        "  return 0;\n"
        "}\n";
    static const char plain_param_is_borrow[] =
        "fn len(b: Buf) -> usize { return buf_len(b); }\n"
        "fn main() -> i32 {\n"
        "  var b: Buf = buf_new();\n"
        "  print_u32(len(b) as u32);\n"
        "  buf_free(b);\n"
        "  return 0;\n"
        "}\n";
    static const char own_on_copy_rejected[] =
        "fn f(x: own i32) -> i32 { return x; }\n"
        "fn main() -> i32 { return f(1); }\n";
    CheckFixture cf;
    CHECK_INT_EQ(check_init(&cf, valid_pass_through, true), 0);
    CHECK(!dust_diagnostics_has_errors(&cf.diags));
    check_free(&cf);
    CHECK_INT_EQ(check_init(&cf, use_after_user_move, true), 0);
    CHECK(has_code(&cf, DUST_E_USE_AFTER_MOVE));
    check_free(&cf);
    CHECK_INT_EQ(check_init(&cf, make_return, true), 0);
    CHECK(!dust_diagnostics_has_errors(&cf.diags));
    check_free(&cf);
    CHECK_INT_EQ(check_init(&cf, plain_param_is_borrow, true), 0);
    CHECK(!dust_diagnostics_has_errors(&cf.diags));
    check_free(&cf);
    CHECK_INT_EQ(check_init(&cf, own_on_copy_rejected, true), 0);
    CHECK(has_code(&cf, DUST_E_UNSUPPORTED_TYPE));
    check_free(&cf);
    return 0;
}

static int test_str_escape(void) {
    static const char literal_ok[] =
        "fn f() -> str { return \"hi\"; }\n";
    static const char local_rejected[] =
        "fn f(s: str) -> str { return s; }\n";
    static const char buf_view_rejected[] =
        "fn f(b: Buf) -> str { return buf_as_str(b); }\n";
    CheckFixture cf;
    CHECK_INT_EQ(check_init(&cf, literal_ok, false), 0);
    CHECK(!dust_diagnostics_has_errors(&cf.diags));
    check_free(&cf);
    CHECK_INT_EQ(check_init(&cf, local_rejected, false), 0);
    CHECK(has_code(&cf, DUST_E_UNSUPPORTED_TYPE));
    check_free(&cf);
    CHECK_INT_EQ(check_init(&cf, buf_view_rejected, false), 0);
    CHECK(has_code(&cf, DUST_E_UNSUPPORTED_TYPE));
    check_free(&cf);
    return 0;
}

static int test_borrow_aliasing(void) {
    static const char shared_coexist[] =
        "fn f() { var x: i32 = 1; let p: &i32 = &x; let q: &i32 = &x; }\n";
    static const char exclusive_then_shared[] =
        "fn f() { var x: i32 = 1; let p: &mut i32 = &mut x; "
        "let q: &i32 = &x; }\n";
    static const char shared_then_exclusive[] =
        "fn f() { var x: i32 = 1; let p: &i32 = &x; "
        "let q: &mut i32 = &mut x; }\n";
    static const char mutate_while_shared[] =
        "fn f() { var x: i32 = 1; let p: &i32 = &x; x = 2; }\n";
    static const char mutate_while_exclusive[] =
        "fn f() { var x: i32 = 1; let p: &mut i32 = &mut x; x = 2; }\n";
    static const char read_while_exclusive[] =
        "fn f() { var x: i32 = 1; let p: &mut i32 = &mut x; "
        "let y: i32 = x; }\n";
    static const char immutable_mut_borrow[] =
        "fn f() { let x: i32 = 1; let p: &mut i32 = &mut x; }\n";
    static const char block_scoped_ok[] =
        "fn f() { var x: i32 = 1; { let p: &i32 = &x; } "
        "{ let q: &mut i32 = &mut x; } }\n";
    static const char return_ref[] =
        "fn f() -> &i32 { var x: i32 = 1; return &x; }\n";
    static const char field_borrow[] =
        "struct S { a: i32 }\n"
        "fn f() { var s: S = S { a: 1 }; let p: &i32 = &s.a; }\n";
    static const char index_borrow[] =
        "fn f() { var a: [i32; 2] = [1, 2]; let p: &i32 = &a[0]; }\n";
    CheckFixture cf;
    CHECK_INT_EQ(check_init(&cf, shared_coexist, false), 0);
    CHECK(!dust_diagnostics_has_errors(&cf.diags));
    check_free(&cf);
    CHECK_INT_EQ(check_init(&cf, exclusive_then_shared, false), 0);
    CHECK(has_code(&cf, DUST_E_BORROW_CONFLICT));
    check_free(&cf);
    CHECK_INT_EQ(check_init(&cf, shared_then_exclusive, false), 0);
    CHECK(has_code(&cf, DUST_E_BORROW_CONFLICT));
    check_free(&cf);
    CHECK_INT_EQ(check_init(&cf, mutate_while_shared, false), 0);
    CHECK(has_code(&cf, DUST_E_BORROW_CONFLICT));
    check_free(&cf);
    CHECK_INT_EQ(check_init(&cf, mutate_while_exclusive, false), 0);
    CHECK(has_code(&cf, DUST_E_BORROW_CONFLICT));
    check_free(&cf);
    CHECK_INT_EQ(check_init(&cf, read_while_exclusive, false), 0);
    CHECK(has_code(&cf, DUST_E_BORROW_CONFLICT));
    check_free(&cf);
    CHECK_INT_EQ(check_init(&cf, immutable_mut_borrow, false), 0);
    CHECK(has_code(&cf, DUST_E_BORROW_MUT));
    check_free(&cf);
    CHECK_INT_EQ(check_init(&cf, block_scoped_ok, false), 0);
    CHECK(!dust_diagnostics_has_errors(&cf.diags));
    check_free(&cf);
    CHECK_INT_EQ(check_init(&cf, return_ref, false), 0);
    CHECK(has_code(&cf, DUST_E_BORROW_ESCAPE));
    check_free(&cf);
    CHECK_INT_EQ(check_init(&cf, field_borrow, false), 0);
    CHECK(!dust_diagnostics_has_errors(&cf.diags));
    check_free(&cf);
    CHECK_INT_EQ(check_init(&cf, index_borrow, false), 0);
    CHECK(!dust_diagnostics_has_errors(&cf.diags));
    check_free(&cf);
    return 0;
}

static int test_noncopy_moves(void) {
    static const char let_move_ok[] =
        "fn main() -> i32 {\n"
        "  var b: Buf = buf_new();\n"
        "  let b2: Buf = b;\n"
        "  buf_free(b2);\n"
        "  return 0;\n"
        "}\n";
    static const char let_move_use_after[] =
        "fn main() -> i32 {\n"
        "  var b: Buf = buf_new();\n"
        "  let b2: Buf = b;\n"
        "  print_u32(buf_len(b) as u32);\n"
        "  buf_free(b2);\n"
        "  return 0;\n"
        "}\n";
    static const char assign_move_use_after[] =
        "fn main() -> i32 {\n"
        "  var b: Buf = buf_new();\n"
        "  var c: Buf = buf_new();\n"
        "  b = c;\n"
        "  print_u32(buf_len(c) as u32);\n"
        "  buf_free(b);\n"
        "  return 0;\n"
        "}\n";
    static const char borrow_param_move_rejected[] =
        "fn f(b: Buf) -> Buf { var out: Buf = b; return out; }\n";
    static const char borrow_param_consume_rejected[] =
        "fn f(b: Buf) -> Buf { return buf_push(b, 1); }\n";
    CheckFixture cf;
    CHECK_INT_EQ(check_init(&cf, let_move_ok, true), 0);
    CHECK(!dust_diagnostics_has_errors(&cf.diags));
    check_free(&cf);
    CHECK_INT_EQ(check_init(&cf, let_move_use_after, true), 0);
    CHECK(has_code(&cf, DUST_E_USE_AFTER_MOVE));
    check_free(&cf);
    CHECK_INT_EQ(check_init(&cf, assign_move_use_after, true), 0);
    CHECK(has_code(&cf, DUST_E_USE_AFTER_MOVE));
    check_free(&cf);
    CHECK_INT_EQ(check_init(&cf, borrow_param_move_rejected, false), 0);
    CHECK(has_code(&cf, DUST_E_BORROW_MOVE));
    check_free(&cf);
    CHECK_INT_EQ(check_init(&cf, borrow_param_consume_rejected, false), 0);
    CHECK(has_code(&cf, DUST_E_BORROW_MOVE));
    check_free(&cf);
    return 0;
}

static int test_ownership_branch_loop(void) {
    static const char branch_move_one_path_use[] =
        "fn main() -> i32 {\n"
        "  var b: Buf = buf_new();\n"
        "  if buf_len(b) == 0 { buf_free(b); }\n"
        "  print_u32(buf_len(b) as u32);\n"
        "  buf_free(b);\n"
        "  return 0;\n"
        "}\n";
    static const char branch_move_both_paths_ok[] =
        "fn main() -> i32 {\n"
        "  var b: Buf = buf_new();\n"
        "  if buf_len(b) == 0 { buf_free(b); } else { buf_free(b); }\n"
        "  return 0;\n"
        "}\n";
    static const char loop_reassign_ok[] =
        "fn main() -> i32 {\n"
        "  var b: Buf = buf_new();\n"
        "  var i: i32 = 0;\n"
        "  while i < 2 {\n"
        "    b = buf_push(b, 65);\n"
        "    i += 1;\n"
        "  }\n"
        "  print_u32(buf_len(b) as u32);\n"
        "  buf_free(b);\n"
        "  return 0;\n"
        "}\n";
    static const char loop_body_drop_ok[] =
        "fn main() -> i32 {\n"
        "  var i: i32 = 0;\n"
        "  while i < 2 {\n"
        "    var h: Handle = handle_new();\n"
        "    handle_dispose(h);\n"
        "    i += 1;\n"
        "  }\n"
        "  return 0;\n"
        "}\n";
    CheckFixture cf;
    CHECK_INT_EQ(check_init(&cf, branch_move_one_path_use, true), 0);
    CHECK(has_code(&cf, DUST_E_USE_AFTER_MOVE));
    check_free(&cf);
    CHECK_INT_EQ(check_init(&cf, branch_move_both_paths_ok, true), 0);
    CHECK(!dust_diagnostics_has_errors(&cf.diags));
    check_free(&cf);
    CHECK_INT_EQ(check_init(&cf, loop_reassign_ok, true), 0);
    CHECK(!dust_diagnostics_has_errors(&cf.diags));
    check_free(&cf);
    CHECK_INT_EQ(check_init(&cf, loop_body_drop_ok, true), 0);
    CHECK(!dust_diagnostics_has_errors(&cf.diags));
    check_free(&cf);
    return 0;
}

static int test_linear_values(void) {
    static const char dispose_ok[] =
        "fn main() -> i32 {\n"
        "  var h: Handle = handle_new();\n"
        "  print_i32(handle_use(h));\n"
        "  handle_dispose(h);\n"
        "  return 0;\n"
        "}\n";
    static const char forget_ok[] =
        "fn main() -> i32 {\n"
        "  var h: Handle = handle_new();\n"
        "  forget(h);\n"
        "  return 0;\n"
        "}\n";
    static const char missing[] =
        "fn main() -> i32 {\n"
        "  var h: Handle = handle_new();\n"
        "  print_i32(handle_use(h));\n"
        "  return 0;\n"
        "}\n";
    static const char double_dispose[] =
        "fn main() -> i32 {\n"
        "  var h: Handle = handle_new();\n"
        "  handle_dispose(h);\n"
        "  handle_dispose(h);\n"
        "  return 0;\n"
        "}\n";
    static const char forget_non_linear[] =
        "fn main() -> i32 { var x: i32 = 3; forget(x); return x; }\n";
    static const char branch_consume_ok[] =
        "fn main() -> i32 {\n"
        "  var h: Handle = handle_new();\n"
        "  if handle_use(h) == 7 { handle_dispose(h); }\n"
        "  else { forget(h); }\n"
        "  return 0;\n"
        "}\n";
    static const char branch_missing[] =
        "fn main() -> i32 {\n"
        "  var h: Handle = handle_new();\n"
        "  if handle_use(h) == 7 { handle_dispose(h); }\n"
        "  return 0;\n"
        "}\n";
    static const char loop_consume_ok[] =
        "fn main() -> i32 {\n"
        "  var i: i32 = 0;\n"
        "  while i < 2 {\n"
        "    var h: Handle = handle_new();\n"
        "    handle_dispose(h);\n"
        "    i += 1;\n"
        "  }\n"
        "  return 0;\n"
        "}\n";
    CheckFixture cf;
    CHECK_INT_EQ(check_init(&cf, dispose_ok, true), 0);
    CHECK(!dust_diagnostics_has_errors(&cf.diags));
    check_free(&cf);
    CHECK_INT_EQ(check_init(&cf, forget_ok, true), 0);
    CHECK(!dust_diagnostics_has_errors(&cf.diags));
    check_free(&cf);
    CHECK_INT_EQ(check_init(&cf, missing, true), 0);
    CHECK(has_code(&cf, DUST_E_MISSING_LINEAR));
    check_free(&cf);
    CHECK_INT_EQ(check_init(&cf, double_dispose, true), 0);
    CHECK(has_code(&cf, DUST_E_USE_AFTER_MOVE));
    check_free(&cf);
    CHECK_INT_EQ(check_init(&cf, forget_non_linear, true), 0);
    CHECK(has_code(&cf, DUST_E_LINEAR_FORGET));
    check_free(&cf);
    CHECK_INT_EQ(check_init(&cf, branch_consume_ok, true), 0);
    CHECK(!dust_diagnostics_has_errors(&cf.diags));
    check_free(&cf);
    CHECK_INT_EQ(check_init(&cf, branch_missing, true), 0);
    CHECK(has_code(&cf, DUST_E_MISSING_LINEAR));
    check_free(&cf);
    CHECK_INT_EQ(check_init(&cf, loop_consume_ok, true), 0);
    CHECK(!dust_diagnostics_has_errors(&cf.diags));
    check_free(&cf);
    return 0;
}

static int test_ownership_adversarial(void) {
    static const char source[] =
        "fn f1(b: Buf) -> Buf { return buf_push(b, 1); }\n"
        "fn f2() -> &i32 { var x: i32 = 1; return &x; }\n"
        "fn f3() { var x: i32 = 1; let p: &mut i32 = &mut x; let q: &i32 = &x; }\n"
        "fn f4() { let x: i32 = 1; let p: &mut i32 = &mut x; }\n"
        "fn f5() { var h: Handle = handle_new(); }\n"
        "fn f6() { var x: i32 = 1; forget(x); }\n";
    CheckFixture cf;
    CHECK_INT_EQ(check_init(&cf, source, false), 0);
    CHECK(has_code(&cf, DUST_E_BORROW_MOVE));
    CHECK(has_code(&cf, DUST_E_BORROW_ESCAPE));
    CHECK(has_code(&cf, DUST_E_BORROW_CONFLICT));
    CHECK(has_code(&cf, DUST_E_BORROW_MUT));
    CHECK(has_code(&cf, DUST_E_MISSING_LINEAR));
    CHECK(has_code(&cf, DUST_E_LINEAR_FORGET));
    check_free(&cf);
    return 0;
}

static int test_try_operator(void) {
    static const char source[] =
        "enum R { Err(i32), Ok(i32) }\n"
        "fn pass(v: i32) -> R { return R::Ok(v); }\n"
        "fn fail() -> R { return R::Err(7); }\n"
        "fn step(v: R) -> R { let x: i32 = v?; return R::Ok(x + 1); }\n"
        "fn main() -> i32 {\n"
        "  let a: R = pass(10);\n"
        "  let b: R = step(a);\n"
        "  match b { R::Err(e) => { return e; } R::Ok(x) => { return x; } }\n"
        "  return 0;\n"
        "}\n";
    CheckFixture cf;
    CHECK_INT_EQ(check_init(&cf, source, true), 0);
    CHECK(!dust_diagnostics_has_errors(&cf.diags));
    CHECK(cf.hir != NULL);
    check_free(&cf);
    return 0;
}

static int test_try_errors(void) {
    static const char non_enum[] =
        "fn f(x: i32) -> i32 { let y: i32 = x?; return y; }\n"
        "fn main() -> i32 { return 0; }\n";
    static const char three_variants[] =
        "enum E { A(i32), B(i32), C(i32) }\n"
        "fn f(x: E) -> E { let y: i32 = x?; return E::A(y); }\n"
        "fn main() -> i32 { return 0; }\n";
    static const char unit_variant[] =
        "enum E { None, Some(i32) }\n"
        "fn f(x: E) -> E { let y: i32 = x?; return E::Some(y); }\n"
        "fn main() -> i32 { return 0; }\n";
    static const char bad_return[] =
        "enum E { Err(i32), Ok(i32) }\n"
        "fn f(x: E) -> i32 { let y: i32 = x?; return y; }\n"
        "fn main() -> i32 { return 0; }\n";
    static const char err_type_mismatch[] =
        "enum E { Err(u8), Ok(i32) }\n"
        "enum R { Err(i32), Ok(i32) }\n"
        "fn f(x: E) -> R { let y: i32 = x?; return R::Ok(y); }\n"
        "fn main() -> i32 { return 0; }\n";
    CheckFixture cf;
    CHECK_INT_EQ(check_init(&cf, non_enum, false), 0);
    CHECK(has_code(&cf, DUST_E_BAD_TRY));
    check_free(&cf);
    CHECK_INT_EQ(check_init(&cf, three_variants, false), 0);
    CHECK(has_code(&cf, DUST_E_BAD_TRY));
    check_free(&cf);
    CHECK_INT_EQ(check_init(&cf, unit_variant, false), 0);
    CHECK(has_code(&cf, DUST_E_BAD_TRY));
    check_free(&cf);
    CHECK_INT_EQ(check_init(&cf, bad_return, false), 0);
    CHECK(has_code(&cf, DUST_E_BAD_TRY));
    check_free(&cf);
    CHECK_INT_EQ(check_init(&cf, err_type_mismatch, false), 0);
    CHECK(has_code(&cf, DUST_E_BAD_TRY));
    check_free(&cf);
    return 0;
}

int main(void) {
    static const DustTestCase tests[] = {
        { "valid_scalar_program", test_valid_scalar_program },
        { "inference_and_context_literals", test_inference_and_context_literals },
        { "type_mismatch_and_unknown_type", test_type_mismatch_and_unknown_type },
        { "unresolved_and_duplicate_local", test_unresolved_and_duplicate_local },
        { "immutable_assignment", test_immutable_assignment },
        { "missing_return", test_missing_return },
        { "literal_range", test_literal_range },
        { "bad_operator_and_division_zero", test_bad_operator_and_division_zero },
        { "call_arity_and_forward_call", test_call_arity_and_forward_call },
        { "main_requirements", test_main_requirements },
        { "builtins_and_strings", test_builtins_and_strings },
        { "constants", test_constants },
        { "duplicate_declarations_and_params", test_duplicate_declarations_and_params },
        { "integer_casts", test_integer_casts },
        { "cast_type_errors", test_cast_type_errors },
        { "struct_enum_declarations", test_struct_enum_declarations },
        { "unsupported_aggregate_use", test_unsupported_aggregate_use },
        { "struct_construction_and_fields", test_struct_construction_and_fields },
        { "struct_errors", test_struct_errors },
        { "enum_match_types", test_enum_match_types },
        { "enum_match_errors", test_enum_match_errors },
        { "enum_payload_types", test_enum_payload_types },
        { "enum_payload_errors", test_enum_payload_errors },
        { "nested_assignment_rejected", test_nested_assignment_rejected },
        { "shift_count_and_compound_mutability", test_shift_count_and_compound_mutability },
        { "string_comparison_rejected", test_string_comparison_rejected },
        { "control_flow_and_scopes", test_control_flow_and_scopes },
        { "if_both_branches_return", test_if_both_branches_return },
        { "branch_scope_and_shadowing", test_branch_scope_and_shadowing },
        { "loop_control_and_condition_types", test_loop_control_and_condition_types },
        { "arrays_and_bounds_types", test_arrays_and_bounds_types },
        { "array_errors", test_array_errors },
        { "array_element_assignment_requires_mutable", test_array_element_assignment_requires_mutable },
        { "try_operator", test_try_operator },
        { "try_errors", test_try_errors },
        { "slice_types", test_slice_types },
        { "slice_errors", test_slice_errors },
        { "buffer_types", test_buffer_types },
        { "buffer_errors", test_buffer_errors },
        { "move_semantics", test_move_semantics },
        { "user_buf_move", test_user_buf_move },
        { "str_escape", test_str_escape },
        { "borrow_aliasing", test_borrow_aliasing },
        { "noncopy_moves", test_noncopy_moves },
        { "ownership_branch_loop", test_ownership_branch_loop },
        { "linear_values", test_linear_values },
        { "ownership_adversarial", test_ownership_adversarial }
    };
    return dust_run_tests("test_checker", tests,
                          sizeof(tests) / sizeof(tests[0]));
}
