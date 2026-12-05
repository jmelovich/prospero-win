/* SPDX-License-Identifier: LGPL-2.1-or-later */
#ifndef PW_SC_FEED_H
#define PW_SC_FEED_H
/* Client for SteamController-PS5's raw feed (its docs/RAW_FEED.md): a payload that turns a Steam Controller into a
 * virtual DualSense also streams the controller's own reports on 127.0.0.1:8091. While the title has focus the
 * payload hands the controller to it: the virtual DualSense goes neutral (PS still works) and every frame says
 * ACTIVE. The title then reads the controller from the frames instead of the pad. Without the payload nothing
 * connects and the pad works as before. */
#include "pw_pad_ps5.h"
#include <stddef.h>
#include <stdint.h>
#include <sys/types.h>

enum {
    PW_SC_FEED_PORT = 8091,
    PW_SC_FEED_FRAME = 64,
    PW_SC_FEED_RETRY_MS = 2000, /* between connection attempts */
    PW_SC_FEED_PING_MS = 250,   /* the payload drops a client silent for 1 s */
    PW_SC_FEED_STALE_MS = 250,  /* a newer frame than this, or the pad again (the payload resends every 20 ms) */
};
#define PW_SC_FEED_MAGIC 0x31464353u /* "SCF1" */
enum { PW_SC_FEED_ACTIVE = 0x01, PW_SC_FEED_LINK = 0x02, PW_SC_FEED_IMU = 0x04 };

/* Steam Controller controls, the frame's bit positions. */
enum {
    PW_SC_A, PW_SC_B, PW_SC_X, PW_SC_Y, PW_SC_LB, PW_SC_RB, PW_SC_LT, PW_SC_RT, PW_SC_L3, PW_SC_R3,
    PW_SC_DUP, PW_SC_DDOWN, PW_SC_DLEFT, PW_SC_DRIGHT, PW_SC_VIEW, PW_SC_MENU, PW_SC_STEAM, PW_SC_QAM,
    PW_SC_L4, PW_SC_L5, PW_SC_R4, PW_SC_R5, PW_SC_LPAD_CLICK, PW_SC_RPAD_CLICK,
};

/* One decoded frame. */
typedef struct PwScFeedFrame {
    uint32_t seq, t_ms, controls;
    int16_t lt, rt, lx, ly, rx, ry, lpad_x, lpad_y, rpad_x, rpad_y;
    uint16_t lpad_pressure, rpad_pressure;
    uint8_t flags, touch;
    uint32_t imu_ts;
    int16_t accel[3], gyro[3];
} PwScFeedFrame;

/* The socket calls, so the host test can stand in for them. connect_loopback returns a non-blocking connected fd
 * or <0; send and recv are send(2)/recv(2) on it (-1 with EAGAIN when nothing is ready). */
typedef struct PwScFeedOps {
    int (*connect_loopback)(uint16_t port);
    ssize_t (*send)(int fd, const void *data, size_t size);
    ssize_t (*recv)(int fd, void *data, size_t size);
    int (*close)(int fd);
} PwScFeedOps;

typedef struct PwScFeed {
    PwScFeedOps ops;
    char title[16];
    int fd, greeted, focus_sent;
    int64_t next_connect_ms, next_ping_ms, frame_ms;
    uint8_t buf[512];
    size_t used;
    PwScFeedFrame frame;
    int have_frame;
    /* every frame since the last pw_sc_feed_take, oldest first; the oldest go when it is full */
    PwScFeedFrame queue[64];
    size_t queued;
    uint64_t connects, frames, resyncs, drops;
} PwScFeed;

int pw_sc_feed_platform_ops(PwScFeedOps *ops);
void pw_sc_feed_init(PwScFeed *feed, const PwScFeedOps *ops, const char *title);
/* Connects, greets, reports focus, pings and reads every frame that arrived. Returns 1 when the newest frame says
 * the title owns the controller and is fresh, 0 otherwise. Never blocks. */
int pw_sc_feed_poll(PwScFeed *feed, int focused, int64_t now_ms);
void pw_sc_feed_close(PwScFeed *feed);
/* Moves the frames that came since the last call into out (oldest first) and returns how many. A press and release
 * between two of the title's ticks are both there. */
size_t pw_sc_feed_take(PwScFeed *feed, PwScFeedFrame *out, size_t max);

int pw_sc_feed_decode(const uint8_t frame[PW_SC_FEED_FRAME], PwScFeedFrame *out);
/* The frame as a DualSense sample, one to one (Steam's own layout, no remapping): face buttons, bumpers, triggers,
 * sticks, d-pad, Menu as Options, View as the touchpad's click, the right pad as touch. Create, the back grips and
 * the ... button send nothing. */
void pw_sc_feed_to_pad(const PwScFeedFrame *frame, PwPadPs5Data *out);

#endif
