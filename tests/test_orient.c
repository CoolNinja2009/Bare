/* test_orient.c: the EXIF orientation of a JPEG (orient.h), on headers and pixels written here. */
#include "bare_test.h"
#include "orient.h"
#include <stdlib.h>

static size_t put(unsigned char *d, size_t at, const void *p, size_t n) { memcpy(d + at, p, n); return at + n; }
static size_t put16(unsigned char *d, size_t at, bool big, unsigned v) {
    d[at] = (unsigned char)(big ? v >> 8 : v), d[at + 1] = (unsigned char)(big ? v : v >> 8);
    return at + 2;
}

/* A JPEG's headers: APP0, an XMP APP1, then EXIF whose first directory is at `ifd` with a second tag before the
 * orientation. */
static size_t header(unsigned char *d, bool big, unsigned ifd, unsigned type, unsigned value) {
    static const unsigned char start[] = { 0xFF, 0xD8, 0xFF, 0xE0, 0, 4, 0, 0, 0xFF, 0xE1, 0, 9, 'h', 't', 't', 'p', ':', '/', '/' };
    size_t at = put(d, 0, start, sizeof start);
    at = put(d, at, "\xFF\xFF\xE1\0\x2E" "Exif\0\0", 11);   /* a fill byte; 2 + 6 + 38 bytes */
    size_t tiff = at;
    memset(d + at, 0, 38);
    at = put(d, at, big ? "MM" : "II", 2);
    at = put16(d, at, big, 42);
    at = put16(d, at, big, big ? ifd >> 16 : ifd & 0xFFFF);
    at = put16(d, at, big, big ? ifd & 0xFFFF : ifd >> 16);
    at = put16(d, at, big, 2);
    at = put16(d, at, big, 0x010F), at = put16(d, at, big, 2), at += 8;
    at = put16(d, at, big, 0x0112), at = put16(d, at, big, type);
    at = put16(d, at, big, big ? 0 : 1), at = put16(d, at, big, big ? 1 : 0);
    put16(d, at, big, value);
    return put(d, tiff + 38, "\xFF\xDA\0\2", 4);
}

TEST(reads_all_orientations_in_both_byte_orders) {
    unsigned char d[128];
    for (int big = 0; big < 2; big++)
        for (unsigned v = 1; v <= 8; v++) {
            size_t n = header(d, big != 0, 8, 3, v);
            CHECK(bare__jpeg_orientation(d, n) == (int)v);
        }
}

TEST(bad_headers_mean_as_stored) {
    unsigned char d[128];
    CHECK(bare__jpeg_orientation(NULL, 0) == 1);
    CHECK(bare__jpeg_orientation((const unsigned char *)"\x89PNG\r\n\x1a\n", 8) == 1);
    CHECK(bare__jpeg_orientation(d, header(d, true, 8, 3, 0)) == 1);
    CHECK(bare__jpeg_orientation(d, header(d, true, 8, 3, 9)) == 1);
    CHECK(bare__jpeg_orientation(d, header(d, false, 8, 4, 6)) == 1);            /* not a SHORT */
    CHECK(bare__jpeg_orientation(d, header(d, false, 0x7FFFFFF0u, 3, 6)) == 1);  /* outside the segment */
    CHECK(bare__jpeg_orientation(d, header(d, false, 0xFFFFFFFFu, 3, 6)) == 1);
    CHECK(bare__jpeg_orientation(d, header(d, false, 37, 3, 6)) == 1);
}

/* Every cut is read from a block of exactly that size, so a sanitizer sees a read past the end. */
TEST(cut_files_do_not_read_past_the_end) {
    unsigned char d[128];
    size_t n = header(d, true, 8, 3, 6);
    for (size_t cut = 0; cut < n; cut++) {
        unsigned char *p = malloc(cut ? cut : 1);
        CHECK(p != NULL);
        memcpy(p, d, cut);
        int o = bare__jpeg_orientation(p, cut);
        free(p);
        CHECK(o == 1 || o == 6);
    }
}

/* The picture abc / def as a camera stores it for each orientation (EXIF 2.3, tag 274). */
TEST(turns_every_orientation_upright) {
    static const char *const stored[9] = { "", "abcdef", "cbafed", "fedcba", "defabc", "adbecf", "cfbead", "fcebda", "daebfc" };
    for (int o = 1; o <= 8; o++) {
        int sw = o >= 5 ? 2 : 3, sh = o >= 5 ? 3 : 2;
        unsigned char src[24], dst[24];
        for (int i = 0; i < 6; i++)
            for (int c = 0; c < 4; c++) src[i * 4 + c] = (unsigned char)(stored[o][i] + 50 * c - (c == 3 ? 50 : 0));
        bare__turn(src, sw, sh, o, dst);
        for (int i = 0; i < 6; i++)
            for (int c = 0; c < 4; c++) CHECK(dst[i * 4 + c] == (unsigned char)("abcdef"[i] + 50 * c - (c == 3 ? 50 : 0)));
    }
}

int main(void) {
    RUN(reads_all_orientations_in_both_byte_orders);
    RUN(bad_headers_mean_as_stored);
    RUN(cut_files_do_not_read_past_the_end);
    RUN(turns_every_orientation_upright);
    return test_report();
}
