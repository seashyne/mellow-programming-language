/* ── remote publish: archive the tree, then hand it to the registry ─────── */

#define PK_PUBLISH_TEXT_CAP 131072

static const char *pk_remote_failure(const PjValue *root, const char *fallback) {
    const char *error = root ? pj_str(root, "error", NULL) : NULL;
    if (error) return error;
    if (!root || !pj_bool(root, "ok", 1)) return fallback;
    return NULL;
}

/* Path.read_text() universal newlines: CRLF and a lone CR both become LF. */
static void pk_text_to_lf(PkgBuf *buf) {
    size_t i, j = 0;
    if (!buf->ptr) return;
    for (i = 0; i < buf->len; ++i) {
        if (buf->ptr[i] == '\r') {
            buf->ptr[j++] = '\n';
            if (i + 1 < buf->len && buf->ptr[i + 1] == '\n') ++i;
        } else {
            buf->ptr[j++] = buf->ptr[i];
        }
    }
    buf->len = j;
    buf->ptr[j] = '\0';
}

/* build_package_archive() reads the document files into the manifest. */
static int pk_publish_embed_text(PjValue *manifest, const char *dir, const char *field,
                                 const char *const *candidates) {
    char path[PKG_PATH_MAX];
    PkgBuf data = {0};
    size_t i;
    int found = 0;
    if (pj_obj_get(manifest, field)) return 1;
    for (i = 0; candidates[i]; ++i) {
        pk_join(path, sizeof path, dir, candidates[i]);
        if (!pk_exists(path) || pk_isdir(path)) continue;
        if (!pk_read_file(path, &data)) return 0;
        found = 1;
        break;
    }
    if (!found) return 1;
    pk_text_to_lf(&data);
    if (data.len > PK_PUBLISH_TEXT_CAP) data.len = PK_PUBLISH_TEXT_CAP;
    if (data.ptr) data.ptr[data.len] = '\0';
    if (!pj_obj_put(manifest, field, pj_new_string(data.ptr ? data.ptr : ""))) {
        pk_buf_free(&data);
        return 0;
    }
    pk_buf_free(&data);
    return 1;
}

/* split_namespace(canonical_package_name(name))[0]: "@owner/pkg" -> "owner". */
static void pk_namespace_owner(const char *name, char *out, size_t cap) {
    char canonical[160];
    const char *slash;
    out[0] = '\0';
    pk_normalize_name(name, canonical, sizeof canonical);
    if (canonical[0] != '@') return;
    slash = strchr(canonical, '/');
    if (!slash || slash == canonical + 1) return;
    snprintf(out, cap, "%.*s", (int)(slash - canonical - 1), canonical + 1);
}

static int pk_remote_publish(PkgCtx *ctx, const char *dir, const char *registry, const char *token,
                             PjValue **out, char *err, size_t err_cap, char *hint, size_t hint_cap) {
    static const char *const readme_names[] = {"README.md", "README.txt", "README", NULL};
    static const char *const changelog_names[] = {"CHANGELOG.md", "CHANGES.md", "CHANGELOG.txt", NULL};
    PkgManifest manifest;
    PjValue *tree;
    PjValue *body = NULL;
    PkgBuf archive = {0};
    PkgBuf encoded = {0};
    PkgBuf payload = {0};
    char source[PKG_PATH_MAX];
    char owner[128];
    char probe[PKG_ERR_CAP];
    char sha_hex[65];
    *out = NULL;
    if (hint && hint_cap) hint[0] = '\0';
    if (!token || !*token) {
        snprintf(err, err_cap, "missing publish token for registry %s", registry);
        snprintf(hint, hint_cap, "use `mellow login --token <token>` or set MELLOW_PUBLISH_TOKEN");
        return 0;
    }
    pk_resolve_path(ctx->cwd, dir, source, sizeof source);
    if (!pk_manifest_read_dir(source, &manifest, err, err_cap)) return 0;
    tree = pk_manifest_json(&manifest, 0);
    if (!tree) {
        snprintf(err, err_cap, "out of memory while reading the package manifest");
        return 0;
    }
    if (!pk_publish_embed_text(tree, source, "readme", readme_names) ||
        !pk_publish_embed_text(tree, source, "changelog", changelog_names)) {
        snprintf(err, err_cap, "out of memory while reading the package documents");
        pj_free(tree);
        return 0;
    }
    pk_namespace_owner(manifest.name, owner, sizeof owner);
    if (owner[0]) {
        PjValue *who = NULL;
        probe[0] = '\0';
        if (pk_remote_whoami(registry, token, &who, probe, sizeof probe) && pk_auth_ok(who)) {
            const char *user = pj_str(who, "username", "");
            if (user[0] && strcmp(user, owner)) {
                snprintf(err, err_cap, "namespace ownership mismatch: @%s", owner);
                snprintf(hint, hint_cap, "logged in as %s", user);
                pj_free(who);
                pj_free(tree);
                return 0;
            }
        }
        pj_free(who);
    }
    if (!pk_zip_archive(source, &archive, sha_hex, err, err_cap)) {
        pj_free(tree);
        return 0;
    }
    pk_buf_puts(&payload, "{\"manifest\":");
    pj_dump(tree, &payload);
    pj_free(tree);
    pk_buf_puts(&payload, ",\"filename\":\"package.mpkg\",\"archive_b64\":");
    pk_base64((const unsigned char *)(archive.ptr ? archive.ptr : ""), archive.len, &encoded);
    pk_buf_putc(&payload, '"');
    pk_buf_put(&payload, encoded.ptr ? encoded.ptr : "", encoded.len);
    pk_buf_putc(&payload, '"');
    pk_buf_free(&encoded);
    pk_buf_puts(&payload, ",\"sha256\":\"");
    pk_buf_puts(&payload, sha_hex);
    pk_buf_puts(&payload, "\"}");
    pk_buf_free(&archive);
    if (!payload.ptr) {
        snprintf(err, err_cap, "out of memory while building the publish request");
        return 0;
    }
    if (!pk_remote_auth("POST", registry, "/api/v1/packages/publish", token, payload.ptr,
                        &body, err, err_cap)) {
        pk_buf_free(&payload);
        return 0;
    }
    pk_buf_free(&payload);
    {
        const char *failure = pk_remote_failure(body, "publish failed");
        if (failure) {
            const char *detail = pj_str(body, "detail", NULL);
            snprintf(err, err_cap, "%s", failure);
            if (detail && hint && hint_cap) snprintf(hint, hint_cap, "%s", detail);
            pj_free(body);
            return 0;
        }
    }
    *out = body;
    return 1;
}
