/* stub_runner.c — Minimal standalone runner stub for Mellow Native
 * Reads embedded MLVI bytecode payload appended to its own binary,
 * initializes mvm, and executes it without any external dependencies.
 */

#ifndef _WIN32
#define _POSIX_C_SOURCE 200809L
#endif

#include "mellowrt.h"
#include "mellowrt_syscalls.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>

#ifdef _WIN32
#include <windows.h>
#else
#include <unistd.h>
#if defined(__APPLE__)
#include <mach-o/dyld.h>
#endif
#endif

#define MLVI_MAGIC          "MLVI0200"
#define MLVI_MAGIC_LEN      8
#define STUB_FOOTER_MAGIC   "MLVIPAYL"
#define STUB_FOOTER_LEN     8
#define STUB_FOOTER_TOTAL   16 /* 8-byte uint64_t payload_len + 8-byte "MLVIPAYL" */
#define AOT_HEADER_MAGIC    "MELLOW_AOT_V1"
#define AOT_HEADER_LEN      13

/* ── image structures ────────────────────────────────────────────────────── */
typedef struct { uint32_t slot; char *name; } MLoadedGlobal;
typedef struct { char *name; uint32_t address; uint16_t arity; uint16_t local_count; uint16_t flags; } MLoadedFunction;
typedef struct { char *name; uint32_t target; uint32_t flags; } MLoadedEvent;
typedef struct { char *name; uint32_t flags; } MLoadedModule;

typedef struct {
    MValue        *consts;       size_t const_len;
    MInstruction  *code;         size_t code_len;
    MSourceSpan   *spans;        size_t span_len;
    char          *source_name;
    char          *pipeline;
    MLoadedGlobal    *globals;   size_t globals_len;
    MLoadedFunction  *functions; size_t functions_len;
    MLoadedEvent     *events;    size_t events_len;
    MLoadedModule    *modules;   size_t modules_len;
} MLoadedProgram;

/* ── memory buffer reader ─────────────────────────────────────────────────── */
typedef struct {
    const uint8_t *data;
    size_t size;
    size_t offset;
    int ok;
} MBufferReader;

static uint8_t buf_read_u8(MBufferReader *r) {
    if (!r->ok || r->offset + 1 > r->size) { r->ok = 0; return 0; }
    return r->data[r->offset++];
}

static uint16_t buf_read_u16(MBufferReader *r) {
    if (!r->ok || r->offset + 2 > r->size) { r->ok = 0; return 0; }
    uint16_t val = (uint16_t)r->data[r->offset]
                 | ((uint16_t)r->data[r->offset + 1] << 8);
    r->offset += 2;
    return val;
}

static uint32_t buf_read_u32(MBufferReader *r) {
    if (!r->ok || r->offset + 4 > r->size) { r->ok = 0; return 0; }
    uint32_t val = (uint32_t)r->data[r->offset]
                 | ((uint32_t)r->data[r->offset + 1] << 8)
                 | ((uint32_t)r->data[r->offset + 2] << 16)
                 | ((uint32_t)r->data[r->offset + 3] << 24);
    r->offset += 4;
    return val;
}

static int32_t buf_read_i32(MBufferReader *r) {
    return (int32_t)buf_read_u32(r);
}

static int64_t buf_read_i64(MBufferReader *r) {
    if (!r->ok || r->offset + 8 > r->size) { r->ok = 0; return 0; }
    uint64_t val = 0;
    for (int i = 0; i < 8; i++) {
        val |= ((uint64_t)r->data[r->offset + i]) << (i * 8);
    }
    r->offset += 8;
    return (int64_t)val;
}

static double buf_read_f64(MBufferReader *r) {
    int64_t raw = buf_read_i64(r);
    double d;
    memcpy(&d, &raw, sizeof(d));
    return d;
}

