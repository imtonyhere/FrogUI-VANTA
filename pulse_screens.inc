/* ---- PULSE ------------------------------------------------------------------
 * The eighth theme. Home, Game Library and Badges are drawn live: the
 * selected game's cover becomes a blurred backdrop and gives the accent
 * colour. Media Hub, Settings and the Parent Zone keep the VANTA layout with
 * the PULSE look's pictures. Included once by frogui_libretro.c, after the
 * Game Library code it builds on. */

#define PULSE_RIBBON     8   /* recent games on the Home */
#define PULSE_BIG        196 /* the centre cover */
#define PULSE_GRID       8   /* 4 x 2 covers in the Library */
#define PULSE_GRID_COLS  4
#define PULSE_CELL       98
#define PULSE_SETTLE_MS  150 /* the backdrop waits until the d-pad rests */
#define PULSE_HEX_R      46
#define PULSE_FOCUS_FILE "/tmp/pulse_focus" /* RAM: lasts until power-off */
#define PULSE_FONT_DIR   VANTA_ART "/themes/pulse/fonts/"
#define PULSE_WHITE      0xFFFF
#define PULSE_INK        BADGES_565(10, 12, 20)    /* text on the accent */
#define PULSE_SOFT       BADGES_565(205, 212, 226) /* second line */
#define PULSE_DIM        BADGES_565(200, 206, 220)

typedef struct {
    char path[MAX_PATH_LEN]; /* what these pixels show */
    int boxed;               /* box art, not the plain name tile */
    char name[256];
    uint16_t *px[3];         /* 196 bright, 128 and 92 darkened */
} PulseCover;

typedef struct {
    char path[MAX_PATH_LEN];
    int looked, boxed;
    uint16_t *px; /* PULSE_CELL square */
} PulseCell;

static struct {
    uint16_t *bg;              /* 640 x 480 backdrop */
    int bg_made;
    char bg_key[MAX_PATH_LEN]; /* the game it was made from; "" plain */
    uint32_t accent;
    int pending;               /* a newer backdrop waits for the d-pad */
    long long moved_ms;        /* last step on the Home */
    unsigned revision;
    PulseFocus focus;
    int focus_loaded, stats_ready;
    int cover_pending;         /* a ribbon cover still to decode */
    PulseCover home[PULSE_RIBBON];
    PulseCell grid[PULSE_GRID];
} pulse = {.accent = PULSE_FALLBACK, .focus = {0, 0, PULSE_TAB_MEDIA}};

static int pulse_on(void) {
    look_resolve();
    return render_theme_current()->home_layout == RENDER_HOME_VANTA &&
           look_now.art >= 0 && !strcmp(vanta_look_key(look_now.art), "pulse");
}

static unsigned pulse_sig(void) {
    return pulse.revision * 2654435761u + (unsigned)(pulse.focus.row * 4096 +
           pulse.focus.item * 16 + pulse.focus.tab);
}

/* A newer backdrop was held back and the d-pad has rested: redraw. */
static int pulse_take_pending(long long moved_ms) {
    if (!pulse.pending || monotonic_ms() - moved_ms < PULSE_SETTLE_MS) return 0;
    pulse.pending = 0;
    return 1;
}

static uint16_t pulse_565(uint32_t c) {
    return BADGES_565((c >> 16) & 255, (c >> 8) & 255, c & 255);
}
#define PULSE_ACCENT pulse_565(pulse.accent)

/* ---- memory ---- */

static void pulse_cover_free(PulseCover *c) {
    for (int k = 0; k < 3; k++) free(c->px[k]);
    memset(c, 0, sizeof *c);
}

static void pulse_home_free(void) {
    for (int i = 0; i < PULSE_RIBBON; i++) pulse_cover_free(&pulse.home[i]);
}

/* Everything, the backdrop too: the theme changed. */
static void pulse_release(void) {
    pulse_home_free();
    pulse_free_grid();
    free(pulse.bg);
    pulse.bg = NULL;
    pulse.bg_made = pulse.pending = 0;
    pulse.bg_key[0] = '\0';
    pulse.stats_ready = 0;
}

static void pulse_free_grid(void) {
    for (int i = 0; i < PULSE_GRID; i++) {
        free(pulse.grid[i].px);
        memset(&pulse.grid[i], 0, sizeof pulse.grid[i]);
    }
}

/* ---- drawing helpers ---- */

static inline void pulse_blend(uint16_t *dst, uint16_t c, unsigned a) {
    if (a >= 255) { *dst = c; return; }
    unsigned d = *dst, w = a + (a >> 7), k = 256 - w; /* 0..256: shifts, no division */
    *dst = (uint16_t)(((((c >> 11) * w + (d >> 11) * k) >> 8) << 11) |
                      (((((c >> 5) & 63) * w + ((d >> 5) & 63) * k) >> 8) << 5) |
                      (((c & 31) * w + (d & 31) * k) >> 8));
}

/* The columns [*lo, *hi] of row j that lie inside a w x h box with corners of
 * radius r (as vanta_rounded decides). 0 if none. */
static int pulse_span(int w, int h, int r, int j, int *lo, int *hi) {
    if (j < 0 || j >= h || w <= 0) return 0;
    int dy = j < r ? r - j : j >= h - r ? j - (h - r - 1) : 0;
    if (dy > r) return 0;
    int reach = 0;
    while ((reach + 1) * (reach + 1) + dy * dy <= r * r) reach++;
    if (dy == 0) reach = r;
    *lo = r - reach > 0 ? r - reach : 0;
    *hi = w - r - 1 + reach < w ? w - r - 1 + reach : w - 1;
    return *lo <= *hi;
}

