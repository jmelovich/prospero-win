/* SPDX-License-Identifier: LGPL-2.1-or-later */
#include "pw_sc_overlay.h"
#include "pw_overlay_font.h"
#include <stdio.h>
#include <string.h>

/* ── rows ──────────────────────────────────────────────────────────────── */

enum { ROW_SOURCE, ROW_COMMUNITY, ROW_LAYOUT, ROW_TEMPLATE_GAMEPAD, ROW_TEMPLATE_KEYBOARD, ROW_SAVE, ROW_DISCARD, ROW_MODE, ROW_INPUT,
       ROW_SETTING, ROW_CHOICE };
enum { SET_SENSITIVITY, SET_OUTPUT, SET_REQUIRES_CLICK, SET_INVERT_Y };
enum { MAX_ROWS = 96, VISIBLE_ROWS = 11 };

typedef struct Row {
    int kind, id;
    char label[56], value[48];
    PwSciBinding binding;
} Row;

/* Modes, as pw_sc_input.c numbers them. */
enum { M_NONE, M_FOUR, M_DPAD, M_JOY, M_CAMERA, M_MOUSE, M_MOUSE_JOY, M_TRIGGER, M_WHEEL, M_SINGLE, M_SWITCHES };

static int control_group(const PwScOverlay *o, const PwScConfig *c)
{
    return pw_sc_source_group(c, o->preset, o->source);
}

static void setting_value(const PwScConfig *c, int group, int mode, int setting, char *out, size_t n)
{
    int v;
    switch (setting) {
    case SET_SENSITIVITY: snprintf(out, n, "%d%%", pw_sc_group_setting(c, group, "sensitivity")); break;
    case SET_OUTPUT:
        v = pw_sc_group_setting(c, group, "output");
        if (mode == M_TRIGGER)
            snprintf(out, n, "%s", v == 0 ? "Left Trigger" : v == 1 ? "Right Trigger" : v == 2 ? "None" : "Automatic");
        else
            snprintf(out, n, "%s", v == 0 ? "Left Joystick" : v == 1 ? "Right Joystick" : "Automatic");
        break;
    case SET_REQUIRES_CLICK:
        v = pw_sc_group_setting(c, group, "requires_click");
        snprintf(out, n, "%s", v == 0 ? "Off" : v == 1 ? "On" : "Automatic");
        break;
    case SET_INVERT_Y: snprintf(out, n, "%s", pw_sc_group_setting(c, group, "invert_y") ? "On" : "Off"); break;
    }
}

static const char *const setting_labels[] = {"Sensitivity", "Output", "Requires Click", "Invert Vertical"};

static int settings_of(int mode, int source, int *out)
{
    int n = 0, pad = source == 2 || source == 3;
    if (mode == M_CAMERA || mode == M_MOUSE || mode == M_MOUSE_JOY || mode == M_WHEEL) out[n++] = SET_SENSITIVITY;
    if (mode == M_JOY || mode == M_MOUSE_JOY || mode == M_TRIGGER) out[n++] = SET_OUTPUT;
    if ((mode == M_DPAD || mode == M_FOUR) && pad) out[n++] = SET_REQUIRES_CLICK;
    if (mode == M_JOY || mode == M_CAMERA || mode == M_MOUSE_JOY || (mode == M_MOUSE && source == 9))
        out[n++] = SET_INVERT_Y;
    return n;
}