static char *buf_read_string(MBufferReader *r) {
    uint32_t len = buf_read_u32(r);
    if (!r->ok || r->offset + len > r->size) { r->ok = 0; return NULL; }
    char *s = (char *)calloc((size_t)len + 1, 1);
    if (!s) { r->ok = 0; return NULL; }
    if (len > 0) {
        memcpy(s, r->data + r->offset, len);
        r->offset += len;
    }
    s[len] = '\0';
    return s;
}

static void free_loaded_program(MLoadedProgram *lp) {
    size_t i;
    if (!lp) return;
    if (lp->consts) {
        for (i = 0; i < lp->const_len; ++i) mvalue_free(&lp->consts[i]);
        free(lp->consts);
    }
    free(lp->code);
    free(lp->spans);
    free(lp->source_name);
    free(lp->pipeline);
    if (lp->globals) {
        for (i = 0; i < lp->globals_len; ++i) free(lp->globals[i].name);
        free(lp->globals);
    }
    if (lp->functions) {
        for (i = 0; i < lp->functions_len; ++i) free(lp->functions[i].name);
        free(lp->functions);
    }
    if (lp->events) {
        for (i = 0; i < lp->events_len; ++i) free(lp->events[i].name);
        free(lp->events);
    }
    if (lp->modules) {
        for (i = 0; i < lp->modules_len; ++i) free(lp->modules[i].name);
        free(lp->modules);
    }
    memset(lp, 0, sizeof(*lp));
}

