#ifndef DUST_DIR_H
#define DUST_DIR_H

#include <dust/diagnostic.h>
#include <dust/hir.h>
#include <dust/source.h>
#include <dust/util.h>

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* DIR: Dust IR. A deliberately small typed, block-structured, slot-based
 * middle representation for the current bootstrap subset. Values are SSA-like
 * temporaries, but cross-block state is carried only through named slots.
 * See SPEC.md "DIR contract" and docs/design/dir-schema.md. */

#define DUST_DIR_NO_VALUE UINT32_C(0xffffffff)
#define DUST_DIR_NO_BLOCK UINT32_C(0xffffffff)
#define DUST_DIR_NO_FUNCTION UINT32_C(0xffffffff)

typedef enum DustDirTrapFlag {
    DUST_DIR_TRAP_NONE = 0,
    DUST_DIR_TRAP_OVERFLOW = 1u << 0,
    DUST_DIR_TRAP_UNDERFLOW = 1u << 1,
    DUST_DIR_TRAP_DIV_ZERO = 1u << 2,
    DUST_DIR_TRAP_SHIFT_RANGE = 1u << 3,
    DUST_DIR_TRAP_BOUNDS = 1u << 4,
    DUST_DIR_TRAP_EXPLICIT = 1u << 5
} DustDirTrapFlag;

#define DUST_DIR_TRAP_KNOWN                                                   \
    ((uint32_t)(DUST_DIR_TRAP_OVERFLOW | DUST_DIR_TRAP_UNDERFLOW |            \
                DUST_DIR_TRAP_DIV_ZERO | DUST_DIR_TRAP_SHIFT_RANGE |          \
                DUST_DIR_TRAP_BOUNDS | DUST_DIR_TRAP_EXPLICIT))

typedef enum DustDirInstKind {
    DUST_DIR_INST_CONST_INT = 0,
    DUST_DIR_INST_CONST_BOOL,
    DUST_DIR_INST_CONST_STR,
    DUST_DIR_INST_LOAD,
    DUST_DIR_INST_STORE,
    DUST_DIR_INST_UNARY,
    DUST_DIR_INST_BINARY,
    DUST_DIR_INST_CALL,
    DUST_DIR_INST_INDEX_LOAD,
    DUST_DIR_INST_INDEX_STORE,
    DUST_DIR_INST_SLICE,
    DUST_DIR_INST_ARRAY_LITERAL,
    DUST_DIR_INST_CAST,
    DUST_DIR_INST_STRUCT_LITERAL,
    DUST_DIR_INST_FIELD_LOAD,
    DUST_DIR_INST_FIELD_STORE,
    DUST_DIR_INST_ENUM_MAKE,
    DUST_DIR_INST_ENUM_TAG,
    DUST_DIR_INST_ENUM_PAYLOAD
} DustDirInstKind;

typedef enum DustDirTermKind {
    DUST_DIR_TERM_NONE = 0,
    DUST_DIR_TERM_RETURN,
    DUST_DIR_TERM_BRANCH,
    DUST_DIR_TERM_JUMP,
    DUST_DIR_TERM_TRAP,
    DUST_DIR_TERM_UNREACHABLE
} DustDirTermKind;

typedef struct DustDirValue {
    DustSemType type;
    DustSpan span;
    uint32_t block; /* defining block, DUST_DIR_NO_BLOCK for none */
    bool is_param;
    bool has_def;
} DustDirValue;

typedef struct DustDirInst {
    DustDirInstKind kind;
    DustSemType type; /* result type, or stored value type for stores */
    DustSpan span;
    uint32_t result;   /* DUST_DIR_NO_VALUE when the instruction yields none */
    uint32_t traps;    /* DustDirTrapFlag mask for checked operations */
    union {
        struct {
            uint64_t bits;
        } const_int;
        struct {
            bool value;
        } const_bool;
        struct {
            char *bytes;
            size_t len;
        } const_str;
        struct {
            uint32_t slot;
        } load;
        struct {
            uint32_t slot;
            uint32_t value;
        } store;
        struct {
            DustTokenKind op;
            uint32_t operand;
        } unary;
        struct {
            DustTokenKind op;
            uint32_t lhs;
            uint32_t rhs;
        } binary;
        struct {
            bool is_builtin;
            uint32_t function;
            DustBuiltin builtin;
            uint32_t *args;
            size_t arg_count;
            size_t arg_cap;
        } call;
        struct {
            uint32_t slot;
            uint32_t index;
            uint32_t array_len;
            bool base_is_slice;
        } index_load;
        struct {
            uint32_t slot;
            uint32_t index;
            uint32_t value;
            uint32_t array_len;
        } index_store;
        struct {
            uint32_t slot;
            uint32_t lo;   /* DUST_DIR_NO_VALUE when absent */
            uint32_t hi;   /* DUST_DIR_NO_VALUE when absent */
            uint32_t array_len; /* 0 when base_is_slice */
            bool base_is_slice;
        } slice;
        struct {
            uint32_t *elements;
            size_t count;
            size_t cap;
        } array_lit;
        struct {
            uint32_t operand;
        } cast;
        struct {
            uint32_t struct_id;
            uint32_t *fields;
            size_t count;
            size_t cap;
        } struct_lit;
        struct {
            uint32_t slot;
            uint32_t field_index;
        } field_load;
        struct {
            uint32_t slot;
            uint32_t field_index;
            uint32_t value;
        } field_store;
        struct {
            uint32_t enum_id;
            uint32_t variant_index;
            uint32_t *fields;
            size_t count;
            size_t cap;
        } enum_make;
        struct {
            uint32_t operand;
        } enum_tag;
        struct {
            uint32_t operand;
            uint32_t variant_index;
            uint32_t field_index;
        } enum_payload;
    } as;
} DustDirInst;

