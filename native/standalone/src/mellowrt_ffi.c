#include "mellowrt_ffi.h"
#include "mellowrt_syscalls.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

#ifdef _WIN32
#include <windows.h>
typedef HMODULE mffi_handle_t;
#define MFFI_LOAD_LIB(path) LoadLibraryA(path)
#define MFFI_GET_SYM(h, sym) GetProcAddress((HMODULE)(h), (sym))
#define MFFI_FREE_LIB(h) FreeLibrary((HMODULE)(h))
#else
#include <dlfcn.h>
typedef void* mffi_handle_t;
#define MFFI_LOAD_LIB(path) dlopen((path), RTLD_LAZY | RTLD_LOCAL)
#define MFFI_GET_SYM(h, sym) dlsym((h), (sym))
#define MFFI_FREE_LIB(h) dlclose(h)
#endif

typedef union {
    uint64_t u64;
    int64_t  i64;
    double   f64;
    float    f32;
    void    *ptr;
} MffiRawVal;

/* Helper to format system error */
static void get_last_sys_error(char *buf, size_t cap) {
    if (!buf || cap == 0) return;
    buf[0] = '\0';
#ifdef _WIN32
    DWORD err = GetLastError();
    if (err == 0) {
        snprintf(buf, cap, "unknown error");
        return;
    }
    LPSTR msg = NULL;
    DWORD len = FormatMessageA(
        FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS,
        NULL, err, MAKELANGID(LANG_NEUTRAL, SUBLANG_DEFAULT),
        (LPSTR)&msg, 0, NULL);
    if (len > 0 && msg) {
        while (len > 0 && (msg[len - 1] == '\r' || msg[len - 1] == '\n' || msg[len - 1] == ' ')) {
            msg[--len] = '\0';
        }
        snprintf(buf, cap, "%s (error code %lu)", msg, (unsigned long)err);
        LocalFree(msg);
    } else {
        snprintf(buf, cap, "error code %lu", (unsigned long)err);
    }
#else
    const char *err = dlerror();
    if (err && *err) {
        snprintf(buf, cap, "%s", err);
    } else {
        snprintf(buf, cap, "unknown error");
    }
#endif
}

MFfiType mffi_parse_type(const char* s) {
    if (!s) return (MFfiType)-1;
    while (*s == ' ') s++;
    if (strcmp(s, "void") == 0) return MFFI_TYPE_VOID;
    if (strcmp(s, "bool") == 0 || strcmp(s, "boolean") == 0) return MFFI_TYPE_BOOL;
    if (strcmp(s, "i8") == 0  || strcmp(s, "int8") == 0)  return MFFI_TYPE_I8;
    if (strcmp(s, "i16") == 0 || strcmp(s, "int16") == 0) return MFFI_TYPE_I16;
    if (strcmp(s, "i32") == 0 || strcmp(s, "int32") == 0 || strcmp(s, "int") == 0) return MFFI_TYPE_I32;
    if (strcmp(s, "i64") == 0 || strcmp(s, "int64") == 0) return MFFI_TYPE_I64;
    if (strcmp(s, "u8") == 0  || strcmp(s, "uint8") == 0)  return MFFI_TYPE_U8;
    if (strcmp(s, "u16") == 0 || strcmp(s, "uint16") == 0) return MFFI_TYPE_U16;
    if (strcmp(s, "u32") == 0 || strcmp(s, "uint32") == 0) return MFFI_TYPE_U32;
    if (strcmp(s, "u64") == 0 || strcmp(s, "uint64") == 0) return MFFI_TYPE_U64;
    if (strcmp(s, "f32") == 0 || strcmp(s, "float") == 0)  return MFFI_TYPE_F32;
    if (strcmp(s, "f64") == 0 || strcmp(s, "double") == 0) return MFFI_TYPE_F64;
    if (strcmp(s, "ptr") == 0 || strcmp(s, "pointer") == 0 || strcmp(s, "void*") == 0) return MFFI_TYPE_PTR;
    if (strcmp(s, "str") == 0 || strcmp(s, "string") == 0 || strcmp(s, "char*") == 0) return MFFI_TYPE_STR;
    return (MFfiType)-1;
}

const char* mffi_type_name(MFfiType t) {
    switch (t) {
        case MFFI_TYPE_VOID: return "void";
        case MFFI_TYPE_BOOL: return "bool";
        case MFFI_TYPE_I8:   return "i8";
        case MFFI_TYPE_I16:  return "i16";
        case MFFI_TYPE_I32:  return "i32";
        case MFFI_TYPE_I64:  return "i64";
        case MFFI_TYPE_U8:   return "u8";
        case MFFI_TYPE_U16:  return "u16";
        case MFFI_TYPE_U32:  return "u32";
        case MFFI_TYPE_U64:  return "u64";
        case MFFI_TYPE_F32:  return "f32";
        case MFFI_TYPE_F64:  return "f64";
        case MFFI_TYPE_PTR:  return "ptr";
        case MFFI_TYPE_STR:  return "str";
        default:             return "unknown";
    }
}

