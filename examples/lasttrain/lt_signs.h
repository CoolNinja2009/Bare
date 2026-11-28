/* lt_signs.h: the atlas of everything printed in Last Train, painted once at
 * startup on the CPU with Bare's text (bare_text_pixels) and a few shapes: the
 * door's line display (twice: "???" and Tokyo), the station sign, the spring
 * travel poster, the route map, number plates, stickers and adverts. Rust and
 * grime are added later, by the shader. Japanese text needs a Japanese font:
 * Yu Gothic or MS Gothic from Windows; elsewhere the signs keep their shapes
 * and lose their kanji. */
#ifndef LT_SIGNS_H
#define LT_SIGNS_H
#ifdef _MSC_VER
#  pragma warning(push)
#  pragma warning(disable : 4244)   /* pixel maths: ints go to float on purpose */
#endif
#include "bare.h"
#include <math.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>

#define AT 2048
static unsigned char *atlas_px;
static BareFont font_jp, font_jp_bold;

typedef struct Rgb { unsigned char r, g, b; } Rgb;
static Rgb rgb(int r, int g, int b) { Rgb c = { (unsigned char)r, (unsigned char)g, (unsigned char)b }; return c; }

static void blend_px(int x, int y, Rgb c, float a) {
    if (x < 0 || y < 0 || x >= AT || y >= AT || a <= 0) return;
    unsigned char *p = atlas_px + ((size_t)y * AT + (size_t)x) * 4;
    if (a > 1) a = 1;
    p[0] = (unsigned char)(p[0] + (c.r - p[0]) * a);
    p[1] = (unsigned char)(p[1] + (c.g - p[1]) * a);
    p[2] = (unsigned char)(p[2] + (c.b - p[2]) * a);
    p[3] = 255;
}
static void fill(int x, int y, int w, int h, Rgb c) {
    for (int j = y; j < y + h; j++)
        for (int i = x; i < x + w; i++) blend_px(i, j, c, 1);
}
static void frame_rect(int x, int y, int w, int h, int t, Rgb c) {
    fill(x, y, w, t, c), fill(x, y + h - t, w, t, c), fill(x, y, t, h, c), fill(x + w - t, y, t, h, c);
}
static void disc(float cx, float cy, float r, Rgb c, float a) {
    for (int j = (int)(cy - r - 1); j <= (int)(cy + r + 1); j++)
        for (int i = (int)(cx - r - 1); i <= (int)(cx + r + 1); i++) {
            float d = sqrtf((i + 0.5f - cx) * (i + 0.5f - cx) + (j + 0.5f - cy) * (j + 0.5f - cy));
            float cov = r + 0.5f - d;
            if (cov > 0) blend_px(i, j, c, (cov > 1 ? 1 : cov) * a);
        }
}
static void ring_(float cx, float cy, float r, float w, Rgb c) {
    for (int j = (int)(cy - r - w); j <= (int)(cy + r + w); j++)
        for (int i = (int)(cx - r - w); i <= (int)(cx + r + w); i++) {
            float d = fabsf(sqrtf((i + 0.5f - cx) * (i + 0.5f - cx) + (j + 0.5f - cy) * (j + 0.5f - cy)) - r);
            float cov = w / 2 + 0.5f - d;
            if (cov > 0) blend_px(i, j, c, cov > 1 ? 1 : cov);
        }
}
static void line_(float x0, float y0, float x1, float y1, float w, Rgb c) {
    float dx = x1 - x0, dy = y1 - y0, l2 = dx * dx + dy * dy;
    int ax = (int)fminf(x0, x1) - (int)w - 1, bx = (int)fmaxf(x0, x1) + (int)w + 1;
    int ay = (int)fminf(y0, y1) - (int)w - 1, by = (int)fmaxf(y0, y1) + (int)w + 1;
    for (int j = ay; j <= by; j++)
        for (int i = ax; i <= bx; i++) {
            float px = i + 0.5f - x0, py = j + 0.5f - y0;
            float t = l2 > 0 ? (px * dx + py * dy) / l2 : 0;
            t = t < 0 ? 0 : t > 1 ? 1 : t;
            float ex = px - t * dx, ey = py - t * dy;
            float cov = w / 2 + 0.5f - sqrtf(ex * ex + ey * ey);
            if (cov > 0) blend_px(i, j, c, cov > 1 ? 1 : cov);
        }
}
static float text_width(const char *s, BareFont f, float size) {
    float adv = 0;
    unsigned char *m = bare_text_pixels(s, f, size, NULL, NULL, NULL, NULL, &adv);
    free(m);
    return adv;
}
/* Text with its baseline at y; align 0 left, 1 centre, 2 right of x. */
static float text(const char *s, BareFont f, float size, float x, float y, int align, Rgb c) {
    int w = 0, h = 0, ox = 0, oy = 0;
    float adv = 0;
    unsigned char *m = bare_text_pixels(s, f, size, &w, &h, &ox, &oy, &adv);
    if (align == 1) x -= adv / 2;
    else if (align == 2) x -= adv;
    if (m) {
        for (int j = 0; j < h; j++)
            for (int i = 0; i < w; i++) blend_px((int)x + ox + i, (int)y + oy + j, c, m[j * w + i] / 255.0f);
        free(m);
    }
    return adv;
}
/* Text squeezed (or stretched) to a width. */
static void text_fit(const char *s, BareFont f, float size, float x, float y, float maxw, int align, Rgb c) {
    float w = text_width(s, f, size);
    if (w > maxw && w > 0) size *= maxw / w;
    text(s, f, size, x, y, align, c);
}
static void badge(int x, int y, int w, int h, const char *top, const char *bottom, Rgb border, Rgb ink, Rgb bg) {
    fill(x, y, w, h, bg);
    frame_rect(x, y, w, h, h / 14 + 2, border);
    text(top, font_jp_bold, h * 0.34f, x + w / 2.0f, y + h * 0.42f, 1, ink);
    text(bottom, font_jp_bold, h * 0.42f, x + w / 2.0f, y + h * 0.88f, 1, ink);
}

