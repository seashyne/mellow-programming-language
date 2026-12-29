#ifndef MELLOWC_INTERNAL_H
#define MELLOWC_INTERNAL_H

#include "mellowrt.h"
#include "mellowrt_packages.h"

#include <stddef.h>
#include <stdint.h>

typedef enum {
    TK_EOF, TK_BAD, TK_NUM, TK_STR, TK_ID, TK_LP, TK_RP, TK_LB, TK_RB, TK_LC, TK_RC,
    TK_COMMA, TK_COLON, TK_DOT, TK_PLUS, TK_MINUS, TK_STAR, TK_SLASH, TK_PERCENT,
    TK_POW, TK_BAND, TK_BOR, TK_BXOR, TK_BNOT, TK_SHL, TK_SHR,
    TK_EQ, TK_NE, TK_LT, TK_LE, TK_GT, TK_GE
} TokenKind;

typedef struct {
    TokenKind kind;
    const char *start;
    size_t len;
    double number;
    int is_float;
} Token;

typedef struct {
    const char *cur;
    Token token;
    int line;
} Lexer;

typedef struct {
    char *text;
    int indent;
    int number;
} SourceLine;

typedef struct {
    char name[128];
    int slot;
} Variable;

typedef struct {
    Variable vars[256];
    unsigned char is_i64[256];
    unsigned char is_const[256];
    uint16_t i64_list_len[256];
    int16_t struct_id[256];
    char var_type[256][32];
    int len;
} Scope;

typedef struct {
    char name[64];
    char fields[16][64];
    char field_types[16][32];
    int field_count;
    int line_start;
    int line_end;
} StructDef;

typedef struct {
    char name[64];
    char variants[32][64];
    int64_t values[32];
    int variant_count;
    int line_start;
    int line_end;
} EnumDef;

typedef struct {
    char name[128];
    MValue value;
    int const_slot;
} TopConst;

typedef struct {
    char alias[64];
    char module[32];
} ModuleAlias;

typedef struct {
    char name[128];
    char params[16][64];
    char param_types[16][32];
    char ret_type[32];
    int is_exported;
    int arity;
    int address;
    int local_count;
    int const_slot;
    int line_start;
    int line_end;
    int body_indent;
} Function;

typedef struct {
    MInstruction *code;
    size_t code_len, code_cap;
    MSourceSpan *spans;
    size_t span_len, span_cap;
    MValue *consts;
    size_t const_len, const_cap;
    SourceLine *lines;
    int line_count;
    Function funcs[128];
    int func_count;
    StructDef structs[32];
    int struct_count;
    EnumDef enums[32];
    int enum_count;
    TopConst top_consts[64];
    int top_const_count;
    int uses_globals;
    ModuleAlias module_aliases[32];
    int module_alias_count;
    int loop_depth;
    int loop_breaks[32][64];
    int loop_break_count[32];
    int loop_continues[32][64];
    int loop_continue_count[32];
    int try_body_depth;
    int loop_try_depth[32];
    Scope globals;
    Scope *scope;
    Function *current_func;
    int current_line;
    int current_col;
    const char *source_name;
    const char *source_text;
    const char *ai_source_text;
    const int *ai_line_map;
    const int *ai_col_map;
    size_t ai_line_count;
    int ai_line_offset;
    char *error;
    size_t error_cap;
} Compiler;

typedef struct {
    Compiler *compiler;
    Lexer lexer;
    const char *expr_text;
} Expr;

void set_error(Compiler *c, const char *message);
void set_error_at(Compiler *c, int line, int col, const char *message);
int diag_compute_col(Compiler *c, int line_num, const char *expr_text, const char *tok_start);
char *copy_text(const char *s, size_t n);
int emit(Compiler *c, int op, int a, int b, int d);
int add_const(Compiler *c, MValue value);
MValue owned_string(const char *s, size_t n);
MValue owned_unescaped_string(const char *s, size_t n);

void lex_next(Lexer *l);
int token_is(Token *t, const char *text);
int parse_integer_literal(const Token *token, int64_t *result);

int scope_find(Scope *scope, const char *name, size_t len);
int scope_slot(Scope *scope, const char *name, size_t len, int create);
Function *find_function(Compiler *c, const char *name, size_t len);
int find_struct(Compiler *c, const char *name, size_t len);
int struct_field_index(const StructDef *sd, const char *field, size_t len);
int find_enum_value(Compiler *c, const char *full, size_t len, int64_t *out);
int find_top_const(Compiler *c, const char *name, size_t len, MValue *out, int *out_slot);
int infer_expr_struct_id(Compiler *c, const char *expr);

int resolve_builtin_id(Compiler *c, const char *name, size_t len);
Function *resolve_package_function(Compiler *c, const char *name, size_t len);
int parse_import_statement(Compiler *c, const char *text);
int compile_expr(Compiler *c, const char *text);
int try_compile_mutating_method_stmt(Compiler *c, const char *text, int *handled);
int try_compile_list_comprehension(Compiler *c, const char *text, int *handled);
int try_compile_lambda_expr(Compiler *c, const char *text, int *handled);
int compile_inline_lambda(Compiler *c, const char *params_src, const char *body_src);

const char *trim(char *text);
void strip_inline_comment(char *text);
int starts(const char *text, const char *prefix);
int is_word_cmd(const char *text, const char *kw);
int find_assignment(const char *text);
int normalize_lua_blocks(Compiler *c);

#endif
