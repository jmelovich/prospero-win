/* SPDX-License-Identifier: LGPL-2.1-or-later */
#ifndef PW_SC_INPUT_H
#define PW_SC_INPUT_H
/*
 * Steam Input for a Steam Controller (2026) read through SteamController-PS5's
 * raw feed: a configuration in Valve's own controller-config format (VDF,
 * controller_mappings version 3, the Steam Deck's source names) turned, tick
 * by tick, into the game's controller and the keys, mouse buttons, pointer
 * motion and wheel notches it sends, as pw_input_map's events.
 *
 * Supported: groups with the modes four_buttons, dpad, joystick_move,
 * joystick_camera, absolute_mouse, mouse_joystick, trigger, scrollwheel,
 * single_button and switches; the gyro as absolute_mouse or mouse_joystick;
 * activators Full_Press, Start_Press, Release_Press, Long_Press and
 * Double_Press; bindings xinput_button, key_press, mouse_button,
 * mouse_wheel, controller_action (CHANGE_PRESET, hold_layer, add_layer,
 * remove_layer) and mode_shift; several presets (action sets) and layers.
 * Unknown modes and bindings are kept but send nothing.
 *
 * Nothing here reads the feed or posts input; the title does both.
 */
#include "pw_input_map.h"
#include "pw_vdf.h"
#include <stddef.h>
#include <stdint.h>

/* The controller's state for one tick: what a raw feed frame carries. */
enum {
    PW_SCI_A, PW_SCI_B, PW_SCI_X, PW_SCI_Y, PW_SCI_LB, PW_SCI_RB, PW_SCI_LT, PW_SCI_RT, PW_SCI_L3, PW_SCI_R3,
    PW_SCI_DUP, PW_SCI_DDOWN, PW_SCI_DLEFT, PW_SCI_DRIGHT, PW_SCI_VIEW, PW_SCI_MENU, PW_SCI_STEAM, PW_SCI_QAM,
    PW_SCI_L4, PW_SCI_L5, PW_SCI_R4, PW_SCI_R5, PW_SCI_LPAD_CLICK, PW_SCI_RPAD_CLICK,
};
enum { PW_SCI_TOUCH_LPAD = 1, PW_SCI_TOUCH_RPAD = 2 };
typedef struct PwScState {
    uint32_t controls;               /* 1 << PW_SCI_* */
    int16_t lt, rt;                  /* 0..32767 */
    int16_t lx, ly, rx, ry;          /* y up */
    int16_t lpad_x, lpad_y, rpad_x, rpad_y; /* y up */
    uint8_t touch;                   /* PW_SCI_TOUCH_* */
    int16_t gyro[3];                 /* 16 per degree a second: pitch, roll, yaw */
} PwScState;

/* The game's controller: DualSense button bits (Cross is A, Create is Back,
 * Options Start), sticks 0..255 with y down, triggers 0..255. */
typedef struct PwScPad {
    uint32_t buttons;
    uint8_t lx, ly, rx, ry, l2, r2;
} PwScPad;

enum { PW_SCI_MAX_GROUPS = 96, PW_SCI_MAX_BINDINGS = 640, PW_SCI_MAX_PRESETS = 16, PW_SCI_SOURCES = 10,
       PW_SCI_INPUTS_PER_GROUP = 12, PW_SCI_ACTIVATORS = 5 };