static int parse_loaded_program_mem(const uint8_t *data, size_t size, MLoadedProgram *out) {
    if (!data || size < MLVI_MAGIC_LEN) return 0;
    if (memcmp(data, MLVI_MAGIC, MLVI_MAGIC_LEN) != 0) return 0;

    MBufferReader r = { data + MLVI_MAGIC_LEN, size - MLVI_MAGIC_LEN, 0, 1 };
    memset(out, 0, sizeof(*out));

    uint32_t version = buf_read_u32(&r);
    uint32_t flags_hdr = buf_read_u32(&r);
    (void)version;
    (void)flags_hdr;

    out->source_name = buf_read_string(&r);
    out->pipeline = buf_read_string(&r);

    uint32_t counts[7] = {0};
    for (size_t i = 0; i < 7; ++i) counts[i] = buf_read_u32(&r);
    if (!r.ok) goto fail;

    size_t remain = r.size > r.offset ? (r.size - r.offset) : 0;
    if (counts[3] > remain / 8 ||  /* globals min 8B */
        counts[4] > remain / 14 || /* funcs min 14B */
        counts[5] > remain / 12 || /* events min 12B */
        counts[6] > remain / 8 ||  /* modules min 8B */
        counts[0] > remain ||      /* consts min 1B */
        counts[1] > remain / 13 || /* code min 13B */
        counts[2] > remain / 16) { /* spans min 16B */
        goto fail;
    }

    /* globals */
    out->globals_len = counts[3];
    out->globals = (MLoadedGlobal *)calloc(out->globals_len ? out->globals_len : 1, sizeof(MLoadedGlobal));
    if (!out->globals) goto fail;
    for (size_t i = 0; i < out->globals_len; ++i) {
        out->globals[i].slot = buf_read_u32(&r);
        out->globals[i].name = buf_read_string(&r);
    }

    /* functions */
    out->functions_len = counts[4];
    out->functions = (MLoadedFunction *)calloc(out->functions_len ? out->functions_len : 1, sizeof(MLoadedFunction));
    if (!out->functions) goto fail;
    for (size_t i = 0; i < out->functions_len; ++i) {
        out->functions[i].name = buf_read_string(&r);
        out->functions[i].address = buf_read_u32(&r);
        out->functions[i].arity = buf_read_u16(&r);
        out->functions[i].local_count = buf_read_u16(&r);
        out->functions[i].flags = buf_read_u16(&r);
    }

    /* events */
    out->events_len = counts[5];
    out->events = (MLoadedEvent *)calloc(out->events_len ? out->events_len : 1, sizeof(MLoadedEvent));
    if (!out->events) goto fail;
    for (size_t i = 0; i < out->events_len; ++i) {
        out->events[i].name = buf_read_string(&r);
        out->events[i].target = buf_read_u32(&r);
        out->events[i].flags = buf_read_u32(&r);
    }

    /* modules */
    out->modules_len = counts[6];
    out->modules = (MLoadedModule *)calloc(out->modules_len ? out->modules_len : 1, sizeof(MLoadedModule));
    if (!out->modules) goto fail;
    for (size_t i = 0; i < out->modules_len; ++i) {
        out->modules[i].name = buf_read_string(&r);
        out->modules[i].flags = buf_read_u32(&r);
    }

    /* consts */
    out->const_len = counts[0];
    out->consts = (MValue *)calloc(out->const_len ? out->const_len : 1, sizeof(MValue));
    if (!out->consts) goto fail;
    for (size_t i = 0; i < out->const_len; ++i) {
        out->consts[i] = mval_none();
        uint8_t tag = buf_read_u8(&r);
        switch (tag) {
        case 0:
            out->consts[i] = mval_none();
            break;
        case 1: {
            uint8_t b = buf_read_u8(&r);
            out->consts[i] = mval_bool((int)b);
            break;
        }
        case 2:
            out->consts[i] = mval_i64(buf_read_i64(&r));
            break;
        case 3:
            out->consts[i] = mval_f64(buf_read_f64(&r));
            break;
        case 4: {
            uint32_t slen = buf_read_u32(&r);
            if (!r.ok || r.offset + slen > r.size) { r.ok = 0; break; }
            char *sbuf = (char *)calloc((size_t)slen + 1, 1);
            if (!sbuf) { r.ok = 0; break; }
            if (slen) {
                memcpy(sbuf, r.data + r.offset, slen);
                r.offset += slen;
            }
            sbuf[slen] = '\0';
            out->consts[i].tag = MVAL_STR;
            out->consts[i].flags = 1u;
            out->consts[i].as.str.ptr = sbuf;
            out->consts[i].as.str.len = slen;
            break;
        }
        case 8: {
            uint32_t addr = buf_read_u32(&r);
            uint16_t arity = buf_read_u16(&r);
            uint16_t lc = buf_read_u16(&r);
            uint16_t fl = buf_read_u16(&r);
            out->consts[i] = mval_func(addr, arity, lc, fl);
            break;
        }
        default:
            r.ok = 0;
            break;
        }
    }

    /* code */
    out->code_len = counts[1];
    out->code = (MInstruction *)calloc(out->code_len ? out->code_len : 1, sizeof(MInstruction));
    if (!out->code) goto fail;
    for (size_t i = 0; i < out->code_len; ++i) {
        out->code[i].opcode = (uint8_t)buf_read_u8(&r);
        out->code[i].a = buf_read_i32(&r);
        out->code[i].b = buf_read_i32(&r);
        out->code[i].c = buf_read_i32(&r);
    }

    /* spans */
    out->span_len = counts[2];
    out->spans = (MSourceSpan *)calloc(out->span_len ? out->span_len : 1, sizeof(MSourceSpan));
    if (!out->spans) goto fail;
    for (size_t i = 0; i < out->span_len; ++i) {
        out->spans[i].start_line = buf_read_u32(&r);
        out->spans[i].start_col = buf_read_u32(&r);
        out->spans[i].end_line = buf_read_u32(&r);
        out->spans[i].end_col = buf_read_u32(&r);
    }

    if (!r.ok) goto fail;
    return 1;

fail:
    free_loaded_program(out);
    return 0;
}