static const Rgb INK = { 25, 25, 25 }, WHITE = { 238, 238, 232 }, JRGREEN = { 40, 150, 60 }, RED = { 200, 30, 30 };

/* The line display over a door (1024 x 256 at y0): the line, the stations, where we are. */
static void paint_lcd(int y0, int tokyo) {
    fill(0, y0, 1024, 256, rgb(232, 232, 226));
    fill(0, y0, 1024, 46, rgb(52, 50, 54));
    badge(18, y0 + 8, 40, 32, "", "JY", JRGREEN, rgb(255, 255, 255), rgb(60, 60, 60));
    text(tokyo ? "\xE7\xB5\x82\xE7\x82\xB9" : "\xEF\xBC\x9F\xEF\xBC\x9F", font_jp_bold, 26, 70, y0 + 34, 0, rgb(255, 255, 255));
    text(tokyo ? "TERMINAL" : "-- -- -- --", font_jp_bold, 24, 140, y0 + 34, 0, rgb(255, 255, 255));
    badge(26, y0 + 92, 72, 84, "JY", tokyo ? "01" : "??", JRGREEN, INK, rgb(250, 250, 246));
    text(tokyo ? "\xE7\xB5\x82\xE7\x82\xB9" : "\xE6\xAC\xA1\xE3\x81\xAF", font_jp, 24, 120, y0 + 86, 0, INK);   /* 終点 / 次は */
    text_fit(tokyo ? "\xE6\x9D\xB1\xE4\xBA\xAC" : "\xEF\xBC\x9F\xEF\xBC\x9F\xEF\xBC\x9F", font_jp_bold, 84, 116, y0 + 172, 230, 0, INK);
    text(tokyo ? "T\xC5\x8Dky\xC5\x8D  (\xE5\x9C\xB0\xE4\xB8\x8B B4)" : "???????  (\xE5\x9C\xB0\xE4\xB8\x8B B4)", font_jp, 26, 122, y0 + 226, 0, INK);
    /* the stations: three passed, then here, then nothing */
    const char *names[4] = { "\xE5\xBE\xA1\xE5\xBE\x92\xE7\x94\xBA", "\xE7\xA7\x8B\xE8\x91\x89\xE5\x8E\x9F",
                             "\xE7\xA5\x9E\xE7\x94\xB0", tokyo ? "\xE6\x9D\xB1\xE4\xBA\xAC" : "\xEF\xBC\x9F\xEF\xBC\x9F\xEF\xBC\x9F" };
    const char *codes[4] = { "JY04", "JY03", "JY02", tokyo ? "JY01" : "JY??" };
    float x0 = 430, step = 128, yl = y0 + 150;
    line_(x0 - 20, yl, x0 + 4 * step + 40, yl, 9, JRGREEN);
    line_(x0 + 4 * step + 40, yl, x0 + 4 * step + 18, yl - 14, 6, JRGREEN);
    line_(x0 + 4 * step + 40, yl, x0 + 4 * step + 18, yl + 14, 6, JRGREEN);
    for (int i = 0; i < 4; i++) {
        float x = x0 + step * (float)i;
        int here = i == 3;
        text_fit(names[i], font_jp_bold, 34, x, yl - 40, 120, 1, here && tokyo ? RED : INK);
        if (here) { disc(x, yl, 15, tokyo ? RED : rgb(120, 120, 120), 1); ring_(x, yl, 15, 3, rgb(90, 20, 20)); }
        else { disc(x, yl, 11, rgb(250, 250, 250), 1); ring_(x, yl, 11, 3, JRGREEN); }
        text(codes[i], font_jp_bold, 24, x, yl + 52, 1, INK);
    }
    text("----", font_jp_bold, 34, x0 + step * 4, yl - 40, 1, INK);
}