/* A configuration, compiled from VDF into flat tables. */
typedef struct PwSciBinding {
    uint8_t kind;      /* PW_SCI_BIND_* */
    uint16_t code;     /* pad button bit index, virtual key, mouse button, wheel direction, preset or layer */
    uint16_t arg;      /* mode_shift: the group; others: 0 */
} PwSciBinding;
typedef struct PwSciActivator {
    uint8_t type;      /* PW_SCI_ACT_* */
    uint16_t first, count;   /* into bindings */
    uint16_t long_ms;
} PwSciActivator;
typedef struct PwSciInput {
    uint8_t id;        /* PW_SCI_IN_* */
    uint8_t activators;
    PwSciActivator activator[PW_SCI_ACTIVATORS];
} PwSciInput;
typedef struct PwSciGroup {
    int32_t vdf_id;
    uint8_t mode;      /* PW_SCI_MODE_* */
    uint8_t inputs;
    PwSciInput input[PW_SCI_INPUTS_PER_GROUP];
    /* settings, already scaled */
    uint16_t sensitivity;      /* percent */
    uint8_t output;            /* sticks: 0 left, 1 right; triggers: 0 left, 1 right, 2 none */
    uint8_t requires_click, invert_x, invert_y;
    uint16_t deadzone;         /* of 32767 */
} PwSciGroup;
typedef struct PwSciPreset {
    char name[32];
    int16_t group[PW_SCI_SOURCES];       /* index into groups, -1 none */
    int16_t shift[PW_SCI_SOURCES];       /* mode-shift group, -1 none */
} PwSciPreset;
typedef struct PwScConfig {
    char title[64];
    uint16_t groups, bindings, presets, layers;
    PwSciGroup group[PW_SCI_MAX_GROUPS];
    PwSciBinding binding[PW_SCI_MAX_BINDINGS];
    PwSciPreset preset[PW_SCI_MAX_PRESETS];    /* action sets first, then layers */
    uint8_t is_layer[PW_SCI_MAX_PRESETS];
} PwScConfig;

/* Compiles a VDF configuration. Returns 0, or -1 when it is not a
 * controller_mappings document (error says why). */
int pw_sc_config_load(PwScConfig *config, const char *text, size_t length, char *error, size_t error_size);
/* The built-in "Gamepad with Mouse Trackpad" layout. */
const char *pw_sc_config_default_vdf(void);

/* Per-tick state. */
typedef struct PwScInput {
    PwScState previous;
    int have_previous;
    uint32_t held_inputs[PW_SCI_MAX_GROUPS];         /* input bits per group, last tick */
    uint64_t activator_on[PW_SCI_MAX_GROUPS];        /* bit = input * PW_SCI_ACTIVATORS + activator */
    int64_t press_us[PW_SCI_MAX_GROUPS][PW_SCI_INPUTS_PER_GROUP];
    int64_t release_us[PW_SCI_MAX_GROUPS][PW_SCI_INPUTS_PER_GROUP];
    uint8_t taps[PW_SCI_MAX_GROUPS][PW_SCI_INPUTS_PER_GROUP];
    int16_t active_group[PW_SCI_SOURCES];            /* group each source ran last tick */
    uint8_t key_holders[256];
    uint8_t mouse_holders[5];
    uint8_t pad_holders[24];
    int64_t pointer_x, pointer_y;                    /* 1/65536 pixel, not yet sent */
    int32_t wheel_angle[2];                          /* scrollwheel, per trackpad */
    int preset;                                      /* the action set */
    uint32_t layers;                                 /* bit per preset index applied over it */
    uint32_t shifts;                                 /* bit per source: mode shift held */
    int16_t shift_group[PW_SCI_SOURCES];             /* the group a held mode shift selects */
    uint8_t long_fired[PW_SCI_MAX_GROUPS][PW_SCI_INPUTS_PER_GROUP];
    int64_t pulse_until[PW_SCI_MAX_GROUPS][PW_SCI_INPUTS_PER_GROUP * PW_SCI_ACTIVATORS];
    int64_t layer_hold;                              /* bit per preset: held by hold_layer */
    uint32_t soft_inputs[PW_SCI_MAX_GROUPS];         /* per group: inputs past their soft pull this tick */
    uint32_t soft_previous[PW_SCI_MAX_GROUPS];
    /* flick stick, per source: on while past the outer edge, the stick's angle, and the turn still to make */
    uint8_t flick_on[PW_SCI_SOURCES];
    float flick_angle[PW_SCI_SOURCES], flick_left[PW_SCI_SOURCES];
    int64_t now_us;
    float gyro_bias[3];
    uint32_t gyro_still_us;
} PwScInput;

void pw_sc_input_init(PwScInput *input);
/* One tick. Returns the events written (at most max). */
size_t pw_sc_input_tick(PwScInput *input, const PwScConfig *config, const PwScState *state, uint32_t tick_us,
                        PwScPad *pad, PwInputMapEvent *out, size_t max);
