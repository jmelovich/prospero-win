/* SPDX-License-Identifier: LGPL-2.1-or-later */
#include "../src/pw_sc_input.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static PwScConfig config;
static PwScInput input;
static PwInputMapEvent ev[256];
static PwScPad pad;
enum { TICK = 4000 };

static size_t tick(const PwScState *s) { return pw_sc_input_tick(&input, &config, s, TICK, &pad, ev, 256); }
static int has(size_t n, uint32_t type, uint32_t code, uint32_t down)
{
    for (size_t i = 0; i < n; i++)
        if (ev[i].type == type && ev[i].code == code && ev[i].down == down) return 1;
    return 0;
}
static void load(const char *vdf)
{
    char error[64] = "";
    int rc = pw_sc_config_load(&config, vdf, strlen(vdf), error, sizeof(error));
    if (rc) fprintf(stderr, "load: %s\n", error);
    assert(rc == 0);
    pw_sc_input_init(&input);
}

#define BIND(input, act, binding) \
    "\"" input "\" { \"activators\" { \"" act "\" { \"bindings\" { \"binding\" \"" binding "\" } } } }\n"

static void test_default(void)
{
    load(pw_sc_config_default_vdf());
    assert(config.groups == 9 && config.presets == 1);
    PwScState s;
    memset(&s, 0, sizeof(s));
    s.controls = 1u << PW_SCI_A | 1u << PW_SCI_MENU | 1u << PW_SCI_DUP;
    s.lx = 32767;
    s.ly = 32767;
    s.rt = 32767;
    tick(&s);
    assert(pad.buttons == (0x4000u | 0x0008u | 0x0010u | 0x0200u));
    assert(pad.lx == 255 && pad.ly == 0 && pad.r2 == 255 && pad.l2 == 0);
    assert(pad.rx == 128 && pad.ry == 128);
    /* View is Back (Create in the DualSense form); the ... and Steam buttons send nothing */
    s.controls = 1u << PW_SCI_VIEW | 1u << PW_SCI_QAM | 1u << PW_SCI_STEAM;
    s.lx = s.ly = 0;
    s.rt = 0;
    tick(&s);
    assert(pad.buttons == 0x0001u);
    /* right trackpad: the mouse, its click the left button */
    memset(&s, 0, sizeof(s));
    s.touch = PW_SCI_TOUCH_RPAD;
    s.rpad_x = 0;
    s.rpad_y = 0;
    tick(&s);
    s.rpad_x = 4370;      /* about 1/15 of the pad: 100 px */
    s.rpad_y = -4370;
    s.controls = 1u << PW_SCI_RPAD_CLICK;
    size_t n = tick(&s);
    assert(has(n, PW_INPUT_MAP_MOUSE_BUTTON, 0, 1));
    int moved = 0;
    for (size_t i = 0; i < n; i++)
        if (ev[i].type == PW_INPUT_MAP_MOUSE_MOVE) { assert(ev[i].x == 100 && ev[i].y == 100); moved = 1; }
    assert(moved);
    s.controls = 0;
    n = tick(&s);
    assert(has(n, PW_INPUT_MAP_MOUSE_BUTTON, 0, 0));
    /* left trackpad: a d-pad only when clicked */
    memset(&s, 0, sizeof(s));
    s.touch = PW_SCI_TOUCH_LPAD;
    s.lpad_y = 30000;
    tick(&s);
    assert(!(pad.buttons & 0x0010u));
    s.controls = 1u << PW_SCI_LPAD_CLICK;
    tick(&s);
    assert(pad.buttons & 0x0010u);
}

