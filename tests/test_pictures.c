/* Looks at pictures that `bare test` made:
 *
 *     test_pictures pixel FILE X Y RRGGBB    this pixel has this colour
 *     test_pictures like A B MOST            no channel of a pixel differs by more than MOST */
#define STB_IMAGE_IMPLEMENTATION
#define STB_IMAGE_STATIC
#if defined(_MSC_VER)
#  pragma warning(push, 0)
#  pragma warning(disable : 4505)
#elif defined(__GNUC__)
#  pragma GCC diagnostic push
#  pragma GCC diagnostic ignored "-Wunused-function"
#endif
#include "stb_image.h"
#if defined(_MSC_VER)
#  pragma warning(pop)
#elif defined(__GNUC__)
#  pragma GCC diagnostic pop
#endif
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static unsigned char *load(const char *path, int *w, int *h) {
    unsigned char *px = stbi_load(path, w, h, NULL, 3);
    if (!px) printf("can't read %s\n", path), exit(1);
    return px;
}

static int pixel(const char *path, int x, int y, const char *want) {
    int w, h;
    unsigned char *px = load(path, &w, &h);
    if (x < 0 || y < 0 || x >= w || y >= h) { printf("%s is %dx%d\n", path, w, h); return 1; }
    char is[8];
    const unsigned char *p = px + (y * w + x) * 3;
    snprintf(is, sizeof is, "%02X%02X%02X", p[0], p[1], p[2]);
    printf("%s: %d,%d is %s\n", path, x, y, is);
    return strcmp(is, want) != 0;
}

static int like(const char *a, const char *b, int most) {
    int w, h, bw, bh, largest = 0, at = 0, differ = 0, over = 0;
    unsigned char *p = load(a, &w, &h), *q = load(b, &bw, &bh);
    if (w != bw || h != bh) { printf("%dx%d and %dx%d\n", w, h, bw, bh); return 1; }
    for (int i = 0; i < w * h; i++) {
        int d = 0;
        for (int k = 0; k < 3; k++) if (abs(p[i * 3 + k] - q[i * 3 + k]) > d) d = abs(p[i * 3 + k] - q[i * 3 + k]);
        differ += d > 0, over += d > most;
        if (d > largest) largest = d, at = i;
    }
    printf("%s: of %d pixels %d differ, %d by more than %d; most: %d, at %d,%d\n", a, w * h, differ, over, most, largest, at % w, at / w);
    return largest > most;
}

int main(int argc, char **argv) {
    if (argc == 6 && !strcmp(argv[1], "pixel")) return pixel(argv[2], atoi(argv[3]), atoi(argv[4]), argv[5]);
    if (argc == 5 && !strcmp(argv[1], "like")) return like(argv[2], argv[3], atoi(argv[4]));
    return 2;
}
