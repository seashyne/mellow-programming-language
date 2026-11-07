/* ── binary to text: the base64 a publish request body needs ────────────── */

static void pk_base64(const unsigned char *in, size_t len, PkgBuf *out) {
    static const char digits[] =
        "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    size_t i = 0;
    while (len - i >= 3) {
        unsigned long group = ((unsigned long)in[i] << 16) | ((unsigned long)in[i + 1] << 8) | in[i + 2];
        char encoded[4];
        encoded[0] = digits[(group >> 18) & 63u];
        encoded[1] = digits[(group >> 12) & 63u];
        encoded[2] = digits[(group >> 6) & 63u];
        encoded[3] = digits[group & 63u];
        pk_buf_put(out, encoded, 4);
        i += 3;
    }
    if (i < len) {
        unsigned long group = (unsigned long)in[i] << 16;
        char encoded[4];
        int tail = len - i;
        if (tail == 2) group |= (unsigned long)in[i + 1] << 8;
        encoded[0] = digits[(group >> 18) & 63u];
        encoded[1] = digits[(group >> 12) & 63u];
        encoded[2] = tail == 2 ? digits[(group >> 6) & 63u] : '=';
        encoded[3] = '=';
        pk_buf_put(out, encoded, 4);
    }
}