/* A rounded rectangle, see-through by alpha (255 solid); ring > 0 draws only
 * an outline that thick. Clipped to the screen. */
/* Blend columns [a, b] of a screen row, clipped. */
static void pulse_row(uint16_t *row, int x, int a, int b, uint16_t c, unsigned alpha) {
    if (x + a < 0) a = -x;
    if (x + b >= SCREEN_WIDTH) b = SCREEN_WIDTH - 1 - x;
    for (int i = a; i <= b; i++) pulse_blend(row + x + i, c, alpha);
}

static void pulse_rrect(uint16_t *fb, int x, int y, int w, int h, int r,
                        uint16_t c, unsigned alpha, int ring) {
    int ir = r - ring > 0 ? r - ring : 0;
    for (int j = 0; j < h; j++) {
        int py = y + j, lo, hi, ilo, ihi;
        if (py < 0 || py >= SCREEN_HEIGHT || !pulse_span(w, h, r, j, &lo, &hi)) continue;
        uint16_t *row = fb + (size_t)py * SCREEN_WIDTH;
        if (ring > 0 && pulse_span(w - 2 * ring, h - 2 * ring, ir, j - ring, &ilo, &ihi)) {
            pulse_row(row, x, lo, ilo + ring - 1, c, alpha);  /* left of the hole */
            pulse_row(row, x, ihi + ring + 1, hi, c, alpha);  /* right of it */
        } else {
            pulse_row(row, x, lo, hi, c, alpha);
        }
    }
}

/* A soft shadow under a rounded box: stacked faint layers, a little lower. */
static void pulse_shadow(uint16_t *fb, int x, int y, int w, int h, int r, int depth) {
    int inset = r; /* inside this the box itself covers the shadow */
    for (int k = depth; k >= 2; k -= 2) {
        int sx = x - k / 2, sy = y - k / 2 + depth / 2, sw = w + k, sh = h + k;
        int sr = r + k / 2;
        for (int j = 0; j < sh; j++) {
            int py = sy + j, lo, hi;
            if (py < 0 || py >= SCREEN_HEIGHT || !pulse_span(sw, sh, sr, j, &lo, &hi)) continue;
            uint16_t *row = fb + (size_t)py * SCREEN_WIDTH;
            if (py >= y + inset && py < y + h - inset) { /* skip the covered middle */
                pulse_row(row, sx, lo, x + inset - sx - 1 < hi ? x + inset - sx - 1 : hi, 0, 20);
                pulse_row(row, sx, x + w - inset - sx > lo ? x + w - inset - sx : lo, hi, 0, 20);
            } else {
                pulse_row(row, sx, lo, hi, 0, 20);
            }
        }
    }
}

/* s x s cover pixels with rounded corners; clipped to the screen. */
static void pulse_cover_draw(uint16_t *fb, const uint16_t *px, int s, int x, int y, int r) {
    for (int j = 0; j < s; j++) {
        int py = y + j, lo, hi;
        if (py < 0 || py >= SCREEN_HEIGHT || !pulse_span(s, s, r, j, &lo, &hi)) continue;
        if (x + lo < 0) lo = -x;
        if (x + hi >= SCREEN_WIDTH) hi = SCREEN_WIDTH - 1 - x;
        if (lo <= hi)
            memcpy(fb + (size_t)py * SCREEN_WIDTH + x + lo, px + j * s + lo,
                   (size_t)(hi - lo + 1) * sizeof *fb);
    }
}

/* A filled triangle pointing dir (PULSE_LEFT ...), size px across. */
static void pulse_triangle(uint16_t *fb, int cx, int cy, int size, int dir, uint16_t c) {
    int half = size / 2;
    for (int t = 0; t <= half * 2; t++) {
        int len = dir == PULSE_LEFT || dir == PULSE_UP ? t : half * 2 - t;
        int span = len / 2;
        if (dir == PULSE_LEFT || dir == PULSE_RIGHT)
            render_fill_rect(fb, cx - half + t, cy - span, 1, 2 * span + 1, c);
        else
            render_fill_rect(fb, cx - span, cy - half + t, 2 * span + 1, 1, c);
    }
}

/* The four-pointed star of the logo. */
static void pulse_star(uint16_t *fb, int cx, int cy, int r, uint16_t c) {
    float root = sqrtf((float)r);
    for (int dy = -r; dy <= r; dy++)
        for (int dx = -r; dx <= r; dx++)
            if (sqrtf(fabsf((float)dx)) + sqrtf(fabsf((float)dy)) <= root)
                render_fill_rect(fb, cx + dx, cy + dy, 1, 1, c);
}

/* The power symbol: a broken ring and a bar. */
static void pulse_power_icon(uint16_t *fb, int cx, int cy, uint16_t c) {
    for (int dy = -9; dy <= 9; dy++)
        for (int dx = -9; dx <= 9; dx++) {
            int d = dx * dx + dy * dy;
            if (d >= 36 && d <= 64 && !(dy < 0 && dx > -5 && dx < 5))
                render_fill_rect(fb, cx + dx, cy + dy, 1, 1, c);
        }
    render_fill_rect(fb, cx - 1, cy - 10, 2, 9, c);
}

/* ---- text in PULSE's own font ---- */

