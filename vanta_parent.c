/* VANTA Parent Zone lock. */
#include "vanta_parent.h"

#include <stdio.h>
#include <string.h>
#include <unistd.h>

#define ROUNDS 1000

static uint64_t fnv(uint64_t h, const void *data, int n) {
    const uint8_t *p = data;
    for (int i = 0; i < n; i++) h = (h ^ p[i]) * 1099511628211ULL;
    return h;
}

uint64_t vp_hash(const uint8_t salt[8], const uint8_t code[VP_LENGTH]) {
    uint64_t h = fnv(fnv(1469598103934665603ULL, salt, 8), code, VP_LENGTH);
    for (int i = 0; i < ROUNDS; i++) {
        uint64_t previous = h;
        h = fnv(fnv(fnv(h, &previous, sizeof previous), salt, 8), code, VP_LENGTH);
    }
    return h;
}

static int hex(char c) {
    return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1;
}

static int hex_bytes(const char *text, uint8_t *out, int n) {
    for (int i = 0; i < n; i++) {
        int high = hex(text[2 * i]);
        int low = high < 0 ? -1 : hex(text[2 * i + 1]);
        if (low < 0) return 0;
        out[i] = (uint8_t)(high << 4 | low);
    }
    return 1;
}

int vp_parse(const char *line, VantaSecret *secret) {
    uint8_t hash[8];
    if (strncmp(line, "v1:", 3) || !hex_bytes(line + 3, secret->salt, 8) ||
        line[19] != ':' || !hex_bytes(line + 20, hash, 8)) return 0;
    const char *end = line + 36;
    while (*end == '\r' || *end == '\n') end++;
    if (*end) return 0;
    secret->hash = 0;
    for (int i = 0; i < 8; i++) secret->hash = secret->hash << 8 | hash[i];
    return 1;
}

void vp_format(const VantaSecret *s, char line[VP_LINE]) {
    snprintf(line, VP_LINE, "v1:%02x%02x%02x%02x%02x%02x%02x%02x:%016llx\n",
             s->salt[0], s->salt[1], s->salt[2], s->salt[3], s->salt[4],
             s->salt[5], s->salt[6], s->salt[7], (unsigned long long)s->hash);
}

int vp_load(const char *path, VantaSecret *secret) {
    char line[VP_LINE];
    FILE *f = fopen(path, "r");
    if (!f) return 0;
    int ok = fgets(line, sizeof line, f) && vp_parse(line, secret);
    fclose(f);
    return ok;
}

int vp_save(const char *path, const VantaSecret *secret) {
    char line[VP_LINE], tmp[512];
    if (snprintf(tmp, sizeof tmp, "%s.tmp", path) >= (int)sizeof tmp) return -1;
    FILE *f = fopen(tmp, "w");
    if (!f) return -1;
    vp_format(secret, line);
    int ok = fputs(line, f) >= 0 && fflush(f) == 0 && fsync(fileno(f)) == 0;
    if (fclose(f) != 0) ok = 0;
    if (ok && rename(tmp, path) == 0) return 0;
    unlink(tmp);
    return -1;
}

void vp_open(VantaEntry *e, int have_secret, int b_held) {
    e->mode = have_secret ? VP_ENTER : VP_CREATE;
    e->count = 0;
    e->red_until = 0;
    e->mismatch = 0;
    e->b_since = 0;
    e->b_ignore = b_held;
}

void vp_tick(VantaEntry *e, long long now) {
    if (e->red_until && now >= e->red_until) {
        e->red_until = 0;
        e->mismatch = 0;
        e->count = 0;
    }
}

int vp_press(VantaEntry *e, int button, const VantaSecret *secret, long long now) {
    vp_tick(e, now);
    if (e->red_until || now < e->locked_until) return VP_NONE;
    if (button < 0 || button >= VP_BUTTONS || e->count >= VP_LENGTH) return VP_NONE;
    e->code[e->count++] = (uint8_t)button;
    if (e->count < VP_LENGTH) return VP_NONE;

    if (e->mode == VP_CREATE) {
        memcpy(e->first, e->code, VP_LENGTH);
        e->mode = VP_CONFIRM;
        e->count = 0;
        return VP_NONE;
    }
    if (e->mode == VP_CONFIRM) {
        if (!memcmp(e->first, e->code, VP_LENGTH)) return VP_SAVE;
        e->mode = VP_CREATE; /* start again */
        e->mismatch = 1;
        e->red_until = now + VP_WRONG_MS;
        return VP_MISMATCH;
    }
    if (vp_hash(secret->salt, e->code) == secret->hash) {
        e->failures = 0;
        return VP_UNLOCKED;
    }
    e->red_until = now + VP_WRONG_MS;
    if (++e->failures >= VP_LOCK_AFTER) {
        e->failures = 0;
        e->locked_until = now + VP_WRONG_MS + VP_LOCK_MS;
    }
    return VP_WRONG;
}

int vp_b(VantaEntry *e, int held, long long now) {
    if (held) {
        if (e->b_ignore) return 0;
        if (!e->b_since) e->b_since = now ? now : 1;
        if (now - e->b_since < VP_CANCEL_MS) return 0;
        e->b_ignore = 1;
        e->b_since = 0;
        return -1;
    }
    int pressed = e->b_since && !e->b_ignore;
    e->b_since = 0;
    e->b_ignore = 0;
    return pressed;
}