static int rows_of(const PwScOverlay *o, const PwScConfig *c, Row *rows)
{
    int n = 0;
    memset(rows, 0, sizeof(Row) * MAX_ROWS);
    if (o->page == PW_SC_PAGE_HOME) {
        for (int s = 0; s < PW_SCI_SOURCES; s++, n++) {
            rows[n].kind = ROW_SOURCE;
            rows[n].id = s;
            snprintf(rows[n].label, sizeof(rows[n].label), "%s", pw_sc_source_label(s));
            int g = pw_sc_source_group(c, o->preset, s);
            snprintf(rows[n].value, sizeof(rows[n].value), "%s", g < 0 ? "None" : pw_sc_mode_label(pw_sc_group_mode(c, g)));
        }
        rows[n].kind = ROW_COMMUNITY;
        snprintf(rows[n].label, sizeof(rows[n].label), "Browse Community Layouts");
        snprintf(rows[n].value, sizeof(rows[n].value), "%d available", o->community_count);
        n++;
        rows[n].kind = ROW_TEMPLATE_GAMEPAD;
        snprintf(rows[n].label, sizeof(rows[n].label), "Template: Gamepad with Mouse Trackpad");
        n++;
        rows[n].kind = ROW_TEMPLATE_KEYBOARD;
        snprintf(rows[n].label, sizeof(rows[n].label), "Template: Keyboard (WASD) and Mouse");
        n++;
        rows[n].kind = ROW_SAVE;
        snprintf(rows[n].label, sizeof(rows[n].label), "Save Layout");
        snprintf(rows[n].value, sizeof(rows[n].value), "%s", o->changed ? "Unsaved changes" : "");
        n++;
        rows[n].kind = ROW_DISCARD;
        snprintf(rows[n].label, sizeof(rows[n].label), "Discard Changes");
        n++;
    } else if (o->page == PW_SC_PAGE_COMMUNITY) {
        for (int i = 0; i < o->community_count && n < MAX_ROWS; i++, n++) {
            rows[n].kind = ROW_LAYOUT;
            rows[n].id = i;
            snprintf(rows[n].label, sizeof(rows[n].label), "%s", o->community[i].title);
            snprintf(rows[n].value, sizeof(rows[n].value), "+%u  -%u", o->community[i].votes_up, o->community[i].votes_down);
        }
    } else if (o->page == PW_SC_PAGE_CONTROL) {
        int g = control_group(o, c), mode = g < 0 ? M_NONE : pw_sc_group_mode(c, g);
        rows[n].kind = ROW_MODE;
        snprintf(rows[n].label, sizeof(rows[n].label), "Style of Input");
        snprintf(rows[n].value, sizeof(rows[n].value), "<  %s  >", pw_sc_mode_label(mode));
        n++;
        int inputs[16], ni = pw_sc_mode_inputs(mode, o->source, inputs, 16);
        for (int i = 0; i < ni; i++, n++) {
            rows[n].kind = ROW_INPUT;
            rows[n].id = inputs[i];
            snprintf(rows[n].label, sizeof(rows[n].label), "%s", pw_sc_input_label(inputs[i], o->source));
            pw_sc_binding_label(pw_sc_get_binding(c, g, inputs[i]), rows[n].value, sizeof(rows[n].value));
        }
        int set[4], ns = settings_of(mode, o->source, set);
        for (int i = 0; i < ns; i++, n++) {
            rows[n].kind = ROW_SETTING;
            rows[n].id = set[i];
            snprintf(rows[n].label, sizeof(rows[n].label), "%s", setting_labels[set[i]]);
            char v[40];
            setting_value(c, g, mode, set[i], v, sizeof(v));
            snprintf(rows[n].value, sizeof(rows[n].value), "<  %s  >", v);
        }
    } else {
        PwSciBinding choices[MAX_ROWS];
        size_t nc = pw_sc_binding_choices(o->category, choices, MAX_ROWS);
        PwSciBinding current = pw_sc_get_binding(c, control_group(o, c), o->input);
        for (size_t i = 0; i < nc; i++, n++) {
            rows[n].kind = ROW_CHOICE;
            rows[n].binding = choices[i];
            pw_sc_binding_label(choices[i], rows[n].label, sizeof(rows[n].label));
            if (choices[i].kind == current.kind && choices[i].code == current.code)
                snprintf(rows[n].value, sizeof(rows[n].value), "Current");
        }
    }
    return n;
}

/* ── the controller pages ─────────────────────────────────────────────── */

/* What each control on the picture shows: a source's whole group (input -1) or one input of it. source -1 is the
 * Steam button (the PS5's), -2 the ... button (these settings). The back is seen from behind: its left column is the
 * controller's right side. */
typedef struct Callout {
    const char *spot, *label;
    int source, input, side, column;
} Callout;
enum { S_DIAMOND, S_DPAD, S_LPAD, S_RPAD, S_LSTICK, S_RSTICK, S_LTRIG, S_RTRIG, S_SWITCH, S_GYRO };
static const Callout callouts[] = {
    {"view", "View Button", S_SWITCH, PW_SCI_IN_MENU, 0, 0},
    {"dpl", "D-pad", S_DPAD, -1, 0, 0},
    {"l3", "Left Joystick", S_LSTICK, -1, 0, 0},
    {"tpl", "Left Trackpad", S_LPAD, -1, 0, 0},
    {"menu", "Menu Button", S_SWITCH, PW_SCI_IN_ESCAPE, 0, 1},
    {"y", "Y Button", S_DIAMOND, PW_SCI_IN_Y, 0, 1},
    {"b", "B Button", S_DIAMOND, PW_SCI_IN_B, 0, 1},
    {"x", "X Button", S_DIAMOND, PW_SCI_IN_X, 0, 1},
    {"a", "A Button", S_DIAMOND, PW_SCI_IN_A, 0, 1},
    {"r3", "Right Joystick", S_RSTICK, -1, 0, 1},
    {"tpr", "Right Trackpad", S_RPAD, -1, 0, 1},
    {"r1", "Right Bumper", S_SWITCH, PW_SCI_IN_RBUMPER, 1, 0},
    {"r2", "Right Trigger", S_RTRIG, -1, 1, 0},
    {"r4", "R4", S_SWITCH, PW_SCI_IN_BACK_R, 1, 0},
    {"r5", "R5", S_SWITCH, PW_SCI_IN_BACK_R_UP, 1, 0},
    {"l1", "Left Bumper", S_SWITCH, PW_SCI_IN_LBUMPER, 1, 1},
    {"l2", "Left Trigger", S_LTRIG, -1, 1, 1},
    {"l4", "L4", S_SWITCH, PW_SCI_IN_BACK_L, 1, 1},
    {"l5", "L5", S_SWITCH, PW_SCI_IN_BACK_L_UP, 1, 1},
    {"puck", "Gyro", S_GYRO, -1, 1, 1},
};
enum { CALLOUTS = (int)(sizeof(callouts) / sizeof(callouts[0])) };

