/* SPDX-License-Identifier: LGPL-2.1-or-later */
/* The Steam Input overlay: navigation, editing, save and reload; with an argument, also writes each page as a PPM. */
#include "../src/pw_sc_overlay.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static PwScConfig config;
static PwScOverlay overlay;
static uint32_t pixels[PW_SC_OVERLAY_W * PW_SC_OVERLAY_H];
static const char *dump_dir;
static PwScArt art;
static PwScConfig preview;

/* The baked pictures (raw "SCA1" RGBA and "id x y" lines) from a folder, for the screenshots. */
static void load_art(const char *dir)
{
    static const char *names[2] = {"steam-front", "steam-back"};
    for (int k = 0; k < 2; k++) {
        char path[512];
        snprintf(path, sizeof(path), "%s/%s.rgba", dir, names[k]);
        FILE *f = fopen(path, "rb");
        if (!f) return;
        char magic[4];
        uint32_t wh[2];
        if (fread(magic, 1, 4, f) == 4 && fread(wh, 4, 2, f) == 2 && !memcmp(magic, "SCA1", 4)) {
            uint32_t *px = malloc((size_t)wh[0] * wh[1] * 4);
            if (px && fread(px, 4, (size_t)wh[0] * wh[1], f) == (size_t)wh[0] * wh[1]) {
                art.side[k].pixels = px;
                art.side[k].w = (int)wh[0];
                art.side[k].h = (int)wh[1];
            }
        }
        fclose(f);
        snprintf(path, sizeof(path), "%s/%s.txt", dir, names[k]);
        f = fopen(path, "r");
        while (f && art.side[k].spots < PW_SC_ART_SPOTS &&
               fscanf(f, "%7s %d %d", art.side[k].spot[art.side[k].spots].id, &art.side[k].spot[art.side[k].spots].x,
                      &art.side[k].spot[art.side[k].spots].y) == 3)
            art.side[k].spots++;
        if (f) fclose(f);
    }
}

/* Presses and lets go of one control (a PW_SCI_* bit index), or of none for -1. */
static int press(int bit)
{
    PwScState s;
    memset(&s, 0, sizeof(s));
    s.controls = bit >= 0 ? 1u << bit : 0;
    int r = pw_sc_overlay_tick(&overlay, &config, &s, 16000);
    s.controls = 0;
    int r2 = pw_sc_overlay_tick(&overlay, &config, &s, 16000);
    return r ? r : r2;
}

static void dump(const char *name)
{
    if (!dump_dir) return;
    pw_sc_overlay_draw(&overlay, &config, &preview, &art, pixels, PW_SC_OVERLAY_W);
    char path[256];
    snprintf(path, sizeof(path), "%s/%s.ppm", dump_dir, name);
    FILE *f = fopen(path, "wb");
    assert(f);
    fprintf(f, "P6\n%d %d\n255\n", PW_SC_OVERLAY_W, PW_SC_OVERLAY_H);
    for (int i = 0; i < PW_SC_OVERLAY_W * PW_SC_OVERLAY_H; i++) {
        uint8_t rgb[3] = {(uint8_t)pixels[i], (uint8_t)(pixels[i] >> 8), (uint8_t)(pixels[i] >> 16)};
        fwrite(rgb, 1, 3, f);
    }
    fclose(f);
}

