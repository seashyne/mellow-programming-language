/* Save fragment 6: data-root resolution and the app/slot name rules. */

static int sv_join(char *out, size_t cap, const char *a, const char *b) {
    int n = snprintf(out, cap, "%s/%s", a, b);
    return n > 0 && (size_t)n < cap;
}

static int sv_is_dir(const char *path) {
    struct stat st;
#ifdef S_ISDIR
    return stat(path, &st) == 0 && S_ISDIR(st.st_mode);
#elif defined(S_IFDIR)
    return stat(path, &st) == 0 && (st.st_mode & S_IFDIR) != 0;
#elif defined(_S_IFDIR)
    return stat(path, &st) == 0 && (st.st_mode & _S_IFDIR) != 0;
#else
    return 0;
#endif
}

static int sv_mkdirs(const char *path) {
    char buf[SV_PATH_MAX];
    size_t i, n = strlen(path);
    if (!n || n >= sizeof buf) return 0;
    memcpy(buf, path, n + 1);
    i = (n > 2 && buf[1] == ':') ? 3 : 1;
    for (; i < n; ++i) {
        if (buf[i] == '/' || buf[i] == '\\') {
            char save = buf[i];
            buf[i] = '\0';
            if (!sv_is_dir(buf) && SV_MKDIR(buf) != 0 && !sv_is_dir(buf)) return 0;
            buf[i] = save;
        }
    }
    return sv_is_dir(buf) || SV_MKDIR(buf) == 0 || sv_is_dir(buf);
}

/* MELLOW_DATA_HOME overrides the platform data root, which is what lets a
 * test or an offline box point saves at a directory it owns. */
static int sv_data_root(char *out, size_t cap) {
    const char *env = getenv("MELLOW_DATA_HOME");
    const char *home;
    int n;
    if (env && *env) {
        n = snprintf(out, cap, "%s", env);
        return n > 0 && (size_t)n < cap;
    }
#ifdef _WIN32
    env = getenv("APPDATA");
    if (!env || !*env) env = getenv("LOCALAPPDATA");
    if (env && *env) {
        n = snprintf(out, cap, "%s", env);
        return n > 0 && (size_t)n < cap;
    }
    home = getenv("USERPROFILE");
    if (!home || !*home) home = getenv("HOME");
    if (!home || !*home) return 0;
    n = snprintf(out, cap, "%s/AppData/Roaming", home);
#elif defined(__APPLE__)
    home = getenv("HOME");
    if (!home || !*home) return 0;
    n = snprintf(out, cap, "%s/Library/Application Support", home);
#else
    env = getenv("XDG_DATA_HOME");
    if (env && *env) {
        n = snprintf(out, cap, "%s", env);
        return n > 0 && (size_t)n < cap;
    }
    home = getenv("HOME");
    if (!home || !*home) return 0;
    n = snprintf(out, cap, "%s/.local/share", home);
#endif
    return n > 0 && (size_t)n < cap;
}

/* Bytes above ASCII are kept so a non-ASCII app id survives the same way the
 * reference's Unicode-aware isalnum keeps it. */
static void sv_app_name(const char *app_id, char *out, size_t cap) {
    const char *src = (app_id && *app_id) ? app_id : "mellow.app";
    size_t i, n = 0, start = 0, end;
    for (i = 0; src[i] && n + 1 < cap; ++i) {
        unsigned char c = (unsigned char)src[i];
        if (isalnum(c) || c == '-' || c == '_' || c == '.' || c >= 0x80u) out[n++] = (char)c;
    }
    out[n] = '\0';
    while (out[start] == '.') start++;
    end = n;
    while (end > start && out[end - 1] == '.') end--;
    if (end == start) { snprintf(out, cap, "mellow.app"); return; }
    memmove(out, out + start, end - start);
    out[end - start] = '\0';
}

static void sv_slot_name(const char *slot, char *out, size_t cap) {
    char raw[256];
    const char *src = (slot && *slot) ? slot : "slot1";
    const char *base;
    size_t n = strlen(src), start, end, i, w = 0;
    if (n >= sizeof raw) n = sizeof raw - 1;
    memcpy(raw, src, n);
    raw[n] = '\0';
    start = 0;
    end = n;
    while (start < end && isspace((unsigned char)raw[start])) start++;
    while (end > start && isspace((unsigned char)raw[end - 1])) end--;
    while (start < end && raw[start] == '"') start++;
    while (end > start && raw[end - 1] == '"') end--;
    while (start < end && raw[start] == '\'') start++;
    while (end > start && raw[end - 1] == '\'') end--;
    base = raw + start;
    for (i = start; i < end; ++i)
        if (raw[i] == '/' || raw[i] == '\\') base = raw + i + 1;
    for (i = 0; base + i < raw + end && w + 1 < sizeof raw; ++i) {
        unsigned char c = (unsigned char)base[i];
        if (isalnum(c) || c == '-' || c == '_') raw[w++] = (char)c;
    }
    raw[w] = '\0';
    if (!w) snprintf(out, cap, "slot1.msav");
    else snprintf(out, cap, "%s.msav", raw);
}

static void sv_error(char *err, size_t cap, const char *text) {
    if (err && cap) snprintf(err, cap, "%s", text);
}
