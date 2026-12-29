/* Minimal native C JSON-RPC 2.0 Language Server (`mellow lsp`).
 * Powers VS Code & editors over stdio with Content-Length framing:
 *   - live compile + canonical diagnostics (`publishDiagnostics`)
 *   - full-document formatting (`textDocument/formatting`)
 *   - Clean `end` keyword, builtin, and list/str method completion */

#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

typedef struct {
    char uri[512];
    char *text;
} LspDoc;

static LspDoc g_lsp_docs[16];
static int g_lsp_doc_count = 0;

static void lsp_store_doc(const char *uri, const char *text) {
    for (int i = 0; i < g_lsp_doc_count; ++i) {
        if (strcmp(g_lsp_docs[i].uri, uri) == 0) {
            free(g_lsp_docs[i].text);
            g_lsp_docs[i].text = copy_text(text, strlen(text));
            return;
        }
    }
    if (g_lsp_doc_count < 16) {
        snprintf(g_lsp_docs[g_lsp_doc_count].uri, sizeof(g_lsp_docs[0].uri), "%s", uri);
        g_lsp_docs[g_lsp_doc_count].text = copy_text(text, strlen(text));
        g_lsp_doc_count++;
    }
}

static const char *lsp_get_doc(const char *uri) {
    for (int i = 0; i < g_lsp_doc_count; ++i)
        if (strcmp(g_lsp_docs[i].uri, uri) == 0) return g_lsp_docs[i].text;
    return NULL;
}

static void lsp_remove_doc(const char *uri) {
    for (int i = 0; i < g_lsp_doc_count; ++i) {
        if (strcmp(g_lsp_docs[i].uri, uri) == 0) {
            free(g_lsp_docs[i].text);
            g_lsp_docs[i] = g_lsp_docs[--g_lsp_doc_count];
            return;
        }
    }
}

static void lsp_uri_to_name(const char *uri, char *out, size_t cap) {
    if (strncmp(uri, "file://", 7) == 0) {
        const char *p = uri + 7;
        if (p[0] == '/' && isalpha((unsigned char)p[1]) && p[2] == ':') p++;
        snprintf(out, cap, "%s", p);
    } else {
        snprintf(out, cap, "%s", uri);
    }
}

static void lsp_publish_diags(const char *uri, const char *text) {
    MDiagList list;
    memset(&list, 0, sizeof(list));
    char name[512];
    lsp_uri_to_name(uri, name, sizeof(name));
    if (text) {
        MNativeProgram native;
        char error[512] = {0};
        memset(&native, 0, sizeof(native));
        if (!mellow_compile_source(text, name, &native, error, sizeof(error))) {
            diag_parse_compile_error(error[0] ? error : "compile error", &list);
        } else {
            mellow_native_program_free(&native);
            (void)canon_collect_source(text, name, &list);
        }
    }
    FmtBuf b = {0};
    fb_puts(&b, "{\"jsonrpc\":\"2.0\",\"method\":\"textDocument/publishDiagnostics\",\"params\":{\"uri\":\"");
    json_escape_append(&b, uri);
    fb_puts(&b, "\",\"diagnostics\":[");
    for (int i = 0; i < list.count; ++i) {
        const MDiag *d = &list.items[i];
        if (i) fb_putc(&b, ',');
        int ln = d->line > 0 ? d->line - 1 : 0;
        int col = d->col > 0 ? d->col - 1 : 0;
        int sev = strcmp(d->severity, "error") == 0 ? 1 : 2;
        char hdr[160];
        snprintf(hdr, sizeof(hdr),
                 "{\"range\":{\"start\":{\"line\":%d,\"character\":%d},\"end\":{\"line\":%d,\"character\":%d}},"
                 "\"severity\":%d,\"source\":\"mellow-%s\",\"message\":\"",
                 ln, col, ln, col + 1, sev, d->source);
        fb_putn(&b, hdr, strlen(hdr));
        json_escape_append(&b, d->message);
        fb_putn(&b, "\"}", 2);
    }
    fb_putn(&b, "]}}", 3);
    lsp_write_frame(b.data, b.len);
    free(b.data);
}

static void lsp_send_completions(const char *id) {
    static const char *kItems[] = {
        "let", "const", "function", "fn", "export", "struct", "enum",
        "match", "case", "if", "elif", "else", "for", "in", "while",
        "break", "continue", "return", "try", "catch", "finally", "raise",
        "end", "none", "true", "false", "and", "or", "not", "import", "as",
        "print", "len", "int", "float", "str", "type", "range", "abs", "min", "max",
        "push", "pop", "insert", "remove", "sort", "sorted", "reverse", "reversed",
        "map", "filter", "fold", "reduce", "sum",
        "contains", "has", "find", "count", "any", "all", "trim", "upper", "lower",
        "split", "join", "replace", "starts_with", "ends_with", NULL
    };
    FmtBuf b = {0};
    fb_putn(&b, "{\"jsonrpc\":\"2.0\",\"id\":", 22);
    fb_putn(&b, id, strlen(id));
    fb_putn(&b, ",\"result\":[", 11);
    for (int i = 0; kItems[i]; ++i) {
        if (i) fb_putc(&b, ',');
        fb_putn(&b, "{\"label\":\"", 10);
        fb_putn(&b, kItems[i], strlen(kItems[i]));
        fb_putn(&b, "\",\"kind\":14}", 12);
    }
    fb_putn(&b, "]}", 2);
    lsp_write_frame(b.data, b.len);
    free(b.data);
}

