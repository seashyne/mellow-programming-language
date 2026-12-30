/* std.data fragment 2: streaming JSONL lines and RFC4180 CSV records. */

static int std_data_line_reserve(StdDataStream *stream, size_t need) {
    char *grown;
    size_t cap;
    if (need <= stream->line_cap) return 1;
    cap = stream->line_cap ? stream->line_cap : 256;
    while (cap < need) cap *= 2;
    if (cap > DATA_MAX_RECORD_BYTES + 2) cap = DATA_MAX_RECORD_BYTES + 2;
    grown = (char *)realloc(stream->line_buf, cap);
    if (!grown) return 0;
    stream->line_buf = grown;
    stream->line_cap = cap;
    return 1;
}

/* Python opens text files with universal newlines, so CRLF and lone CR both
 * count as one line break. Reads incrementally from stream->fp and rejects
 * lines exceeding DATA_MAX_RECORD_BYTES before allocating unbounded memory. */
static int std_data_next_line(MellowRuntimeContext *ctx, StdDataStream *stream,
                              const char **line, size_t *line_len, size_t *raw_len,
                              int *has_line) {
    size_t len = 0;
    int got_any = 0, got_nl = 0;
    char c;
    *has_line = 0;
    while (std_data_get_char(stream, &c)) {
        got_any = 1;
        if (c == '\n') {
            got_nl = 1;
            break;
        }
        if (c == '\r') {
            char next;
            if (std_data_peek_char(stream, &next) && next == '\n') {
                std_data_get_char(stream, &next);
            } else if (stream->io_err) {
                return std_data_error(ctx, "data: read error");
            }
            got_nl = 1;
            break;
        }
        if (len >= DATA_MAX_RECORD_BYTES) {
            return std_data_error(ctx, "JSONL record too large at line %lld", stream->line_no + 1);
        }
        if (!std_data_line_reserve(stream, len + 2)) {
            return std_data_error(ctx, "data: out of memory");
        }
        stream->line_buf[len++] = c;
    }
    if (stream->io_err) return std_data_error(ctx, "data: read error");
    if (!got_any) return 1;
    if (!std_data_line_reserve(stream, len + 1)) {
        return std_data_error(ctx, "data: out of memory");
    }
    stream->line_buf[len] = '\0';
    *line = stream->line_buf;
    *line_len = len;
    *raw_len = len + (got_nl ? 1u : 0u);
    *has_line = 1;
    return 1;
}

static int std_data_strip(const char **text, size_t *len) {
    size_t start = 0, end = *len;
    while (start < end && std_space((*text)[start])) ++start;
    while (end > start && std_space((*text)[end - 1])) --end;
    *text += start;
    *len = end - start;
    return *len > 0;
}

static int std_data_jsonl_row(MellowRuntimeContext *ctx, StdDataStream *stream,
                              MValue *out, int *eof) {
    const char *line = NULL;
    size_t line_len = 0, raw_len = 0;
    *eof = 0;
    while (1) {
        MValue parsed = mval_none();
        int has_line = 0;
        if (!std_data_next_line(ctx, stream, &line, &line_len, &raw_len, &has_line))
            return 0;
        if (!has_line) {
            *eof = 1;
            return 1;
        }
        ++stream->line_no;
        if (raw_len > DATA_MAX_RECORD_BYTES) {
            std_data_error(ctx, "JSONL record too large at line %lld", stream->line_no);
            return 0;
        }
        if (!std_data_strip(&line, &line_len)) continue;
        {
            MValue source = mval_none();
            source.tag = MVAL_STR;
            source.as.str.ptr = line;
            source.as.str.len = line_len;
            if (!std_json_decode_syscall(ctx, &source, 1, &parsed)) return 0;
        }
        *out = parsed;
        return 1;
    }
}

#include "mellowrt_data_csv.inc"

static int std_data_csv_row(MellowRuntimeContext *ctx, StdDataStream *stream,
                            MValue *out, int *eof) {
    StdCsvRecord record;
    int done = 0;
    *eof = 0;
    if (!std_data_csv_headers(ctx, stream)) return 0;
    while (!done) {
        MValue row = mval_none();
        size_t i, field_count;
        if (!std_data_csv_record(ctx, stream, &record, eof)) return 0;
        if (*eof) return 1;
        if (record.fields.as.list.len == 0) { std_csv_record_free(&record); continue; }
        if (!ai_map_new(&row, stream->header_count + 1)) { std_csv_record_free(&record); return 0; }
        field_count = record.fields.as.list.len;
        for (i = 0; i < field_count && i < stream->header_count; ++i) {
            MValue key = ai_strn(stream->headers[i], stream->header_lens[i]);
            if (!std_map_set(&row, key, std_clone(&record.fields.as.list.items[i]))) {
                std_csv_record_free(&record);
                mvalue_free(&row);
                return 0;
            }
        }
        for (i = field_count; i < stream->header_count; ++i) {
            MValue key = ai_strn(stream->headers[i], stream->header_lens[i]);
            if (!std_map_set(&row, key, mval_none())) {
                std_csv_record_free(&record);
                mvalue_free(&row);
                return 0;
            }
        }
        if (field_count > stream->header_count) {
            MValue extras = mval_none();
            if (!ai_list_new(&extras, field_count - stream->header_count)) {
                std_csv_record_free(&record);
                mvalue_free(&row);
                return 0;
            }
            for (i = stream->header_count; i < field_count; ++i)
                std_list_append(&extras, std_clone(&record.fields.as.list.items[i]));
            if (!std_map_set(&row, mval_none(), extras)) {
                std_csv_record_free(&record);
                mvalue_free(&row);
                return 0;
            }
        }
        std_csv_record_free(&record);
        *out = row;
        done = 1;
    }
    return 1;
}

/* Python measures the encoded row after every read, not at open time. */
static int std_data_row_size_ok(MellowRuntimeContext *ctx, const MValue *row) {
    AiTextBuf buf;
    int encoded;
    size_t size;
    memset(&buf, 0, sizeof(buf));
    encoded = std_json_encode_value(&buf, row, 0);
    size = buf.len;
    free(buf.ptr);
    if (!encoded) return std_data_error(ctx, "data: unsupported row value");
    if (size > DATA_MAX_RECORD_BYTES)
        return std_data_error(ctx, "data record exceeds configured byte limit");
    return 1;
}
