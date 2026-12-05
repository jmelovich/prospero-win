/* SPDX-License-Identifier: LGPL-2.1-or-later */
#include "pw_sc_input.h"
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#define PI 3.14159265358979323846

/* ── names ─────────────────────────────────────────────────────────────── */

enum { SRC_DIAMOND, SRC_DPAD, SRC_LPAD, SRC_RPAD, SRC_LSTICK, SRC_RSTICK, SRC_LTRIG, SRC_RTRIG, SRC_SWITCH, SRC_GYRO };
static const char *const source_names[PW_SCI_SOURCES] = {
    "button_diamond", "dpad", "left_trackpad", "right_trackpad", "joystick", "right_joystick",
    "left_trigger", "right_trigger", "switch", "gyro",
};

const char *pw_sc_source_name(int source)
{
    return source >= 0 && source < PW_SCI_SOURCES ? source_names[source] : "";
}

int pw_sc_source_from_name(const char *name)
{
    for (int i = 0; i < PW_SCI_SOURCES; i++)
        if (!strcasecmp(name, source_names[i])) return i;
    if (!strcasecmp(name, "left_joystick")) return SRC_LSTICK;
    return -1;
}

enum {
    MODE_NONE, MODE_FOUR_BUTTONS, MODE_DPAD, MODE_JOYSTICK_MOVE, MODE_JOYSTICK_CAMERA, MODE_ABSOLUTE_MOUSE,
    MODE_MOUSE_JOYSTICK, MODE_TRIGGER, MODE_SCROLLWHEEL, MODE_SINGLE_BUTTON, MODE_SWITCHES, MODE_FLICKSTICK,
    MODE_JOYSTICK_MOUSE, MODE_COUNT
};
static const char *const mode_names[MODE_COUNT] = {
    "", "four_buttons", "dpad", "joystick_move", "joystick_camera", "absolute_mouse",
    "mouse_joystick", "trigger", "scrollwheel", "single_button", "switches", "flickstick", "joystick_mouse",
};

enum {
    IN_A, IN_B, IN_X, IN_Y, IN_NORTH, IN_SOUTH, IN_EAST, IN_WEST, IN_CLICK, IN_CW, IN_CCW,
    IN_ESCAPE, IN_MENU, IN_LBUMPER, IN_RBUMPER, IN_BACK_L, IN_BACK_R, IN_BACK_L_UP, IN_BACK_R_UP, IN_COUNT
};
static const char *const input_names[IN_COUNT] = {
    "button_A", "button_B", "button_X", "button_Y", "dpad_north", "dpad_south", "dpad_east", "dpad_west",
    "click", "scroll_clockwise", "scroll_counterclockwise", "button_escape", "button_menu", "left_bumper",
    "right_bumper", "button_back_left", "button_back_right", "button_back_left_upper", "button_back_right_upper",
};

_Static_assert((int)IN_COUNT == (int)PW_SCI_IN_COUNT && (int)IN_BACK_R_UP == (int)PW_SCI_IN_BACK_R_UP,
               "input numbering");

enum { ACT_FULL, ACT_START, ACT_RELEASE, ACT_LONG, ACT_DOUBLE, ACT_SOFT, ACT_COUNT };
static const char *const activator_names[ACT_COUNT] = {
    "Full_Press", "Start_Press", "Release_Press", "Long_Press", "Double_Press", "Soft_Press",
};

enum { BIND_NONE, BIND_PAD, BIND_KEY, BIND_MOUSE, BIND_WHEEL, BIND_PRESET, BIND_HOLD_LAYER, BIND_ADD_LAYER,
       BIND_REMOVE_LAYER, BIND_MODE_SHIFT };

/* xinput_button names, and the DualSense bit each is in the game's controller. */
static const struct { const char *name; uint32_t bit; } pad_buttons[] = {
    {"A", 0x4000}, {"B", 0x2000}, {"X", 0x8000}, {"Y", 0x1000}, {"SHOULDER_LEFT", 0x0400},
    {"SHOULDER_RIGHT", 0x0800}, {"TRIGGER_LEFT", 0x0100}, {"TRIGGER_RIGHT", 0x0200}, {"JOYSTICK_LEFT", 0x0002},
    {"JOYSTICK_RIGHT", 0x0004}, {"DPAD_UP", 0x0010}, {"DPAD_DOWN", 0x0040}, {"DPAD_LEFT", 0x0080},
    {"DPAD_RIGHT", 0x0020}, {"START", 0x0008}, {"SELECT", 0x0001},
};
enum { PAD_TRIGGER_LEFT = 6, PAD_TRIGGER_RIGHT = 7 };

/* key_press names (Steam's) and Windows virtual keys. Letters and digits are handled apart. */
static const struct { const char *name; uint8_t vk; } keys[] = {
    {"SPACE", 0x20}, {"RETURN", 0x0d}, {"ENTER", 0x0d}, {"ESCAPE", 0x1b}, {"TAB", 0x09}, {"BACKSPACE", 0x08},
    {"LEFT_SHIFT", 0xa0}, {"RIGHT_SHIFT", 0xa1}, {"LEFT_CONTROL", 0xa2}, {"RIGHT_CONTROL", 0xa3},
    {"LEFT_ALT", 0xa4}, {"RIGHT_ALT", 0xa5}, {"UP_ARROW", 0x26}, {"DOWN_ARROW", 0x28}, {"LEFT_ARROW", 0x25},
    {"RIGHT_ARROW", 0x27}, {"PAGE_UP", 0x21}, {"PAGE_DOWN", 0x22}, {"HOME", 0x24}, {"END", 0x23},
    {"INSERT", 0x2d}, {"DELETE", 0x2e}, {"CAPSLOCK", 0x14}, {"PERIOD", 0xbe}, {"COMMA", 0xbc},
    {"SEMICOLON", 0xba}, {"SINGLE_QUOTE", 0xde}, {"FORWARD_SLASH", 0xbf}, {"BACKSLASH", 0xdc}, {"DASH", 0xbd},
    {"EQUALS", 0xbb}, {"LEFT_BRACKET", 0xdb}, {"RIGHT_BRACKET", 0xdd}, {"BACK_TICK", 0xc0},
    {"KEYPAD_PLUS", 0x6b}, {"KEYPAD_DASH", 0x6d}, {"KEYPAD_ENTER", 0x0d}, {"KEYPAD_PERIOD", 0x6e},
    {"KEYPAD_FORWARD_SLASH", 0x6f}, {"KEYPAD_ASTERISK", 0x6a}, {"PRINTSCREEN", 0x2c}, {"PAUSE", 0x13},
    {"SCROLL_LOCK", 0x91}, {"NUM_LOCK", 0x90}, {"LEFT_WINDOWS", 0x5b},
};

static int key_from_name(const char *name)
{
    size_t n = strlen(name);
    if (n == 1 && name[0] >= 'A' && name[0] <= 'Z') return name[0];
    if (n == 1 && name[0] >= 'a' && name[0] <= 'z') return name[0] - 32;
    if (n == 1 && name[0] >= '0' && name[0] <= '9') return name[0];
    if ((name[0] == 'F' || name[0] == 'f') && n <= 3) {
        int f = atoi(name + 1);
        if (f >= 1 && f <= 24) return 0x70 + f - 1;
    }
    if (!strncasecmp(name, "KEYPAD_", 7) && n == 8 && name[7] >= '0' && name[7] <= '9') return 0x60 + name[7] - '0';
    for (size_t i = 0; i < sizeof(keys) / sizeof(keys[0]); i++)
        if (!strcasecmp(name, keys[i].name)) return keys[i].vk;
    return -1;
}

static int index_of(const char *const *names, int count, const char *name)
{
    for (int i = 0; i < count; i++)
        if (names[i][0] && !strcasecmp(names[i], name)) return i;
    return -1;
}

/* ── loading ───────────────────────────────────────────────────────────── */

typedef struct Loader {
    PwScConfig *config;
    char *error;
    size_t error_size;
} Loader;

static int fail(Loader *l, const char *what)
{
    if (l->error && l->error_size) snprintf(l->error, l->error_size, "%s", what);
    return -1;
}

/* One "binding" line into config->binding. Unknown bindings become BIND_NONE so the count stays honest. */
static void parse_binding(PwScConfig *c, const char *text, PwSciBinding *b)
{
    char word[32] = "", a1[48] = "", a2[48] = "", head[128];
    memset(b, 0, sizeof(*b));
    /* Steam writes "<binding>, <label>, <icon>": the binding is what comes before the first comma */
    snprintf(head, sizeof(head), "%s", text);
    head[strcspn(head, ",")] = 0;
    if (sscanf(head, "%31s %47s %47s", word, a1, a2) < 2) return;
    if (!strcasecmp(word, "xinput_button")) {
        for (size_t i = 0; i < sizeof(pad_buttons) / sizeof(pad_buttons[0]); i++)
            if (!strcasecmp(a1, pad_buttons[i].name)) { b->kind = BIND_PAD; b->code = (uint16_t)i; }
    } else if (!strcasecmp(word, "key_press")) {
        int vk = key_from_name(a1);
        if (vk > 0) { b->kind = BIND_KEY; b->code = (uint16_t)vk; }
    } else if (!strcasecmp(word, "mouse_button")) {
        static const char *const m[] = {"LEFT", "RIGHT", "MIDDLE", "BACK", "FORWARD"};
        for (int i = 0; i < 5; i++)
            if (!strcasecmp(a1, m[i])) { b->kind = BIND_MOUSE; b->code = (uint16_t)i; }
    } else if (!strcasecmp(word, "mouse_wheel")) {
        if (!strcasecmp(a1, "SCROLL_UP")) { b->kind = BIND_WHEEL; b->code = 1; }
        if (!strcasecmp(a1, "SCROLL_DOWN")) { b->kind = BIND_WHEEL; b->code = 0; }
    } else if (!strcasecmp(word, "controller_action")) {
        int n = atoi(a2);
        if (!strcasecmp(a1, "CHANGE_PRESET")) b->kind = BIND_PRESET;
        else if (!strcasecmp(a1, "hold_layer")) b->kind = BIND_HOLD_LAYER;
        else if (!strcasecmp(a1, "add_layer")) b->kind = BIND_ADD_LAYER;
        else if (!strcasecmp(a1, "remove_layer")) b->kind = BIND_REMOVE_LAYER;
        b->code = (uint16_t)(n < 0 ? 0 : n);   /* a preset id, resolved at use */
    } else if (!strcasecmp(word, "mode_shift")) {
        int source = pw_sc_source_from_name(a1);
        if (source >= 0) { b->kind = BIND_MODE_SHIFT; b->code = (uint16_t)source; b->arg = (uint16_t)atoi(a2); }
    }
    (void)c;
}

