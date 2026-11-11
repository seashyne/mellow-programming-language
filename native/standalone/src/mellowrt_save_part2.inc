/* Save fragment 2: Poly1305, the AEAD envelope, and the device CSPRNG. */

typedef struct {
    uint32_t r[5];
    uint32_t h[5];
    uint32_t pad[4];
    size_t leftover;
    unsigned char buffer[16];
    unsigned char final;
} SvPoly;

static void sv_poly_init(SvPoly *st, const unsigned char key[32]) {
    uint32_t t0 = sv_load32(key), t1 = sv_load32(key + 4);
    uint32_t t2 = sv_load32(key + 8), t3 = sv_load32(key + 12);
    st->r[0] = t0 & 0x3ffffffu;
    st->r[1] = ((t0 >> 26) | (t1 << 6)) & 0x3ffff03u;
    st->r[2] = ((t1 >> 20) | (t2 << 12)) & 0x3ffc0ffu;
    st->r[3] = ((t2 >> 14) | (t3 << 18)) & 0x3f03fffu;
    st->r[4] = (t3 >> 8) & 0x00fffffu;
    st->h[0] = st->h[1] = st->h[2] = st->h[3] = st->h[4] = 0;
    st->pad[0] = sv_load32(key + 16);
    st->pad[1] = sv_load32(key + 20);
    st->pad[2] = sv_load32(key + 24);
    st->pad[3] = sv_load32(key + 28);
    st->leftover = 0;
    st->final = 0;
}

/* 26-bit limbs keep every product inside 64 bits, so this stays portable to
 * the ARM64 build without a 128-bit multiply. */
static void sv_poly_blocks(SvPoly *st, const unsigned char *m, size_t bytes) {
    const uint32_t hibit = st->final ? 0u : (1u << 24);
    uint32_t r0 = st->r[0], r1 = st->r[1], r2 = st->r[2], r3 = st->r[3], r4 = st->r[4];
    uint32_t s1 = r1 * 5, s2 = r2 * 5, s3 = r3 * 5, s4 = r4 * 5;
    uint32_t h0 = st->h[0], h1 = st->h[1], h2 = st->h[2], h3 = st->h[3], h4 = st->h[4];
    while (bytes >= 16) {
        uint32_t t0 = sv_load32(m), t1 = sv_load32(m + 4);
        uint32_t t2 = sv_load32(m + 8), t3 = sv_load32(m + 12);
        uint64_t d0, d1, d2, d3, d4;
        uint32_t c;
        h0 += t0 & 0x3ffffffu;
        h1 += ((t0 >> 26) | (t1 << 6)) & 0x3ffffffu;
        h2 += ((t1 >> 20) | (t2 << 12)) & 0x3ffffffu;
        h3 += ((t2 >> 14) | (t3 << 18)) & 0x3ffffffu;
        h4 += (t3 >> 8) | hibit;
        d0 = (uint64_t)h0 * r0 + (uint64_t)h1 * s4 + (uint64_t)h2 * s3 + (uint64_t)h3 * s2 + (uint64_t)h4 * s1;
        d1 = (uint64_t)h0 * r1 + (uint64_t)h1 * r0 + (uint64_t)h2 * s4 + (uint64_t)h3 * s3 + (uint64_t)h4 * s2;
        d2 = (uint64_t)h0 * r2 + (uint64_t)h1 * r1 + (uint64_t)h2 * r0 + (uint64_t)h3 * s4 + (uint64_t)h4 * s3;
        d3 = (uint64_t)h0 * r3 + (uint64_t)h1 * r2 + (uint64_t)h2 * r1 + (uint64_t)h3 * r0 + (uint64_t)h4 * s4;
        d4 = (uint64_t)h0 * r4 + (uint64_t)h1 * r3 + (uint64_t)h2 * r2 + (uint64_t)h3 * r1 + (uint64_t)h4 * r0;
        c = (uint32_t)(d0 >> 26); h0 = (uint32_t)d0 & 0x3ffffffu;
        d1 += c; c = (uint32_t)(d1 >> 26); h1 = (uint32_t)d1 & 0x3ffffffu;
        d2 += c; c = (uint32_t)(d2 >> 26); h2 = (uint32_t)d2 & 0x3ffffffu;
        d3 += c; c = (uint32_t)(d3 >> 26); h3 = (uint32_t)d3 & 0x3ffffffu;
        d4 += c; c = (uint32_t)(d4 >> 26); h4 = (uint32_t)d4 & 0x3ffffffu;
        h0 += c * 5; c = h0 >> 26; h0 &= 0x3ffffffu; h1 += c;
        m += 16;
        bytes -= 16;
    }
    st->h[0] = h0; st->h[1] = h1; st->h[2] = h2; st->h[3] = h3; st->h[4] = h4;
}

static void sv_poly_update(SvPoly *st, const unsigned char *m, size_t bytes) {
    size_t want;
    if (st->leftover) {
        want = 16 - st->leftover;
        if (want > bytes) want = bytes;
        memcpy(st->buffer + st->leftover, m, want);
        bytes -= want;
        m += want;
        st->leftover += want;
        if (st->leftover < 16) return;
        sv_poly_blocks(st, st->buffer, 16);
        st->leftover = 0;
    }
    if (bytes >= 16) {
        want = bytes & ~(size_t)15;
        sv_poly_blocks(st, m, want);
        m += want;
        bytes -= want;
    }
    if (bytes) {
        memcpy(st->buffer, m, bytes);
        st->leftover = bytes;
    }
}