static void test_keys_long_double(void)
{
    load("\"controller_mappings\" { \"version\" \"3\"\n"
         "\"group\" { \"id\" \"0\" \"mode\" \"four_buttons\" \"inputs\" {\n"
         BIND("button_A", "Full_Press", "key_press SPACE")
         "\"button_B\" { \"activators\" { \"Full_Press\" { \"bindings\" { \"binding\" \"key_press E\" } }\n"
         "  \"Long_Press\" { \"bindings\" { \"binding\" \"key_press LEFT_SHIFT\" \"binding\" \"key_press F5\" }"
         "  \"settings\" { \"long_press_time\" \"200\" } } } }\n"
         "\"button_X\" { \"activators\" { \"Double_Press\" { \"bindings\" { \"binding\" \"mouse_wheel SCROLL_UP\" } } } }\n"
         "} }\n"
         "\"preset\" { \"id\" \"0\" \"name\" \"Default\" \"group_source_bindings\" { \"0\" \"button_diamond active\" } } }");
    PwScState s;
    memset(&s, 0, sizeof(s));
    s.controls = 1u << PW_SCI_A;
    size_t n = tick(&s);
    assert(n == 1 && has(n, PW_INPUT_MAP_KEY, 0x20, 1));
    assert(pad.buttons == 0);           /* mapped to a key: the controller has none of it */
    s.controls = 0;
    n = tick(&s);
    assert(n == 1 && has(n, PW_INPUT_MAP_KEY, 0x20, 0));

    /* B tapped: E as a tap on release, not shift */
    s.controls = 1u << PW_SCI_B;
    n = tick(&s);
    assert(n == 0);
    s.controls = 0;
    n = tick(&s);
    assert(n == 1 && has(n, PW_INPUT_MAP_KEY, 'E', 1));
    for (int i = 0; i < 20; i++) tick(&s);      /* the tap lasts 50 ms */
    assert(input.key_holders['E'] == 0);

    /* B held: shift and F5 after 200 ms, no E */
    s.controls = 1u << PW_SCI_B;
    size_t total = 0;
    int shift = 0, f5 = 0, e = 0;
    for (int i = 0; i < 60; i++) {
        n = tick(&s);
        total += n;
        shift |= has(n, PW_INPUT_MAP_KEY, 0xa0, 1);
        f5 |= has(n, PW_INPUT_MAP_KEY, 0x74, 1);
    }
    assert(shift && f5);
    s.controls = 0;
    n = tick(&s);
    e = has(n, PW_INPUT_MAP_KEY, 'E', 1);
    assert(!e && has(n, PW_INPUT_MAP_KEY, 0xa0, 0) && has(n, PW_INPUT_MAP_KEY, 0x74, 0));

    /* X double-pressed: one wheel notch up */
    s.controls = 1u << PW_SCI_X;
    n = tick(&s);
    assert(n == 0);
    s.controls = 0;
    tick(&s);
    s.controls = 1u << PW_SCI_X;
    n = tick(&s);
    assert(n == 1 && ev[0].type == PW_INPUT_MAP_MOUSE_WHEEL && ev[0].x == 1);
    (void)total;
}

static void test_layers_and_shift(void)
{
    load("\"controller_mappings\" { \"version\" \"3\"\n"
         "\"group\" { \"id\" \"0\" \"mode\" \"four_buttons\" \"inputs\" {\n" BIND("button_A", "Full_Press", "xinput_button A") "} }\n"
         "\"group\" { \"id\" \"1\" \"mode\" \"four_buttons\" \"inputs\" {\n" BIND("button_A", "Full_Press", "key_press Q") "} }\n"
         "\"group\" { \"id\" \"2\" \"mode\" \"switches\" \"inputs\" {\n"
         BIND("button_back_left", "Full_Press", "controller_action hold_layer 2 0 0")
         BIND("button_back_right", "Full_Press", "mode_shift joystick 4") "} }\n"
         "\"group\" { \"id\" \"3\" \"mode\" \"joystick_move\" }\n"
         "\"group\" { \"id\" \"4\" \"mode\" \"joystick_camera\" }\n"
         "\"preset\" { \"id\" \"0\" \"name\" \"Default\" \"group_source_bindings\" {\n"
         "  \"0\" \"button_diamond active\" \"2\" \"switch active\" \"3\" \"joystick active\" \"4\" \"joystick active modeshift\" } }\n"
         "\"preset\" { \"id\" \"1\" \"name\" \"Layer\" \"group_source_bindings\" { \"1\" \"button_diamond active\" } }\n"
         "\"action_layers\" { \"Layer\" { \"title\" \"Layer\" } }\n"
         "}");
    assert(config.presets == 2 && config.is_layer[1] && !config.is_layer[0]);
    PwScState s;
    memset(&s, 0, sizeof(s));
    s.controls = 1u << PW_SCI_A;
    tick(&s);
    assert(pad.buttons == 0x4000u);
    /* hold L4: the layer's A is Q; the base A lets go */
    s.controls = 1u << PW_SCI_A | 1u << PW_SCI_L4;
    tick(&s);
    size_t n = tick(&s);
    assert(input.key_holders['Q'] == 1 && pad.buttons == 0);
    /* let go of L4: a layer change takes effect the next tick */
    s.controls = 1u << PW_SCI_A;
    n = tick(&s);
    n = tick(&s);
    assert(has(n, PW_INPUT_MAP_KEY, 'Q', 0) && input.key_holders['Q'] == 0 && pad.buttons == 0x4000u);
    /* mode shift on R4: the left stick moves the mouse instead of the stick */
    memset(&s, 0, sizeof(s));
    s.lx = 32767;
    tick(&s);
    assert(pad.lx == 255);
    s.controls = 1u << PW_SCI_R4;
    tick(&s);
    int moved = 0;
    for (int i = 0; i < 10; i++) {
        n = tick(&s);
        assert(pad.lx == 128);
        for (size_t k = 0; k < n; k++) moved |= ev[k].type == PW_INPUT_MAP_MOUSE_MOVE && ev[k].x > 0;
    }
    assert(moved);
}