MFfiLib* mffi_load(const char* path, char* err_buf, size_t err_cap) {
    if (!path || !*path) {
        if (err_buf && err_cap) snprintf(err_buf, err_cap, "ffi.load: empty library path");
        return NULL;
    }
    void *h = (void*)MFFI_LOAD_LIB(path);
    if (!h) {
        if (err_buf && err_cap) {
            char sys_err[256];
            get_last_sys_error(sys_err, sizeof(sys_err));
            snprintf(err_buf, err_cap, "ffi.load: failed to load '%s': %s", path, sys_err);
        }
        return NULL;
    }
    MFfiLib *lib = (MFfiLib*)calloc(1, sizeof(MFfiLib));
    if (!lib) {
        MFFI_FREE_LIB(h);
        if (err_buf && err_cap) snprintf(err_buf, err_cap, "ffi.load: out of memory");
        return NULL;
    }
    lib->magic = MELLOW_NATIVE_FFI_LIB_MAGIC;
    lib->marked = 0;
    lib->next = NULL;
    lib->handle = h;
    snprintf(lib->path, sizeof(lib->path), "%s", path);
    lib->ref_count = 1;
    return lib;
}

void mffi_close_lib(MFfiLib* lib) {
    if (!lib || lib->magic != MELLOW_NATIVE_FFI_LIB_MAGIC) return;
    if (lib->handle) {
        MFFI_FREE_LIB(lib->handle);
        lib->handle = NULL;
    }
}

void mffi_free_lib(MFfiLib* lib) {
    if (!lib || lib->magic != MELLOW_NATIVE_FFI_LIB_MAGIC) return;
    if (lib->handle) {
        MFFI_FREE_LIB(lib->handle);
        lib->handle = NULL;
    }
    lib->magic = 0;
    free(lib);
}

void mffi_free_func(MFfiFunc* func) {
    if (!func || func->magic != MELLOW_NATIVE_FFI_FUNC_MAGIC) return;
    func->magic = 0;
    free(func);
}

MFfiFunc* mffi_bind(MFfiLib* lib, const char* symbol, const char* ret_type,
                    const char** arg_types, size_t arg_count,
                    char* err_buf, size_t err_cap) {
    if (!lib || lib->magic != MELLOW_NATIVE_FFI_LIB_MAGIC || !lib->handle) {
        if (err_buf && err_cap) snprintf(err_buf, err_cap, "ffi.bind: invalid library handle");
        return NULL;
    }
    if (!symbol || !*symbol) {
        if (err_buf && err_cap) snprintf(err_buf, err_cap, "ffi.bind: empty symbol name");
        return NULL;
    }
    if (arg_count > MFFI_MAX_ARGS) {
        if (err_buf && err_cap)
            snprintf(err_buf, err_cap, "ffi.bind: maximum supported arguments is %d (requested %zu)",
                     MFFI_MAX_ARGS, arg_count);
        return NULL;
    }

    MFfiType parsed_ret = mffi_parse_type(ret_type);
    if ((int)parsed_ret < 0) {
        if (err_buf && err_cap)
            snprintf(err_buf, err_cap, "ffi.bind: unsupported return type '%s'", ret_type ? ret_type : "null");
        return NULL;
    }

    MFfiType parsed_args[MFFI_MAX_ARGS];
    for (size_t i = 0; i < arg_count; ++i) {
        parsed_args[i] = mffi_parse_type(arg_types[i]);
        if ((int)parsed_args[i] < 0 || parsed_args[i] == MFFI_TYPE_VOID) {
            if (err_buf && err_cap)
                snprintf(err_buf, err_cap, "ffi.bind: unsupported argument %zu type '%s'",
                         i, arg_types[i] ? arg_types[i] : "null");
            return NULL;
        }
    }

    void *addr = (void*)MFFI_GET_SYM(lib->handle, symbol);
    if (!addr) {
        if (err_buf && err_cap) {
            char sys_err[256];
            get_last_sys_error(sys_err, sizeof(sys_err));
            snprintf(err_buf, err_cap, "ffi.bind: symbol '%s' not found in '%s': %s",
                     symbol, lib->path, sys_err);
        }
        return NULL;
    }

    MFfiFunc *fn = (MFfiFunc*)calloc(1, sizeof(MFfiFunc));
    if (!fn) {
        if (err_buf && err_cap) snprintf(err_buf, err_cap, "ffi.bind: out of memory");
        return NULL;
    }
    fn->magic = MELLOW_NATIVE_FFI_FUNC_MAGIC;
    fn->marked = 0;
    fn->next = NULL;
    fn->lib = lib;
    snprintf(fn->name, sizeof(fn->name), "%s", symbol);
    fn->address = addr;
    fn->ret_type = parsed_ret;
    fn->arg_count = arg_count;
    for (size_t i = 0; i < arg_count; ++i) {
        fn->arg_types[i] = parsed_args[i];
    }
    lib->ref_count++;
    return fn;
}

/* --------------------------------------------------------------------------
 * Dual-Architecture Calling Convention Dispatchers
 * -------------------------------------------------------------------------- */

#if defined(_WIN32) && (defined(_M_X64) || defined(__x86_64__))
/* Windows x86_64 Microsoft x64 Calling Convention Dispatcher (81 cases covering all INT, F32, F64 combinations) */
#define D_ARG_0_T uint64_t
#define D_ARG_0_V(i) args[i].u64
#define D_ARG_1_T float
#define D_ARG_1_V(i) args[i].f32
#define D_ARG_2_T double
#define D_ARG_2_V(i) args[i].f64

