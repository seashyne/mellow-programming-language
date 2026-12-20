/* Self-contained SHA-256 file verifier and .SHA256SUMS parser for mellow update. */

typedef struct {
    uint32_t state[8];
    uint64_t bitlen;
    uint8_t data[64];
    size_t datalen;
} UpdSha256;

static const uint32_t UPD_SHA256_K[64] = {
    0x428a2f98u,0x71374491u,0xb5c0fbcfu,0xe9b5dba5u,0x3956c25bu,0x59f111f1u,0x923f82a4u,0xab1c5ed5u,
    0xd807aa98u,0x12835b01u,0x243185beu,0x550c7dc3u,0x72be5d74u,0x80deb1feu,0x9bdc06a7u,0xc19bf174u,
    0xe49b69c1u,0xefbe4786u,0x0fc19dc6u,0x240ca1ccu,0x2de92c6fu,0x4a7484aau,0x5cb0a9dcu,0x76f988dau,
    0x983e5152u,0xa831c66du,0xb00327c8u,0xbf597fc7u,0xc6e00bf3u,0xd5a79147u,0x06ca6351u,0x14292967u,
    0x27b70a85u,0x2e1b2138u,0x4d2c6dfcu,0x53380d13u,0x650a7354u,0x766a0abbu,0x81c2c92eu,0x92722c85u,
    0xa2bfe8a1u,0xa81a664bu,0xc24b8b70u,0xc76c51a3u,0xd192e819u,0xd6990624u,0xf40e3585u,0x106aa070u,
    0x19a4c116u,0x1e376c08u,0x2748774cu,0x34b0bcb5u,0x391c0cb3u,0x4ed8aa4au,0x5b9cca4fu,0x682e6ff3u,
    0x748f82eeu,0x78a5636fu,0x84c87814u,0x8cc70208u,0x90befffau,0xa4506cebu,0xbef9a3f7u,0xc67178f2u
};

static uint32_t upd_rotr(uint32_t x, uint32_t n) { return (x >> n) | (x << (32u - n)); }

static void upd_sha256_transform(UpdSha256 *ctx, const uint8_t blk[64]) {
    uint32_t m[64], a, b, c, d, e, f, g, h, t1, t2;
    for (int i = 0; i < 16; ++i)
        m[i] = ((uint32_t)blk[i * 4] << 24) | ((uint32_t)blk[i * 4 + 1] << 16) |
               ((uint32_t)blk[i * 4 + 2] << 8) | (uint32_t)blk[i * 4 + 3];
    for (int i = 16; i < 64; ++i) {
        uint32_t s0 = upd_rotr(m[i - 15], 7) ^ upd_rotr(m[i - 15], 18) ^ (m[i - 15] >> 3);
        uint32_t s1 = upd_rotr(m[i - 2], 17) ^ upd_rotr(m[i - 2], 19) ^ (m[i - 2] >> 10);
        m[i] = m[i - 16] + s0 + m[i - 7] + s1;
    }
    a = ctx->state[0]; b = ctx->state[1]; c = ctx->state[2]; d = ctx->state[3];
    e = ctx->state[4]; f = ctx->state[5]; g = ctx->state[6]; h = ctx->state[7];
    for (int i = 0; i < 64; ++i) {
        uint32_t S1 = upd_rotr(e, 6) ^ upd_rotr(e, 11) ^ upd_rotr(e, 25);
        uint32_t ch = (e & f) ^ ((~e) & g);
        t1 = h + S1 + ch + UPD_SHA256_K[i] + m[i];
        uint32_t S0 = upd_rotr(a, 2) ^ upd_rotr(a, 13) ^ upd_rotr(a, 22);
        uint32_t maj = (a & b) ^ (a & c) ^ (b & c);
        t2 = S0 + maj;
        h = g; g = f; f = e; e = d + t1;
        d = c; c = b; b = a; a = t1 + t2;
    }
    ctx->state[0] += a; ctx->state[1] += b; ctx->state[2] += c; ctx->state[3] += d;
    ctx->state[4] += e; ctx->state[5] += f; ctx->state[6] += g; ctx->state[7] += h;
}