/* The anchor of a control in the side's picture, or -1. */
static int spot_of(const PwScArtSide *side, const char *id, int *x, int *y)
{
    for (int i = 0; side && i < side->spots; i++)
        if (!strcmp(side->spot[i].id, id)) { *x = side->spot[i].x; *y = side->spot[i].y; return 0; }
    return -1;
}

/* The callouts of a side, column by column, in the table's order (chosen so leader lines don't cross). */
static int side_callouts(const PwScArt *art, int side, int *out, int *left_count)
{
    int n = 0, left = 0;
    (void)art;
    for (int column = 0; column < 2; column++) {
        for (int i = 0; i < CALLOUTS; i++)
            if (callouts[i].side == side && callouts[i].column == column) out[n++] = i;
        if (!column) left = n;
    }
    *left_count = left;
    return n;
}

static void callout_value(const PwScConfig *c, int preset, const Callout *k, char *out, size_t n)
{
    char what[48];
    if (k->source == -1) { snprintf(out, n, "PS Button (system)"); return; }
    if (k->source == -2) { snprintf(out, n, "These Settings"); return; }
    int g = pw_sc_source_group(c, preset, k->source);
    if (g < 0) { snprintf(out, n, "None"); return; }
    if (k->input >= 0) {
        pw_sc_binding_label(pw_sc_get_binding(c, g, k->input), out, n);
        return;
    }
    int mode = pw_sc_group_mode(c, g);
    PwSciBinding click = pw_sc_get_binding(c, g, PW_SCI_IN_CLICK);
    PwSciBinding up = pw_sc_get_binding(c, g, PW_SCI_IN_NORTH);
    if (mode == M_DPAD && up.kind && !(up.kind == 1 && up.code == 10)) {   /* not the gamepad's own d-pad */
        pw_sc_binding_label(up, what, sizeof(what));
        snprintf(out, n, "D-pad, Up: %s", what);
    } else if (click.kind) {
        pw_sc_binding_label(click, what, sizeof(what));
        snprintf(out, n, "%s, %s", pw_sc_mode_label(mode), what);
    } else {
        snprintf(out, n, "%s", pw_sc_mode_label(mode));
    }
}

/* ── input ─────────────────────────────────────────────────────────────── */

void pw_sc_overlay_init(PwScOverlay *o, const char *game)
{
    memset(o, 0, sizeof(*o));
    snprintf(o->game, sizeof(o->game), "%s", game ? game : "");
}

void pw_sc_overlay_open(PwScOverlay *o)
{
    o->open = 1;
    o->page = PW_SC_PAGE_VISUAL;
    o->view_side = 0;
    o->dirty = 1;
    o->previous = 0xffffffffu;   /* what is held now is not a press */
    o->repeat_dir = 0;
    o->status[0] = 0;
}

static void go(PwScOverlay *o, int page)
{
    o->page = page;
    o->cursor[page] = o->scroll[page] = 0;
}

static void cycle(int *value, const int *list, int n, int dir)
{
    int at = 0;
    for (int i = 0; i < n; i++)
        if (list[i] == *value) at = i;
    *value = list[(at + dir + n) % n];
}

static void change_setting(PwScOverlay *o, PwScConfig *c, int setting, int dir)
{
    int g = control_group(o, c), mode = pw_sc_group_mode(c, g);
    if (g < 0) return;
    if (setting == SET_SENSITIVITY) {
        pw_sc_set_group_setting(c, g, "sensitivity", pw_sc_group_setting(c, g, "sensitivity") + dir * 10);
    } else if (setting == SET_OUTPUT) {
        static const int sticks[] = {255, 0, 1}, triggers[] = {255, 0, 1, 2};
        int v = pw_sc_group_setting(c, g, "output");
        if (mode == M_TRIGGER) cycle(&v, triggers, 4, dir);
        else cycle(&v, sticks, 3, dir);
        pw_sc_set_group_setting(c, g, "output", v);
    } else if (setting == SET_REQUIRES_CLICK) {
        static const int values[] = {255, 1, 0};
        int v = pw_sc_group_setting(c, g, "requires_click");
        cycle(&v, values, 3, dir);
        pw_sc_set_group_setting(c, g, "requires_click", v);
    } else {
        pw_sc_set_group_setting(c, g, "invert_y", !pw_sc_group_setting(c, g, "invert_y"));
    }
    o->changed = 1;
}

static void change_mode(PwScOverlay *o, PwScConfig *c, int dir)
{
    int modes[16], n = pw_sc_source_modes(o->source, modes, 16);
    if (n < 2) return;
    int g = control_group(o, c), mode = g < 0 ? M_NONE : pw_sc_group_mode(c, g);
    cycle(&mode, modes, n, dir);
    if (pw_sc_set_source_mode(c, o->preset, o->source, mode) < 0 && mode != M_NONE)
        snprintf(o->status, sizeof(o->status), "No room for another group: save first");
    o->changed = 1;
}

