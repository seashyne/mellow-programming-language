/* CLI front-end for `mellow update` / `mellow self-update` / `mellow upgrade`. */

static void upd_usage(void) {
    printf(
        "Mellow Self-Updater (current: v%s)\n\n"
        "Usage:\n"
        "  mellow update [options]\n"
        "  mellow self-update [options]\n\n"
        "Options:\n"
        "  --check             Check for a newer version without installing\n"
        "  --version <ver>     Install a specific version (e.g. 3.11.0 or v3.11.0)\n"
        "  --force             Reinstall even if already on the target version\n"
        "  --rollback          Restore previous binary from <mellow>.bak\n"
        "  --repo <owner/repo> GitHub repo (default: seashyne/mellow-programming-language)\n"
        "  --url <base_url>    Custom release base URL (or MELLOW_UPDATE_URL)\n"
        "  --target <target>   Override platform target (linux-x64, macos-arm64, ...)\n"
        "  --skip-verify       Skip SHA-256 checksum verification\n"
        "  -h, --help          Show this help\n",
        MELLOW_VERSION_STR);
}

static void upd_cleanup_dir(const char *dir) {
    char cmd[1280];
#ifdef _WIN32
    snprintf(cmd, sizeof(cmd), "rmdir /s /q \"%s\" >nul 2>&1", dir);
#else
    snprintf(cmd, sizeof(cmd), "rm -rf \"%s\"", dir);
#endif
    if (system(cmd) != 0) {}
}

