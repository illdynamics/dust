#include <dust/checker.h>
#include <dust/codegen.h>
#include <dust/diagnostic.h>
#include <dust/dir.h>
#include <dust/hir.h>
#include <dust/lexer.h>
#include <dust/parser.h>
#include <dust/source.h>
#include <dust/token.h>
#include <dust/util.h>

#include "test_harness.h"

typedef struct DirFixture {
    DustSourceManager sources;
    DustDiagnostics diags;
    DustTokenList tokens;
    DustFile *ast;
    DustHirProgram *hir;
    DustDirProgram *dir;
} DirFixture;

static int dir_fixture_init(DirFixture *df, const char *text) {
    DustSpan span;
    DustSourceError error;
    const DustSourceFile *source;
    dust_source_manager_init(&df->sources);
    dust_diagnostics_init(&df->diags);
    dust_token_list_init(&df->tokens);
    df->ast = NULL;
    df->hir = NULL;
    df->dir = NULL;
    if (dust_source_add_bytes(&df->sources, "dir.dust", text, strlen(text),
                              &span, &error) != DUST_SOURCE_OK) {
        return 1;
    }
    source = dust_source_get(&df->sources, span.file_id);
    if (source == NULL || !dust_lex(source, &df->tokens, &df->diags) ||
        dust_diagnostics_has_errors(&df->diags) ||
        !dust_parse(source, &df->tokens, &df->diags, &df->ast) ||
        dust_diagnostics_has_errors(&df->diags) ||
        !dust_check_program(df->ast, false, &df->diags, &df->hir) ||
        dust_diagnostics_has_errors(&df->diags)) {
        return 1;
    }
    df->dir = dust_dir_lower_program(df->hir, &df->diags);
    if (df->dir == NULL || dust_diagnostics_has_errors(&df->diags)) {
        return 1;
    }
    return 0;
}

static void dir_fixture_free(DirFixture *df) {
    dust_dir_program_free(df->dir);
    df->dir = NULL;
    dust_hir_program_free(df->hir);
    df->hir = NULL;
    dust_file_free(df->ast);
    df->ast = NULL;
    dust_token_list_free(&df->tokens);
    dust_diagnostics_free(&df->diags);
    dust_source_manager_free(&df->sources);
}

static int has_code(const DirFixture *df, const char *code) {
    size_t i;
    for (i = 0; i < df->diags.count; i++) {
        if (strcmp(df->diags.items[i].code, code) == 0) {
            return 1;
        }
    }
    return 0;
}

static DustDirInst *find_inst(DustDirFunction *fn, DustDirInstKind kind) {
    size_t b;
    size_t i;
    for (b = 0; b < fn->block_count; b++) {
        for (i = 0; i < fn->blocks[b]->inst_count; i++) {
            if (fn->blocks[b]->insts[i].kind == kind) {
                return &fn->blocks[b]->insts[i];
            }
        }
    }
    return NULL;
}

static DustDirBlock *find_term(DustDirFunction *fn, DustDirTermKind kind) {
    size_t b;
    for (b = 0; b < fn->block_count; b++) {
        if (fn->blocks[b]->term_kind == kind) {
            return fn->blocks[b];
        }
    }
    return NULL;
}


static DustDirFunction *find_function(DustDirProgram *program, const char *name) {
    size_t i;
    for (i = 0; i < program->count; i++) {
        if (strcmp(program->functions[i]->name, name) == 0) {
            return program->functions[i];
        }
    }
    return NULL;
}

static size_t count_kind(const DustDirFunction *fn, DustDirInstKind kind) {
    size_t b;
    size_t i;
    size_t count = 0;
    for (b = 0; b < fn->block_count; b++) {
        for (i = 0; i < fn->blocks[b]->inst_count; i++) {
            if (fn->blocks[b]->insts[i].kind == kind) {
                count++;
            }
        }
    }
    return count;
}

static DustDirInst *find_const_int(DustDirFunction *fn, uint64_t bits) {
    size_t b;
    size_t i;
    for (b = 0; b < fn->block_count; b++) {
        for (i = 0; i < fn->blocks[b]->inst_count; i++) {
            DustDirInst *inst = &fn->blocks[b]->insts[i];
            if (inst->kind == DUST_DIR_INST_CONST_INT &&
                inst->as.const_int.bits == bits) {
                return inst;
            }
        }
    }
    return NULL;
}

static int test_lower_scalar_program(void) {
    static const char source[] =
        "fn add(a: i32, b: i32) -> i32 { return a + b * 2; }\n"
        "fn main() -> i32 { let x: i32 = 40; return add(x, 2); }\n";
    DirFixture df;
    DustStrBuf dump;
    CHECK_INT_EQ(dir_fixture_init(&df, source), 0);
    CHECK_SIZE_EQ(df.dir->count, 2);
    CHECK(dust_dir_verify_program(df.dir, &df.diags));
    CHECK(df.dir->functions[0]->value_count >= 3);
    CHECK(df.dir->functions[0]->block_count >= 1);
    dust_sb_init(&dump);
    CHECK(dust_dir_dump_program(df.dir, &dump));
    CHECK(strstr(dump.data, "dir-program functions=2") != NULL);
    CHECK(strstr(dump.data, "block b0") != NULL);
    CHECK(strstr(dump.data, "traps=overflow") != NULL);
    dust_sb_free(&dump);
    dir_fixture_free(&df);
    return 0;
}