static void load_template(PwScOverlay *o, PwScConfig *c, const char *vdf, const char *name)
{
    char error[64];
    static PwScConfig fresh;
    if (pw_sc_config_load(&fresh, vdf, strlen(vdf), error, sizeof(error)) == 0) {
        *c = fresh;
        o->changed = 1;
        snprintf(o->status, sizeof(o->status), "%s loaded", name);
    }
}

/* A press on the selected row. Returns PW_SC_OVERLAY_*. */
static int select_row(PwScOverlay *o, PwScConfig *c, const Row *row)
{
    switch (row->kind) {
    case ROW_SOURCE:
        o->source = row->id;
        o->return_page = PW_SC_PAGE_HOME;
        go(o, PW_SC_PAGE_CONTROL);
        break;
    case ROW_COMMUNITY: go(o, PW_SC_PAGE_COMMUNITY); break;
    case ROW_LAYOUT:
        o->community_pick = o->community[row->id].id;
        return PW_SC_OVERLAY_COMMUNITY;
    case ROW_TEMPLATE_GAMEPAD: load_template(o, c, pw_sc_config_default_vdf(), "Gamepad with Mouse Trackpad"); break;
    case ROW_TEMPLATE_KEYBOARD: load_template(o, c, pw_sc_config_keyboard_vdf(), "Keyboard and Mouse"); break;
    case ROW_SAVE: return PW_SC_OVERLAY_SAVE;
    case ROW_DISCARD: return PW_SC_OVERLAY_DISCARD;
    case ROW_MODE: change_mode(o, c, 1); break;
    case ROW_INPUT:
        o->input = row->id;
        o->category = pw_sc_get_binding(c, control_group(o, c), row->id).kind == 2 ? PW_SCI_CHOICE_KEY :
                      pw_sc_get_binding(c, control_group(o, c), row->id).kind == 3 ||
                      pw_sc_get_binding(c, control_group(o, c), row->id).kind == 4 ? PW_SCI_CHOICE_MOUSE :
                      PW_SCI_CHOICE_PAD;
        go(o, PW_SC_PAGE_BIND);
        break;
    case ROW_SETTING: change_setting(o, c, row->id, 1); break;
    case ROW_CHOICE:
        if (pw_sc_set_binding(c, control_group(o, c), o->input, row->binding) != 0)
            snprintf(o->status, sizeof(o->status), "No room for another binding: save first");
        o->changed = 1;
        o->page = PW_SC_PAGE_CONTROL;
        break;
    }
    return PW_SC_OVERLAY_NONE;
}

static int pressed(const PwScOverlay *o, uint32_t now, int bit)
{
    return (now >> bit) & 1 && !((o->previous >> bit) & 1);
}

/* The controller pages: up and down within a column, left and right across, LB and RB turn it over. */
static int visual_tick(PwScOverlay *o, PwScConfig *c, uint32_t now, int step)
{
    int order[CALLOUTS], left, n = side_callouts(o->art, o->view_side, order, &left), result = PW_SC_OVERLAY_NONE;
    int *cur = &o->cursor[PW_SC_PAGE_VISUAL];
    if (*cur >= n) *cur = 0;
    int column = *cur >= left, start = column ? left : 0, end = column ? n : left;
    if (step && end > start) {
        *cur += step;
        if (*cur < start) *cur = end - 1;
        if (*cur >= end) *cur = start;
        o->dirty = 1;
    }
    int lr = pressed(o, now, PW_SCI_DLEFT) || pressed(o, now, PW_SCI_DRIGHT);
    if (lr) {
        int at = *cur - start, other_start = column ? 0 : left, other_end = column ? left : n;
        if (other_end > other_start) {
            *cur = other_start + (at < other_end - other_start ? at : other_end - other_start - 1);
            o->dirty = 1;
        }
    }
    if (pressed(o, now, PW_SCI_LB) || pressed(o, now, PW_SCI_RB)) {
        o->view_side ^= 1;
        *cur = 0;
        o->dirty = 1;
    }
    if (pressed(o, now, PW_SCI_A) && n) {
        const Callout *k = &callouts[order[*cur]];
        if (o->page == PW_SC_PAGE_PREVIEW) {
            o->community_pick = o->preview_want;
            result = PW_SC_OVERLAY_COMMUNITY;
        } else if (k->source >= 0) {
            o->source = k->source;
            o->return_page = PW_SC_PAGE_VISUAL;
            go(o, PW_SC_PAGE_CONTROL);
            /* on the input's own row: the mode is row 0, the inputs follow */
            int g = pw_sc_source_group(c, o->preset, k->source), inputs[16];
            int ni = pw_sc_mode_inputs(g < 0 ? 0 : pw_sc_group_mode(c, g), k->source, inputs, 16);
            for (int i = 0; i < ni; i++)
                if (inputs[i] == k->input) o->cursor[PW_SC_PAGE_CONTROL] = 1 + i;
        }
        o->dirty = 1;
    }
    if (pressed(o, now, PW_SCI_Y) && o->page == PW_SC_PAGE_VISUAL) {
        go(o, PW_SC_PAGE_HOME);
        o->dirty = 1;
    }
    if (pressed(o, now, PW_SCI_B)) {
        if (o->page == PW_SC_PAGE_PREVIEW) o->page = PW_SC_PAGE_COMMUNITY;
        else result = PW_SC_OVERLAY_CLOSE;
        o->dirty = 1;
    }
    if (pressed(o, now, PW_SCI_MENU) && o->page == PW_SC_PAGE_VISUAL) result = PW_SC_OVERLAY_SAVE;
    o->previous = now;
    return result;
}

