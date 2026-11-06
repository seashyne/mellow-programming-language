/* ── config writes and the auth endpoints ───────────────────────────────── */

/* Trims the trailing slashes the registry keys never keep, as Python's
   get_registry_url()/set_registry() do. */
static void pk_url_trim(char *url) {
    size_t len = strlen(url);
    while (len > 0 && url[len - 1] == '/') url[--len] = '\0';
}

static int pk_config_default(PjValue *cfg, const char *key, const char *value) {
    if (pj_obj_get(cfg, key)) return 1;
    return pj_obj_set(cfg, key, pj_new_string(value));
}

/* load_config(): the file, or a fresh object with the three keys Python adds. */
static int pk_config_load(PjValue **out, char *err, size_t cap) {
    char path[PKG_PATH_MAX];
    PkgBuf data = {0};
    PjValue *cfg = NULL;
    PjValue *auth;
    *out = NULL;
    if (pk_config_file(path, sizeof path) && pk_read_file(path, &data) && data.ptr) {
        cfg = pj_parse(data.ptr, data.len);
        if (cfg && cfg->type != PJ_OBJECT) {
            pj_free(cfg);
            cfg = NULL;
        }
    }
    pk_buf_free(&data);
    if (!cfg) cfg = pj_new(PJ_OBJECT);
    if (!cfg) {
        snprintf(err, cap, "out of memory while reading the registry config");
        return 0;
    }
    /* The three defaults land in load_config()'s setdefault order, so a fresh
       file matches the bytes Python writes. */
    auth = pj_obj_get(cfg, "auth");
    if (auth && auth->type != PJ_OBJECT) pj_obj_del(cfg, "auth");
    if (!pk_config_default(cfg, "registry", PKG_DEFAULT_REGISTRY) ||
        (!pj_obj_get(cfg, "auth") && !pj_obj_set(cfg, "auth", pj_new(PJ_OBJECT))) ||
        !pk_config_default(cfg, "default_scope", "public")) {
        pj_free(cfg);
        snprintf(err, cap, "out of memory while reading the registry config");
        return 0;
    }
    *out = cfg;
    return 1;
}

static int pk_config_save(PjValue *cfg, char *err, size_t cap) {
    char dir[PKG_PATH_MAX];
    char path[PKG_PATH_MAX];
    if (!pk_config_dir(dir, sizeof dir) || !pk_config_file(path, sizeof path)) {
        snprintf(err, cap, "no writable config directory: set MELLOW_CONFIG_DIR");
        return 0;
    }
    if (!pk_mkdirs(dir)) {
        snprintf(err, cap, "could not create %s", dir);
        return 0;
    }
    if (!pj_save(path, cfg)) {
        snprintf(err, cap, "could not write %s", path);
        return 0;
    }
    return 1;
}

static int pk_config_set_registry(const char *url, char *out, size_t cap, char *err, size_t ecap) {
    PjValue *cfg;
    if (!url || !*url) {
        snprintf(err, ecap, "registry url is required");
        return 0;
    }
    if (!pk_config_load(&cfg, err, ecap)) return 0;
    snprintf(out, cap, "%s", url);
    pk_url_trim(out);
    pj_obj_put(cfg, "registry", pj_new_string(out));
    if (!pk_config_save(cfg, err, ecap)) {
        pj_free(cfg);
        return 0;
    }
    pj_free(cfg);
    return 1;
}

static int pk_config_set_token(const char *registry, const char *token, char *err, size_t cap) {
    PjValue *cfg;
    PjValue *auth;
    char key[PKG_PATH_MAX];
    if (!token || !*token) {
        snprintf(err, cap, "a token is required");
        return 0;
    }
    if (!pk_config_load(&cfg, err, cap)) return 0;
    auth = pj_obj_get(cfg, "auth");
    if (!auth || auth->type != PJ_OBJECT) {
        pj_free(cfg);
        snprintf(err, cap, "the registry config has no auth map");
        return 0;
    }
    snprintf(key, sizeof key, "%s", registry ? registry : "");
    pk_url_trim(key);
    pj_obj_put(auth, key, pj_new_string(token));
    if (!pk_config_save(cfg, err, cap)) {
        pj_free(cfg);
        return 0;
    }
    pj_free(cfg);
    return 1;
}

static int pk_config_clear_token(const char *registry, char *err, size_t cap) {
    PjValue *cfg;
    PjValue *auth;
    char key[PKG_PATH_MAX];
    if (!pk_config_load(&cfg, err, cap)) return 0;
    auth = pj_obj_get(cfg, "auth");
    snprintf(key, sizeof key, "%s", registry ? registry : "");
    pk_url_trim(key);
    if (auth && auth->type == PJ_OBJECT) pj_obj_del(auth, key);
    if (!pk_config_save(cfg, err, cap)) {
        pj_free(cfg);
        return 0;
    }
    pj_free(cfg);
    return 1;
}

/* ── auth requests: any status with a json body is parsed, as Python does ─ */

static int pk_remote_auth(const char *method, const char *registry, const char *path,
                          const char *token, const char *payload, PjValue **out,
                          char *err, size_t cap) {
    char url[PKG_PATH_MAX * 2];
    PkgBuf body = {0};
    int status = 0;
    *out = NULL;
    if (strlen(registry) + strlen(path) >= sizeof url) {
        snprintf(err, cap, "registry url is too long");
        return 0;
    }
    snprintf(url, sizeof url, "%s%s", registry, path);
    if (!pk_net_request(method, url, token, payload, &body, &status, err, cap)) {
        pk_buf_free(&body);
        return 0;
    }
    *out = pj_parse(body.ptr ? body.ptr : "", body.len);
    if (!*out) {
        snprintf(err, cap, "registry returned http %d with a non-json body", status);
        pk_buf_free(&body);
        return 0;
    }
    pk_buf_free(&body);
    return 1;
}

/* _normalize_auth_probe(): ok is only implied by a username without an error. */
static int pk_auth_ok(const PjValue *root) {
    const PjValue *value;
    if (!root) return 0;
    value = pj_obj_get(root, "ok");
    if (value && value->type == PJ_BOOL) return value->boolean;
    if (pj_obj_get(root, "error")) return 0;
    return pj_str(root, "username", NULL) ? 1 : 0;
}

static int pk_remote_whoami(const char *registry, const char *token, PjValue **out,
                            char *err, size_t cap) {
    return pk_remote_auth("GET", registry, "/api/v1/auth/whoami", token, NULL, out, err, cap);
}

static int pk_remote_login(const char *registry, const char *username, const char *password,
                           PjValue **out, char *err, size_t cap) {
    PkgBuf payload = {0};
    int ok;
    pk_buf_puts(&payload, "{\"username\":");
    pj_dump_string(username, &payload);
    pk_buf_puts(&payload, ",\"password\":");
    pj_dump_string(password, &payload);
    pk_buf_puts(&payload, "}");
    if (!payload.ptr) {
        snprintf(err, cap, "out of memory while building the login request");
        return 0;
    }
    ok = pk_remote_auth("POST", registry, "/api/v1/auth/login", NULL, payload.ptr, out, err, cap);
    pk_buf_free(&payload);
    return ok;
}
