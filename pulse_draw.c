/* PULSE: colour from a cover, the backdrop, layout and focus. */
#include "pulse_draw.h"

#include <math.h>
#include <string.h>

#define R8(c) ((((c) >> 11) & 31) * 255 / 31)
#define G8(c) ((((c) >> 5) & 63) * 255 / 63)
#define B8(c) (((c) & 31) * 255 / 31)

static float clampf(float v, float lo, float hi) {
    return v < lo ? lo : v > hi ? hi : v;
}

static void rgb_to_hls(float r, float g, float b, float *h, float *l, float *s) {
    float mx = fmaxf(r, fmaxf(g, b)), mn = fminf(r, fminf(g, b)), d = mx - mn;
    *l = (mx + mn) / 2;
    if (d <= 0) { *h = *s = 0; return; }
    *s = *l <= 0.5f ? d / (mx + mn) : d / (2 - mx - mn);
    float hh = mx == r ? (g - b) / d : mx == g ? 2 + (b - r) / d : 4 + (r - g) / d;
    hh /= 6;
    *h = hh < 0 ? hh + 1 : hh;
}

static float hue_part(float m1, float m2, float h) {
    h -= floorf(h);
    if (h < 1.0f / 6) return m1 + (m2 - m1) * h * 6;
    if (h < 0.5f) return m2;
    if (h < 2.0f / 3) return m1 + (m2 - m1) * (2.0f / 3 - h) * 6;
    return m1;
}

static uint32_t hls_to_rgb(float h, float l, float s) {
    float m2 = l <= 0.5f ? l * (1 + s) : l + s - l * s, m1 = 2 * l - m2;
    int r = (int)(hue_part(m1, m2, h + 1.0f / 3) * 255 + 0.5f);
    int g = (int)(hue_part(m1, m2, h) * 255 + 0.5f);
    int b = (int)(hue_part(m1, m2, h - 1.0f / 3) * 255 + 0.5f);
    return (uint32_t)r << 16 | (uint32_t)g << 8 | (uint32_t)b;
}

/* Average of the cell [x0,x1) x [y0,y1) of an RGB565 picture, 0..255 each. */
static void cell_average(const uint16_t *px, int w, int x0, int x1, int y0, int y1,
                         int *r, int *g, int *b) {
    long sr = 0, sg = 0, sb = 0, n = 0;
    if (x1 <= x0) x1 = x0 + 1;
    if (y1 <= y0) y1 = y0 + 1;
    for (int y = y0; y < y1; y++)
        for (int x = x0; x < x1; x++) {
            unsigned c = px[(long)y * w + x];
            sr += R8(c); sg += G8(c); sb += B8(c); n++;
        }
    *r = (int)(sr / n); *g = (int)(sg / n); *b = (int)(sb / n);
}

uint32_t pulse_accent(const uint16_t *px, int w, int h, uint32_t fallback) {
    enum { N = 24 };
    if (!px || w <= 0 || h <= 0) return fallback;
    float best = -1, bh = 0, bs = 0;
    for (int cy = 0; cy < N; cy++)
        for (int cx = 0; cx < N; cx++) {
            int r, g, b;
            cell_average(px, w, cx * w / N, (cx + 1) * w / N,
                         cy * h / N, (cy + 1) * h / N, &r, &g, &b);
            float hh, l, s;
            rgb_to_hls(r / 255.0f, g / 255.0f, b / 255.0f, &hh, &l, &s);
            float score = s * (1 - fabsf(l - 0.55f) * 1.6f);
            if (score > best) { best = score; bh = hh; bs = s; }
        }
    if (best < 0.08f) return fallback; /* grey, black or white */
    return hls_to_rgb(bh, 0.68f, fmaxf(0.65f, bs));
}

enum { SW = 32, SH = 24 }; /* the small copy that is blurred */