int pw_sc_overlay_tick(PwScOverlay *o, PwScConfig *c, const PwScState *s, uint32_t tick_us)
{
    Row rows[MAX_ROWS];
    int result = PW_SC_OVERLAY_NONE;
    uint32_t now = s->controls;
    /* the left stick as a d-pad */
    if (s->ly > 20000) now |= 1u << PW_SCI_DUP;
    if (s->ly < -20000) now |= 1u << PW_SCI_DDOWN;
    if (s->lx < -20000) now |= 1u << PW_SCI_DLEFT;
    if (s->lx > 20000) now |= 1u << PW_SCI_DRIGHT;
    o->now_us += tick_us;
    if (o->previous == 0xffffffffu) o->previous = now;
    int n = rows_of(o, c, rows), *cur = &o->cursor[o->page];
    if (*cur >= n) *cur = n ? n - 1 : 0;

    /* up and down, repeating while held */
    int dir = (now >> PW_SCI_DUP) & 1 ? -1 : (now >> PW_SCI_DDOWN) & 1 ? 1 : 0, step = 0;
    if (dir && dir != o->repeat_dir) { step = dir; o->repeat_at_us = o->now_us + 350000; }
    else if (dir && o->now_us >= o->repeat_at_us) { step = dir; o->repeat_at_us = o->now_us + 90000; }
    o->repeat_dir = dir;
    if (o->page == PW_SC_PAGE_VISUAL || o->page == PW_SC_PAGE_PREVIEW) return visual_tick(o, c, now, step);
    if (step && n) {
        *cur = (*cur + step + n) % n;
        o->dirty = 1;
    }
    int *scroll = &o->scroll[o->page];
    if (*cur < *scroll) *scroll = *cur;
    if (*cur >= *scroll + VISIBLE_ROWS) *scroll = *cur - VISIBLE_ROWS + 1;

    int lr = pressed(o, now, PW_SCI_DLEFT) ? -1 : pressed(o, now, PW_SCI_DRIGHT) ? 1 : 0;
    if (o->page == PW_SC_PAGE_BIND) {
        int cat = pressed(o, now, PW_SCI_LB) ? -1 : pressed(o, now, PW_SCI_RB) ? 1 : lr;
        if (cat) {
            o->category = (o->category + cat + PW_SCI_CHOICE_CATEGORIES) % PW_SCI_CHOICE_CATEGORIES;
            o->cursor[o->page] = o->scroll[o->page] = 0;
            o->dirty = 1;
        }
    } else if (lr && n) {
        if (rows[*cur].kind == ROW_MODE) { change_mode(o, c, lr); o->dirty = 1; }
        if (rows[*cur].kind == ROW_SETTING) { change_setting(o, c, rows[*cur].id, lr); o->dirty = 1; }
    }
    if (pressed(o, now, PW_SCI_A) && n) {
        result = select_row(o, c, &rows[*cur]);
        o->dirty = 1;
    }
    if (pressed(o, now, PW_SCI_X) && n && o->page == PW_SC_PAGE_COMMUNITY) {
        o->preview_want = o->community[rows[*cur].id].id;
        o->page = PW_SC_PAGE_PREVIEW;
        o->view_side = 0;
        o->dirty = 1;
    }
    if (pressed(o, now, PW_SCI_Y) && n && o->page == PW_SC_PAGE_CONTROL && rows[*cur].kind == ROW_INPUT) {
        pw_sc_set_binding(c, control_group(o, c), rows[*cur].id, (PwSciBinding){0, 0, 0});
        o->changed = 1;
        o->dirty = 1;
    }
    if (pressed(o, now, PW_SCI_B)) {
        if (o->page == PW_SC_PAGE_BIND) o->page = PW_SC_PAGE_CONTROL;
        else if (o->page == PW_SC_PAGE_CONTROL) o->page = o->return_page;
        else if (o->page == PW_SC_PAGE_COMMUNITY) o->page = PW_SC_PAGE_HOME;
        else if (o->page == PW_SC_PAGE_HOME) o->page = PW_SC_PAGE_VISUAL;
        else result = PW_SC_OVERLAY_CLOSE;
        o->dirty = 1;
    }
    if (pressed(o, now, PW_SCI_MENU)) result = PW_SC_OVERLAY_SAVE;
    o->previous = now;
    return result;
}

/* ── drawing ───────────────────────────────────────────────────────────── */

/* straight RGBA, R in the low byte */
#define RGB(r, g, b) (0xff000000u | (uint32_t)(b) << 16 | (uint32_t)(g) << 8 | (uint32_t)(r))
static const uint32_t C_BG = RGB(0x14, 0x18, 0x1f), C_HEADER = RGB(0x1c, 0x22, 0x2c), C_ROW = RGB(0x1c, 0x22, 0x2b),
                      C_SELECTED = RGB(0x3d, 0x55, 0x73), C_ACCENT = RGB(0x1a, 0x9f, 0xff),
                      C_TEXT = RGB(0xff, 0xff, 0xff), C_DIM = RGB(0x8b, 0x92, 0x9a), C_LINE = RGB(0x2a, 0x31, 0x3c),
                      C_BUTTON = RGB(0x3a, 0x41, 0x4b), C_LINE2 = RGB(0x6b, 0x73, 0x7d);

