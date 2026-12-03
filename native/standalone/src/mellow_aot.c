#ifndef _WIN32
#ifndef _POSIX_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#endif
#endif

#include "mellow_aot.h"
#include "mellowrt.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>

#ifdef _WIN32
#include <windows.h>
#else
#include <sys/stat.h>
#include <unistd.h>
#ifdef __APPLE__
#include <mach-o/dyld.h>
#endif
#endif

static void aot_exe_dir(char *out, size_t cap) {
    out[0] = '\0';
#ifdef _WIN32
    GetModuleFileNameA(NULL, out, (DWORD)cap);
    char *ls = strrchr(out, '\\');
    if (!ls) ls = strrchr(out, '/');
    if (ls) *ls = '\0';
#elif defined(__linux__)
    ssize_t n = readlink("/proc/self/exe", out, cap - 1);
    if (n > 0) {
        out[n] = '\0';
        char *ls = strrchr(out, '/');
        if (ls) *ls = '\0';
    }
#elif defined(__APPLE__)
    uint32_t size = (uint32_t)cap;
    if (_NSGetExecutablePath(out, &size) == 0) {
        char *ls = strrchr(out, '/');
        if (ls) *ls = '\0';
    }
#endif
}

/* ── Dynamic Byte Buffer ─────────────────────────────────────────────────── */
typedef struct {
    uint8_t *data;
    size_t size;
    size_t cap;
} MByteBuffer;

static void buf_init(MByteBuffer *b) {
    b->cap = 4096;
    b->size = 0;
    b->data = (uint8_t *)malloc(b->cap);
}

static void buf_free(MByteBuffer *b) {
    if (b->data) free(b->data);
    b->data = NULL;
    b->size = b->cap = 0;
}

static void buf_ensure(MByteBuffer *b, size_t extra) {
    if (b->size + extra > b->cap) {
        size_t new_cap = (b->cap * 2 > b->size + extra) ? (b->cap * 2) : (b->size + extra + 4096);
        b->data = (uint8_t *)realloc(b->data, new_cap);
        b->cap = new_cap;
    }
}

static void buf_write_bytes(MByteBuffer *b, const void *src, size_t len) {
    buf_ensure(b, len);
    memcpy(b->data + b->size, src, len);
    b->size += len;
}

static void buf_write_u8(MByteBuffer *b, uint8_t v) { buf_write_bytes(b, &v, 1); }

static void buf_write_u16(MByteBuffer *b, uint16_t v) {
    uint8_t d[2] = { (uint8_t)(v & 0xff), (uint8_t)((v >> 8) & 0xff) };
    buf_write_bytes(b, d, 2);
}

static void buf_write_u32(MByteBuffer *b, uint32_t v) {
    uint8_t d[4] = {
        (uint8_t)(v & 0xff),
        (uint8_t)((v >> 8) & 0xff),
        (uint8_t)((v >> 16) & 0xff),
        (uint8_t)((v >> 24) & 0xff)
    };
    buf_write_bytes(b, d, 4);
}

static void buf_write_i32(MByteBuffer *b, int32_t v) { buf_write_u32(b, (uint32_t)v); }

static void buf_write_i64(MByteBuffer *b, int64_t v) {
    uint64_t uv = (uint64_t)v;
    uint8_t d[8];
    for (int i = 0; i < 8; i++) d[i] = (uint8_t)((uv >> (i * 8)) & 0xff);
    buf_write_bytes(b, d, 8);
}

static void buf_write_f64(MByteBuffer *b, double v) {
    int64_t raw;
    memcpy(&raw, &v, sizeof(raw));
    buf_write_i64(b, raw);
}

static void buf_write_string(MByteBuffer *b, const char *s) {
    size_t len = s ? strlen(s) : 0;
    buf_write_u32(b, (uint32_t)len);
    if (len > 0) buf_write_bytes(b, s, len);
}

/* ── Standard CRC32 ──────────────────────────────────────────────────────── */
static uint32_t aot_crc32(const uint8_t *data, size_t len) {
    static const uint32_t table[16] = {
        0x00000000u, 0x1db71064u, 0x3b6e20c8u, 0x26d930acu,
        0x76dc4190u, 0x6b6b51f4u, 0x4db26158u, 0x5005713cu,
        0xedb88320u, 0xf00f9344u, 0xd6d6a3e8u, 0xcb61b38cu,
        0x9b64c2b0u, 0x86d3d2d4u, 0xa00ae278u, 0xbdbdf21cu
    };
    uint32_t crc = ~0u;
    for (size_t i = 0; i < len; ++i) {
        crc ^= data[i];
        crc = (crc >> 4) ^ table[crc & 0x0f];
        crc = (crc >> 4) ^ table[crc & 0x0f];
    }
    return ~crc;
}

