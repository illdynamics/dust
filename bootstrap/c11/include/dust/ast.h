#ifndef DUST_AST_H
#define DUST_AST_H

#include <dust/source.h>
#include <dust/token.h>
#include <dust/util.h>

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef enum DustTypeKind {
    DUST_TYPE_UNIT = 0,
    DUST_TYPE_NAMED,
    DUST_TYPE_ARRAY,
    DUST_TYPE_SLICE,
    DUST_TYPE_REFERENCE
} DustTypeKind;

typedef struct DustType {
    DustTypeKind kind;
    DustSpan span;
    char *name;          /* NAMED */
    struct DustType *elem; /* ARRAY/SLICE/REFERENCE */
    uint64_t array_len;  /* ARRAY */
    bool is_mut;         /* REFERENCE */
} DustType;

typedef enum DustExprKind {
    DUST_EXPR_INT = 0,
    DUST_EXPR_FLOAT,
    DUST_EXPR_STRING,
    DUST_EXPR_CHAR,
    DUST_EXPR_BOOL,
    DUST_EXPR_IDENT,
    DUST_EXPR_UNARY,
    DUST_EXPR_BINARY,
    DUST_EXPR_ASSIGN,
    DUST_EXPR_CALL,
    DUST_EXPR_FIELD,
    DUST_EXPR_INDEX,
    DUST_EXPR_SLICE,
    DUST_EXPR_CAST,
    DUST_EXPR_GROUP,
    DUST_EXPR_BLOCK,
    DUST_EXPR_ARRAY,
    DUST_EXPR_STRUCT_LIT,
    DUST_EXPR_ENUM_CTOR,
    DUST_EXPR_TRY
} DustExprKind;

typedef struct DustBlock DustBlock;
typedef struct DustExpr DustExpr;
typedef struct DustStmt DustStmt;

struct DustExpr {
    DustExprKind kind;
    DustSpan span;
    union {
        struct {
            uint64_t value;
            unsigned radix;
            bool overflow;
        } int_lit;
        struct {
            char *text;
        } float_lit;
        struct {
            char *bytes;
            size_t len;
        } string_lit;
        struct {
            char *bytes;
            size_t len;
            size_t scalar_count;
        } char_lit;
        struct {
            bool value;
        } bool_lit;
        struct {
            char *name;
        } ident;
        struct {
            DustTokenKind op;
            DustExpr *operand;
            bool is_mut; /* borrow form: &mut */
        } unary;
        struct {
            DustTokenKind op;
            DustExpr *lhs;
            DustExpr *rhs;
        } binary;
        struct {
            DustTokenKind op;
            DustExpr *target;
            DustExpr *value;
        } assign;
        struct {
            DustExpr *callee;
            DustExpr **args;
            size_t arg_count;
            size_t arg_cap;
        } call;
        struct {
            DustExpr *base;
            char *field;
        } field;
        struct {
            DustExpr *base;
            DustExpr *index;
        } index;
        struct {
            DustExpr *base;
            DustExpr *lo; /* may be NULL for `[..hi]` */
            DustExpr *hi; /* may be NULL for `[lo..]` */
        } slice;
        struct {
            DustExpr *operand;
            DustType *type;
        } cast;
        struct {
            DustExpr *inner;
        } group;
        struct {
            DustBlock *block;
        } block;
        struct {
            DustExpr **elements;
            size_t count;
            size_t cap;
        } array;
        struct {
            char *type_name;
            char **field_names;
            DustExpr **values;
            size_t count;
            size_t cap;
        } struct_lit;
        struct {
            char *type_name;
            char *variant_name;
            DustExpr **payload_values;
            size_t payload_count;
            size_t payload_cap;
        } enum_ctor;
        struct {
            DustExpr *operand;
        } try_expr;
    } as;
};

typedef struct DustMatchArm {
    char *enum_name;
    char *variant_name;
    char **binding_names;
    size_t binding_count;
    size_t binding_cap;
    DustBlock *body;
    DustSpan span;
} DustMatchArm;

