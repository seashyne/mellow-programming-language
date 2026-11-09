#include <stdio.h>
#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include <stdlib.h>
#include <math.h>

#ifdef _WIN32
#define MELLOW_FFI_EXPORT __declspec(dllexport)
#else
#define MELLOW_FFI_EXPORT __attribute__((visibility("default")))
#endif

#ifdef __cplusplus
extern "C" {
#endif

/* 1. 8-argument functions with integer/float interleaving */

MELLOW_FFI_EXPORT int64_t sum_8_interleaved_i64(
    int64_t a1, double a2, int64_t a3, double a4,
    int64_t a5, double a6, int64_t a7, double a8) {
    return (int64_t)((double)a1 + a2 + (double)a3 + a4 + (double)a5 + a6 + (double)a7 + a8);
}

MELLOW_FFI_EXPORT double sum_8_interleaved_f64(
    double a1, int64_t a2, double a3, int64_t a4,
    double a5, int64_t a6, double a7, int64_t a8) {
    return a1 + (double)a2 + a3 + (double)a4 + a5 + (double)a6 + a7 + (double)a8;
}

MELLOW_FFI_EXPORT double sum_8_doubles(
    double d1, double d2, double d3, double d4,
    double d5, double d6, double d7, double d8) {
    return d1 + d2 + d3 + d4 + d5 + d6 + d7 + d8;
}

MELLOW_FFI_EXPORT float sum_8_floats(
    float f1, float f2, float f3, float f4,
    float f5, float f6, float f7, float f8) {
    return f1 + f2 + f3 + f4 + f5 + f6 + f7 + f8;
}

MELLOW_FFI_EXPORT float sum_8_interleaved_f32(
    float f1, int32_t i1, float f2, int32_t i2,
    float f3, int32_t i3, float f4, int32_t i4) {
    return f1 + (float)i1 + f2 + (float)i2 + f3 + (float)i3 + f4 + (float)i4;
}

/* 2. Boundary returns */

/* 64-bit integers with bit 63 set */
MELLOW_FFI_EXPORT uint64_t get_u64_max(void) {
    return 0xFFFFFFFFFFFFFFFFULL;
}

MELLOW_FFI_EXPORT uint64_t get_u64_bit63(void) {
    return 0x8000000000000000ULL;
}

MELLOW_FFI_EXPORT int64_t get_i64_min(void) {
    return (int64_t)0x8000000000000000ULL;
}

MELLOW_FFI_EXPORT int64_t get_i64_max(void) {
    return 0x7FFFFFFFFFFFFFFFLL;
}

MELLOW_FFI_EXPORT uint64_t echo_u64(uint64_t x) {
    return x;
}

MELLOW_FFI_EXPORT int64_t echo_i64(int64_t x) {
    return x;
}

/* Floats: negative, NaN, infinity */
MELLOW_FFI_EXPORT double get_neg_double(void) {
    return -123456.789012;
}

MELLOW_FFI_EXPORT float get_neg_float(void) {
    return -123.456f;
}

MELLOW_FFI_EXPORT double get_nan_double(void) {
    return 0.0 / 0.0;
}

MELLOW_FFI_EXPORT float get_nan_float(void) {
    return 0.0f / 0.0f;
}

MELLOW_FFI_EXPORT double get_pos_inf_double(void) {
    return 1.0 / 0.0;
}

MELLOW_FFI_EXPORT double get_neg_inf_double(void) {
    return -1.0 / 0.0;
}

MELLOW_FFI_EXPORT float get_pos_inf_float(void) {
    return 1.0f / 0.0f;
}

MELLOW_FFI_EXPORT float get_neg_inf_float(void) {
    return -1.0f / 0.0f;
}

MELLOW_FFI_EXPORT bool is_nan_f64(double x) {
    return isnan(x) != 0;
}

MELLOW_FFI_EXPORT bool is_inf_f64(double x) {
    return isinf(x) != 0;
}

/* 3. Pointer & String boundaries */
MELLOW_FFI_EXPORT int64_t check_null_ptr(const void *p) {
    return p == NULL ? 1 : 0;
}

MELLOW_FFI_EXPORT int64_t check_null_str(const char *s) {
    return s == NULL ? 1 : 0;
}

MELLOW_FFI_EXPORT const char* return_null_str(void) {
    return NULL;
}

MELLOW_FFI_EXPORT void* return_null_ptr(void) {
    return NULL;
}

/* Simple 2-arg function for arity testing */
MELLOW_FFI_EXPORT int64_t test_binary_op(int64_t a, int64_t b) {
    return a * b;
}

#ifdef __cplusplus
}
#endif