/* The station sign (1024 x 512 at y0). */
static void paint_sign(int y0) {
    fill(0, y0, 1024, 512, rgb(226, 222, 206));
    frame_rect(0, y0, 1024, 512, 10, rgb(70, 66, 60));
    text("\xE3\x81\xA8\xE3\x81\x86\xE3\x81\x8D\xE3\x82\x87\xE3\x81\x86", font_jp, 48, 512, y0 + 88, 1, INK);   /* とうきょう */
    text("\xE6\x9D\xB1  \xE4\xBA\xAC", font_jp_bold, 200, 512, y0 + 290, 1, INK);                              /* 東京 */
    fill(800, y0 + 104, 62, 56, rgb(226, 222, 206));
    frame_rect(800, y0 + 104, 62, 56, 4, INK);
    text("\xE5\xB1\xB1\xE5\x8C\xBA", font_jp_bold, 26, 831, y0 + 142, 1, INK);                                 /* 山区 */
    text("\xE3\x81\x8B\xE3\x82\x93\xE3\x81\xA0", font_jp, 30, 34, y0 + 150, 0, INK);                           /* かんだ */
    text("\xE7\xA5\x9E\xE7\x94\xB0", font_jp_bold, 58, 34, y0 + 220, 0, INK);                                  /* 神田 */
    text("Kanda", font_jp, 32, 36, y0 + 262, 0, INK);
    badge(38, y0 + 280, 46, 54, "JY", "02", JRGREEN, INK, rgb(226, 222, 206));
    text("Tokyo", font_jp_bold, 64, 470, y0 + 380, 1, INK);
    badge(600, y0 + 328, 50, 58, "JY", "01", JRGREEN, INK, rgb(226, 222, 206));
    fill(10, y0 + 402, 1004, 48, rgb(20, 110, 55));
    fill(380, y0 + 408, 36, 36, rgb(110, 200, 90));
    line_(840, y0 + 426, 940, y0 + 426, 8, rgb(240, 240, 240));
    line_(940, y0 + 426, 912, y0 + 408, 7, rgb(240, 240, 240));
    line_(940, y0 + 426, 912, y0 + 444, 7, rgb(240, 240, 240));
}

