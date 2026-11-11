/* Save fragment 8: the MSAV envelope - commit writes version 1, load reads
 * versions 1 and 2 and hands back the detached signature when present. */

static int sv_derive_key(MellowSaveState *st, const unsigned char salt[16],
                         const char *slot, unsigned char key[32]) {
    char info[512];
    int n = snprintf(info, sizeof info, "%s:%s", st->app_id, slot);
    if (n <= 0 || (size_t)n >= sizeof info) return 0;
    return sv_hkdf_sha256(st->device_secret, 32, salt, 16,
                          (const unsigned char *)info, (size_t)n, key, 32);
}

static void sv_aad_text(char *out, size_t cap, const char *app_id, const char *slot, int ver) {
    snprintf(out, cap, "app_id=%s\nslot=%s\nver=%d", app_id, slot, ver);
}

static int sv_slot_exists(const SvNames *names, const char *slot) {
    size_t i;
    for (i = 0; i < names->len; ++i)
        if (strcmp(names->items[i], slot) == 0) return 1;
    return 0;
}

static int sv_commit(MellowSaveState *st, const char *slot, const MValue *data,
                     char *err, size_t err_cap) {
    SvNames names;
    char *payload = NULL, name[300], path[SV_PATH_MAX], aad[512];
    size_t payload_len = 0, blob_len;
    unsigned char salt[16], nonce[12], key[32], *blob;
    int ok = 0;
    if (!sv_prepare(st, err, err_cap)) return 0;
    memset(&names, 0, sizeof names);
    if (!sv_list_slots(st, &names)) {
        sv_error(err, err_cap, "SAVE_CORRUPT: cannot list save slots");
        return 0;
    }
    if (!sv_slot_exists(&names, slot) && st->slots_max > 0 &&
        names.len >= (size_t)st->slots_max) {
        sv_names_free(&names);
        sv_error(err, err_cap, "SAVE_QUOTA_SLOTS: too many save slots");
        return 0;
    }
    sv_names_free(&names);
    if (!sv_json_dumps(data, &payload, &payload_len)) {
        sv_error(err, err_cap, "SAVE_CORRUPT: value is not JSON serializable");
        return 0;
    }
    if (st->bytes_max > 0 && payload_len > (size_t)st->bytes_max) {
        free(payload);
        sv_error(err, err_cap, "SAVE_QUOTA_BYTES: save payload too large");
        return 0;
    }
    if (!sv_random_bytes(salt, sizeof salt) || !sv_random_bytes(nonce, sizeof nonce) ||
        !sv_derive_key(st, salt, slot, key)) {
        free(payload);
        sv_error(err, err_cap, "SAVE_SECRET: cannot derive the save key");
        return 0;
    }
    sv_aad_text(aad, sizeof aad, st->app_id, slot, 1);
    blob_len = 4 + 1 + 16 + 12 + payload_len + 16;
    blob = (unsigned char *)malloc(blob_len);
    if (!blob) {
        free(payload);
        sv_error(err, err_cap, "SAVE_CORRUPT: out of memory");
        return 0;
    }
    memcpy(blob, SV_MAGIC, 4);
    blob[4] = 1;
    memcpy(blob + 5, salt, 16);
    memcpy(blob + 21, nonce, 12);
    sv_aead_seal(key, nonce, (const unsigned char *)aad, strlen(aad),
                 (const unsigned char *)payload, payload_len, blob + 33);
    free(payload);
    sv_slot_name(slot, name, sizeof name);
    if (sv_join(path, sizeof path, st->dir, name) &&
        sv_write_atomic(path, blob, blob_len))
        ok = 1;
    else
        sv_error(err, err_cap, "SAVE_CORRUPT: cannot write the save file");
    free(blob);
    return ok;
}

static void sv_hex(const unsigned char *data, size_t len, char *out) {
    static const char hex[] = "0123456789abcdef";
    size_t i;
    for (i = 0; i < len; ++i) {
        out[i * 2] = hex[data[i] >> 4];
        out[i * 2 + 1] = hex[data[i] & 15];
    }
    out[len * 2] = '\0';
}