static int test_lower_control_flow(void) {
    static const char source[] =
        "fn main() -> i32 {\n"
        "  var i: i32 = 0;\n"
        "  while i < 3 { i += 1; }\n"
        "  if i == 3 { i = i + 1; } else { i = i - 1; }\n"
        "  loop { break; }\n"
        "  return i;\n"
        "}\n";
    DirFixture df;
    DustStrBuf dump;
    CHECK_INT_EQ(dir_fixture_init(&df, source), 0);
    CHECK(dust_dir_verify_program(df.dir, &df.diags));
    CHECK(df.dir->functions[0]->block_count >= 4);
    CHECK(find_term(df.dir->functions[0], DUST_DIR_TERM_BRANCH) != NULL);
    CHECK(find_term(df.dir->functions[0], DUST_DIR_TERM_JUMP) != NULL);
    dust_sb_init(&dump);
    CHECK(dust_dir_dump_program(df.dir, &dump));
    CHECK(strstr(dump.data, "br ") != NULL);
    CHECK(strstr(dump.data, "jmp b") != NULL);
    dust_sb_free(&dump);
    dir_fixture_free(&df);
    return 0;
}

static int test_lower_arrays_and_calls(void) {
    static const char source[] =
        "fn first(a: [i32; 3]) -> i32 { return a[0]; }\n"
        "fn main() -> i32 {\n"
        "  var a: [i32; 3] = [1, 2, 3];\n"
        "  a[1] = a[0] + 5;\n"
        "  return first(a);\n"
        "}\n";
    DirFixture df;
    DustStrBuf dump;
    CHECK_INT_EQ(dir_fixture_init(&df, source), 0);
    CHECK(dust_dir_verify_program(df.dir, &df.diags));
    CHECK(find_inst(df.dir->functions[1], DUST_DIR_INST_ARRAY_LITERAL) != NULL);
    CHECK(find_inst(df.dir->functions[1], DUST_DIR_INST_INDEX_STORE) != NULL);
    CHECK(find_inst(df.dir->functions[1], DUST_DIR_INST_CALL) != NULL);
    dust_sb_init(&dump);
    CHECK(dust_dir_dump_program(df.dir, &dump));
    CHECK(strstr(dump.data, "index.store") != NULL);
    CHECK(strstr(dump.data, "traps=bounds") != NULL);
    dust_sb_free(&dump);
    dir_fixture_free(&df);
    return 0;
}

static int test_lower_structs(void) {
    static const char source[] =
        "struct P { x: i32, y: i32 }\n"
        "fn main() -> i32 {\n"
        "  var p: P = P { y: 2, x: 40 };\n"
        "  p.x = p.x + 1;\n"
        "  return p.x + p.y;\n"
        "}\n";
    DirFixture df;
    DustStrBuf dump;
    DustStrBuf c_code;
    CHECK_INT_EQ(dir_fixture_init(&df, source), 0);
    CHECK(dust_dir_verify_program(df.dir, &df.diags));
    CHECK_SIZE_EQ(df.dir->struct_count, 1);
    CHECK_STR_EQ(df.dir->structs[0].name, "P");
    CHECK(find_inst(df.dir->functions[0], DUST_DIR_INST_STRUCT_LITERAL) != NULL);
    CHECK(find_inst(df.dir->functions[0], DUST_DIR_INST_FIELD_STORE) != NULL);
    CHECK(find_inst(df.dir->functions[0], DUST_DIR_INST_FIELD_LOAD) != NULL);
    dust_sb_init(&dump);
    CHECK(dust_dir_dump_program(df.dir, &dump));
    CHECK(strstr(dump.data, "struct #0 P") != NULL);
    CHECK(strstr(dump.data, "field.load") != NULL);
    CHECK(strstr(dump.data, "field.store") != NULL);
    dust_sb_free(&dump);
    CHECK(dust_dir_run_passes(df.dir, &df.diags));
    CHECK(dust_dir_verify_program(df.dir, &df.diags));
    dust_sb_init(&c_code);
    CHECK(dust_codegen_c11_dir(df.dir, &c_code));
    CHECK(strstr(c_code.data, "dust_struct_0") != NULL);
    CHECK(strstr(c_code.data, "dust_l0.f_x =") != NULL);
    dust_sb_free(&c_code);
    dir_fixture_free(&df);
    return 0;
}

static int test_verify_rejects_bad_struct_id(void) {
    static const char source[] =
        "struct P { x: i32 }\n"
        "fn main() -> i32 { let p: P = P { x: 1 }; return p.x; }\n";
    DirFixture df;
    DustDirInst *lit;
    CHECK_INT_EQ(dir_fixture_init(&df, source), 0);
    CHECK(dust_dir_verify_program(df.dir, &df.diags));
    lit = find_inst(df.dir->functions[0], DUST_DIR_INST_STRUCT_LITERAL);
    CHECK(lit != NULL);
    lit->as.struct_lit.struct_id = 99;
    CHECK(!dust_dir_verify_program(df.dir, &df.diags));
    CHECK(has_code(&df, DUST_E_DIR_VERIFY));
    dir_fixture_free(&df);
    return 0;
}