static void test_gyro_and_wheel(void)
{
    load("\"controller_mappings\" { \"version\" \"3\"\n"
         "\"group\" { \"id\" \"0\" \"mode\" \"absolute_mouse\" }\n"
         "\"group\" { \"id\" \"1\" \"mode\" \"scrollwheel\" \"inputs\" {\n"
         BIND("scroll_clockwise", "Full_Press", "mouse_wheel SCROLL_DOWN")
         BIND("scroll_counterclockwise", "Full_Press", "mouse_wheel SCROLL_UP") "} }\n"
         "\"preset\" { \"id\" \"0\" \"name\" \"Default\" \"group_source_bindings\" {\n"
         "  \"0\" \"gyro active\" \"1\" \"left_trackpad active\" } } }");
    PwScState s;
    memset(&s, 0, sizeof(s));
    s.gyro[2] = -16 * 100;                 /* turning right at 100°/s */
    int right = 0;
    for (int i = 0; i < 50; i++) {
        size_t n = tick(&s);
        for (size_t k = 0; k < n; k++) right |= ev[k].type == PW_INPUT_MAP_MOUSE_MOVE && ev[k].x > 0;
    }
    assert(right);
    /* a little over a quarter turn clockwise round the left pad: three notches down */
    memset(&s, 0, sizeof(s));
    s.touch = PW_SCI_TOUCH_LPAD;
    int down = 0;
    for (int deg = 90; deg >= -5; deg -= 5) {
        s.lpad_x = (int16_t)(20000 * __builtin_cos(deg * 3.14159265 / 180));
        s.lpad_y = (int16_t)(20000 * __builtin_sin(deg * 3.14159265 / 180));
        size_t n = tick(&s);
        for (size_t k = 0; k < n; k++) down += ev[k].type == PW_INPUT_MAP_MOUSE_WHEEL && ev[k].x == -1;
    }
    assert(down == 3);
}

static void test_release_and_errors(void)
{
    load(pw_sc_config_default_vdf());
    PwScState s;
    memset(&s, 0, sizeof(s));
    s.touch = PW_SCI_TOUCH_RPAD;
    s.controls = 1u << PW_SCI_RPAD_CLICK;
    tick(&s);
    size_t n = pw_sc_input_release(&input, ev, 256);
    assert(n == 1 && ev[0].type == PW_INPUT_MAP_MOUSE_BUTTON && ev[0].down == 0);
    char error[64];
    assert(pw_sc_config_load(&config, "\"x\" {", 5, error, sizeof(error)) == -1);
    assert(pw_sc_config_load(&config, "\"other\" { }", 11, error, sizeof(error)) == -1);
    const char *bad = "\"controller_mappings\" { \"group\" { \"id\" \"0\" \"mode\" \"radial_menu\" } "
                      "\"preset\" { \"id\" \"0\" \"group_source_bindings\" { \"0\" \"right_trackpad active\" } } }";
    assert(pw_sc_config_load(&config, bad, strlen(bad), error, sizeof(error)) == 0);   /* kept, sends nothing */
}

int main(void)
{
    test_default();
    test_keys_long_double();
    test_layers_and_shift();
    test_gyro_and_wheel();
    test_release_and_errors();
    printf("pw_sc_input passed\n");
    return 0;
}
