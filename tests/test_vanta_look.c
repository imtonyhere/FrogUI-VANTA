#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include "vanta_look.h"

static int at(const char *key) { return vanta_look_index(key); }

/* context: " key key " of the looks that are not installed */
static int without(int look, void *context) {
    char word[40];
    snprintf(word, sizeof word, " %s ", vanta_look_key(look));
    return !strstr(context, word);
}

static int only_midnight(int look, void *context) {
    (void)context;
    return look == 0;
}

int main(void) {
    VantaLook k, d;
    vanta_look_defaults(&d);

    /* a good file (the zen look.json) */
    assert(vanta_look_parse(
        "{\n \"look\": \"zen\",\n \"name\": \"Morning Sand\",\n \"style\": \"zen\",\n"
        " \"text\": \"#4a5548\",\n \"text2\": \"#4A5549\",\n \"muted\": \"#5e564a\",\n"
        " \"accent\": \"#4a5548\",\n \"warning\": \"#5e564a\",\n \"danger\": \"#96382e\",\n"
        " \"bg\": \"#0b1422\"\n}", &k) == 6);
    assert(k.text == 0x4a5548 && k.text2 == 0x4a5549 && k.muted == 0x5e564a);
    assert(k.accent == 0x4a5548 && k.warning == 0x5e564a && k.danger == 0x96382e);
    /* a light look gets a light dialog and dark lines */
    assert((k.panel >> 16) > 200 && k.line == k.text && k.charge == k.accent);

    /* a dark look gets a dark dialog */
    assert(vanta_look_parse("{\"text\":\"#e2f0ff\",\"muted\":\"#8caccc\"}", &k) == 2);
    assert((k.panel >> 16) < 60);

    /* the midnight palette keeps the approved Glass colours */
    assert(vanta_look_parse("{\"text\":\"#f0f3f7\",\"muted\":\"#b2bac6\"}", &k) == 2);
    assert(!memcmp(&k, &d, sizeof k));

    /* missing keys keep midnight's */
    assert(vanta_look_parse("{\"danger\":\"#123456\"}", &k) == 1);
    assert(k.danger == 0x123456 && k.text == d.text && k.accent == d.accent &&
           k.panel == d.panel);

    /* junk */
    const char *junk[] = {"", "not json", "{\"text\":", "\"text\"", "{\"text\": 12}",
        "{\"text\":\"#12\"}", "{\"text\":\"#gggggg\"}", "{\"text\":\"#1234567\"}",
        "{\"name\":\"text\"}", "\"", "{\"text\":\"#"};
    for (size_t i = 0; i < sizeof junk / sizeof junk[0]; i++) {
        assert(vanta_look_parse(junk[i], &k) == 0);
        assert(!memcmp(&k, &d, sizeof k));
    }
    /* a value that equals a key name is not taken for the key */
    assert(vanta_look_parse("{\"x\":\"text\",\"text\":\"#010203\"}", &k) == 1);
    assert(k.text == 0x010203);

    /* files */
    assert(vanta_look_load("/tmp/no_such_look.json", &k) == 0);
    assert(!memcmp(&k, &d, sizeof k));
    FILE *f = fopen("/tmp/t_look.json", "w");
    fputs("{\"accent\": \"#22e6e6\"}", f);
    fclose(f);
    assert(vanta_look_load("/tmp/t_look.json", &k) == 1 && k.accent == 0x22e6e6);
    unlink("/tmp/t_look.json");

    /* a 5 KB file is read whole; one over 8 KB is refused */
    for (int size = 5000; size <= 9000; size += 4000) {
        f = fopen("/tmp/t_look.json", "w");
        fputs("{", f);
        for (int i = 0; i < size; i++) fputc(' ', f);
        fputs("\"accent\": \"#22e6e6\"}", f);
        fclose(f);
        assert(vanta_look_load("/tmp/t_look.json", &k) == (size < 8000));
    }
    unlink("/tmp/t_look.json");
    assert(!strcmp(vanta_look_name(at("forest")), "Forest Mist"));
    assert(!strcmp(vanta_look_name(at("zen_snow")), "First Snow"));

    /* names */
    assert(VANTA_LOOKS == 29);
    for (int i = 0; i < VANTA_LOOKS; i++) {
        assert(vanta_look_index(vanta_look_key(i)) == i);
        /* grouped by theme */
        assert(!i || vanta_look_theme(i) - vanta_look_theme(i - 1) == 0 ||
               vanta_look_theme(i) - vanta_look_theme(i - 1) == 1);
    }
    assert(vanta_look_index("zen\r") == at("zen") && vanta_look_index("") == 0 &&
           vanta_look_index("zenith") == 0 && vanta_look_index("ze") == 0);
    assert(vanta_look_index("zen_snow\n") == at("zen_snow") && at("zen_snow") > at("zen"));
    assert(!strcmp(vanta_theme_name(0), "Glass") && !strcmp(vanta_theme_name(3), "Witchcore"));
    assert(!strcmp(vanta_theme_name(4), "Line Field") && !strcmp(vanta_theme_name(99), "Glass"));
    assert(!strcmp(vanta_look_name(0), "Midnight"));
    assert(!strcmp(vanta_look_name(at("candy_mint")), "Mint Chip"));
    assert(!strcmp(vanta_look_name(at("vhs_drive")), "Midnight Drive"));

    /* everything installed: themes go round and land on the default colour */
    const char *all = "";
    int now = 0;
    static const char *defaults[] = {"candy", "cyber", "witch", "line", "zen", "vhs",
                                     "pulse", "midnight"};
    for (int i = 0; i < 8; i++) {
        now = vanta_look_next_theme(now, 1, without, (void *)all);
        assert(now == at(defaults[i]));
    }
    assert(vanta_look_next_theme(at("candy_blue"), 1, without, (void *)all) == at("cyber"));
    assert(vanta_look_next_theme(at("candy_blue"), -1, without, (void *)all) == 0);
    /* colours go round inside the theme, both ways */
    assert(vanta_look_next_colour(at("cyber"), 1, without, (void *)all) == at("cyber_toxic"));
    assert(vanta_look_next_colour(at("cyber_synth"), 1, without, (void *)all) == at("cyber"));
    assert(vanta_look_next_colour(at("cyber"), -1, without, (void *)all) == at("cyber_synth"));
    assert(vanta_look_next_colour(0, -1, without, (void *)all) == at("daylight"));

    /* missing art is skipped */
    const char *gone = " cyber cyber_amber candy candy_mint candy_blue candy_lemon ";
    assert(vanta_look_next_theme(0, 1, without, (void *)gone) == at("cyber_toxic"));
    assert(vanta_look_next_colour(at("cyber_toxic"), 1, without, (void *)gone) == at("cyber_synth"));
    /* nothing else there: stay */
    assert(vanta_look_next_theme(0, 1, only_midnight, NULL) == 0);
    assert(vanta_look_next_colour(0, 1, only_midnight, NULL) == 0);
    assert(vanta_look_next_colour(at("zen"), 1, only_midnight, NULL) == at("zen"));

    puts("vanta_look: all tests passed");
    return 0;
}