static int test_verify_rejects_missing_terminator(void) {
    static const char source[] = "fn main() -> i32 { return 0; }\n";
    DirFixture df;
    CHECK_INT_EQ(dir_fixture_init(&df, source), 0);
    CHECK(dust_dir_verify_program(df.dir, &df.diags));
    df.dir->functions[0]->blocks[0]->term_kind = DUST_DIR_TERM_NONE;
    CHECK(!dust_dir_verify_program(df.dir, &df.diags));
    CHECK(has_code(&df, DUST_E_DIR_VERIFY));
    dir_fixture_free(&df);
    return 0;
}

static int test_verify_rejects_bad_operand(void) {
    static const char source[] =
        "fn main() -> i32 { let a: i32 = 1; return a + 2; }\n";
    DirFixture df;
    DustDirInst *bin;
    CHECK_INT_EQ(dir_fixture_init(&df, source), 0);
    bin = find_inst(df.dir->functions[0], DUST_DIR_INST_BINARY);
    CHECK(bin != NULL);
    bin->as.binary.lhs = df.dir->functions[0]->value_count + 1;
    CHECK(!dust_dir_verify_program(df.dir, &df.diags));
    CHECK(has_code(&df, DUST_E_DIR_VERIFY));
    dir_fixture_free(&df);
    return 0;
}

static int test_verify_rejects_bad_jump_target(void) {
    static const char source[] =
        "fn main() -> i32 { if true { return 0; } return 1; }\n";
    DirFixture df;
    DustDirBlock *jump;
    CHECK_INT_EQ(dir_fixture_init(&df, source), 0);
    jump = find_term(df.dir->functions[0], DUST_DIR_TERM_JUMP);
    CHECK(jump != NULL);
    jump->term_target = (uint32_t)df.dir->functions[0]->block_count + 7;
    CHECK(!dust_dir_verify_program(df.dir, &df.diags));
    CHECK(has_code(&df, DUST_E_DIR_VERIFY));
    dir_fixture_free(&df);
    return 0;
}

static int test_verify_rejects_result_type_mismatch(void) {
    static const char source[] =
        "fn main() -> i32 { let a: i32 = 1; return a + 2; }\n";
    DirFixture df;
    DustDirInst *bin;
    CHECK_INT_EQ(dir_fixture_init(&df, source), 0);
    bin = find_inst(df.dir->functions[0], DUST_DIR_INST_BINARY);
    CHECK(bin != NULL);
    bin->type = dust_sem_type_make(DUST_STYPE_BOOL);
    CHECK(!dust_dir_verify_program(df.dir, &df.diags));
    CHECK(has_code(&df, DUST_E_DIR_VERIFY));
    dir_fixture_free(&df);
    return 0;
}

static int test_verify_rejects_cross_block_temporary(void) {
    DustDirProgram *program = dust_dir_program_new();
    DustDirFunction *fn;
    DustDirBlock *b0;
    DustDirBlock *b1;
    DustDirInst *inst;
    uint32_t v0;
    uint32_t v1;
    DustSpan span = { 0, 0, 0 };
    DustDiagnostics diags;
    CHECK(program != NULL);
    dust_diagnostics_init(&diags);
    fn = dust_dir_function_new("cross", dust_sem_type_make(DUST_STYPE_UNIT),
                               span);
    CHECK(fn != NULL);
    CHECK(dust_dir_program_add_function(program, fn));
    b0 = dust_dir_function_add_block(fn, span, NULL);
    b1 = dust_dir_function_add_block(fn, span, NULL);
    CHECK(b0 != NULL && b1 != NULL);
    v0 = dust_dir_function_add_value(fn, dust_sem_type_make(DUST_STYPE_I32),
                                     span, b0->id);
    CHECK(v0 != DUST_DIR_NO_VALUE);
    inst = dust_dir_block_add_inst(b0, DUST_DIR_INST_CONST_INT,
                                   dust_sem_type_make(DUST_STYPE_I32), span,
                                   NULL);
    CHECK(inst != NULL);
    inst->result = v0;
    inst->as.const_int.bits = 7;
    fn->values[v0].has_def = true;
    dust_dir_block_set_jump(b0, b1->id, span);
    v1 = dust_dir_function_add_value(fn, dust_sem_type_make(DUST_STYPE_I32),
                                     span, b1->id);
    CHECK(v1 != DUST_DIR_NO_VALUE);
    inst = dust_dir_block_add_inst(b1, DUST_DIR_INST_BINARY,
                                   dust_sem_type_make(DUST_STYPE_I32), span,
                                   NULL);
    CHECK(inst != NULL);
    inst->result = v1;
    inst->traps = DUST_DIR_TRAP_OVERFLOW;
    inst->as.binary.op = DUST_TOK_PLUS;
    inst->as.binary.lhs = v0;
    inst->as.binary.rhs = v0;
    fn->values[v1].has_def = true;
    dust_dir_block_set_return(b1, DUST_DIR_NO_VALUE, span);
    CHECK(!dust_dir_verify_program(program, &diags));
    CHECK(diags.count > 0);
    dust_diagnostics_free(&diags);
    dust_dir_program_free(program);
    return 0;
}

