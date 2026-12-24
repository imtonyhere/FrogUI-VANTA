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
    for (int i = 0; i < VP_LENGTH; i++) result = vp_press(e, code[i], s, now);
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
    vp_open(&e, 0, 0);
    EQ(e.mode, VP_CREATE);
    EQ(type(&e, good, &s, 0), VP_NONE);
    EQ(e.mode, VP_CONFIRM); EQ(e.count, 0);
    EQ(type(&e, bad, &s, 1000), VP_MISMATCH);
    EQ(e.mode, VP_CREATE); EQ(e.mismatch, 1); EQ(e.count, 6);
    EQ(vp_press(&e, VP_A, &s, 1500), VP_NONE); /* ignored while red */
    EQ(e.count, 6);
    vp_tick(&e, 1800);
    EQ(e.count, 0); EQ(e.mismatch, 0);
    type(&e, good, &s, 2000);
    EQ(type(&e, good, &s, 2000), VP_SAVE);
    for (int i = 0; i < VP_LENGTH; i++) EQ(e.code[i], good[i]);

    /* stored form: salted hash only, round trip */
    memcpy(s.salt, "\x01\x23\x45\x67\x89\xab\xcd\xef", 8);
    s.hash = vp_hash(s.salt, e.code);
    EQ(vp_load(path, &back), 0); /* missing */
    EQ(vp_save(path, &s), 0);
    EQ(vp_load(path, &back), 1);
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
    for (int i = 0; i < 8; i++) { put(path, broken[i]); EQ(vp_load(path, &back), 0); }
    put(path, "v1:0123456789abcdef:00000000000000ff\r\n");
    EQ(vp_load(path, &back), 1);
    EQ(back.hash, 255);
    EQ(vp_save("/no/such/dir/code", &s), -1);

    /* enter: right, wrong, lock-out after five in a row */
    memset(&e, 0, sizeof e);
    vp_open(&e, 1, 0);
    EQ(type(&e, good, &s, 0), VP_UNLOCKED);
    vp_open(&e, 1, 0);
    long long t = 10000;
    for (int i = 0; i < 4; i++, t += 1000) EQ(type(&e, bad, &s, t), VP_WRONG);
    EQ(e.locked_until, 0);
    EQ(type(&e, good, &s, t), VP_UNLOCKED); /* a right code resets the count */
    vp_open(&e, 1, 0);
    for (int i = 0; i < 5; i++, t += 1000) EQ(type(&e, bad, &s, t), VP_WRONG);
    long long end = e.locked_until;
    EQ(end, t - 1000 + VP_WRONG_MS + VP_LOCK_MS);
    vp_open(&e, 1, 0);                      /* leaving does not lift it */
    EQ(type(&e, good, &s, end - 1), VP_NONE);
    EQ(e.count, 0);
    EQ(type(&e, good, &s, end), VP_UNLOCKED);

    /* B: short press counts, hold cancels once, a B held at opening is not counted */
    vp_open(&e, 1, 0);
    EQ(vp_b(&e, 1, 100), 0);
    EQ(vp_b(&e, 0, 300), 1);
    EQ(vp_b(&e, 0, 310), 0);
    EQ(vp_b(&e, 1, 1000), 0);
    EQ(vp_b(&e, 1, 1699), 0);
    EQ(vp_b(&e, 1, 1700), -1);
    EQ(vp_b(&e, 1, 3000), 0);
    EQ(vp_b(&e, 0, 3100), 0);
    vp_open(&e, 1, 1);
    EQ(vp_b(&e, 1, 0), 0);
    EQ(vp_b(&e, 1, 5000), 0);
    EQ(vp_b(&e, 0, 5100), 0);
    EQ(vp_b(&e, 1, 5200), 0);
    EQ(vp_b(&e, 0, 5300), 1);
    EQ(vp_press(&e, VP_BUTTONS, &s, 6000), VP_NONE);
    EQ(e.count, 0);

    unlink(path); rmdir(dir);
    printf("%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
