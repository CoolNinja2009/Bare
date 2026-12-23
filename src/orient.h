/* orient.h: the EXIF orientation of a JPEG, and pixels turned by it. Cameras
 * store a photo as the sensor saw it and say in the file which way is up; the
 * decoders (stb_image, WIC) leave the pixels as stored. Plain C, no state. */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

/* The orientation in the EXIF data of a JPEG in memory, 1 to 8: 1 (as stored) when it has none, or none that is
 * valid. 5 to 8 lie on their side: the picture's width is the stored height. Reads only the headers. */
static inline int bare__jpeg_orientation(const unsigned char *d, size_t n) {
    if (!d || n < 4 || d[0] != 0xFF || d[1] != 0xD8) return 1;
    size_t i = 2;
    while (i + 4 <= n) {
        if (d[i] != 0xFF) return 1;
        unsigned char m = d[i + 1];
        if (m == 0xFF) { i++; continue; }                                   /* fill bytes */
        if (m == 0x01 || (m >= 0xD0 && m <= 0xD7)) { i += 2; continue; }    /* markers without a length */
        if (m == 0xDA || m == 0xD9) return 1;                               /* the pixels start: no EXIF */
        size_t len = (size_t)d[i + 2] << 8 | d[i + 3];
        if (len < 2 || len > n - i - 2) return 1;
        const unsigned char *t = d + i + 4;                                 /* the segment's data */
        size_t k = len - 2;
        i += 2 + len;
        if (m != 0xE1 || k < 6 + 8 || memcmp(t, "Exif\0\0", 6)) continue;   /* APP1 is also XMP */
        t += 6, k -= 6;                                                     /* a TIFF file */
        bool big = t[0] == 'M' && t[1] == 'M';
        if (!big && !(t[0] == 'I' && t[1] == 'I')) return 1;
#define U16(at) (big ? (unsigned)t[at] << 8 | t[(at) + 1] : (unsigned)t[(at) + 1] << 8 | t[at])
        size_t ifd = big ? (size_t)U16(4) << 16 | U16(6) : (size_t)U16(6) << 16 | U16(4);
        if (ifd > k - 2) return 1;
        unsigned count = U16(ifd);
        for (size_t e = ifd + 2; count && k >= 12 && e <= k - 12; e += 12, count--) {
            if (U16(e) != 0x0112) continue;
            unsigned v = U16(e + 8);
            return U16(e + 2) == 3 && v >= 1 && v <= 8 ? (int)v : 1;        /* a SHORT */
        }
#undef U16
        return 1;
    }
    return 1;
}

/* Turns src (sw x sh RGBA, as stored) upright into dst, which is sh x sw for orientations 5 to 8. */
static inline void bare__turn(const unsigned char *src, int sw, int sh, int orientation, unsigned char *dst) {
    int w = orientation >= 5 ? sh : sw, h = orientation >= 5 ? sw : sh;
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++, dst += 4) {
            int sx = x, sy = y;
            switch (orientation) {
            case 2: sx = sw - 1 - x; break;
            case 3: sx = sw - 1 - x, sy = sh - 1 - y; break;
            case 4: sy = sh - 1 - y; break;
            case 5: sx = y, sy = x; break;
            case 6: sx = y, sy = sh - 1 - x; break;
            case 7: sx = sw - 1 - y, sy = sh - 1 - x; break;
            case 8: sx = sw - 1 - y, sy = x; break;
            default: break;
            }
            memcpy(dst, src + ((size_t)sy * (size_t)sw + (size_t)sx) * 4, 4);
        }
}
