#ifndef DUST_HIR_H
#define DUST_HIR_H

#include <dust/source.h>
#include <dust/token.h>
#include <dust/util.h>

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef enum DustSemTypeKind {
    DUST_STYPE_ERROR = 0,
    DUST_STYPE_UNIT,
    DUST_STYPE_BOOL,
    DUST_STYPE_I8,
    DUST_STYPE_I16,
    DUST_STYPE_I32,
    DUST_STYPE_I64,
    DUST_STYPE_U8,
    DUST_STYPE_U16,
    DUST_STYPE_U32,
    DUST_STYPE_U64,
    DUST_STYPE_ISIZE,
    DUST_STYPE_USIZE,
    DUST_STYPE_STR,
    DUST_STYPE_BUF,
    DUST_STYPE_HANDLE,
    DUST_STYPE_CAP_FS,
    DUST_STYPE_CAP_ARGS,
    DUST_STYPE_ARRAY,
    DUST_STYPE_SLICE,
    DUST_STYPE_STRUCT,
    DUST_STYPE_ENUM,
    DUST_STYPE_REF,
    DUST_STYPE_REF_MUT
} DustSemTypeKind;

typedef struct DustSemType {
    DustSemTypeKind kind;
    /* One-level fixed arrays only in the current subset. For reference
     * kinds, elem_kind holds the slice/array element kind when the referent
     * is a slice or array. */
    DustSemTypeKind elem_kind;
    /* For DUST_STYPE_REF / DUST_STYPE_REF_MUT: the referent's kind. */
    DustSemTypeKind ref_target_kind;
    uint32_t array_len;
    /* Index into the program struct table for DUST_STYPE_STRUCT (and a
     * struct-valued reference target). */
    uint32_t struct_id;
    /* Index into the program enum table for DUST_STYPE_ENUM (and an
     * enum-valued reference target). */
    uint32_t enum_id;
} DustSemType;

DustSemType dust_sem_type_make(DustSemTypeKind kind);
DustSemType dust_sem_type_array(DustSemTypeKind elem_kind, uint32_t len);
DustSemType dust_sem_type_slice(DustSemTypeKind elem_kind);
DustSemType dust_sem_type_ref(DustSemType target, bool is_mut);
DustSemType dust_sem_type_ref_target(DustSemType type);
bool dust_sem_type_is_ref(DustSemType type);
bool dust_sem_type_is_ref_mut(DustSemType type);
DustSemType dust_sem_type_struct(uint32_t struct_id);
DustSemType dust_sem_type_enum(uint32_t enum_id);
DustSemType dust_sem_type_array_elem(DustSemType type);
DustSemType dust_sem_type_slice_elem(DustSemType type);
bool dust_sem_type_is_array(DustSemType type);
bool dust_sem_type_is_slice(DustSemType type);
const char *dust_sem_type_name(DustSemType type);
bool dust_sem_type_equal(DustSemType a, DustSemType b);
bool dust_sem_type_is_integer(DustSemType type);
bool dust_sem_type_is_signed(DustSemType type);
unsigned dust_sem_type_bits(DustSemType type);
bool dust_sem_type_is_copy(DustSemType type);

typedef enum DustBuiltin {
    DUST_BUILTIN_NONE = 0,
    DUST_BUILTIN_PRINT_I32,
    DUST_BUILTIN_PRINT_U32,
    DUST_BUILTIN_PRINT_BOOL,
    DUST_BUILTIN_PRINT_STR,
    DUST_BUILTIN_BUF_NEW,
    DUST_BUILTIN_BUF_PUSH,
    DUST_BUILTIN_BUF_LEN,
    DUST_BUILTIN_BUF_GET,
    DUST_BUILTIN_BUF_SET,
    DUST_BUILTIN_BUF_FREE,
    DUST_BUILTIN_BUF_AS_STR,
    DUST_BUILTIN_BUF_IS_ERR,
    DUST_BUILTIN_CAP_FS,
    DUST_BUILTIN_CAP_ARGS,
    DUST_BUILTIN_FS_READ_PRINT,
    DUST_BUILTIN_FS_READ,
    DUST_BUILTIN_FS_WRITE,
    DUST_BUILTIN_ARGS_COUNT,
    DUST_BUILTIN_ARGS_STR,
    DUST_BUILTIN_HANDLE_NEW,
    DUST_BUILTIN_HANDLE_USE,
    DUST_BUILTIN_HANDLE_DISPOSE,
    DUST_BUILTIN_FORGET
} DustBuiltin;

