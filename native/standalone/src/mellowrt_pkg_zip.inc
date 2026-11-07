/* ── .mpkg archives: CRC32, inflate, and the ZIP reader and writer ──────── */

#define PK_ZIP_MAX_BITS 15
#define PK_ZIP_MAX_LITERAL 288
#define PK_ZIP_MAX_DISTANCE 32
#define PK_ZIP_MAX_CODE_LENGTH 19
#define PK_ZIP_EOCD_SIGNATURE 0x06054b50u
#define PK_ZIP_CENTRAL_SIGNATURE 0x02014b50u
#define PK_ZIP_LOCAL_SIGNATURE 0x04034b50u
#define PK_ZIP_EOCD_SCAN_WINDOW 65557u
#define PK_ZIP_MAX_ENTRY (64u * 1024u * 1024u)

typedef struct {
    const unsigned char *data;
    size_t size;
    size_t bit;
} PkBits;

typedef struct {
    int count[PK_ZIP_MAX_BITS + 1];
    int symbol[PK_ZIP_MAX_LITERAL];
    int max_bits;
} PkZipHuff;

static unsigned long pk_crc32(const unsigned char *data, size_t len) {
    static const unsigned long table[16] = {
        0x00000000u, 0x1db71064u, 0x3b6e20c8u, 0x26d930ac,
        0x76dc4190u, 0x6b6b51f4u, 0x4db26158u, 0x5005713cu,
        0xedb88320u, 0xf00f9344u, 0xd6d6a3e8u, 0xcb61b38cu,
        0x9b64c2b0u, 0x86d3d2d4u, 0xa00ae278u, 0xbdbdf21cu
    };
    unsigned long crc = 0xffffffffu;
    size_t i;
    for (i = 0; i < len; ++i) {
        crc ^= data[i];
        crc = table[crc & 15u] ^ (crc >> 4);
        crc = table[crc & 15u] ^ (crc >> 4);
    }
    return crc ^ 0xffffffffu;
}

static int pk_bits_read(PkBits *bits, int count) {
    unsigned long value = 0;
    int i;
    if (count <= 0) return 0;
    if (bits->bit + (size_t)count > bits->size * 8u) return -1;
    for (i = 0; i < count; ++i) {
        size_t position = bits->bit + (size_t)i;
        unsigned long byte = bits->data[position / 8u];
        if (byte & (1u << (position % 8u))) value |= 1ul << i;
    }
    bits->bit += (size_t)count;
    return (int)value;
}

static void pk_bits_align(PkBits *bits) {
    bits->bit = (bits->bit + 7u) & ~(size_t)7;
}

#include "mellowrt_pkg_zip_part1.inc"
#include "mellowrt_pkg_zip_part2.inc"
#include "mellowrt_pkg_zip_part3.inc"
#include "mellowrt_pkg_zip_part4.inc"
