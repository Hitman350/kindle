/* Small greyscale drawing kit: smooth polygons, circles, text at any size or angle, and dithered photos. */
#ifndef DRAW_H
#define DRAW_H
#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#pragma GCC diagnostic ignored "-Wunused-parameter"
#pragma GCC diagnostic ignored "-Wsign-compare"
#define STB_TRUETYPE_IMPLEMENTATION
#define STBTT_STATIC
#include "stb_truetype.h"
#define STB_IMAGE_IMPLEMENTATION
#define STB_IMAGE_STATIC
#define STBI_ONLY_JPEG
#define STBI_ONLY_PNG
#define STBI_NO_STDIO
#define STBI_NO_SIMD
#include "stb_image.h"
#pragma GCC diagnostic pop

#define PIXELS (1072 * 1448)
static int W = 1072, H = 1448;      /* swapped when the page is horizontal */
#define BLACK 0
#define WHITE 255

typedef stbtt_fontinfo Font;
static uint8_t canvas[PIXELS];

/* ---------- Path: a list of closed outlines, filled with the non-zero rule ---------- */

#define MAX_PTS 6000
static float px_[MAX_PTS], py_[MAX_PTS];
static int npts, start_[400], nstart;

static void path_begin(void) { npts = nstart = 0; }
static void path_move(void) { if (nstart < 399) start_[nstart++] = npts; }
static void path_to(float x, float y) { if (npts < MAX_PTS) { px_[npts] = x; py_[npts++] = y; } }

static void path_fill(int gray) {
    enum { SUB = 5, MAXX = 512 };
    static float cover[1448 + 2];
    float y0 = 1e9f, y1 = -1e9f;
    for (int i = 0; i < npts; i++) { y0 = fminf(y0, py_[i]); y1 = fmaxf(y1, py_[i]); }
    int top = y0 < 0 ? 0 : (int)y0, bot = y1 > H - 1 ? H - 1 : (int)y1;
    start_[nstart] = npts;
    for (int y = top; y <= bot; y++) {
        int lo = W, hi = -1;
        for (int s = 0; s < SUB; s++) {
            float sy = (float)y + ((float)s + .5f) / SUB, xs[MAXX];
            int dir[MAXX], n = 0;
            for (int c = 0; c < nstart; c++)
                for (int i = start_[c]; i < start_[c + 1]; i++) {
                    int j = i + 1 < start_[c + 1] ? i + 1 : start_[c];
                    if ((py_[i] <= sy) == (py_[j] <= sy) || n >= MAXX) continue;
                    float x = px_[i] + (sy - py_[i]) * (px_[j] - px_[i]) / (py_[j] - py_[i]);
                    int d = py_[i] < py_[j] ? 1 : -1, k = n++;
                    for (; k > 0 && xs[k - 1] > x; k--) { xs[k] = xs[k - 1]; dir[k] = dir[k - 1]; }
                    xs[k] = x; dir[k] = d;
                }
            for (int k = 0, w = 0; k + 1 < n; k++) {
                w += dir[k];
                if (!w) continue;
                float a = fmaxf(xs[k], 0), b = fminf(xs[k + 1], (float)W);
                if (b <= a) continue;
                int ia = (int)a, ib = (int)b;
                if (ia < lo) { for (int i = ia; i < lo && i <= W; i++) cover[i] = 0; if (hi < 0) hi = ia - 1; lo = ia; }
                for (; hi < ib; hi++) cover[hi + 1] = 0;
                if (ia == ib) cover[ia] += b - a;
                else {
                    cover[ia] += (float)(ia + 1) - a;
                    for (int i = ia + 1; i < ib; i++) cover[i] += 1;
                    cover[ib] += b - (float)ib;
                }
            }
        }
        for (int x = lo; x <= hi && x < W; x++) {
            float a = fminf(cover[x] / SUB, 1);
            uint8_t *p = canvas + y * W + x;
            if (a > 0) *p = (uint8_t)lroundf((float)*p + ((float)gray - (float)*p) * a);
        }
    }
}

/* ---------- Shapes. Angles are clock angles: degrees from 12 o'clock, clockwise ---------- */

static float polx(float x, float r, float a) { return x + r * sinf(a * (float)M_PI / 180); }
static float poly_(float y, float r, float a) { return y - r * cosf(a * (float)M_PI / 180); }

static void rect(float x, float y, float w, float h, int gray) {
    path_begin(); path_move();
    path_to(x, y); path_to(x + w, y); path_to(x + w, y + h); path_to(x, y + h);
    path_fill(gray);
}