static void pulse_font(int bold) {
    font_theme_face(bold ? 0 : 1, bold ? PULSE_FONT_DIR "BarlowSemiCondensed-Bold.ttf"
                                       : PULSE_FONT_DIR "BarlowSemiCondensed-Medium.ttf");
}

static void pulse_text(uint16_t *fb, const char *text, int x, int cy, int px,
                       int max_w, int align, uint16_t c, int bold) {
    pulse_font(bold);
    badges_text(fb, text, x, cy, px, max_w, align, c);
    font_theme_face(-1, NULL);
}

static int pulse_width(const char *text, int px, int bold) {
    pulse_font(bold);
    font_set_pixel_size(px);
    int w = font_measure_text(text);
    font_set_pixel_size(0);
    font_theme_face(-1, NULL);
    return w;
}

/* Shortened with "..." to fit max_w at px, rather than made smaller. */
static void pulse_text_cut(uint16_t *fb, const char *text, int x, int cy, int px,
                           int max_w, int align, uint16_t c, int bold) {
    char shown[256];
    pulse_font(bold);
    font_set_pixel_size(px);
    vanta_ellipsis(text, shown, sizeof shown, max_w, vanta_measure, NULL);
    font_set_pixel_size(0);
    font_theme_face(-1, NULL);
    pulse_text(fb, shown, x, cy, px, max_w + 8, align, c, bold);
}

/* ---- the shared parts ---- */

/* Make the backdrop for key once settled (or at once if there is none yet). */
static void pulse_backdrop_want(const char *key, const uint16_t *src, int w, int h,
                                int settled) {
    if (!pulse.bg) pulse.bg = malloc((size_t)PULSE_W * PULSE_H * sizeof *pulse.bg);
    if (!pulse.bg) return;
    if (pulse.bg_made && !strcmp(pulse.bg_key, key)) {
        pulse.pending = 0;
        return;
    }
    if (pulse.bg_made && !settled) {
        pulse.pending = 1;
        return;
    }
    pulse.accent = src ? pulse_accent(src, w, h, PULSE_FALLBACK) : PULSE_FALLBACK;
    pulse_backdrop(src, w, h, pulse.accent, pulse.bg);
    snprintf(pulse.bg_key, sizeof pulse.bg_key, "%s", key);
    pulse.bg_made = 1;
    pulse.pending = 0;
}

static void pulse_bg_draw(uint16_t *fb) {
    if (pulse.bg_made && SCREEN_WIDTH == PULSE_W && SCREEN_HEIGHT == PULSE_H)
        memcpy(fb, pulse.bg, (size_t)PULSE_W * PULSE_H * sizeof *fb);
    else
        render_fill_rect(fb, 0, 0, SCREEN_WIDTH, SCREEN_HEIGHT, BADGES_565(8, 10, 18));
}

/* Logo, the four tabs (active: an accent pill), power, battery. focus: the
 * bar item the d-pad is on, or -1. */
static void pulse_topbar(uint16_t *fb, int active, int focus) {
    static const char *const tabs[4] = {"PLAY", "MEDIA", "BADGES", "SETTINGS"};
    pulse_star(fb, 31, 30, 8, PULSE_WHITE);
    pulse_text(fb, "PULSE", 44, 30, 17, 120, 0, PULSE_WHITE, 1);
    static int widths[4]; /* the font does not change while the menu runs */
    int x = 196;
    for (int t = 0; t < 4; t++) {
        if (!widths[t]) widths[t] = pulse_width(tabs[t], 15, 0);
        int w = widths[t];
        if (t == active) pulse_rrect(fb, x - 12, 16, w + 24, 28, 14, PULSE_ACCENT, 255, 0);
        if (t == focus)
            pulse_rrect(fb, x - 15, 13, w + 30, 34, 17, PULSE_WHITE, 255, 2);
        pulse_text(fb, tabs[t], x, 30, 15, w + 4, 0,
                   t == active ? PULSE_INK : BADGES_565(225, 230, 240), 0);
        x += w + 34;
    }
    if (focus == PULSE_TAB_POWER) pulse_rrect(fb, 522, 14, 32, 32, 16, PULSE_WHITE, 255, 2);
    pulse_power_icon(fb, 538, 31, focus == PULSE_TAB_POWER ? PULSE_WHITE : BADGES_565(225, 230, 240));
    vanta_battery(fb);
}

/* Button hints along the bottom: a white key pill, then its label. Keys
 * "<>", "^v", "^", "v" and "+" are drawn as arrows. */
typedef struct { const char *key, *label; } PulseHint;