static int test_verify_rejects_duplicate_function_names(void) {
    DustDirProgram *program = dust_dir_program_new();
    DustDirFunction *a;
    DustDirFunction *b;
    DustDirBlock *block;
    DustSpan span = { 0, 0, 0 };
    DustDiagnostics diags;
    CHECK(program != NULL);
    dust_diagnostics_init(&diags);
    a = dust_dir_function_new("dup", dust_sem_type_make(DUST_STYPE_UNIT),
                              span);
    b = dust_dir_function_new("dup", dust_sem_type_make(DUST_STYPE_UNIT),
                              span);
    CHECK(a != NULL && b != NULL);
    CHECK(dust_dir_program_add_function(program, a));
    CHECK(dust_dir_program_add_function(program, b));
    block = dust_dir_function_add_block(a, span, NULL);
    CHECK(block != NULL);
    dust_dir_block_set_return(block, DUST_DIR_NO_VALUE, span);
    block = dust_dir_function_add_block(b, span, NULL);
    CHECK(block != NULL);
    dust_dir_block_set_return(block, DUST_DIR_NO_VALUE, span);
    CHECK(!dust_dir_verify_program(program, &diags));
    CHECK(diags.count > 0);
    dust_diagnostics_free(&diags);
    dust_dir_program_free(program);
    return 0;
}

static int test_verify_rejects_bad_trap_mask(void) {
    static const char source[] =
        "fn main() -> i32 { let a: i32 = 1; return a + 2; }\n";
    DirFixture df;
    DustDirInst *bin;
    CHECK_INT_EQ(dir_fixture_init(&df, source), 0);
    bin = find_inst(df.dir->functions[0], DUST_DIR_INST_BINARY);
    CHECK(bin != NULL);
    bin->traps = DUST_DIR_TRAP_NONE;
    CHECK(!dust_dir_verify_program(df.dir, &df.diags));
    CHECK(has_code(&df, DUST_E_DIR_VERIFY));
    dir_fixture_free(&df);
    return 0;
}


static int test_fold_constants_integer(void) {
    static const char source[] =
        "fn main() -> i32 { return 2 + 3 * 4; }\n"
        "fn shr_pos() -> i32 { return 32 >> 2; }\n"
        "fn shr_neg() -> i32 { return (-8) >> 1; }\n";
    DirFixture df;
    bool changed = false;
    DustDirFunction *fn;
    CHECK_INT_EQ(dir_fixture_init(&df, source), 0);
    CHECK(dust_dir_fold_constants(df.dir, &changed, &df.diags));
    CHECK(changed);
    CHECK(dust_dir_verify_program(df.dir, &df.diags));
    CHECK(find_const_int(df.dir->functions[0], 14) != NULL);
    CHECK_SIZE_EQ(count_kind(df.dir->functions[0], DUST_DIR_INST_BINARY), 0);
    fn = find_function(df.dir, "shr_pos");
    CHECK(fn != NULL);
    CHECK(find_const_int(fn, 8) != NULL);
    CHECK_SIZE_EQ(count_kind(fn, DUST_DIR_INST_BINARY), 0);
    fn = find_function(df.dir, "shr_neg");
    CHECK(fn != NULL);
    CHECK(find_const_int(fn, UINT64_C(0xfffffffc)) != NULL);
    dir_fixture_free(&df);
    return 0;
}

static int test_fold_skips_trapping_operations(void) {
    static const char source[] =
        "const MAX: i32 = 2147483647;\n"
        "const ZERO: i32 = 0;\n"
        "const UZERO: u32 = 0;\n"
        "const K: i32 = 32;\n"
        "const UMAX8: u8 = 255;\n"
        "fn a() -> i32 { return MAX + 1; }\n"
        "fn b() -> u32 { return UZERO - 1; }\n"
        "fn c() -> i32 { return 1 << K; }\n"
        "fn d() -> i32 { return 7 / ZERO; }\n"
        "fn e() -> u8 { return UMAX8 + 1; }\n";
    DirFixture df;
    const char *names[] = { "a", "b", "c", "d", "e" };
    size_t i;
    CHECK_INT_EQ(dir_fixture_init(&df, source), 0);
    CHECK(dust_dir_fold_constants(df.dir, NULL, &df.diags));
    CHECK(dust_dir_verify_program(df.dir, &df.diags));
    for (i = 0; i < sizeof(names) / sizeof(names[0]); i++) {
        DustDirFunction *fn = find_function(df.dir, names[i]);
        DustDirInst *bin;
        CHECK(fn != NULL);
        bin = find_inst(fn, DUST_DIR_INST_BINARY);
        CHECK(bin != NULL);
        CHECK(bin->traps != 0);
    }
    dir_fixture_free(&df);
    return 0;
}

static int test_fold_bool_and_bitwise(void) {
    static const char source[] =
        "fn f() -> bool { return !(1 < 2) || false; }\n"
        "fn g() -> i32 { return (200 & 15) | 1; }\n";
    DirFixture df;
    DustDirFunction *f;
    bool changed = false;
    CHECK_INT_EQ(dir_fixture_init(&df, source), 0);
    CHECK(dust_dir_fold_constants(df.dir, &changed, &df.diags));
    CHECK(changed);
    CHECK(dust_dir_verify_program(df.dir, &df.diags));
    f = find_function(df.dir, "f");
    CHECK(f != NULL);
    CHECK_SIZE_EQ(count_kind(f, DUST_DIR_INST_BINARY), 0);
    CHECK_SIZE_EQ(count_kind(f, DUST_DIR_INST_UNARY), 0);
    CHECK(find_const_int(find_function(df.dir, "g"), 9) != NULL);
    dir_fixture_free(&df);
    return 0;
}

