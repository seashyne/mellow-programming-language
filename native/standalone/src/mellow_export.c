#ifndef _WIN32
#ifndef _POSIX_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#endif
#endif

#include "mellow_export.h"
#include "mellow_aot.h"
#include "mellowrt.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <stdint.h>

#ifdef _WIN32
#include <windows.h>
#else
#include <unistd.h>
#include <sys/wait.h>
#ifdef __APPLE__
#include <mach-o/dyld.h>
#endif
#endif

/* ── Path Helpers ────────────────────────────────────────────────────────── */
static void normalize_path(char *p) {
#ifdef _WIN32
    for (size_t i = 0; p[i]; ++i) {
        if (p[i] == '/') p[i] = '\\';
    }
#else
    for (size_t i = 0; p[i]; ++i) {
        if (p[i] == '\\') p[i] = '/';
    }
#endif
}

static void get_exe_dir(char *out, size_t cap) {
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

static int run_process(const char *cmdline) {
#ifdef _WIN32
    STARTUPINFOA si;
    PROCESS_INFORMATION pi;
    memset(&si, 0, sizeof(si));
    si.cb = sizeof(si);
    memset(&pi, 0, sizeof(pi));

    char cmd_copy[8192];
    strncpy(cmd_copy, cmdline, sizeof(cmd_copy) - 1);
    cmd_copy[sizeof(cmd_copy) - 1] = '\0';

    if (!CreateProcessA(NULL, cmd_copy, NULL, NULL, FALSE, 0, NULL, NULL, &si, &pi)) {
        return 1;
    }

    WaitForSingleObject(pi.hProcess, INFINITE);
    DWORD exit_code = 1;
    GetExitCodeProcess(pi.hProcess, &exit_code);
    CloseHandle(pi.hProcess);
    CloseHandle(pi.hThread);
    return (int)exit_code;
#else
    int rc = system(cmdline);
    return (rc == -1) ? 1 : WEXITSTATUS(rc);
#endif
}

/* ── Find Bundled Zig Toolchain ──────────────────────────────────────────── */
static int find_zig_compiler(char *out_path, size_t cap) {
    const char *env_zig = getenv("MELLOW_ZIG_EXE");
    if (!env_zig) env_zig = getenv("ZIG_EXE");
    if (env_zig && env_zig[0]) {
        snprintf(out_path, cap, "%s", env_zig);
        normalize_path(out_path);
        FILE *f = fopen(out_path, "rb");
        if (f) { fclose(f); return 1; }
    }

    char exe_dir[1024] = {0};
    get_exe_dir(exe_dir, sizeof(exe_dir));

    if (exe_dir[0]) {
#ifdef _WIN32
        const char *rel_paths[] = {
            "..\\tools\\zig\\zig-x86_64-windows-0.16.0\\zig.exe",
            "tools\\zig\\zig-x86_64-windows-0.16.0\\zig.exe",
            "..\\..\\tools\\zig\\zig-x86_64-windows-0.16.0\\zig.exe",
            "..\\..\\..\\tools\\zig\\zig-x86_64-windows-0.16.0\\zig.exe",
            NULL
        };
#else
        const char *rel_paths[] = {
            "../tools/zig/zig-x86_64-windows-0.16.0/zig",
            "tools/zig/zig-x86_64-windows-0.16.0/zig",
            "../../tools/zig/zig-x86_64-windows-0.16.0/zig",
            "../../../tools/zig/zig-x86_64-windows-0.16.0/zig",
            NULL
        };
#endif
        for (int i = 0; rel_paths[i]; ++i) {
            snprintf(out_path, cap, "%s\\%s", exe_dir, rel_paths[i]);
            normalize_path(out_path);
            FILE *f = fopen(out_path, "rb");
            if (f) { fclose(f); return 1; }
        }
    }

#ifdef _WIN32
    const char *cwd_paths[] = {
        "tools\\zig\\zig-x86_64-windows-0.16.0\\zig.exe",
        "tools\\zig\\zig.exe",
        NULL
    };
#else
    const char *cwd_paths[] = {
        "tools/zig/zig-x86_64-windows-0.16.0/zig",
        "tools/zig/zig",
        NULL
    };
#endif
    for (int i = 0; cwd_paths[i]; ++i) {
        snprintf(out_path, cap, "%s", cwd_paths[i]);
        normalize_path(out_path);
        FILE *f = fopen(out_path, "rb");
        if (f) { fclose(f); return 1; }
    }

    snprintf(out_path, cap, "zig");
    return 1;
}

/* ── Find Repo / Runtime Root ────────────────────────────────────────────── */
static int find_runtime_root(char *out_path, size_t cap) {
    char cwd_probe[1024];
    snprintf(cwd_probe, sizeof(cwd_probe), "native\\standalone\\src\\mellowrt_core.c");
    normalize_path(cwd_probe);
    FILE *f = fopen(cwd_probe, "rb");
    if (f) {
        fclose(f);
#ifdef _WIN32
        GetFullPathNameA(".", (DWORD)cap, out_path, NULL);
#else
        snprintf(out_path, cap, ".");
#endif
        normalize_path(out_path);
        return 1;
    }

    char exe_dir[1024] = {0};
    get_exe_dir(exe_dir, sizeof(exe_dir));

    const char *checks[] = { ".", "..", "..\\..", "..\\..\\..", NULL };
    for (int i = 0; checks[i]; ++i) {
        char test_p[1024];
        snprintf(test_p, sizeof(test_p), "%s\\%s\\native\\standalone\\src\\mellowrt_core.c", exe_dir, checks[i]);
        normalize_path(test_p);
        FILE *tf = fopen(test_p, "rb");
        if (tf) {
            fclose(tf);
            char raw_out[1024];
            snprintf(raw_out, sizeof(raw_out), "%s\\%s", exe_dir, checks[i]);
#ifdef _WIN32
            GetFullPathNameA(raw_out, (DWORD)cap, out_path, NULL);
#else
            snprintf(out_path, cap, "%s", raw_out);
#endif
            normalize_path(out_path);
            return 1;
        }
    }

#ifdef _WIN32
    GetFullPathNameA(".", (DWORD)cap, out_path, NULL);
#else
    snprintf(out_path, cap, ".");
#endif
    normalize_path(out_path);
    return 0;
}

/* ── Type Mapping ────────────────────────────────────────────────────────── */
static const char *map_type_to_c(const char *mtype) {
    if (!mtype || !mtype[0]) return "int64_t";
    if (!strcmp(mtype, "i64") || !strcmp(mtype, "int")) return "int64_t";
    if (!strcmp(mtype, "i32")) return "int32_t";
    if (!strcmp(mtype, "f64") || !strcmp(mtype, "float")) return "double";
    if (!strcmp(mtype, "f32")) return "float";
    if (!strcmp(mtype, "bool")) return "bool";
    if (!strcmp(mtype, "str") || !strcmp(mtype, "string")) return "const char*";
    if (!strcmp(mtype, "void") || !strcmp(mtype, "none")) return "void";
    if (!strcmp(mtype, "ptr") || !strcmp(mtype, "any")) return "void*";
    return "int64_t";
}

/* ── C Header Emission ───────────────────────────────────────────────────── */
static int generate_c_header(const MNativeProgram *prog, const char *header_path) {
    FILE *f = fopen(header_path, "w");
    if (!f) return 0;

    char guard[256] = {0};
    const char *base = strrchr(header_path, '/');
    if (!base) base = strrchr(header_path, '\\');
    base = base ? base + 1 : header_path;
    size_t gi = 0;
    for (size_t i = 0; base[i] && gi < sizeof(guard) - 8; ++i) {
        if (isalnum((unsigned char)base[i])) guard[gi++] = (char)toupper((unsigned char)base[i]);
        else guard[gi++] = '_';
    }
    guard[gi] = '\0';
    strcat(guard, "_H");

    fprintf(f, "/* Generated by Mellow Native C ABI Exporter */\n");
    fprintf(f, "#ifndef %s\n", guard);
    fprintf(f, "#define %s\n\n", guard);
    fprintf(f, "#include <stdint.h>\n");
    fprintf(f, "#include <stdbool.h>\n\n");
    fprintf(f, "#ifndef MELLOW_API\n");
    fprintf(f, "#  if defined(_WIN32) || defined(__CYGWIN__)\n");
    fprintf(f, "#    if defined(MELLOW_EXPORT)\n");
    fprintf(f, "#      define MELLOW_API __declspec(dllexport)\n");
    fprintf(f, "#    else\n");
    fprintf(f, "#      define MELLOW_API __declspec(dllimport)\n");
    fprintf(f, "#    endif\n");
    fprintf(f, "#  else\n");
    fprintf(f, "#    define MELLOW_API __attribute__((visibility(\"default\")))\n");
    fprintf(f, "#  endif\n");
    fprintf(f, "#endif\n\n");
    fprintf(f, "#ifdef __cplusplus\nextern \"C\" {\n#endif\n\n");

    for (size_t i = 0; i < prog->export_count; ++i) {
        const MExportedFunc *ef = &prog->exports[i];
        const char *ret_c = map_type_to_c(ef->ret_type);
        fprintf(f, "MELLOW_API %s %s(", ret_c, ef->name);
        if (ef->arity == 0) {
            fprintf(f, "void");
        } else {
            for (int p = 0; p < ef->arity; ++p) {
                const char *param_c = map_type_to_c(ef->param_types[p]);
                if (p > 0) fprintf(f, ", ");
                fprintf(f, "%s arg%d", param_c, p);
            }
        }
        fprintf(f, ");\n");
    }

    fprintf(f, "\n#ifdef __cplusplus\n}\n#endif\n\n");
    fprintf(f, "#endif /* %s */\n", guard);
    fclose(f);
    return 1;
}

/* ── C Wrapper Generation ────────────────────────────────────────────────── */
static int generate_c_wrapper(const MNativeProgram *prog, const uint8_t *mlvi, size_t mlvi_len, const char *wrapper_path) {
    FILE *f = fopen(wrapper_path, "w");
    if (!f) return 0;

    fprintf(f, "#define MELLOW_EXPORT\n");
    fprintf(f, "#include \"mellowrt.h\"\n");
    fprintf(f, "#include \"mellowrt_syscalls.h\"\n\n");
    fprintf(f, "#include <stdio.h>\n");
    fprintf(f, "#include <stdlib.h>\n");
    fprintf(f, "#include <string.h>\n");
    fprintf(f, "#include <stdint.h>\n");
    fprintf(f, "#include <stdbool.h>\n\n");

    fprintf(f, "#ifdef _WIN32\n#include <windows.h>\n#endif\n\n");
    fprintf(f, "#ifndef MELLOW_API\n#  if defined(_WIN32) || defined(__CYGWIN__)\n#    define MELLOW_API __declspec(dllexport)\n#  else\n#    define MELLOW_API __attribute__((visibility(\"default\")))\n#  endif\n#endif\n\n");


    /* Embedded MLVI bytecode */
    fprintf(f, "static const unsigned char g_mlvi[%zu] = {\n", mlvi_len);
    for (size_t i = 0; i < mlvi_len; ++i) {
        fprintf(f, "0x%02x%s", mlvi[i], (i + 1 < mlvi_len) ? "," : "");
        if ((i + 1) % 16 == 0) fprintf(f, "\n");
    }
    fprintf(f, "\n};\n\n");

    /* Compact Loader Structure & Helpers */
    fprintf(f,
        "typedef struct { uint32_t slot; char *name; } MLoadedGlobal;\n"
        "typedef struct { char *name; uint32_t address; uint16_t arity; uint16_t local_count; uint16_t flags; } MLoadedFunction;\n"
        "typedef struct { char *name; uint32_t target; uint32_t flags; } MLoadedEvent;\n"
        "typedef struct { char *name; uint32_t flags; } MLoadedModule;\n\n"
        "typedef struct {\n"
        "    MValue *consts; size_t const_len;\n"
        "    MInstruction *code; size_t code_len;\n"
        "    MSourceSpan *spans; size_t span_len;\n"
        "    char *source_name;\n"
        "    char *pipeline;\n"
        "    MLoadedGlobal *globals; size_t globals_len;\n"
        "    MLoadedFunction *functions; size_t functions_len;\n"
        "    MLoadedEvent *events; size_t events_len;\n"
        "    MLoadedModule *modules; size_t modules_len;\n"
        "} MLoadedProgram;\n\n"
        "typedef struct { const uint8_t *data; size_t size; size_t offset; int ok; } MBufReader;\n\n"
        "static uint8_t r_u8(MBufReader *r) { if (!r->ok || r->offset + 1 > r->size) { r->ok = 0; return 0; } return r->data[r->offset++]; }\n"
        "static uint16_t r_u16(MBufReader *r) { if (!r->ok || r->offset + 2 > r->size) { r->ok = 0; return 0; } uint16_t v = (uint16_t)r->data[r->offset] | ((uint16_t)r->data[r->offset + 1] << 8); r->offset += 2; return v; }\n"
        "static uint32_t r_u32(MBufReader *r) { if (!r->ok || r->offset + 4 > r->size) { r->ok = 0; return 0; } uint32_t v = (uint32_t)r->data[r->offset] | ((uint32_t)r->data[r->offset + 1] << 8) | ((uint32_t)r->data[r->offset + 2] << 16) | ((uint32_t)r->data[r->offset + 3] << 24); r->offset += 4; return v; }\n"
        "static int32_t r_i32(MBufReader *r) { return (int32_t)r_u32(r); }\n"
        "static int64_t r_i64(MBufReader *r) { if (!r->ok || r->offset + 8 > r->size) { r->ok = 0; return 0; } uint64_t v = 0; for (int i = 0; i < 8; i++) v |= ((uint64_t)r->data[r->offset + i]) << (i * 8); r->offset += 8; return (int64_t)v; }\n"
        "static double r_f64(MBufReader *r) { int64_t raw = r_i64(r); double d; memcpy(&d, &raw, sizeof(d)); return d; }\n"
        "static char *r_str(MBufReader *r) { uint32_t len = r_u32(r); if (!r->ok || r->offset + len > r->size) { r->ok = 0; return NULL; } char *s = (char *)calloc((size_t)len + 1, 1); if (!s) { r->ok = 0; return NULL; } if (len > 0) { memcpy(s, r->data + r->offset, len); r->offset += len; } s[len] = '\\0'; return s; }\n\n"
        "static int load_program(const uint8_t *data, size_t size, MLoadedProgram *out) {\n"
        "    if (!data || size < 8 || memcmp(data, \"MLVI0200\", 8) != 0) return 0;\n"
        "    MBufReader r = { data + 8, size - 8, 0, 1 };\n"
        "    memset(out, 0, sizeof(*out));\n"
        "    (void)r_u32(&r); (void)r_u32(&r);\n"
        "    out->source_name = r_str(&r);\n"
        "    out->pipeline = r_str(&r);\n"
        "    uint32_t counts[7] = {0};\n"
        "    for (size_t i = 0; i < 7; ++i) counts[i] = r_u32(&r);\n"
        "    if (!r.ok) return 0;\n"
        "    out->globals_len = counts[3];\n"
        "    if (out->globals_len) {\n"
        "        out->globals = (MLoadedGlobal*)calloc(out->globals_len, sizeof(MLoadedGlobal));\n"
        "        for (size_t i = 0; i < out->globals_len; ++i) { out->globals[i].slot = r_u32(&r); out->globals[i].name = r_str(&r); }\n"
        "    }\n"
        "    out->functions_len = counts[4];\n"
        "    if (out->functions_len) {\n"
        "        out->functions = (MLoadedFunction*)calloc(out->functions_len, sizeof(MLoadedFunction));\n"
        "        for (size_t i = 0; i < out->functions_len; ++i) { out->functions[i].name = r_str(&r); out->functions[i].address = r_u32(&r); out->functions[i].arity = r_u16(&r); out->functions[i].local_count = r_u16(&r); out->functions[i].flags = r_u16(&r); }\n"
        "    }\n"
        "    out->events_len = counts[5];\n"
        "    if (out->events_len) {\n"
        "        out->events = (MLoadedEvent*)calloc(out->events_len, sizeof(MLoadedEvent));\n"
        "        for (size_t i = 0; i < out->events_len; ++i) { out->events[i].name = r_str(&r); out->events[i].target = r_u32(&r); out->events[i].flags = r_u32(&r); }\n"
        "    }\n"
        "    out->modules_len = counts[6];\n"
        "    if (out->modules_len) {\n"
        "        out->modules = (MLoadedModule*)calloc(out->modules_len, sizeof(MLoadedModule));\n"
        "        for (size_t i = 0; i < out->modules_len; ++i) { out->modules[i].name = r_str(&r); out->modules[i].flags = r_u32(&r); }\n"
        "    }\n"
        "    out->const_len = counts[0];\n"
        "    out->consts = (MValue*)calloc(out->const_len ? out->const_len : 1, sizeof(MValue));\n"
        "    for (size_t i = 0; i < out->const_len; ++i) {\n"
        "        uint8_t tag = r_u8(&r);\n"
        "        switch (tag) {\n"
        "            case 0: out->consts[i] = mval_none(); break;\n"
        "            case 1: out->consts[i] = mval_bool((int)r_u8(&r)); break;\n"
        "            case 2: out->consts[i] = mval_i64(r_i64(&r)); break;\n"
        "            case 3: out->consts[i] = mval_f64(r_f64(&r)); break;\n"
        "            case 4: {\n"
        "                uint32_t sl = r_u32(&r);\n"
        "                char *sb = (char*)calloc((size_t)sl + 1, 1);\n"
        "                if (sl) { memcpy(sb, r.data + r.offset, sl); r.offset += sl; }\n"
        "                out->consts[i].tag = MVAL_STR; out->consts[i].flags = 1u; out->consts[i].as.str.ptr = sb; out->consts[i].as.str.len = sl; break;\n"
        "            }\n"
        "            case 8: {\n"
        "                uint32_t a = r_u32(&r); uint16_t ar = r_u16(&r); uint16_t lc = r_u16(&r); uint16_t fl = r_u16(&r);\n"
        "                out->consts[i] = mval_func(a, ar, lc, fl); break;\n"
        "            }\n"
        "            default: r.ok = 0; break;\n"
        "        }\n"
        "    }\n"
        "    out->code_len = counts[1];\n"
        "    out->code = (MInstruction*)calloc(out->code_len ? out->code_len : 1, sizeof(MInstruction));\n"
        "    for (size_t i = 0; i < out->code_len; ++i) { out->code[i].opcode = r_u8(&r); out->code[i].a = r_i32(&r); out->code[i].b = r_i32(&r); out->code[i].c = r_i32(&r); }\n"
        "    out->span_len = counts[2];\n"
        "    out->spans = (MSourceSpan*)calloc(out->span_len ? out->span_len : 1, sizeof(MSourceSpan));\n"
        "    for (size_t i = 0; i < out->span_len; ++i) { out->spans[i].start_line = r_u32(&r); out->spans[i].start_col = r_u32(&r); out->spans[i].end_line = r_u32(&r); out->spans[i].end_col = r_u32(&r); }\n"
        "    return r.ok;\n"
        "}\n\n");

    /* Concurrency Mutex and Init Module */
    fprintf(f,
        "#ifdef _WIN32\n"
        "static CRITICAL_SECTION g_cs;\n"
        "static volatile LONG g_cs_init = 0;\n"
        "static void enter_lock(void) {\n"
        "    if (InterlockedCompareExchange(&g_cs_init, 1, 0) == 0) InitializeCriticalSection(&g_cs);\n"
        "    EnterCriticalSection(&g_cs);\n"
        "}\n"
        "static void leave_lock(void) { LeaveCriticalSection(&g_cs); }\n"
        "#else\n"
        "static void enter_lock(void) {}\n"
        "static void leave_lock(void) {}\n"
        "#endif\n\n"
        "static MLoadedProgram g_lp;\n"
        "static MProgram g_prog;\n"
        "static int g_inited = 0;\n\n"
        "static int init_module(void) {\n"
        "    if (g_inited) return 1;\n"
        "    if (!load_program(g_mlvi, sizeof(g_mlvi), &g_lp)) return 0;\n"
        "    g_prog = (MProgram){\n"
        "        g_lp.code, g_lp.code_len,\n"
        "        g_lp.consts, g_lp.const_len,\n"
        "        g_lp.spans, g_lp.span_len,\n"
        "        g_lp.source_name ? g_lp.source_name : \"<exported>\"\n"
        "    };\n"
        "    MVM vm; mvm_init(&vm);\n"
        "    MellowRuntimeContext ctx; memset(&ctx, 0, sizeof(ctx));\n"
        "    ctx.vm = &vm; vm.syscall.fn = mellowrt_default_syscall; vm.syscall.user = &ctx;\n"
        "    MRunResult rr; memset(&rr, 0, sizeof(rr));\n"
        "    mvm_run(&vm, &g_prog, &rr);\n"
        "    mvalue_free(&rr.result);\n"
        "    mellowrt_collect_garbage(&ctx); ctx.vm = NULL; mvm_free(&vm); mellowrt_collect_garbage(&ctx);\n"
        "    mellowrt_data_release(&ctx);\n"
        "    mellowrt_save_context_release(&ctx);\n"
        "    g_inited = 1;\n"
        "    return 1;\n"
        "}\n\n");

    /* Exported Function Thunks */
    for (size_t i = 0; i < prog->export_count; ++i) {
        const MExportedFunc *ef = &prog->exports[i];
        const char *ret_c = map_type_to_c(ef->ret_type);
        fprintf(f, "MELLOW_API %s %s(", ret_c, ef->name);
        if (ef->arity == 0) {
            fprintf(f, "void");
        } else {
            for (int p = 0; p < ef->arity; ++p) {
                const char *param_c = map_type_to_c(ef->param_types[p]);
                if (p > 0) fprintf(f, ", ");
                fprintf(f, "%s arg%d", param_c, p);
            }
        }
        fprintf(f, ") {\n");
        fprintf(f, "    enter_lock();\n");
        fprintf(f, "    if (!init_module()) { leave_lock(); return (%s)0; }\n", ret_c);
        fprintf(f, "    MVM vm; mvm_init(&vm);\n");
        fprintf(f, "    MellowRuntimeContext ctx; memset(&ctx, 0, sizeof(ctx));\n");
        fprintf(f, "    ctx.vm = &vm; vm.syscall.fn = mellowrt_default_syscall; vm.syscall.user = &ctx;\n");
        fprintf(f, "    size_t lc = %d > %d ? %d : %d;\n", ef->local_count, ef->arity, ef->local_count, ef->arity);
        fprintf(f, "    mvm_reserve_frames(&vm, 4);\n");
        fprintf(f, "    mvm_reserve_locals(&vm, lc + 16);\n");
        fprintf(f, "    for (size_t i = 0; i < lc; ++i) vm.locals[i] = mval_none();\n");

        for (int p = 0; p < ef->arity; ++p) {
            const char *ptype = ef->param_types[p];
            if (!strcmp(ptype, "i64") || !strcmp(ptype, "int") || !strcmp(ptype, "i32")) {
                fprintf(f, "    vm.locals[%d] = mval_i64((int64_t)arg%d);\n", p, p);
            } else if (!strcmp(ptype, "f64") || !strcmp(ptype, "float") || !strcmp(ptype, "f32")) {
                fprintf(f, "    vm.locals[%d] = mval_f64((double)arg%d);\n", p, p);
            } else if (!strcmp(ptype, "bool")) {
                fprintf(f, "    vm.locals[%d] = mval_bool(arg%d ? 1 : 0);\n", p, p);
            } else if (!strcmp(ptype, "str") || !strcmp(ptype, "string")) {
                fprintf(f, "    vm.locals[%d] = mval_str(arg%d ? arg%d : \"\", arg%d ? strlen(arg%d) : 0);\n", p, p, p, p, p);
            } else {
                fprintf(f, "    vm.locals[%d] = mval_i64((int64_t)arg%d);\n", p, p);
            }
        }

        fprintf(f, "    vm.locals_len = lc;\n");
        fprintf(f, "    vm.frames[0] = (MFrame){ .frame_id = 0, .return_pc = (uint32_t)g_prog.code_len, .base = 0, .local_base = 0, .local_count = (uint32_t)lc, .function = { %u, %u, %u, 0 } };\n",
                (unsigned int)ef->address, (unsigned int)ef->arity, (unsigned int)ef->local_count);
        fprintf(f, "    vm.frame_len = 1;\n");
        fprintf(f, "    MRunResult rr; memset(&rr, 0, sizeof(rr));\n");
        fprintf(f, "    int ok = mvm_run_at(&vm, &g_prog, %u, &rr);\n", (unsigned int)ef->address);
        fprintf(f, "    %s ret_val = (%s)0;\n", ret_c, ret_c);
        fprintf(f, "    if (ok && !rr.failed) {\n");

        if (!strcmp(ef->ret_type, "i64") || !strcmp(ef->ret_type, "int") || !strcmp(ef->ret_type, "i32")) {
            fprintf(f, "        if (rr.result.tag == MVAL_I64) ret_val = (int64_t)rr.result.as.i64;\n");
            fprintf(f, "        else if (rr.result.tag == MVAL_F64) ret_val = (int64_t)rr.result.as.f64;\n");
            fprintf(f, "        else if (rr.result.tag == MVAL_STR && rr.result.as.str.ptr) ret_val = (int64_t)strtoll(rr.result.as.str.ptr, NULL, 10);\n");
        } else if (!strcmp(ef->ret_type, "f64") || !strcmp(ef->ret_type, "float") || !strcmp(ef->ret_type, "f32")) {
            fprintf(f, "        if (rr.result.tag == MVAL_F64) ret_val = rr.result.as.f64;\n");
            fprintf(f, "        else if (rr.result.tag == MVAL_I64) ret_val = (double)rr.result.as.i64;\n");
            fprintf(f, "        else if (rr.result.tag == MVAL_STR && rr.result.as.str.ptr) ret_val = strtod(rr.result.as.str.ptr, NULL);\n");
        } else if (!strcmp(ef->ret_type, "bool")) {
            fprintf(f, "        ret_val = (bool)rr.result.as.boolean;\n");
        } else if (!strcmp(ef->ret_type, "str") || !strcmp(ef->ret_type, "string")) {
            fprintf(f,
                "        static _Thread_local char tls_sbuf[4096];\n"
                "        if (rr.result.tag == MVAL_STR && rr.result.as.str.ptr) {\n"
                "            strncpy(tls_sbuf, rr.result.as.str.ptr, sizeof(tls_sbuf) - 1);\n"
                "            tls_sbuf[sizeof(tls_sbuf) - 1] = '\\0';\n"
                "            ret_val = tls_sbuf;\n"
                "        } else {\n"
                "            ret_val = \"\";\n"
                "        }\n");
        } else {
            fprintf(f, "        ret_val = (int64_t)rr.result.as.i64;\n");
        }

        fprintf(f, "    }\n");
        fprintf(f, "    mvalue_free(&rr.result);\n");
        fprintf(f, "    mellowrt_collect_garbage(&ctx); ctx.vm = NULL; mvm_free(&vm); mellowrt_collect_garbage(&ctx);\n");
        fprintf(f, "    mellowrt_data_release(&ctx);\n");
        fprintf(f, "    mellowrt_save_context_release(&ctx);\n");
        fprintf(f, "    leave_lock();\n");
        fprintf(f, "    return ret_val;\n");
        fprintf(f, "}\n\n");
    }

    fclose(f);
    return 1;
}

/* ── mellow export CLI ───────────────────────────────────────────────────── */
int mellow_export_cli(int argc, char **argv) {
    const char *input_path = NULL;
    char out_dll_buf[1024] = {0};
    const char *out_dll = NULL;
    const char *header_path = NULL;
    const char *target = "x86_64";

    for (int i = 2; i < argc; ++i) {
        if (!strcmp(argv[i], "--help") || !strcmp(argv[i], "-h")) {
            printf("Mellow C ABI Shared Library Exporter\n\n"
                   "Usage:\n"
                   "  mellow export <source.mellow> [options]\n\n"
                   "Options:\n"
                   "  -o <path>          Output shared library path (.dll)\n"
                   "  --header <path>    Generate C header file (.h)\n"
                   "  --target <arch>    Target architecture: x86_64 (default), arm64\n"
                   "  -h, --help         Show this help\n");
            return 0;
        } else if (!strcmp(argv[i], "-o") && i + 1 < argc) {
            out_dll = argv[++i];
        } else if (!strncmp(argv[i], "-o=", 3)) {
            out_dll = argv[i] + 3;
        } else if (!strcmp(argv[i], "--header") && i + 1 < argc) {
            header_path = argv[++i];
        } else if (!strncmp(argv[i], "--header=", 9)) {
            header_path = argv[i] + 9;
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
        fprintf(stderr, "error: no input source file specified for mellow export\n");
        return 1;
    }

    /* Validate architecture */
    if (strcmp(target, "x86_64") != 0 && strcmp(target, "x64") != 0 &&
        strcmp(target, "arm64") != 0 && strcmp(target, "aarch64") != 0) {
        fprintf(stderr, "error: unsupported target architecture '%s'\n", target);
        return 1;
    }

    /* Derive output dll path if missing */
    if (!out_dll) {
        strncpy(out_dll_buf, input_path, sizeof(out_dll_buf) - 5);
        char *dot = strrchr(out_dll_buf, '.');
        if (dot && (!strcmp(dot, ".mellow") || !strcmp(dot, ".mel"))) {
            strcpy(dot, ".dll");
        } else {
            strcat(out_dll_buf, ".dll");
        }
        out_dll = out_dll_buf;
    }

    /* Check input file */
    FILE *src_check = fopen(input_path, "rb");
    if (!src_check) {
        fprintf(stderr, "error: cannot open source file '%s'\n", input_path);
        return 1;
    }
    fclose(src_check);

    /* Compile source */
    MNativeProgram prog;
    char compile_err[512] = {0};
    if (!mellow_compile_file(input_path, &prog, compile_err, sizeof(compile_err))) {
        fprintf(stderr, "%s\n", compile_err[0] ? compile_err : "<unknown>:1:1: compile error");
        return 1;
    }

    /* Generate C header if requested */
    if (header_path) {
        if (!generate_c_header(&prog, header_path)) {
            mellow_native_program_free(&prog);
            fprintf(stderr, "error: failed to write header file '%s'\n", header_path);
            return 1;
        }
    }

    /* Serialize MLVI bytecode */
    uint8_t *mlvi_data = NULL;
    size_t mlvi_len = 0;
    if (!mellow_serialize_mlvi(&prog, &mlvi_data, &mlvi_len)) {
        mellow_native_program_free(&prog);
        fprintf(stderr, "error: failed to serialize MLVI bytecode\n");
        return 1;
    }

    /* Generate wrapper C source */
    char wrapper_path[1024];
    snprintf(wrapper_path, sizeof(wrapper_path), "%s_wrapper.c", out_dll);
    if (!generate_c_wrapper(&prog, mlvi_data, mlvi_len, wrapper_path)) {
        free(mlvi_data);
        mellow_native_program_free(&prog);
        fprintf(stderr, "error: failed to write C wrapper source '%s'\n", wrapper_path);
        return 1;
    }

    free(mlvi_data);
    mellow_native_program_free(&prog);

    /* Locate Zig and Runtime root */
    char zig_exe[1024] = {0};
    find_zig_compiler(zig_exe, sizeof(zig_exe));

    char repo_root[1024] = {0};
    find_runtime_root(repo_root, sizeof(repo_root));

    const char *target_triple = (!strcmp(target, "arm64") || !strcmp(target, "aarch64"))
        ? "aarch64-windows" : "x86_64-windows";

    char norm_out_dll[1024];
    snprintf(norm_out_dll, sizeof(norm_out_dll), "%s", out_dll);
    normalize_path(norm_out_dll);

    char norm_wrapper[1024];
    snprintf(norm_wrapper, sizeof(norm_wrapper), "%s", wrapper_path);
    normalize_path(norm_wrapper);

    /* Compile wrapper and runtime into shared library (.dll) */
    char cmd[8192];
    snprintf(cmd, sizeof(cmd),
        "\"%s\" cc -target %s -shared -O2 -o \"%s\" \"%s\" "
        "\"%s\\native\\standalone\\src\\mellowrt_core.c\" "
        "\"%s\\native\\standalone\\src\\mellowrt_syscalls.c\" "
        "\"%s\\native\\standalone\\src\\mellowrt_save.c\" "
        "\"%s\\native\\standalone\\src\\mellowrt_platform.c\" "
        "\"%s\\native\\standalone\\src\\mellowrt_money.c\" "
        "\"%s\\native\\standalone\\src\\mellowrt_ledger.c\" "
        "\"%s\\native\\standalone\\src\\mellowrt_storage.c\" "
        "\"%s\\native\\standalone\\src\\mellowrt_debug.c\" "
        "\"%s\\native\\standalone\\src\\mellowrt_scheduler.c\" "
        "\"%s\\native\\standalone\\src\\mellowrt_packages.c\" "
        "\"%s\\native\\standalone\\src\\mellowrt_pkg.c\" "
        "\"%s\\native\\standalone\\src\\mellowrt_server.c\" "
        "\"%s\\native\\standalone\\src\\mellowrt_sm_cli.c\" "
        "\"%s\\native\\standalone\\src\\mellowc.c\" "
        "\"%s\\native\\standalone\\src\\mellowc_lexer.c\" "
        "\"%s\\native\\standalone\\src\\mellowc_modules.c\" "
        "\"%s\\native\\standalone\\src\\mellowc_parser.c\" "
        "\"%s\\native\\sm\\src\\sm_native.c\" "
        "\"%s\\native\\standalone\\vendor\\sqlite\\sqlite3.c\" "
        "-I \"%s\\native\\standalone\\include\" "
        "-I \"%s\\native\\sm\\include\" "
        "-I \"%s\\native\\standalone\\vendor\\sqlite\" "
        "-lws2_32",
        zig_exe, target_triple, norm_out_dll, norm_wrapper,
        repo_root, repo_root, repo_root, repo_root, repo_root,
        repo_root, repo_root, repo_root, repo_root, repo_root,
        repo_root, repo_root, repo_root, repo_root, repo_root,
        repo_root, repo_root, repo_root,
        repo_root, repo_root, repo_root, repo_root);

#ifndef _WIN32
    normalize_path(cmd);
#endif

    int rc = run_process(cmd);
    remove(wrapper_path);

    if (rc != 0) {
        fprintf(stderr, "error: compilation of shared library failed (code %d)\n", rc);
        return 1;
    }

    return 0;
}