/* ── MLVI Bytecode Serialization ─────────────────────────────────────────── */
int mellow_serialize_mlvi(const MNativeProgram *prog, uint8_t **out_buf, size_t *out_len) {
    if (!prog || !out_buf || !out_len) return 0;

    MByteBuffer b;
    buf_init(&b);

    /* Magic & Version */
    buf_write_bytes(&b, "MLVI0200", 8);
    buf_write_u32(&b, 2); /* Version = 2 */
    buf_write_u32(&b, 0); /* Flags = 0 */

    /* Metadata */
    buf_write_string(&b, prog->source_name ? prog->source_name : "main");
    buf_write_string(&b, "core"); /* pipeline */

    /* Counts: consts, code, spans, globals, functions, events, modules */
    buf_write_u32(&b, (uint32_t)prog->const_len);
    buf_write_u32(&b, (uint32_t)prog->code_len);
    buf_write_u32(&b, (uint32_t)prog->span_len);
    buf_write_u32(&b, 0); /* globals_len */
    buf_write_u32(&b, (uint32_t)prog->export_count);
    buf_write_u32(&b, 0); /* events_len */
    buf_write_u32(&b, 0); /* modules_len */

    /* Functions */
    for (size_t i = 0; i < prog->export_count; ++i) {
        const MExportedFunc *ef = &prog->exports[i];
        buf_write_string(&b, ef->name);
        buf_write_u32(&b, (uint32_t)ef->address);
        buf_write_u16(&b, (uint16_t)ef->arity);
        buf_write_u16(&b, (uint16_t)ef->local_count);
        buf_write_u16(&b, 0); /* flags */
    }

    /* Constants */
    for (size_t i = 0; i < prog->const_len; ++i) {
        const MValue *val = &prog->consts[i];
        switch (val->tag) {
            case MVAL_NONE:
                buf_write_u8(&b, 0);
                break;
            case MVAL_BOOL:
                buf_write_u8(&b, 1);
                buf_write_u8(&b, val->as.boolean ? 1 : 0);
                break;
            case MVAL_I64:
                buf_write_u8(&b, 2);
                buf_write_i64(&b, val->as.i64);
                break;
            case MVAL_F64:
                buf_write_u8(&b, 3);
                buf_write_f64(&b, val->as.f64);
                break;
            case MVAL_STR:
                buf_write_u8(&b, 4);
                buf_write_string(&b, val->as.str.ptr ? val->as.str.ptr : "");
                break;
            case MVAL_FUNC:
                buf_write_u8(&b, 8);
                buf_write_u32(&b, val->as.func.address);
                buf_write_u16(&b, val->as.func.arity);
                buf_write_u16(&b, val->as.func.local_count);
                buf_write_u16(&b, 0);
                break;
            default:
                buf_write_u8(&b, 0);
                break;
        }
    }

    /* Instructions */
    for (size_t i = 0; i < prog->code_len; ++i) {
        buf_write_u8(&b, prog->code[i].opcode);
        buf_write_i32(&b, prog->code[i].a);
        buf_write_i32(&b, prog->code[i].b);
        buf_write_i32(&b, prog->code[i].c);
    }

    /* Source Spans */
    for (size_t i = 0; i < prog->span_len; ++i) {
        buf_write_u32(&b, prog->spans[i].start_line);
        buf_write_u32(&b, prog->spans[i].start_col);
        buf_write_u32(&b, prog->spans[i].end_line);
        buf_write_u32(&b, prog->spans[i].end_col);
    }

    *out_buf = b.data;
    *out_len = b.size;
    return 1;
}

/* ── Find Runner Stub ────────────────────────────────────────────────────── */
#include "mellow_aot_link.inc"