static int test_remove_unreachable_loop_exit(void) {
    static const char source[] =
        "fn main() -> i32 { loop { return 7; } return 0; }\n";
    DirFixture df;
    DustDirFunction *fn;
    size_t before;
    size_t i;
    bool changed = false;
    CHECK_INT_EQ(dir_fixture_init(&df, source), 0);
    fn = df.dir->functions[0];
    before = fn->block_count;
    CHECK(before >= 3);
    CHECK(dust_dir_remove_unreachable_blocks(df.dir, &changed, &df.diags));
    CHECK(changed);
    CHECK(dust_dir_verify_program(df.dir, &df.diags));
    CHECK_SIZE_EQ(fn->block_count, before - 1);
    for (i = 0; i < fn->block_count; i++) {
        CHECK_SIZE_EQ(fn->blocks[i]->id, i);
    }
    dir_fixture_free(&df);
    return 0;
}

static int test_remove_unreachable_if_merge(void) {
    static const char source[] =
        "fn main() -> i32 { if true { return 1; } else { return 2; } }\n";
    DirFixture df;
    DustDirFunction *fn;
    size_t before;
    bool changed = false;
    CHECK_INT_EQ(dir_fixture_init(&df, source), 0);
    fn = df.dir->functions[0];
    before = fn->block_count;
    CHECK(before >= 4);
    CHECK(dust_dir_remove_unreachable_blocks(df.dir, &changed, &df.diags));
    CHECK(changed);
    CHECK(dust_dir_verify_program(df.dir, &df.diags));
    CHECK_SIZE_EQ(fn->block_count, before - 1);
    CHECK(find_term(fn, DUST_DIR_TERM_BRANCH) != NULL);
    dir_fixture_free(&df);
    return 0;
}

static int test_dce_removes_dead_pure_values(void) {
    static const char source[] =
        "fn main() -> i32 { 1 & 2; return 3; }\n";
    DirFixture df;
    DustDirFunction *fn;
    bool changed = false;
    CHECK_INT_EQ(dir_fixture_init(&df, source), 0);
    fn = df.dir->functions[0];
    CHECK_SIZE_EQ(count_kind(fn, DUST_DIR_INST_BINARY), 1);
    CHECK(dust_dir_eliminate_dead_code(df.dir, &changed, &df.diags));
    CHECK(changed);
    CHECK(dust_dir_verify_program(df.dir, &df.diags));
    CHECK_SIZE_EQ(count_kind(fn, DUST_DIR_INST_BINARY), 0);
    CHECK_SIZE_EQ(count_kind(fn, DUST_DIR_INST_CONST_INT), 1);
    CHECK(find_const_int(fn, 3) != NULL);
    dir_fixture_free(&df);
    return 0;
}

static int test_dce_preserves_trapping_operations(void) {
    static const char source[] =
        "const MAX: i32 = 2147483647;\n"
        "fn main() -> i32 { MAX + 1; return 3; }\n";
    DirFixture df;
    DustDirFunction *fn;
    DustDirInst *bin;
    CHECK_INT_EQ(dir_fixture_init(&df, source), 0);
    fn = df.dir->functions[0];
    CHECK(dust_dir_eliminate_dead_code(df.dir, NULL, &df.diags));
    CHECK(dust_dir_verify_program(df.dir, &df.diags));
    bin = find_inst(fn, DUST_DIR_INST_BINARY);
    CHECK(bin != NULL);
    CHECK_INT_EQ(bin->traps, DUST_DIR_TRAP_OVERFLOW);
    dir_fixture_free(&df);
    return 0;
}

static int test_copy_propagation_removes_self_store(void) {
    static const char source[] =
        "fn main() -> i32 { var a: i32 = 1; a = a; return a; }\n";
    DirFixture df;
    DustDirFunction *fn;
    size_t stores_before;
    size_t loads_before;
    bool changed = false;
    CHECK_INT_EQ(dir_fixture_init(&df, source), 0);
    fn = df.dir->functions[0];
    stores_before = count_kind(fn, DUST_DIR_INST_STORE);
    loads_before = count_kind(fn, DUST_DIR_INST_LOAD);
    CHECK(stores_before >= 2);
    CHECK(dust_dir_eliminate_dead_code(df.dir, &changed, &df.diags));
    CHECK(changed);
    CHECK(dust_dir_verify_program(df.dir, &df.diags));
    CHECK_SIZE_EQ(count_kind(fn, DUST_DIR_INST_STORE), stores_before - 1);
    CHECK(count_kind(fn, DUST_DIR_INST_LOAD) < loads_before);
    dir_fixture_free(&df);
    return 0;
}

static int test_fold_cast_constants(void) {
    static const char source[] =
        "fn main() -> i32 { return (200 as u8) as i32; }\n"
        "fn neg() -> i32 { return ((-1) as i8) as i32; }\n";
    DirFixture df;
    DustDirFunction *fn;
    bool changed = false;
    CHECK_INT_EQ(dir_fixture_init(&df, source), 0);
    CHECK(dust_dir_fold_constants(df.dir, &changed, &df.diags));
    CHECK(changed);
    CHECK(dust_dir_verify_program(df.dir, &df.diags));
    CHECK(find_const_int(df.dir->functions[0], 200) != NULL);
    fn = find_function(df.dir, "neg");
    CHECK(fn != NULL);
    CHECK(find_const_int(fn, UINT64_C(0xffffffff)) != NULL);
    CHECK_SIZE_EQ(count_kind(fn, DUST_DIR_INST_CAST), 0);
    dir_fixture_free(&df);
    return 0;
}