typedef struct DustDirBlock {
    uint32_t id;
    DustSpan span;
    DustDirInst *insts;
    size_t inst_count;
    size_t inst_cap;
    DustDirTermKind term_kind;
    DustSpan term_span;
    uint32_t term_traps;
    uint32_t term_value;
    uint32_t term_target;
    uint32_t term_target2;
} DustDirBlock;

typedef struct DustDirLocal {
    char *name;
    DustSemType type;
    bool is_mutable;
    DustSpan span;
} DustDirLocal;

typedef struct DustDirParam {
    DustSemType type;
    DustSpan span;
    uint32_t value;
} DustDirParam;

typedef struct DustDirFunction {
    char *name;
    DustSemType return_type;
    DustSpan span;
    DustDirLocal *slots;
    size_t slot_count;
    size_t slot_cap;
    DustDirParam *params;
    size_t param_count;
    size_t param_cap;
    bool is_extern;
    bool is_export;
    DustDirValue *values;
    size_t value_count;
    size_t value_cap;
    DustDirBlock **blocks;
    size_t block_count;
    size_t block_cap;
    uint32_t entry_block;
} DustDirFunction;

typedef struct DustDirProgram {
    DustDirFunction **functions;
    size_t count;
    size_t cap;
    DustHirStruct *structs; /* deep-copied from HIR; owns names/fields */
    size_t struct_count;
    size_t struct_cap;
    DustHirEnum *enums; /* deep-copied from HIR; owns names/variant payloads */
    size_t enum_count;
    size_t enum_cap;
} DustDirProgram;

/* Construction (used by lowering and by verifier negative tests). */
DustDirProgram *dust_dir_program_new(void);
DustDirFunction *dust_dir_function_new(const char *name, DustSemType ret,
                                       DustSpan span);
bool dust_dir_program_add_function(DustDirProgram *program,
                                   DustDirFunction *fn);
DustDirBlock *dust_dir_function_add_block(DustDirFunction *fn, DustSpan span,
                                          bool *ok);
bool dust_dir_function_add_slot(DustDirFunction *fn, const char *name,
                                DustSemType type, bool is_mutable,
                                DustSpan span);
uint32_t dust_dir_function_add_param(DustDirFunction *fn, DustSemType type,
                                     DustSpan span);
uint32_t dust_dir_function_add_value(DustDirFunction *fn, DustSemType type,
                                     DustSpan span, uint32_t block);
DustDirInst *dust_dir_block_add_inst(DustDirBlock *block,
                                     DustDirInstKind kind, DustSemType type,
                                     DustSpan span, bool *ok);
bool dust_dir_inst_add_call_arg(DustDirInst *inst, uint32_t value);
bool dust_dir_inst_add_array_element(DustDirInst *inst, uint32_t value);
bool dust_dir_inst_add_struct_field(DustDirInst *inst, uint32_t value);
bool dust_dir_inst_add_enum_field(DustDirInst *inst, uint32_t value);
const DustHirStruct *dust_dir_find_struct(const DustDirProgram *program,
                                          uint32_t struct_id);
const DustHirEnum *dust_dir_find_enum(const DustDirProgram *program,
                                      uint32_t enum_id);

void dust_dir_block_set_return(DustDirBlock *block, uint32_t value,
                               DustSpan span);
void dust_dir_block_set_branch(DustDirBlock *block, uint32_t condition,
                               uint32_t then_block, uint32_t else_block,
                               DustSpan span);
void dust_dir_block_set_jump(DustDirBlock *block, uint32_t target,
                             DustSpan span);
void dust_dir_block_set_trap(DustDirBlock *block, uint32_t traps,
                             DustSpan span);
void dust_dir_block_set_unreachable(DustDirBlock *block, DustSpan span);

/* Lower typed HIR to DIR. Returns NULL on internal failure/OOM, with a
 * diagnostic; semantic errors are expected to have been rejected by S05. */
DustDirProgram *dust_dir_lower_program(const DustHirProgram *hir,
                                       DustDiagnostics *diags);

/* Verify structural, type, trap-mask, def-use and terminator invariants.
 * Appends stable E5002 diagnostics and returns false on any violation. */
bool dust_dir_verify_program(const DustDirProgram *program,
                             DustDiagnostics *diags);

/* Deterministic textual form, suitable for diffs and golden tests. */
bool dust_dir_dump_program(const DustDirProgram *program, DustStrBuf *out);

/* Minimal middle-end passes (S07-T04). Each pass mutates the program in place,
 * sets *changed (when non-NULL) if it rewrote anything, and returns false only
 * on internal failure/OOM, appending an E5004 diagnostic. Passes preserve
 * verified DIR invariants; callers should still run the verifier. */
bool dust_dir_fold_constants(DustDirProgram *program, bool *changed,
                             DustDiagnostics *diags);
bool dust_dir_remove_unreachable_blocks(DustDirProgram *program, bool *changed,
                                        DustDiagnostics *diags);
bool dust_dir_eliminate_dead_code(DustDirProgram *program, bool *changed,
                                  DustDiagnostics *diags);

/* Fixed pipeline: verify input, fold constants, remove unreachable blocks,
 * eliminate dead code; runs dust_dir_verify_program after every pass and
 * aborts on the first failure. */
bool dust_dir_run_passes(DustDirProgram *program, DustDiagnostics *diags);

void dust_dir_program_free(DustDirProgram *program);
void dust_dir_function_free(DustDirFunction *fn);

#endif
