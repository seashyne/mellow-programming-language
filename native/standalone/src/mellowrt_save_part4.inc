/* Save fragment 4: canonical JSON emission, matching json.dumps with
 * ensure_ascii=False and the compact (",", ":") separators. */

#define SV_JSON_MAX_DEPTH 128

static int sv_json_write(SvBuf *b, const MValue *v, int depth);

static void sv_json_scalar_text(SvBuf *b, const MValue *v) {
    char num[64];
    switch (v->tag) {
    case MVAL_NONE: sv_buf_put(b, "null", 4); break;
    case MVAL_BOOL: sv_buf_put(b, v->as.boolean ? "true" : "false", v->as.boolean ? 4 : 5); break;
    case MVAL_I64:
        snprintf(num, sizeof num, "%lld", (long long)v->as.i64);
        sv_buf_put(b, num, strlen(num));
        break;
    case MVAL_F64:
        sv_fmt_double(v->as.f64, num, sizeof num);
        sv_buf_put(b, num, strlen(num));
        break;
    default: break;
    }
}

/* The reference stringifies non-string dict keys before quoting them. */
static int sv_json_key(SvBuf *b, const MValue *k) {
    SvBuf tmp;
    memset(&tmp, 0, sizeof tmp);
    if (k->tag == MVAL_STR) {
        sv_json_string(b, k->as.str.ptr ? k->as.str.ptr : "", k->as.str.len);
        return !b->failed;
    }
    if (k->tag != MVAL_NONE && k->tag != MVAL_BOOL && k->tag != MVAL_I64 && k->tag != MVAL_F64)
        return 0;
    sv_json_scalar_text(&tmp, k);
    if (!tmp.failed) sv_json_string(b, tmp.data ? tmp.data : "", tmp.len);
    free(tmp.data);
    return !b->failed;
}

static int sv_json_write(SvBuf *b, const MValue *v, int depth) {
    size_t i;
    if (b->failed) return 0;
    if (depth > SV_JSON_MAX_DEPTH) return 0;
    switch (v->tag) {
    case MVAL_NONE:
    case MVAL_BOOL:
    case MVAL_I64:
    case MVAL_F64:
        sv_json_scalar_text(b, v);
        return !b->failed;
    case MVAL_STR:
        sv_json_string(b, v->as.str.ptr ? v->as.str.ptr : "", v->as.str.len);
        return !b->failed;
    case MVAL_LIST:
        sv_buf_char(b, '[');
        for (i = 0; i < v->as.list.len; ++i) {
            if (i) sv_buf_char(b, ',');
            if (!sv_json_write(b, &v->as.list.items[i], depth + 1)) return 0;
        }
        sv_buf_char(b, ']');
        return !b->failed;
    case MVAL_MAP:
        sv_buf_char(b, '{');
        for (i = 0; i < v->as.map.len; ++i) {
            if (i) sv_buf_char(b, ',');
            if (!sv_json_key(b, &v->as.map.keys[i])) return 0;
            sv_buf_char(b, ':');
            if (!sv_json_write(b, &v->as.map.values[i], depth + 1)) return 0;
        }
        sv_buf_char(b, '}');
        return !b->failed;
    default:
        return 0;
    }
}

static int sv_json_dumps(const MValue *v, char **out, size_t *out_len) {
    SvBuf b;
    memset(&b, 0, sizeof b);
    if (!sv_json_write(&b, v, 0)) { free(b.data); return 0; }
    if (b.failed || !b.data) { free(b.data); return 0; }
    *out = b.data;
    *out_len = b.len;
    return 1;
}
