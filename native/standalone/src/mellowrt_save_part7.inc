/* Save fragment 7: the per-app device secret, slot listing, and file IO. */

typedef struct {
    char **items;
    size_t len;
    size_t cap;
} SvNames;

static void sv_names_free(SvNames *names) {
    size_t i;
    for (i = 0; i < names->len; ++i) free(names->items[i]);
    free(names->items);
    names->items = NULL;
    names->len = names->cap = 0;
}

static int sv_names_push(SvNames *names, const char *text, size_t len) {
    char *copy;
    if (names->len >= names->cap) {
        size_t cap = names->cap ? names->cap * 2 : 8;
        char **items = (char **)realloc(names->items, cap * sizeof(char *));
        if (!items) return 0;
        names->items = items;
        names->cap = cap;
    }
    copy = (char *)malloc(len + 1);
    if (!copy) return 0;
    if (len) memcpy(copy, text, len);
    copy[len] = '\0';
    names->items[names->len++] = copy;
    return 1;
}

static int sv_names_cmp(const void *a, const void *b) {
    return strcmp(*(char *const *)a, *(char *const *)b);
}

static int sv_read_file(const char *path, unsigned char **out, size_t *out_len) {
    FILE *f = fopen(path, "rb");
    unsigned char *buf;
    long size;
    size_t got;
    if (!f) return 0;
    if (fseek(f, 0, SEEK_END) != 0) { fclose(f); return 0; }
    size = ftell(f);
    if (size < 0 || fseek(f, 0, SEEK_SET) != 0) { fclose(f); return 0; }
    buf = (unsigned char *)malloc((size_t)size + 1);
    if (!buf) { fclose(f); return 0; }
    got = fread(buf, 1, (size_t)size, f);
    fclose(f);
    if (got != (size_t)size) { free(buf); return 0; }
    buf[size] = 0;
    *out = buf;
    *out_len = (size_t)size;
    return 1;
}

static int sv_write_atomic(const char *path, const unsigned char *data, size_t len) {
    char tmp[SV_PATH_MAX];
    FILE *f;
    int n = snprintf(tmp, sizeof tmp, "%s.tmp", path);
    if (n <= 0 || (size_t)n >= sizeof tmp) return 0;
    f = fopen(tmp, "wb");
    if (!f) return 0;
    if (len && fwrite(data, 1, len, f) != len) { fclose(f); remove(tmp); return 0; }
    if (fclose(f) != 0) { remove(tmp); return 0; }
    remove(path);
    if (rename(tmp, path) != 0) { remove(tmp); return 0; }
    return 1;
}

static int sv_device_secret(MellowSaveState *st, const char *base, char *err, size_t err_cap) {
    char path[SV_PATH_MAX], tmp[SV_PATH_MAX];
    unsigned char buf[64];
    FILE *f;
    size_t got;
    if (st->secret_ready) return 1;
    if (!sv_join(path, sizeof path, base, ".device_secret")) goto fail;
    f = fopen(path, "rb");
    if (f) {
        got = fread(buf, 1, sizeof buf, f);
        fclose(f);
        if (got >= 32) {
            memcpy(st->device_secret, buf, 32);
            st->secret_ready = 1;
            return 1;
        }
    }
    if (!sv_random_bytes(st->device_secret, 32)) goto fail;
    if (!sv_join(tmp, sizeof tmp, base, ".device_secret.tmp")) goto fail;
    f = fopen(tmp, "wb");
    if (!f) goto fail;
    if (fwrite(st->device_secret, 1, 32, f) != 32) { fclose(f); remove(tmp); goto fail; }
    if (fclose(f) != 0) { remove(tmp); goto fail; }
#ifndef _WIN32
    chmod(tmp, 0600);
#endif
    remove(path);
    if (rename(tmp, path) != 0) { remove(tmp); goto fail; }
    st->secret_ready = 1;
    return 1;
fail:
    sv_error(err, err_cap, "SAVE_SECRET: cannot access the device secret");
    return 0;
}

static int sv_list_slots(MellowSaveState *st, SvNames *out) {
    memset(out, 0, sizeof *out);
    if (!st->dir[0] || !sv_is_dir(st->dir)) return 1;
#ifdef _WIN32
    {
        char pattern[SV_PATH_MAX];
        WIN32_FIND_DATAA entry;
        HANDLE handle;
        if (!sv_join(pattern, sizeof pattern, st->dir, "*")) return 0;
        handle = FindFirstFileA(pattern, &entry);
        if (handle == INVALID_HANDLE_VALUE) return 1;
        do {
            size_t n = strlen(entry.cFileName);
            if (entry.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
            if (n <= 5 || strcmp(entry.cFileName + n - 5, ".msav") != 0) continue;
            if (!sv_names_push(out, entry.cFileName, n - 5)) { FindClose(handle); sv_names_free(out); return 0; }
        } while (FindNextFileA(handle, &entry));
        FindClose(handle);
    }
#else
    {
        DIR *dp = opendir(st->dir);
        struct dirent *entry;
        if (!dp) return 1;
        while ((entry = readdir(dp)) != NULL) {
            size_t n = strlen(entry->d_name);
            if (n <= 5 || strcmp(entry->d_name + n - 5, ".msav") != 0) continue;
            if (!sv_names_push(out, entry->d_name, n - 5)) { closedir(dp); sv_names_free(out); return 0; }
        }
        closedir(dp);
    }
#endif
    if (out->len > 1) qsort(out->items, out->len, sizeof(char *), sv_names_cmp);
    if (st->slots_max > 0 && out->len > (size_t)st->slots_max) {
        size_t i;
        for (i = (size_t)st->slots_max; i < out->len; ++i) free(out->items[i]);
        out->len = (size_t)st->slots_max;
    }
    return 1;
}

/* Resolve the app directory, create it, and load the device secret. */
static int sv_prepare(MellowSaveState *st, char *err, size_t err_cap) {
    char root[SV_PATH_MAX], app[160], base[SV_PATH_MAX];
    if (st->dir[0] && st->secret_ready) return 1;
    if (!st->app_id[0]) {
        sv_error(err, err_cap, "SAVE_NOT_INITIALIZED: call save_init(app_id=\"...\") first");
        return 0;
    }
    if (!sv_data_root(root, sizeof root)) {
        sv_error(err, err_cap, "SAVE_SECRET: cannot resolve the user data directory");
        return 0;
    }
    sv_app_name(st->app_id, app, sizeof app);
    if (!sv_join(base, sizeof base, root, app) || !sv_join(st->dir, sizeof st->dir, base, "saves")) {
        sv_error(err, err_cap, "SAVE_SECRET: save path is too long");
        return 0;
    }
    if (!sv_mkdirs(st->dir)) {
        sv_error(err, err_cap, "SAVE_SECRET: cannot create the save directory");
        return 0;
    }
    return sv_device_secret(st, base, err, err_cap);
}