static void fill(uint32_t *px, uint32_t stride, int x, int y, int w, int h, uint32_t color)
{
    for (int j = y < 0 ? 0 : y; j < y + h && j < PW_SC_OVERLAY_H; j++)
        for (int i = x < 0 ? 0 : x; i < x + w && i < PW_SC_OVERLAY_W; i++) px[(size_t)j * stride + i] = color;
}

static uint32_t blend(uint32_t under, uint32_t color, unsigned a)
{
    uint32_t out = 0xff000000u;
    for (int shift = 0; shift < 24; shift += 8) {
        unsigned u = (under >> shift) & 0xff, c = (color >> shift) & 0xff;
        out |= (uint32_t)((c * a + u * (255 - a)) / 255) << shift;
    }
    return out;
}

static int text_width(const PwOverlayFont *f, const char *t)
{
    int w = 0;
    for (; *t; t++)
        if (*t >= 32 && *t < 127) w += f->glyphs[*t - 32].advance;
    return w;
}

/* Text with its baseline at y, starting at x; returns the end x. Clipped to max_x. */
static int text(uint32_t *px, uint32_t stride, const PwOverlayFont *f, int x, int y, const char *t, uint32_t color,
                int max_x)
{
    for (; *t; t++) {
        if (*t < 32 || *t >= 127) continue;
        const PwOverlayGlyph *g = &f->glyphs[*t - 32];
        if (x + g->advance > max_x) break;
        const uint8_t *bits = f->bits + g->offset;
        for (int j = 0; j < g->h; j++) {
            int yy = y + f->ascent + g->y + j - f->ascent;
            if (yy < 0 || yy >= PW_SC_OVERLAY_H) continue;
            for (int i = 0; i < g->w; i++) {
                int xx = x + g->x + i;
                unsigned a = bits[j * g->w + i];
                if (a && xx >= 0 && xx < PW_SC_OVERLAY_W) {
                    uint32_t *p = &px[(size_t)yy * stride + xx];
                    *p = blend(*p, color, a);
                }
            }
        }
        x += g->advance;
    }
    return x;
}

/* A button hint: a rounded-looking key cap with its name, then what it does. */
static int hint(uint32_t *px, uint32_t stride, int x, int y, const char *key, const char *what)
{
    int kw = text_width(&pw_overlay_body, key) + 18;
    fill(px, stride, x, y - 25, kw, 34, C_BUTTON);
    text(px, stride, &pw_overlay_body, x + 9, y, key, C_TEXT, PW_SC_OVERLAY_W);
    return text(px, stride, &pw_overlay_body, x + kw + 10, y, what, C_DIM, PW_SC_OVERLAY_W) + 34;
}

static void line(uint32_t *px, uint32_t stride, int x0, int y0, int x1, int y1, uint32_t color)
{
    int dx = x1 > x0 ? x1 - x0 : x0 - x1, dy = -(y1 > y0 ? y1 - y0 : y0 - y1);
    int sx = x0 < x1 ? 1 : -1, sy = y0 < y1 ? 1 : -1, err = dx + dy;
    for (;;) {
        fill(px, stride, x0, y0, 2, 2, color);
        if (x0 == x1 && y0 == y1) break;
        int e2 = 2 * err;
        if (e2 >= dy) { err += dy; x0 += sx; }
        if (e2 <= dx) { err += dx; y0 += sy; }
    }
}

static void picture(uint32_t *px, uint32_t stride, const PwScArtSide *a, int ox, int oy)
{
    for (int y = 0; y < a->h; y++) {
        if (oy + y < 0 || oy + y >= PW_SC_OVERLAY_H) continue;
        for (int x = 0; x < a->w; x++) {
            uint32_t p = a->pixels[(size_t)y * a->w + x];
            unsigned alpha = p >> 24;
            if (!alpha || ox + x < 0 || ox + x >= PW_SC_OVERLAY_W) continue;
            uint32_t *d = &px[(size_t)(oy + y) * stride + ox + x];
            *d = blend(*d, p | 0xff000000u, alpha);
        }
    }
}

static void header(uint32_t *px, uint32_t stride, const char *title, const char *crumb, const PwScOverlay *o)
{
    const int W = PW_SC_OVERLAY_W;
    fill(px, stride, 0, 0, W, 104, C_HEADER);
    fill(px, stride, 0, 104, W, 2, C_ACCENT);
    text(px, stride, &pw_overlay_title, 48, 56, title, C_TEXT, W);
    text(px, stride, &pw_overlay_body, 50, 90, crumb, C_DIM, W - 48);
    const char *note = o->status[0] ? o->status : o->changed ? "Unsaved changes" : "";
    if (note[0])
        text(px, stride, &pw_overlay_body, W - 48 - text_width(&pw_overlay_body, note), 90, note,
             o->status[0] ? C_ACCENT : C_DIM, W);
}