#define D_EXPAND_4(ret_t, c0, c1, c2, c3) \
    case ((c0) | ((c1)<<2) | ((c2)<<4) | ((c3)<<6)): \
        return ((ret_t (*)(D_ARG_##c0##_T, D_ARG_##c1##_T, D_ARG_##c2##_T, D_ARG_##c3##_T, \
                           uint64_t, uint64_t, uint64_t, uint64_t))fn)( \
            D_ARG_##c0##_V(0), D_ARG_##c1##_V(1), D_ARG_##c2##_V(2), D_ARG_##c3##_V(3), \
            args[4].u64, args[5].u64, args[6].u64, args[7].u64);

#define D_ROW(ret_t, c0, c1, c2) \
    D_EXPAND_4(ret_t, c0, c1, c2, 0) \
    D_EXPAND_4(ret_t, c0, c1, c2, 1) \
    D_EXPAND_4(ret_t, c0, c1, c2, 2)

#define D_PLANE(ret_t, c0, c1) \
    D_ROW(ret_t, c0, c1, 0) \
    D_ROW(ret_t, c0, c1, 1) \
    D_ROW(ret_t, c0, c1, 2)

#define D_CUBE(ret_t, c0) \
    D_PLANE(ret_t, c0, 0) \
    D_PLANE(ret_t, c0, 1) \
    D_PLANE(ret_t, c0, 2)

#define D_ALL_81(ret_t) \
    D_CUBE(ret_t, 0) \
    D_CUBE(ret_t, 1) \
    D_CUBE(ret_t, 2)

static uint64_t mffi_dispatch_x64_int(void *fn, const MffiRawVal args[8], uint32_t type_mask) {
    switch (type_mask & 0xFF) {
        D_ALL_81(uint64_t)
        default: return 0;
    }
}

static double mffi_dispatch_x64_double(void *fn, const MffiRawVal args[8], uint32_t type_mask) {
    switch (type_mask & 0xFF) {
        D_ALL_81(double)
        default: return 0.0;
    }
}

static float mffi_dispatch_x64_float(void *fn, const MffiRawVal args[8], uint32_t type_mask) {
    switch (type_mask & 0xFF) {
        D_ALL_81(float)
        default: return 0.0f;
    }
}

#elif defined(__aarch64__) || defined(_M_ARM64)
/* ARM64 (AArch64) AAPCS64 Calling Convention Dispatcher */
typedef uint64_t (*arm64_call_int_t)(
    uint64_t x0, uint64_t x1, uint64_t x2, uint64_t x3,
    uint64_t x4, uint64_t x5, uint64_t x6, uint64_t x7,
    double d0, double d1, double d2, double d3,
    double d4, double d5, double d6, double d7);

typedef double (*arm64_call_double_t)(
    uint64_t x0, uint64_t x1, uint64_t x2, uint64_t x3,
    uint64_t x4, uint64_t x5, uint64_t x6, uint64_t x7,
    double d0, double d1, double d2, double d3,
    double d4, double d5, double d6, double d7);

typedef float (*arm64_call_float_t)(
    uint64_t x0, uint64_t x1, uint64_t x2, uint64_t x3,
    uint64_t x4, uint64_t x5, uint64_t x6, uint64_t x7,
    double d0, double d1, double d2, double d3,
    double d4, double d5, double d6, double d7);

static uint64_t mffi_dispatch_arm64_int(void *fn, const uint64_t x[8], const double d[8]) {
    return ((arm64_call_int_t)fn)(
        x[0], x[1], x[2], x[3], x[4], x[5], x[6], x[7],
        d[0], d[1], d[2], d[3], d[4], d[5], d[6], d[7]);
}

static double mffi_dispatch_arm64_double(void *fn, const uint64_t x[8], const double d[8]) {
    return ((arm64_call_double_t)fn)(
        x[0], x[1], x[2], x[3], x[4], x[5], x[6], x[7],
        d[0], d[1], d[2], d[3], d[4], d[5], d[6], d[7]);
}

static float mffi_dispatch_arm64_float(void *fn, const uint64_t x[8], const double d[8]) {
    return ((arm64_call_float_t)fn)(
        x[0], x[1], x[2], x[3], x[4], x[5], x[6], x[7],
        d[0], d[1], d[2], d[3], d[4], d[5], d[6], d[7]);
}

#else
/* Fallback Generic / System V AMD64 Dispatcher */
typedef uint64_t (*generic_fn_int_t)(uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t);
typedef double   (*generic_fn_dbl_t)(double, double, double, double, double, double, double, double);

static uint64_t mffi_dispatch_generic_int(void *fn, const MffiRawVal args[8]) {
    return ((generic_fn_int_t)fn)(args[0].u64, args[1].u64, args[2].u64, args[3].u64,
                                 args[4].u64, args[5].u64, args[6].u64, args[7].u64);
}
static double mffi_dispatch_generic_double(void *fn, const MffiRawVal args[8]) {
    return ((generic_fn_dbl_t)fn)(args[0].f64, args[1].f64, args[2].f64, args[3].f64,
                                  args[4].f64, args[5].f64, args[6].f64, args[7].f64);
}
#endif

/* --------------------------------------------------------------------------
 * mffi_call: Marshals arguments, executes thunk, unmarshals return value
 * -------------------------------------------------------------------------- */
