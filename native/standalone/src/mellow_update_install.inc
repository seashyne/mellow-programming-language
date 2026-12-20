/* Platform target detection, SemVer comparison, extraction, and atomic self-replace. */

static const char *upd_detect_target(void) {
#if defined(_WIN32)
    return "windows-x64";
#elif defined(__APPLE__)
#if defined(__aarch64__) || defined(__arm64__)
    return "macos-arm64";
#else
    return "macos-x64";
#endif
#elif defined(__aarch64__) || defined(__arm64__)
    return "linux-arm64";
#else
    return "linux-x64";
#endif
}

static int upd_valid_target(const char *t) {
    return t && (strcmp(t, "linux-x64") == 0 || strcmp(t, "linux-arm64") == 0 ||
                 strcmp(t, "macos-x64") == 0 || strcmp(t, "macos-arm64") == 0 ||
                 strcmp(t, "windows-x64") == 0);
}

static int upd_valid_version(const char *v) {
    if (!v || !*v || strlen(v) > 48) return 0;
    for (const char *p = v; *p; ++p) {
        if (!(isalnum((unsigned char)*p) || *p == '.' || *p == '-' || *p == '_')) return 0;
    }
    return 1;
}

static void upd_parse_semver(const char *s, int *maj, int *min, int *pat) {
    *maj = *min = *pat = 0;
    if (!s) return;
    if (*s == 'v' || *s == 'V') s++;
    sscanf(s, "%d.%d.%d", maj, min, pat);
}

static int upd_compare_semver(const char *a, const char *b) {
    int a1, a2, a3, b1, b2, b3;
    upd_parse_semver(a, &a1, &a2, &a3);
    upd_parse_semver(b, &b1, &b2, &b3);
    if (a1 != b1) return a1 < b1 ? -1 : 1;
    if (a2 != b2) return a2 < b2 ? -1 : 1;
    if (a3 != b3) return a3 < b3 ? -1 : 1;
    return 0;
}

static int upd_self_exe_path(char *out, size_t cap) {
    out[0] = '\0';
#ifdef _WIN32
    DWORD n = GetModuleFileNameA(NULL, out, (DWORD)cap);
    return n > 0 && n < (DWORD)cap;
#elif defined(__linux__)
    ssize_t n = readlink("/proc/self/exe", out, cap - 1);
    if (n <= 0 || (size_t)n >= cap) return 0;
    out[n] = '\0';
    return 1;
#elif defined(__APPLE__)
    uint32_t sz = (uint32_t)cap;
    return _NSGetExecutablePath(out, &sz) == 0;
#else
    return 0;
#endif
}

static int upd_copy_file(const char *src, const char *dst) {
    FILE *in = fopen(src, "rb");
    if (!in) return 0;
    FILE *out = fopen(dst, "wb");
    if (!out) { fclose(in); return 0; }
    uint8_t buf[16384];
    size_t n;
    int ok = 1;
    while ((n = fread(buf, 1, sizeof(buf), in)) > 0) {
        if (fwrite(buf, 1, n, out) != n) { ok = 0; break; }
    }
    if (ferror(in)) ok = 0;
    fclose(in);
    if (fclose(out) != 0) ok = 0;
    return ok;
}

static int upd_extract_archive(const char *archive_path, const char *dest_dir, int is_zip,
                               char *err, size_t err_cap) {
    char cmd[2048];
#ifdef _WIN32
    if (is_zip) {
        snprintf(cmd, sizeof(cmd),
                 "powershell -NoProfile -Command \"Expand-Archive -Force -Path '%s' -DestinationPath '%s'\"",
                 archive_path, dest_dir);
    } else {
        snprintf(cmd, sizeof(cmd), "tar -xzf \"%s\" -C \"%s\"", archive_path, dest_dir);
    }
#else
    if (is_zip) {
        snprintf(cmd, sizeof(cmd), "unzip -q -o \"%s\" -d \"%s\"", archive_path, dest_dir);
    } else {
        snprintf(cmd, sizeof(cmd), "tar -xzf \"%s\" -C \"%s\"", archive_path, dest_dir);
    }
#endif
    if (system(cmd) != 0) {
        snprintf(err, err_cap, "failed to extract release archive");
        return 0;
    }
    return 1;
}

static int upd_smoke_test_binary(const char *bin_path) {
    char cmd[1280];
#ifdef _WIN32
    snprintf(cmd, sizeof(cmd), "\"%s\" --version >nul 2>&1", bin_path);
#else
    snprintf(cmd, sizeof(cmd), "\"%s\" --version >/dev/null 2>&1", bin_path);
#endif
    return system(cmd) == 0;
}

/* Atomically replace dst_exe with src_bin, saving backup at dst_exe.bak. */
static int upd_replace_binary(const char *src_bin, const char *dst_exe, int verify_exec,
                              char *err, size_t err_cap) {
    char staged[1152], backup[1152];
    snprintf(staged, sizeof(staged), "%s.new", dst_exe);
    snprintf(backup, sizeof(backup), "%s.bak", dst_exe);

    if (!upd_copy_file(src_bin, staged)) {
        snprintf(err, err_cap, "cannot write staged binary %s (check directory permissions)", staged);
        return 0;
    }
#ifndef _WIN32
    chmod(staged, 0755);
#endif
    if (verify_exec && !upd_smoke_test_binary(staged)) {
        remove(staged);
        snprintf(err, err_cap, "new binary failed '--version' smoke check; update aborted");
        return 0;
    }
    /* Save backup copy of current binary */
    upd_copy_file(dst_exe, backup);
#ifndef _WIN32
    chmod(backup, 0755);
    if (rename(staged, dst_exe) != 0) {
        remove(staged);
        snprintf(err, err_cap, "atomic rename failed replacing %s", dst_exe);
        return 0;
    }
#else
    char old_exe[1152];
    snprintf(old_exe, sizeof(old_exe), "%s.old", dst_exe);
    remove(old_exe);
    if (!MoveFileExA(dst_exe, old_exe, MOVEFILE_REPLACE_EXISTING)) {
        remove(staged);
        snprintf(err, err_cap, "cannot move active binary %s", dst_exe);
        return 0;
    }
    if (!MoveFileExA(staged, dst_exe, MOVEFILE_REPLACE_EXISTING)) {
        MoveFileExA(old_exe, dst_exe, MOVEFILE_REPLACE_EXISTING);
        remove(staged);
        snprintf(err, err_cap, "cannot move new binary into %s", dst_exe);
        return 0;
    }
#endif
    return 1;
}

static int upd_rollback(const char *dst_exe) {
    char backup[1152];
    snprintf(backup, sizeof(backup), "%s.bak", dst_exe);
    FILE *f = fopen(backup, "rb");
    if (!f) {
        fprintf(stderr, "error: no backup found at %s\n", backup);
        return 1;
    }
    fclose(f);
    char err[256] = {0};
    if (!upd_replace_binary(backup, dst_exe, 1, err, sizeof(err))) {
        fprintf(stderr, "error: rollback failed: %s\n", err);
        return 1;
    }
    printf("Rolled back %s from %s\n", dst_exe, backup);
    return 0;
}