/* The controller and what each control does, in config (the layout in use, or a community one previewed). */
static void draw_visual(const PwScOverlay *o, const PwScConfig *c, int preset, const PwScArt *art, uint32_t *px,
                        uint32_t stride)
{
    const int W = PW_SC_OVERLAY_W, H = PW_SC_OVERLAY_H;
    const int preview = o->page == PW_SC_PAGE_PREVIEW;
    char crumb[128];
    fill(px, stride, 0, 0, W, H, C_BG);
    if (preview) {
        const char *name = "";
        for (int i = 0; i < o->community_count; i++)
            if (o->community[i].id == o->preview_want) name = o->community[i].title;
        snprintf(crumb, sizeof(crumb), "Community layout: %s", name);
    } else {
        snprintf(crumb, sizeof(crumb), "Steam Controller  -  %s", o->game);
    }
    header(px, stride, preview ? "LAYOUT PREVIEW" : "CONTROLLER SETTINGS", crumb, o);

    /* Front | Back */
    const char *tabs[2] = {"Front", "Back"};
    int tx = W / 2 - 110;
    for (int k = 0; k < 2; k++) {
        fill(px, stride, tx, 118, 104, 34, k == o->view_side ? C_SELECTED : C_ROW);
        if (k == o->view_side) fill(px, stride, tx, 149, 104, 3, C_ACCENT);
        text(px, stride, &pw_overlay_body, tx + (104 - text_width(&pw_overlay_body, tabs[k])) / 2, 143, tabs[k],
             k == o->view_side ? C_TEXT : C_DIM, W);
        tx += 116;
    }

    const PwScArtSide *side = art ? &art->side[o->view_side] : NULL;
    int iw = side && side->pixels ? side->w : 600, ih = side && side->pixels ? side->h : 440;
    int ix = (W - iw) / 2, iy = 172;
    if (!c) {
        text(px, stride, &pw_overlay_body, ix + 200, iy + 200, "Loading the layout...", C_DIM, W);
        return;
    }
    if (side && side->pixels) picture(px, stride, side, ix, iy);
    else fill(px, stride, ix + 60, iy + 40, iw - 120, ih - 80, C_ROW);

    int order[CALLOUTS], left, n = side_callouts(art, o->view_side, order, &left);
    int cur = o->cursor[PW_SC_PAGE_VISUAL];
    const int box_w = 300, box_h = 52, top = 168, span = H - 64 - 16 - top;
    for (int column = 0; column < 2; column++) {
        int first = column ? left : 0, last = column ? n : left, m = last - first;
        if (m <= 0) continue;
        int step = span / m > 86 ? 86 : span / m;
        int y0 = top + (span - step * (m - 1) - box_h) / 2;
        int bx = column ? W - 28 - box_w : 28;
        for (int i = first; i < last; i++) {
            const Callout *k = &callouts[order[i]];
            int by = y0 + (i - first) * step, selected = i == cur;
            int ax, ay;
            if (!spot_of(side, k->spot, &ax, &ay)) {
                int lx = column ? bx : bx + box_w;
                line(px, stride, lx, by + box_h / 2, ix + ax, iy + ay, selected ? C_ACCENT : C_LINE2);
                fill(px, stride, ix + ax - 5, iy + ay - 5, 10, 10, selected ? C_ACCENT : C_TEXT);
            }
            fill(px, stride, bx, by, box_w, box_h, selected ? C_SELECTED : C_ROW);
            if (selected) fill(px, stride, column ? bx + box_w - 4 : bx, by, 4, box_h, C_ACCENT);
            char value[64];
            callout_value(c, preset, k, value, sizeof(value));
            text(px, stride, &pw_overlay_small, bx + 12, by + 19, k->label, C_DIM, bx + box_w - 8);
            text(px, stride, &pw_overlay_body, bx + 12, by + 45, value, C_TEXT, bx + box_w - 8);
        }
    }

    fill(px, stride, 0, H - 64, W, 64, C_HEADER);
    int x = 48, y = H - 24;
    if (preview) {
        x = hint(px, stride, x, y, "A", "Apply This Layout");
        x = hint(px, stride, x, y, "LB RB", "Front / Back");
        hint(px, stride, x, y, "B", "Back");
    } else {
        x = hint(px, stride, x, y, "A", "Edit");
        x = hint(px, stride, x, y, "Y", "All Settings");
        x = hint(px, stride, x, y, "LB RB", "Front / Back");
        x = hint(px, stride, x, y, "Menu", "Save");
        hint(px, stride, x, y, "...", "Close");
    }
}

