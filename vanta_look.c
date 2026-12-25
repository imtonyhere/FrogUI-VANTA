/* VANTA looks. */
#include "vanta_look.h"

#include <stdio.h>
#include <string.h>

static const char *const themes[VANTA_THEMES] = {
    "Glass", "Candy", "Cyber", "Witchcore", "Line Field", "Zen Garden", "VHS",
    "Pulse"
};

/* Grouped by theme, each theme's default colour first. */
static const struct { const char *key, *name; int theme; } looks[VANTA_LOOKS] = {
    {"midnight", "Midnight", 0}, {"arcade", "Night Arcade", 0},
    {"temple", "Temple Gold", 0}, {"forest", "Forest Mist", 0},
    {"daylight", "Daylight", 0},
    {"candy", "Strawberry", 1}, {"candy_mint", "Mint Chip", 1},
    {"candy_blue", "Blueberry", 1}, {"candy_lemon", "Lemon Drop", 1},
    {"cyber", "Neon Cyan", 2}, {"cyber_toxic", "Toxic", 2},
    {"cyber_amber", "Amber Terminal", 2}, {"cyber_synth", "Synth Magenta", 2},
    {"witch", "Moth Gold", 3}, {"witch_blood", "Blood Moon", 3},
    {"witch_silver", "Silver Moon", 3}, {"witch_herb", "Herbarium", 3},
    {"line", "Pale", 4}, {"line_electric", "Electric", 4},
    {"line_night", "Night Field", 4},
    {"zen", "Morning Sand", 5}, {"zen_autumn", "Autumn", 5},
    {"zen_moon", "Moon Garden", 5}, {"zen_snow", "First Snow", 5},
    {"vhs", "Coast Sunset", 6}, {"vhs_city", "Neon City", 6},
    {"vhs_day", "Summer Tape", 6}, {"vhs_drive", "Midnight Drive", 6},
    {"pulse", "Cover colours", 7}
};

static int valid(int look) {
    return look >= 0 && look < VANTA_LOOKS ? look : 0;
}

const char *vanta_look_key(int look) { return looks[valid(look)].key; }
const char *vanta_look_name(int look) { return looks[valid(look)].name; }
int vanta_look_theme(int look) { return looks[valid(look)].theme; }

const char *vanta_theme_name(int theme) {
    return themes[theme >= 0 && theme < VANTA_THEMES ? theme : 0];
}

int vanta_look_next_theme(int look, int dir, VantaHas has, void *context) {
    int theme = vanta_look_theme(look), step = dir < 0 ? VANTA_THEMES - 1 : 1;
    for (int i = 1; i < VANTA_THEMES; i++) {
        theme = (theme + step) % VANTA_THEMES;
        for (int k = 0; k < VANTA_LOOKS; k++) /* the default comes first */
            if (looks[k].theme == theme && has(k, context)) return k;
    }
    return look;
}

int vanta_look_next_colour(int look, int dir, VantaHas has, void *context) {
    int k = valid(look), step = dir < 0 ? VANTA_LOOKS - 1 : 1;
    for (int i = 1; i < VANTA_LOOKS; i++) {
        k = (k + step) % VANTA_LOOKS;
        if (looks[k].theme == vanta_look_theme(look) && has(k, context)) return k;
    }
    return look;
}

int vanta_look_index(const char *key) {
    size_t n = strcspn(key, " \r\n");
    for (int i = 0; i < VANTA_LOOKS; i++)
        if (strlen(looks[i].key) == n && !memcmp(looks[i].key, key, n)) return i;
    return 0;
}

void vanta_look_defaults(VantaLook *look) {
    static const VantaLook midnight = {
        0xf0f3f7, 0xd6dbe3, 0xb2bac6, 0x96d2ff, 0xfbbf24, 0xff6b6b,
        0x121b2c, 0x8a96aa, 0x3a4458, 0xffffff, 0x707888, 0x0d1220, 0x242d40,
        0x3ddc84
    };
    *look = midnight;
}

/* "#rrggbb" after "name": */
static int colour(const char *json, const char *name, uint32_t *out) {
    size_t n = strlen(name);
    for (const char *p = json; (p = strchr(p, '"')) != NULL; p++) {
        if (strncmp(p + 1, name, n) || p[n + 1] != '"') continue;
        const char *v = p + n + 2;
        v += strspn(v, " \t\r\n");
        if (*v != ':') continue;
        v++;
        v += strspn(v, " \t\r\n");
        if (v[0] != '"' || v[1] != '#') return 0;
        uint32_t c = 0;
        for (int i = 0; i < 6; i++) {
            char h = v[2 + i];
            int d = h >= '0' && h <= '9' ? h - '0' :
                    h >= 'a' && h <= 'f' ? h - 'a' + 10 :
                    h >= 'A' && h <= 'F' ? h - 'A' + 10 : -1;
            if (d < 0) return 0;
            c = c << 4 | (uint32_t)d;
        }
        if (v[8] != '"') return 0;
        *out = c;
        return 1;
    }
    return 0;
}

/* from, moved percent of the way to to */
static uint32_t mix(uint32_t from, uint32_t to, int percent) {
    uint32_t out = 0;
    for (int shift = 16; shift >= 0; shift -= 8) {
        int a = (from >> shift) & 255, b = (to >> shift) & 255;
        out |= (uint32_t)(a + (b - a) * percent / 100) << shift;
    }
    return out;
}

/* look.json's "bg" is not used: it is the same dark value in the light looks
 * too. Dark text means a light look. */
static void derive(VantaLook *k) {
    VantaLook midnight;
    vanta_look_defaults(&midnight);
    if (k->text == midnight.text && k->muted == midnight.muted) return;
    int light = 3 * ((k->text >> 16) & 255) + 6 * ((k->text >> 8) & 255) +
                (k->text & 255) < 1280;
    uint32_t base = light ? 0xffffff : 0x000000;
    k->panel = mix(base, k->muted, light ? 6 : 14);
    k->border = mix(k->panel, k->muted, 65);
    k->track = mix(k->panel, k->muted, 30);
    k->line = k->text;
    k->empty = k->border;
    k->letterbox = mix(base, k->muted, 10);
    k->slot = mix(base, k->muted, light ? 18 : 24);
    k->charge = k->accent;
}

int vanta_look_parse(const char *json, VantaLook *look) {
    vanta_look_defaults(look);
    int n = colour(json, "text", &look->text) +
            colour(json, "text2", &look->text2) +
            colour(json, "muted", &look->muted) +
            colour(json, "accent", &look->accent) +
            colour(json, "warning", &look->warning) +
            colour(json, "danger", &look->danger);
    derive(look);
    return n;
}

int vanta_look_load(const char *path, VantaLook *look) {
    char text[8192];
    FILE *f = fopen(path, "r");
    size_t n = f ? fread(text, 1, sizeof text - 1, f) : 0;
    if (f && n == sizeof text - 1 && fgetc(f) != EOF) n = 0; /* too large */
    if (f) fclose(f);
    text[n] = '\0';
    return vanta_look_parse(text, look);
}
