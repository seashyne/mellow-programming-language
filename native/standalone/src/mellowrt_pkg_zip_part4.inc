/* ── writer: the stored-entry .mpkg a publish request sends ─────────────── */

#define PK_ZIP_MAX_ARCHIVE (64u * 1024u * 1024u)
#define PK_ZIP_DOS_DATE 0x0021u  /* 1980-01-01: archives a rebuild reproduces */

typedef struct {
    PkgBuf parts;
    PkgBuf central;
    unsigned long count;
} PkZipWriter;

static void pk_zip_put_u16(PkgBuf *out, unsigned value) {
    char bytes[2];
    bytes[0] = (char)(value & 0xffu);
    bytes[1] = (char)((value >> 8) & 0xffu);
    pk_buf_put(out, bytes, 2);
}

static void pk_zip_put_u32(PkgBuf *out, unsigned long value) {
    char bytes[4];
    bytes[0] = (char)(value & 0xffu);
    bytes[1] = (char)((value >> 8) & 0xffu);
    bytes[2] = (char)((value >> 16) & 0xffu);
    bytes[3] = (char)((value >> 24) & 0xffu);
    pk_buf_put(out, bytes, 4);
}

static int pk_zip_name_is_utf8(const char *name) {
    const unsigned char *p;
    for (p = (const unsigned char *)name; *p; ++p) {
        if (*p >= 0x80u) return 1;
    }
    return 0;
}

/* Stored entries only: readers accept method 0 without a decompressor, and
   the publish payload is bounded by the archive cap rather than by ratio. */
static int pk_zip_writer_add(PkZipWriter *w, const char *name,
                             const unsigned char *data, size_t len) {
    unsigned long crc = pk_crc32(data, len);
    unsigned flags = pk_zip_name_is_utf8(name) ? 0x0800u : 0u;
    size_t name_len = strlen(name);
    unsigned long offset;
    if (name_len > 0xffffu || len > PK_ZIP_MAX_ARCHIVE) return 0;
    if (w->parts.len + name_len + len + 30u > PK_ZIP_MAX_ARCHIVE) return 0;
    if (w->central.len + name_len + 46u > PK_ZIP_MAX_ARCHIVE) return 0;
    offset = (unsigned long)w->parts.len;
    pk_zip_put_u32(&w->parts, PK_ZIP_LOCAL_SIGNATURE);
    pk_zip_put_u16(&w->parts, 20u);
    pk_zip_put_u16(&w->parts, flags);
    pk_zip_put_u16(&w->parts, 0u);
    pk_zip_put_u16(&w->parts, 0u);
    pk_zip_put_u16(&w->parts, PK_ZIP_DOS_DATE);
    pk_zip_put_u32(&w->parts, crc);
    pk_zip_put_u32(&w->parts, (unsigned long)len);
    pk_zip_put_u32(&w->parts, (unsigned long)len);
    pk_zip_put_u16(&w->parts, (unsigned)name_len);
    pk_zip_put_u16(&w->parts, 0u);
    pk_buf_put(&w->parts, name, name_len);
    pk_buf_put(&w->parts, (const char *)data, len);
    pk_zip_put_u32(&w->central, PK_ZIP_CENTRAL_SIGNATURE);
    pk_zip_put_u16(&w->central, 20u);
    pk_zip_put_u16(&w->central, 20u);
    pk_zip_put_u16(&w->central, flags);
    pk_zip_put_u16(&w->central, 0u);
    pk_zip_put_u16(&w->central, 0u);
    pk_zip_put_u16(&w->central, PK_ZIP_DOS_DATE);
    pk_zip_put_u32(&w->central, crc);
    pk_zip_put_u32(&w->central, (unsigned long)len);
    pk_zip_put_u32(&w->central, (unsigned long)len);
    pk_zip_put_u16(&w->central, (unsigned)name_len);
    pk_zip_put_u16(&w->central, 0u);
    pk_zip_put_u16(&w->central, 0u);
    pk_zip_put_u16(&w->central, 0u);
    pk_zip_put_u16(&w->central, 0u);
    pk_zip_put_u32(&w->central, (0644ul << 16));
    pk_zip_put_u32(&w->central, offset);
    pk_buf_put(&w->central, name, name_len);
    w->count++;
    return 1;
}