int mellow_update_cli(int argc, char **argv) {
    int check_only = 0, force = 0, rollback = 0, skip_verify = 0;
    const char *req_version = NULL;
    const char *repo = getenv("MELLOW_UPDATE_REPO");
    const char *base_url = getenv("MELLOW_UPDATE_URL");
    const char *target = upd_detect_target();

    if (!repo || !repo[0]) repo = "seashyne/mellow-programming-language";

    for (int i = 2; i < argc; ++i) {
        if (!strcmp(argv[i], "-h") || !strcmp(argv[i], "--help")) { upd_usage(); return 0; }
        else if (!strcmp(argv[i], "--check")) check_only = 1;
        else if (!strcmp(argv[i], "--force")) force = 1;
        else if (!strcmp(argv[i], "--rollback")) rollback = 1;
        else if (!strcmp(argv[i], "--skip-verify")) skip_verify = 1;
        else if (!strcmp(argv[i], "--version") && i + 1 < argc) req_version = argv[++i];
        else if (!strncmp(argv[i], "--version=", 10)) req_version = argv[i] + 10;
        else if (!strcmp(argv[i], "--repo") && i + 1 < argc) repo = argv[++i];
        else if (!strncmp(argv[i], "--repo=", 7)) repo = argv[i] + 7;
        else if (!strcmp(argv[i], "--url") && i + 1 < argc) base_url = argv[++i];
        else if (!strncmp(argv[i], "--url=", 6)) base_url = argv[i] + 6;
        else if (!strcmp(argv[i], "--target") && i + 1 < argc) target = argv[++i];
        else if (!strncmp(argv[i], "--target=", 9)) target = argv[i] + 9;
        else {
            fprintf(stderr, "error: unknown flag '%s' for mellow update\n", argv[i]);
            return 2;
        }
    }

    char self_exe[1024] = {0};
    if (!upd_self_exe_path(self_exe, sizeof(self_exe))) {
        fprintf(stderr, "error: cannot determine path to running mellow executable\n");
        return 1;
    }

    if (rollback) return upd_rollback(self_exe);

    if (!upd_valid_target(target)) {
        fprintf(stderr, "error: unsupported target '%s'\n", target ? target : "(null)");
        return 1;
    }

    /* 1. Resolve target version (either explicit --version or query latest release) */
    char ver[64] = {0};
    char err[512] = {0};
    if (req_version && req_version[0]) {
        const char *v = (req_version[0] == 'v' || req_version[0] == 'V') ? req_version + 1 : req_version;
        if (!upd_valid_version(v)) {
            fprintf(stderr, "error: invalid version '%s'\n", req_version);
            return 1;
        }
        snprintf(ver, sizeof(ver), "%s", v);
    } else {
        char latest_url[1024];
        if (base_url && base_url[0]) {
            size_t bl = strlen(base_url);
            while (bl > 0 && base_url[bl - 1] == '/') bl--;
            snprintf(latest_url, sizeof(latest_url), "%.*s/releases/latest", (int)bl, base_url);
        } else {
            snprintf(latest_url, sizeof(latest_url), "https://api.github.com/repos/%s/releases/latest", repo);
        }
        char *body = NULL;
        size_t body_len = 0;
        int ok = upd_http_get(latest_url, &body, &body_len, err, sizeof(err));
        if (!ok && (!base_url || !base_url[0]) && strstr(err, "HTTP 404")) {
            char tags_url[1024];
            snprintf(tags_url, sizeof(tags_url), "https://api.github.com/repos/%s/tags?per_page=1", repo);
            ok = upd_http_get(tags_url, &body, &body_len, err, sizeof(err));
        }
        if (!ok) {
            fprintf(stderr, "error: failed to check latest release: %s\n", err);
            return 1;
        }
        char tag[64] = {0};
        int found = upd_json_string(body, "tag_name", tag, sizeof(tag)) ||
                    upd_json_string(body, "version", tag, sizeof(tag)) ||
                    upd_json_string(body, "name", tag, sizeof(tag));
        free(body);
        if (!found) {
            fprintf(stderr, "error: release metadata did not contain tag_name or version\n");
            return 1;
        }
        const char *v = (tag[0] == 'v' || tag[0] == 'V') ? tag + 1 : tag;
        if (!upd_valid_version(v)) {
            fprintf(stderr, "error: invalid release tag '%s'\n", tag);
            return 1;
        }
        snprintf(ver, sizeof(ver), "%s", v);
    }

    int cmp = upd_compare_semver(MELLOW_VERSION_STR, ver);
    if (check_only) {
        if (cmp < 0) {
            printf("Update available: v%s -> v%s (%s)\n", MELLOW_VERSION_STR, ver, target);
            printf("Run 'mellow update' to install.\n");
        } else if (cmp == 0) {
            printf("Mellow v%s is already up to date (%s).\n", MELLOW_VERSION_STR, target);
        } else {
            printf("Current Mellow v%s is newer than latest release v%s (%s).\n",
                   MELLOW_VERSION_STR, ver, target);
        }
        return 0;
    }

    if (cmp >= 0 && !force && !req_version) {
        printf("Mellow v%s is already up to date.\n", MELLOW_VERSION_STR);
        return 0;
    }

    /* 2. Download archive and optional SHA256SUMS into temporary staging directory */
    int is_zip = (strcmp(target, "windows-x64") == 0);
    const char *ext = is_zip ? "zip" : "tar.gz";
    char asset[160], sums_asset[160], dl_url[1024], sums_url[1024];
    snprintf(asset, sizeof(asset), "mellow-%s-%s.%s", ver, target, ext);
    snprintf(sums_asset, sizeof(sums_asset), "mellow-%s-%s.SHA256SUMS", ver, target);

    if (base_url && base_url[0]) {
        size_t bl = strlen(base_url);
        while (bl > 0 && base_url[bl - 1] == '/') bl--;
        snprintf(dl_url, sizeof(dl_url), "%.*s/releases/download/v%s/%s", (int)bl, base_url, ver, asset);
        snprintf(sums_url, sizeof(sums_url), "%.*s/releases/download/v%s/%s", (int)bl, base_url, ver, sums_asset);
    } else {
        snprintf(dl_url, sizeof(dl_url), "https://github.com/%s/releases/download/v%s/%s", repo, ver, asset);
        snprintf(sums_url, sizeof(sums_url), "https://github.com/%s/releases/download/v%s/%s", repo, ver, sums_asset);
    }

    char stage_dir[512], archive_path[1024];
#ifdef _WIN32
    const char *tmp = getenv("TEMP");
    snprintf(stage_dir, sizeof(stage_dir), "%s\\mellow_upd_%lu", tmp ? tmp : ".", (unsigned long)GetCurrentProcessId());
    CreateDirectoryA(stage_dir, NULL);
    snprintf(archive_path, sizeof(archive_path), "%s\\%s", stage_dir, asset);
#else
    snprintf(stage_dir, sizeof(stage_dir), "/tmp/mellow_upd_%ld", (long)getpid());
    mkdir(stage_dir, 0700);
    snprintf(archive_path, sizeof(archive_path), "%s/%s", stage_dir, asset);
#endif

    printf("Downloading Mellow v%s (%s)...\n", ver, target);
    if (!upd_download_file(dl_url, archive_path, err, sizeof(err))) {
        upd_cleanup_dir(stage_dir);
        fprintf(stderr, "error: download failed: %s\n", err);
        return 1;
    }

    /* 3. Verify SHA-256 checksum */
    if (!skip_verify) {
        char *sums_body = NULL;
        size_t sums_len = 0;
        if (!upd_http_get(sums_url, &sums_body, &sums_len, err, sizeof(err))) {
            upd_cleanup_dir(stage_dir);
            fprintf(stderr, "error: checksum download failed (%s); pass --skip-verify to bypass\n", err);
            return 1;
        }
        char expected_hex[65] = {0}, actual_hex[65] = {0};
        int parsed = upd_parse_sha256sums(sums_body, asset, expected_hex);
        free(sums_body);
        if (!parsed || !upd_sha256_file(archive_path, actual_hex)) {
            upd_cleanup_dir(stage_dir);
            fprintf(stderr, "error: could not compute or parse SHA-256 checksum\n");
            return 1;
        }
        if (strcmp(expected_hex, actual_hex) != 0) {
            upd_cleanup_dir(stage_dir);
            fprintf(stderr, "error: SHA-256 mismatch!\n  expected: %s\n  actual:   %s\n",
                    expected_hex, actual_hex);
            return 1;
        }
        printf("Verified SHA-256: %s\n", actual_hex);
    }

    /* 4. Extract archive and locate new binary */
    if (!upd_extract_archive(archive_path, stage_dir, is_zip, err, sizeof(err))) {
        upd_cleanup_dir(stage_dir);
        fprintf(stderr, "error: %s\n", err);
        return 1;
    }

    const char *bin_name = is_zip ? "mellow.exe" : "mellow";
    const char *rt_name = is_zip ? "mellowrt.exe" : "mellowrt";
    char new_bin[1024], new_rt[1024];
    snprintf(new_bin, sizeof(new_bin), "%s/mellow-%s-%s/bin/%s", stage_dir, ver, target, bin_name);
    snprintf(new_rt, sizeof(new_rt), "%s/mellow-%s-%s/bin/%s", stage_dir, ver, target, rt_name);

    FILE *check_f = fopen(new_bin, "rb");
    if (!check_f) {
        snprintf(new_bin, sizeof(new_bin), "%s/bin/%s", stage_dir, bin_name);
        check_f = fopen(new_bin, "rb");
    }
    if (!check_f) {
        upd_cleanup_dir(stage_dir);
        fprintf(stderr, "error: extracted archive did not contain bin/%s\n", bin_name);
        return 1;
    }
    fclose(check_f);

    /* 5. Smoke-test and atomically swap binary (with backup) */
    if (!upd_replace_binary(new_bin, self_exe, 1, err, sizeof(err))) {
        upd_cleanup_dir(stage_dir);
        fprintf(stderr, "error: %s\n", err);
        return 1;
    }

    /* Also update sibling mellowrt if present both in archive and next to mellow */
    FILE *rt_f = fopen(new_rt, "rb");
    if (rt_f) {
        fclose(rt_f);
        char sibling_rt[1024];
        snprintf(sibling_rt, sizeof(sibling_rt), "%s", self_exe);
        char *slash = strrchr(sibling_rt, '/');
#ifdef _WIN32
        char *bslash = strrchr(sibling_rt, '\\');
        if (bslash && (!slash || bslash > slash)) slash = bslash;
#endif
        if (slash) {
            snprintf(slash + 1, sizeof(sibling_rt) - (size_t)(slash + 1 - sibling_rt), "%s", rt_name);
            FILE *ex = fopen(sibling_rt, "rb");
            if (ex) {
                fclose(ex);
                upd_replace_binary(new_rt, sibling_rt, 0, err, sizeof(err));
            }
        }
    }

    upd_cleanup_dir(stage_dir);
    printf("Updated Mellow: v%s -> v%s (%s)\n", MELLOW_VERSION_STR, ver, self_exe);
    printf("Backup saved at %s.bak (run 'mellow update --rollback' to revert)\n", self_exe);
    return 0;
}