static int sv_load(MellowSaveState *st, const char *slot, MValue *out, int *found,
                   char *err, size_t err_cap) {
    char name[300], path[SV_PATH_MAX], aad[512];
    unsigned char *blob = NULL, *plain = NULL, key[32];
    size_t blob_len = 0, off, ct_len;
    const unsigned char *sig = NULL;
    size_t sig_len = 0;
    int ver, ok = 0;
    *found = 0;
    *out = mval_none();
    if (!sv_prepare(st, err, err_cap)) return 0;
    sv_slot_name(slot, name, sizeof name);
    if (!sv_join(path, sizeof path, st->dir, name)) {
        sv_error(err, err_cap, "SAVE_CORRUPT: save path is too long");
        return 0;
    }
    if (!sv_read_file(path, &blob, &blob_len)) return 1;
    *found = 1;
    if (blob_len < 4 + 1 + 16 + 12 + 16) { sv_error(err, err_cap, "SAVE_CORRUPT: file too small"); goto done; }
    if (memcmp(blob, SV_MAGIC, 4) != 0) { sv_error(err, err_cap, "SAVE_CORRUPT: bad magic"); goto done; }
    ver = blob[4];
    if (ver != 1 && ver != 2) {
        char msg[64];
        snprintf(msg, sizeof msg, "SAVE_UNSUPPORTED_VERSION: %d", ver);
        sv_error(err, err_cap, msg);
        goto done;
    }
    off = 33;
    if (ver == 2) {
        if (blob_len < off + 2) { sv_error(err, err_cap, "SAVE_CORRUPT: missing signature"); goto done; }
        sig_len = ((size_t)blob[off] << 8) | (size_t)blob[off + 1];
        off += 2;
        if (sig_len == 0 || sig_len > 256) { sv_error(err, err_cap, "SAVE_CORRUPT: bad signature length"); goto done; }
        if (blob_len < off + sig_len + 16) { sv_error(err, err_cap, "SAVE_CORRUPT: truncated signature"); goto done; }
        sig = blob + off;
        off += sig_len;
    }
    ct_len = blob_len - off;
    if (!sv_derive_key(st, blob + 5, slot, key)) {
        sv_error(err, err_cap, "SAVE_SECRET: cannot derive the save key");
        goto done;
    }
    sv_aad_text(aad, sizeof aad, st->app_id, slot, ver);
    plain = (unsigned char *)malloc(ct_len);
    if (!plain) { sv_error(err, err_cap, "SAVE_CORRUPT: out of memory"); goto done; }
    if (!sv_aead_open(key, blob + 21, (const unsigned char *)aad, strlen(aad),
                      blob + off, ct_len, plain)) {
        sv_error(err, err_cap, "SAVE_TAMPERED: integrity check failed");
        goto done;
    }
    if (st->bytes_max > 0 && ct_len - 16 > (size_t)st->bytes_max) {
        sv_error(err, err_cap, "SAVE_QUOTA_BYTES: payload too large");
        goto done;
    }
    if (!sv_json_loads((const char *)plain, ct_len - 16, out) || out->tag != MVAL_MAP) {
        mvalue_free(out);
        sv_error(err, err_cap, "SAVE_CORRUPT: payload must be object");
        goto done;
    }
    if (sig) {
        char *hexbuf = (char *)malloc(sig_len * 2 + 1);
        if (!hexbuf) { mvalue_free(out); sv_error(err, err_cap, "SAVE_CORRUPT: out of memory"); goto done; }
        sv_hex(sig, sig_len, hexbuf);
        if (!sv_map_set(out, "$signature", 10, sv_str(hexbuf, sig_len * 2))) {
            free(hexbuf);
            mvalue_free(out);
            sv_error(err, err_cap, "SAVE_CORRUPT: out of memory");
            goto done;
        }
        free(hexbuf);
    }
    ok = 1;
done:
    free(blob);
    free(plain);
    return ok;
}
