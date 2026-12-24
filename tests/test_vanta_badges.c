/* Unit test for vanta_badges.c. Build and run from the repo root with a host
 * compiler:
 *   cc -Wall -I. tests/test_vanta_badges.c vanta_badges.c -o /tmp/tvb && /tmp/tvb
 * or with the MIPS cross compiler (-EL -static) and qemu-mipsel. */
#include "../vanta_badges.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static int checks, failures;
#define EQ(a, b) do { long x_ = (long)(a), y_ = (long)(b); checks++; \
    if (x_ != y_) { failures++; \
        printf("FAIL line %d: %s = %ld, wanted %ld\n", __LINE__, #a, x_, y_); } \
} while (0)

static char dir[64], S[128], V[128], L[128];

static void put(const char *path, const char *data, size_t n) {
    FILE *f = fopen(path, "wb");
    if (!f) { perror(path); exit(1); }
    fwrite(data, 1, n, f);
    fclose(f);
}
static void text(const char *path, const char *data) { put(path, data, strlen(data)); }

static int seen[2]; /* a.gb, anything else */
static void count_session(const char *path, void *context) {
    ((int *)context)[strcmp(path, "/mnt/sdcard/roms/gb/a.gb") != 0]++;
}

static VantaBadges run(int favourites) {
    VantaBadges b;
    VantaSources src = {S, V, NULL, NULL, NULL, favourites, 0};
    vanta_compute(&src, &b);
    return b;
}

static unsigned update(const char *sessions, const char *visits,
                       const char *saved, int favourites, VantaBadges *out) {
    VantaSources src = {sessions, visits, NULL, NULL, NULL, favourites, 0};
    return vanta_update(&src, saved, out);
}

/* Round 3: the six extra badges and the reset marker. */
static void extra(void) {
    char M[128], P[128], R[128], game[160], line[400], shot[5][176];
    VantaBadges b;
    snprintf(M, sizeof M, "%s/media", dir);
    snprintf(P, sizeof P, "%s/shots", dir);
    snprintf(R, sizeof R, "%s/marker", dir);
    snprintf(game, sizeof game, "%s/here.gb", dir);
    mkdir(P, 0755);
    text(game, "x");
    VantaSources src = {S, V, M, P, R, 0, 0};

    /* Console Hopper: a visit needs three consoles */
    text(S, "0\t60\t/r/roms/gb/a\n0\t60\t/r/roms/nes/b\n0\t60\t/r/roms/GB/c\n"
            "0\t60\t/r/roms/gb/a\n0\t60\t/r/roms/nes/b\n0\t60\t/r/roms/md/c\n");
    text(V, "boot\t0\nboot\t3\n");
    vanta_compute(&src, &b);
    EQ(b.value[VB_HOPPER], 1); EQ(b.level[VB_HOPPER], 1);
    EQ(b.value[VB_COMPLETIONIST], 0); /* games not counted yet */

    /* Books and videos: one per launch, junk ignored */
    text(M, "book\t/r/a.pdf\r\nvideo\t/r/v.mp4\nmusic\t/r/s.mp3\njunk\n"
            "book\t/r/a.pdf\nbook\t/r/b.epub\nvideo\n");
    vanta_compute(&src, &b);
    EQ(b.value[VB_BOOKWORM], 3); EQ(b.level[VB_BOOKWORM], 2);
    EQ(b.value[VB_MOVIE], 1); EQ(b.level[VB_MOVIE], 1);

    /* Photographer: .bmp and .png files only */
    const char *names[5] = {"a.bmp", "b.PNG", "c.png", "d.txt", ".e.png"};
    for (int i = 0; i < 5; i++) {
        snprintf(shot[i], sizeof shot[i], "%s/%s", P, names[i]);
        text(shot[i], "x");
    }
    vanta_compute(&src, &b);
    EQ(b.value[VB_PHOTO], 3); EQ(b.level[VB_PHOTO], 1);

    /* Completionist: played games that are still there, of all on the card */
    snprintf(line, sizeof line, "0\t60\t%s\n0\t60\t%s\n0\t60\t/r/roms/gb/gone\n",
             game, game);
    text(S, line);
    src.total_games = 4;
    vanta_compute(&src, &b);
    EQ(b.value[VB_COMPLETIONIST], 25); EQ(b.level[VB_COMPLETIONIST], 3);
    src.total_games = 1;
    vanta_compute(&src, &b);
    EQ(b.value[VB_COMPLETIONIST], 100); EQ(b.level[VB_COMPLETIONIST], 10);

    /* Badge Hunter: the sum of the other badges' levels */
    long sum = 0;
    for (int i = 0; i < VB_COUNT; i++) if (i != VB_HUNTER) sum += b.level[i];
    EQ(b.value[VB_HUNTER], sum);
    EQ(b.level[VB_HUNTER], vanta_level_for(VB_HUNTER, sum));

    /* ... including levels that were earned before and are only saved now */
    unlink(L);
    src.favourites = 30;
    unsigned g = vanta_update(&src, L, &b);
    EQ((g >> VB_HUNTER) & 1, 1);
    long kept = b.value[VB_HUNTER];
    src.favourites = 0;
    vanta_update(&src, L, &b);
    EQ(b.level[VB_CURATOR], 10);
    EQ(b.value[VB_HUNTER], kept);

    /* reset: levels cleared, logs kept, counting starts from here */
    src.favourites = 2;
    EQ(vanta_reset(&src, L), 0);
    int saved[VB_COUNT];
    vanta_load_saved(L, saved);
    for (int i = 0; i < VB_COUNT; i++) EQ(saved[i], 0);
    g = vanta_update(&src, L, &b);
    EQ(g, 0);
    for (int i = 0; i < VB_COUNT; i++) { EQ(b.value[i], 0); EQ(b.level[i], 0); }
    EQ(access(S, F_OK), 0); EQ(access(M, F_OK), 0);

    /* only what comes after the marker counts */
    FILE *f = fopen(S, "a");
    fputs("0\t60\t/r/roms/md/new\n", f);
    fclose(f);
    f = fopen(M, "a");
    fputs("video\t/r/w.mp4\n", f);
    fclose(f);
    text(shot[3], "x");
    snprintf(shot[3], sizeof shot[3], "%s/f.bmp", P);
    text(shot[3], "x");
    text(V, "boot\t0\nboot\t3\n");
    src.favourites = 3;
    vanta_compute(&src, &b);
    EQ(b.value[VB_QUICK_DRAW], 1);
    EQ(b.value[VB_COLLECTOR], 1);
    EQ(b.value[VB_REGULAR], 1);
    EQ(b.value[VB_BOOKWORM], 0);
    EQ(b.value[VB_MOVIE], 1);
    EQ(b.value[VB_PHOTO], 1);
    EQ(b.value[VB_CURATOR], 1);

    /* a log deleted after the reset is new from its first line */
    text(S, "0\t60\t/r/roms/gb/z\n");
    text(M, "book\t/r/c.pdf\n");
    vanta_compute(&src, &b);
    EQ(b.value[VB_QUICK_DRAW], 1);
    EQ(b.value[VB_BOOKWORM], 1);

    /* a damaged marker counts everything; no folder for it: reset fails */
    text(R, "junk\nsessions x\n");
    vanta_compute(&src, &b);
    EQ(b.value[VB_CURATOR], 3);
    /* fewer screenshots or favourites than at the reset: all left are new */
    text(R, "favourites 10\nscreenshots 10\n");
    src.favourites = 4;
    vanta_compute(&src, &b);
    EQ(b.value[VB_CURATOR], 4);
    EQ(b.value[VB_PHOTO], 4);
    src.favourites = 10;
    vanta_compute(&src, &b);
    EQ(b.value[VB_CURATOR], 0);
    src.favourites = -1;
    vanta_compute(&src, &b);
    EQ(b.value[VB_CURATOR], 0);
    src.favourites = 3;

    /* reset order: levels first. They cannot be written: marker untouched */
    text(R, "favourites 1\n");
    EQ(vanta_reset(&src, "/no/such/dir/levels"), -1);
    vanta_compute(&src, &b);
    EQ(b.value[VB_CURATOR], 2);
    /* the marker cannot be written: partly reset, levels already cleared */
    int some[VB_COUNT] = {5}, left[VB_COUNT];
    EQ(vanta_save(L, some), 0);
    src.marker = "/no/such/dir/marker";
    EQ(vanta_reset(&src, L), -2);
    vanta_load_saved(L, left);
    EQ(left[0], 0);

    for (int i = 0; i < 5; i++) unlink(shot[i]);
    snprintf(line, sizeof line, "%s/d.txt", P);
    unlink(line);
    unlink(game); unlink(M); unlink(R); rmdir(P);
}

int main(void) {
    strcpy(dir, "/tmp/vbXXXXXX");
    if (!mkdtemp(dir)) { perror("mkdtemp"); return 1; }
    snprintf(S, sizeof S, "%s/sessions", dir);
    snprintf(V, sizeof V, "%s/visits", dir);
    snprintf(L, sizeof L, "%s/levels", dir);
    VantaBadges b;

    /* goals */
    EQ(vanta_level_for(VB_COLLECTOR, 0), 0);
    EQ(vanta_level_for(VB_COLLECTOR, 1), 1);
    EQ(vanta_level_for(VB_COLLECTOR, 99), 9);
    EQ(vanta_level_for(VB_COLLECTOR, 100000), 10);
    EQ(vanta_level_for(VB_COMEBACK, 4), 0);
    EQ(vanta_level_for(VB_COMEBACK, 5), 1);

    /* missing files */
    b = run(0);
    for (int i = 0; i < VB_COUNT; i++) { EQ(b.value[i], 0); EQ(b.level[i], 0); }
    b = run(3);
    EQ(b.value[VB_CURATOR], 3); EQ(b.level[VB_CURATOR], 3);
    b = run(-1);
    EQ(b.value[VB_CURATOR], 0);

    /* empty files */
    text(S, ""); text(V, "");
    b = run(0);
    EQ(b.value[VB_QUICK_DRAW], 0);

    /* 30 second rule, clock at 0, CRLF, last line without newline, folders */
    text(S, "0\t29\t/mnt/sdcard/roms/gb/short.gb\r\n"
            "0\t30\t/mnt/sdcard/roms/gb/a.gb\r\n"
            "0\t3600\t/mnt/sdcard/roms/GB/sub/b.gb\n"
            "0\t100\t/mnt/sdcard/roms/nes/c.nes");
    b = run(0);
    EQ(b.value[VB_QUICK_DRAW], 3);
    EQ(b.value[VB_COLLECTOR], 3);
    EQ(b.value[VB_EXPLORER], 2);   /* gb (any case, subfolder) and nes */
    EQ(b.value[VB_MARATHON], 1);
    EQ(b.value[VB_CHAMPION], 1);
    EQ(b.value[VB_REGULAR], 0);    /* no boot lines: old history */
    EQ(b.value[VB_HAT_TRICK], 0);

    /* broken lines are ignored */
    text(S, "garbage\n\n\t\t\n5\tabc\t/mnt/sdcard/roms/gb/x.gb\n"
            "5\t-40\t/mnt/sdcard/roms/gb/x.gb\n5\t40\t\n5\t40\n"
            "5\t40x\t/mnt/sdcard/roms/gb/x.gb\n"
            "5\t99999999999999999999\t/mnt/sdcard/roms/gb/huge.gb\n"
            "5\t86401\t/mnt/sdcard/roms/gb/long.gb\n"
            "x\t40\t/mnt/sdcard/roms/gb/x.gb\n"
            "\t40\t/mnt/sdcard/roms/gb/x.gb\n"
            "-5\t40\t/mnt/sdcard/roms/gb/x.gb\n"
            "5\t40\troms/gb/x.gb\n"
            "5\t40\t/mnt/sdcard/roms/gb/x\ty.gb\n"
            /* a line cut by power-off, joined with the next one */
            "1791634273\t101791634291\t5\t/mnt/sdcard/roms/gb/x.gb\n"
            "1791634273\t1791634291\t40\t/mnt/sdcard/roms/gb/x.gb\n");
    b = run(0);
    for (int i = 0; i < VB_COUNT; i++) EQ(b.value[i], 0);
    text(S, "5\t86400\t/mnt/sdcard/roms/gb/day.gb\n");
    b = run(0);
    EQ(b.value[VB_MARATHON], 24);

    /* console programs and the e-book reader are not games */
    text(S, "0\t60\t/mnt/sdcard/cubegm/cores/frogshell_libretro.so\n"
            "0\t60\t/mnt/sdcard/roms/epub/books\n"
            "0\t60\t/mnt/sdcard/roms/EPUB/books/a.epub\n"
            "0\t60\t/mnt/sdcard/roms/epubx/game.gb\n"
            "0\t60\t/mnt/sdcard/cubegm/cores/frogshell_libretro.so\n");
    text(V, "boot\t0\n");
    b = run(0);
    EQ(b.value[VB_QUICK_DRAW], 1);
    EQ(b.value[VB_COLLECTOR], 1);
    EQ(b.value[VB_EXPLORER], 1);
    EQ(b.value[VB_COMEBACK], 0);
    EQ(b.value[VB_REGULAR], 1);
    EQ(b.value[VB_HAT_TRICK], 0);

    /* no final newline, with power-on marks: the last line still counts */
    text(S, "0\t60\t/r/roms/gb/a\n0\t60\t/r/roms/gb/b\n0\t60\t/r/roms/gb/c");
    text(V, "boot\t2\n");
    b = run(0);
    EQ(b.value[VB_QUICK_DRAW], 3);
    EQ(b.value[VB_REGULAR], 1);
    text(V, "boot\t0\nboot\t3"); /* mark without newline, nothing after it */
    b = run(0);
    EQ(b.value[VB_REGULAR], 1);
    EQ(b.value[VB_HAT_TRICK], 1);

    /* comeback once the 4096-game table is full */
    {
        FILE *f = fopen(S, "w");
        for (int i = 0; i < 4096; i++) fprintf(f, "0\t60\t/r/roms/gb/g%d\n", i);
        fputs("0\t60\t/r/roms/gb/extra\n0\t60\t/r/roms/gb/g0\n"
              "0\t60\t/r/roms/gb/extra\n0\t60\t/r/roms/gb/g0\n"
              "0\t60\t/r/roms/gb/g0\n", f);
        fclose(f);
        text(V, "");
        b = run(0);
        EQ(b.value[VB_COLLECTOR], 4096);
        EQ(b.value[VB_COMEBACK], 2); /* g0 twice; untracked "extra" never */
    }

    /* torn write (NUL bytes) does not swallow the next line */
    {
        static const char torn[] = "0\t50\t/mnt/sdcard/roms/gb/\0\0\0\n"
                                   "0\t50\t/mnt/sdcard/roms/gb/ok.gb\n";
        put(S, torn, sizeof torn - 1);
        b = run(0);
        EQ(b.value[VB_QUICK_DRAW], 1);
    }

    /* over-long path: skipped, but still one line for the visit marks */
    {
        FILE *f = fopen(S, "w");
        fputs("0\t50\t/mnt/sdcard/roms/gb/", f);
        for (int i = 0; i < 20000; i++) fputc('a', f);
        fputs("\n0\t50\t/mnt/sdcard/roms/gb/ok.gb\n", f);
        fclose(f);
        text(V, "boot\t1\n");
        b = run(0);
        EQ(b.value[VB_QUICK_DRAW], 1);
        EQ(b.value[VB_REGULAR], 1);
        text(V, "boot\t2\n");
        b = run(0);
        EQ(b.value[VB_REGULAR], 0);
    }

    /* comeback: played before, and not the session just before */
    text(V, "");
    text(S, "0\t60\t/r/roms/gb/a\n"   /* new */
            "0\t60\t/r/roms/gb/a\n"   /* same as just before */
            "0\t60\t/r/roms/gb/b\n"   /* new */
            "0\t60\t/r/roms/gb/a\n"   /* comeback */
            "0\t10\t/r/roms/gb/b\n"   /* too short: ignored entirely */
            "0\t60\t/r/roms/gb/a\n"   /* same as just before */
            "0\t60\t/r/roms/gb/b\n"); /* comeback */
    b = run(0);
    EQ(b.value[VB_COMEBACK], 2);
    EQ(b.value[VB_COLLECTOR], 2);

    /* visits: lines 0-1 are old history; visit 1 = 2..4 (3 games), visit 2
     * empty, visit 3 = 5..7 (2 games), visit 4 only a short session */
    text(S, "0\t60\t/r/roms/gb/old1\n0\t60\t/r/roms/gb/old2\n"
            "0\t60\t/r/roms/gb/a\n0\t60\t/r/roms/gb/b\n0\t60\t/r/roms/gb/c\n"
            "0\t60\t/r/roms/gb/a\n0\t60\t/r/roms/gb/a\n0\t60\t/r/roms/gb/b\n"
            "0\t5\t/r/roms/gb/c\n");
    text(V, "junk\nboot\tx\nboot\t2\r\nboot\t5\nboot\t5\nboot\t8\n");
    b = run(0);
    EQ(b.value[VB_REGULAR], 2);
    EQ(b.value[VB_HAT_TRICK], 1);
    EQ(b.value[VB_COLLECTOR], 5);

    /* log deleted: older, larger marks are dropped */
    text(S, "0\t60\t/r/roms/gb/a\n0\t60\t/r/roms/gb/b\n0\t60\t/r/roms/gb/c\n");
    text(V, "boot\t40\nboot\t90\nboot\t0\n");
    b = run(0);
    EQ(b.value[VB_REGULAR], 1);
    EQ(b.value[VB_HAT_TRICK], 1);

    /* huge files: 200000 sessions over 6000 games, 20000 power-ons */
    {
        FILE *f = fopen(S, "w");
        for (int i = 0; i < 200000; i++)
            fprintf(f, "0\t36\t/mnt/sdcard/roms/f%d/g%d\n", (i % 6000) % 12, i % 6000);
        fclose(f);
        f = fopen(V, "w");
        for (int i = 0; i < 20000; i++) fprintf(f, "boot\t%d\n", i * 10);
        fclose(f);
        b = run(0);
        EQ(b.value[VB_COLLECTOR], 4096);   /* capped */
        EQ(b.value[VB_QUICK_DRAW], 200000);
        EQ(b.value[VB_EXPLORER], 12);
        EQ(b.value[VB_MARATHON], 2000);
        EQ(b.level[VB_REGULAR], 10);
        EQ(b.level[VB_HAT_TRICK], 10);
    }

    /* saved levels: gains reported once, and never go down */
    text(S, "0\t60\t/mnt/sdcard/roms/gb/a.gb\n");
    text(V, "boot\t0\n");
    unsigned g = update(S, V, L, 0, &b);
    EQ(g, (1u << VB_COLLECTOR) | (1u << VB_REGULAR) | (1u << VB_EXPLORER));
    g = update(S, V, L, 0, &b);
    EQ(g, 0);
    unlink(S); unlink(V);
    g = update(S, V, L, 2, &b);
    EQ(g, (1u << VB_CURATOR) | (1u << VB_HUNTER)); /* 5 levels in all */
    EQ(b.level[VB_COLLECTOR], 1);
    EQ(b.value[VB_COLLECTOR], 0);
    g = update(S, V, L, 0, &b);
    EQ(b.level[VB_CURATOR], 2);

    /* every counted session is reported once */
    text(S, "0\t60\t/mnt/sdcard/roms/gb/a.gb\r\n0\t29\t/mnt/sdcard/roms/gb/a.gb\n"
            "0\t60\t/mnt/sdcard/roms/gb/a.gbc\njunk\n0\t45\t/mnt/sdcard/roms/gb/a.gb");
    memset(seen, 0, sizeof seen);
    vanta_each_session(S, count_session, seen);
    EQ(seen[0], 2);
    EQ(seen[1], 1);
    vanta_each_session("/no/such/file", count_session, seen);
    EQ(seen[0] + seen[1], 3);

    /* an existing saved file is replaced */
    {
        int first[VB_COUNT] = {1, 2, 3}, second[VB_COUNT] = {4, 5, 6, 7}, got[VB_COUNT];
        EQ(vanta_save(L, first), 0);
        EQ(vanta_save(L, second), 0);
        vanta_load_saved(L, got);
        for (int i = 0; i < VB_COUNT; i++) EQ(got[i], second[i]);
        unlink(L);
    }

    /* broken saved file */
    text(L, "junk\nCollector\t99\r\nHat Trick\t4\nMarathon\t-3\nNobody\t5\n");
    int saved[VB_COUNT];
    vanta_load_saved(L, saved);
    EQ(saved[VB_COLLECTOR], 10);
    EQ(saved[VB_HAT_TRICK], 4);
    EQ(saved[VB_MARATHON], 0);
    EQ(vanta_save("/no/such/dir/levels", saved), -1);

    /* a failed save: the same gain is announced once per run */
    unlink(L);
    text(S, "0\t60\t/mnt/sdcard/roms/gb/a.gb\n");
    g = update(S, V, "/no/such/dir/levels", 0, &b);
    EQ(g, (1u << VB_COLLECTOR) | (1u << VB_EXPLORER));
    g = update(S, V, "/no/such/dir/levels", 0, &b);
    EQ(g, 0);
    EQ(b.level[VB_COLLECTOR], 1);
    g = update(S, V, L, 0, &b); /* card writable again: saved, not re-announced */
    EQ(g, 0);
    vanta_load_saved(L, saved);
    EQ(saved[VB_COLLECTOR], 1);

    extra();

    unlink(S); unlink(V); unlink(L); rmdir(dir);
    printf("%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
