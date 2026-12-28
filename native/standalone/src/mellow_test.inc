/* Zero-Python built-in test runner (`mellow test [--json] [path...]`).
 * Discovers `test_*.mellow`, `*_test.mellow`, `test_*.mai`, `*_test.mai`
 * recursively, executes top-level `test_*()` functions (or whole script when
 * none exist), and reports PASS/FAIL with exit code 0 iff all tests pass. */

#ifdef _WIN32
#include <windows.h>
#include <fcntl.h>
#include <io.h>
#else
#include <dirent.h>
#include <fcntl.h>
#include <unistd.h>
#endif

typedef struct {
    char **items;
    int count;
    int cap;
} TestFileList;

typedef struct {
    char name[256];
    int ok;
    double ms;
    char error[256];
} TestOutcome;

typedef struct {
    TestOutcome *items;
    int count;
    int cap;
    int passed;
    int failed;
} TestResults;

static int mt_is_test_filename(const char *name) {
    size_t n = strlen(name);
    int is_ml = (n > 7 && strcmp(name + n - 7, ".mellow") == 0);
    int is_ai = (n > 4 && strcmp(name + n - 4, ".mai") == 0);
    if (!is_ml && !is_ai) return 0;
    if (strncmp(name, "test_", 5) == 0) return 1;
    if (is_ml && n > 12 && strcmp(name + n - 12, "_test.mellow") == 0) return 1;
    if (is_ai && n > 9 && strcmp(name + n - 9, "_test.mai") == 0) return 1;
    return 0;
}

static int mt_skip_dir(const char *name) {
    return strcmp(name, ".") == 0 || strcmp(name, "..") == 0 ||
           strcmp(name, ".git") == 0 || strcmp(name, "node_modules") == 0 ||
           strcmp(name, "build") == 0 || strcmp(name, "target") == 0 ||
           strcmp(name, "dist") == 0;
}

static void mt_push_file(TestFileList *list, const char *path) {
    if (list->count >= list->cap) {
        int next = list->cap ? list->cap * 2 : 32;
        char **g = (char **)realloc(list->items, sizeof(*g) * (size_t)next);
        if (!g) return;
        list->items = g;
        list->cap = next;
    }
    list->items[list->count++] = copy_text(path, strlen(path));
}

static void mt_record(TestResults *res, const char *name, int ok, double ms, const char *err) {
    if (res->count >= res->cap) {
        int next = res->cap ? res->cap * 2 : 32;
        TestOutcome *g = (TestOutcome *)realloc(res->items, sizeof(*g) * (size_t)next);
        if (!g) return;
        res->items = g;
        res->cap = next;
    }
    TestOutcome *o = &res->items[res->count++];
    snprintf(o->name, sizeof(o->name), "%s", name);
    o->ok = ok;
    o->ms = ms;
    snprintf(o->error, sizeof(o->error), "%s", err ? err : "");
    if (ok) res->passed++;
    else res->failed++;
}

static void mt_collect(TestFileList *list, const char *path, int depth) {
    if (depth > 16 || !path) return;
    char clean[1024];
    snprintf(clean, sizeof(clean), "%s", path);
    size_t cl = strlen(clean);
    while (cl > 1 && (clean[cl - 1] == '/' || clean[cl - 1] == '\\')) clean[--cl] = '\0';
    path = clean;
    if (!mc_path_is_dir(path)) { mt_push_file(list, path); return; }
#ifdef _WIN32
    char pattern[1024];
    snprintf(pattern, sizeof(pattern), "%s\\*", path);
    WIN32_FIND_DATAA fd;
    HANDLE h = FindFirstFileA(pattern, &fd);
    if (h == INVALID_HANDLE_VALUE) return;
    do {
        if (mt_skip_dir(fd.cFileName)) continue;
        char child[1024];
        snprintf(child, sizeof(child), "%s\\%s", path, fd.cFileName);
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) mt_collect(list, child, depth + 1);
        else if (mt_is_test_filename(fd.cFileName)) mt_push_file(list, child);
    } while (FindNextFileA(h, &fd));
    FindClose(h);
