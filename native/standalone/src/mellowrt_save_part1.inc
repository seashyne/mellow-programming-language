/* Save fragment 1: digest, HMAC, HKDF and the ChaCha20 stream. */

#include "mellowrt_pkg_sha.inc"

static uint32_t sv_load32(const unsigned char *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static void sv_store32(unsigned char *p, uint32_t v) {
    p[0] = (unsigned char)(v & 0xffu);
    p[1] = (unsigned char)((v >> 8) & 0xffu);
    p[2] = (unsigned char)((v >> 16) & 0xffu);
    p[3] = (unsigned char)((v >> 24) & 0xffu);
}

static int sv_hmac_sha256(const unsigned char *key, size_t key_len,
                          const unsigned char *msg, size_t msg_len,
                          unsigned char out[32]) {
    unsigned char k[64], pad[64], inner[32], *buf;
    size_t i;
    memset(k, 0, sizeof k);
    if (key_len > 64) pk_sha256(key, key_len, k);
    else if (key_len) memcpy(k, key, key_len);
    /* The outer pass writes the 32-byte inner digest at offset 64, so the
       buffer must hold 96 bytes even when the message is shorter. */
    buf = (unsigned char *)malloc(64 + (msg_len > 32 ? msg_len : 32));
    if (!buf) return 0;
    for (i = 0; i < 64; ++i) pad[i] = (unsigned char)(k[i] ^ 0x36u);
    memcpy(buf, pad, 64);
    if (msg_len) memcpy(buf + 64, msg, msg_len);
    pk_sha256(buf, 64 + msg_len, inner);
    for (i = 0; i < 64; ++i) pad[i] = (unsigned char)(k[i] ^ 0x5cu);
    memcpy(buf, pad, 64);
    memcpy(buf + 64, inner, 32);
    pk_sha256(buf, 96, out);
    free(buf);
    return 1;
}

/* HKDF-SHA256 (RFC 5869); the save envelope always asks for one 32-byte key. */
static int sv_hkdf_sha256(const unsigned char *ikm, size_t ikm_len,
                          const unsigned char *salt, size_t salt_len,
                          const unsigned char *info, size_t info_len,
                          unsigned char *okm, size_t okm_len) {
    unsigned char prk[32], t[32], *buf;
    size_t done = 0, t_len = 0, n;
    unsigned char counter = 1;
    if (okm_len > 255u * 32u) return 0;
    if (!sv_hmac_sha256(salt, salt_len, ikm, ikm_len, prk)) return 0;
    while (done < okm_len) {
        buf = (unsigned char *)malloc(t_len + info_len + 1);
        if (!buf) return 0;
        if (t_len) memcpy(buf, t, t_len);
        if (info_len) memcpy(buf + t_len, info, info_len);
        buf[t_len + info_len] = counter;
        if (!sv_hmac_sha256(prk, 32, buf, t_len + info_len + 1, t)) { free(buf); return 0; }
        free(buf);
        t_len = 32;
        n = okm_len - done < 32 ? okm_len - done : 32;
        memcpy(okm + done, t, n);
        done += n;
        counter++;
    }
    return 1;
}

#define SV_ROTL(x, n) (((x) << (n)) | ((x) >> (32 - (n))))
#define SV_QR(a, b, c, d) \
    do { \
        a += b; d ^= a; d = SV_ROTL(d, 16); \
        c += d; b ^= c; b = SV_ROTL(b, 12); \
        a += b; d ^= a; d = SV_ROTL(d, 8); \
        c += d; b ^= c; b = SV_ROTL(b, 7); \
    } while (0)

static void sv_chacha_block(const unsigned char key[32], uint32_t counter,
                            const unsigned char nonce[12], unsigned char out[64]) {
    uint32_t s[16], x[16];
    int i;
    s[0] = 0x61707865u; s[1] = 0x3320646eu; s[2] = 0x79622d32u; s[3] = 0x6b206574u;
    for (i = 0; i < 8; ++i) s[4 + i] = sv_load32(key + 4 * i);
    s[12] = counter;
    for (i = 0; i < 3; ++i) s[13 + i] = sv_load32(nonce + 4 * i);
    memcpy(x, s, sizeof s);
    for (i = 0; i < 10; ++i) {
        SV_QR(x[0], x[4], x[8], x[12]);
        SV_QR(x[1], x[5], x[9], x[13]);
        SV_QR(x[2], x[6], x[10], x[14]);
        SV_QR(x[3], x[7], x[11], x[15]);
        SV_QR(x[0], x[5], x[10], x[15]);
        SV_QR(x[1], x[6], x[11], x[12]);
        SV_QR(x[2], x[7], x[8], x[13]);
        SV_QR(x[3], x[4], x[9], x[14]);
    }
    for (i = 0; i < 16; ++i) sv_store32(out + 4 * i, x[i] + s[i]);
}

static void sv_chacha_xor(const unsigned char key[32], uint32_t counter,
                          const unsigned char nonce[12],
                          const unsigned char *in, size_t len, unsigned char *out) {
    unsigned char stream[64];
    size_t off = 0, n, i;
    while (off < len) {
        sv_chacha_block(key, counter++, nonce, stream);
        n = len - off < 64 ? len - off : 64;
        for (i = 0; i < n; ++i) out[off + i] = (unsigned char)(in[off + i] ^ stream[i]);
        off += n;
    }
}
