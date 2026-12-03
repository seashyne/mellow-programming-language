#ifndef MELLOW_CRANELIFT_H
#define MELLOW_CRANELIFT_H

#include "mellowrt.h"
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Compile and execute a Mellow program directly in memory via Cranelift JIT.
 * Returns:
 *   1  = compiled and executed cleanly via Cranelift JIT
 *   0  = program uses dynamic features outside the Cranelift typed subset (caller should fall back to VM)
 *  -1  = fatal compile or runtime error (reason written to err)
 */
int mellow_cranelift_jit_run(const MNativeProgram *prog, char *err, size_t err_cap);

/* Compile a Mellow program to a native ELF/COFF/Mach-O object file via Cranelift AOT.
 * The emitted object defines `int main(int argc, char **argv)`.
 * Returns:
 *   1  = object written cleanly to obj_path
 *   0  = program uses dynamic features outside the Cranelift typed subset (caller should fall back to stub)
 *  -1  = fatal compile or I/O error (reason written to err)
 */
int mellow_cranelift_compile_object(const MNativeProgram *prog, const char *obj_path, char *err, size_t err_cap);

/* Runtime helpers called by Cranelift JIT and AOT machine code. */
void mellow_cl_print_i64(int64_t v);
void mellow_cl_print_f64(double v);
void mellow_cl_print_bool(int8_t v);
void mellow_cl_print_none(void);
void mellow_cl_print_str(const char *ptr, int64_t len);
void mellow_cl_print_space(void);
void mellow_cl_print_nl(void);
int64_t mellow_cl_clock_ms(void);
int64_t mellow_cl_pow_i64(int64_t base, int64_t exp);
double mellow_cl_pow_f64(double base, double exp);
double mellow_cl_sin(double x);
double mellow_cl_cos(double x);
double mellow_cl_tan(double x);
double mellow_cl_round(double x);
void mellow_cl_exit(int64_t code);

/* Fast unboxed i64 list (Vec<i64> equivalent) */
void *mellow_cl_i64list_new(int64_t cap);
void mellow_cl_i64list_push(void *list, int64_t val);
int64_t mellow_cl_i64list_get(void *list, int64_t idx);
void mellow_cl_i64list_set(void *list, int64_t idx, int64_t val);
int64_t mellow_cl_i64list_len(void *list);

/* Fast unboxed f64 list (Vec<f64> equivalent) */
void *mellow_cl_f64list_new(int64_t cap);
void mellow_cl_f64list_push(void *list, double val);
double mellow_cl_f64list_get(void *list, int64_t idx);
void mellow_cl_f64list_set(void *list, int64_t idx, double val);
int64_t mellow_cl_f64list_len(void *list);

#ifdef __cplusplus
}
#endif

#endif