static int test_fold_skips_overflowing_cast(void) {
    static const char source[] =
        "const BIG: i32 = 300;\n"
        "fn main() -> i32 { return (BIG as u8) as i32; }\n";
    DirFixture df;
    DustDirFunction *fn;
    DustDirInst *cast;
    CHECK_INT_EQ(dir_fixture_init(&df, source), 0);
    CHECK(dust_dir_fold_constants(df.dir, NULL, &df.diags));
    CHECK(dust_dir_verify_program(df.dir, &df.diags));
    fn = df.dir->functions[0];
    cast = find_inst(fn, DUST_DIR_INST_CAST);
    CHECK(cast != NULL);
    CHECK_INT_EQ(cast->traps, DUST_DIR_TRAP_OVERFLOW);
    dir_fixture_free(&df);
    return 0;
}

static int test_dir_codegen_is_deterministic(void) {
    static const char source[] =
        "fn main() -> i32 { return 2 + 3 * 4; }\n";
    DirFixture df;
    DustStrBuf first;
    DustStrBuf second;
    CHECK_INT_EQ(dir_fixture_init(&df, source), 0);
    CHECK(dust_dir_run_passes(df.dir, &df.diags));
    dust_sb_init(&first);
    dust_sb_init(&second);
    CHECK(dust_codegen_c11_dir(df.dir, &first));
    CHECK(dust_codegen_c11_dir(df.dir, &second));
    CHECK_STR_EQ(first.data, second.data);
    CHECK(strstr(first.data, "b0: {") != NULL);
    CHECK(strstr(first.data, "dust_v0 = ((int32_t)14);") != NULL);
    dust_sb_free(&first);
    dust_sb_free(&second);
    dir_fixture_free(&df);
    return 0;
}

static int test_pass_pipeline_is_deterministic(void) {
    static const char source[] =
        "fn main() -> i32 { 2 + 3 * 4; loop { return 1; } return 0; }\n";
    DirFixture df;
    DustStrBuf first;
    DustStrBuf second;
    DustDirFunction *fn;
    size_t before;
    CHECK_INT_EQ(dir_fixture_init(&df, source), 0);
    fn = df.dir->functions[0];
    before = fn->block_count;
    CHECK(before >= 3);
    CHECK(dust_dir_run_passes(df.dir, &df.diags));
    CHECK(dust_dir_verify_program(df.dir, &df.diags));
    CHECK_SIZE_EQ(fn->block_count, 2);
    CHECK_SIZE_EQ(count_kind(fn, DUST_DIR_INST_BINARY), 0);
    CHECK(find_const_int(fn, 14) == NULL);
    CHECK(find_const_int(fn, 1) != NULL);
    dust_sb_init(&first);
    CHECK(dust_dir_dump_program(df.dir, &first));
    CHECK(dust_dir_run_passes(df.dir, &df.diags));
    dust_sb_init(&second);
    CHECK(dust_dir_dump_program(df.dir, &second));
    CHECK_STR_EQ(first.data, second.data);
    dust_sb_free(&first);
    dust_sb_free(&second);
    dir_fixture_free(&df);
    return 0;
}

static int test_pass_pipeline_rejects_invalid_ir(void) {
    static const char source[] = "fn main() -> i32 { return 0; }\n";
    DirFixture df;
    CHECK_INT_EQ(dir_fixture_init(&df, source), 0);
    df.dir->functions[0]->blocks[0]->term_kind = DUST_DIR_TERM_NONE;
    CHECK(!dust_dir_run_passes(df.dir, &df.diags));
    CHECK(has_code(&df, DUST_E_DIR_VERIFY));
    dir_fixture_free(&df);
    return 0;
}

static int test_lower_enum_match(void) {
    static const char source[] =
        "enum Color { Red, Green, Blue }\n"
        "fn pick(c: Color) -> i32 {\n"
        "  match c {\n"
        "    Color::Red => { return 10; }\n"
        "    Color::Green => { return 20; }\n"
        "    Color::Blue => { return 30; }\n"
        "  }\n"
        "  return 0;\n"
        "}\n"
        "fn main() -> i32 { return pick(Color::Blue); }\n";
    DirFixture df;
    DustStrBuf dump;
    DustStrBuf c_code;
    CHECK_INT_EQ(dir_fixture_init(&df, source), 0);
    CHECK(dust_dir_verify_program(df.dir, &df.diags));
    CHECK(find_inst(df.dir->functions[0], DUST_DIR_INST_CONST_INT) != NULL);
    CHECK(find_inst(df.dir->functions[0], DUST_DIR_INST_BINARY) != NULL);
    CHECK(find_inst(df.dir->functions[0], DUST_DIR_INST_LOAD) != NULL);
    /* Enum slots/values lower to a u32 tag. */
    CHECK_INT_EQ(df.dir->functions[0]->slots[0].type.kind, DUST_STYPE_U32);
    dust_sb_init(&dump);
    CHECK(dust_dir_dump_program(df.dir, &dump));
    CHECK(strstr(dump.data, "$match") != NULL);
    dust_sb_free(&dump);
    CHECK(dust_dir_run_passes(df.dir, &df.diags));
    CHECK(dust_dir_verify_program(df.dir, &df.diags));
    dust_sb_init(&c_code);
    CHECK(dust_codegen_c11_dir(df.dir, &c_code));
    CHECK(strstr(c_code.data, "dust_l") != NULL);
    dust_sb_free(&c_code);
    dir_fixture_free(&df);
    return 0;
}