/* One box-blur pass (radius 1) along x or y, edges repeated. */
static void blur_pass(float *v, int along_x) {
    float tmp[SW > SH ? SW : SH];
    int len = along_x ? SW : SH, lines = along_x ? SH : SW;
    for (int line = 0; line < lines; line++) {
        for (int i = 0; i < len; i++) {
            int a = i > 0 ? i - 1 : 0, c = i < len - 1 ? i + 1 : len - 1;
            float va = along_x ? v[line * SW + a] : v[a * SW + line];
            float vb = along_x ? v[line * SW + i] : v[i * SW + line];
            float vc = along_x ? v[line * SW + c] : v[c * SW + line];
            tmp[i] = (va + vb + vc) / 3;
        }
        for (int i = 0; i < len; i++) {
            if (along_x) v[line * SW + i] = tmp[i];
            else v[i * SW + line] = tmp[i];
        }
    }
}

/* How much of the dark colour covers row y: more at the bottom (text sits
 * there) and a little at the top (the bar). */
static float shade_at(int y) {
    float t = (y + 0.5f) / PULSE_H;
    return clampf(0.25f + 0.55f * fmaxf(0, (t - 0.55f) / 0.45f) +
                  0.35f * fmaxf(0, (0.18f - t) / 0.18f), 0, 1);
}

void pulse_backdrop(const uint16_t *src, int w, int h, uint32_t accent,
                    uint16_t *out) {
    static float ch[3][SW * SH];
    float tint[3] = {(accent >> 16 & 255) / 5.0f, (accent >> 8 & 255) / 5.0f,
                     (accent & 255) / 5.0f};
    if (src && w > 0 && h > 0) {
        int cw = w, chh = h; /* the middle 4:3 of the cover */
        if (w * 3 > h * 4) cw = h * 4 / 3;
        else chh = w * 3 / 4;
        if (cw < 1) cw = 1;
        if (chh < 1) chh = 1;
        int ox = (w - cw) / 2, oy = (h - chh) / 2;
        for (int y = 0; y < SH; y++)
            for (int x = 0; x < SW; x++) {
                int r, g, b;
                cell_average(src, w, ox + x * cw / SW, ox + (x + 1) * cw / SW,
                             oy + y * chh / SH, oy + (y + 1) * chh / SH, &r, &g, &b);
                ch[0][y * SW + x] = r;
                ch[1][y * SW + x] = g;
                ch[2][y * SW + x] = b;
            }
        for (int k = 0; k < 3; k++)
            for (int pass = 0; pass < 3; pass++) {
                blur_pass(ch[k], 1);
                blur_pass(ch[k], 0);
            }
    } else { /* plain: the accent, dimmed, lighter towards the top left */
        for (int y = 0; y < SH; y++)
            for (int x = 0; x < SW; x++)
                for (int k = 0; k < 3; k++)
                    ch[k][y * SW + x] = tint[k] * 5 * (0.55f - 0.25f * (x + y) / (SW + SH));
    }
    for (int k = 0; k < 3; k++)
        for (int i = 0; i < SW * SH; i++)
            ch[k][i] = ch[k][i] * 0.45f + tint[k] * 0.55f;

    /* stretch (bilinear), darken, and dither down to RGB565 */
    static const int bayer[4][4] = {{0, 8, 2, 10}, {12, 4, 14, 6},
                                    {3, 11, 1, 9}, {15, 7, 13, 5}};
    static const float dark[3] = {4, 6, 12};
    int x0s[PULSE_W], wxs[PULSE_W];
    for (int x = 0; x < PULSE_W; x++) {
        float fx = (x + 0.5f) * SW / PULSE_W - 0.5f;
        if (fx < 0) fx = 0;
        int x0 = (int)fx;
        if (x0 > SW - 2) x0 = SW - 2;
        x0s[x] = x0;
        wxs[x] = (int)((fx - x0) * 256);
        if (wxs[x] > 256) wxs[x] = 256;
    }
    for (int y = 0; y < PULSE_H; y++) {
        float fy = (y + 0.5f) * SH / PULSE_H - 0.5f;
        if (fy < 0) fy = 0;
        int y0 = (int)fy;
        if (y0 > SH - 2) y0 = SH - 2;
        int wy = (int)((fy - y0) * 256);
        if (wy > 256) wy = 256;
        int shade = (int)(shade_at(y) * 256);
        int add[3];
        for (int k = 0; k < 3; k++) add[k] = (int)(dark[k] * shade);
        uint16_t *row = out + (long)y * PULSE_W;
        const float *rows[3][2];
        for (int k = 0; k < 3; k++) {
            rows[k][0] = ch[k] + y0 * SW;
            rows[k][1] = ch[k] + (y0 + 1) * SW;
        }
        for (int x = 0; x < PULSE_W; x++) {
            int x0 = x0s[x], wx = wxs[x], v[3];
            for (int k = 0; k < 3; k++) {
                float top = rows[k][0][x0] * (256 - wx) + rows[k][0][x0 + 1] * wx;
                float bot = rows[k][1][x0] * (256 - wx) + rows[k][1][x0 + 1] * wx;
                int c = (int)((top * (256 - wy) + bot * wy) / 65536);
                v[k] = (c * (256 - shade) + add[k]) / 256;
            }
            int d = bayer[y & 3][x & 3];
            int r = (v[0] + d / 2) >> 3, g = (v[1] + d / 4) >> 2, b = (v[2] + d / 2) >> 3;
            if (r > 31) r = 31;
            if (g > 63) g = 63;
            if (b > 31) b = 31;
            row[x] = (uint16_t)(r << 11 | g << 5 | b);
        }
    }
}

