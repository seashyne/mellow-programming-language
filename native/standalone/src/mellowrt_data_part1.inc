/* std.data fragment 1: sandboxed paths, buffered FILE* stream state, and cleanup. */

#define DATA_MAX_OPEN_STREAMS 8
#define DATA_MAX_BATCH_SIZE 1000
#define DATA_MAX_RECORD_BYTES 1048576
#define DATA_DEFAULT_MAX_QUERY_ROWS 5000
#define DATA_STREAM_BUF_SIZE 16384

#define DATA_KIND_JSONL 1
#define DATA_KIND_CSV 2

typedef struct StdDataStream {
    int used;
    int id;
    int kind;
    long long batch_size;
    long long rows_read;
    long long line_no;
    FILE *fp;
    char *buf;
    size_t buf_cap;
    size_t buf_pos;
    size_t buf_len;
    int eof_hit;
    int io_err;
    char *line_buf;
    size_t line_cap;
    int header_ready;
    size_t header_count;
    char **headers;
    size_t *header_lens;
} StdDataStream;

typedef struct StdDataState {
    StdDataStream streams[DATA_MAX_OPEN_STREAMS];
    sqlite3 *databases[DATA_MAX_OPEN_STREAMS];
    int database_ids[DATA_MAX_OPEN_STREAMS];
    int next_id;
} StdDataState;

static int std_data_error(MellowRuntimeContext *ctx, const char *format, ...) {
    va_list args;
    if (ctx) {
        va_start(args, format);
        vsnprintf(ctx->syscall_error, sizeof(ctx->syscall_error), format, args);
        va_end(args);
    }
    return 0;
}

static StdDataState *std_data_state(MellowRuntimeContext *ctx) {
    if (!ctx) return NULL;
    if (!ctx->data_state) ctx->data_state = calloc(1, sizeof(StdDataState));
    return (StdDataState *)ctx->data_state;
}

static void std_data_stream_free(StdDataStream *stream) {
    size_t i;
    if (!stream) return;
    if (stream->fp) fclose(stream->fp);
    free(stream->buf);
    free(stream->line_buf);
    for (i = 0; i < stream->header_count; ++i) free(stream->headers[i]);
    free(stream->headers);
    free(stream->header_lens);
    memset(stream, 0, sizeof(*stream));
}

/* Release every open stream and database. Called from the runtime teardown paths. */
void mellowrt_data_release(MellowRuntimeContext *ctx) {
    StdDataState *state;
    size_t i;
    if (!ctx) return;
    state = (StdDataState *)ctx->data_state;
    if (!state) return;
    for (i = 0; i < DATA_MAX_OPEN_STREAMS; ++i) {
        std_data_stream_free(&state->streams[i]);
        if (state->databases[i]) sqlite3_close(state->databases[i]);
    }
    free(state);
    ctx->data_state = NULL;
}

static int std_data_has_parent_segment(const char *path, size_t len) {
    size_t i = 0;
    while (i < len) {
        size_t start;
        while (i < len && path[i] == '/') ++i;
        start = i;
        while (i < len && path[i] != '/') ++i;
        if (i - start == 2 && path[start] == '.' && path[start + 1] == '.')
            return 1;
    }
    return 0;
}

/* Paths follow the host fs sandbox: no absolute paths, no NUL bytes, and no
 * ".." path segment anywhere in the path (leading, middle, or trailing). */
static char *std_data_resolve_path(MellowRuntimeContext *ctx, const MValue *target) {
    char *text;
    char *clean;
    size_t len = 0, start = 0, end;
    if (!target || target->tag != MVAL_STR) {
        std_data_error(ctx, "data path expects a string");
        return NULL;
    }
    if (target->as.str.len && target->as.str.ptr &&
        memchr(target->as.str.ptr, '\0', target->as.str.len) != NULL) {
        std_data_error(ctx, "SANDBOX: fs: invalid path");
        return NULL;
    }
    text = (char *)calloc(target->as.str.len + 2, 1);
    if (!text) return NULL;
    if (target->as.str.len) memcpy(text, target->as.str.ptr, target->as.str.len);
    len = target->as.str.len;
    while (start < len && std_space(text[start])) ++start;
    end = len;
    while (end > start && std_space(text[end - 1])) --end;
    if (end - start >= 2 && ((text[start] == '"' && text[end - 1] == '"') ||
                             (text[start] == '\'' && text[end - 1] == '\''))) {
        ++start;
        --end;
    }
    clean = (char *)calloc(end - start + 2, 1);
    if (!clean) { free(text); return NULL; }
    memcpy(clean, text + start, end - start);
    free(text);
    len = end - start;
    while (len && std_space(clean[len - 1])) clean[--len] = '\0';
    {
        size_t i;
        for (i = 0; i < len; ++i)
            if (clean[i] == '\\') clean[i] = '/';
    }
    if (!len) {
        snprintf(clean, 2, ".");
        len = 1;
    }
    if (clean[0] == '/' || (len >= 2 && clean[1] == ':'))
        std_data_error(ctx, "SANDBOX: fs: absolute paths are disabled by default (run with --unsafe-fs for dev)");
    else if (std_data_has_parent_segment(clean, len))
        std_data_error(ctx, "SANDBOX: fs: \"..\" traversal is blocked");
    else
        return clean;
    free(clean);
    return NULL;
}

static int std_data_refill(StdDataStream *stream) {
    if (!stream || !stream->fp || stream->eof_hit || stream->io_err) return 0;
    stream->buf_pos = 0;
    stream->buf_len = fread(stream->buf, 1, stream->buf_cap, stream->fp);
    if (stream->buf_len == 0) {
        if (ferror(stream->fp)) stream->io_err = 1;
        else stream->eof_hit = 1;
        return 0;
    }
    return 1;
}

static int std_data_peek_char(StdDataStream *stream, char *out) {
    if (stream->buf_pos >= stream->buf_len) {
        if (!std_data_refill(stream)) return 0;
    }
    *out = stream->buf[stream->buf_pos];
    return 1;
}

static int std_data_get_char(StdDataStream *stream, char *out) {
    if (!std_data_peek_char(stream, out)) return 0;
    stream->buf_pos++;
    return 1;
}

static StdDataStream *std_data_stream_by_id(StdDataState *state, int id) {
    size_t i;
    if (!state) return NULL;
    for (i = 0; i < DATA_MAX_OPEN_STREAMS; ++i) {
        StdDataStream *stream = &state->streams[i];
        if (stream->used && stream->id == id) return stream;
    }
    return NULL;
}

static char *std_data_make_handle(StdDataStream *stream) {
    char *text = (char *)calloc(32, 1);
    if (!text) return NULL;
    snprintf(text, 32, "data:%d", stream->id);
    return text;
}