/* ── error formatting ────────────────────────────────────────────────────── */
static const char *friendly_runtime_error(const char *code) {
    if (!code) return "unknown runtime error";
    if (!strcmp(code, "division_by_zero")) return "division by zero";
    if (!strcmp(code, "modulo_by_zero")) return "modulo by zero";
    if (!strcmp(code, "getitem_index_out_of_range")) return "index out of range";
    if (!strcmp(code, "getitem_key_not_found")) return "missing map key";
    if (!strcmp(code, "getitem_unsupported_type")) return "value is not indexable";
    if (!strcmp(code, "numeric_op_requires_numbers")) return "arithmetic requires numbers";
    if (!strcmp(code, "len_unsupported_type")) return "len() requires a string, list, or map";
    if (!strcmp(code, "call_non_function") || !strcmp(code, "call_val_non_function")) return "value is not callable";
    if (!strcmp(code, "syscall_failed")) return "built-in call failed (check argument count and types)";
    if (!strcmp(code, "unsupported_opcode")) return "unsupported native opcode";
    return code;
}

static void print_runtime_error(const char *source_name, const MRunResult *result) {
    const char *name = source_name && *source_name ? source_name : "<memory>";
    const char *message = friendly_runtime_error(result->error_message);
    if (result->has_error_span) {
        fprintf(stderr, "%s:%u:%u: runtime error: %s\n",
                name, result->error_span.start_line, result->error_span.start_col, message);
    } else {
        fprintf(stderr, "%s: runtime error at instruction %u: %s\n",
                name, result->error_pc, message);
    }
}

static void free_run_result(MRunResult *result) {
    if (!result) return;
    mvalue_free(&result->result);
}

/* ── self-executable path resolution ─────────────────────────────────────── */
static int get_self_executable_path(char *buf, size_t cap) {
#ifdef _WIN32
    DWORD len = GetModuleFileNameA(NULL, buf, (DWORD)cap);
    if (len == 0 || len >= cap) return 0;
    return 1;
#elif defined(__APPLE__)
    uint32_t size = (uint32_t)cap;
    if (_NSGetExecutablePath(buf, &size) != 0) return 0;
    return 1;
#elif defined(__linux__)
    ssize_t len = readlink("/proc/self/exe", buf, cap - 1);
    if (len <= 0) return 0;
    buf[len] = '\0';
    return 1;
#else
    return 0;
#endif
}

/* ── embedded payload extraction ─────────────────────────────────────────── */
static uint8_t *extract_embedded_payload(const char *path, size_t *out_size) {
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;

    if (fseek(f, 0, SEEK_END) != 0) { fclose(f); return NULL; }
    long file_size = ftell(f);
    if (file_size < (long)STUB_FOOTER_TOTAL) { fclose(f); return NULL; }

    if (fseek(f, file_size - STUB_FOOTER_TOTAL, SEEK_SET) != 0) { fclose(f); return NULL; }

    uint8_t footer[STUB_FOOTER_TOTAL];
    if (fread(footer, 1, STUB_FOOTER_TOTAL, f) != STUB_FOOTER_TOTAL) {
        fclose(f);
        return NULL;
    }

    /* Check footer magic: "MLVIPAYL" */
    if (memcmp(footer + 8, STUB_FOOTER_MAGIC, STUB_FOOTER_LEN) != 0) {
        fclose(f);
        return NULL;
    }

    /* Decode uint64_t payload length (little-endian) */
    uint64_t payload_len = 0;
    for (int i = 0; i < 8; i++) {
        payload_len |= ((uint64_t)footer[i]) << (i * 8);
    }

    if (payload_len == 0 ||
        (uint64_t)file_size < (uint64_t)STUB_FOOTER_TOTAL ||
        payload_len > (uint64_t)file_size - STUB_FOOTER_TOTAL) {
        fclose(f);
        return NULL;
    }

    long payload_offset = (long)((uint64_t)file_size - STUB_FOOTER_TOTAL - payload_len);
    if (fseek(f, payload_offset, SEEK_SET) != 0) { fclose(f); return NULL; }

    uint8_t *payload = (uint8_t *)malloc((size_t)payload_len);
    if (!payload) { fclose(f); return NULL; }

    if (fread(payload, 1, (size_t)payload_len, f) != (size_t)payload_len) {
        free(payload);
        fclose(f);
        return NULL;
    }

    fclose(f);
    *out_size = (size_t)payload_len;
    return payload;
}