static int load_group(Loader *l, const PwVdf *g)
{
    PwScConfig *c = l->config;
    if (c->groups >= PW_SCI_MAX_GROUPS) return fail(l, "too many groups");
    PwSciGroup *group = &c->group[c->groups];
    memset(group, 0, sizeof(*group));
    group->vdf_id = atoi(pw_vdf_get(g, "id", "-1"));
    const char *mode_name = pw_vdf_get(g, "mode", "");
    int mode = index_of(mode_names, MODE_COUNT, mode_name);
    /* modes this engine runs as a close one */
    if (mode < 0 && (!strcasecmp(mode_name, "gyro_to_mouse") || !strcasecmp(mode_name, "mouse_region")))
        mode = MODE_ABSOLUTE_MOUSE;
    if (mode < 0 && !strcasecmp(mode_name, "gyro_to_joystick")) mode = MODE_MOUSE_JOYSTICK;
    group->mode = (uint8_t)(mode < 0 ? MODE_NONE : mode);
    group->sensitivity = 100;
    group->output = 0xff;               /* per source, below */
    group->requires_click = 0xff;
    group->deadzone = 3000;
    const PwVdf *settings = pw_vdf_find(g, "settings");
    if (settings) {
        group->sensitivity = (uint16_t)atoi(pw_vdf_get(settings, "sensitivity", "100"));
        const char *out = pw_vdf_get(settings, "output_joystick", pw_vdf_get(settings, "output_trigger", NULL));
        if (out) group->output = (uint8_t)atoi(out);
        const char *rc = pw_vdf_get(settings, "requires_click", NULL);
        if (rc) group->requires_click = (uint8_t)atoi(rc);
        group->invert_x = (uint8_t)atoi(pw_vdf_get(settings, "invert_x", "0"));
        group->invert_y = (uint8_t)atoi(pw_vdf_get(settings, "invert_y", "0"));
        const char *dz = pw_vdf_get(settings, "deadzone_inner_radius", NULL);
        if (dz) group->deadzone = (uint16_t)(atoi(dz) * 32767 / 32767);
    }
    const PwVdf *inputs = pw_vdf_find(g, "inputs");
    for (const PwVdf *in = inputs ? inputs->child : NULL; in; in = in->next) {
        int id = index_of(input_names, IN_COUNT, in->key);
        if (id < 0 || group->inputs >= PW_SCI_INPUTS_PER_GROUP) continue;
        PwSciInput *input = &group->input[group->inputs++];
        memset(input, 0, sizeof(*input));
        input->id = (uint8_t)id;
        const PwVdf *acts = pw_vdf_find(in, "activators");
        for (const PwVdf *a = acts ? acts->child : NULL; a; a = a->next) {
            int type = index_of(activator_names, ACT_COUNT, a->key);
            if (type < 0 || input->activators >= PW_SCI_ACTIVATORS) continue;
            PwSciActivator *act = &input->activator[input->activators++];
            act->type = (uint8_t)type;
            act->first = c->bindings;
            act->long_ms = (uint16_t)atoi(pw_vdf_get(pw_vdf_find(a, "settings"), "long_press_time", "300"));
            const PwVdf *binds = pw_vdf_find(a, "bindings");
            for (const PwVdf *b = binds ? binds->child : NULL; b; b = b->next) {
                if (!b->value || strcasecmp(b->key, "binding")) continue;
                if (c->bindings >= PW_SCI_MAX_BINDINGS) return fail(l, "too many bindings");
                parse_binding(c, b->value, &c->binding[c->bindings++]);
            }
            act->count = (uint16_t)(c->bindings - act->first);
        }
    }
    c->groups++;
    return 0;
}

static int group_index(const PwScConfig *c, int vdf_id)
{
    for (int i = 0; i < c->groups; i++)
        if (c->group[i].vdf_id == vdf_id) return i;
    return -1;
}

static int load_preset(Loader *l, const PwVdf *p, int layer)
{
    PwScConfig *c = l->config;
    if (c->presets >= PW_SCI_MAX_PRESETS) return fail(l, "too many presets");
    PwSciPreset *preset = &c->preset[c->presets];
    for (int s = 0; s < PW_SCI_SOURCES; s++) preset->group[s] = preset->shift[s] = -1;
    snprintf(preset->name, sizeof(preset->name), "%s", pw_vdf_get(p, "name", "Default"));
    const PwVdf *gsb = pw_vdf_find(p, "group_source_bindings");
    for (const PwVdf *e = gsb ? gsb->child : NULL; e; e = e->next) {
        char source[32] = "", state[16] = "", extra[16] = "";
        if (!e->value || sscanf(e->value, "%31s %15s %15s", source, state, extra) < 2) continue;
        int s = pw_sc_source_from_name(source), g = group_index(c, atoi(e->key));
        if (s < 0 || g < 0 || strcasecmp(state, "active")) continue;
        if (!strcasecmp(extra, "modeshift")) preset->shift[s] = (int16_t)g;
        else preset->group[s] = (int16_t)g;
    }
    c->is_layer[c->presets] = (uint8_t)layer;
    c->presets++;
    return 0;
}

int pw_sc_config_load(PwScConfig *c, const char *text, size_t length, char *error, size_t error_size)
{
    static char arena[1 << 20];
    PwVdfDoc doc;
    Loader l = {c, error, error_size};
    memset(c, 0, sizeof(*c));
    if (pw_vdf_parse(&doc, text, length, arena, sizeof(arena)) != 0) return fail(&l, "not valid VDF");
    const PwVdf *root = pw_vdf_find(doc.root, "controller_mappings");
    if (!root || root->value) return fail(&l, "no controller_mappings block");
    snprintf(c->title, sizeof(c->title), "%s", pw_vdf_get(root, "title", ""));
    for (const PwVdf *n = root->child; n; n = n->next)
        if (!strcasecmp(n->key, "group") && !n->value && load_group(&l, n) != 0) return -1;
    /* Presets: action sets first (in order), then layers. A preset's name says which, through "actions" and
     * "action_layers"; with neither, every preset is an action set. */
    const PwVdf *layers = pw_vdf_find(root, "action_layers");
    for (int pass = 0; pass < 2; pass++)
        for (const PwVdf *n = root->child; n; n = n->next) {
            if (strcasecmp(n->key, "preset") || n->value) continue;
            const char *name = pw_vdf_get(n, "name", "");
            int layer = layers && pw_vdf_find(layers, name) != NULL;
            if (layer == pass && load_preset(&l, n, layer) != 0) return -1;
        }
    if (!c->presets) return fail(&l, "no preset");
    return 0;
}