typedef enum DustHirExprKind {
    DUST_HIR_INT = 0,
    DUST_HIR_BOOL,
    DUST_HIR_STRING,
    DUST_HIR_LOCAL,
    DUST_HIR_UNARY,
    DUST_HIR_BINARY,
    DUST_HIR_CALL,
    DUST_HIR_ARRAY,
    DUST_HIR_INDEX,
    DUST_HIR_SLICE,
    DUST_HIR_CAST,
    DUST_HIR_STRUCT_LIT,
    DUST_HIR_FIELD,
    DUST_HIR_ENUM_CTOR,
    DUST_HIR_TRY
} DustHirExprKind;

typedef struct DustHirExpr DustHirExpr;

struct DustHirExpr {
    DustHirExprKind kind;
    DustSemType type;
    DustSpan span;
    /* Checker-only region depth for reference-typed expressions. */
    unsigned region_depth;
    union {
        struct {
            uint64_t bits;
        } int_lit;
        struct {
            bool value;
        } bool_lit;
        struct {
            char *bytes;
            size_t len;
        } string_lit;
        struct {
            size_t slot;
            char *name;
        } local;
        struct {
            DustTokenKind op;
            DustHirExpr *operand;
            bool is_mut; /* reference borrow form */
        } unary;
        struct {
            DustTokenKind op;
            DustHirExpr *lhs;
            DustHirExpr *rhs;
        } binary;
        struct {
            bool is_builtin;
            size_t function_index;
            DustBuiltin builtin;
            DustHirExpr **args;
            size_t arg_count;
            size_t arg_cap;
        } call;
        struct {
            DustHirExpr **elements;
            size_t count;
            size_t cap;
        } array;
        struct {
            size_t slot;
            uint32_t array_len;
            bool base_is_slice;
            DustHirExpr *index;
        } index;
        struct {
            size_t slot;
            uint32_t array_len; /* 0 when base_is_slice */
            bool base_is_slice;
            DustHirExpr *lo; /* may be NULL */
            DustHirExpr *hi; /* may be NULL */
        } slice;
        struct {
            DustHirExpr *operand;
        } cast;
        struct {
            uint32_t struct_id;
            DustHirExpr **values;
            size_t count;
            size_t cap;
        } struct_lit;
        struct {
            size_t slot;
            uint32_t field_index;
        } field;
        struct {
            uint32_t enum_id;
            uint32_t variant_index;
            DustHirExpr **payload_values;
            size_t payload_count;
            size_t payload_cap;
        } enum_ctor;
        struct {
            DustHirExpr *operand;
        } try_expr;
    } as;
};

typedef struct DustHirBlock DustHirBlock;
typedef struct DustHirStmt DustHirStmt;

typedef enum DustHirStmtKind {
    DUST_HIR_STMT_LET = 0,
    DUST_HIR_STMT_VAR,
    DUST_HIR_STMT_ASSIGN,
    DUST_HIR_STMT_RETURN,
    DUST_HIR_STMT_EXPR,
    DUST_HIR_STMT_IF,
    DUST_HIR_STMT_WHILE,
    DUST_HIR_STMT_LOOP,
    DUST_HIR_STMT_BLOCK,
    DUST_HIR_STMT_BREAK,
    DUST_HIR_STMT_CONTINUE,
    DUST_HIR_STMT_MATCH
} DustHirStmtKind;

typedef struct DustHirMatchArm {
    uint32_t variant_index;
    size_t *binding_slots; /* per-payload-field local slots, if any */
    size_t binding_count;
    DustHirBlock *body;
    DustSpan span;
} DustHirMatchArm;

struct DustHirStmt {
    DustHirStmtKind kind;
    DustSpan span;
    union {
        struct {
            size_t slot;
            DustHirExpr *init;
        } binding;
        struct {
            size_t slot;
            bool is_index;
            bool is_field;
            uint32_t field_index;
            DustHirExpr *index;
            DustTokenKind op;
            DustHirExpr *value;
        } assign;
        struct {
            DustHirExpr *value;
        } ret;
        struct {
            DustHirExpr *value;
        } expr;
        struct {
            DustHirExpr *condition;
            DustHirBlock *then_block;
            DustHirStmt *else_branch;
        } if_stmt;
        struct {
            DustHirExpr *condition;
            DustHirBlock *body;
        } while_stmt;
        struct {
            DustHirBlock *body;
        } loop_stmt;
        struct {
            DustHirBlock *block;
        } block_stmt;
        struct {
            DustHirExpr *scrutinee;
            DustHirMatchArm *arms;
            size_t arm_count;
            size_t arm_cap;
        } match_stmt;
    } as;
};