/* Locate the MLVI0200 stream within a payload (direct or wrapped) */
static const uint8_t *locate_mlvi_payload(const uint8_t *payload, size_t size, size_t *out_mlvi_size) {
    if (!payload || size < MLVI_MAGIC_LEN) return NULL;

    /* Direct MLVI payload */
    if (memcmp(payload, MLVI_MAGIC, MLVI_MAGIC_LEN) == 0) {
        *out_mlvi_size = size;
        return payload;
    }

    /* AOT wrapped payload: check for MELLOW_AOT_V1 header */
    if (size >= AOT_HEADER_LEN && memcmp(payload, AOT_HEADER_MAGIC, AOT_HEADER_LEN) == 0) {
        for (size_t i = AOT_HEADER_LEN; i + MLVI_MAGIC_LEN <= size && i < AOT_HEADER_LEN + 64; i++) {
            if (memcmp(payload + i, MLVI_MAGIC, MLVI_MAGIC_LEN) == 0) {
                *out_mlvi_size = size - i;
                return payload + i;
            }
        }
    }

    /* Fallback scan in first 256 bytes */
    for (size_t i = 0; i + MLVI_MAGIC_LEN <= size && i < 256; i++) {
        if (memcmp(payload + i, MLVI_MAGIC, MLVI_MAGIC_LEN) == 0) {
            *out_mlvi_size = size - i;
            return payload + i;
        }
    }

    return NULL;
}

static uint8_t *read_file_to_memory(const char *path, size_t *out_size) {
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;

    if (fseek(f, 0, SEEK_END) != 0) { fclose(f); return NULL; }
    long file_size = ftell(f);
    if (file_size <= 0) { fclose(f); return NULL; }
    rewind(f);

    uint8_t *buf = (uint8_t *)malloc((size_t)file_size);
    if (!buf) { fclose(f); return NULL; }

    if (fread(buf, 1, (size_t)file_size, f) != (size_t)file_size) {
        free(buf);
        fclose(f);
        return NULL;
    }

    fclose(f);
    *out_size = (size_t)file_size;
    return buf;
}

static int run_mlvi_program(const uint8_t *mlvi_data, size_t mlvi_size, int argc, char **argv, int script_arg_start) {
    MLoadedProgram lp;
    if (!parse_loaded_program_mem(mlvi_data, mlvi_size, &lp)) {
        fprintf(stderr, "error: failed to parse bytecode payload\n");
        return 1;
    }

    MProgram prog = {
        lp.code,
        lp.code_len,
        lp.consts,
        lp.const_len,
        lp.spans,
        lp.span_len,
        lp.source_name ? lp.source_name : "<embedded>"
    };

    MVM vm;
    mvm_init(&vm);

    MellowRuntimeContext ctx;
    memset(&ctx, 0, sizeof(ctx));
    ctx.vm = &vm;
    ctx.argc = argc;
    ctx.argv = argv;
    ctx.script_arg_start = script_arg_start;
    snprintf(ctx.storage_dir, sizeof(ctx.storage_dir), ".");
    ctx.allow_data_write = 1;
    vm.syscall.fn = mellowrt_default_syscall;
    vm.syscall.user = &ctx;

    MRunResult rr;
    memset(&rr, 0, sizeof(rr));

    int ok = mvm_run(&vm, &prog, &rr);
    int exit_code = 0;
    if (!ok || rr.failed) {
        print_runtime_error(prog.source_name, &rr);
        exit_code = 1;
    }

    free_run_result(&rr);
    mellowrt_collect_garbage(&ctx);
    ctx.vm = NULL;
    mvm_free(&vm);
    mellowrt_collect_garbage(&ctx);
    free_loaded_program(&lp);
    mellowrt_data_release(&ctx);
    return exit_code;
}