static int find_stub_path(const char *target, char *out_path, size_t cap) {
#ifdef _WIN32
    const char *stub_names[] = {
        (!strcmp(target, "arm64") || !strcmp(target, "aarch64")) ? "stub_arm64.exe" : "stub_x86_64.exe",
        NULL
    };
#else
    const char *stub_names[] = {
        (!strcmp(target, "arm64") || !strcmp(target, "aarch64")) ? "stub_arm64" : "stub_x86_64",
        "mellow-stub-runner",
        "stub_runner",
        NULL
    };
#endif

    const char *env_stubs = getenv("MELLOW_STUBS_DIR");
    if (env_stubs && env_stubs[0]) {
        for (int n = 0; stub_names[n]; ++n) {
            snprintf(out_path, cap, "%s/%s", env_stubs, stub_names[n]);
            FILE *f = fopen(out_path, "rb");
            if (f) { fclose(f); return 1; }
        }
    }

    char exe_dir[1024] = {0};
    aot_exe_dir(exe_dir, sizeof(exe_dir));

    if (exe_dir[0]) {
        const char *rel_paths[] = {
            ".",
            "../share/mellow/stubs",
            "share/mellow/stubs",
            "../../share/mellow/stubs",
            "../../../share/mellow/stubs",
            NULL
        };
        for (int i = 0; rel_paths[i]; ++i) {
            for (int n = 0; stub_names[n]; ++n) {
                snprintf(out_path, cap, "%s/%s/%s", exe_dir, rel_paths[i], stub_names[n]);
                FILE *f = fopen(out_path, "rb");
                if (f) { fclose(f); return 1; }
            }
        }
    }

    const char *local_dirs[] = { "share/mellow/stubs", "bin", NULL };
    for (int i = 0; local_dirs[i]; ++i) {
        for (int n = 0; stub_names[n]; ++n) {
            snprintf(out_path, cap, "%s/%s", local_dirs[i], stub_names[n]);
            FILE *f = fopen(out_path, "rb");
            if (f) { fclose(f); return 1; }
        }
    }

    return 0;
}