const char *pw_sc_config_default_vdf(void)
{
    return
        "\"controller_mappings\"\n{\n\"version\" \"3\"\n\"title\" \"Gamepad with Mouse Trackpad\"\n"
        "\"controller_type\" \"controller_neptune\"\n"
        "\"group\" { \"id\" \"0\" \"mode\" \"four_buttons\" \"inputs\" {\n"
        "  \"button_A\" { \"activators\" { \"Full_Press\" { \"bindings\" { \"binding\" \"xinput_button A\" } } } }\n"
        "  \"button_B\" { \"activators\" { \"Full_Press\" { \"bindings\" { \"binding\" \"xinput_button B\" } } } }\n"
        "  \"button_X\" { \"activators\" { \"Full_Press\" { \"bindings\" { \"binding\" \"xinput_button X\" } } } }\n"
        "  \"button_Y\" { \"activators\" { \"Full_Press\" { \"bindings\" { \"binding\" \"xinput_button Y\" } } } } } }\n"
        "\"group\" { \"id\" \"1\" \"mode\" \"dpad\" \"inputs\" {\n"
        "  \"dpad_north\" { \"activators\" { \"Full_Press\" { \"bindings\" { \"binding\" \"xinput_button DPAD_UP\" } } } }\n"
        "  \"dpad_south\" { \"activators\" { \"Full_Press\" { \"bindings\" { \"binding\" \"xinput_button DPAD_DOWN\" } } } }\n"
        "  \"dpad_east\" { \"activators\" { \"Full_Press\" { \"bindings\" { \"binding\" \"xinput_button DPAD_RIGHT\" } } } }\n"
        "  \"dpad_west\" { \"activators\" { \"Full_Press\" { \"bindings\" { \"binding\" \"xinput_button DPAD_LEFT\" } } } } } }\n"
        "\"group\" { \"id\" \"2\" \"mode\" \"joystick_move\" \"inputs\" {\n"
        "  \"click\" { \"activators\" { \"Full_Press\" { \"bindings\" { \"binding\" \"xinput_button JOYSTICK_LEFT\" } } } } }\n"
        "  \"settings\" { \"output_joystick\" \"0\" } }\n"
        "\"group\" { \"id\" \"3\" \"mode\" \"joystick_move\" \"inputs\" {\n"
        "  \"click\" { \"activators\" { \"Full_Press\" { \"bindings\" { \"binding\" \"xinput_button JOYSTICK_RIGHT\" } } } } }\n"
        "  \"settings\" { \"output_joystick\" \"1\" } }\n"
        "\"group\" { \"id\" \"4\" \"mode\" \"trigger\" \"settings\" { \"output_trigger\" \"0\" } }\n"
        "\"group\" { \"id\" \"5\" \"mode\" \"trigger\" \"settings\" { \"output_trigger\" \"1\" } }\n"
        "\"group\" { \"id\" \"6\" \"mode\" \"switches\" \"inputs\" {\n"
        "  \"button_escape\" { \"activators\" { \"Full_Press\" { \"bindings\" { \"binding\" \"xinput_button START\" } } } }\n"
        "  \"button_menu\" { \"activators\" { \"Full_Press\" { \"bindings\" { \"binding\" \"xinput_button SELECT\" } } } }\n"
        "  \"left_bumper\" { \"activators\" { \"Full_Press\" { \"bindings\" { \"binding\" \"xinput_button SHOULDER_LEFT\" } } } }\n"
        "  \"right_bumper\" { \"activators\" { \"Full_Press\" { \"bindings\" { \"binding\" \"xinput_button SHOULDER_RIGHT\" } } } } } }\n"
        "\"group\" { \"id\" \"7\" \"mode\" \"absolute_mouse\" \"inputs\" {\n"
        "  \"click\" { \"activators\" { \"Full_Press\" { \"bindings\" { \"binding\" \"mouse_button LEFT\" } } } } } }\n"
        "\"group\" { \"id\" \"8\" \"mode\" \"dpad\" \"inputs\" {\n"
        "  \"dpad_north\" { \"activators\" { \"Full_Press\" { \"bindings\" { \"binding\" \"xinput_button DPAD_UP\" } } } }\n"
        "  \"dpad_south\" { \"activators\" { \"Full_Press\" { \"bindings\" { \"binding\" \"xinput_button DPAD_DOWN\" } } } }\n"
        "  \"dpad_east\" { \"activators\" { \"Full_Press\" { \"bindings\" { \"binding\" \"xinput_button DPAD_RIGHT\" } } } }\n"
        "  \"dpad_west\" { \"activators\" { \"Full_Press\" { \"bindings\" { \"binding\" \"xinput_button DPAD_LEFT\" } } } } }\n"
        "  \"settings\" { \"requires_click\" \"1\" } }\n"
        "\"preset\" { \"id\" \"0\" \"name\" \"Default\" \"group_source_bindings\" {\n"
        "  \"0\" \"button_diamond active\" \"1\" \"dpad active\" \"2\" \"joystick active\" \"3\" \"right_joystick active\"\n"
        "  \"4\" \"left_trigger active\" \"5\" \"right_trigger active\" \"6\" \"switch active\"\n"
        "  \"7\" \"right_trackpad active\" \"8\" \"left_trackpad active\" } }\n"
        "}\n";
}

/* ── evaluation ────────────────────────────────────────────────────────── */

void pw_sc_input_init(PwScInput *in)
{
    memset(in, 0, sizeof(*in));
    for (int s = 0; s < PW_SCI_SOURCES; s++) in->active_group[s] = in->shift_group[s] = -1;
}

typedef struct Out {
    PwInputMapEvent *events;
    size_t count, max;
} Out;

static void emit(Out *o, uint32_t type, uint32_t code, int32_t x, int32_t y, uint32_t down)
{
    if (o->count < o->max) o->events[o->count] = (PwInputMapEvent){type, code, x, y, down};
    o->count++;
}

static int resolve_preset(const PwScConfig *c, int id)
{
    /* Steam numbers presets from 1 in its actions; the VDF preset blocks from 0. */
    if (id >= 1 && id <= c->presets) return id - 1;
    return -1;
}

static void apply(PwScInput *in, const PwScConfig *c, const PwSciBinding *b, int down, Out *o)
{
    switch (b->kind) {
    case BIND_PAD:
        if (down) in->pad_holders[b->code]++;
        else if (in->pad_holders[b->code]) in->pad_holders[b->code]--;
        break;
    case BIND_KEY:
        if (down && in->key_holders[b->code]++ == 0) emit(o, PW_INPUT_MAP_KEY, b->code, 0, 0, 1);
        if (!down && in->key_holders[b->code] && --in->key_holders[b->code] == 0)
            emit(o, PW_INPUT_MAP_KEY, b->code, 0, 0, 0);
        break;
    case BIND_MOUSE:
        if (down && in->mouse_holders[b->code]++ == 0) emit(o, PW_INPUT_MAP_MOUSE_BUTTON, b->code, 0, 0, 1);
        if (!down && in->mouse_holders[b->code] && --in->mouse_holders[b->code] == 0)
            emit(o, PW_INPUT_MAP_MOUSE_BUTTON, b->code, 0, 0, 0);
        break;
    case BIND_WHEEL:
        if (down) emit(o, PW_INPUT_MAP_MOUSE_WHEEL, 0, b->code ? 1 : -1, 0, 0);
        break;
    case BIND_PRESET: {
        int p = resolve_preset(c, b->code);
        if (down && p >= 0 && !c->is_layer[p]) { in->preset = p; in->layers = 0; }
        break;
    }
    case BIND_HOLD_LAYER: {
        int p = resolve_preset(c, b->code);
        if (p >= 0) {
            if (down) in->layer_hold |= (int64_t)1 << p;
            else in->layer_hold &= ~((int64_t)1 << p);
        }
        break;
    }
    case BIND_ADD_LAYER:
    case BIND_REMOVE_LAYER: {
        int p = resolve_preset(c, b->code);
        if (down && p >= 0) {
            if (b->kind == BIND_ADD_LAYER) in->layers |= 1u << p;
            else in->layers &= ~(1u << p);
        }
        break;
    }
    case BIND_MODE_SHIFT: {
        int g = group_index(c, b->arg);
        if (down && g >= 0) { in->shifts |= 1u << b->code; in->shift_group[b->code] = (int16_t)g; }
        if (!down) in->shifts &= ~(1u << b->code);
        break;
    }
    default:
        break;
    }
}

static int group_for(const PwScInput *in, const PwScConfig *c, int source)
{
    if (in->shifts & (1u << source)) return in->shift_group[source];
    for (int p = c->presets - 1; p >= 0; p--) {
        int on = (in->layers & (1u << p)) || (in->layer_hold & ((int64_t)1 << p));
        if (on && c->is_layer[p] && c->preset[p].group[source] >= 0) return c->preset[p].group[source];
    }
    int p = in->preset < c->presets ? in->preset : 0;
    return c->preset[p].group[source];
}

static int bit(const PwScState *s, int b) { return (s->controls >> b) & 1u; }

static uint8_t stick_u8(int32_t v, int flip)
{
    if (flip) v = -v;   /* y up in, y down out; centre stays 128 */
    int u = (v + 32768) >> 8;
    if (u < 0) u = 0;
    if (u > 255) u = 255;
    return (uint8_t)u;
}

/* Direction bits (north south east west) of a 2-D position outside a dead zone, eight ways. */
static uint32_t directions(int32_t x, int32_t y, int32_t deadzone)
{
    uint32_t d = 0;
    if ((int64_t)x * x + (int64_t)y * y <= (int64_t)deadzone * deadzone) return 0;
    double a = atan2((double)y, (double)x) * 180.0 / PI;    /* 0 east, 90 north */
    if (a > 22.5 && a < 157.5) d |= 1u << IN_NORTH;
    if (a < -22.5 && a > -157.5) d |= 1u << IN_SOUTH;
    if (a > -67.5 && a < 67.5) d |= 1u << IN_EAST;
    if (a > 112.5 || a < -112.5) d |= 1u << IN_WEST;
    return d;
}

typedef struct Physical {
    int32_t x, y;        /* sticks, trackpads; y up */
    int touched, click;
    int32_t value;       /* triggers */
    int has_xy;
} Physical;

static Physical physical(const PwScState *s, int source)
{
    Physical p;
    memset(&p, 0, sizeof(p));
    switch (source) {
    case SRC_LPAD: p.x = s->lpad_x; p.y = s->lpad_y; p.touched = s->touch & PW_SCI_TOUCH_LPAD; p.click = bit(s, PW_SCI_LPAD_CLICK); p.has_xy = 1; break;
    case SRC_RPAD: p.x = s->rpad_x; p.y = s->rpad_y; p.touched = s->touch & PW_SCI_TOUCH_RPAD; p.click = bit(s, PW_SCI_RPAD_CLICK); p.has_xy = 1; break;
    case SRC_LSTICK: p.x = s->lx; p.y = s->ly; p.touched = 1; p.click = bit(s, PW_SCI_L3); p.has_xy = 1; break;
    case SRC_RSTICK: p.x = s->rx; p.y = s->ry; p.touched = 1; p.click = bit(s, PW_SCI_R3); p.has_xy = 1; break;
    case SRC_LTRIG: p.value = s->lt < 0 ? 0 : s->lt; p.click = bit(s, PW_SCI_LT) || p.value > 31000; break;
    case SRC_RTRIG: p.value = s->rt < 0 ? 0 : s->rt; p.click = bit(s, PW_SCI_RT) || p.value > 31000; break;
    default: break;
    }
    return p;
}

