/* Unit test for vanta_parent.c (cross-compile with -EL -static, run under
 * qemu-mipsel; or any host compiler). */
#include "../vanta_parent.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static int checks, failures;
#define EQ(a, b) do { long long x_ = (long long)(a), y_ = (long long)(b); checks++; \
    if (x_ != y_) { failures++; \
        printf("FAIL line %d: %s = %lld, wanted %lld\n", __LINE__, #a, x_, y_); } \
} while (0)

static const int good[VP_LENGTH] = {VP_UP, VP_UP, VP_A, VP_B, VP_X, VP_R};
static const int bad[VP_LENGTH] = {VP_UP, VP_UP, VP_A, VP_B, VP_X, VP_L};

static int type(VantaEntry *e, const int *code, const VantaSecret *s, long long now) {
    int result = VP_NONE;
    for (int i = 0; i < VP_LENGTH; i++) result = vp_press(e, code[i], s, 1, now);
    return result;
}

static void put(const char *path, const char *text) {
    FILE *f = fopen(path, "w");
    if (!f) exit(1);
    fputs(text, f);
    fclose(f);
}

int main(void) {
    char dir[] = "/tmp/vpXXXXXX", path[64], line[VP_LINE];
    if (!mkdtemp(dir)) return 1;
    snprintf(path, sizeof path, "%s/parent_code.txt", dir);
    VantaSecret s, back;
    VantaEntry e;
    memset(&e, 0, sizeof e);

    /* create, mismatch, create again, save */
    vp_open(&e, VP_STORE_ABSENT, 0);
    EQ(e.mode, VP_CREATE);
    EQ(type(&e, good, &s, 0), VP_NONE);
    EQ(e.mode, VP_CONFIRM); EQ(e.count, 0);
    EQ(type(&e, bad, &s, 1000), VP_MISMATCH);
    EQ(e.mode, VP_CREATE); EQ(e.mismatch, 1); EQ(e.count, 6);
    EQ(vp_press(&e, VP_A, &s, 1, 1500), VP_NONE); /* ignored while red */
    EQ(e.count, 6);
    vp_tick(&e, 1800);
    EQ(e.count, 0); EQ(e.mismatch, 0);
    type(&e, good, &s, 2000);
    EQ(type(&e, good, &s, 2000), VP_SAVE);
    for (int i = 0; i < VP_LENGTH; i++) EQ(e.code[i], good[i]);

    /* stored form: salted hash only, round trip */
    memcpy(s.salt, "\x01\x23\x45\x67\x89\xab\xcd\xef", 8);
    s.hash = vp_hash(s.salt, e.code);
    EQ(vp_load(path, &back), VP_STORE_ABSENT);
    EQ(vp_save(path, &s), 0);
    EQ(vp_load(path, &back), VP_STORE_OK);
    EQ(back.hash, s.hash);
    EQ(memcmp(back.salt, s.salt, 8), 0);
    vp_format(&s, line);
    EQ(strncmp(line, "v1:0123456789abcdef:", 20), 0);
    EQ(strlen(line), 37);
    {
        VantaSecret other = s;
        other.salt[0] ^= 1;
        EQ(vp_hash(other.salt, e.code) == s.hash, 0); /* salt matters */
        uint8_t swapped[VP_LENGTH] = {VP_UP, VP_UP, VP_B, VP_A, VP_X, VP_R};
        EQ(vp_hash(s.salt, swapped) == s.hash, 0);    /* order matters */
    }

    /* damaged files count as "no code" */
    const char *broken[] = {"", "v1:", "v2:0123456789abcdef:0123456789abcdef\n",
        "v1:0123456789abcde:0123456789abcdef\n", "v1:0123456789abcdef:0123456789abcde\n",
        "v1:0123456789abcdef:0123456789abcdefaa\n", "v1:0123456789abcdeg:0123456789abcdef\n",
        "UUABXR\n"};
    for (int i = 0; i < 8; i++) { put(path, broken[i]); EQ(vp_load(path, &back), VP_STORE_DAMAGED); }
    put(path, "v1:0123456789abcdef:00000000000000ff\r\n");
    EQ(vp_load(path, &back), VP_STORE_OK);
    EQ(back.hash, 255);
    EQ(vp_save("/no/such/dir/code", &s), -1);

    /* enter: right, wrong, lock-out after five in a row */
    memset(&e, 0, sizeof e);
    vp_open(&e, VP_STORE_OK, 0);
    EQ(type(&e, good, &s, 0), VP_UNLOCKED);
    vp_open(&e, VP_STORE_OK, 0);
    long long t = 10000;
    for (int i = 0; i < 4; i++, t += 1000) EQ(type(&e, bad, &s, t), VP_WRONG);
    EQ(e.locked_until, 0);
    EQ(type(&e, good, &s, t), VP_UNLOCKED); /* a right code resets the count */
    vp_open(&e, VP_STORE_OK, 0);
    for (int i = 0; i < 5; i++, t += 1000) EQ(type(&e, bad, &s, t), VP_WRONG);
    long long end = e.locked_until;
    EQ(end, t - 1000 + VP_WRONG_MS + VP_LOCK_MS);
    vp_open(&e, VP_STORE_OK, 0);                      /* leaving does not lift it */
    EQ(type(&e, good, &s, end - 1), VP_NONE);
    EQ(e.count, 0);
    EQ(type(&e, good, &s, end), VP_UNLOCKED);

    /* the main file and its backup */
    {
        char copy[64], state[64];
        snprintf(copy, sizeof copy, "%s/backup", dir);
        snprintf(state, sizeof state, "%s/state", dir);
        VantaSecret two[2], old = s;
        old.hash = vp_hash(old.salt, (const uint8_t[]){0, 0, 0, 0, 0, 0});
        int n;
        unlink(path);
        EQ(vp_load_pair(path, copy, two, &n), VP_STORE_ABSENT); EQ(n, 0);
        EQ(vp_save_pair(path, copy, &s), 0);
        EQ(vp_load_pair(path, copy, two, &n), VP_STORE_OK); EQ(n, 2);
        put(path, "junk");                 /* main damaged: backup, rewritten */
        EQ(vp_load_pair(path, copy, two, &n), VP_STORE_OK); EQ(n, 1);
        EQ(two[0].hash, s.hash);
        EQ(vp_load(path, &back), VP_STORE_OK); EQ(back.hash, s.hash);
        unlink(path);                      /* main deleted: still locked */
        EQ(vp_load_pair(path, copy, two, &n), VP_STORE_OK);
        EQ(vp_load(path, &back), VP_STORE_OK);
        unlink(copy);                      /* backup missing: written again */
        EQ(vp_load_pair(path, copy, two, &n), VP_STORE_OK);
        EQ(vp_load(copy, &back), VP_STORE_OK);
        put(path, "junk"); put(copy, "");
        EQ(vp_load_pair(path, copy, two, &n), VP_STORE_DAMAGED);
        unlink(copy);
        EQ(vp_load_pair(path, copy, two, &n), VP_STORE_DAMAGED);
        unlink(path); put(copy, "junk");
        EQ(vp_load_pair(path, copy, two, &n), VP_STORE_DAMAGED);

        /* either code unlocks */
        two[0] = old; two[1] = s;
        memset(&e, 0, sizeof e);
        vp_open(&e, VP_STORE_OK, 0);
        int r = 0;
        for (int i = 0; i < VP_LENGTH; i++) r = vp_press(&e, good[i], two, 2, 0);
        EQ(r, VP_UNLOCKED);

        /* a damaged store takes no presses */
        vp_open(&e, VP_STORE_DAMAGED, 0);
        EQ(e.mode, VP_DAMAGED);
        EQ(type(&e, good, &s, 0), VP_NONE);
        EQ(e.count, 0); EQ(e.failures, 0);

        /* wrong tries and lock-out survive a restart */
        memset(&e, 0, sizeof e);
        vp_open(&e, VP_STORE_OK, 0);
        for (int i = 0; i < 3; i++) type(&e, bad, &s, 1000 + i * 1000);
        vp_state_save(state, &e);
        memset(&e, 0, sizeof e);
        vp_state_load(state, &e, 5000);
        EQ(e.failures, 3);
        vp_open(&e, VP_STORE_OK, 0);
        type(&e, bad, &s, 6000);
        type(&e, bad, &s, 7000);
        vp_state_save(state, &e);
        long long until = e.locked_until;
        memset(&e, 0, sizeof e);
        vp_state_load(state, &e, 9000);
        EQ(e.locked_until, until);
        vp_open(&e, VP_STORE_OK, 0);
        EQ(type(&e, good, &s, 9000), VP_NONE);
        put(state, "0 999999999999\n");
        vp_state_load(state, &e, 0);
        EQ(e.locked_until, VP_WRONG_MS + VP_LOCK_MS);
        put(state, "nonsense");
        e.locked_until = 0;
        vp_state_load(state, &e, 0);
        EQ(e.locked_until, 0);
        unlink(copy); unlink(state);
    }

    /* B: its dot shows at once; holding takes it back and cancels */
    memset(&e, 0, sizeof e);
    vp_open(&e, VP_STORE_OK, 0);
    EQ(vp_b(&e, 1, &s, 1, 100), VP_NONE); EQ(e.count, 1);
    EQ(vp_b(&e, 1, &s, 1, 300), VP_NONE); EQ(e.count, 1);
    EQ(vp_b(&e, 0, &s, 1, 400), VP_NONE); EQ(e.count, 1);
    EQ(vp_b(&e, 1, &s, 1, 1000), VP_NONE); EQ(e.count, 2);
    EQ(vp_b(&e, 1, &s, 1, 1699), VP_NONE);
    EQ(vp_b(&e, 1, &s, 1, 1700), VP_CANCEL); EQ(e.count, 1);
    EQ(vp_b(&e, 1, &s, 1, 3000), VP_NONE);
    EQ(vp_b(&e, 0, &s, 1, 3100), VP_NONE);
    vp_open(&e, VP_STORE_OK, 1); /* held when the screen opens */
    EQ(vp_b(&e, 1, &s, 1, 0), VP_NONE);
    EQ(vp_b(&e, 1, &s, 1, 5000), VP_NONE);
    EQ(vp_b(&e, 0, &s, 1, 5100), VP_NONE); EQ(e.count, 0);
    /* B then A, overlapping, keeps that order: the code has ... A, B, X, R */
    vp_open(&e, VP_STORE_OK, 0);
    vp_press(&e, VP_UP, &s, 1, 0); vp_press(&e, VP_UP, &s, 1, 0);
    vp_press(&e, VP_A, &s, 1, 0);
    vp_b(&e, 1, &s, 1, 10);
    vp_press(&e, VP_X, &s, 1, 20);      /* pressed before B is let go */
    vp_b(&e, 0, &s, 1, 30);
    EQ(vp_press(&e, VP_R, &s, 1, 40), VP_UNLOCKED);
    /* B as the last button is checked on release, so holding it only cancels */
    {
        uint8_t ends_b[VP_LENGTH] = {VP_UP, VP_UP, VP_UP, VP_UP, VP_UP, VP_B};
        VantaSecret last = s;
        last.hash = vp_hash(last.salt, ends_b);
        vp_open(&e, VP_STORE_OK, 0);
        for (int i = 0; i < 5; i++) vp_press(&e, VP_UP, &last, 1, 0);
        EQ(vp_b(&e, 1, &last, 1, 100), VP_NONE); EQ(e.count, 6);
        EQ(vp_b(&e, 0, &last, 1, 200), VP_UNLOCKED);
        vp_open(&e, VP_STORE_OK, 0);
        e.failures = 0;
        for (int i = 0; i < 5; i++) vp_press(&e, VP_DOWN, &last, 1, 0);
        vp_b(&e, 1, &last, 1, 100);
        EQ(vp_b(&e, 1, &last, 1, 900), VP_CANCEL);
        EQ(e.failures, 0); EQ(e.count, 5);
    }
    vp_open(&e, VP_STORE_OK, 0);
    EQ(vp_press(&e, VP_BUTTONS, &s, 1, 6000), VP_NONE);
    EQ(e.count, 0);

    unlink(path); rmdir(dir);
    printf("%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
