/* Package import expansion and file reader helpers for mellowc.
 * Extracted from mellowc_part3.inc so every module stays < 300 lines. */

static char *read_text_file(const char *path) {
    FILE *f;
    long size;
    char *source;
    if (!path) return NULL;
    f = fopen(path, "rb");
    if (!f) return NULL;
    if (fseek(f, 0, SEEK_END) != 0) { fclose(f); return NULL; }
    size = ftell(f);
    if (size < 0) { fclose(f); return NULL; }
    if (fseek(f, 0, SEEK_SET) != 0) { fclose(f); return NULL; }
    source = (char *)calloc((size_t)size + 1u, 1u);
    if (!source) { fclose(f); return NULL; }
    if (fread(source, 1, (size_t)size, f) != (size_t)size) {
        free(source);
        fclose(f);
        return NULL;
    }
    fclose(f);
    return source;
}

static int path_already_imported(char imported[][1024], int imported_count, const char *path) {
    for (int i = 0; i < imported_count; ++i)
        if (strcmp(imported[i], path) == 0) return 1;
    return 0;
}

static int append_text(char **out, size_t *len, size_t *cap, const char *text) {
    size_t n = strlen(text);
    if (*len + n + 2u > *cap) {
        size_t next = *cap ? *cap * 2u : 4096u;
        while (*len + n + 2u > next) next *= 2u;
        char *grown = (char *)realloc(*out, next);
        if (!grown) return 0;
        *out = grown;
        *cap = next;
    }
    memcpy(*out + *len, text, n);
    *len += n;
    if (*len == 0 || (*out)[*len - 1] != '\n') (*out)[(*len)++] = '\n';
    (*out)[*len] = '\0';
    return 1;
}

static int expand_package_imports_into(
    const char *source, const char *source_name, int depth,
    char imported[][1024], int *imported_count,
    char **out, size_t *out_len, size_t *out_cap
) {
    const char *p = source, *start = source;
    if (depth > 8) return 1;
    while (1) {
        if (*p == '\n' || *p == '\0') {
            size_t n = (size_t)(p - start);
            char line[512], module[128];
            if (n >= sizeof(line)) n = sizeof(line) - 1;
            memcpy(line, start, n);
            line[n] = '\0';
            if (parse_import_module_name(line, module, sizeof(module)) && !line_module_is_builtin(module)) {
                char resolved[1024];
                if (mellowrt_resolve_package_entry(source_name, module, resolved, sizeof(resolved)) &&
                    !path_already_imported(imported, *imported_count, resolved) &&
                    *imported_count < 32) {
                    snprintf(imported[*imported_count], 1024, "%s", resolved);
                    (*imported_count)++;
                    char *pkg_source = read_text_file(resolved);
                    if (pkg_source) {
                        int ok = expand_package_imports_into(pkg_source, resolved, depth + 1,
                                                             imported, imported_count, out, out_len, out_cap);
                        free(pkg_source);
                        if (!ok) return 0;
                    }
                }
            }
            if (*p == '\0') break;
            start = p + 1;
        }
        p++;
    }
    return append_text(out, out_len, out_cap, source);
}

static char *expand_package_imports_with_offset(const char *source, const char *source_name, int *out_prefix_lines) {
    char imported[32][1024];
    int imported_count = 0;
    char *out = NULL;
    size_t out_len = 0, out_cap = 0;
    if (out_prefix_lines) *out_prefix_lines = 0;
    memset(imported, 0, sizeof(imported));
    if (!expand_package_imports_into(source, source_name, 0, imported, &imported_count, &out, &out_len, &out_cap)) {
        free(out);
        return NULL;
    }
    if (out && out_prefix_lines && source) {
        size_t slen = strlen(source);
        size_t body_len = slen;
        if (slen == 0 || source[slen - 1] != '\n') body_len = slen + 1;
        if (out_len >= body_len && (slen == 0 || memcmp(out + (out_len - body_len), source, slen) == 0)) {
            size_t pref_bytes = out_len - body_len;
            int lines = 0;
            for (size_t i = 0; i < pref_bytes; ++i) if (out[i] == '\n') lines++;
            *out_prefix_lines = lines;
        }
    }
    return out;
}
