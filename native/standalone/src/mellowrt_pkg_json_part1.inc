/* ── writer (Python json.dumps(indent=2, ensure_ascii=False) shape) ──────── */

static void pj_write_indent(FILE *fp, int indent) {
    int i;
    for (i = 0; i < indent; ++i) fputc(' ', fp);
}

static void pj_write_string(FILE *fp, const char *text) {
    const unsigned char *p = (const unsigned char *)(text ? text : "");
    fputc('"', fp);
    for (; *p; ++p) {
        switch (*p) {
        case '"': fputs("\\\"", fp); break;
        case '\\': fputs("\\\\", fp); break;
        case '\n': fputs("\\n", fp); break;
        case '\r': fputs("\\r", fp); break;
        case '\t': fputs("\\t", fp); break;
        case '\b': fputs("\\b", fp); break;
        case '\f': fputs("\\f", fp); break;
        default:
            if (*p < 0x20) fprintf(fp, "\\u%04x", (unsigned)*p);
            else fputc((int)*p, fp);
        }
    }
    fputc('"', fp);
}

static void pj_write_pretty(FILE *fp, const PjValue *value, int indent) {
    size_t i;
    if (!value) {
        fputs("null", fp);
        return;
    }
    switch (value->type) {
    case PJ_NULL: fputs("null", fp); break;
    case PJ_BOOL: fputs(value->boolean ? "true" : "false", fp); break;
    case PJ_NUMBER:
        if (value->number == (double)(long long)value->number)
            fprintf(fp, "%lld", (long long)value->number);
        else
            fprintf(fp, "%.17g", value->number);
        break;
    case PJ_STRING: pj_write_string(fp, value->string); break;
    case PJ_ARRAY:
        if (!value->count) {
            fputs("[]", fp);
            break;
        }
        fputs("[\n", fp);
        for (i = 0; i < value->count; ++i) {
            pj_write_indent(fp, indent + 2);
            pj_write_pretty(fp, value->items[i], indent + 2);
            if (i + 1 < value->count) fputc(',', fp);
            fputc('\n', fp);
        }
        pj_write_indent(fp, indent);
        fputc(']', fp);
        break;
    case PJ_OBJECT:
        if (!value->count) {
            fputs("{}", fp);
            break;
        }
        fputs("{\n", fp);
        for (i = 0; i < value->count; ++i) {
            pj_write_indent(fp, indent + 2);
            pj_write_string(fp, value->keys[i]);
            fputs(": ", fp);
            pj_write_pretty(fp, value->items[i], indent + 2);
            if (i + 1 < value->count) fputc(',', fp);
            fputc('\n', fp);
        }
        pj_write_indent(fp, indent);
        fputc('}', fp);
        break;
    }
}

static int pj_save(const char *path, const PjValue *value) {
    FILE *fp = fopen(path, "wb");
    if (!fp) return 0;
    pj_write_pretty(fp, value, 0);
    fputc('\n', fp);
    return fclose(fp) == 0;
}

/* ── tree edits and the compact form the registry payloads use ──────────── */

/* Replaces key's value, or appends when the key is new. Takes ownership. */
static int pj_obj_put(PjValue *object, const char *key, PjValue *child) {
    size_t i;
    if (!object || object->type != PJ_OBJECT || !key || !child) return 0;
    for (i = 0; i < object->count; ++i) {
        if (strcmp(object->keys[i], key)) continue;
        pj_free(object->items[i]);
        object->items[i] = child;
        return 1;
    }
    return pj_obj_set(object, key, child);
}

static int pj_obj_del(PjValue *object, const char *key) {
    size_t i;
    if (!object || object->type != PJ_OBJECT || !key) return 0;
    for (i = 0; i < object->count; ++i) {
        if (strcmp(object->keys[i], key)) continue;
        pj_free(object->items[i]);
        free(object->keys[i]);
        if (i + 1 < object->count) {
            memmove(object->keys + i, object->keys + i + 1, sizeof(char *) * (object->count - i - 1));
            memmove(object->items + i, object->items + i + 1,
                    sizeof(PjValue *) * (object->count - i - 1));
        }
        object->count--;
        return 1;
    }
    return 0;
}

static void pj_dump_string(const char *text, PkgBuf *out) {
    const unsigned char *p = (const unsigned char *)(text ? text : "");
    pk_buf_putc(out, '"');
    for (; *p; ++p) {
        switch (*p) {
        case '"': pk_buf_puts(out, "\\\""); break;
        case '\\': pk_buf_puts(out, "\\\\"); break;
        case '\n': pk_buf_puts(out, "\\n"); break;
        case '\r': pk_buf_puts(out, "\\r"); break;
        case '\t': pk_buf_puts(out, "\\t"); break;
        default:
            if (*p < 0x20) {
                char escape[8];
                snprintf(escape, sizeof escape, "\\u%04x", (unsigned)*p);
                pk_buf_puts(out, escape);
            } else {
                pk_buf_putc(out, (char)*p);
            }
        }
    }
    pk_buf_putc(out, '"');
}

static void pj_dump(const PjValue *value, PkgBuf *out);

/* json.dumps(obj, separators=(",", ":")) - what a request body wants. */
static void pj_dump(const PjValue *value, PkgBuf *out) {
    size_t i;
    if (!value) {
        pk_buf_puts(out, "null");
        return;
    }
    switch (value->type) {
    case PJ_NULL: pk_buf_puts(out, "null"); break;
    case PJ_BOOL: pk_buf_puts(out, value->boolean ? "true" : "false"); break;
    case PJ_NUMBER:
        if (value->number == (double)(long long)value->number) {
            char text[32];
            snprintf(text, sizeof text, "%lld", (long long)value->number);
            pk_buf_puts(out, text);
        } else {
            char text[40];
            snprintf(text, sizeof text, "%.17g", value->number);
            pk_buf_puts(out, text);
        }
        break;
    case PJ_STRING: pj_dump_string(value->string, out); break;
    case PJ_ARRAY:
        pk_buf_putc(out, '[');
        for (i = 0; i < value->count; ++i) {
            if (i) pk_buf_putc(out, ',');
            pj_dump(value->items[i], out);
        }
        pk_buf_putc(out, ']');
        break;
    case PJ_OBJECT:
        pk_buf_putc(out, '{');
        for (i = 0; i < value->count; ++i) {
            if (i) pk_buf_putc(out, ',');
            pj_dump_string(value->keys[i], out);
            pk_buf_putc(out, ':');
            pj_dump(value->items[i], out);
        }
        pk_buf_putc(out, '}');
        break;
    }
}
