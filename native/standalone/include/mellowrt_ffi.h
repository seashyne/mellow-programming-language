#ifndef MELLOWRT_FFI_H
#define MELLOWRT_FFI_H

#include "mellowrt.h"
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    MFFI_TYPE_VOID = 0,
    MFFI_TYPE_BOOL = 1,
    MFFI_TYPE_I8   = 2,
    MFFI_TYPE_I16  = 3,
    MFFI_TYPE_I32  = 4,
    MFFI_TYPE_I64  = 5,
    MFFI_TYPE_U8   = 6,
    MFFI_TYPE_U16  = 7,
    MFFI_TYPE_U32  = 8,
    MFFI_TYPE_U64  = 9,
    MFFI_TYPE_F32  = 10,
    MFFI_TYPE_F64  = 11,
    MFFI_TYPE_PTR  = 12,
    MFFI_TYPE_STR  = 13
} MFfiType;

#define MFFI_MAX_ARGS 8
#define MELLOW_NATIVE_FFI_LIB_MAGIC  0x4d46464cu /* "MFFL" */
#define MELLOW_NATIVE_FFI_FUNC_MAGIC 0x4d464646u /* "MFFF" */

typedef struct MFfiLib {
    uint32_t magic;
    int marked;
    struct MFfiLib *next;
    void *handle;
    char path[512];
    uint32_t ref_count;
} MFfiLib;

typedef struct MFfiFunc {
    uint32_t magic;
    int marked;
    struct MFfiFunc *next;
    MFfiLib *lib;
    char name[128];
    void *address;
    MFfiType ret_type;
    MFfiType arg_types[MFFI_MAX_ARGS];
    size_t arg_count;
} MFfiFunc;

/* Core C API interface contracts per PROJECT.md */
MFfiLib* mffi_load(const char* path, char* err_buf, size_t err_cap);
MFfiFunc* mffi_bind(MFfiLib* lib, const char* symbol, const char* ret_type,
                    const char** arg_types, size_t arg_count,
                    char* err_buf, size_t err_cap);
bool mffi_call(MFfiFunc* func, const MValue* args, size_t arg_count,
               MValue* out_result, char* err_buf, size_t err_cap);
void mffi_free_lib(MFfiLib* lib);
void mffi_free_func(MFfiFunc* func);

/* Type helpers */
MFfiType mffi_parse_type(const char* type_str);
const char* mffi_type_name(MFfiType t);

/* Syscall dispatcher for Mellow runtime (IDs 380..385) */
int mellowrt_ffi_syscall(void *user, int32_t id, const MValue *args, size_t argc, MValue *out_result);

#ifdef __cplusplus
}
#endif

#endif /* MELLOWRT_FFI_H */