/* ── mellow build CLI ────────────────────────────────────────────────────── */
int mellow_build_cli(int argc, char **argv) {
    const char *input_path = NULL;
    char out_path_buf[1024] = {0};
    const char *out_path = NULL;
    const char *target = "x86_64";
    int force_vm = 0;
    int aot_strict = 0;

    for (int i = 2; i < argc; ++i) {
        if (!strcmp(argv[i], "--help") || !strcmp(argv[i], "-h")) {
            printf("Mellow Native AOT Compiler & Packager\n\n"
                   "Usage:\n"
                   "  mellow build <source.mellow> [options]\n\n"
                   "Options:\n"
                   "  -o <path>          Output executable path\n"
                   "  --target <arch>    Target architecture: x86_64 (default), arm64\n"
                   "  --vm               Bundle bytecode with VM stub instead of Cranelift native AOT\n"
                   "  --aot-strict       Fail if Cranelift native AOT cannot compile the script\n"
                   "  -h, --help         Show this help\n");
            return 0;
        } else if (!strcmp(argv[i], "--vm")) {
            force_vm = 1;
        } else if (!strcmp(argv[i], "--aot-strict")) {
            aot_strict = 1;
        } else if (!strcmp(argv[i], "-o") && i + 1 < argc) {
            out_path = argv[++i];
        } else if (!strncmp(argv[i], "-o=", 3)) {
            out_path = argv[i] + 3;
        } else if (!strcmp(argv[i], "--target") && i + 1 < argc) {
            target = argv[++i];
        } else if (!strncmp(argv[i], "--target=", 9)) {
            target = argv[i] + 9;
        } else if (argv[i][0] == '-') {
            fprintf(stderr, "error: unknown flag '%s'\n", argv[i]);
            return 1;
        } else {
            if (!input_path) {
                input_path = argv[i];
            } else {
                fprintf(stderr, "error: multiple input files specified ('%s' and '%s')\n", input_path, argv[i]);
                return 1;
            }
        }
    }

    if (!input_path) {
        fprintf(stderr, "error: no input source file specified for mellow build\n");
        return 1;
    }

    /* Validate architecture */
    if (strcmp(target, "x86_64") != 0 && strcmp(target, "x64") != 0 &&
        strcmp(target, "arm64") != 0 && strcmp(target, "aarch64") != 0) {
        fprintf(stderr, "error: unsupported target architecture '%s'\n", target);
        return 1;
    }

    /* Derive output path if not provided */
    if (!out_path) {
        strncpy(out_path_buf, input_path, sizeof(out_path_buf) - 5);
        char *dot = strrchr(out_path_buf, '.');
#ifdef _WIN32
        if (dot && (!strcmp(dot, ".mellow") || !strcmp(dot, ".mel"))) {
            strcpy(dot, ".exe");
        } else {
            strcat(out_path_buf, ".exe");
        }
#else
        if (dot && (!strcmp(dot, ".mellow") || !strcmp(dot, ".mel"))) {
            *dot = '\0';
        } else {
            strcat(out_path_buf, ".out");
        }
#endif
        out_path = out_path_buf;
    }

    /* Test input file existence */
    FILE *src_check = fopen(input_path, "rb");
    if (!src_check) {
        fprintf(stderr, "error: cannot open source file '%s'\n", input_path);
        return 1;
    }
    fclose(src_check);

    /* Compile source file */
    MNativeProgram prog;
    char compile_err[512] = {0};
    if (!mellow_compile_file(input_path, &prog, compile_err, sizeof(compile_err))) {
        fprintf(stderr, "%s\n", compile_err[0] ? compile_err : "<unknown>:1:1: compile error");
        return 1;
    }

#ifdef MELLOW_HAVE_CRANELIFT
    if (!force_vm) {
        char aot_reason[512] = {0};
        int aot_rc = try_cranelift_aot_build(&prog, out_path, aot_strict, aot_reason, sizeof(aot_reason));
        if (aot_rc > 0) {
            mellow_native_program_free(&prog);
            return 0;
        }
        if (aot_rc < 0) {
            mellow_native_program_free(&prog);
            fprintf(stderr, "error: native Cranelift AOT build failed: %s\n",
                    aot_reason[0] ? aot_reason : "unknown error");
            return 1;
        }
    }
#endif

    /* Serialize MLVI bytecode */
    uint8_t *mlvi_data = NULL;
    size_t mlvi_len = 0;
    if (!mellow_serialize_mlvi(&prog, &mlvi_data, &mlvi_len)) {
        mellow_native_program_free(&prog);
        fprintf(stderr, "error: failed to serialize MLVI bytecode\n");
        return 1;
    }
    mellow_native_program_free(&prog);

    /* Locate runner stub */
    char stub_path[1024] = {0};
    if (!find_stub_path(target, stub_path, sizeof(stub_path))) {
        free(mlvi_data);
        fprintf(stderr, "error: runner stub for target '%s' not found\n", target);
        return 1;
    }

    FILE *stub_file = fopen(stub_path, "rb");
    if (!stub_file) {
        free(mlvi_data);
        fprintf(stderr, "error: cannot read runner stub '%s'\n", stub_path);
        return 1;
    }
    fseek(stub_file, 0, SEEK_END);
    long stub_size = ftell(stub_file);
    rewind(stub_file);

    uint8_t *stub_bytes = (uint8_t *)malloc((size_t)stub_size);
    if (!stub_bytes || fread(stub_bytes, 1, (size_t)stub_size, stub_file) != (size_t)stub_size) {
        fclose(stub_file);
        free(stub_bytes);
        free(mlvi_data);
        fprintf(stderr, "error: failed reading runner stub\n");
        return 1;
    }
    fclose(stub_file);

    /* Compute CRC32 */
    uint32_t crc = aot_crc32(mlvi_data, mlvi_len);

    /* Prepare Header: 14 bytes MELLOW_AOT_V1\0 + 8B len + 4B crc + 2B 0 = 28 bytes */
    uint8_t header[28] = {0};
    memcpy(header, "MELLOW_AOT_V1\0", 14);
    uint64_t u64_len = (uint64_t)mlvi_len;
    for (int i = 0; i < 8; i++) header[14 + i] = (uint8_t)((u64_len >> (i * 8)) & 0xff);
    for (int i = 0; i < 4; i++) header[22 + i] = (uint8_t)((crc >> (i * 8)) & 0xff);

    /* Prepare Footer: 8B total_payload_len + 8B MLVIPAYL = 16 bytes */
    uint64_t total_payload_len = (uint64_t)(sizeof(header) + mlvi_len);
    uint8_t footer[16] = {0};
    for (int i = 0; i < 8; i++) footer[i] = (uint8_t)((total_payload_len >> (i * 8)) & 0xff);
    memcpy(footer + 8, "MLVIPAYL", 8);

    /* Write output executable */
    FILE *out_file = fopen(out_path, "wb");
    if (!out_file) {
        free(stub_bytes);
        free(mlvi_data);
        fprintf(stderr, "error: cannot open output file '%s' for writing\n", out_path);
        return 1;
    }

    fwrite(stub_bytes, 1, (size_t)stub_size, out_file);
    fwrite(header, 1, sizeof(header), out_file);
    fwrite(mlvi_data, 1, mlvi_len, out_file);
    fwrite(footer, 1, sizeof(footer), out_file);
    fclose(out_file);
#ifndef _WIN32
    chmod(out_path, 0755);
#endif

    free(stub_bytes);
    free(mlvi_data);
    return 0;
}