/* The spring travel poster (1024 x 512 at x0, y0). */
static void paint_poster(int x0, int y0) {
    for (int j = 0; j < 512; j++) {
        float t = j / 511.0f;
        Rgb c = rgb((int)(60 + 170 * t), (int)(70 + 90 * t), (int)(140 + 40 * t));
        for (int i = 0; i < 560; i++) blend_px(x0 + i, y0 + j, c, 1);
    }
    fill(x0 + 560, y0, 464, 512, rgb(244, 240, 232));
    /* the tower: a tapering lattice */
    float tx = x0 + 170;
    for (int j = 40; j < 512; j++) {
        float w = 6 + (j - 40) * 0.05f;
        for (int i = (int)(tx - w); i <= (int)(tx + w); i++) blend_px(i, y0 + j, rgb(40, 40, 70), 0.9f);
    }
    fill((int)tx - 14, y0 + 170, 28, 14, rgb(50, 50, 80));
    fill((int)tx - 18, y0 + 260, 36, 12, rgb(50, 50, 80));
    /* blossom: clouds of pink dots */
    srand(7);
    for (int k = 0; k < 2600; k++) {
        float cx = (float)(rand() % 600), cy = (float)(rand() % 300);
        float d = sqrtf((cx - 420) * (cx - 420) / 2.0f + cy * cy) ;
        if (d > 330 && cx > 120) continue;
        disc(x0 + cx, y0 + cy, 2.0f + (float)(rand() % 6), rgb(240, 170 + rand() % 50, 200 + rand() % 40), 0.7f);
    }
    /* a bullet train along the bottom */
    fill(x0 + 20, y0 + 430, 540, 46, rgb(240, 240, 244));
    disc(x0 + 560, y0 + 453, 23, rgb(240, 240, 244), 1);
    fill(x0 + 20, y0 + 458, 560, 7, rgb(30, 70, 160));
    for (int i = 0; i < 14; i++) fill(x0 + 40 + i * 36, y0 + 440, 22, 10, rgb(40, 50, 70));
    text("\xE6\x98\xA5\xE3\x81\xAE\xE6\x97\x85", font_jp_bold, 118, x0 + 790, y0 + 200, 1, rgb(160, 40, 70));   /* 春の旅 */
    text("\xE6\x96\xB0\xE5\xB9\xB9\xE7\xB7\x9A", font_jp_bold, 74, x0 + 790, y0 + 320, 1, rgb(30, 50, 110));    /* 新幹線 */
    text("\xE3\x81\x93\xE3\x81\xAE\xE6\x98\xA5\xE3\x80\x81\xE6\x96\xB0\xE3\x81\x97\xE3\x81\x84\xE6\x97\x85\xE3\x81\xB8\xE3\x80\x82",
         font_jp, 30, x0 + 790, y0 + 400, 1, INK);                                                                  /* この春、新しい旅へ。 */
    text("JR", font_jp_bold, 34, x0 + 990, y0 + 488, 2, rgb(30, 120, 60));
}

/* The Yamanote loop (512 x 512 at x0, y0). */
static void paint_route(int x0, int y0) {
    fill(x0, y0, 512, 512, rgb(244, 244, 238));
    fill(x0, y0, 512, 56, rgb(40, 130, 60));
    text("JR\xE6\x9D\xB1\xE6\x97\xA5\xE6\x9C\xAC  \xE8\xB7\xAF\xE7\xB7\x9A\xE6\xA1\x88\xE5\x86\x85", font_jp_bold, 30, x0 + 20, y0 + 40, 0, WHITE);
    float cx = x0 + 256, cy = y0 + 290, r = 160;
    line_(x0 + 40, cy + 10, x0 + 472, cy - 30, 10, rgb(230, 120, 40));
    ring_(cx, cy, r, 14, rgb(120, 190, 60));
    for (int k = 0; k < 29; k++) {
        float a = k * 6.2832f / 29;
        float x = cx + cosf(a) * r, y = cy + sinf(a) * r;
        disc(x, y, 6, rgb(255, 255, 255), 1);
        ring_(x, y, 6, 2, INK);
    }
    disc(cx + r * 0.97f, cy + r * 0.2f, 11, RED, 1);
    text("\xE6\x9D\xB1\xE4\xBA\xAC", font_jp_bold, 26, cx + r - 70, cy + r * 0.2f + 8, 2, RED);
    for (int k = 0; k < 6; k++) fill(x0 + 30, y0 + 470 + (k % 2) * 16, 120 + 40 * (k % 3), 6, rgb(150, 150, 150));
}

static void paint_small(void) {
    /* car number plate */
    fill(1536, 512, 512, 128, rgb(22, 22, 24));
    frame_rect(1536, 512, 512, 128, 4, rgb(120, 120, 120));
    text("\xE3\x82\xAF\xE3\x83\x8F  204-17", font_jp_bold, 62, 1560, 512 + 78, 0, WHITE);
    text("\xE6\x9D\xB1\xE6\x97\xA5\xE6\x9C\xAC\xE6\x97\x85\xE5\xAE\xA2\xE9\x89\x84\xE9\x81\x93  2026", font_jp, 24, 1562, 512 + 114, 0, rgb(170, 170, 170));
    /* door sticker */
    fill(1536, 640, 512, 128, rgb(236, 228, 200));
    fill(1548, 652, 104, 104, rgb(220, 90, 30));
    disc(1600, 704, 32, rgb(250, 240, 220), 1);
    line_(1580, 704, 1620, 704, 8, rgb(220, 90, 30));
    text("\xE3\x83\x89\xE3\x82\xA2\xE3\x81\xAB\xE3\x81\x94\xE6\xB3\xA8\xE6\x84\x8F", font_jp_bold, 48, 1670, 640 + 64, 0, INK);
    text("CAUTION - MIND THE DOORS", font_jp, 22, 1672, 640 + 104, 0, INK);
    /* the high-voltage label */
    fill(1536, 768, 512, 256, rgb(228, 186, 24));
    frame_rect(1546, 778, 492, 236, 8, INK);
    text("\xE9\xAB\x98\xE9\x9B\xBB\xE5\x9C\xA7\xE5\x8D\xB1\xE9\x99\xBA", font_jp_bold, 84, 1792, 768 + 140, 1, INK);
    text("DANGER  HIGH VOLTAGE", font_jp_bold, 32, 1792, 768 + 208, 1, INK);
    /* the hanging car's number */
    fill(1024, 1024, 512, 128, rgb(200, 200, 196));
    text("\xE3\x82\xAF\xE3\x83\x8F  205-01", font_jp_bold, 70, 1280, 1024 + 92, 1, rgb(40, 40, 40));
}

