/* ZIP fragment 1: canonical Huffman construction and the DEFLATE symbol tables. */

static const int PK_ZIP_LENGTH_BASE[29] = {
    3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31,
    35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258
};
static const int PK_ZIP_LENGTH_EXTRA[29] = {
    0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2,
    3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0
};
static const int PK_ZIP_DISTANCE_BASE[30] = {
    1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193,
    257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577
};
static const int PK_ZIP_DISTANCE_EXTRA[30] = {
    0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6,
    7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13
};
static const int PK_ZIP_CODE_LENGTH_ORDER[PK_ZIP_MAX_CODE_LENGTH] = {
    16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15
};

static int pk_zip_build(PkZipHuff *huff, const int *lengths, int count) {
    int totals[PK_ZIP_MAX_BITS + 1];
    int slots[PK_ZIP_MAX_BITS + 2];
    int length, symbol, max_bits = 0;
    for (length = 0; length <= PK_ZIP_MAX_BITS; ++length) totals[length] = 0;
    for (symbol = 0; symbol < count; ++symbol) {
        if (lengths[symbol] > PK_ZIP_MAX_BITS) return 0;
        ++totals[lengths[symbol]];
        if (lengths[symbol] > max_bits) max_bits = lengths[symbol];
    }
    slots[1] = 0;
    for (length = 1; length < PK_ZIP_MAX_BITS; ++length)
        slots[length + 1] = slots[length] + totals[length];
    for (symbol = 0; symbol < count; ++symbol) {
        if (lengths[symbol])
            huff->symbol[slots[lengths[symbol]]++] = symbol;
    }
    for (length = 0; length <= PK_ZIP_MAX_BITS; ++length)
        huff->count[length] = totals[length];
    huff->max_bits = max_bits;
    return max_bits > 0;
}

static int pk_zip_decode(PkBits *bits, const PkZipHuff *huff) {
    int code = 0, first = 0, index = 0, length;
    for (length = 1; length <= huff->max_bits; ++length) {
        int bit = pk_bits_read(bits, 1);
        if (bit < 0) return -1;
        code |= bit;
        if (code - first < huff->count[length])
            return huff->symbol[index + (code - first)];
        index += huff->count[length];
        first = (first + huff->count[length]) << 1;
        code <<= 1;
    }
    return -1;
}

static void pk_zip_fixed_trees(PkZipHuff *literal, PkZipHuff *distance) {
    int lengths[PK_ZIP_MAX_LITERAL];
    int index;
    for (index = 0; index < 144; ++index) lengths[index] = 8;
    for (; index < 256; ++index) lengths[index] = 9;
    for (; index < 280; ++index) lengths[index] = 7;
    for (; index < PK_ZIP_MAX_LITERAL; ++index) lengths[index] = 8;
    pk_zip_build(literal, lengths, PK_ZIP_MAX_LITERAL);
    for (index = 0; index < 30; ++index) lengths[index] = 5;
    pk_zip_build(distance, lengths, 30);
}
