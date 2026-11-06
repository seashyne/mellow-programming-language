/* ── remote archives: cache, download, digest check ──────────────────────── */

static void pk_cache_slug(const char *name, char *out, size_t cap) {
    char normalized[128];
    const char *p;
    size_t used = 0;
    pk_normalize_name(name, normalized, sizeof normalized);
    for (p = normalized; *p && used + 4 < cap; ++p) {
        const char *replacement = NULL;
        if (*p == '/') replacement = "__";
        else if (*p == '@') replacement = "at_";
        if (replacement) {
            while (*replacement) out[used++] = *replacement++;
        } else out[used++] = *p;
    }
    out[used] = '\0';
}

/* Mirrors the Python cache layout: <config>/cache/packages/<slug>/<version>.mpkg */
static int pk_cache_archive_path(const char *name, const char *version, char *out, size_t cap) {
    char dir[PKG_PATH_MAX];
    char group[PKG_PATH_MAX];
    char slug[128];
    char folder[PKG_PATH_MAX];
    if (!pk_config_dir(dir, sizeof dir)) return 0;
    if (!pk_join(group, sizeof group, dir, "cache/packages")) return 0;
    pk_cache_slug(name, slug, sizeof slug);
    if (!pk_join(folder, sizeof folder, group, slug)) return 0;
    if (snprintf(out, cap, "%s/%s.mpkg", folder, version) >= (int)cap) return 0;
    pk_slashes(out);
    return 1;
}

static void pk_remote_version_list(const PjValue *meta, PkgList *versions) {
    const PjValue *list = pj_obj_get(meta, "versions");
    size_t i;
    if (list && list->type == PJ_ARRAY) {
        for (i = 0; i < list->count; ++i) {
            const PjValue *item = list->items[i];
            if (item && item->type == PJ_STRING && item->string && *item->string)
                pk_list_push(versions, item->string);
        }
    }
    if (!versions->count) {
        const char *latest = pj_str(meta, "latest", NULL);
        if (latest && *latest) pk_list_push(versions, latest);
    }
}

static void pk_remote_request_path(PkgBuf *path, const char *name, const char *suffix,
                                   const char *version) {
    pk_buf_puts(path, "/api/v1/packages/");
    pk_url_quote_path(name, path);
    if (suffix) pk_buf_puts(path, suffix);
    if (version) pk_url_quote_path(version, path);
}

static int pk_remote_digest(const char *registry, const char *token, const char *name,
                            const char *version, char *expected, size_t cap,
                            char *err, size_t err_cap) {
    PkgBuf path = {0};
    PjValue *detail;
    const char *value;
    size_t i;
    expected[0] = '\0';
    pk_remote_request_path(&path, name, "/versions/", version);
    detail = path.ptr ? pk_remote_json(registry, path.ptr, token, err, err_cap) : NULL;
    pk_buf_free(&path);
    if (!detail) return 0;
    value = pj_str(detail, "sha256", NULL);
    if (!value || !*value) value = pj_str(detail, "archive_sha256", NULL);
    if (value) snprintf(expected, cap, "%s", value);
    pj_free(detail);
    for (i = 0; expected[i]; ++i)
        if (expected[i] >= 'A' && expected[i] <= 'Z') expected[i] += (char)('a' - 'A');
    return 1;
}

/* The registry answers "package not found: …" and "version not found: …".
   The installer turns those into 2 so the caller can report the local miss. */
static int pk_remote_absent(const char *err) {
    return strstr(err, "not found") ? 2 : 0;
}

/* Downloads the archive the registry serves for name@spec, cache-first.
   Returns 1 with the bytes in raw, 2 when the registry has no such package,
   or 0 with err set for every other failure. */
static int pk_remote_fetch(PkgCtx *ctx, const char *name, const char *spec, char *resolved,
                           size_t resolved_cap, PkgBuf *raw, char *sha256, size_t sha_cap,
                           char *err, size_t err_cap) {
    const char *registry = ctx->registry[0] ? ctx->registry : pk_registry_url(NULL);
    const char *token = pk_registry_token(registry);
    PkgBuf path = {0};
    PjValue *meta;
    PkgList versions = {0};
    char chosen[64];
    char expected[65];
    char actual[65];
    char cache_path[PKG_PATH_MAX];
    int ok = 0;

    resolved[0] = '\0';
    chosen[0] = '\0';
    expected[0] = '\0';
    if (sha_cap < 65) {
        snprintf(err, err_cap, "digest buffer is too small");
        return 0;
    }
    sha256[0] = '\0';

    pk_remote_request_path(&path, name, NULL, NULL);
    meta = path.ptr ? pk_remote_json(registry, path.ptr, token, err, err_cap) : NULL;
    pk_buf_free(&path);
    if (!meta) return pk_remote_absent(err);
    pk_remote_version_list(meta, &versions);
    if (spec && *spec) {
        if (!pk_choose_version(&versions, spec, chosen, sizeof chosen))
            snprintf(err, err_cap, "no version of %s matches %s", name, spec);
    } else {
        snprintf(chosen, sizeof chosen, "%s", pj_str(meta, "latest", ""));
        if (!chosen[0] && versions.count)
            snprintf(chosen, sizeof chosen, "%s", versions.items[versions.count - 1]);
        if (!chosen[0]) snprintf(err, err_cap, "package has no versions: %s", name);
    }
    pj_free(meta);
    pk_list_free(&versions);
    if (!chosen[0]) {
        if (!err[0])
            snprintf(err, err_cap, "no version of %s matches %s", name, spec ? spec : "latest");
        return 0;
    }

    if (!pk_remote_digest(registry, token, name, chosen, expected, sizeof expected, err, err_cap))
        return pk_remote_absent(err);

    if (pk_cache_archive_path(name, chosen, cache_path, sizeof cache_path)) {
        PkgBuf cached = {0};
        if (pk_read_file(cache_path, &cached)) {
            pk_sha256_hex(cached.ptr, cached.len, actual);
            if (!expected[0] || !strcmp(actual, expected)) {
                *raw = cached;
                cached.ptr = NULL;
            }
            pk_buf_free(&cached);
        }
    }
    if (!raw->ptr) {
        pk_remote_request_path(&path, name, "/download/", chosen);
        if (!path.ptr) {
            snprintf(err, err_cap, "out of memory while building registry query");
            return 0;
        }
        ok = pk_remote_bytes(registry, path.ptr, token, raw, err, err_cap);
        pk_buf_free(&path);
        if (!ok) return pk_remote_absent(err);
        if (pk_cache_archive_path(name, chosen, cache_path, sizeof cache_path)) {
            char parent[PKG_PATH_MAX];
            pk_dirname(cache_path, parent, sizeof parent);
            if (pk_mkdirs(parent)) pk_write_file(cache_path, raw->ptr, raw->len);
        }
    }
    pk_sha256_hex(raw->ptr, raw->len, actual);
    if (expected[0] && strcmp(actual, expected)) {
        snprintf(err, err_cap, "package checksum mismatch: expected %s, got %s", expected, actual);
        pk_buf_free(raw);
        return 0;
    }
    snprintf(sha256, sha_cap, "%s", actual);
    snprintf(resolved, resolved_cap, "%s", chosen);
    return 1;
}