static void pulse_hints(uint16_t *fb, const PulseHint *hints, int count) {
    int x = 26, y = 446;
    for (int i = 0; i < count; i++) {
        const char *k = hints[i].key;
        int arrows = !strcmp(k, "<>") || !strcmp(k, "^v") || !strcmp(k, "^") ||
                     !strcmp(k, "v") || !strcmp(k, "+");
        int kw = arrows ? (strlen(k) == 2 ? 34 : 22) : pulse_width(k, 11, 1) + 12;
        if (kw < 22) kw = 22;
        pulse_rrect(fb, x, y - 2, kw, 20, 10, PULSE_WHITE, 235, 0);
        int cx = x + kw / 2, cy = y + 8;
        if (!strcmp(k, "<>")) {
            pulse_triangle(fb, cx - 7, cy, 8, PULSE_LEFT, PULSE_INK);
            pulse_triangle(fb, cx + 7, cy, 8, PULSE_RIGHT, PULSE_INK);
        } else if (!strcmp(k, "^v")) {
            pulse_triangle(fb, cx - 7, cy, 8, PULSE_UP, PULSE_INK);
            pulse_triangle(fb, cx + 7, cy, 8, PULSE_DOWN, PULSE_INK);
        } else if (!strcmp(k, "^")) {
            pulse_triangle(fb, cx, cy, 8, PULSE_UP, PULSE_INK);
        } else if (!strcmp(k, "v")) {
            pulse_triangle(fb, cx, cy, 8, PULSE_DOWN, PULSE_INK);
        } else if (!strcmp(k, "+")) {
            render_fill_rect(fb, cx - 6, cy - 2, 13, 4, PULSE_INK);
            render_fill_rect(fb, cx - 2, cy - 6, 4, 13, PULSE_INK);
        } else {
            pulse_text(fb, k, cx, cy, 11, kw - 4, 1, PULSE_INK, 1);
        }
        int lw = pulse_width(hints[i].label, 13, 0);
        pulse_text(fb, hints[i].label, x + kw + 7, cy, 13, lw + 4, 0,
                   BADGES_565(230, 234, 242), 0);
        x += kw + 7 + lw + 22;
    }
}

/* "PICO-8  ·  Played 3 times  ·  1h 05m" */
static void pulse_meta(const char *path, int is_dir, char *out, size_t size) {
    const char *folder = library_folder_of(path);
    const char *console = folder ? system_display_name(folder) : "";
    if (is_dir) {
        snprintf(out, size, "Folder  \xC2\xB7  A to open");
        return;
    }
    const VantaStat *stat = vanta_stat(lib_stats, path, 0);
    if (!stat || (!stat->times && !stat->seconds)) {
        snprintf(out, size, "%s  \xC2\xB7  Not played yet", console);
        return;
    }
    char play_time[24];
    vanta_play_time(stat->seconds, play_time, sizeof play_time);
    if (stat->times)
        snprintf(out, size, "%s  \xC2\xB7  Played %d time%s  \xC2\xB7  %s", console,
                 stat->times, stat->times == 1 ? "" : "s", play_time);
    else
        snprintf(out, size, "%s  \xC2\xB7  %s", console, play_time);
}

/* "FAVOURITE" in a small accent pill; x is its left edge unless right is set. */
static void pulse_fav_tag(uint16_t *fb, int x, int y) {
    int w = pulse_width("FAVOURITE", 11, 1) + 16;
    if (x < 0) x = -x - w; /* a negative x: right edge */
    pulse_rrect(fb, x, y, w, 18, 9, PULSE_ACCENT, 255, 0);
    pulse_text(fb, "FAVOURITE", x + w / 2, y + 9, 11, w, 1, PULSE_INK, 1);
}

/* ---- Home ---- */

static void pulse_focus_load(void) {
    FILE *f = fopen(PULSE_FOCUS_FILE, "r");
    pulse.focus_loaded = 1;
    if (!f) return;
    PulseFocus read;
    if (fscanf(f, "%d %d %d", &read.row, &read.item, &read.tab) == 3) pulse.focus = read;
    fclose(f);
}

static void pulse_focus_save(void) {
    FILE *f = fopen(PULSE_FOCUS_FILE, "w");
    if (!f) return;
    fprintf(f, "%d %d %d\n", pulse.focus.row, pulse.focus.item, pulse.focus.tab);
    fclose(f);
}

/* Darken toward the night colour by a (0..255). */
static void pulse_darken(uint16_t *px, int n, unsigned a) {
    uint16_t night = BADGES_565(6, 8, 16);
    for (int i = 0; i < n; i++) pulse_blend(px + i, night, a);
}

/* The ribbon slot's pictures for a game, made once; NULL while *budget is
 * spent (then drawn on a later frame). */
static PulseCover *pulse_home_cover(int slot, const char *path, int *budget) {
    static const int sizes[3] = {PULSE_BIG, 128, 92};
    PulseCover *c = &pulse.home[slot];
    if (!strcmp(c->path, path) && c->px[0]) return c;
    if (*budget <= 0) {
        pulse.cover_pending = 1;
        return NULL;
    }
    (*budget)--;
    pulse_cover_free(c);
    snprintf(c->path, sizeof c->path, "%s", path);
    vanta_title(path, 0, c->name, sizeof c->name);
    Thumbnail art = {0};
    c->boxed = vanta_load_art(path, &art);
    for (int k = 0; k < 3; k++) {
        int s = sizes[k];
        c->px[k] = malloc((size_t)s * s * sizeof *c->px[k]);
        if (!c->px[k]) {
            free_thumbnail(&art);
            pulse_cover_free(c);
            return NULL;
        }
        vanta_cover_fill(c->px[k], s, s, c->name);
        if (c->boxed) vanta_cover_art(c->px[k], s, s, &art);
        if (k) pulse_darken(c->px[k], s * s, k == 1 ? 110 : 170);
    }
    free_thumbnail(&art);
    return c;
}