float pulse_hex_depth(float x, float y, float r) {
    float inner = r * 0.8660254f;
    float d = fmaxf(fabsf(x), fabsf(x) * 0.5f + fabsf(y) * 0.8660254f);
    return inner - d;
}

int pulse_ribbon_slot(int off, int *x, int *y, int *size) {
    static const int xs[5] = {-2, 82, 222, 430, 552}, sizes[3] = {196, 128, 92};
    if (off < -2 || off > 2) return 0;
    int a = off < 0 ? -off : off;
    *size = sizes[a];
    *x = xs[off + 2];
    *y = 92 + (196 - *size) / 2;
    return 1;
}

void pulse_home_clamp(PulseFocus *f, int items) {
    if (items < 1) items = 1;
    if (f->item < 0) f->item = 0;
    if (f->item >= items) f->item = items - 1;
    if (f->tab < 0 || f->tab >= PULSE_TABS) f->tab = PULSE_TAB_MEDIA;
    if (f->row != PULSE_ROW_BAR) f->row = PULSE_ROW_RIBBON;
}

int pulse_home_move(PulseFocus *f, int key, int items) {
    pulse_home_clamp(f, items);
    PulseFocus before = *f;
    if (f->row == PULSE_ROW_RIBBON) {
        if (key == PULSE_LEFT && f->item > 0) f->item--;
        else if (key == PULSE_RIGHT && f->item < items - 1) f->item++;
        else if (key == PULSE_UP) f->row = PULSE_ROW_BAR;
    } else {
        if (key == PULSE_LEFT && f->tab > 0) f->tab--;
        else if (key == PULSE_RIGHT && f->tab < PULSE_TABS - 1) f->tab++;
        else if (key == PULSE_DOWN) f->row = PULSE_ROW_RIBBON;
    }
    return memcmp(&before, f, sizeof before) != 0;
}

void pulse_hex_centre(int badge, int *cx, int *cy) {
    int col = badge % PULSE_HEX_COLS, row = badge / PULSE_HEX_COLS;
    *cx = 74 + col * 88 + (row % 2 ? 44 : 0);
    *cy = 156 + row * 80;
}

int pulse_badge_move(int badge, int key, int count) {
    if (count <= 0) return 0;
    if (badge < 0 || badge >= count) return 0;
    int col = badge % PULSE_HEX_COLS, row = badge / PULSE_HEX_COLS;
    int rows = (count + PULSE_HEX_COLS - 1) / PULSE_HEX_COLS;
    if (key == PULSE_LEFT && col > 0) col--;
    else if (key == PULSE_RIGHT && col < PULSE_HEX_COLS - 1 &&
             badge + 1 < count) col++;
    else if (key == PULSE_UP && row > 0) row--;
    else if (key == PULSE_DOWN && row < rows - 1) row++;
    int b = row * PULSE_HEX_COLS + col;
    return b < count ? b : count - 1; /* the short last row */
}

void pulse_upper(char *text) {
    for (; *text; text++)
        if (*text >= 'a' && *text <= 'z') *text = (char)(*text - 'a' + 'A');
}