/* Runs one source's group: the inputs it presses, and its analog output into pad and the pointer. */
static uint32_t run_group(PwScInput *in, const PwSciGroup *g, int source, const PwScState *s, uint32_t tick_us,
                          PwScPad *pad, uint8_t *pad_analog)
{
    uint32_t on = 0;
    Physical p = physical(s, source), prev = physical(&in->previous, source);
    int is_pad = source == SRC_LPAD || source == SRC_RPAD;
    int requires_click = g->requires_click == 0xff ? is_pad : g->requires_click;
    double sens = g->sensitivity / 100.0;
    switch (g->mode) {
    case MODE_FOUR_BUTTONS:
        if (source == SRC_DIAMOND) {
            if (bit(s, PW_SCI_A)) on |= 1u << IN_A;
            if (bit(s, PW_SCI_B)) on |= 1u << IN_B;
            if (bit(s, PW_SCI_X)) on |= 1u << IN_X;
            if (bit(s, PW_SCI_Y)) on |= 1u << IN_Y;
        } else if (source == SRC_DPAD) {
            if (bit(s, PW_SCI_DDOWN)) on |= 1u << IN_A;
            if (bit(s, PW_SCI_DRIGHT)) on |= 1u << IN_B;
            if (bit(s, PW_SCI_DLEFT)) on |= 1u << IN_X;
            if (bit(s, PW_SCI_DUP)) on |= 1u << IN_Y;
        } else if (p.has_xy && p.touched && (!requires_click || p.click)) {
            uint32_t d = directions(p.x, p.y, 8000);
            if (d & (1u << IN_SOUTH)) on |= 1u << IN_A;
            if (d & (1u << IN_EAST)) on |= 1u << IN_B;
            if (d & (1u << IN_WEST)) on |= 1u << IN_X;
            if (d & (1u << IN_NORTH)) on |= 1u << IN_Y;
        }
        break;
    case MODE_DPAD:
        if (source == SRC_DPAD) {
            if (bit(s, PW_SCI_DUP)) on |= 1u << IN_NORTH;
            if (bit(s, PW_SCI_DDOWN)) on |= 1u << IN_SOUTH;
            if (bit(s, PW_SCI_DRIGHT)) on |= 1u << IN_EAST;
            if (bit(s, PW_SCI_DLEFT)) on |= 1u << IN_WEST;
        } else if (p.has_xy && p.touched && (!requires_click || p.click)) {
            on |= directions(p.x, p.y, is_pad ? 6000 : (int32_t)(g->deadzone > 6000 ? g->deadzone : 9000));
        }
        if (p.click && !requires_click) on |= 1u << IN_CLICK;
        break;
    case MODE_JOYSTICK_MOVE: {
        int right = g->output == 0xff ? source == SRC_RSTICK || source == SRC_RPAD : g->output == 1;
        if (p.has_xy && p.touched) {
            int32_t x = g->invert_x ? -p.x : p.x, y = g->invert_y ? -p.y : p.y;
            if ((int64_t)x * x + (int64_t)y * y < (int64_t)g->deadzone * g->deadzone) x = y = 0;
            if (right) { pad->rx = stick_u8(x, 0); pad->ry = stick_u8(y, 1); pad_analog[1] = 1; }
            else { pad->lx = stick_u8(x, 0); pad->ly = stick_u8(y, 1); pad_analog[0] = 1; }
        }
        if (p.click) on |= 1u << IN_CLICK;
        break;
    }
    case MODE_JOYSTICK_CAMERA:
    case MODE_JOYSTICK_MOUSE:
        if (p.has_xy && p.touched &&
            (int64_t)p.x * p.x + (int64_t)p.y * p.y > (int64_t)g->deadzone * g->deadzone) {
            double speed = 1500.0 * sens * tick_us / 1e6;           /* pixels at full tilt */
            in->pointer_x += (int64_t)(p.x / 32767.0 * speed * 65536);
            in->pointer_y -= (int64_t)(p.y / 32767.0 * speed * 65536);
        }
        if (p.click) on |= 1u << IN_CLICK;
        break;
    case MODE_FLICKSTICK: {
        /* Past the outer edge the camera turns at once to where the stick points (a flick), then follows the stick
         * round; back inside, it stops. Turns go out as mouse motion, sensitivity percent of 10 dots a degree. */
        double r = p.has_xy ? sqrt((double)p.x * p.x + (double)p.y * p.y) / 32767.0 : 0;
        double angle = atan2((double)p.x, (double)p.y) * 180.0 / PI;   /* 0 up, clockwise */
        double dots = 10.0 * sens;
        if (r > 0.85) {
            if (!in->flick_on[source]) in->flick_left[source] += (float)angle;
            else {
                double d = angle - in->flick_angle[source];
                if (d > 180) d -= 360;
                if (d < -180) d += 360;
                in->pointer_x += (int64_t)(d * dots * 65536);
            }
            in->flick_on[source] = 1;
            in->flick_angle[source] = (float)angle;
        } else if (r < 0.7) {
            in->flick_on[source] = 0;
        }
        /* a flick spreads over about 100 ms */
        if (in->flick_left[source] != 0.0f) {
            double step = 180.0 * 10.0 * tick_us / 1e6;
            double turn = fabs(in->flick_left[source]) <= step ? in->flick_left[source] :
                          (in->flick_left[source] > 0 ? step : -step);
            in->flick_left[source] -= (float)turn;
            in->pointer_x += (int64_t)(turn * dots * 65536);
        }
        if (p.click) on |= 1u << IN_CLICK;
        break;
    }
    case MODE_ABSOLUTE_MOUSE:
        if (source == SRC_GYRO) {
            double yaw = (s->gyro[2] - in->gyro_bias[2]) / 16.0, pitch = (s->gyro[0] - in->gyro_bias[0]) / 16.0;
            double k = 12.0 * sens * tick_us / 1e6;                    /* pixels per degree */
            in->pointer_x += (int64_t)(-yaw * k * 65536 * (g->invert_x ? -1 : 1));
            in->pointer_y += (int64_t)(pitch * k * 65536 * (g->invert_y ? -1 : 1));
        } else if (p.has_xy && p.touched && prev.touched && in->have_previous) {
            double k = 1500.0 / 65536.0 * sens;                        /* pixels per unit of travel */
            in->pointer_x += (int64_t)((p.x - prev.x) * k * 65536);
            in->pointer_y -= (int64_t)((p.y - prev.y) * k * 65536);
        }
        if (p.click) on |= 1u << IN_CLICK;
        break;
    case MODE_MOUSE_JOYSTICK: {
        int right = g->output == 0xff ? 1 : g->output == 1;
        double vx = 0, vy = 0;
        if (source == SRC_GYRO) {
            vx = -(s->gyro[2] - in->gyro_bias[2]) / 16.0 / 180.0 * sens;   /* full tilt at 180°/s */
            vy = (s->gyro[0] - in->gyro_bias[0]) / 16.0 / 180.0 * sens;
        } else if (p.has_xy && p.touched && prev.touched && in->have_previous && tick_us) {
            double per_s = 1e6 / tick_us;
            vx = (p.x - prev.x) * per_s / 400000.0 * sens;
            vy = -(p.y - prev.y) * per_s / 400000.0 * sens;
        }
        if (vx || vy) {
            vx = vx > 1 ? 1 : vx < -1 ? -1 : vx;
            vy = vy > 1 ? 1 : vy < -1 ? -1 : vy;
            uint8_t x = (uint8_t)(128 + vx * 127), y = (uint8_t)(128 + vy * 127);
            if (right) { pad->rx = x; pad->ry = y; pad_analog[1] = 1; }
            else { pad->lx = x; pad->ly = y; pad_analog[0] = 1; }
        }
        if (p.click) on |= 1u << IN_CLICK;
        break;
    }
    case MODE_TRIGGER: {
        int out = g->output == 0xff ? (source == SRC_RTRIG) : g->output;
        uint8_t v = (uint8_t)(p.value >= 32767 ? 255 : p.value >> 7);
        if (out == 0) { if (v > pad->l2) pad->l2 = v; }
        else if (out == 1) { if (v > pad->r2) pad->r2 = v; }
        if (p.click) on |= 1u << IN_CLICK;
        break;
    }
    case MODE_SCROLLWHEEL: {
        int w = source == SRC_RPAD;
        if (is_pad && p.touched && prev.touched && in->have_previous) {
            double a = atan2(p.y, p.x), b = atan2(prev.y, prev.x), d = a - b;
            if (d > PI) d -= 2 * PI;
            if (d < -PI) d += 2 * PI;
            in->wheel_angle[w] += (int32_t)(d * 180.0 / PI * 100);
            int32_t step = (int32_t)(3000 / (sens > 0.1 ? sens : 0.1));   /* 30° a notch at 100% */
            if (in->wheel_angle[w] <= -step) { on |= 1u << IN_CW; in->wheel_angle[w] += step; }
            else if (in->wheel_angle[w] >= step) { on |= 1u << IN_CCW; in->wheel_angle[w] -= step; }
        } else {
            in->wheel_angle[w] = 0;
        }
        if (p.click) on |= 1u << IN_CLICK;
        break;
    }
    case MODE_SINGLE_BUTTON:
        if (source == SRC_DIAMOND ? (s->controls & 0xf) != 0 : p.click || (p.has_xy && p.touched && !requires_click && is_pad))
            on |= 1u << IN_CLICK;
        break;
    case MODE_SWITCHES:
        if (bit(s, PW_SCI_MENU)) on |= 1u << IN_ESCAPE;
        if (bit(s, PW_SCI_VIEW)) on |= 1u << IN_MENU;
        if (bit(s, PW_SCI_LB)) on |= 1u << IN_LBUMPER;
        if (bit(s, PW_SCI_RB)) on |= 1u << IN_RBUMPER;
        if (bit(s, PW_SCI_L4)) on |= 1u << IN_BACK_L;
        if (bit(s, PW_SCI_R4)) on |= 1u << IN_BACK_R;
        if (bit(s, PW_SCI_L5)) on |= 1u << IN_BACK_L_UP;
        if (bit(s, PW_SCI_R5)) on |= 1u << IN_BACK_R_UP;
        break;
    default:
        break;
    }
    return on;
}