static void sv_poly_finish(SvPoly *st, unsigned char mac[16]) {
    uint32_t h0, h1, h2, h3, h4, c, g0, g1, g2, g3, g4, mask;
    uint64_t f;
    if (st->leftover) {
        size_t i = st->leftover;
        st->buffer[i++] = 1;
        while (i < 16) st->buffer[i++] = 0;
        st->final = 1;
        sv_poly_blocks(st, st->buffer, 16);
    }
    h0 = st->h[0]; h1 = st->h[1]; h2 = st->h[2]; h3 = st->h[3]; h4 = st->h[4];
    c = h1 >> 26; h1 &= 0x3ffffffu; h2 += c;
    c = h2 >> 26; h2 &= 0x3ffffffu; h3 += c;
    c = h3 >> 26; h3 &= 0x3ffffffu; h4 += c;
    c = h4 >> 26; h4 &= 0x3ffffffu; h0 += c * 5;
    c = h0 >> 26; h0 &= 0x3ffffffu; h1 += c;
    g0 = h0 + 5; c = g0 >> 26; g0 &= 0x3ffffffu;
    g1 = h1 + c; c = g1 >> 26; g1 &= 0x3ffffffu;
    g2 = h2 + c; c = g2 >> 26; g2 &= 0x3ffffffu;
    g3 = h3 + c; c = g3 >> 26; g3 &= 0x3ffffffu;
    g4 = h4 + c - (1u << 26);
    mask = (g4 >> 31) - 1u;
    g0 &= mask; g1 &= mask; g2 &= mask; g3 &= mask; g4 &= mask;
    h0 = (h0 & ~mask) | g0;
    h1 = (h1 & ~mask) | g1;
    h2 = (h2 & ~mask) | g2;
    h3 = (h3 & ~mask) | g3;
    h4 = (h4 & ~mask) | g4;
    h0 = (h0 | (h1 << 26)) & 0xffffffffu;
    h1 = ((h1 >> 6) | (h2 << 20)) & 0xffffffffu;
    h2 = ((h2 >> 12) | (h3 << 14)) & 0xffffffffu;
    h3 = ((h3 >> 18) | (h4 << 8)) & 0xffffffffu;
    f = (uint64_t)h0 + st->pad[0]; h0 = (uint32_t)f;
    f = (uint64_t)h1 + st->pad[1] + (f >> 32); h1 = (uint32_t)f;
    f = (uint64_t)h2 + st->pad[2] + (f >> 32); h2 = (uint32_t)f;
    f = (uint64_t)h3 + st->pad[3] + (f >> 32); h3 = (uint32_t)f;
    sv_store32(mac, h0);
    sv_store32(mac + 4, h1);
    sv_store32(mac + 8, h2);
    sv_store32(mac + 12, h3);
}

static void sv_store64(unsigned char *p, uint64_t v) {
    int i;
    for (i = 0; i < 8; ++i) p[i] = (unsigned char)((v >> (8 * i)) & 0xffu);
}

static void sv_aead_tag(const unsigned char key[32], const unsigned char nonce[12],
                        const unsigned char *aad, size_t aad_len,
                        const unsigned char *ct, size_t ct_len, unsigned char tag[16]) {
    unsigned char block[64], lens[16];
    SvPoly poly;
    size_t pad;
    sv_chacha_block(key, 0, nonce, block);
    sv_poly_init(&poly, block);
    if (aad_len) sv_poly_update(&poly, aad, aad_len);
    pad = (16 - (aad_len & 15)) & 15;
    if (pad) { memset(block, 0, pad); sv_poly_update(&poly, block, pad); }
    if (ct_len) sv_poly_update(&poly, ct, ct_len);
    pad = (16 - (ct_len & 15)) & 15;
    if (pad) { memset(block, 0, pad); sv_poly_update(&poly, block, pad); }
    sv_store64(lens, (uint64_t)aad_len);
    sv_store64(lens + 8, (uint64_t)ct_len);
    sv_poly_update(&poly, lens, 16);
    sv_poly_finish(&poly, tag);
}

/* ct holds pt_len ciphertext bytes followed by the 16-byte tag. */
static void sv_aead_seal(const unsigned char key[32], const unsigned char nonce[12],
                         const unsigned char *aad, size_t aad_len,
                         const unsigned char *pt, size_t pt_len, unsigned char *ct) {
    sv_chacha_xor(key, 1, nonce, pt, pt_len, ct);
    sv_aead_tag(key, nonce, aad, aad_len, ct, pt_len, ct + pt_len);
}

static int sv_aead_open(const unsigned char key[32], const unsigned char nonce[12],
                        const unsigned char *aad, size_t aad_len,
                        const unsigned char *ct, size_t ct_len, unsigned char *pt) {
    unsigned char tag[16];
    size_t i, diff = 0;
    if (ct_len < 16) return 0;
    sv_aead_tag(key, nonce, aad, aad_len, ct, ct_len - 16, tag);
    for (i = 0; i < 16; ++i) diff |= (size_t)(tag[i] ^ ct[ct_len - 16 + i]);
    if (diff) return 0;
    sv_chacha_xor(key, 1, nonce, ct, ct_len - 16, pt);
    return 1;
}

static int sv_random_bytes(unsigned char *out, size_t n) {
#ifdef _WIN32
    size_t i;
    unsigned int v = 0;
    for (i = 0; i < n; ++i) {
        if ((i & 3u) == 0 && rand_s(&v) != 0) return 0;
        out[i] = (unsigned char)((v >> (8 * (i & 3u))) & 0xffu);
    }
    return 1;
#else
    FILE *f = fopen("/dev/urandom", "rb");
    size_t got;
    if (!f) return 0;
    got = fread(out, 1, n, f);
    fclose(f);
    return got == n;
#endif
}
