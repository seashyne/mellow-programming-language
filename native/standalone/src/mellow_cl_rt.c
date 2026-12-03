#ifndef _WIN32
#ifndef _POSIX_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#endif
#endif

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <windows.h>
#else
#include <time.h>
#endif

void mellow_cl_print_i64(int64_t v) {
    printf("%lld", (long long)v);
}

void mellow_cl_print_f64(double v) {
    printf("%.15g", v);
}

void mellow_cl_print_bool(int8_t v) {
    fputs(v ? "true" : "false", stdout);
}

void mellow_cl_print_none(void) {
    fputs("none", stdout);
}

void mellow_cl_print_str(const char *ptr, int64_t len) {
    if (ptr && len > 0) {
        fwrite(ptr, 1, (size_t)len, stdout);
    }
}

void mellow_cl_print_space(void) {
    fputc(' ', stdout);
}

void mellow_cl_print_nl(void) {
    fputc('\n', stdout);
}

int64_t mellow_cl_clock_ms(void) {
#ifdef _WIN32
    return (int64_t)GetTickCount64();
#else
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (int64_t)ts.tv_sec * 1000LL + (int64_t)(ts.tv_nsec / 1000000LL);
#endif
}

int64_t mellow_cl_pow_i64(int64_t base, int64_t exp) {
    if (exp < 0) return 0;
    int64_t acc = 1;
    int64_t b = base;
    uint64_t e = (uint64_t)exp;
    while (e > 0) {
        if (e & 1u) acc *= b;
        b *= b;
        e >>= 1u;
    }
    return acc;
}

double mellow_cl_pow_f64(double base, double exp) {
    return pow(base, exp);
}

double mellow_cl_sin(double x) { return sin(x); }
double mellow_cl_cos(double x) { return cos(x); }
double mellow_cl_tan(double x) { return tan(x); }
double mellow_cl_round(double x) { return round(x); }

void mellow_cl_exit(int64_t code) {
    fflush(stdout);
    exit((int)code);
}

/* ── Fast Unboxed I64 List (Vec<i64>) ─────────────────────────────────────── */
typedef struct {
    int64_t *data;
    int64_t len;
    int64_t cap;
} MI64List;

void *mellow_cl_i64list_new(int64_t cap) {
    MI64List *l = (MI64List *)malloc(sizeof(MI64List));
    if (!l) { fprintf(stderr, "mellow: out of memory\n"); exit(1); }
    int64_t c = cap > 4 ? cap : 4;
    l->data = (int64_t *)malloc((size_t)c * sizeof(int64_t));
    if (!l->data) { fprintf(stderr, "mellow: out of memory\n"); exit(1); }
    l->len = 0;
    l->cap = c;
    return l;
}

void mellow_cl_i64list_push(void *ptr, int64_t val) {
    MI64List *l = (MI64List *)ptr;
    if (l->len >= l->cap) {
        int64_t ncap = l->cap * 2;
        int64_t *nd = (int64_t *)realloc(l->data, (size_t)ncap * sizeof(int64_t));
        if (!nd) { fprintf(stderr, "mellow: out of memory\n"); exit(1); }
        l->data = nd;
        l->cap = ncap;
    }
    l->data[l->len++] = val;
}

int64_t mellow_cl_i64list_get(void *ptr, int64_t idx) {
    MI64List *l = (MI64List *)ptr;
    if (idx < 0) idx += l->len;
    if (idx < 0 || idx >= l->len) {
        fprintf(stderr, "mellow: list index %lld out of range (len=%lld)\n",
                (long long)idx, (long long)l->len);
        exit(1);
    }
    return l->data[idx];
}

void mellow_cl_i64list_set(void *ptr, int64_t idx, int64_t val) {
    MI64List *l = (MI64List *)ptr;
    if (idx < 0) idx += l->len;
    if (idx < 0 || idx >= l->len) {
        fprintf(stderr, "mellow: list index %lld out of range (len=%lld)\n",
                (long long)idx, (long long)l->len);
        exit(1);
    }
    l->data[idx] = val;
}

int64_t mellow_cl_i64list_len(void *ptr) {
    MI64List *l = (MI64List *)ptr;
    return l ? l->len : 0;
}

/* ── Fast Unboxed F64 List (Vec<f64>) ─────────────────────────────────────── */
typedef struct {
    double *data;
    int64_t len;
    int64_t cap;
} MF64List;

void *mellow_cl_f64list_new(int64_t cap) {
    MF64List *l = (MF64List *)malloc(sizeof(MF64List));
    if (!l) { fprintf(stderr, "mellow: out of memory\n"); exit(1); }
    int64_t c = cap > 4 ? cap : 4;
    l->data = (double *)malloc((size_t)c * sizeof(double));
    if (!l->data) { fprintf(stderr, "mellow: out of memory\n"); exit(1); }
    l->len = 0;
    l->cap = c;
    return l;
}

void mellow_cl_f64list_push(void *ptr, double val) {
    MF64List *l = (MF64List *)ptr;
    if (l->len >= l->cap) {
        int64_t ncap = l->cap * 2;
        double *nd = (double *)realloc(l->data, (size_t)ncap * sizeof(double));
        if (!nd) { fprintf(stderr, "mellow: out of memory\n"); exit(1); }
        l->data = nd;
        l->cap = ncap;
    }
    l->data[l->len++] = val;
}

double mellow_cl_f64list_get(void *ptr, int64_t idx) {
    MF64List *l = (MF64List *)ptr;
    if (idx < 0) idx += l->len;
    if (idx < 0 || idx >= l->len) {
        fprintf(stderr, "mellow: list index %lld out of range (len=%lld)\n",
                (long long)idx, (long long)l->len);
        exit(1);
    }
    return l->data[idx];
}

void mellow_cl_f64list_set(void *ptr, int64_t idx, double val) {
    MF64List *l = (MF64List *)ptr;
    if (idx < 0) idx += l->len;
    if (idx < 0 || idx >= l->len) {
        fprintf(stderr, "mellow: list index %lld out of range (len=%lld)\n",
                (long long)idx, (long long)l->len);
        exit(1);
    }
    l->data[idx] = val;
}

int64_t mellow_cl_f64list_len(void *ptr) {
    MF64List *l = (MF64List *)ptr;
    return l ? l->len : 0;
}