/* Lets go of everything held (for focus loss and a changed configuration). */
size_t pw_sc_input_release(PwScInput *input, PwInputMapEvent *out, size_t max);

/* Names, for the overlay and the writer. */
const char *pw_sc_source_name(int source);
int pw_sc_source_from_name(const char *name);

/* ── editing, for the overlay (src/pw_sc_overlay.c) ── */
/* A group's inputs, as Steam names them (button_A, dpad_north, click, button_back_left...). */
enum {
    PW_SCI_IN_A, PW_SCI_IN_B, PW_SCI_IN_X, PW_SCI_IN_Y, PW_SCI_IN_NORTH, PW_SCI_IN_SOUTH, PW_SCI_IN_EAST,
    PW_SCI_IN_WEST, PW_SCI_IN_CLICK, PW_SCI_IN_CW, PW_SCI_IN_CCW, PW_SCI_IN_ESCAPE, PW_SCI_IN_MENU,
    PW_SCI_IN_LBUMPER, PW_SCI_IN_RBUMPER, PW_SCI_IN_BACK_L, PW_SCI_IN_BACK_R, PW_SCI_IN_BACK_L_UP,
    PW_SCI_IN_BACK_R_UP, PW_SCI_IN_COUNT
};
enum { PW_SCI_MODE_NONE = 0, PW_SCI_MODES = 13 };
const char *pw_sc_source_label(int source);       /* "Right Trackpad" */
const char *pw_sc_mode_label(int mode);           /* "Mouse", "Joystick", ... */
/* The modes that suit a source, in the order the overlay cycles them; returns how many. */
int pw_sc_source_modes(int source, int *modes, int max);
/* The inputs a mode has on a source (PW_SCI_IN ids), and each one's label. */
int pw_sc_mode_inputs(int mode, int source, int *inputs, int max);
const char *pw_sc_input_label(int input, int source);
/* The group a source runs in a preset, or -1. */
int pw_sc_source_group(const PwScConfig *config, int preset, int source);
int pw_sc_group_mode(const PwScConfig *config, int group);
/* Gives source a group of mode (a new one if it shares or has none), with the mode's usual bindings for a new one.
 * PW_SCI_MODE_NONE unbinds it. Returns the group, or -1 when the tables are full. */
int pw_sc_set_source_mode(PwScConfig *config, int preset, int source, int mode);
/* The first Full_Press binding of an input, or kind 0. */
PwSciBinding pw_sc_get_binding(const PwScConfig *config, int group, int input);
/* Makes the input send binding alone on a full press (kind 0 sends nothing). 0, or -1 when the tables are full. */
int pw_sc_set_binding(PwScConfig *config, int group, int input, PwSciBinding binding);
/* What a binding sends, in a few words: "A", "Key Space", "Left click". */
void pw_sc_binding_label(PwSciBinding binding, char *out, size_t size);
/* The bindings the overlay offers: category 0 gamepad, 1 keyboard, 2 mouse. Returns how many (at most max). */
enum { PW_SCI_CHOICE_PAD, PW_SCI_CHOICE_KEY, PW_SCI_CHOICE_MOUSE, PW_SCI_CHOICE_CATEGORIES };
size_t pw_sc_binding_choices(int category, PwSciBinding *out, size_t max);
const char *pw_sc_choice_category_label(int category);
/* A group's numeric settings, by name: "sensitivity" (percent), "output" (0 left, 1 right, 255 automatic),
 * "requires_click", "invert_x", "invert_y". */
int pw_sc_group_setting(const PwScConfig *config, int group, const char *name);
void pw_sc_set_group_setting(PwScConfig *config, int group, const char *name, int value);
/* The configuration as VDF, which pw_sc_config_load reads back to the same layout. Returns the length written, or 0
 * when it does not fit. */
size_t pw_sc_config_write(const PwScConfig *config, char *out, size_t size);
/* A built-in keyboard and mouse layout (WASD on the left stick, the mouse on the right). */
const char *pw_sc_config_keyboard_vdf(void);
#endif