/* The last card: every game (or, with none played yet, the first one). */
static void pulse_all_card(uint16_t *fb, int x, int y, int s, int off, int empty) {
    uint32_t a = pulse.accent;
    uint16_t base = BADGES_565(((a >> 16) & 255) / 4 + 10, ((a >> 8) & 255) / 4 + 12,
                               (a & 255) / 4 + 20);
    pulse_rrect(fb, x, y, s, s, off ? 12 : 16, base, 255, 0);
    pulse_rrect(fb, x, y, s, s, off ? 12 : 16, PULSE_WHITE, 40, 1);
    int g = s / 7, gap = s / 20, gx = x + s / 2 - g - gap / 2, gy = y + s * 2 / 5 - g - gap / 2;
    for (int i = 0; i < 4; i++)
        pulse_rrect(fb, gx + (i % 2) * (g + gap), gy + (i / 2) * (g + gap), g, g,
                    g / 4, PULSE_WHITE, 210, 0);
    pulse_text(fb, empty ? "FIRST GAME" : "ALL GAMES", x + s / 2, y + s * 3 / 4,
               s / 9 > 9 ? s / 9 : 9, s - 12, 1, PULSE_WHITE, 1);
    if (off) pulse_rrect(fb, x, y, s, s, 12, BADGES_565(6, 8, 16), off == 1 ? 110 : 170, 0);
}

static void render_pulse_home(uint16_t *fb) {
    const RecentGame *games[PULSE_RIBBON];
    int n = vanta_recents_n(games, PULSE_RIBBON), items = n + 1;
    if (!pulse.focus_loaded) pulse_focus_load();
    pulse_home_clamp(&pulse.focus, items);
    if (!pulse.stats_ready) {
        library_load_stats();
        pulse.stats_ready = 1;
    }
    int sel = pulse.focus.item, settled = monotonic_ms() - pulse.moved_ms >= PULSE_SETTLE_MS;
    int first = 99, budget = 1; /* the centre always; then one more a frame */
    pulse.cover_pending = 0;
    PulseCover *centre = sel < n ? pulse_home_cover(sel, games[sel]->full_path, &first) : NULL;
    if (centre)
        pulse_backdrop_want(centre->path, centre->px[0], PULSE_BIG, PULSE_BIG, settled);
    else
        pulse_backdrop_want("", NULL, 0, 0, settled);
    pulse_bg_draw(fb);
    int on_bar = pulse.focus.row == PULSE_ROW_BAR;
    pulse_topbar(fb, PULSE_TAB_PLAY, on_bar ? pulse.focus.tab : -1);
    pulse_text(fb, n ? "JUMP BACK IN" : "WELCOME", 26, 72, 12, 200, 0, PULSE_ACCENT, 1);

    static const int order[5] = {-2, 2, -1, 1, 0};
    for (int k = 0; k < 5; k++) {
        int off = order[k], i = sel + off, x, y, s;
        if (i < 0 || i >= items || !pulse_ribbon_slot(off, &x, &y, &s)) continue;
        int a = off < 0 ? -off : off, r = off ? 12 : 16;
        pulse_shadow(fb, x, y, s, s, r, off ? 8 : 14);
        PulseCover *c = !off ? centre :
                        i < n ? pulse_home_cover(i, games[i]->full_path, &budget) : NULL;
        if (c) {
            pulse_cover_draw(fb, c->px[a], s, x, y, r);
            if (!c->boxed) vanta_cover_name(fb, x, y, s, s, off ? 11 : 18, c->name);
        } else if (i < n) { /* not decoded yet: an empty frame */
            pulse_rrect(fb, x, y, s, s, r, PULSE_WHITE, 26, 0);
        } else {
            pulse_all_card(fb, x, y, s, a, !n);
        }
        if (!off && !on_bar)
            pulse_rrect(fb, x - 4, y - 4, s + 8, s + 8, 19, PULSE_ACCENT, 255, 3);
    }

    char title[256], meta[320];
    if (centre) {
        snprintf(title, sizeof title, "%s", centre->name);
        pulse_meta(centre->path, 0, meta, sizeof meta);
    } else {
        snprintf(title, sizeof title, "%s", n ? "All games" : "Pick your first game");
        snprintf(meta, sizeof meta, "%s", n ? "Every console on your card" :
                 "Your games show up here once you play");
    }
    pulse_upper(title);
    int fav = centre && library_favourite(centre->path) >= 0;
    pulse_text(fb, title, 320, 318, 34, fav ? 500 : 600, 1, PULSE_WHITE, 1);
    if (fav) pulse_fav_tag(fb, 26 + pulse_width(n ? "JUMP BACK IN" : "WELCOME", 12, 1) + 10, 63);
    pulse_text_cut(fb, meta, 320, 348, 14, 560, 1, PULSE_SOFT, 0);

    int bx = 245;
    pulse_rrect(fb, bx, 368, 150, 36, 18, PULSE_ACCENT, 255, 0);
    if (centre) {
        pulse_triangle(fb, bx + 51, 386, 16, PULSE_RIGHT, PULSE_INK);
        pulse_text(fb, "PLAY", bx + 68, 386, 17, 70, 0, PULSE_INK, 1);
    } else {
        pulse_text(fb, "OPEN", bx + 75, 386, 17, 120, 1, PULSE_INK, 1);
    }
    for (int k = 0; k < items; k++) {
        int cx = 320 + (2 * k - (items - 1)) * 7;
        pulse_rrect(fb, cx - 3, 418, 6, 6, 3, k == sel ? PULSE_ACCENT : PULSE_WHITE,
                    k == sel ? 255 : 90, 0);
    }
    if (on_bar) {
        static const PulseHint bar[] = {{"<>", "Choose"}, {"A", "Open"}, {"v", "Games"}};
        pulse_hints(fb, bar, 3);
    } else if (centre) {
        PulseHint game[] = {{"<>", "Browse"}, {"A", "Play"},
                            {"Y", fav ? "Unfavourite" : "Favourite"},
                            {"^", "Menu"}, {"START", "Settings"}};
        pulse_hints(fb, game, 5);
    } else {
        static const PulseHint all[] = {{"<>", "Browse"}, {"A", "Open"}, {"^", "Menu"},
                                        {"START", "Settings"}};
        pulse_hints(fb, all, 4);
    }
}

