/* The Beater's snapshot file (src/beater.c), without a window or a GPU: one path per program and title, frames
 * round-trip with padded rows, and anything that isn't a whole snapshot is refused. */
#include "bare_test.h"
#include "beater.h"
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void temp_path(char *out, size_t cap, const char *name) {
    const char *tmp = getenv("TEMP");
    if (!tmp) tmp = getenv("TMPDIR");
    snprintf(out, cap, "%s/%s", tmp ? tmp : ".", name);
}

TEST(one_path_per_title) {
    char a[1024], a2[1024], b[1024];
    if (!bare__beater_path("My App", a, sizeof a)) return;   /* no cache folder here: nothing to check */
    CHECK(bare__beater_path("My App", a2, sizeof a2));
    CHECK(bare__beater_path("Other", b, sizeof b));
    CHECK(strcmp(a, a2) == 0);
    CHECK(strcmp(a, b) != 0);
    CHECK(strstr(a, ".beat") != NULL);
    char tiny[8];
    CHECK(!bare__beater_path("My App", tiny, sizeof tiny));
}

TEST(round_trips_padded_rows) {
    char path[512];
    temp_path(path, sizeof path, "bare_test_beater.beat");
    enum { W = 5, H = 3, PITCH = W * 4 + 12 };
    unsigned char src[PITCH * H];
    for (int i = 0; i < (int)sizeof src; i++) src[i] = (unsigned char)(i * 7 + 1);
    CHECK(bare__beater_save(path, src, W, H, PITCH, true));
    int w = 0, h = 0;
    bool bgra = false;
    unsigned char *got = bare__beater_load(path, &w, &h, &bgra);
    CHECK(got != NULL);
    CHECK(w == W && h == H && bgra);
    if (got)
        for (int y = 0; y < H; y++) CHECK(memcmp(got + y * W * 4, src + y * PITCH, W * 4) == 0);
    free(got);
    /* Saving again replaces it. */
    CHECK(bare__beater_save(path, src, W, H, PITCH, false));
    got = bare__beater_load(path, &w, &h, &bgra);
    CHECK(got && !bgra);
    free(got);
    remove(path);
}

TEST(refuses_bad_files) {
    char path[512];
    temp_path(path, sizeof path, "bare_test_beater_bad.beat");
    int w, h;
    bool bgra;
    remove(path);
    CHECK(bare__beater_load(path, &w, &h, &bgra) == NULL);   /* missing */
    CHECK(bare__beater_load(NULL, &w, &h, &bgra) == NULL);

    FILE *f = fopen(path, "wb");
    CHECK(f != NULL);
    if (f) { fputs("not a snapshot at all", f); fclose(f); }
    CHECK(bare__beater_load(path, &w, &h, &bgra) == NULL);   /* wrong magic */

    unsigned char px[2 * 2 * 4] = { 0 };
    CHECK(bare__beater_save(path, px, 2, 2, 8, false));
    f = fopen(path, "r+b");   /* cut it short: the header promises more pixels than are there */
    if (f) {
        uint32_t header[5];
        CHECK(fread(header, sizeof header, 1, f) == 1);
        header[3] = 100;   /* height */
        fseek(f, 0, SEEK_SET);
        fwrite(header, sizeof header, 1, f);
        fclose(f);
    }
    CHECK(bare__beater_load(path, &w, &h, &bgra) == NULL);
    remove(path);
}

TEST(refuses_bad_frames) {
    char path[512];
    temp_path(path, sizeof path, "bare_test_beater_args.beat");
    unsigned char px[16] = { 0 };
    CHECK(!bare__beater_save(path, NULL, 2, 2, 8, false));
    CHECK(!bare__beater_save(path, px, 0, 2, 8, false));
    CHECK(!bare__beater_save(path, px, 2, 2, 4, false));   /* pitch shorter than a row */
    CHECK(!bare__beater_save(NULL, px, 2, 2, 8, false));
    CHECK(!bare__beater_save(path, px, 100000, 1, 400000, false));
}

int main(void) {
    RUN(one_path_per_title);
    RUN(round_trips_padded_rows);
    RUN(refuses_bad_files);
    RUN(refuses_bad_frames);
    return test_report();
}