bool mffi_call(MFfiFunc* func, const MValue* args, size_t arg_count,
               MValue* out_result, char* err_buf, size_t err_cap) {
    if (!func || func->magic != MELLOW_NATIVE_FFI_FUNC_MAGIC || !func->address) {
        if (err_buf && err_cap) snprintf(err_buf, err_cap, "ffi.call: invalid function handle");
        return false;
    }
    if (!func->lib || func->lib->magic != MELLOW_NATIVE_FFI_LIB_MAGIC || !func->lib->handle) {
        if (err_buf && err_cap)
            snprintf(err_buf, err_cap, "ffi.call: cannot call function '%s': library is closed", func->name);
        return false;
    }
    if (arg_count != func->arg_count) {
        if (err_buf && err_cap)
            snprintf(err_buf, err_cap, "ffi.call: function '%s' expects %zu arguments, got %zu",
                     func->name, func->arg_count, arg_count);
        return false;
    }

    MffiRawVal raw[8];
    memset(raw, 0, sizeof(raw));
    uint32_t type_mask = 0;
    char *temp_str_allocs[8] = {0};

#if defined(__aarch64__) || defined(_M_ARM64)
    uint64_t arm_x[8] = {0};
    double   arm_d[8] = {0.0};
    size_t   arm_x_idx = 0;
    size_t   arm_d_idx = 0;
#endif

    bool success = true;

    for (size_t i = 0; i < arg_count; ++i) {
        MFfiType type = func->arg_types[i];
        const MValue *val = &args[i];

        if (i < 4) {
            uint32_t code = 0;
            if (type == MFFI_TYPE_F32) code = 1;
            else if (type == MFFI_TYPE_F64) code = 2;
            type_mask |= (code << (i * 2));
        }

        switch (type) {
            case MFFI_TYPE_BOOL: {
                if (val->tag == MVAL_BOOL) {
                    raw[i].u64 = val->as.boolean ? 1 : 0;
                } else if (val->tag == MVAL_I64) {
                    raw[i].u64 = val->as.i64 ? 1 : 0;
                } else {
                    if (err_buf && err_cap)
                        snprintf(err_buf, err_cap, "ffi.call: arg %zu for '%s' expects bool, got %s",
                                 i, func->name, mvalue_tag_name(val->tag));
                    success = false;
                    goto cleanup;
                }
                break;
            }
            case MFFI_TYPE_I8:
            case MFFI_TYPE_I16:
            case MFFI_TYPE_I32:
            case MFFI_TYPE_I64: {
                if (val->tag == MVAL_I64) {
                    raw[i].i64 = val->as.i64;
                } else if (val->tag == MVAL_F64) {
                    raw[i].i64 = (int64_t)val->as.f64;
                } else if (val->tag == MVAL_BOOL) {
                    raw[i].i64 = val->as.boolean ? 1 : 0;
                } else {
                    if (err_buf && err_cap)
                        snprintf(err_buf, err_cap, "ffi.call: arg %zu for '%s' expects integer (%s), got %s",
                                 i, func->name, mffi_type_name(type), mvalue_tag_name(val->tag));
                    success = false;
                    goto cleanup;
                }
                break;
            }
            case MFFI_TYPE_U8:
            case MFFI_TYPE_U16:
            case MFFI_TYPE_U32:
            case MFFI_TYPE_U64: {
                if (val->tag == MVAL_I64) {
                    raw[i].u64 = (uint64_t)val->as.i64;
                } else if (val->tag == MVAL_F64) {
                    raw[i].u64 = (uint64_t)val->as.f64;
                } else if (val->tag == MVAL_BOOL) {
                    raw[i].u64 = val->as.boolean ? 1 : 0;
                } else {
                    if (err_buf && err_cap)
                        snprintf(err_buf, err_cap, "ffi.call: arg %zu for '%s' expects unsigned (%s), got %s",
                                 i, func->name, mffi_type_name(type), mvalue_tag_name(val->tag));
                    success = false;
                    goto cleanup;
                }
                break;
            }
            case MFFI_TYPE_F32: {
                raw[i].u64 = 0;
                if (val->tag == MVAL_F64) {
                    raw[i].f32 = (float)val->as.f64;
                } else if (val->tag == MVAL_I64) {
                    raw[i].f32 = (float)val->as.i64;
                } else {
                    if (err_buf && err_cap)
                        snprintf(err_buf, err_cap, "ffi.call: arg %zu for '%s' expects float, got %s",
                                 i, func->name, mvalue_tag_name(val->tag));
                    success = false;
                    goto cleanup;
                }
                break;
            }
            case MFFI_TYPE_F64: {
                if (val->tag == MVAL_F64) {
                    raw[i].f64 = val->as.f64;
                } else if (val->tag == MVAL_I64) {
                    raw[i].f64 = (double)val->as.i64;
                } else {
                    if (err_buf && err_cap)
                        snprintf(err_buf, err_cap, "ffi.call: arg %zu for '%s' expects double, got %s",
                                 i, func->name, mvalue_tag_name(val->tag));
                    success = false;
                    goto cleanup;
                }
                break;
            }
            case MFFI_TYPE_PTR: {
                if (val->tag == MVAL_NONE) {
                    raw[i].ptr = NULL;
                } else if (val->tag == MVAL_I64) {
                    raw[i].ptr = (void*)(uintptr_t)val->as.i64;
                } else if (val->tag == MVAL_NATIVE) {
                    raw[i].ptr = val->as.ptr;
                } else if (val->tag == MVAL_STR) {
                    raw[i].ptr = (void*)val->as.str.ptr;
                } else {
                    if (err_buf && err_cap)
                        snprintf(err_buf, err_cap, "ffi.call: arg %zu for '%s' expects pointer, got %s",
                                 i, func->name, mvalue_tag_name(val->tag));
                    success = false;
                    goto cleanup;
                }
                break;
            }
            case MFFI_TYPE_STR: {
                if (val->tag == MVAL_NONE) {
                    raw[i].ptr = NULL;
                } else if (val->tag == MVAL_STR) {
                    size_t slen = val->as.str.len;
                    const char *sptr = val->as.str.ptr;
                    if (!sptr) {
                        raw[i].ptr = "";
                    } else if (sptr[slen] == '\0') {
                        raw[i].ptr = (void*)sptr;
                    } else {
                        char *copy = (char*)malloc(slen + 1);
                        if (!copy) {
                            if (err_buf && err_cap) snprintf(err_buf, err_cap, "ffi.call: out of memory");
                            success = false;
                            goto cleanup;
                        }
                        memcpy(copy, sptr, slen);
                        copy[slen] = '\0';
                        temp_str_allocs[i] = copy;
                        raw[i].ptr = copy;
                    }
                } else if (val->tag == MVAL_I64) {
                    raw[i].ptr = (void*)(uintptr_t)val->as.i64;
                } else {
                    if (err_buf && err_cap)
                        snprintf(err_buf, err_cap, "ffi.call: arg %zu for '%s' expects string, got %s",
                                 i, func->name, mvalue_tag_name(val->tag));
                    success = false;
                    goto cleanup;
                }
                break;
            }
            default: {
                if (err_buf && err_cap)
                    snprintf(err_buf, err_cap, "ffi.call: unsupported argument type for arg %zu", i);
                success = false;
                goto cleanup;
            }
        }

#if defined(__aarch64__) || defined(_M_ARM64)
        if (type == MFFI_TYPE_F32) {
            if (arm_d_idx < 8) {
                memcpy(&arm_d[arm_d_idx++], &raw[i].u64, sizeof(double));
            }
        } else if (type == MFFI_TYPE_F64) {
            if (arm_d_idx < 8) {
                arm_d[arm_d_idx++] = raw[i].f64;
            }
        } else {
            if (arm_x_idx < 8) {
                arm_x[arm_x_idx++] = raw[i].u64;
            }
        }
#endif
    }

    /* Execute the invocation thunk based on target architecture */
    *out_result = mval_none();

#if defined(_WIN32) && (defined(_M_X64) || defined(__x86_64__))
    switch (func->ret_type) {
        case MFFI_TYPE_VOID: {
            mffi_dispatch_x64_int(func->address, raw, type_mask);
            *out_result = mval_none();
            break;
        }
        case MFFI_TYPE_BOOL: {
            uint64_t r = mffi_dispatch_x64_int(func->address, raw, type_mask);
            *out_result = mval_bool((int)(r != 0));
            break;
        }
        case MFFI_TYPE_I8: {
            uint64_t r = mffi_dispatch_x64_int(func->address, raw, type_mask);
            *out_result = mval_i64((int64_t)(int8_t)r);
            break;
        }
        case MFFI_TYPE_I16: {
            uint64_t r = mffi_dispatch_x64_int(func->address, raw, type_mask);
            *out_result = mval_i64((int64_t)(int16_t)r);
            break;
        }
        case MFFI_TYPE_I32: {
            uint64_t r = mffi_dispatch_x64_int(func->address, raw, type_mask);
            *out_result = mval_i64((int64_t)(int32_t)r);
            break;
        }
        case MFFI_TYPE_I64: {
            uint64_t r = mffi_dispatch_x64_int(func->address, raw, type_mask);
            *out_result = mval_i64((int64_t)r);
            break;
        }
        case MFFI_TYPE_U8: {
            uint64_t r = mffi_dispatch_x64_int(func->address, raw, type_mask);
            *out_result = mval_i64((int64_t)(uint8_t)r);
            break;
        }
        case MFFI_TYPE_U16: {
            uint64_t r = mffi_dispatch_x64_int(func->address, raw, type_mask);
            *out_result = mval_i64((int64_t)(uint16_t)r);
            break;
        }
        case MFFI_TYPE_U32: {
            uint64_t r = mffi_dispatch_x64_int(func->address, raw, type_mask);
            *out_result = mval_i64((int64_t)(uint32_t)r);
            break;
        }
        case MFFI_TYPE_U64: {
            uint64_t r = mffi_dispatch_x64_int(func->address, raw, type_mask);
            *out_result = mval_i64((int64_t)r);
            break;
        }
        case MFFI_TYPE_F32: {
            float r = mffi_dispatch_x64_float(func->address, raw, type_mask);
            *out_result = mval_f64((double)r);
            break;
        }
        case MFFI_TYPE_F64: {
            double r = mffi_dispatch_x64_double(func->address, raw, type_mask);
            *out_result = mval_f64(r);
            break;
        }
        case MFFI_TYPE_PTR: {
            uint64_t r = mffi_dispatch_x64_int(func->address, raw, type_mask);
            if (r == 0) *out_result = mval_none();
            else *out_result = mval_i64((int64_t)r);
            break;
        }
        case MFFI_TYPE_STR: {
            uint64_t r = mffi_dispatch_x64_int(func->address, raw, type_mask);
            const char *cstr = (const char*)(uintptr_t)r;
            if (!cstr) *out_result = mval_none();
            else *out_result = mval_owned_copy(cstr, strlen(cstr));
            break;
        }
        default:
            *out_result = mval_none();
            break;
    }

#elif defined(__aarch64__) || defined(_M_ARM64)
    switch (func->ret_type) {
        case MFFI_TYPE_VOID: {
            mffi_dispatch_arm64_int(func->address, arm_x, arm_d);
            *out_result = mval_none();
            break;
        }
        case MFFI_TYPE_BOOL: {
            uint64_t r = mffi_dispatch_arm64_int(func->address, arm_x, arm_d);
            *out_result = mval_bool((int)(r != 0));
            break;
        }
        case MFFI_TYPE_I8: {
            uint64_t r = mffi_dispatch_arm64_int(func->address, arm_x, arm_d);
            *out_result = mval_i64((int64_t)(int8_t)r);
            break;
        }
        case MFFI_TYPE_I16: {
            uint64_t r = mffi_dispatch_arm64_int(func->address, arm_x, arm_d);
            *out_result = mval_i64((int64_t)(int16_t)r);
            break;
        }
        case MFFI_TYPE_I32: {
            uint64_t r = mffi_dispatch_arm64_int(func->address, arm_x, arm_d);
            *out_result = mval_i64((int64_t)(int32_t)r);
            break;
        }
        case MFFI_TYPE_I64: {
            uint64_t r = mffi_dispatch_arm64_int(func->address, arm_x, arm_d);
            *out_result = mval_i64((int64_t)r);
            break;
        }
        case MFFI_TYPE_U8: {
            uint64_t r = mffi_dispatch_arm64_int(func->address, arm_x, arm_d);
            *out_result = mval_i64((int64_t)(uint8_t)r);
            break;
        }
        case MFFI_TYPE_U16: {
            uint64_t r = mffi_dispatch_arm64_int(func->address, arm_x, arm_d);
            *out_result = mval_i64((int64_t)(uint16_t)r);
            break;
        }
        case MFFI_TYPE_U32: {
            uint64_t r = mffi_dispatch_arm64_int(func->address, arm_x, arm_d);
            *out_result = mval_i64((int64_t)(uint32_t)r);
            break;
        }
        case MFFI_TYPE_U64: {
            uint64_t r = mffi_dispatch_arm64_int(func->address, arm_x, arm_d);
            *out_result = mval_i64((int64_t)r);
            break;
        }
        case MFFI_TYPE_F32: {
            float r = mffi_dispatch_arm64_float(func->address, arm_x, arm_d);
            *out_result = mval_f64((double)r);
            break;
        }
        case MFFI_TYPE_F64: {
            double r = mffi_dispatch_arm64_double(func->address, arm_x, arm_d);
            *out_result = mval_f64(r);
            break;
        }
        case MFFI_TYPE_PTR: {
            uint64_t r = mffi_dispatch_arm64_int(func->address, arm_x, arm_d);
            if (r == 0) *out_result = mval_none();
            else *out_result = mval_i64((int64_t)r);
            break;
        }
        case MFFI_TYPE_STR: {
            uint64_t r = mffi_dispatch_arm64_int(func->address, arm_x, arm_d);
            const char *cstr = (const char*)(uintptr_t)r;
            if (!cstr) *out_result = mval_none();
            else *out_result = mval_owned_copy(cstr, strlen(cstr));
            break;
        }
        default:
            *out_result = mval_none();
            break;
    }

#else
    /* Generic fallback */
    if (func->ret_type == MFFI_TYPE_F64 || func->ret_type == MFFI_TYPE_F32) {
        double r = mffi_dispatch_generic_double(func->address, raw);
        *out_result = mval_f64(r);
    } else {
        uint64_t r = mffi_dispatch_generic_int(func->address, raw);
        if (func->ret_type == MFFI_TYPE_BOOL) *out_result = mval_bool((int)(r != 0));
        else if (func->ret_type == MFFI_TYPE_STR) {
            const char *cstr = (const char*)(uintptr_t)r;
            *out_result = cstr ? mval_owned_copy(cstr, strlen(cstr)) : mval_none();
        } else if (func->ret_type == MFFI_TYPE_VOID) *out_result = mval_none();
        else *out_result = mval_i64((int64_t)r);
    }
#endif

cleanup:
    for (size_t i = 0; i < 8; ++i) {
        if (temp_str_allocs[i]) {
            free(temp_str_allocs[i]);
            temp_str_allocs[i] = NULL;
        }
    }
    return success;
}