typedef enum DustStmtKind {
    DUST_STMT_LET = 0,
    DUST_STMT_VAR,
    DUST_STMT_RETURN,
    DUST_STMT_EXPR,
    DUST_STMT_IF,
    DUST_STMT_WHILE,
    DUST_STMT_LOOP,
    DUST_STMT_BLOCK,
    DUST_STMT_BREAK,
    DUST_STMT_CONTINUE,
    DUST_STMT_EMPTY,
    DUST_STMT_MATCH
} DustStmtKind;

struct DustStmt {
    DustStmtKind kind;
    DustSpan span;
    union {
        struct {
            char *name;
            DustType *type; /* may be NULL for inferred binding */
            DustExpr *init;
        } binding;
        struct {
            DustExpr *value; /* may be NULL */
        } ret;
        struct {
            DustExpr *value;
        } expr;
        struct {
            DustExpr *condition;
            DustBlock *then_block;
            DustStmt *else_branch; /* IF or BLOCK statement, or NULL */
        } if_stmt;
        struct {
            DustExpr *condition;
            DustBlock *body;
        } while_stmt;
        struct {
            DustBlock *body;
        } loop_stmt;
        struct {
            DustBlock *block;
        } block_stmt;
        struct {
            DustExpr *scrutinee;
            DustMatchArm *arms;
            size_t arm_count;
            size_t arm_cap;
        } match_stmt;
    } as;
};

struct DustBlock {
    DustStmt **items;
    size_t count;
    size_t cap;
    DustSpan span;
};

typedef struct DustParam {
    char *name;
    DustType *type;
    DustSpan span;
    bool is_own;
} DustParam;

typedef struct DustField {
    char *name;
    DustType *type;
    DustSpan span;
} DustField;

typedef struct DustVariant {
    char *name;
    DustType **payload;
    size_t payload_count;
    size_t payload_cap;
    DustSpan span;
} DustVariant;

typedef struct DustFunction {
    char *name;
    DustParam *params;
    size_t param_count;
    size_t param_cap;
    DustType *return_type; /* NULL means unit */
    DustBlock *body;
} DustFunction;

typedef struct DustStructDecl {
    char *name;
    DustField *fields;
    size_t field_count;
    size_t field_cap;
} DustStructDecl;

typedef struct DustEnumDecl {
    char *name;
    DustVariant *variants;
    size_t variant_count;
    size_t variant_cap;
} DustEnumDecl;

typedef struct DustConstDecl {
    char *name;
    DustType *type;
    DustExpr *value;
} DustConstDecl;

typedef enum DustItemKind {
    DUST_ITEM_FN = 0,
    DUST_ITEM_EXTERN,
    DUST_ITEM_STRUCT,
    DUST_ITEM_ENUM,
    DUST_ITEM_CONST,
    DUST_ITEM_EFFECT
} DustItemKind;

typedef struct DustItem {
    DustItemKind kind;
    DustSpan span;
    bool is_pub;
    bool is_export;
    union {
        DustFunction fn;
        DustStructDecl struct_decl;
        DustEnumDecl enum_decl;
        DustConstDecl const_decl;
        struct { char *name; } effect_decl;
    } as;
} DustItem;

typedef struct DustImport {
    char *name;
    DustSpan span;
} DustImport;

typedef struct DustFile {
    char *module_name; /* NULL if absent */
    DustImport **imports;
    size_t import_count;
    size_t import_cap;
    DustItem **items;
    size_t count;
    size_t cap;
    DustSpan span;
} DustFile;

DustType *dust_type_new(DustTypeKind kind, DustSpan span);
DustExpr *dust_expr_new(DustExprKind kind, DustSpan span);
DustStmt *dust_stmt_new(DustStmtKind kind, DustSpan span);
DustBlock *dust_block_new(DustSpan span);
DustItem *dust_item_new(DustItemKind kind, DustSpan span);
DustFile *dust_file_new(DustSpan span);

void dust_type_free(DustType *type);
void dust_expr_free(DustExpr *expr);
void dust_stmt_free(DustStmt *stmt);
void dust_block_free(DustBlock *block);
void dust_item_free(DustItem *item);
void dust_file_free(DustFile *file);

bool dust_ast_dump_file(const DustFile *file, DustStrBuf *out);
bool dust_ast_dump_type(const DustType *type, DustStrBuf *out);

#endif
