/* Streaming RFC4180 CSV record & header parser for mellowrt_data_part2.inc. */

typedef struct StdCsvRecord {
    MValue fields;
} StdCsvRecord;

static void std_csv_record_free(StdCsvRecord *record) {
    if (!record) return;
    mvalue_free(&record->fields);
    memset(record, 0, sizeof(*record));
}

static int std_csv_append_field(StdCsvRecord *record, AiTextBuf *buf) {
    MValue text = ai_strn(buf->ptr ? buf->ptr : "", buf->len);
    free(buf->ptr);
    memset(buf, 0, sizeof(*buf));
    return std_list_append(&record->fields, text);
}

static int std_data_csv_record(MellowRuntimeContext *ctx, StdDataStream *stream,
                               StdCsvRecord *record, int *eof) {
    AiTextBuf buf;
    int in_quotes = 0;
    size_t record_bytes = 0;
    char c;
    memset(record, 0, sizeof(*record));
    *eof = 0;
    if (!std_data_peek_char(stream, &c)) {
        if (stream->io_err) return std_data_error(ctx, "data: read error");
        *eof = 1;
        return 1;
    }
    if (!ai_list_new(&record->fields, 8)) return 0;
    if (c == '\n' || c == '\r') {
        std_data_get_char(stream, &c);
        if (c == '\r') {
            char next;
            if (std_data_peek_char(stream, &next) && next == '\n')
                std_data_get_char(stream, &next);
            else if (stream->io_err) {
                std_csv_record_free(record);
                return std_data_error(ctx, "data: read error");
            }
        }
        return 1;
    }
    memset(&buf, 0, sizeof(buf));
    while (std_data_get_char(stream, &c)) {
        record_bytes++;
        if (record_bytes > DATA_MAX_RECORD_BYTES) {
            free(buf.ptr);
            std_csv_record_free(record);
            return std_data_error(ctx, "data record exceeds configured byte limit");
        }
        if (in_quotes) {
            if (c == '"') {
                char next;
                if (std_data_peek_char(stream, &next) && next == '"') {
                    std_data_get_char(stream, &next);
                    record_bytes++;
                    if (record_bytes > DATA_MAX_RECORD_BYTES || !ai_text_append(&buf, "\"", 1)) {
                        free(buf.ptr);
                        std_csv_record_free(record);
                        return std_data_error(ctx, record_bytes > DATA_MAX_RECORD_BYTES
                                                       ? "data record exceeds configured byte limit"
                                                       : "data: out of memory");
                    }
                    continue;
                }
                if (stream->io_err) {
                    free(buf.ptr);
                    std_csv_record_free(record);
                    return std_data_error(ctx, "data: read error");
                }
                in_quotes = 0;
                continue;
            }
            if (!ai_text_append(&buf, &c, 1)) {
                free(buf.ptr);
                std_csv_record_free(record);
                return std_data_error(ctx, "data: out of memory");
            }
            continue;
        }
        if (c == '"' && buf.len == 0) { in_quotes = 1; continue; }
        if (c == ',') {
            if (!std_csv_append_field(record, &buf)) {
                free(buf.ptr);
                std_csv_record_free(record);
                return 0;
            }
            continue;
        }
        if (c == '\n' || c == '\r') {
            if (c == '\r') {
                char next;
                if (std_data_peek_char(stream, &next) && next == '\n')
                    std_data_get_char(stream, &next);
                else if (stream->io_err) {
                    free(buf.ptr);
                    std_csv_record_free(record);
                    return std_data_error(ctx, "data: read error");
                }
            }
            break;
        }
        if (!ai_text_append(&buf, &c, 1)) {
            free(buf.ptr);
            std_csv_record_free(record);
            return std_data_error(ctx, "data: out of memory");
        }
    }
    if (stream->io_err) {
        free(buf.ptr);
        std_csv_record_free(record);
        return std_data_error(ctx, "data: read error");
    }
    if (!std_csv_append_field(record, &buf)) {
        free(buf.ptr);
        std_csv_record_free(record);
        return 0;
    }
    return 1;
}

static int std_data_csv_headers(MellowRuntimeContext *ctx, StdDataStream *stream) {
    StdCsvRecord record;
    int eof = 0;
    if (stream->header_ready) return 1;
    stream->header_ready = 1;
    if (!std_data_csv_record(ctx, stream, &record, &eof)) return 0;
    if (eof) return 1;
    stream->header_count = record.fields.as.list.len;
    stream->headers = (char **)calloc(stream->header_count, sizeof(char *));
    stream->header_lens = (size_t *)calloc(stream->header_count, sizeof(size_t));
    if (stream->header_count && (!stream->headers || !stream->header_lens)) {
        std_csv_record_free(&record);
        return std_data_error(ctx, "data: out of memory");
    }
    for (size_t i = 0; i < stream->header_count; ++i) {
        const MValue *field = &record.fields.as.list.items[i];
        stream->headers[i] = (char *)calloc(field->as.str.len + 1, 1);
        if (!stream->headers[i]) { std_csv_record_free(&record); return 0; }
        if (field->as.str.len) memcpy(stream->headers[i], field->as.str.ptr, field->as.str.len);
        stream->header_lens[i] = field->as.str.len;
    }
    std_csv_record_free(&record);
    return 1;
}