static void handle_pulse_home(void) {
    const RecentGame *games[PULSE_RIBBON];
    int n = vanta_recents_n(games, PULSE_RIBBON), items = n + 1;
    if (!pulse.focus_loaded) pulse_focus_load();
    pulse_home_clamp(&pulse.focus, items);
    if (pulse_take_pending(pulse.moved_ms)) pulse.revision++;
    if (pulse.cover_pending) { /* the next cover, next frame */
        pulse.cover_pending = 0;
        pulse.revision++;
    }

    PulseFocus before = pulse.focus;
    if (input_repeat(FROG_BTN_LEFT)) pulse_home_move(&pulse.focus, PULSE_LEFT, items);
    if (input_repeat(FROG_BTN_RIGHT)) pulse_home_move(&pulse.focus, PULSE_RIGHT, items);
    if (input_repeat(FROG_BTN_UP)) pulse_home_move(&pulse.focus, PULSE_UP, items);
    if (input_repeat(FROG_BTN_DOWN)) pulse_home_move(&pulse.focus, PULSE_DOWN, items);
    if (memcmp(&before, &pulse.focus, sizeof before)) {
        pulse.moved_ms = monotonic_ms();
        pulse_focus_save();
        ui_menu_tick();
    }

    if (input_was_pressed(FROG_BTN_START)) {
        vanta_open_settings();
        return;
    }
    int sel = pulse.focus.item, on_ribbon = pulse.focus.row == PULSE_ROW_RIBBON;
    if (input_was_pressed(FROG_BTN_Y) && on_ribbon && sel < n) {
        LibItem item = {0};
        snprintf(item.path, sizeof item.path, "%s", games[sel]->full_path);
        library_toggle_favourite(&item);
        pulse.revision++;
        return;
    }
    if (!input_was_pressed(FROG_BTN_A)) return; /* B does nothing here */
    if (!on_ribbon) {
        switch (pulse.focus.tab) {
        case PULSE_TAB_PLAY:     pulse.focus.row = PULSE_ROW_RIBBON; pulse_focus_save(); break;
        case PULSE_TAB_MEDIA:    vanta_open_card(VH_CARD_MEDIA); break;
        case PULSE_TAB_BADGES:   vanta_open_card(VH_CARD_BADGES); break;
        case PULSE_TAB_SETTINGS: vanta_open_settings(); break;
        default:                 vanta_power_open(); break;
        }
        return;
    }
    if (sel >= n) {
        vanta_open_card(VH_CARD_LIBRARY);
        return;
    }
    /* the list moves when a game starts, so keep our own copy */
    char path[MAX_PATH_LEN];
    snprintf(path, sizeof path, "%s", games[sel]->full_path);
    input_log_activation();
    /* the game moves to the front; saved first, as the launcher may stop us */
    pulse.focus.item = 0;
    pulse_focus_save();
    if (!launch_by_path(path)) {
        pulse.focus.item = sel;
        pulse_focus_save();
        launch_failed_toast();
    }
}

/* ---- Game Library ---- */

static PulseCell *pulse_grid_cell(int slot, const LibItem *item, int *budget) {
    PulseCell *cell = &pulse.grid[slot];
    if (!cell->px) cell->px = malloc(PULSE_CELL * PULSE_CELL * sizeof *cell->px);
    if (!cell->px) return NULL;
    if (strcmp(cell->path, item->path)) {
        snprintf(cell->path, sizeof cell->path, "%s", item->path);
        cell->looked = cell->boxed = 0;
        vanta_cover_fill(cell->px, PULSE_CELL, PULSE_CELL, item->title);
    }
    if (!cell->looked) {
        if (*budget > 0) {
            Thumbnail art = {0};
            (*budget)--;
            cell->looked = 1;
            cell->boxed = !item->is_dir && vanta_load_art(item->path, &art);
            if (cell->boxed) vanta_cover_art(cell->px, PULSE_CELL, PULSE_CELL, &art);
            free_thumbnail(&art);
        } else {
            lib.art_pending = 1;
        }
    }
    return cell;
}

/* Text colour on the console wheel: fainter further from the chosen one. */
static uint16_t pulse_wheel_colour(int distance) {
    int keep = 255 - distance * 60;
    if (keep < 40) keep = 40;
    return BADGES_565(20 + (220 - 20) * keep / 255, 22 + (226 - 22) * keep / 255,
                      30 + (238 - 30) * keep / 255);
}