struct DustHirBlock {
    DustHirStmt **items;
    size_t count;
    size_t cap;
    DustSpan span;
};

typedef struct DustHirLocal {
    char *name;
    DustSemType type;
    bool is_mutable;
    DustSpan span;
    bool moved; /* checker-only: consumed/moved-from state for non-Copy locals */
    DustSpan moved_span; /* checker-only: where the value was moved out */
    unsigned scope_depth; /* checker-only: declaration scope depth */
    bool mut_borrowed; /* checker-only: active exclusive borrow */
    uint32_t shared_borrows; /* checker-only: count of active shared borrows */
    DustSpan borrow_span; /* checker-only: first active borrow span */
    bool is_owned; /* checker-only: local owns a non-Copy value (drop it) */
    bool linear_consumed; /* checker-only: linear consumed on all current paths */
    bool linear_checked; /* checker-only: linear consumption already diagnosed */
} DustHirLocal;

typedef struct DustHirFunction {
    char *name;
    DustSemType return_type;
    DustSpan span;
    DustHirLocal *locals;
    size_t local_count;
    size_t local_cap;
    size_t param_count;
    bool is_extern;
    bool is_export;
    DustHirStmt **body;
    size_t body_count;
    size_t body_cap;
} DustHirFunction;

typedef struct DustHirStructField {
    char *name;
    DustSemType type;
} DustHirStructField;

typedef struct DustHirStruct {
    char *name;
    DustHirStructField *fields;
    size_t field_count;
    size_t field_cap;
} DustHirStruct;

typedef struct DustHirEnumVariant {
    char *name;
    DustSemType *payload;
    size_t payload_count;
    size_t payload_cap;
} DustHirEnumVariant;

typedef struct DustHirEnum {
    char *name;
    DustHirEnumVariant *variants;
    size_t variant_count;
    size_t variant_cap;
} DustHirEnum;

typedef struct DustHirProgram {
    DustHirFunction **functions;
    size_t count;
    size_t cap;
    DustHirStruct *structs;
    size_t struct_count;
    size_t struct_cap;
    DustHirEnum *enums;
    size_t enum_count;
    size_t enum_cap;
} DustHirProgram;

DustHirExpr *dust_hir_expr_new(DustHirExprKind kind, DustSemType type,
                               DustSpan span);
DustHirStmt *dust_hir_stmt_new(DustHirStmtKind kind, DustSpan span);
DustHirBlock *dust_hir_block_new(DustSpan span);
DustHirFunction *dust_hir_function_new(const char *name, DustSemType return_type,
                                       DustSpan span);
DustHirProgram *dust_hir_program_new(void);

size_t dust_hir_add_local(DustHirFunction *fn, const char *name,
                          DustSemType type, bool is_mutable, DustSpan span,
                          bool *ok);
bool dust_hir_add_stmt(DustHirFunction *fn, DustHirStmt *stmt);
bool dust_hir_block_add(DustHirBlock *block, DustHirStmt *stmt);
bool dust_hir_add_function(DustHirProgram *program, DustHirFunction *fn);
bool dust_hir_call_add_arg(DustHirExpr *call, DustHirExpr *arg);
bool dust_hir_array_add(DustHirExpr *array, DustHirExpr *element);
size_t dust_hir_add_struct(DustHirProgram *program, const char *name, bool *ok);
bool dust_hir_struct_add_field(DustHirStruct *st, const char *name,
                               DustSemType type);
bool dust_hir_struct_lit_add(DustHirExpr *lit, DustHirExpr *value);
const DustHirStruct *dust_hir_find_struct(const DustHirProgram *program,
                                          uint32_t struct_id);
size_t dust_hir_add_enum(DustHirProgram *program, const char *name, bool *ok);
bool dust_hir_enum_add_variant(DustHirEnum *en, const char *name);
bool dust_hir_enum_variant_add_payload(DustHirEnumVariant *variant,
                                       DustSemType type);
const DustHirEnum *dust_hir_find_enum(const DustHirProgram *program,
                                      uint32_t enum_id);

void dust_hir_expr_free(DustHirExpr *expr);
void dust_hir_stmt_free(DustHirStmt *stmt);
void dust_hir_block_free(DustHirBlock *block);
void dust_hir_function_free(DustHirFunction *fn);
void dust_hir_program_free(DustHirProgram *program);

bool dust_hir_dump_program(const DustHirProgram *program, DustStrBuf *out);
bool dust_hir_dump_function(const DustHirFunction *fn, DustStrBuf *out);

#endif