#else
    DIR *d = opendir(path);
    if (!d) return;
    struct dirent *ent;
    while ((ent = readdir(d)) != NULL) {
        if (mt_skip_dir(ent->d_name)) continue;
        char child[1024];
        snprintf(child, sizeof(child), "%s/%s", path, ent->d_name);
        if (mc_path_is_dir(child)) mt_collect(list, child, depth + 1);
        else if (mt_is_test_filename(ent->d_name)) mt_push_file(list, child);
    }
    closedir(d);
#endif
}

static int mt_find_test_funcs(const char *human_src, char names[64][64]) {
    int count = 0;
    const char *p = human_src, *start = human_src;
    for (;;) {
        if (*p == '\n' || *p == '\0') {
            if (start[0] != ' ' && start[0] != '\t') {
                size_t len = (size_t)(p - start);
                char line[256];
                if (len >= sizeof(line)) len = sizeof(line) - 1;
                memcpy(line, start, len);
                line[len] = '\0';
                const char *r = NULL;
                if (starts(line, "function test_")) r = line + 9;
                else if (starts(line, "fn test_")) r = line + 3;
                else if (starts(line, "def test_")) r = line + 4;
                if (r && count < 64) {
                    const char *lp = strchr(r, '(');
                    size_t nl = lp ? (size_t)(lp - r) : 0;
                    while (nl && isspace((unsigned char)r[nl - 1])) nl--;
                    if (nl > 5 && nl < 64) {
                        memcpy(names[count], r, nl);
                        names[count][nl] = '\0';
                        count++;
                    }
                }
            }
            if (!*p) break;
            start = ++p;
            continue;
        }
        p++;
    }
    return count;
}

static int mt_run_program(const char *src, const char *name, char *err_out, size_t err_cap, int quiet_stdout) {
    MNativeProgram native;
    memset(&native, 0, sizeof(native));
    if (!mellow_compile_source(src, name, &native, err_out, err_cap)) return 0;
    MProgram prog = {native.code, native.code_len, native.consts, native.const_len,
                     native.spans, native.span_len, native.source_name};
    MellowRuntimeContext ctx;
    memset(&ctx, 0, sizeof(ctx));
    MVM vm;
    mvm_init(&vm);
    ctx.vm = &vm;
    vm.syscall.fn = mellowrt_default_syscall;
    vm.syscall.user = &ctx;
    int saved_fd = -1;
    if (quiet_stdout) {
        fflush(stdout);
#ifdef _WIN32
        int devnull = _open("NUL", _O_WRONLY);
        if (devnull >= 0) { saved_fd = _dup(1); _dup2(devnull, 1); _close(devnull); }
#else
        int devnull = open("/dev/null", O_WRONLY);
        if (devnull >= 0) { saved_fd = dup(1); dup2(devnull, 1); close(devnull); }
#endif
    }
    MRunResult rr;
    memset(&rr, 0, sizeof(rr));
    int ok = mvm_run(&vm, &prog, &rr) && !rr.failed;
    if (saved_fd >= 0) {
        fflush(stdout);
#ifdef _WIN32
        _dup2(saved_fd, 1); _close(saved_fd);
#else
        dup2(saved_fd, 1); close(saved_fd);
#endif
    }
    if (!ok) {
        snprintf(err_out, err_cap, "%s", mellow_runtime_error_text(rr.error_message));
    }
    mvalue_free(&rr.result);
    mellowrt_collect_garbage(&ctx);
    ctx.vm = NULL;
    mvm_free(&vm);
    mellowrt_collect_garbage(&ctx);
    mellow_native_program_free(&native);
    mellowrt_data_release(&ctx);
    mellowrt_save_context_release(&ctx);
    return ok;
}

