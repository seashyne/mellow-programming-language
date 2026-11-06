/* ZIP fragment 3: the block driver, ZIP container scan, and safe extraction. */

static int pk_zip_inflate(const unsigned char *in, size_t in_size, unsigned char *out,
                          size_t out_size, size_t *written, char *err, size_t err_cap) {
    PkBits bits;
    PkZipHuff literal, distance;
    int fixed_ready = 0;
    size_t position = 0;
    bits.data = in;
    bits.size = in_size;
    bits.bit = 0;
    for (;;) {
        int final_block = pk_bits_read(&bits, 1);
        int type = pk_bits_read(&bits, 2);
        int ok;
        if (final_block < 0 || type < 0) {
            snprintf(err, err_cap, "archive entry is truncated");
            return 0;
        }
        if (type == 0) {
            ok = pk_zip_inflate_stored(&bits, out, out_size, &position, err, err_cap);
        } else if (type == 1) {
            if (!fixed_ready) {
                pk_zip_fixed_trees(&literal, &distance);
                fixed_ready = 1;
            }
            ok = pk_zip_inflate_codes(&bits, &literal, &distance, out, out_size, &position, err, err_cap);
        } else if (type == 2) {
            if (!pk_zip_code_lengths(&bits, &literal, &distance, err, err_cap)) return 0;
            ok = pk_zip_inflate_codes(&bits, &literal, &distance, out, out_size, &position, err, err_cap);
        } else {
            snprintf(err, err_cap, "unsupported deflate block type");
            return 0;
        }
        if (!ok) return 0;
        if (final_block) break;
    }
    *written = position;
    return 1;
}

static int pk_zip_u16(const unsigned char *p) {
    return (int)p[0] | ((int)p[1] << 8);
}

static unsigned long pk_zip_u32(const unsigned char *p) {
    return (unsigned long)p[0] | ((unsigned long)p[1] << 8) |
           ((unsigned long)p[2] << 16) | ((unsigned long)p[3] << 24);
}

/* Mirrors the Python reader: no absolute paths and no parent traversal. */
static int pk_zip_name_is_safe(const char *name) {
    size_t i = 0;
    size_t len;
    if (!name || !name[0]) return 0;
    len = strlen(name);
    if (name[0] == '/' || name[0] == '\\') return 0;
    if (len > 1 && name[1] == ':') return 0;
    while (i < len) {
        size_t start = i;
        while (i < len && name[i] != '/' && name[i] != '\\') ++i;
        if (i - start == 2 && name[start] == '.' && name[start + 1] == '.') return 0;
        if (i < len) ++i;
    }
    return 1;
}

/* Appends the offending entry name to a message that does not carry one. */
static void pk_zip_name_suffix(char *err, size_t err_cap, const char *name) {
    size_t used = strlen(err);
    if (used + strlen(name) + 3 >= err_cap) return;
    snprintf(err + used, err_cap - used, ": %s", name);
}

typedef struct {
    char name[PKG_PATH_MAX];
    unsigned long crc;
    unsigned long packed;
    unsigned long unpacked;
    unsigned long local_offset;
    int method;
} PkZipEntry;

/* Reads one central-directory record and advances offset past it. */
static int pk_zip_read_entry(const unsigned char *data, size_t archive_len, size_t *offset,
                             PkZipEntry *entry, char *err, size_t err_cap) {
    size_t start = *offset;
    int name_len, extra_len, comment_len;
    if (start + 46 > archive_len || pk_zip_u32(data + start) != PK_ZIP_CENTRAL_SIGNATURE) {
        snprintf(err, err_cap, "archive central directory is damaged");
        return 0;
    }
    name_len = pk_zip_u16(data + start + 28);
    extra_len = pk_zip_u16(data + start + 30);
    comment_len = pk_zip_u16(data + start + 32);
    if (name_len <= 0 || name_len >= PKG_PATH_MAX || start + 46 + (size_t)name_len > archive_len) {
        snprintf(err, err_cap, "archive entry name is outside the archive");
        return 0;
    }
    memcpy(entry->name, data + start + 46, (size_t)name_len);
    entry->name[name_len] = '\0';
    entry->method = pk_zip_u16(data + start + 10);
    entry->crc = pk_zip_u32(data + start + 16);
    entry->packed = pk_zip_u32(data + start + 20);
    entry->unpacked = pk_zip_u32(data + start + 24);
    entry->local_offset = pk_zip_u32(data + start + 42);
    *offset = start + 46 + (size_t)name_len + (size_t)extra_len + (size_t)comment_len;
    return 1;
}

static int pk_zip_entry_is_supported(const PkZipEntry *entry, char *err, size_t err_cap) {
    char last = entry->name[strlen(entry->name) - 1];
    if (last == '/' || last == '\\') return 2;
    if (!pk_zip_name_is_safe(entry->name)) {
        snprintf(err, err_cap, "unsafe archive entry: %s", entry->name);
        return 0;
    }
    if (entry->method != 0 && entry->method != 8) {
        snprintf(err, err_cap, "unsupported zip compression method %d: %s",
                 entry->method, entry->name);
        return 0;
    }
    if (entry->unpacked > PK_ZIP_MAX_ENTRY) {
        snprintf(err, err_cap, "archive entry is too large: %s", entry->name);
        return 0;
    }
    return 1;
}

