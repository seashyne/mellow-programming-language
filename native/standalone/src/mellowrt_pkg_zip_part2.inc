/* ZIP fragment 2: the DEFLATE inflate engine. */

static int pk_zip_code_lengths(PkBits *bits, PkZipHuff *literal, PkZipHuff *distance,
                               char *err, size_t err_cap) {
    int code_lengths[PK_ZIP_MAX_CODE_LENGTH];
    int lengths[PK_ZIP_MAX_LITERAL + PK_ZIP_MAX_DISTANCE];
    PkZipHuff code_tree;
    int hlit, hdist, hclen, total, index, symbol;

    hlit = pk_bits_read(bits, 5);
    hdist = pk_bits_read(bits, 5);
    hclen = pk_bits_read(bits, 4);
    if (hlit < 0 || hdist < 0 || hclen < 0) {
        snprintf(err, err_cap, "archive entry is truncated");
        return 0;
    }
    hlit += 257;
    hdist += 1;
    hclen += 4;
    if (hlit > PK_ZIP_MAX_LITERAL || hdist > PK_ZIP_MAX_DISTANCE) {
        snprintf(err, err_cap, "archive entry declares too many symbols");
        return 0;
    }
    for (index = 0; index < PK_ZIP_MAX_CODE_LENGTH; ++index) code_lengths[index] = 0;
    for (index = 0; index < hclen; ++index) {
        int value = pk_bits_read(bits, 3);
        if (value < 0) {
            snprintf(err, err_cap, "archive entry is truncated");
            return 0;
        }
        code_lengths[PK_ZIP_CODE_LENGTH_ORDER[index]] = value;
    }
    if (!pk_zip_build(&code_tree, code_lengths, PK_ZIP_MAX_CODE_LENGTH)) {
        snprintf(err, err_cap, "archive entry has an empty code-length tree");
        return 0;
    }
    total = hlit + hdist;
    index = 0;
    while (index < total) {
        int repeat = 1, value;
        symbol = pk_zip_decode(bits, &code_tree);
        if (symbol < 0) {
            snprintf(err, err_cap, "archive entry has an invalid code-length symbol");
            return 0;
        }
        if (symbol < 16) {
            lengths[index++] = symbol;
            continue;
        }
        value = symbol == 16 ? 2 : (symbol == 17 ? 3 : 7);
        value = pk_bits_read(bits, value);
        if (value < 0) {
            snprintf(err, err_cap, "archive entry is truncated");
            return 0;
        }
        if (symbol == 16) {
            if (!index) {
                snprintf(err, err_cap, "archive entry repeats an unseen code length");
                return 0;
            }
            repeat = value + 3;
            value = lengths[index - 1];
        } else {
            repeat = symbol == 17 ? value + 3 : value + 11;
            value = 0;
        }
        if (index + repeat > total) {
            snprintf(err, err_cap, "archive entry declares too many code lengths");
            return 0;
        }
        while (repeat--) lengths[index++] = value;
    }
    if (!pk_zip_build(literal, lengths, hlit)) {
        snprintf(err, err_cap, "archive entry has an empty literal tree");
        return 0;
    }
    if (!pk_zip_build(distance, lengths + hlit, hdist)) {
        snprintf(err, err_cap, "archive entry has an empty distance tree");
        return 0;
    }
    return 1;
}

static int pk_zip_room(size_t position, size_t add, size_t size, char *err, size_t err_cap) {
    if (position + add > size) {
        snprintf(err, err_cap, "archive entry grew past its declared size");
        return 0;
    }
    return 1;
}

static int pk_zip_inflate_codes(PkBits *bits, const PkZipHuff *literal, const PkZipHuff *distance,
                                unsigned char *out, size_t size, size_t *position,
                                char *err, size_t err_cap) {
    for (;;) {
        int symbol = pk_zip_decode(bits, literal);
        int length, back, index;
        if (symbol < 0) {
            snprintf(err, err_cap, "archive entry is truncated");
            return 0;
        }
        if (symbol == 256) return 1;
        if (symbol < 256) {
            if (!pk_zip_room(*position, 1, size, err, err_cap)) return 0;
            out[(*position)++] = (unsigned char)symbol;
            continue;
        }
        symbol -= 257;
        if (symbol >= 29) {
            snprintf(err, err_cap, "archive entry has an invalid length symbol");
            return 0;
        }
        length = PK_ZIP_LENGTH_EXTRA[symbol] ? pk_bits_read(bits, PK_ZIP_LENGTH_EXTRA[symbol]) : 0;
        if (length < 0) {
            snprintf(err, err_cap, "archive entry is truncated");
            return 0;
        }
        length += PK_ZIP_LENGTH_BASE[symbol];
        symbol = pk_zip_decode(bits, distance);
        if (symbol < 0 || symbol >= 30) {
            snprintf(err, err_cap, "archive entry has an invalid distance symbol");
            return 0;
        }
        back = PK_ZIP_DISTANCE_EXTRA[symbol] ? pk_bits_read(bits, PK_ZIP_DISTANCE_EXTRA[symbol]) : 0;
        if (back < 0) {
            snprintf(err, err_cap, "archive entry is truncated");
            return 0;
        }
        back += PK_ZIP_DISTANCE_BASE[symbol];
        if ((size_t)back > *position || !pk_zip_room(*position, (size_t)length, size, err, err_cap))
            return 0;
        for (index = 0; index < length; ++index) {
            out[*position] = out[*position - (size_t)back];
            ++*position;
        }
    }
}

static int pk_zip_inflate_stored(PkBits *bits, unsigned char *out, size_t size, size_t *position,
                                 char *err, size_t err_cap) {
    int length, inverted;
    size_t start;
    pk_bits_align(bits);
    length = pk_bits_read(bits, 16);
    inverted = pk_bits_read(bits, 16);
    if (length < 0 || inverted < 0) {
        snprintf(err, err_cap, "archive entry is truncated");
        return 0;
    }
    if (((length ^ 0xffff) & 0xffff) != inverted) {
        snprintf(err, err_cap, "stored block length is inconsistent");
        return 0;
    }
    start = bits->bit / 8u;
    if (start + (size_t)length > bits->size ||
        !pk_zip_room(*position, (size_t)length, size, err, err_cap))
        return 0;
    memcpy(out + *position, bits->data + start, (size_t)length);
    *position += (size_t)length;
    bits->bit += (size_t)length * 8u;
    return 1;
}