/* The gyro's rest: while it reads nearly still for a second, its bias follows slowly. */
static void gyro_bias(PwScInput *in, const PwScState *s, uint32_t tick_us)
{
    int still = 1;
    for (int i = 0; i < 3; i++)
        if (fabsf(s->gyro[i] - in->gyro_bias[i]) > 3.0f * 16.0f) still = 0;
    in->gyro_still_us = still ? in->gyro_still_us + tick_us : 0;
    if (in->gyro_still_us > 1000000)
        for (int i = 0; i < 3; i++) in->gyro_bias[i] += (s->gyro[i] - in->gyro_bias[i]) * 0.02f;
}

size_t pw_sc_input_tick(PwScInput *in, const PwScConfig *c, const PwScState *s, uint32_t tick_us, PwScPad *pad,
                        PwInputMapEvent *events, size_t max)
{
    Out o = {events, 0, max};
    uint32_t on_inputs[PW_SCI_MAX_GROUPS], soft[PW_SCI_MAX_GROUPS];
    uint8_t pad_analog[2] = {0, 0};
    memset(on_inputs, 0, sizeof(on_inputs));
    memset(soft, 0, sizeof(soft));
    memset(pad, 0, sizeof(*pad));
    pad->lx = pad->ly = pad->rx = pad->ry = 128;
    in->now_us += tick_us;
    gyro_bias(in, s, tick_us);

    for (int source = 0; source < PW_SCI_SOURCES; source++) {
        int g = group_for(in, c, source);
        in->active_group[source] = (int16_t)g;
        if (g >= 0 && g < c->groups) {
            on_inputs[g] |= run_group(in, &c->group[g], source, s, tick_us, pad, pad_analog);
            /* a soft pull: a trigger past about a third of its travel; any other input is soft when it is on */
            if (c->group[g].mode == MODE_TRIGGER) {
                if (physical(s, source).value > 11000) soft[g] |= 1u << IN_CLICK;
            } else {
                soft[g] |= on_inputs[g];
            }
        }
    }

    /* Activators: a transition presses or lets go of its bindings. */
    for (int g = 0; g < c->groups; g++) {
        const PwSciGroup *group = &c->group[g];
        for (int i = 0; i < group->inputs; i++) {
            const PwSciInput *input = &group->input[i];
            int held = (on_inputs[g] >> input->id) & 1, was = (in->held_inputs[g] >> input->id) & 1;
            if (held && !was) {
                int quick = in->now_us - in->release_us[g][i] < 250000;
                in->taps[g][i] = quick ? (uint8_t)(in->taps[g][i] + 1) : 1;
                in->press_us[g][i] = in->now_us;
                in->long_fired[g][i] = 0;
            }
            if (!held && was) in->release_us[g][i] = in->now_us;
            int has_long = 0, has_double = 0;
            for (int a = 0; a < input->activators; a++) {
                has_long |= input->activator[a].type == ACT_LONG;
                has_double |= input->activator[a].type == ACT_DOUBLE;
            }
            for (int a = 0; a < input->activators; a++) {
                const PwSciActivator *act = &input->activator[a];
                int slot = i * PW_SCI_ACTIVATORS + a, active = 0;
                int64_t held_for = in->now_us - in->press_us[g][i];
                switch (act->type) {
                case ACT_FULL:
                    if (!has_long && !has_double) active = held;
                    else if (!held && was && !in->long_fired[g][i] && in->taps[g][i] < 2)
                        in->pulse_until[g][slot] = in->now_us + 50000;   /* a tap, once the others can't be */
                    break;
                case ACT_START:
                    if (held && !was) in->pulse_until[g][slot] = in->now_us + 50000;
                    break;
                case ACT_RELEASE:
                    if (!held && was) in->pulse_until[g][slot] = in->now_us + 50000;
                    break;
                case ACT_LONG:
                    active = held && held_for >= (int64_t)act->long_ms * 1000;
                    if (active) in->long_fired[g][i] = 1;
                    break;
                case ACT_DOUBLE:
                    active = held && in->taps[g][i] >= 2;
                    break;
                case ACT_SOFT:
                    active = (soft[g] >> input->id) & 1;
                    break;
                }
                if (in->pulse_until[g][slot] > in->now_us) active = 1;
                const uint64_t mask = (uint64_t)1 << slot;
                const int was_active = (in->activator_on[g] & mask) != 0;
                if (active != was_active) {
                    for (int b = 0; b < act->count; b++) apply(in, c, &c->binding[act->first + b], active, &o);
                    if (active) in->activator_on[g] |= mask; else in->activator_on[g] &= ~mask;
                }
            }
        }
        in->held_inputs[g] = on_inputs[g];
    }

    for (size_t i = 0; i < sizeof(pad_buttons) / sizeof(pad_buttons[0]); i++)
        if (in->pad_holders[i]) pad->buttons |= pad_buttons[i].bit;
    if (in->pad_holders[PAD_TRIGGER_LEFT]) pad->l2 = 255;
    if (in->pad_holders[PAD_TRIGGER_RIGHT]) pad->r2 = 255;
    if (pad->l2 > 16) pad->buttons |= 0x0100;
    if (pad->r2 > 16) pad->buttons |= 0x0200;

    /* Whole pixels, towards zero. */
    int64_t dx = in->pointer_x / 65536, dy = in->pointer_y / 65536;
    if (dx || dy) {
        in->pointer_x -= dx * 65536;
        in->pointer_y -= dy * 65536;
        emit(&o, PW_INPUT_MAP_MOUSE_MOVE, 0, (int32_t)dx, (int32_t)dy, 0);
    }
    in->previous = *s;
    in->have_previous = 1;
    return o.count < max ? o.count : max;
}

size_t pw_sc_input_release(PwScInput *in, PwInputMapEvent *events, size_t max)
{
    Out o = {events, 0, max};
    for (int k = 0; k < 256; k++)
        if (in->key_holders[k]) emit(&o, PW_INPUT_MAP_KEY, (uint32_t)k, 0, 0, 0);
    for (int m = 0; m < 5; m++)
        if (in->mouse_holders[m]) emit(&o, PW_INPUT_MAP_MOUSE_BUTTON, (uint32_t)m, 0, 0, 0);
    int preset = in->preset;
    pw_sc_input_init(in);
    in->preset = preset;
    return o.count < max ? o.count : max;
}

/* ── editing and writing ───────────────────────────────────────────────── */

static const char *const source_labels[PW_SCI_SOURCES] = {
    "Buttons", "D-pad", "Left Trackpad", "Right Trackpad", "Left Joystick", "Right Joystick",
    "Left Trigger", "Right Trigger", "Bumpers, Menu and Grips", "Gyro",
};
static const char *const mode_labels[MODE_COUNT] = {
    "None", "Buttons", "Directional Pad", "Joystick", "Joystick Camera", "Mouse", "Mouse-like Joystick",
    "Trigger", "Scroll Wheel", "Single Button", "Switches", "Flick Stick", "Joystick Mouse",
};

const char *pw_sc_source_label(int source)
{
    return source >= 0 && source < PW_SCI_SOURCES ? source_labels[source] : "";
}

const char *pw_sc_mode_label(int mode)
{
    return mode >= 0 && mode < MODE_COUNT ? mode_labels[mode] : "";
}