static void render_pulse_library(uint16_t *fb) {
    static const char *const tab_names[VL_TABS] = {"ALL GAMES", "FAVOURITES", "RECENT",
                                                   "SEARCH"};
    char text[320];
    int count = lib.scan_pending ? 0 : library_count();
    if (count > 0) lib.in_grid = 1;
    if (lib.item >= count) lib.item = count ? count - 1 : 0;
    int budget = lib.load_all ? PULSE_GRID : monotonic_ms() - lib.moved_ms >= VL_SETTLE_MS;
    int settled = monotonic_ms() - lib.moved_ms >= VL_SETTLE_MS;
    lib.load_all = 0;
    lib.art_pending = 0;
    int rows = (count + PULSE_GRID_COLS - 1) / PULSE_GRID_COLS;
    lib.row_first = vanta_scroll(lib.item / PULSE_GRID_COLS, lib.row_first, 2, rows);

    /* the focused game's cover first: the backdrop is made from it */
    LibItem focused;
    int have = count > 0 && library_item(lib.item, &focused);
    PulseCell *fcell = have ? pulse_grid_cell(lib.item % PULSE_GRID, &focused, &budget) : NULL;
    if (fcell && fcell->looked)
        pulse_backdrop_want(focused.path, fcell->px, PULSE_CELL, PULSE_CELL, settled);
    else if (!pulse.bg_made)
        pulse_backdrop_want("", NULL, 0, 0, 1);
    pulse_bg_draw(fb);
    pulse_topbar(fb, PULSE_TAB_PLAY, -1);

    /* the lists (L1 / R1) */
    int x = 194;
    for (int t = 0; t < VL_TABS; t++) {
        int on = t == lib.tab, w = pulse_width(tab_names[t], 12, on);
        pulse_text(fb, tab_names[t], x, 66, 12, w + 4, 0, on ? PULSE_ACCENT : PULSE_DIM, on);
        x += w + 18;
    }

    /* console wheel */
    int wheel = lib.tab == VL_ALL ? lib.console_count : 1;
    int chosen = lib.tab == VL_ALL ? lib.console : 0;
    for (int k = 0; k < wheel; k++) {
        int y = 236 + (k - chosen) * 34;
        if (y < 96 || y > 426) continue;
        const char *label = lib.tab == VL_ALL ? library_console_label(lib.consoles[k]) :
                            lib.tab == VL_FAVOURITES ? "Favourites" :
                            lib.tab == VL_RECENT ? "Recent" : "Results";
        snprintf(text, sizeof text, "%s", label);
        pulse_upper(text);
        if (k == chosen) {
            char number[12];
            pulse_rrect(fb, 18, y - 18, 152, 36, 18, PULSE_WHITE, 28, 0);
            pulse_rrect(fb, 18, y - 18, 152, 36, 18, PULSE_ACCENT, 255, 2);
            pulse_text(fb, text, 34, y, 20, 104, 0, PULSE_WHITE, 1); /* shrinks to fit */
            snprintf(number, sizeof number, "%d", lib.tab == VL_ALL ? lib.counts[k] : count);
            pulse_text(fb, number, 156, y, 14, 30, 2, PULSE_ACCENT, 1);
        } else {
            int d = k > chosen ? k - chosen : chosen - k;
            pulse_text_cut(fb, text, 34, y, 15, 130, 0, pulse_wheel_colour(d), 0);
        }
    }

    if (lib.scan_pending) return; /* the console list is still moving */
    if (!count) {
        pulse_text(fb, lib.tab == VL_SEARCH ? "No games found" : "No games here",
                   404, 200, 18, 300, 1, PULSE_SOFT, 0);
    }
    LibItem item;
    for (int slot = 0; slot < PULSE_GRID; slot++) {
        int i = lib.row_first * PULSE_GRID_COLS + slot;
        if (!library_item(i, &item)) break;
        int cx = 194 + (slot % PULSE_GRID_COLS) * 110;
        int cy = 84 + (slot / PULSE_GRID_COLS) * 136, on = i == lib.item;
        PulseCell *cell = i == lib.item ? fcell : pulse_grid_cell(i % PULSE_GRID, &item, &budget);
        pulse_shadow(fb, cx, cy, PULSE_CELL, PULSE_CELL, 10, 6);
        if (cell && cell->looked) {
            pulse_cover_draw(fb, cell->px, PULSE_CELL, cx, cy, 10);
            if (!cell->boxed)
                vanta_cover_name(fb, cx, cy, PULSE_CELL, PULSE_CELL, 12, item.title);
        } else { /* not read yet: an empty frame, never a name over box art */
            pulse_rrect(fb, cx, cy, PULSE_CELL, PULSE_CELL, 10, PULSE_WHITE, 26, 0);
        }
        if (on) pulse_rrect(fb, cx - 4, cy - 4, PULSE_CELL + 8, PULSE_CELL + 8, 13,
                            PULSE_ACCENT, 255, 3);
        snprintf(text, sizeof text, "%s", item.title);
        if (on) pulse_upper(text);
        pulse_text_cut(fb, text, cx + PULSE_CELL / 2, cy + PULSE_CELL + 13, 12,
                       PULSE_CELL + 6, 1, on ? PULSE_WHITE : PULSE_DIM, on);
    }

    int fav = have && !focused.is_dir && library_favourite(focused.path) >= 0;
    if (have) { /* the detail strip */
        pulse_rrect(fb, 194, 356, 420, 70, 16, BADGES_565(8, 10, 18), 170, 0);
        snprintf(text, sizeof text, "%s", focused.title);
        pulse_upper(text);
        pulse_text_cut(fb, text, 212, 377, 20, fav ? 200 : 296, 0, PULSE_WHITE, 1);
        if (fav) pulse_fav_tag(fb, -510, 368);
        pulse_meta(focused.path, focused.is_dir, text, sizeof text);
        pulse_text_cut(fb, text, 212, 403, 13, 296, 0, PULSE_DIM, 0);
        pulse_rrect(fb, 522, 372, 78, 38, 19, PULSE_ACCENT, 255, 0);
        pulse_text(fb, focused.is_dir ? "OPEN" : "PLAY", 561, 391, 16, 70, 1, PULSE_INK, 1);
    }
    const char *y_label = fav ? "Unfavourite" : "Favourite";
    if (lib.tab == VL_ALL) {
        PulseHint all[] = {{"^v", "Console"}, {"<>", "Game"}, {"A", "Play"},
                           {"Y", y_label}, {"L R", "Lists"}, {"B", "Back"}};
        pulse_hints(fb, all, 6);
    } else {
        PulseHint other[] = {{"<>", "Game"}, {"A", "Play"}, {"Y", y_label},
                             {"L R", "Lists"}, {"SELECT", "Emulator"}, {"B", "Back"}};
        pulse_hints(fb, other, 6);
    }
}