static void paint_ads(void) {
    struct { Rgb bg, ink; const char *big, *small; } ads[3] = {
        { { 30, 80, 160 }, { 250, 250, 250 }, "\xE8\x8B\xB1\xE4\xBC\x9A\xE8\xA9\xB1", "\xE3\x81\xAF\xE3\x81\x98\xE3\x82\x81\xE3\x82\x88\xE3\x81\x86 \xE4\xBB\x8A\xE6\x97\xA5\xE3\x81\x8B\xE3\x82\x89" },
        { { 235, 140, 30 }, { 40, 20, 10 }, "\xE6\x96\xB0\xE7\x99\xBA\xE5\xA3\xB2", "\xE3\x81\xBB\xE3\x81\xA3\xE3\x81\xA8 \xE3\x83\xAC\xE3\x83\xA2\xE3\x83\xB3" },
        { { 40, 120, 80 }, { 245, 245, 240 }, "\xE9\xA7\x85\xE5\xBE\x92\xE6\xAD\xA9 5\xE5\x88\x86", "\xE6\x96\xB0\xE7\xAF\x89\xE3\x83\x9E\xE3\x83\xB3\xE3\x82\xB7\xE3\x83\xA7\xE3\x83\xB3" },
    };
    for (int i = 0; i < 3; i++) {
        int y = 1024 + 256 * i;
        fill(0, y, 1024, 256, rgb(240, 236, 226));
        fill(0, y, 420, 256, ads[i].bg);
        disc(210, y + 128, 80 + 10 * i, rgb(255, 255, 255), 0.25f);
        text(ads[i].big, font_jp_bold, 92, 210, y + 160, 1, ads[i].ink);
        text(ads[i].small, font_jp_bold, 58, 720, y + 120, 1, INK);
        for (int k = 0; k < 3; k++) fill(480, y + 160 + k * 22, 300 + 60 * (k % 2), 8, rgb(150, 150, 150));
    }
}

static BareImage build_atlas(void) {
    font_jp = bare_font_load("C:/Windows/Fonts/YuGothM.ttc");
    font_jp_bold = bare_font_load("C:/Windows/Fonts/YuGothB.ttc");
    if (!font_jp) font_jp = bare_font_load("C:/Windows/Fonts/msgothic.ttc");
    if (!font_jp_bold) font_jp_bold = font_jp;
    atlas_px = calloc((size_t)AT * AT, 4);
    if (!atlas_px) return 0;
    fill(0, 0, AT, AT, rgb(128, 128, 128));
    paint_lcd(0, 0);
    paint_lcd(256, 1);
    paint_sign(512);
    paint_poster(1024, 0);
    paint_route(1024, 512);
    paint_small();
    paint_ads();
    const char *dump = getenv("LT_DUMP_ATLAS");   /* a .ppm of the atlas, to look at */
    if (dump) {
        FILE *f = fopen(dump, "wb");
        if (f) {
            fprintf(f, "P6 %d %d 255\n", AT, AT);
            for (size_t i = 0; i < (size_t)AT * AT; i++) fwrite(atlas_px + i * 4, 1, 3, f);
            fclose(f);
        }
    }
    BareImage img = bare_texture(.width = AT, .height = AT, .rgba8 = atlas_px, .mipmaps = true, .srgb = true);
    free(atlas_px);
    atlas_px = NULL;
    return img;
}

#ifdef _MSC_VER
#  pragma warning(pop)
#endif
#endif