static void mt_run_file(const char *path, TestResults *res, int json_mode) {
    char *src = read_text_file(path);
    if (!src) { mt_record(res, path, 0, 0.0, "cannot open test file"); return; }
    char *human = NULL;
    size_t hlen = 0;
    if (mellow_is_ai_source(src, path)) {
        if (!mellow_decode_ai_source(src, &human, &hlen) || !human) {
            free(src);
            mt_record(res, path, 0, 0.0, "failed to decode AI compact test file");
            return;
        }
    } else {
        human = src;
        src = NULL;
    }
    free(src);

    char funcs[64][64];
    int fn_count = mt_find_test_funcs(human, funcs);
    if (fn_count == 0) {
        clock_t t0 = clock();
        char err[256] = {0};
        int ok = mt_run_program(human, path, err, sizeof(err), json_mode);
        double ms = (double)(clock() - t0) * 1000.0 / (double)CLOCKS_PER_SEC;
        mt_record(res, path, ok, ms, err);
        if (!json_mode) printf("  [%s] %s (%.1f ms)%s%s\n", ok ? "PASS" : "FAIL", path, ms, ok ? "" : " - ", ok ? "" : err);
    } else {
        for (int i = 0; i < fn_count; ++i) {
            FmtBuf b = {0};
            fb_putn(&b, human, strlen(human));
            fb_putc(&b, '\n');
            fb_putn(&b, funcs[i], strlen(funcs[i]));
            fb_putn(&b, "()\n", 3);
            char label[256], err[256] = {0};
            snprintf(label, sizeof(label), "%s::%s", path, funcs[i]);
            clock_t t0 = clock();
            int ok = mt_run_program(b.data, path, err, sizeof(err), json_mode);
            double ms = (double)(clock() - t0) * 1000.0 / (double)CLOCKS_PER_SEC;
            free(b.data);
            mt_record(res, label, ok, ms, err);
            if (!json_mode) printf("  [%s] %s (%.1f ms)%s%s\n", ok ? "PASS" : "FAIL", label, ms, ok ? "" : " - ", ok ? "" : err);
        }
    }
    free(human);
}

int mellow_test_cli(int argc, char **argv) {
    int json_mode = 0, explicit_paths = 0;
    TestFileList files = {0};
    for (int i = 2; i < argc; ++i) {
        if (strcmp(argv[i], "--json") == 0) json_mode = 1;
        else { explicit_paths = 1; mt_collect(&files, argv[i], 0); }
    }
    if (!explicit_paths) {
        mt_collect(&files, mc_path_is_dir("tests") ? "tests" : ".", 0);
    }
    TestResults res = {0};
    clock_t start = clock();
    for (int i = 0; i < files.count; ++i) {
        mt_run_file(files.items[i], &res, json_mode);
        free(files.items[i]);
    }
    free(files.items);
    double total_ms = (double)(clock() - start) * 1000.0 / (double)CLOCKS_PER_SEC;
    if (json_mode) {
        FmtBuf b = {0};
        char hdr[128];
        snprintf(hdr, sizeof(hdr), "{\"ok\":%s,\"passed\":%d,\"failed\":%d,\"elapsed_ms\":%.2f,\"tests\":[",
                 res.failed == 0 ? "true" : "false", res.passed, res.failed, total_ms);
        fb_putn(&b, hdr, strlen(hdr));
        for (int i = 0; i < res.count; ++i) {
            const TestOutcome *o = &res.items[i];
            if (i) fb_putc(&b, ',');
            fb_putn(&b, "{\"name\":\"", 9); json_escape_append(&b, o->name);
            char mid[64];
            snprintf(mid, sizeof(mid), "\",\"ok\":%s,\"ms\":%.2f,\"error\":\"", o->ok ? "true" : "false", o->ms);
            fb_putn(&b, mid, strlen(mid)); json_escape_append(&b, o->error);
            fb_putn(&b, "\"}", 2);
        }
        fb_putn(&b, "]}\n", 3);
        if (b.data) fwrite(b.data, 1, b.len, stdout);
        free(b.data);
    } else {
        printf("\n%d passed, %d failed in %.1f ms\n", res.passed, res.failed, total_ms);
    }
    free(res.items);
    return res.failed == 0 ? 0 : 1;
}