/* ── main entry point ────────────────────────────────────────────────────── */
int main(int argc, char **argv) {
    char exe_path[1024] = {0};
    if (!get_self_executable_path(exe_path, sizeof(exe_path))) {
        if (argv[0]) {
            strncpy(exe_path, argv[0], sizeof(exe_path) - 1);
        }
    }

    /* 1. Attempt to extract embedded payload from self */
    size_t payload_size = 0;
    uint8_t *payload = NULL;
    if (exe_path[0]) {
        payload = extract_embedded_payload(exe_path, &payload_size);
    }

    if (payload) {
        size_t mlvi_size = 0;
        const uint8_t *mlvi_data = locate_mlvi_payload(payload, payload_size, &mlvi_size);
        if (mlvi_data) {
            int ret = run_mlvi_program(mlvi_data, mlvi_size, argc, argv, 1);
            free(payload);
            return ret;
        }
        free(payload);
    }

    /* 2. No embedded payload: handle CLI inspection / standalone runner modes */
    if (argc > 1) {
        if (!strcmp(argv[1], "--runtime-info")) {
            MRuntimePlatform platform = mellow_runtime_platform();
            printf("{\"runtime\":\"mellow-c\",\"architecture\":\"%s\","
                   "\"backend\":\"%s\",\"pointer_bits\":%u,"
                   "\"little_endian\":%s,\"arm_neon_available\":%s,"
                   "\"optimized_kernels\":%s}\n",
                   platform.architecture, platform.backend, platform.pointer_bits,
                   platform.little_endian ? "true" : "false",
                   platform.arm_neon_available ? "true" : "false",
                   platform.optimized_kernels ? "true" : "false");
            return 0;
        }
        if (!strcmp(argv[1], "--version") || !strcmp(argv[1], "-v")) {
            MRuntimePlatform platform = mellow_runtime_platform();
            printf("Mellow Standalone Runner Stub 2.9.10 (%s)\n", platform.architecture);
            return 0;
        }
        if (!strcmp(argv[1], "--help") || !strcmp(argv[1], "-h")) {
            printf("Mellow Standalone Runner Stub\n\n"
                   "Usage:\n"
                   "  <executable> [arguments...]       Run embedded payload\n"
                   "  %s <file.mvi> [arguments...]      Run standalone bytecode image\n"
                   "  %s --runtime-info                 Show runtime platform info (JSON)\n"
                   "  %s --version                      Show stub version\n",
                   argv[0], argv[0], argv[0]);
            return 0;
        }

        /* Check if argv[1] is a standalone .mvi image file */
        size_t arg_len = strlen(argv[1]);
        if (arg_len >= 4 && !strcmp(argv[1] + arg_len - 4, ".mvi")) {
            size_t file_size = 0;
            uint8_t *file_data = read_file_to_memory(argv[1], &file_size);
            if (!file_data) {
                fprintf(stderr, "error: failed to read image file: %s\n", argv[1]);
                return 1;
            }
            size_t mlvi_size = 0;
            const uint8_t *mlvi_data = locate_mlvi_payload(file_data, file_size, &mlvi_size);
            if (!mlvi_data) {
                fprintf(stderr, "error: not a valid MLVI image: %s\n", argv[1]);
                free(file_data);
                return 1;
            }
            int ret = run_mlvi_program(mlvi_data, mlvi_size, argc, argv, 2);
            free(file_data);
            return ret;
        }
    }

    /* No embedded payload and no valid arguments */
    fprintf(stderr, "Mellow Standalone Runner Stub\n"
                    "Error: No embedded payload found in executable.\n"
                    "Usage: %s [program.mvi]\n",
                    argv[0] ? argv[0] : "stub");
    return 1;
}
