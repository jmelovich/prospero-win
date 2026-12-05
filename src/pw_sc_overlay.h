/* SPDX-License-Identifier: LGPL-2.1-or-later */
#ifndef PW_SC_OVERLAY_H_INCLUDED
#define PW_SC_OVERLAY_H_INCLUDED
/*
 * The Steam Input overlay: controller settings over the game, opened and
 * closed with the Steam Controller's ... button, laid out as Steam's Big
 * Picture controller settings are. The pages:
 *
 *   Home      each control, the mode it runs in; templates; save or discard
 *   Control   its mode (left and right change it), what each of its inputs
 *             sends, and its settings
 *   Binding   what an input sends: gamepad, keyboard or mouse (the bumpers
 *             change the list)
 *
 * Edits change the configuration at once, so they can be tried in the game
 * after closing; Save writes it to the file the title reads. The overlay is
 * drawn into straight RGBA (R in the low byte), PW_SC_OVERLAY_W x _H, for a
 * 1080-line screen. Nothing here reads the controller or draws to the
 * screen; the title does both.
 */
#include "pw_sc_input.h"
#include <stddef.h>
#include <stdint.h>

enum { PW_SC_OVERLAY_W = 1280, PW_SC_OVERLAY_H = 800 };
enum { PW_SC_PAGE_HOME, PW_SC_PAGE_CONTROL, PW_SC_PAGE_BIND, PW_SC_PAGE_COMMUNITY, PW_SC_PAGE_VISUAL,
       PW_SC_PAGE_PREVIEW, PW_SC_PAGES };

/* The controller's picture, one per side (0 front, 1 back), as the title loaded it: straight RGBA and the anchor
 * point of each control, by the ids of SteamController-PS5's controller layouts ("a", "tpr", "l4"...). Without a
 * picture the pages draw the labels alone. */
enum { PW_SC_ART_SPOTS = 32 };
typedef struct PwScArtSide {
    const uint32_t *pixels;
    int w, h, spots;
    struct { char id[8]; int x, y; } spot[PW_SC_ART_SPOTS];
} PwScArtSide;
typedef struct PwScArt { PwScArtSide side[2]; } PwScArt;
struct PwScArt;
/* What a tick asks the title to do. */
enum { PW_SC_OVERLAY_NONE, PW_SC_OVERLAY_CLOSE, PW_SC_OVERLAY_SAVE, PW_SC_OVERLAY_DISCARD, PW_SC_OVERLAY_COMMUNITY };

/* A community layout Playden fetched (steam/controller_layout_cache.h in Playden). */
enum { PW_SC_COMMUNITY_MAX = 24 };
typedef struct PwScCommunityLayout {
    uint64_t id;
    uint32_t votes_up, votes_down;
    char title[64];
} PwScCommunityLayout;

typedef struct PwScOverlay {
    int open;
    int page;
    int cursor[PW_SC_PAGES], scroll[PW_SC_PAGES];
    int source;            /* the control the Control page shows */
    int input;             /* the input the Binding page sets */
    int category;          /* the Binding page's list */
    int preset;            /* the action set being edited */
    int changed;           /* edits not saved yet */
    int dirty;             /* the picture needs drawing again */
    uint32_t previous;     /* controls last tick */
    int repeat_dir;        /* -1 up, 1 down, 0 none, held for repeat */
    int64_t repeat_at_us, now_us;
    char game[48];
    /* the community layouts the title found, and the one picked (PW_SC_OVERLAY_COMMUNITY) */
    PwScCommunityLayout community[PW_SC_COMMUNITY_MAX];
    int community_count;
    uint64_t community_pick;
    uint64_t preview_want;     /* the community layout the Preview page shows; the title loads it */
    int view_side;             /* the controller pages: 0 front, 1 back */
    int return_page;           /* where B on the Control page goes back to */
    const struct PwScArt *art; /* the title's pictures, or NULL: the controller pages order their labels by them */
    char community_note[96];   /* why the list is empty */
    char status[64];
} PwScOverlay;

void pw_sc_overlay_init(PwScOverlay *overlay, const char *game);
void pw_sc_overlay_open(PwScOverlay *overlay);
/* One tick of the controller while the overlay is open. Edits config; returns PW_SC_OVERLAY_*. */
int pw_sc_overlay_tick(PwScOverlay *overlay, PwScConfig *config, const PwScState *state, uint32_t tick_us);
/* Draws the overlay into pixels (PW_SC_OVERLAY_W x PW_SC_OVERLAY_H, stride in pixels). */
/* preview: the layout the Preview page shows (NULL while the title has none loaded); art may be NULL. */
void pw_sc_overlay_draw(const PwScOverlay *overlay, const PwScConfig *config, const PwScConfig *preview,
                        const PwScArt *art, uint32_t *pixels, uint32_t stride);
#endif