int pw_sc_source_modes(int source, int *modes, int max)
{
    static const int diamond[] = {MODE_FOUR_BUTTONS, MODE_NONE};
    static const int dpad[] = {MODE_DPAD, MODE_FOUR_BUTTONS, MODE_NONE};
    static const int pad[] = {MODE_ABSOLUTE_MOUSE, MODE_DPAD, MODE_JOYSTICK_MOVE, MODE_MOUSE_JOYSTICK, MODE_SCROLLWHEEL,
                              MODE_FOUR_BUTTONS, MODE_SINGLE_BUTTON, MODE_NONE};
    static const int stick[] = {MODE_JOYSTICK_MOVE, MODE_JOYSTICK_CAMERA, MODE_JOYSTICK_MOUSE, MODE_FLICKSTICK,
                                MODE_DPAD, MODE_NONE};
    static const int trigger[] = {MODE_TRIGGER, MODE_SINGLE_BUTTON, MODE_NONE};
    static const int switches[] = {MODE_SWITCHES};
    static const int gyro[] = {MODE_NONE, MODE_ABSOLUTE_MOUSE, MODE_MOUSE_JOYSTICK};
    const int *list;
    int n;
#define PICK(a) (list = a, n = (int)(sizeof(a) / sizeof(a[0])))
    switch (source) {
    case SRC_DIAMOND: PICK(diamond); break;
    case SRC_DPAD: PICK(dpad); break;
    case SRC_LPAD: case SRC_RPAD: PICK(pad); break;
    case SRC_LSTICK: case SRC_RSTICK: PICK(stick); break;
    case SRC_LTRIG: case SRC_RTRIG: PICK(trigger); break;
    case SRC_SWITCH: PICK(switches); break;
    case SRC_GYRO: PICK(gyro); break;
    default: return 0;
    }
#undef PICK
    if (n > max) n = max;
    memcpy(modes, list, (size_t)n * sizeof(int));
    return n;
}

int pw_sc_mode_inputs(int mode, int source, int *inputs, int max)
{
    int n = 0;
#define ADD(i) do { if (n < max) inputs[n++] = (i); } while (0)
    switch (mode) {
    case MODE_FOUR_BUTTONS: ADD(IN_A); ADD(IN_B); ADD(IN_X); ADD(IN_Y); break;
    case MODE_DPAD:
        ADD(IN_NORTH); ADD(IN_SOUTH); ADD(IN_WEST); ADD(IN_EAST);
        if (source != SRC_DPAD) ADD(IN_CLICK);
        break;
    case MODE_SCROLLWHEEL: ADD(IN_CW); ADD(IN_CCW); ADD(IN_CLICK); break;
    case MODE_SWITCHES:
        ADD(IN_ESCAPE); ADD(IN_MENU); ADD(IN_LBUMPER); ADD(IN_RBUMPER);
        ADD(IN_BACK_L); ADD(IN_BACK_R); ADD(IN_BACK_L_UP); ADD(IN_BACK_R_UP);
        break;
    case MODE_NONE: break;
    default:
        if (source != SRC_GYRO) ADD(IN_CLICK);
        break;
    }
#undef ADD
    return n;
}

const char *pw_sc_input_label(int input, int source)
{
    switch (input) {
    case IN_A: return "A Button";
    case IN_B: return "B Button";
    case IN_X: return "X Button";
    case IN_Y: return "Y Button";
    case IN_NORTH: return "Up";
    case IN_SOUTH: return "Down";
    case IN_EAST: return "Right";
    case IN_WEST: return "Left";
    case IN_CLICK:
        return source == SRC_LTRIG || source == SRC_RTRIG ? "Full Pull" : "Click";
    case IN_CW: return "Scroll Clockwise";
    case IN_CCW: return "Scroll Counter-clockwise";
    case IN_ESCAPE: return "Menu Button";
    case IN_MENU: return "View Button";
    case IN_LBUMPER: return "Left Bumper";
    case IN_RBUMPER: return "Right Bumper";
    case IN_BACK_L: return "L4 (Left Grip)";
    case IN_BACK_R: return "R4 (Right Grip)";
    case IN_BACK_L_UP: return "L5 (Left Upper Grip)";
    case IN_BACK_R_UP: return "R5 (Right Upper Grip)";
    default: return "";
    }
}

int pw_sc_source_group(const PwScConfig *c, int preset, int source)
{
    if (preset < 0 || preset >= c->presets || source < 0 || source >= PW_SCI_SOURCES) return -1;
    return c->preset[preset].group[source];
}

int pw_sc_group_mode(const PwScConfig *c, int group)
{
    return group >= 0 && group < c->groups ? c->group[group].mode : MODE_NONE;
}

static PwSciInput *find_input(PwSciGroup *g, int input, int add)
{
    for (int i = 0; i < g->inputs; i++)
        if (g->input[i].id == input) return &g->input[i];
    if (!add || g->inputs >= PW_SCI_INPUTS_PER_GROUP) return NULL;
    PwSciInput *in = &g->input[g->inputs++];
    memset(in, 0, sizeof(*in));
    in->id = (uint8_t)input;
    return in;
}

int pw_sc_set_binding(PwScConfig *c, int group, int input, PwSciBinding binding)
{
    if (group < 0 || group >= c->groups) return -1;
    PwSciInput *in = find_input(&c->group[group], input, 1);
    if (!in) return -1;
    in->activators = 1;
    in->activator[0].type = ACT_FULL;
    in->activator[0].long_ms = 300;
    in->activator[0].first = c->bindings;
    in->activator[0].count = 0;
    if (binding.kind == BIND_NONE) return 0;
    if (c->bindings >= PW_SCI_MAX_BINDINGS) return -1;
    c->binding[c->bindings++] = binding;
    in->activator[0].count = 1;
    return 0;
}

PwSciBinding pw_sc_get_binding(const PwScConfig *c, int group, int input)
{
    PwSciBinding none = {0, 0, 0};
    if (group < 0 || group >= c->groups) return none;
    const PwSciGroup *g = &c->group[group];
    for (int i = 0; i < g->inputs; i++) {
        if (g->input[i].id != input) continue;
        for (int a = 0; a < g->input[i].activators; a++)
            if (g->input[i].activator[a].type == ACT_FULL && g->input[i].activator[a].count)
                return c->binding[g->input[i].activator[a].first];
        if (g->input[i].activators && g->input[i].activator[0].count)
            return c->binding[g->input[i].activator[0].first];
    }
    return none;
}

static PwSciBinding pad_binding(const char *name)
{
    PwSciBinding b = {0, 0, 0};
    for (size_t i = 0; i < sizeof(pad_buttons) / sizeof(pad_buttons[0]); i++)
        if (!strcmp(pad_buttons[i].name, name)) { b.kind = BIND_PAD; b.code = (uint16_t)i; }
    return b;
}

/* A new group of mode for source, with the bindings Steam gives that mode by default. */
static int new_group(PwScConfig *c, int source, int mode)
{
    if (c->groups >= PW_SCI_MAX_GROUPS) return -1;
    int vdf_id = 0;
    for (int i = 0; i < c->groups; i++)
        if (c->group[i].vdf_id >= vdf_id) vdf_id = c->group[i].vdf_id + 1;
    int g = c->groups++;
    PwSciGroup *group = &c->group[g];
    memset(group, 0, sizeof(*group));
    group->vdf_id = vdf_id;
    group->mode = (uint8_t)mode;
    group->sensitivity = 100;
    group->output = 0xff;
    group->requires_click = 0xff;
    group->deadzone = 3000;
    int right = source == SRC_RSTICK || source == SRC_RPAD;
    switch (mode) {
    case MODE_FOUR_BUTTONS:
        pw_sc_set_binding(c, g, IN_A, pad_binding("A"));
        pw_sc_set_binding(c, g, IN_B, pad_binding("B"));
        pw_sc_set_binding(c, g, IN_X, pad_binding("X"));
        pw_sc_set_binding(c, g, IN_Y, pad_binding("Y"));
        break;
    case MODE_DPAD:
        pw_sc_set_binding(c, g, IN_NORTH, pad_binding("DPAD_UP"));
        pw_sc_set_binding(c, g, IN_SOUTH, pad_binding("DPAD_DOWN"));
        pw_sc_set_binding(c, g, IN_WEST, pad_binding("DPAD_LEFT"));
        pw_sc_set_binding(c, g, IN_EAST, pad_binding("DPAD_RIGHT"));
        break;
    case MODE_JOYSTICK_MOVE:
        if (source == SRC_LSTICK || source == SRC_RSTICK)
            pw_sc_set_binding(c, g, IN_CLICK, pad_binding(right ? "JOYSTICK_RIGHT" : "JOYSTICK_LEFT"));
        break;
    case MODE_ABSOLUTE_MOUSE:
        if (source != SRC_GYRO) pw_sc_set_binding(c, g, IN_CLICK, (PwSciBinding){BIND_MOUSE, 0, 0});
        break;
    case MODE_SCROLLWHEEL:
        pw_sc_set_binding(c, g, IN_CW, (PwSciBinding){BIND_WHEEL, 0, 0});
        pw_sc_set_binding(c, g, IN_CCW, (PwSciBinding){BIND_WHEEL, 1, 0});
        break;
    case MODE_SWITCHES:
        pw_sc_set_binding(c, g, IN_ESCAPE, pad_binding("START"));
        pw_sc_set_binding(c, g, IN_MENU, pad_binding("SELECT"));
        pw_sc_set_binding(c, g, IN_LBUMPER, pad_binding("SHOULDER_LEFT"));
        pw_sc_set_binding(c, g, IN_RBUMPER, pad_binding("SHOULDER_RIGHT"));
        break;
    default:
        break;
    }
    return g;
}

int pw_sc_set_source_mode(PwScConfig *c, int preset, int source, int mode)
{
    if (preset < 0 || preset >= c->presets || source < 0 || source >= PW_SCI_SOURCES) return -1;
    if (mode == MODE_NONE) {
        c->preset[preset].group[source] = -1;
        return -1;
    }
    int g = new_group(c, source, mode);
    if (g >= 0) c->preset[preset].group[source] = (int16_t)g;
    return g;
}