static void upd_sha256_init(UpdSha256 *ctx) {
    ctx->datalen = 0; ctx->bitlen = 0;
    ctx->state[0] = 0x6a09e667u; ctx->state[1] = 0xbb67ae85u;
    ctx->state[2] = 0x3c6ef372u; ctx->state[3] = 0xa54ff53au;
    ctx->state[4] = 0x510e527fu; ctx->state[5] = 0x9b05688cu;
    ctx->state[6] = 0x1f83d9abu; ctx->state[7] = 0x5be0cd19u;
}

static void upd_sha256_update(UpdSha256 *ctx, const uint8_t *buf, size_t len) {
    for (size_t i = 0; i < len; ++i) {
        ctx->data[ctx->datalen++] = buf[i];
        if (ctx->datalen == 64) {
            upd_sha256_transform(ctx, ctx->data);
            ctx->bitlen += 512;
            ctx->datalen = 0;
        }
    }
}

static void upd_sha256_final_hex(UpdSha256 *ctx, char out_hex[65]) {
    size_t i = ctx->datalen;
    ctx->bitlen += (uint64_t)ctx->datalen * 8u;
    ctx->data[i++] = 0x80u;
    if (i > 56) {
        while (i < 64) ctx->data[i++] = 0;
        upd_sha256_transform(ctx, ctx->data);
        i = 0;
    }
    while (i < 56) ctx->data[i++] = 0;
    for (int j = 7; j >= 0; --j) ctx->data[56 + (7 - j)] = (uint8_t)((ctx->bitlen >> (j * 8)) & 0xffu);
    upd_sha256_transform(ctx, ctx->data);
    static const char HEX[] = "0123456789abcdef";
    for (int w = 0; w < 8; ++w) {
        for (int b = 3; b >= 0; --b) {
            uint8_t byte = (uint8_t)((ctx->state[w] >> (b * 8)) & 0xffu);
            out_hex[w * 8 + (3 - b) * 2] = HEX[byte >> 4];
            out_hex[w * 8 + (3 - b) * 2 + 1] = HEX[byte & 0x0fu];
        }
    }
    out_hex[64] = '\0';
}

static int upd_sha256_file(const char *path, char out_hex[65]) {
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    UpdSha256 ctx;
    upd_sha256_init(&ctx);
    uint8_t buf[16384];
    size_t n;
    while ((n = fread(buf, 1, sizeof(buf), f)) > 0) upd_sha256_update(&ctx, buf, n);
    int err = ferror(f);
    fclose(f);
    if (err) return 0;
    upd_sha256_final_hex(&ctx, out_hex);
    return 1;
}

static int upd_parse_sha256sums(const char *text, const char *asset_name, char out_hex[65]) {
    const char *p = text;
    while (p && *p) {
        const char *nl = strchr(p, '\n');
        size_t len = nl ? (size_t)(nl - p) : strlen(p);
        if (len >= 64) {
            int hex_ok = 1;
            for (int i = 0; i < 64; ++i) {
                if (!isxdigit((unsigned char)p[i])) { hex_ok = 0; break; }
            }
            if (hex_ok && (len == 64 || isspace((unsigned char)p[64]))) {
                const char *rest = p + 64;
                size_t rem = len - 64;
                while (rem && (isspace((unsigned char)*rest) || *rest == '*')) { rest++; rem--; }
                while (rem && (rest[rem - 1] == '\r' || isspace((unsigned char)rest[rem - 1]))) rem--;
                if (rem == 0 || (asset_name && strlen(asset_name) == rem && memcmp(rest, asset_name, rem) == 0)) {
                    for (int i = 0; i < 64; ++i) out_hex[i] = (char)tolower((unsigned char)p[i]);
                    out_hex[64] = '\0';
                    return 1;
                }
            }
        }
        p = nl ? nl + 1 : NULL;
    }
    return 0;
}