void pw_sc_overlay_draw(const PwScOverlay *o, const PwScConfig *c, const PwScConfig *preview, const PwScArt *art,
                        uint32_t *px, uint32_t stride)
{
    if (o->page == PW_SC_PAGE_VISUAL) { draw_visual(o, c, o->preset, art, px, stride); return; }
    if (o->page == PW_SC_PAGE_PREVIEW) { draw_visual(o, preview, 0, art, px, stride); return; }
    Row rows[MAX_ROWS];
    const int W = PW_SC_OVERLAY_W, H = PW_SC_OVERLAY_H;
    int n = rows_of(o, c, rows);

    fill(px, stride, 0, 0, W, H, C_BG);
    fill(px, stride, 0, 0, W, 104, C_HEADER);
    fill(px, stride, 0, 104, W, 2, C_ACCENT);
    text(px, stride, &pw_overlay_title, 48, 56, "CONTROLLER SETTINGS", C_TEXT, W);
    char crumb[96];
    if (o->page == PW_SC_PAGE_HOME)
        snprintf(crumb, sizeof(crumb), "Steam Controller  -  %s", o->game);
    else if (o->page == PW_SC_PAGE_CONTROL)
        snprintf(crumb, sizeof(crumb), "Steam Controller  >  %s", pw_sc_source_label(o->source));
    else if (o->page == PW_SC_PAGE_COMMUNITY)
        snprintf(crumb, sizeof(crumb), "Community Layouts for Steam Controller  -  %s", o->game);
    else
        snprintf(crumb, sizeof(crumb), "%s  >  %s", pw_sc_source_label(o->source), pw_sc_input_label(o->input, o->source));
    text(px, stride, &pw_overlay_body, 50, 90, crumb, C_DIM, W - 48);

    int top = 130;
    if (o->page == PW_SC_PAGE_BIND) {
        /* the three lists as tabs */
        int x = 48;
        for (int k = 0; k < PW_SCI_CHOICE_CATEGORIES; k++) {
            const char *name = pw_sc_choice_category_label(k);
            int w = text_width(&pw_overlay_body, name) + 40;
            fill(px, stride, x, top, w, 40, k == o->category ? C_SELECTED : C_ROW);
            if (k == o->category) fill(px, stride, x, top + 37, w, 3, C_ACCENT);
            text(px, stride, &pw_overlay_body, x + 20, top + 28, name, k == o->category ? C_TEXT : C_DIM, W);
            x += w + 8;
        }
        top += 58;
    }
    int visible = o->page == PW_SC_PAGE_BIND ? VISIBLE_ROWS - 1 : VISIBLE_ROWS;
    int scroll = o->scroll[o->page];
    if (o->cursor[o->page] >= scroll + visible) scroll = o->cursor[o->page] - visible + 1;
    for (int r = 0; r < visible && scroll + r < n; r++) {
        const Row *row = &rows[scroll + r];
        int y = top + r * 52, selected = scroll + r == o->cursor[o->page];
        fill(px, stride, 48, y, W - 96, 48, selected ? C_SELECTED : C_ROW);
        if (selected) fill(px, stride, 48, y, 5, 48, C_ACCENT);
        int section = row->kind == ROW_COMMUNITY || row->kind == ROW_SAVE;
        if (section) fill(px, stride, 48, y - 3, W - 96, 1, C_LINE);
        text(px, stride, &pw_overlay_body, 72, y + 32, row->label, C_TEXT, W / 2 + 140);
        if (row->value[0]) {
            int vw = text_width(&pw_overlay_body, row->value);
            text(px, stride, &pw_overlay_body, W - 72 - vw, y + 32, row->value, selected ? C_TEXT : C_DIM, W - 60);
        }
    }
    if (o->page == PW_SC_PAGE_COMMUNITY && !n)
        text(px, stride, &pw_overlay_body, 72, top + 32, o->community_note[0] ? o->community_note :
             "No community layouts yet: open Playden while online to fetch them.", C_DIM, W - 72);
    /* a scroll bar when the list is longer than the screen */
    if (n > visible) {
        int track = visible * 52 - 4, bar = track * visible / n, at = track * scroll / n;
        fill(px, stride, W - 40, top, 4, track, C_ROW);
        fill(px, stride, W - 40, top + at, 4, bar, C_DIM);
    }

    fill(px, stride, 0, H - 64, W, 64, C_HEADER);
    int x = 48, y = H - 24;
    x = hint(px, stride, x, y, "A", o->page == PW_SC_PAGE_BIND ? "Choose" : o->page == PW_SC_PAGE_COMMUNITY ? "Apply" : "Select");
    x = hint(px, stride, x, y, "B", "Back");
    if (o->page == PW_SC_PAGE_CONTROL) x = hint(px, stride, x, y, "Y", "Clear");
    if (o->page == PW_SC_PAGE_COMMUNITY) x = hint(px, stride, x, y, "X", "Preview");
    if (o->page == PW_SC_PAGE_BIND) x = hint(px, stride, x, y, "LB RB", "Change List");
    else x = hint(px, stride, x, y, "< >", "Change");
    x = hint(px, stride, x, y, "Menu", "Save");
    hint(px, stride, x, y, "...", "Close");
    if (o->status[0]) {
        int sw = text_width(&pw_overlay_body, o->status);
        text(px, stride, &pw_overlay_body, W - 48 - sw, 90, o->status, C_ACCENT, W);
    } else if (o->changed) {
        int sw = text_width(&pw_overlay_body, "Unsaved changes");
        text(px, stride, &pw_overlay_body, W - 48 - sw, 90, "Unsaved changes", C_DIM, W);
    }
}