/* key names: Steam's, and a label */
static const struct { uint8_t vk; const char *name, *label; } key_names[] = {
    {0x20, "SPACE", "Space"}, {0x0d, "RETURN", "Enter"}, {0x1b, "ESCAPE", "Esc"}, {0x09, "TAB", "Tab"},
    {0x08, "BACKSPACE", "Backspace"}, {0xa0, "LEFT_SHIFT", "Shift"}, {0xa2, "LEFT_CONTROL", "Ctrl"},
    {0xa4, "LEFT_ALT", "Alt"}, {0xa1, "RIGHT_SHIFT", "Right Shift"}, {0xa3, "RIGHT_CONTROL", "Right Ctrl"},
    {0xa5, "RIGHT_ALT", "Right Alt"}, {0x26, "UP_ARROW", "Up Arrow"}, {0x28, "DOWN_ARROW", "Down Arrow"},
    {0x25, "LEFT_ARROW", "Left Arrow"}, {0x27, "RIGHT_ARROW", "Right Arrow"}, {0x21, "PAGE_UP", "Page Up"},
    {0x22, "PAGE_DOWN", "Page Down"}, {0x24, "HOME", "Home"}, {0x23, "END", "End"}, {0x2d, "INSERT", "Insert"},
    {0x2e, "DELETE", "Delete"}, {0x14, "CAPSLOCK", "Caps Lock"}, {0xbe, "PERIOD", "."}, {0xbc, "COMMA", ","},
    {0xba, "SEMICOLON", ";"}, {0xde, "SINGLE_QUOTE", "'"}, {0xbf, "FORWARD_SLASH", "/"}, {0xdc, "BACKSLASH", "\\"},
    {0xbd, "DASH", "-"}, {0xbb, "EQUALS", "="}, {0xdb, "LEFT_BRACKET", "["}, {0xdd, "RIGHT_BRACKET", "]"},
    {0xc0, "BACK_TICK", "`"}, {0x2c, "PRINTSCREEN", "Print Screen"}, {0x13, "PAUSE", "Pause"},
};

static void key_name(int vk, char *name, size_t n, int label)
{
    if ((vk >= 'A' && vk <= 'Z') || (vk >= '0' && vk <= '9')) { snprintf(name, n, "%c", vk); return; }
    if (vk >= 0x70 && vk <= 0x87) { snprintf(name, n, "F%d", vk - 0x70 + 1); return; }
    if (vk >= 0x60 && vk <= 0x69) { snprintf(name, n, label ? "Keypad %d" : "KEYPAD_%d", vk - 0x60); return; }
    for (size_t i = 0; i < sizeof(key_names) / sizeof(key_names[0]); i++)
        if (key_names[i].vk == vk) { snprintf(name, n, "%s", label ? key_names[i].label : key_names[i].name); return; }
    snprintf(name, n, label ? "Key 0x%02x" : "SPACE", vk);
}

static const char *const pad_labels[] = {
    "A", "B", "X", "Y", "Left Bumper", "Right Bumper", "Left Trigger", "Right Trigger", "Left Stick Click",
    "Right Stick Click", "D-pad Up", "D-pad Down", "D-pad Left", "D-pad Right", "Start", "Back",
};
static const char *const mouse_names[] = {"LEFT", "RIGHT", "MIDDLE", "BACK", "FORWARD"};
static const char *const mouse_labels[] = {"Left Click", "Right Click", "Middle Click", "Mouse Back", "Mouse Forward"};

void pw_sc_binding_label(PwSciBinding b, char *out, size_t size)
{
    char key[24];
    switch (b.kind) {
    case BIND_PAD: snprintf(out, size, "%s", b.code < 16 ? pad_labels[b.code] : "?"); break;
    case BIND_KEY: key_name(b.code, key, sizeof(key), 1); snprintf(out, size, "Key %s", key); break;
    case BIND_MOUSE: snprintf(out, size, "%s", b.code < 5 ? mouse_labels[b.code] : "?"); break;
    case BIND_WHEEL: snprintf(out, size, "%s", b.code ? "Scroll Up" : "Scroll Down"); break;
    case BIND_PRESET: snprintf(out, size, "Action Set %u", b.code); break;
    case BIND_HOLD_LAYER: snprintf(out, size, "Hold Layer %u", b.code); break;
    case BIND_ADD_LAYER: snprintf(out, size, "Add Layer %u", b.code); break;
    case BIND_REMOVE_LAYER: snprintf(out, size, "Remove Layer %u", b.code); break;
    case BIND_MODE_SHIFT: snprintf(out, size, "Mode Shift"); break;
    default: snprintf(out, size, "None"); break;
    }
}

const char *pw_sc_choice_category_label(int category)
{
    return category == PW_SCI_CHOICE_PAD ? "Gamepad" : category == PW_SCI_CHOICE_KEY ? "Keyboard" : "Mouse";
}

size_t pw_sc_binding_choices(int category, PwSciBinding *out, size_t max)
{
    size_t n = 0;
#define PUT(k, c) do { if (n < max) out[n] = (PwSciBinding){(uint8_t)(k), (uint16_t)(c), 0}; n++; } while (0)
    PUT(BIND_NONE, 0);
    if (category == PW_SCI_CHOICE_PAD) {
        for (int i = 0; i < 16; i++) PUT(BIND_PAD, i);
    } else if (category == PW_SCI_CHOICE_KEY) {
        static const uint8_t first[] = {0x1b, 0x0d, 0x20, 0x09, 0x08, 0xa0, 0xa2, 0xa4, 0x26, 0x28, 0x25, 0x27};
        for (size_t i = 0; i < sizeof(first); i++) PUT(BIND_KEY, first[i]);
        for (int c = 'A'; c <= 'Z'; c++) PUT(BIND_KEY, c);
        for (int c = '0'; c <= '9'; c++) PUT(BIND_KEY, c);
        for (int f = 0; f < 12; f++) PUT(BIND_KEY, 0x70 + f);
        static const uint8_t rest[] = {0x21, 0x22, 0x24, 0x23, 0x2d, 0x2e, 0x14, 0xbe, 0xbc, 0xba, 0xde, 0xbf,
                                       0xdc, 0xbd, 0xbb, 0xdb, 0xdd, 0xc0, 0xa1, 0xa3, 0xa5};
        for (size_t i = 0; i < sizeof(rest); i++) PUT(BIND_KEY, rest[i]);
    } else {
        for (int m = 0; m < 5; m++) PUT(BIND_MOUSE, m);
        PUT(BIND_WHEEL, 1);
        PUT(BIND_WHEEL, 0);
    }
#undef PUT
    return n < max ? n : max;
}

int pw_sc_group_setting(const PwScConfig *c, int group, const char *name)
{
    if (group < 0 || group >= c->groups) return 0;
    const PwSciGroup *g = &c->group[group];
    if (!strcmp(name, "sensitivity")) return g->sensitivity;
    if (!strcmp(name, "output")) return g->output;
    if (!strcmp(name, "requires_click")) return g->requires_click;
    if (!strcmp(name, "invert_x")) return g->invert_x;
    if (!strcmp(name, "invert_y")) return g->invert_y;
    return 0;
}

void pw_sc_set_group_setting(PwScConfig *c, int group, const char *name, int v)
{
    if (group < 0 || group >= c->groups) return;
    PwSciGroup *g = &c->group[group];
    if (!strcmp(name, "sensitivity")) g->sensitivity = (uint16_t)(v < 10 ? 10 : v > 500 ? 500 : v);
    else if (!strcmp(name, "output")) g->output = (uint8_t)v;
    else if (!strcmp(name, "requires_click")) g->requires_click = (uint8_t)v;
    else if (!strcmp(name, "invert_x")) g->invert_x = (uint8_t)!!v;
    else if (!strcmp(name, "invert_y")) g->invert_y = (uint8_t)!!v;
}

typedef struct Writer { char *out; size_t size, at; int full; } Writer;
static void w(Writer *wr, const char *fmt, ...) __attribute__((format(printf, 2, 3)));
static void w(Writer *wr, const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(wr->out + wr->at, wr->at < wr->size ? wr->size - wr->at : 0, fmt, ap);
    va_end(ap);
    if (n < 0 || wr->at + (size_t)n >= wr->size) wr->full = 1;
    else wr->at += (size_t)n;
}

static void binding_text(const PwScConfig *c, PwSciBinding b, char *out, size_t n)
{
    char key[24];
    static const char *const actions[] = {"CHANGE_PRESET", "hold_layer", "add_layer", "remove_layer"};
    switch (b.kind) {
    case BIND_PAD: snprintf(out, n, "xinput_button %s", pad_buttons[b.code].name); break;
    case BIND_KEY: key_name(b.code, key, sizeof(key), 0); snprintf(out, n, "key_press %s", key); break;
    case BIND_MOUSE: snprintf(out, n, "mouse_button %s", mouse_names[b.code < 5 ? b.code : 0]); break;
    case BIND_WHEEL: snprintf(out, n, "mouse_wheel %s", b.code ? "SCROLL_UP" : "SCROLL_DOWN"); break;
    case BIND_PRESET: case BIND_HOLD_LAYER: case BIND_ADD_LAYER: case BIND_REMOVE_LAYER:
        snprintf(out, n, "controller_action %s %u 0 0", actions[b.kind - BIND_PRESET], b.code);
        break;
    case BIND_MODE_SHIFT: snprintf(out, n, "mode_shift %s %d", source_names[b.code], group_index(c, b.arg)); break;
    default: out[0] = 0; break;
    }
}