/* --------------------------------------------------------------------------
 * Mellow Syscall Handler (IDs 380 - 385)
 * -------------------------------------------------------------------------- */
static int ffi_allowed(MellowRuntimeContext *ctx) {
    const char *env;
    if (ctx && ctx->allow_ffi) return 1;
    env = getenv("MELLOW_ALLOW_FFI");
    if (env && *env && strcmp(env, "0") != 0) {
        if (ctx) ctx->allow_ffi = 1;
        return 1;
    }
    return 0;
}

int mellowrt_ffi_syscall(void *user, int32_t id, const MValue *args, size_t argc, MValue *out_result) {
    MellowRuntimeContext *ctx = (MellowRuntimeContext*)user;
    *out_result = mval_none();
    if (ctx) ctx->syscall_error[0] = '\0';

    switch (id) {
        /* id 380: ffi.load(path) / ffi.open(path) */
        case 380: {
            if (!ffi_allowed(ctx)) {
                if (ctx) snprintf(ctx->syscall_error, sizeof(ctx->syscall_error),
                                  "SANDBOX: ffi is disabled (run with --allow-ffi or set MELLOW_ALLOW_FFI=1)");
                return 0;
            }
            if (argc != 1 || args[0].tag != MVAL_STR) {
                if (ctx) snprintf(ctx->syscall_error, sizeof(ctx->syscall_error),
                                  "ffi.load requires 1 string argument (library path)");
                return 0;
            }
            char path_buf[512] = {0};
            size_t plen = args[0].as.str.len < sizeof(path_buf) - 1 ? args[0].as.str.len : sizeof(path_buf) - 1;
            memcpy(path_buf, args[0].as.str.ptr, plen);
            path_buf[plen] = '\0';

            char err_buf[256] = {0};
            MFfiLib *lib = mffi_load(path_buf, err_buf, sizeof(err_buf));
            if (!lib) {
                if (ctx) snprintf(ctx->syscall_error, sizeof(ctx->syscall_error), "%s", err_buf);
                return 0;
            }

            if (ctx) {
                /* Register in GC native registry */
                MellowNativeHeader *hdr = (MellowNativeHeader*)lib;
                hdr->next = (MellowNativeHeader*)ctx->native_registry;
                ctx->native_registry = hdr;
                ctx->native_allocated++;
                ctx->native_live++;
            }

            MValue res = mval_none();
            res.tag = MVAL_NATIVE;
            res.as.ptr = lib;
            *out_result = res;
            return 1;
        }

        /* id 381: ffi.bind(lib, symbol, ret_type, [arg_types...]) */
        case 381: {
            if (!ffi_allowed(ctx)) {
                if (ctx) snprintf(ctx->syscall_error, sizeof(ctx->syscall_error),
                                  "SANDBOX: ffi is disabled (run with --allow-ffi or set MELLOW_ALLOW_FFI=1)");
                return 0;
            }
            if (argc != 4) {
                if (ctx) snprintf(ctx->syscall_error, sizeof(ctx->syscall_error),
                                  "ffi.bind requires 4 arguments: (lib, symbol, ret_type, arg_types)");
                return 0;
            }
            if (args[0].tag != MVAL_NATIVE || !args[0].as.ptr) {
                if (ctx) snprintf(ctx->syscall_error, sizeof(ctx->syscall_error),
                                  "ffi.bind: argument 1 must be a valid library handle from ffi.load");
                return 0;
            }
            MFfiLib *lib = (MFfiLib*)args[0].as.ptr;
            if (lib->magic != MELLOW_NATIVE_FFI_LIB_MAGIC) {
                if (ctx) snprintf(ctx->syscall_error, sizeof(ctx->syscall_error),
                                  "ffi.bind: invalid library handle");
                return 0;
            }

            if (args[1].tag != MVAL_STR || args[2].tag != MVAL_STR || args[3].tag != MVAL_LIST) {
                if (ctx) snprintf(ctx->syscall_error, sizeof(ctx->syscall_error),
                                  "ffi.bind: expected (lib: native, symbol: str, ret_type: str, arg_types: list)");
                return 0;
            }

            char sym_buf[128] = {0};
            size_t slen = args[1].as.str.len < sizeof(sym_buf) - 1 ? args[1].as.str.len : sizeof(sym_buf) - 1;
            memcpy(sym_buf, args[1].as.str.ptr, slen);
            sym_buf[slen] = '\0';

            char ret_buf[64] = {0};
            size_t rlen = args[2].as.str.len < sizeof(ret_buf) - 1 ? args[2].as.str.len : sizeof(ret_buf) - 1;
            memcpy(ret_buf, args[2].as.str.ptr, rlen);
            ret_buf[rlen] = '\0';

            size_t arg_count = args[3].as.list.len;
            if (arg_count > MFFI_MAX_ARGS) {
                if (ctx) snprintf(ctx->syscall_error, sizeof(ctx->syscall_error),
                                  "ffi.bind: maximum supported arguments is %d (requested %zu)",
                                  MFFI_MAX_ARGS, arg_count);
                return 0;
            }

            char arg_str_storage[MFFI_MAX_ARGS][64];
            const char *arg_type_ptrs[MFFI_MAX_ARGS];

            for (size_t i = 0; i < arg_count; ++i) {
                const MValue *item = &args[3].as.list.items[i];
                if (item->tag != MVAL_STR) {
                    if (ctx) snprintf(ctx->syscall_error, sizeof(ctx->syscall_error),
                                      "ffi.bind: arg_types[%zu] must be a type string", i);
                    return 0;
                }
                size_t ilen = item->as.str.len < sizeof(arg_str_storage[i]) - 1 ? item->as.str.len : sizeof(arg_str_storage[i]) - 1;
                memcpy(arg_str_storage[i], item->as.str.ptr, ilen);
                arg_str_storage[i][ilen] = '\0';
                arg_type_ptrs[i] = arg_str_storage[i];
            }

            char err_buf[256] = {0};
            MFfiFunc *fn = mffi_bind(lib, sym_buf, ret_buf, arg_type_ptrs, arg_count, err_buf, sizeof(err_buf));
            if (!fn) {
                if (ctx) snprintf(ctx->syscall_error, sizeof(ctx->syscall_error), "%s", err_buf);
                return 0;
            }

            if (ctx) {
                /* Register in GC native registry */
                MellowNativeHeader *hdr = (MellowNativeHeader*)fn;
                hdr->next = (MellowNativeHeader*)ctx->native_registry;
                ctx->native_registry = hdr;
                ctx->native_allocated++;
                ctx->native_live++;
            }

            MValue res = mval_none();
            res.tag = MVAL_NATIVE;
            res.as.ptr = fn;
            *out_result = res;
            return 1;
        }

        /* id 382: ffi.call(func, ...args) OR ffi.call(func, [args...]) */
        case 382: {
            if (argc < 1) {
                if (ctx) snprintf(ctx->syscall_error, sizeof(ctx->syscall_error),
                                  "ffi.call requires at least 1 argument (function handle)");
                return 0;
            }
            if (args[0].tag != MVAL_NATIVE || !args[0].as.ptr) {
                if (ctx) snprintf(ctx->syscall_error, sizeof(ctx->syscall_error),
                                  "ffi.call: argument 1 must be a valid function handle from ffi.bind");
                return 0;
            }
            MFfiFunc *fn = (MFfiFunc*)args[0].as.ptr;
            if (fn->magic != MELLOW_NATIVE_FFI_FUNC_MAGIC) {
                if (ctx) snprintf(ctx->syscall_error, sizeof(ctx->syscall_error),
                                  "ffi.call: invalid function handle");
                return 0;
            }

            const MValue *call_args = NULL;
            size_t call_argc = 0;

            if (argc == 2 && args[1].tag == MVAL_LIST) {
                /* Form B: ffi.call(fn, [arg1, arg2, ...]) */
                call_args = args[1].as.list.items;
                call_argc = args[1].as.list.len;
            } else {
                /* Form A: ffi.call(fn, arg1, arg2, ...) */
                call_args = &args[1];
                call_argc = argc - 1;
            }

            char err_buf[256] = {0};
            if (!mffi_call(fn, call_args, call_argc, out_result, err_buf, sizeof(err_buf))) {
                if (ctx) snprintf(ctx->syscall_error, sizeof(ctx->syscall_error), "%s", err_buf);
                return 0;
            }
            return 1;
        }

        /* id 383: ffi.close(lib) / ffi.free(lib) */
        case 383: {
            if (argc != 1 || args[0].tag != MVAL_NATIVE || !args[0].as.ptr) {
                if (ctx) snprintf(ctx->syscall_error, sizeof(ctx->syscall_error),
                                  "ffi.close requires a library handle");
                return 0;
            }
            MFfiLib *lib = (MFfiLib*)args[0].as.ptr;
            if (lib->magic != MELLOW_NATIVE_FFI_LIB_MAGIC) {
                if (ctx) snprintf(ctx->syscall_error, sizeof(ctx->syscall_error),
                                  "ffi.close: invalid library handle");
                return 0;
            }
            mffi_close_lib(lib);
            *out_result = mval_bool(1);
            return 1;
        }

        /* id 384: ffi.error() */
        case 384: {
            const char *err = ctx ? ctx->syscall_error : "";
            *out_result = mval_owned_copy(err, strlen(err));
            return 1;
        }

        /* id 385: ffi.call_symbol(lib, symbol, ret_type, [arg_types...], ...call_args) */
        case 385: {
            if (!ffi_allowed(ctx)) {
                if (ctx) snprintf(ctx->syscall_error, sizeof(ctx->syscall_error),
                                  "SANDBOX: ffi is disabled (run with --allow-ffi or set MELLOW_ALLOW_FFI=1)");
                return 0;
            }
            if (argc < 4) {
                if (ctx) snprintf(ctx->syscall_error, sizeof(ctx->syscall_error),
                                  "ffi.call_symbol requires at least 4 arguments: (lib, symbol, ret_type, arg_types, ...)");
                return 0;
            }
            /* Bind temporary function */
            MValue bind_args[4] = { args[0], args[1], args[2], args[3] };
            MValue fn_val = mval_none();
            if (!mellowrt_ffi_syscall(ctx, 381, bind_args, 4, &fn_val)) {
                return 0;
            }
            MFfiFunc *fn = (MFfiFunc*)fn_val.as.ptr;

            const MValue *call_args = &args[4];
            size_t call_argc = argc - 4;
            if (call_argc == 1 && call_args[0].tag == MVAL_LIST) {
                call_argc = call_args[0].as.list.len;
                call_args = call_args[0].as.list.items;
            }

            char err_buf[256] = {0};
            bool ok = mffi_call(fn, call_args, call_argc, out_result, err_buf, sizeof(err_buf));
            if (!ok && ctx) {
                snprintf(ctx->syscall_error, sizeof(ctx->syscall_error), "%s", err_buf);
            }
            return ok ? 1 : 0;
        }

        default:
            if (ctx) snprintf(ctx->syscall_error, sizeof(ctx->syscall_error),
                              "unknown ffi syscall id %d", (int)id);
            return 0;
    }
}