int main(int argc, char **argv)
{
    dump_dir = argc > 1 ? argv[1] : NULL;
    if (argc > 2) load_art(argv[2]);
    char error[64];
    const char *vdf = pw_sc_config_default_vdf();
    assert(pw_sc_config_load(&config, vdf, strlen(vdf), error, sizeof(error)) == 0);
    pw_sc_overlay_init(&overlay, "Slay the Spire 2");
    pw_sc_overlay_open(&overlay);
    overlay.art = &art;
    press(-1);
    assert(overlay.page == PW_SC_PAGE_VISUAL);
    dump("0-visual-front");
    press(PW_SCI_RB);
    dump("0-visual-back");
    press(PW_SCI_LB);
    press(PW_SCI_Y);
    assert(overlay.page == PW_SC_PAGE_HOME);
    dump("1-home");
    /* down to the Right Trackpad (fourth row) */
    for (int i = 0; i < 3; i++) press(PW_SCI_DDOWN);
    assert(overlay.cursor[PW_SC_PAGE_HOME] == 3);
    press(PW_SCI_A);
    assert(overlay.page == PW_SC_PAGE_CONTROL && overlay.source == 3);
    dump("2-right-trackpad");
    /* its click: bind it to the right mouse button */
    press(PW_SCI_DDOWN);
    press(PW_SCI_A);
    assert(overlay.page == PW_SC_PAGE_BIND && overlay.category == PW_SCI_CHOICE_MOUSE);
    dump("3-binding");
    press(PW_SCI_DDOWN);
    press(PW_SCI_DDOWN);       /* None, Left Click, Right Click */
    press(PW_SCI_A);
    assert(overlay.page == PW_SC_PAGE_CONTROL && overlay.changed);
    char label[32];
    pw_sc_binding_label(pw_sc_get_binding(&config, pw_sc_source_group(&config, 0, 3), 8), label, sizeof(label));
    assert(!strcmp(label, "Right Click"));
    /* its mode, one to the right: Directional Pad */
    press(PW_SCI_DUP);
    press(PW_SCI_DRIGHT);
    assert(pw_sc_group_mode(&config, pw_sc_source_group(&config, 0, 3)) == 2);
    dump("4-dpad");
    /* the A button on the keyboard: Space */
    press(PW_SCI_B);
    assert(overlay.page == PW_SC_PAGE_HOME);
    for (int i = 0; i < 3; i++) press(PW_SCI_DUP);
    press(PW_SCI_A);
    assert(overlay.source == 0);
    press(PW_SCI_DDOWN);
    press(PW_SCI_A);
    press(PW_SCI_RB);          /* Gamepad -> Keyboard */
    assert(overlay.category == PW_SCI_CHOICE_KEY);
    press(PW_SCI_DDOWN);
    press(PW_SCI_DDOWN);
    press(PW_SCI_DDOWN);       /* None, Esc, Enter, Space */
    dump("5-keyboard");
    press(PW_SCI_A);
    pw_sc_binding_label(pw_sc_get_binding(&config, pw_sc_source_group(&config, 0, 0), 0), label, sizeof(label));
    assert(!strcmp(label, "Key Space"));

    /* save: written, read back, the same */
    assert(press(PW_SCI_MENU) == PW_SC_OVERLAY_SAVE);
    static char text[1 << 18];
    size_t n = pw_sc_config_write(&config, text, sizeof(text));
    assert(n > 0);
    static PwScConfig back;
    if (pw_sc_config_load(&back, text, n, error, sizeof(error)) != 0) { fprintf(stderr, "%s\n%s", error, text); return 1; }
    pw_sc_binding_label(pw_sc_get_binding(&back, pw_sc_source_group(&back, 0, 0), 0), label, sizeof(label));
    assert(!strcmp(label, "Key Space"));
    assert(pw_sc_group_mode(&back, pw_sc_source_group(&back, 0, 3)) == 2);
    for (int s = 0; s < PW_SCI_SOURCES; s++)
        assert((pw_sc_source_group(&back, 0, s) < 0) == (pw_sc_source_group(&config, 0, s) < 0));
    /* and its own writing again is identical */
    static char again[1 << 18];
    assert(pw_sc_config_write(&back, again, sizeof(again)) == n && !memcmp(text, again, n));

    /* the keyboard template, then B on the home page closes */
    while (overlay.page != PW_SC_PAGE_HOME) press(PW_SCI_B);
    for (int i = 0; i < 12; i++) press(PW_SCI_DDOWN);
    press(PW_SCI_A);
    assert(!strcmp(config.title, "Keyboard (WASD) and Mouse"));
    dump("6-template");
    /* community layouts: the list the title gave, and the one picked */
    overlay.community_count = 2;
    overlay.community[0] = (PwScCommunityLayout){3844590600ull, 12, 1, "sts2 frts"};
    overlay.community[1] = (PwScCommunityLayout){3818562641ull, 30, 2, "einelytja - mouse and scroll wheel"};
    while (overlay.cursor[PW_SC_PAGE_HOME] != 10) press(PW_SCI_DUP);
    press(PW_SCI_A);
    assert(overlay.page == PW_SC_PAGE_COMMUNITY);
    press(PW_SCI_DDOWN);
    dump("7-community");
    assert(press(PW_SCI_A) == PW_SC_OVERLAY_COMMUNITY && overlay.community_pick == 3818562641ull);
    /* X previews the highlighted layout on the controller; A applies it */
    press(PW_SCI_X);
    assert(overlay.page == PW_SC_PAGE_PREVIEW && overlay.preview_want == 3818562641ull);
    {
        const char *vdf2 = pw_sc_config_keyboard_vdf();
        assert(pw_sc_config_load(&preview, vdf2, strlen(vdf2), error, sizeof(error)) == 0);
    }
    dump("8-preview");
    assert(press(PW_SCI_A) == PW_SC_OVERLAY_COMMUNITY && overlay.community_pick == 3818562641ull);
    press(PW_SCI_B);           /* preview -> list */
    press(PW_SCI_B);           /* list -> home */
    press(PW_SCI_B);           /* home -> controller */
    assert(overlay.page == PW_SC_PAGE_VISUAL);
    /* A on the controller's A button opens the Buttons page on its A row */
    while (overlay.view_side) press(PW_SCI_LB);
    assert(press(PW_SCI_B) == PW_SC_OVERLAY_CLOSE);
    printf("pw_sc_overlay passed\n");
    return 0;
}