static void lsp_send_formatting(const char *id, const char *uri) {
    const char *text = lsp_get_doc(uri);
    char *fmt = NULL;
    size_t flen = 0;
    if (!text || !(mellow_is_ai_source(text, uri) ? mellow_encode_ai_source(text, &fmt, &flen)
                                                  : mellow_format_source(text, &fmt, &flen))) {
        FmtBuf b = {0};
        fb_putn(&b, "{\"jsonrpc\":\"2.0\",\"id\":", 22);
        fb_putn(&b, id, strlen(id));
        fb_putn(&b, ",\"result\":[]}", 13);
        lsp_write_frame(b.data, b.len);
        free(b.data);
        return;
    }
    int lines = 1;
    for (const char *p = text; *p; ++p) if (*p == '\n') lines++;
    FmtBuf b = {0};
    char hdr[160];
    fb_putn(&b, "{\"jsonrpc\":\"2.0\",\"id\":", 22);
    fb_putn(&b, id, strlen(id));
    snprintf(hdr, sizeof(hdr),
             ",\"result\":[{\"range\":{\"start\":{\"line\":0,\"character\":0},\"end\":{\"line\":%d,\"character\":0}},\"newText\":\"",
             lines + 1);
    fb_putn(&b, hdr, strlen(hdr));
    json_escape_append(&b, fmt);
    fb_putn(&b, "\"}]}", 4);
    free(fmt);
    lsp_write_frame(b.data, b.len);
    free(b.data);
}

int mellow_lsp_cli(int argc, char **argv) {
    (void)argc; (void)argv;
#ifdef _WIN32
    _setmode(_fileno(stdin), _O_BINARY);
    _setmode(_fileno(stdout), _O_BINARY);
#endif
    int exit_code = 0;
    for (;;) {
        size_t len = 0;
        char *msg = lsp_read_frame(&len);
        if (!msg) break;
        char *method = lsp_get_str(msg, "method");
        char id[64] = {0};
        int has_id = lsp_get_id(msg, id, sizeof(id));

        if (method && strcmp(method, "initialize") == 0 && has_id) {
            FmtBuf b = {0};
            fb_puts(&b, "{\"jsonrpc\":\"2.0\",\"id\":");
            fb_puts(&b, id);
            fb_puts(&b, ",\"result\":{\"capabilities\":{\"textDocumentSync\":1,"
                        "\"hoverProvider\":true,"
                        "\"definitionProvider\":true,"
                        "\"documentFormattingProvider\":true,"
                        "\"completionProvider\":{\"triggerCharacters\":[\".\"]}},"
                        "\"serverInfo\":{\"name\":\"mellow-lsp\",\"version\":\"");
            fb_puts(&b, MELLOW_VERSION_STR);
            fb_puts(&b, "\"}}}");
            lsp_write_frame(b.data, b.len);
            free(b.data);
        } else if (method && strcmp(method, "shutdown") == 0 && has_id) {
            char buf[128];
            int n = snprintf(buf, sizeof(buf), "{\"jsonrpc\":\"2.0\",\"id\":%s,\"result\":null}", id);
            lsp_write_frame(buf, (size_t)n);
        } else if (method && strcmp(method, "exit") == 0) {
            free(method); free(msg);
            break;
        } else if (method && strcmp(method, "textDocument/didOpen") == 0) {
            char *uri = lsp_get_str(msg, "uri"), *text = lsp_get_str(msg, "text");
            if (uri && text) { lsp_store_doc(uri, text); lsp_publish_diags(uri, text); }
            free(uri); free(text);
        } else if (method && strcmp(method, "textDocument/didChange") == 0) {
            char *uri = lsp_get_str(msg, "uri"), *text = lsp_get_last_str(msg, "text");
            if (uri && text) { lsp_store_doc(uri, text); lsp_publish_diags(uri, text); }
            free(uri); free(text);
        } else if (method && strcmp(method, "textDocument/didClose") == 0) {
            char *uri = lsp_get_str(msg, "uri");
            if (uri) { lsp_remove_doc(uri); lsp_publish_diags(uri, NULL); }
            free(uri);
        } else if (method && strcmp(method, "textDocument/formatting") == 0 && has_id) {
            char *uri = lsp_get_str(msg, "uri");
            if (uri) lsp_send_formatting(id, uri);
            free(uri);
        } else if (method && strcmp(method, "textDocument/completion") == 0 && has_id) {
            lsp_send_completions(id);
        } else if (method && strcmp(method, "textDocument/hover") == 0 && has_id) {
            char *uri = lsp_get_str(msg, "uri");
            lsp_send_hover(id, uri, msg);
            free(uri);
        } else if (method && strcmp(method, "textDocument/definition") == 0 && has_id) {
            char *uri = lsp_get_str(msg, "uri");
            lsp_send_definition(id, uri, msg);
            free(uri);
        } else if (has_id) {
            char buf[128];
            int n = snprintf(buf, sizeof(buf), "{\"jsonrpc\":\"2.0\",\"id\":%s,\"result\":null}", id);
            lsp_write_frame(buf, (size_t)n);
        }
        free(method);
        free(msg);
    }
    for (int i = 0; i < g_lsp_doc_count; ++i) free(g_lsp_docs[i].text);
    g_lsp_doc_count = 0;
    return exit_code;
}
