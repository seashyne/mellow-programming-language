#include <stdio.h>
#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include <stdlib.h>

#ifdef _WIN32
#define MELLOW_FFI_EXPORT __declspec(dllexport)
#else
#define MELLOW_FFI_EXPORT __attribute__((visibility("default")))
#endif

#ifdef __cplusplus
extern "C" {
#endif

MELLOW_FFI_EXPORT int64_t add_i64(int64_t a, int64_t b) {
    return a + b;
}

MELLOW_FFI_EXPORT int32_t add_i32(int32_t a, int32_t b) {
    return a + b;
}

MELLOW_FFI_EXPORT uint64_t add_u64(uint64_t a, uint64_t b) {
    return a + b;
}

MELLOW_FFI_EXPORT double add_f64(double a, double b) {
    return a + b;
}

MELLOW_FFI_EXPORT float add_f32(float a, float b) {
    return a + b;
}

MELLOW_FFI_EXPORT double add_mixed(int64_t a, double b, int64_t c, double d) {
    return (double)a + b + (double)c + d;
}

static char s_concat_buf[512];
MELLOW_FFI_EXPORT const char* concat_strings(const char* s1, const char* s2) {
    snprintf(s_concat_buf, sizeof(s_concat_buf), "%s%s", s1 ? s1 : "", s2 ? s2 : "");
    return s_concat_buf;
}

MELLOW_FFI_EXPORT int64_t get_string_length(const char* s) {
    return s ? (int64_t)strlen(s) : 0;
}

MELLOW_FFI_EXPORT void* get_pointer(int64_t offset) {
    return (void*)((uintptr_t)0x20000000 + (uintptr_t)offset);
}

MELLOW_FFI_EXPORT int64_t read_pointer_offset(const void* ptr, int64_t offset) {
    return (int64_t)((uintptr_t)ptr - 0x20000000 + offset);
}

MELLOW_FFI_EXPORT int64_t test_8_args(int64_t a1, int64_t a2, int64_t a3, int64_t a4,
                                      int64_t a5, int64_t a6, int64_t a7, int64_t a8) {
    return a1 + a2 + a3 + a4 + a5 + a6 + a7 + a8;
}

MELLOW_FFI_EXPORT bool test_bool(bool val) {
    return !val;
}

static int g_side_effect_count = 0;
MELLOW_FFI_EXPORT void test_void(void) {
    g_side_effect_count++;
}

MELLOW_FFI_EXPORT int32_t get_void_count(void) {
    return g_side_effect_count;
}

#ifdef __cplusplus
}
#endif