static void line(float x0, float y0, float x1, float y1, float w, int gray) {
    float dx = x1 - x0, dy = y1 - y0, l = sqrtf(dx * dx + dy * dy);
    if (l < .001f) return;
    float nx = -dy / l * w / 2, ny = dx / l * w / 2;
    path_begin(); path_move();
    path_to(x0 + nx, y0 + ny); path_to(x1 + nx, y1 + ny); path_to(x1 - nx, y1 - ny); path_to(x0 - nx, y0 - ny);
    path_fill(gray);
}

static void arc_pts(float x, float y, float r, float a0, float a1) {
    int n = 3 + (int)(fabsf(a1 - a0) / 360 * (20 + r));
    for (int i = 0; i <= n; i++) {
        float a = a0 + (a1 - a0) * (float)i / (float)n;
        path_to(polx(x, r, a), poly_(y, r, a));
    }
}

static void disc(float x, float y, float r, int gray) {
    path_begin(); path_move(); arc_pts(x, y, r, 0, 360); path_fill(gray);
}

/* Part of a ring between two radii */
static void sector(float x, float y, float r0, float r1, float a0, float a1, int gray) {
    path_begin(); path_move(); arc_pts(x, y, r1, a0, a1); arc_pts(x, y, r0, a1, a0); path_fill(gray);
}

/* Circle outline whose outer edge is at r */
static void ring(float x, float y, float r, float w, int gray) {
    path_begin();
    path_move(); arc_pts(x, y, r, 0, 360);
    path_move(); arc_pts(x, y, r - w, 360, 0);
    path_fill(gray);
}

/* ---------- Text ---------- */

static int next_char(const char **s) {
    const unsigned char *p = (const unsigned char *)*s;
    int c = *p++, more = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : c >= 0xC0 ? 1 : 0;
    if (more) c &= 0x3F >> more;
    while (more-- && (*p & 0xC0) == 0x80) c = c << 6 | (*p++ & 0x3F);
    *s = (const char *)p;
    return c;
}

static float text_width_n(const Font *f, float size, const char *s, size_t len) {
    float k = stbtt_ScaleForMappingEmToPixels(f, size), w = 0;
    const char *end = s + len;
    while (s < end && *s) {
        int adv, lsb;
        stbtt_GetGlyphHMetrics(f, stbtt_FindGlyphIndex(f, next_char(&s)), &adv, &lsb);
        w += (float)adv * k;
    }
    return w;
}
static float text_width(const Font *f, float size, const char *s) { return text_width_n(f, size, s, strlen(s)); }

/* Draws with the baseline starting at x,y, turned by angle, with the width multiplied by squeeze */
static void text_at(const Font *f, float size, float x, float y, float angle, float squeeze, const char *s, size_t len, int gray) {
    float k = stbtt_ScaleForMappingEmToPixels(f, size), pen = 0;
    float co = cosf(angle * (float)M_PI / 180), si = sinf(angle * (float)M_PI / 180);
    const char *end = s + len;
    while (s < end && *s) {
        int g = stbtt_FindGlyphIndex(f, next_char(&s)), adv, lsb;
        stbtt_vertex *v;
        int n = stbtt_GetGlyphShape(f, g, &v);
        float lx = 0, ly = 0;
        path_begin();
#define PT(ax, ay) do { float gx = (pen + (ax) * k) * squeeze, gy = -(ay) * k; \
        path_to(x + gx * co - gy * si, y + gx * si + gy * co); } while (0)
        for (int i = 0; i < n; i++) {
            float ex = v[i].x, ey = v[i].y, ax = v[i].cx, ay = v[i].cy, bx = v[i].cx1, by = v[i].cy1;
            int steps = size > 60 ? 10 : size > 30 ? 6 : 4;
            if (v[i].type == STBTT_vmove) { path_move(); PT(ex, ey); }
            else if (v[i].type == STBTT_vline) PT(ex, ey);
            else for (int j = 1; j <= steps; j++) {
                float t = (float)j / (float)steps, u = 1 - t;
                if (v[i].type == STBTT_vcurve) PT(u * u * lx + 2 * u * t * ax + t * t * ex, u * u * ly + 2 * u * t * ay + t * t * ey);
                else PT(u * u * u * lx + 3 * u * u * t * ax + 3 * u * t * t * bx + t * t * t * ex,
                        u * u * u * ly + 3 * u * u * t * ay + 3 * u * t * t * by + t * t * t * ey);
            }
            lx = ex; ly = ey;
        }
#undef PT
        path_fill(gray);
        stbtt_FreeShape(f, v);
        stbtt_GetGlyphHMetrics(f, g, &adv, &lsb);
        pen += (float)adv * k;
    }
}

/* align: 'l', 'c' or 'r'. Returns the width. */
static float text(const Font *f, float size, float x, float y, char align, const char *s, int gray) {
    float w = text_width(f, size, s);
    text_at(f, size, align == 'l' ? x : align == 'c' ? x - w / 2 : x - w, y, 0, 1, s, strlen(s), gray);
    return w;
}