static int test_lower_enum_payload_ir(void) {
    static const char source[] =
        "enum Shape { Point, Circle(u32), Rect(u32, u32) }\n"
        "fn area(s: Shape) -> u32 {\n"
        "  match s {\n"
        "    Shape::Point => { return 0; }\n"
        "    Shape::Circle(r) => { return r * r * 3; }\n"
        "    Shape::Rect(w, h) => { return w * h; }\n"
        "  }\n"
        "  return 0;\n"
        "}\n"
        "fn main() -> i32 { return area(Shape::Rect(3, 4)) as i32; }\n";
    DirFixture df;
    DustStrBuf dump;
    DustDirInst *make;
    DustDirInst *tag;
    DustDirInst *payload;
    CHECK_INT_EQ(dir_fixture_init(&df, source), 0);
    CHECK_INT_EQ(df.dir->enum_count, 1);
    CHECK(dust_dir_find_enum(df.dir, 0) != NULL);
    CHECK(dust_dir_verify_program(df.dir, &df.diags));
    make = find_inst(find_function(df.dir, "main"), DUST_DIR_INST_ENUM_MAKE);
    tag = find_inst(find_function(df.dir, "area"), DUST_DIR_INST_ENUM_TAG);
    payload = find_inst(find_function(df.dir, "area"),
                        DUST_DIR_INST_ENUM_PAYLOAD);
    CHECK(make != NULL);
    CHECK(tag != NULL);
    CHECK(payload != NULL);
    CHECK_INT_EQ(make->as.enum_make.enum_id, 0);
    CHECK_INT_EQ(make->as.enum_make.variant_index, 2);
    CHECK_SIZE_EQ(make->as.enum_make.count, 2);
    CHECK_INT_EQ(payload->as.enum_payload.variant_index, 1);
    CHECK_INT_EQ(payload->as.enum_payload.field_index, 0);
    dust_sb_init(&dump);
    CHECK(dust_dir_dump_program(df.dir, &dump));
    CHECK(strstr(dump.data, "enums=1") != NULL);
    CHECK(strstr(dump.data, "enum #0 Shape variants=3") != NULL);
    CHECK(strstr(dump.data, "enum.make") != NULL);
    CHECK(strstr(dump.data, "enum.tag") != NULL);
    CHECK(strstr(dump.data, "enum.payload") != NULL);
    dust_sb_free(&dump);
    CHECK(dust_dir_run_passes(df.dir, &df.diags));
    CHECK(dust_dir_verify_program(df.dir, &df.diags));
    {
        DustStrBuf c_code;
        dust_sb_init(&c_code);
        CHECK(dust_codegen_c11_dir(df.dir, &c_code));
        CHECK(strstr(c_code.data, "typedef struct dust_enum_0") != NULL);
        CHECK(strstr(c_code.data, ".payload.v2") != NULL);
        CHECK(strstr(c_code.data, "_Static_assert(offsetof(dust_enum_0") != NULL);
        dust_sb_free(&c_code);
    }
    dir_fixture_free(&df);
    return 0;
}

static int test_verify_rejects_bad_enum_make_variant(void) {
    static const char source[] =
        "enum E { C(i32) }\n"
        "fn main() -> i32 { let e: E = E::C(1); return 0; }\n";
    DirFixture df;
    DustDirInst *make;
    CHECK_INT_EQ(dir_fixture_init(&df, source), 0);
    CHECK(dust_dir_verify_program(df.dir, &df.diags));
    make = find_inst(find_function(df.dir, "main"), DUST_DIR_INST_ENUM_MAKE);
    CHECK(make != NULL);
    make->as.enum_make.variant_index = 99;
    CHECK(!dust_dir_verify_program(df.dir, &df.diags));
    CHECK(has_code(&df, DUST_E_DIR_VERIFY));
    dir_fixture_free(&df);
    return 0;
}

static int test_verify_rejects_bad_enum_payload_field(void) {
    static const char source[] =
        "enum E { C(i32) }\n"
        "fn f(e: E) -> i32 { match e { E::C(x) => { return x; } } return 0; }\n"
        "fn main() -> i32 { return 0; }\n";
    DirFixture df;
    DustDirInst *payload;
    CHECK_INT_EQ(dir_fixture_init(&df, source), 0);
    CHECK(dust_dir_verify_program(df.dir, &df.diags));
    payload = find_inst(find_function(df.dir, "f"),
                        DUST_DIR_INST_ENUM_PAYLOAD);
    CHECK(payload != NULL);
    payload->as.enum_payload.field_index = 99;
    CHECK(!dust_dir_verify_program(df.dir, &df.diags));
    CHECK(has_code(&df, DUST_E_DIR_VERIFY));
    dir_fixture_free(&df);
    return 0;
}