/* ---- Badges ---- */

/* The badge nearest its next level, for the header. -1: all done. */
static int pulse_next_badge(void) {
    int best = -1;
    long best_num = 0, best_den = 1;
    for (int b = 0; b < VB_COUNT; b++) {
        int level = badges_data.level[b];
        if (level >= VB_LEVELS) continue;
        long prev = level ? vanta_goal(b, level - 1) : 0;
        long span = vanta_goal(b, level) - prev, done = badges_data.value[b] - prev;
        if (span <= 0) continue;
        if (done < 0) done = 0;
        if (best < 0 || done * best_den > best_num * span) {
            best = b;
            best_num = done;
            best_den = span;
        }
    }
    return best;
}

static void render_pulse_badges(uint16_t *fb) {
    char text[160];
    if (!pulse.bg_made) pulse_backdrop_want("", NULL, 0, 0, 1);
    pulse_bg_draw(fb);
    pulse_topbar(fb, PULSE_TAB_BADGES, -1);

    int earned = 0;
    for (int b = 0; b < VB_COUNT; b++) earned += badges_data.level[b];
    snprintf(text, sizeof text, "%d", earned);
    int w = pulse_width(text, 46, 1);
    pulse_text(fb, text, 26, 74, 46, 120, 0, PULSE_WHITE, 1);
    pulse_text(fb, "BADGE LEVELS", 26 + w + 14, 64, 13, 300, 0, PULSE_ACCENT, 1);
    int next = pulse_next_badge();
    if (next >= 0)
        snprintf(text, sizeof text, "of %d  \xC2\xB7  next: %s level %d", VB_COUNT * VB_LEVELS,
                 vanta_name(next), badges_data.level[next] + 1);
    else
        snprintf(text, sizeof text, "of %d  \xC2\xB7  every badge complete!", VB_COUNT * VB_LEVELS);
    pulse_text_cut(fb, text, 26 + w + 14, 84, 13, 560 - w, 0, PULSE_SOFT, 0);

    int uncounted = badges_games_total() < 0;
    for (int b = 0; b < VB_COUNT; b++) {
        int cx, cy, level = badges_data.level[b], on = b == badges_selected;
        pulse_hex_centre(b, &cx, &cy);
        for (int dy = -PULSE_HEX_R; dy <= PULSE_HEX_R; dy++) {
            int py = cy + dy;
            if (py < 0 || py >= SCREEN_HEIGHT) continue;
            uint16_t *row = fb + (size_t)py * SCREEN_WIDTH;
            for (int dx = -PULSE_HEX_R; dx <= PULSE_HEX_R; dx++) {
                float depth = pulse_hex_depth(dx + 0.5f, dy + 0.5f, PULSE_HEX_R);
                if (depth < 0) continue;
                if (on && depth < 3) pulse_blend(row + cx + dx, PULSE_ACCENT, 255);
                else if (depth < 1.2f) pulse_blend(row + cx + dx, PULSE_WHITE, 70);
                else pulse_blend(row + cx + dx, PULSE_WHITE, level ? 34 : 16);
            }
        }
        badges_blit(fb, &badge_art.grid[b], 0, 0, 56, 56, cx - 28, cy - 36);
        for (int k = 0; k < VB_LEVELS; k++)
            pulse_rrect(fb, cx - 24 + k * 5, cy + 24, 3, 3, 0,
                        k < level ? PULSE_ACCENT : PULSE_WHITE, k < level ? 255 : 50, 0);
    }

    int b = badges_selected, level = badges_data.level[b];
    pulse_rrect(fb, 26, 386, 588, 42, 16, BADGES_565(8, 10, 18), 170, 0);
    snprintf(text, sizeof text, "%s", vanta_name(b));
    pulse_upper(text);
    w = pulse_width(text, 18, 1);
    pulse_text(fb, text, 44, 407, 18, 220, 0, PULSE_WHITE, 1);
    if (uncounted && b == VB_COMPLETIONIST)
        snprintf(text, sizeof text, "%s  \xC2\xB7  counting...", vanta_counts(b));
    else
        snprintf(text, sizeof text, "%s  \xC2\xB7  level %d of %d  \xC2\xB7  %ld %s",
                 vanta_counts(b), level, VB_LEVELS, badges_data.value[b], vanta_unit(b));
    int tx = 44 + (w < 220 ? w : 220) + 16;
    pulse_text_cut(fb, text, tx, 407, 13, 600 - tx, 0, PULSE_SOFT, 0);
    static const PulseHint hints[] = {{"+", "Move"}, {"B", "Back"}};
    pulse_hints(fb, hints, 2);
}