/* Wraps to max_w and max_lines, ending with "..." if cut. Returns the number of lines. Only measures if gray < 0. */
static int text_wrap(const Font *f, float size, float x, float y, float max_w, float line_h, int max_lines, const char *s, int gray) {
    int lines = 0;
    while (*s && lines < max_lines) {
        size_t fit = 0, n = 0;
        while (s[n]) {
            size_t e = n;
            while (s[e] == ' ') e++;
            while (s[e] && s[e] != ' ') e++;
            if (fit && text_width_n(f, size, s, e) > max_w) break;
            fit = n = e;
        }
        int cut = lines == max_lines - 1 && s[fit];
        if (cut) fit = strlen(s);           /* fill the line right up to the dots, even mid-word */
        while (cut && fit > 1 && text_width_n(f, size, s, fit) + text_width(f, size, "\xE2\x80\xA6") > max_w) fit--;
        while (cut && fit > 1 && (s[fit - 1] == ' ' || s[fit - 1] == ',' || (s[fit] & 0xC0) == 0x80)) fit--;
        if (gray >= 0) {
            text_at(f, size, x, y + (float)lines * line_h, 0, 1, s, fit, gray);
            if (cut) text_at(f, size, x + text_width_n(f, size, s, fit), y + (float)lines * line_h, 0, 1, "\xE2\x80\xA6", 3, gray);
        }
        lines++;
        s += fit;
        while (*s == ' ') s++;
    }
    return lines;
}

/* ---------- Pictures ---------- */

/* Fits a decoded picture into w x h. cover=1 fills and crops, cover=0 fits inside over bg. photo=1 stretches contrast
 * and dithers to the panel's 16 greys. */
static int picture(const uint8_t *data, size_t len, int x, int y, int w, int h, int cover, int bg, int photo) {
    int iw, ih, ch;
    if (!len || !stbi_info_from_memory(data, (int)len, &iw, &ih, &ch) || (long)iw * ih > 4000000L) return 0;
    uint8_t *im = stbi_load_from_memory(data, (int)len, &iw, &ih, &ch, 2);
    float *o = malloc((size_t)(w * h) * sizeof(float));
    if (!im || !o) { stbi_image_free(im); free(o); return 0; }
    float sx = (float)iw / (float)w, sy = (float)ih / (float)h, k = cover ? fminf(sx, sy) : fmaxf(sx, sy);
    float ox = ((float)iw - k * (float)w) / 2, oy = ((float)ih - k * (float)h) / 2;
    int hist[256] = {0};
    for (int j = 0; j < h; j++)
        for (int i = 0; i < w; i++) {
            int x0 = (int)floorf(ox + k * (float)i), x1 = (int)ceilf(ox + k * (float)(i + 1));
            int y0 = (int)floorf(oy + k * (float)j), y1 = (int)ceilf(oy + k * (float)(j + 1));
            float sum = 0; int n = 0;
            for (int v = y0; v < y1; v++)
                for (int u = x0; u < x1; u++, n++) {
                    if (u < 0 || v < 0 || u >= iw || v >= ih) { sum += (float)bg; continue; }
                    const uint8_t *p = im + 2 * (v * iw + u);
                    sum += (float)(p[0] * p[1] + bg * (255 - p[1])) / 255;
                }
            o[j * w + i] = n ? sum / (float)n : (float)bg;
            hist[(int)o[j * w + i]]++;
        }
    int lo = 0, hi = 255;
    if (photo) {
        for (int c = 0; lo < 100 && (c += hist[lo]) < w * h / 100; lo++) {}
        for (int c = 0; hi > 155 && (c += hist[hi]) < w * h / 100; hi--) {}
    }
    for (int j = 0; j < h; j++)
        for (int i = 0; i < w; i++) {
            float *p = o + j * w + i;
            if (photo && j == 0 && i == 0) for (int q = 0; q < w * h; q++) o[q] = (o[q] - (float)lo) * 255 / (float)(hi - lo);
            float v = fminf(fmaxf(*p, 0), 255), e;
            int out = (int)lroundf(v / 17) * 17;
            if (photo) {
                e = v - (float)out;
                if (i + 1 < w) p[1] += e * 7 / 16;
                if (j + 1 < h) { if (i) p[w - 1] += e * 3 / 16; p[w] += e * 5 / 16; if (i + 1 < w) p[w + 1] += e / 16; }
            }
            if (x + i >= 0 && x + i < W && y + j >= 0 && y + j < H) canvas[(y + j) * W + x + i] = (uint8_t)out;
        }
    stbi_image_free(im);
    free(o);
    return 1;
}
#endif