static int test_lower_slices(void) {
    static const char source[] =
        "fn main() -> i32 { let xs: [i32; 3] = [1, 2, 3]; "
        "let s: [i32] = xs[0..2]; return s[0]; }\n";
    DirFixture df;
    DustDirInst *slice;
    DustDirInst *index;
    CHECK_INT_EQ(dir_fixture_init(&df, source), 0);
    CHECK(dust_dir_verify_program(df.dir, &df.diags));
    slice = find_inst(df.dir->functions[0], DUST_DIR_INST_SLICE);
    CHECK(slice != NULL);
    CHECK(slice->as.slice.base_is_slice == false);
    CHECK_INT_EQ(slice->as.slice.array_len, 3);
    CHECK(slice->as.slice.lo != DUST_DIR_NO_VALUE);
    CHECK(slice->as.slice.hi != DUST_DIR_NO_VALUE);
    CHECK_INT_EQ(slice->traps, DUST_DIR_TRAP_BOUNDS);
    index = find_inst(df.dir->functions[0], DUST_DIR_INST_INDEX_LOAD);
    CHECK(index != NULL);
    CHECK(index->as.index_load.base_is_slice == true);
    CHECK_INT_EQ(index->as.index_load.array_len, 0);
    dir_fixture_free(&df);
    return 0;
}

static int test_verify_rejects_bad_slice(void) {
    static const char source[] =
        "fn main() -> i32 { let xs: [i32; 3] = [1, 2, 3]; "
        "let s: [i32] = xs[0..2]; return s[0]; }\n";
    DirFixture df;
    DustDirInst *slice;
    CHECK_INT_EQ(dir_fixture_init(&df, source), 0);
    CHECK(dust_dir_verify_program(df.dir, &df.diags));
    slice = find_inst(df.dir->functions[0], DUST_DIR_INST_SLICE);
    CHECK(slice != NULL);
    slice->type = dust_sem_type_make(DUST_STYPE_I32);
    CHECK(!dust_dir_verify_program(df.dir, &df.diags));
    CHECK(has_code(&df, DUST_E_DIR_VERIFY));
    dir_fixture_free(&df);
    return 0;
}

static int test_verify_rejects_bad_slice_base_flag(void) {
    static const char source[] =
        "fn main() -> i32 { let xs: [i32; 3] = [1, 2, 3]; "
        "let s: [i32] = xs[0..2]; return s[0]; }\n";
    DirFixture df;
    DustDirInst *slice;
    CHECK_INT_EQ(dir_fixture_init(&df, source), 0);
    slice = find_inst(df.dir->functions[0], DUST_DIR_INST_SLICE);
    CHECK(slice != NULL);
    slice->as.slice.base_is_slice = true;
    CHECK(!dust_dir_verify_program(df.dir, &df.diags));
    CHECK(has_code(&df, DUST_E_DIR_VERIFY));
    dir_fixture_free(&df);
    return 0;
}

int main(void) {
    static const DustTestCase tests[] = {
        { "fold_constants_integer", test_fold_constants_integer },
        { "fold_skips_trapping_operations", test_fold_skips_trapping_operations },
        { "fold_bool_and_bitwise", test_fold_bool_and_bitwise },
        { "remove_unreachable_loop_exit", test_remove_unreachable_loop_exit },
        { "remove_unreachable_if_merge", test_remove_unreachable_if_merge },
        { "dce_removes_dead_pure_values", test_dce_removes_dead_pure_values },
        { "dce_preserves_trapping_operations", test_dce_preserves_trapping_operations },
        { "copy_propagation_removes_self_store", test_copy_propagation_removes_self_store },
        { "fold_cast_constants", test_fold_cast_constants },
        { "fold_skips_overflowing_cast", test_fold_skips_overflowing_cast },
        { "dir_codegen_is_deterministic", test_dir_codegen_is_deterministic },
        { "lower_slices", test_lower_slices },
        { "verify_rejects_bad_slice", test_verify_rejects_bad_slice },
        { "verify_rejects_bad_slice_base_flag", test_verify_rejects_bad_slice_base_flag },
        { "pass_pipeline_is_deterministic", test_pass_pipeline_is_deterministic },
        { "pass_pipeline_rejects_invalid_ir", test_pass_pipeline_rejects_invalid_ir },
        { "lower_scalar_program", test_lower_scalar_program },
        { "lower_control_flow", test_lower_control_flow },
        { "lower_arrays_and_calls", test_lower_arrays_and_calls },
        { "lower_structs", test_lower_structs },
        { "lower_enum_match", test_lower_enum_match },
        { "lower_enum_payload_ir", test_lower_enum_payload_ir },
        { "verify_rejects_bad_enum_make_variant",
          test_verify_rejects_bad_enum_make_variant },
        { "verify_rejects_bad_enum_payload_field",
          test_verify_rejects_bad_enum_payload_field },
        { "verify_rejects_bad_struct_id", test_verify_rejects_bad_struct_id },
        { "verify_rejects_missing_terminator",
          test_verify_rejects_missing_terminator },
        { "verify_rejects_bad_operand", test_verify_rejects_bad_operand },
        { "verify_rejects_bad_jump_target",
          test_verify_rejects_bad_jump_target },
        { "verify_rejects_result_type_mismatch",
          test_verify_rejects_result_type_mismatch },
        { "verify_rejects_cross_block_temporary",
          test_verify_rejects_cross_block_temporary },
        { "verify_rejects_duplicate_function_names",
          test_verify_rejects_duplicate_function_names },
        { "verify_rejects_bad_trap_mask", test_verify_rejects_bad_trap_mask }
    };
    return dust_run_tests("dir", tests, sizeof(tests) / sizeof(tests[0]));
}