static int pk_zip_writer_finish(PkZipWriter *w, PkgBuf *out) {
    unsigned long central_offset = (unsigned long)w->parts.len;
    unsigned long central_size = (unsigned long)w->central.len;
    if (w->parts.len + w->central.len + 22u > PK_ZIP_MAX_ARCHIVE) return 0;
    pk_buf_put(out, w->parts.ptr ? w->parts.ptr : "", w->parts.len);
    pk_buf_put(out, w->central.ptr ? w->central.ptr : "", w->central.len);
    pk_zip_put_u32(out, PK_ZIP_EOCD_SIGNATURE);
    pk_zip_put_u16(out, 0u);
    pk_zip_put_u16(out, 0u);
    pk_zip_put_u16(out, (unsigned)w->count);
    pk_zip_put_u16(out, (unsigned)w->count);
    pk_zip_put_u32(out, central_size);
    pk_zip_put_u32(out, central_offset);
    pk_zip_put_u16(out, 0u);
    return out->ptr != NULL;
}

static void pk_zip_writer_free(PkZipWriter *w) {
    if (!w) return;
    pk_buf_free(&w->parts);
    pk_buf_free(&w->central);
}

/* What build_package_archive() leaves out of the tree. */
static int pk_zip_ignored_name(const char *name) {
    static const char *ignored[] = {
        ".git", ".pytest_cache", "__pycache__", ".DS_Store", ".mellow_aliases.json",
        ".mellow_imports.json", ".mellow_runtime.json", "mellow.lock"
    };
    size_t i;
    for (i = 0; i < sizeof ignored / sizeof ignored[0]; ++i) {
        if (!strcmp(name, ignored[i])) return 1;
    }
    return 0;
}

static int pk_zip_walk(PkZipWriter *w, const char *root, const char *prefix,
                       int depth, char *err, size_t err_cap) {
    PkgList dirs = {0};
    PkgList files = {0};
    char full[PKG_PATH_MAX];
    char name[PKG_PATH_MAX];
    char next[PKG_PATH_MAX];
    PkgBuf data = {0};
    int i;
    int ok = 1;
    if (depth > PKG_MAX_DEPTH) {
        snprintf(err, err_cap, "package tree is nested too deeply: %s", root);
        return 0;
    }
    pk_list_dir(root, 0, &files);
    pk_list_dir(root, 1, &dirs);
    for (i = 0; i < files.count && ok; ++i) {
        if (pk_zip_ignored_name(files.items[i])) continue;
        pk_join(full, sizeof full, root, files.items[i]);
        if (prefix && *prefix) snprintf(name, sizeof name, "%s/%s", prefix, files.items[i]);
        else snprintf(name, sizeof name, "%s", files.items[i]);
        if (!pk_read_file(full, &data)) {
            snprintf(err, err_cap, "could not read %s", full);
            ok = 0;
            break;
        }
        if (!pk_zip_writer_add(w, name, (const unsigned char *)(data.ptr ? data.ptr : ""),
                               data.len)) {
            snprintf(err, err_cap, "archive is too large or holds too many files");
            ok = 0;
        }
        pk_buf_free(&data);
    }
    for (i = 0; i < dirs.count && ok; ++i) {
        if (pk_zip_ignored_name(dirs.items[i])) continue;
        pk_join(full, sizeof full, root, dirs.items[i]);
        if (prefix && *prefix) snprintf(next, sizeof next, "%s/%s", prefix, dirs.items[i]);
        else snprintf(next, sizeof next, "%s", dirs.items[i]);
        ok = pk_zip_walk(w, full, next, depth + 1, err, err_cap);
    }
    pk_list_free(&files);
    pk_list_free(&dirs);
    return ok;
}

/* build_package_archive(): the whole tree, minus what the reader would refuse. */
static int pk_zip_archive(const char *dir, PkgBuf *out, char *sha_hex, char *err, size_t err_cap) {
    PkZipWriter writer;
    int ok = 1;
    memset(&writer, 0, sizeof writer);
    if (!pk_isdir(dir)) {
        snprintf(err, err_cap, "package directory not found: %s", dir);
        return 0;
    }
    if (!pk_zip_walk(&writer, dir, "", 0, err, err_cap)) ok = 0;
    if (ok && !pk_zip_writer_finish(&writer, out)) {
        snprintf(err, err_cap, "archive is too large to publish");
        ok = 0;
    }
    pk_zip_writer_free(&writer);
    if (!ok) {
        pk_buf_free(out);
        return 0;
    }
    if (!out->ptr) out->len = 0;
    pk_sha256_hex(out->ptr ? out->ptr : "", out->len, sha_hex);
    return 1;
}