static int pk_zip_write_entry(const char *root, const PkZipEntry *entry,
                              const unsigned char *data, size_t data_len,
                              char *err, size_t err_cap) {
    char path[PKG_PATH_MAX];
    char parent[PKG_PATH_MAX];
    if (snprintf(path, sizeof path, "%s/%s", root, entry->name) >= (int)sizeof path) {
        snprintf(err, err_cap, "archive entry path is too long: %s", entry->name);
        return 0;
    }
    pk_slashes(path);
    pk_dirname(path, parent, sizeof parent);
    if (!pk_mkdirs(parent)) {
        snprintf(err, err_cap, "could not create directory: %s", parent);
        return 0;
    }
    if (!pk_write_file(path, (const char *)data, data_len)) {
        snprintf(err, err_cap, "could not write archive entry: %s", path);
        return 0;
    }
    return 1;
}

static int pk_zip_entry_body(const unsigned char *data, size_t archive_len,
                             const PkZipEntry *entry, unsigned char **body,
                             char *err, size_t err_cap) {
    size_t start = (size_t)entry->local_offset;
    int lnlen, lelen;
    *body = NULL;
    if (start + 30 > archive_len || pk_zip_u32(data + start) != PK_ZIP_LOCAL_SIGNATURE) {
        snprintf(err, err_cap, "archive entry has no local header: %s", entry->name);
        return 0;
    }
    lnlen = pk_zip_u16(data + start + 26);
    lelen = pk_zip_u16(data + start + 28);
    start += (size_t)30 + (size_t)lnlen + (size_t)lelen;
    if (entry->packed > archive_len || start + entry->packed > archive_len) {
        snprintf(err, err_cap, "archive entry data is outside the archive: %s", entry->name);
        return 0;
    }
    *body = (unsigned char *)malloc((size_t)entry->unpacked + 1u);
    if (!*body) {
        snprintf(err, err_cap, "out of memory while unpacking archive entry");
        return 0;
    }
    if (entry->method == 0) {
        if (entry->packed != entry->unpacked) {
            snprintf(err, err_cap, "stored archive entry size is inconsistent: %s", entry->name);
            free(*body);
            *body = NULL;
            return 0;
        }
        memcpy(*body, data + start, (size_t)entry->unpacked);
        return 1;
    }
    {
        size_t written = 0;
        if (!pk_zip_inflate(data + start, (size_t)entry->packed, *body, (size_t)entry->unpacked,
                            &written, err, err_cap)) {
            pk_zip_name_suffix(err, err_cap, entry->name);
            free(*body);
            *body = NULL;
            return 0;
        }
        if (written != (size_t)entry->unpacked) {
            snprintf(err, err_cap, "archive entry inflated to %lu of %lu bytes: %s",
                     (unsigned long)written, entry->unpacked, entry->name);
            free(*body);
            *body = NULL;
            return 0;
        }
    }
    return 1;
}

static int pk_zip_find_eocd(const unsigned char *data, size_t archive_len, long *record,
                            char *err, size_t err_cap) {
    size_t scan, lowest;
    *record = -1;
    if (archive_len < 22) {
        snprintf(err, err_cap, "archive is too small to be an mpkg");
        return 0;
    }
    scan = archive_len - 22;
    lowest = archive_len > PK_ZIP_EOCD_SCAN_WINDOW ? archive_len - PK_ZIP_EOCD_SCAN_WINDOW : 0;
    for (;;) {
        if (pk_zip_u32(data + scan) == PK_ZIP_EOCD_SIGNATURE) {
            *record = (long)scan;
            return 1;
        }
        if (scan == lowest) break;
        --scan;
    }
    snprintf(err, err_cap, "archive has no end-of-central-directory record");
    return 0;
}

/* The central directory is fully validated before any file reaches disk. */
static int pk_zip_scan(const unsigned char *data, size_t archive_len, size_t offset, int total,
                       char *err, size_t err_cap) {
    PkZipEntry entry;
    int index;
    for (index = 0; index < total; ++index) {
        int ok;
        if (!pk_zip_read_entry(data, archive_len, &offset, &entry, err, err_cap)) return 0;
        ok = pk_zip_entry_is_supported(&entry, err, err_cap);
        if (ok == 0) return 0;
    }
    return 1;
}

static int pk_zip_extract(const char *archive, size_t archive_len, const char *root,
                          int *files_written, char *err, size_t err_cap) {
    const unsigned char *data = (const unsigned char *)archive;
    long record = -1;
    size_t offset;
    unsigned long directory_offset;
    int total, index, entries = 0;

    if (!pk_zip_find_eocd(data, archive_len, &record, err, err_cap)) return 0;
    total = pk_zip_u16(data + (size_t)record + 10);
    directory_offset = pk_zip_u32(data + (size_t)record + 16);
    if (total == 0xffff || directory_offset == 0xfffffffful) {
        snprintf(err, err_cap, "zip64 archives are not supported");
        return 0;
    }
    offset = (size_t)directory_offset;
    if (!pk_zip_scan(data, archive_len, offset, total, err, err_cap)) return 0;
    for (index = 0; index < total; ++index) {
        PkZipEntry entry;
        unsigned char *body = NULL;
        int ok;
        if (!pk_zip_read_entry(data, archive_len, &offset, &entry, err, err_cap)) return 0;
        ok = pk_zip_entry_is_supported(&entry, err, err_cap);
        if (ok != 1) continue;
        if (!pk_zip_entry_body(data, archive_len, &entry, &body, err, err_cap)) return 0;
        if (pk_crc32(body, (size_t)entry.unpacked) != entry.crc) {
            snprintf(err, err_cap, "archive entry failed its crc check: %s", entry.name);
            free(body);
            return 0;
        }
        if (!pk_zip_write_entry(root, &entry, body, (size_t)entry.unpacked, err, err_cap)) {
            free(body);
            return 0;
        }
        free(body);
        ++entries;
    }
    if (files_written) *files_written = entries;
    return 1;
}