size_t pw_sc_config_write(const PwScConfig *c, char *out, size_t size)
{
    Writer wr = {out, size, 0, 0};
    char text[64];
    w(&wr, "\"controller_mappings\"\n{\n\t\"version\"\t\"3\"\n\t\"title\"\t\"%s\"\n"
           "\t\"controller_type\"\t\"controller_neptune\"\n", c->title[0] ? c->title : "Steam Input (PS5)");
    for (int g = 0; g < c->groups; g++) {
        const PwSciGroup *group = &c->group[g];
        w(&wr, "\t\"group\"\n\t{\n\t\t\"id\"\t\"%d\"\n\t\t\"mode\"\t\"%s\"\n\t\t\"inputs\"\n\t\t{\n", g,
          group->mode < MODE_COUNT && group->mode ? mode_names[group->mode] : "none");
        for (int i = 0; i < group->inputs; i++) {
            const PwSciInput *in = &group->input[i];
            w(&wr, "\t\t\t\"%s\"\n\t\t\t{\n\t\t\t\t\"activators\"\n\t\t\t\t{\n", input_names[in->id]);
            for (int a = 0; a < in->activators; a++) {
                const PwSciActivator *act = &in->activator[a];
                w(&wr, "\t\t\t\t\t\"%s\"\n\t\t\t\t\t{\n\t\t\t\t\t\t\"bindings\"\n\t\t\t\t\t\t{\n",
                  activator_names[act->type]);
                for (int b = 0; b < act->count; b++) {
                    binding_text(c, c->binding[act->first + b], text, sizeof(text));
                    if (text[0]) w(&wr, "\t\t\t\t\t\t\t\"binding\"\t\"%s\"\n", text);
                }
                w(&wr, "\t\t\t\t\t\t}\n");
                if (act->type == ACT_LONG)
                    w(&wr, "\t\t\t\t\t\t\"settings\"\n\t\t\t\t\t\t{\n\t\t\t\t\t\t\t\"long_press_time\"\t\"%u\"\n"
                           "\t\t\t\t\t\t}\n", act->long_ms);
                w(&wr, "\t\t\t\t\t}\n");
            }
            w(&wr, "\t\t\t\t}\n\t\t\t}\n");
        }
        w(&wr, "\t\t}\n\t\t\"settings\"\n\t\t{\n");
        if (group->sensitivity != 100) w(&wr, "\t\t\t\"sensitivity\"\t\"%u\"\n", group->sensitivity);
        if (group->output != 0xff)
            w(&wr, "\t\t\t\"%s\"\t\"%u\"\n", group->mode == MODE_TRIGGER ? "output_trigger" : "output_joystick",
              group->output);
        if (group->requires_click != 0xff) w(&wr, "\t\t\t\"requires_click\"\t\"%u\"\n", group->requires_click);
        if (group->invert_x) w(&wr, "\t\t\t\"invert_x\"\t\"1\"\n");
        if (group->invert_y) w(&wr, "\t\t\t\"invert_y\"\t\"1\"\n");
        w(&wr, "\t\t}\n\t}\n");
    }
    for (int p = 0; p < c->presets; p++) {
        const PwSciPreset *preset = &c->preset[p];
        w(&wr, "\t\"preset\"\n\t{\n\t\t\"id\"\t\"%d\"\n\t\t\"name\"\t\"%s\"\n\t\t\"group_source_bindings\"\n\t\t{\n", p,
          preset->name);
        for (int s = 0; s < PW_SCI_SOURCES; s++) {
            if (preset->group[s] >= 0) w(&wr, "\t\t\t\"%d\"\t\"%s active\"\n", preset->group[s], source_names[s]);
            if (preset->shift[s] >= 0)
                w(&wr, "\t\t\t\"%d\"\t\"%s active modeshift\"\n", preset->shift[s], source_names[s]);
        }
        w(&wr, "\t\t}\n\t}\n");
    }
    int any_layer = 0;
    for (int p = 0; p < c->presets; p++) any_layer |= c->is_layer[p];
    if (any_layer) {
        w(&wr, "\t\"action_layers\"\n\t{\n");
        for (int p = 0; p < c->presets; p++)
            if (c->is_layer[p]) w(&wr, "\t\t\"%s\"\n\t\t{\n\t\t\t\"title\"\t\"%s\"\n\t\t}\n", c->preset[p].name,
                                  c->preset[p].name);
        w(&wr, "\t}\n");
    }
    w(&wr, "}\n");
    return wr.full ? 0 : wr.at;
}

const char *pw_sc_config_keyboard_vdf(void)
{
    return
        "\"controller_mappings\"\n{\n\"version\" \"3\"\n\"title\" \"Keyboard (WASD) and Mouse\"\n"
        "\"group\" { \"id\" \"0\" \"mode\" \"four_buttons\" \"inputs\" {\n"
        "  \"button_A\" { \"activators\" { \"Full_Press\" { \"bindings\" { \"binding\" \"key_press SPACE\" } } } }\n"
        "  \"button_B\" { \"activators\" { \"Full_Press\" { \"bindings\" { \"binding\" \"key_press LEFT_CONTROL\" } } } }\n"
        "  \"button_X\" { \"activators\" { \"Full_Press\" { \"bindings\" { \"binding\" \"key_press R\" } } } }\n"
        "  \"button_Y\" { \"activators\" { \"Full_Press\" { \"bindings\" { \"binding\" \"key_press E\" } } } } } }\n"
        "\"group\" { \"id\" \"1\" \"mode\" \"dpad\" \"inputs\" {\n"
        "  \"dpad_north\" { \"activators\" { \"Full_Press\" { \"bindings\" { \"binding\" \"key_press W\" } } } }\n"
        "  \"dpad_south\" { \"activators\" { \"Full_Press\" { \"bindings\" { \"binding\" \"key_press S\" } } } }\n"
        "  \"dpad_west\" { \"activators\" { \"Full_Press\" { \"bindings\" { \"binding\" \"key_press A\" } } } }\n"
        "  \"dpad_east\" { \"activators\" { \"Full_Press\" { \"bindings\" { \"binding\" \"key_press D\" } } } }\n"
        "  \"click\" { \"activators\" { \"Full_Press\" { \"bindings\" { \"binding\" \"key_press LEFT_SHIFT\" } } } } } }\n"
        "\"group\" { \"id\" \"2\" \"mode\" \"joystick_camera\" \"inputs\" {\n"
        "  \"click\" { \"activators\" { \"Full_Press\" { \"bindings\" { \"binding\" \"mouse_button MIDDLE\" } } } } } }\n"
        "\"group\" { \"id\" \"3\" \"mode\" \"trigger\" \"inputs\" {\n"
        "  \"click\" { \"activators\" { \"Full_Press\" { \"bindings\" { \"binding\" \"mouse_button RIGHT\" } } } } }\n"
        "  \"settings\" { \"output_trigger\" \"2\" } }\n"
        "\"group\" { \"id\" \"4\" \"mode\" \"trigger\" \"inputs\" {\n"
        "  \"click\" { \"activators\" { \"Full_Press\" { \"bindings\" { \"binding\" \"mouse_button LEFT\" } } } } }\n"
        "  \"settings\" { \"output_trigger\" \"2\" } }\n"
        "\"group\" { \"id\" \"5\" \"mode\" \"switches\" \"inputs\" {\n"
        "  \"button_escape\" { \"activators\" { \"Full_Press\" { \"bindings\" { \"binding\" \"key_press ESCAPE\" } } } }\n"
        "  \"button_menu\" { \"activators\" { \"Full_Press\" { \"bindings\" { \"binding\" \"key_press TAB\" } } } }\n"
        "  \"left_bumper\" { \"activators\" { \"Full_Press\" { \"bindings\" { \"binding\" \"key_press Q\" } } } }\n"
        "  \"right_bumper\" { \"activators\" { \"Full_Press\" { \"bindings\" { \"binding\" \"key_press F\" } } } } } }\n"
        "\"group\" { \"id\" \"6\" \"mode\" \"absolute_mouse\" \"inputs\" {\n"
        "  \"click\" { \"activators\" { \"Full_Press\" { \"bindings\" { \"binding\" \"mouse_button LEFT\" } } } } } }\n"
        "\"group\" { \"id\" \"7\" \"mode\" \"dpad\" \"inputs\" {\n"
        "  \"dpad_north\" { \"activators\" { \"Full_Press\" { \"bindings\" { \"binding\" \"key_press 1\" } } } }\n"
        "  \"dpad_east\" { \"activators\" { \"Full_Press\" { \"bindings\" { \"binding\" \"key_press 2\" } } } }\n"
        "  \"dpad_south\" { \"activators\" { \"Full_Press\" { \"bindings\" { \"binding\" \"key_press 3\" } } } }\n"
        "  \"dpad_west\" { \"activators\" { \"Full_Press\" { \"bindings\" { \"binding\" \"key_press 4\" } } } } } }\n"
        "\"preset\" { \"id\" \"0\" \"name\" \"Default\" \"group_source_bindings\" {\n"
        "  \"0\" \"button_diamond active\" \"1\" \"joystick active\" \"2\" \"right_joystick active\"\n"
        "  \"3\" \"left_trigger active\" \"4\" \"right_trigger active\" \"5\" \"switch active\"\n"
        "  \"6\" \"right_trackpad active\" \"7\" \"dpad active\" } }\n"
        "}\n";
}
