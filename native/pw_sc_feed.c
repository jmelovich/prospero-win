/* SPDX-License-Identifier: LGPL-2.1-or-later */
#define _POSIX_C_SOURCE 200809L
#include "pw_sc_feed.h"
#include <errno.h>
#include <stdio.h>
#include <string.h>

#ifndef PW_SC_FEED_HOST_TEST
#include <arpa/inet.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>

static int platform_connect(uint16_t port)
{
    int fd = socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) return -1;
    struct sockaddr_in a;
    memset(&a, 0, sizeof(a));
    a.sin_family = AF_INET;
    a.sin_port = htons(port);
    a.sin_addr.s_addr = htonl(0x7f000001u); /* 127.0.0.1 */
    /* Loopback connects at once or is refused at once; only then go non-blocking. */
    if (connect(fd, (struct sockaddr *)&a, sizeof(a)) != 0) { close(fd); return -1; }
    int flags = fcntl(fd, F_GETFL, 0);
    if (flags < 0 || fcntl(fd, F_SETFL, flags | O_NONBLOCK) != 0) { close(fd); return -1; }
    return fd;
}
static ssize_t platform_send(int fd, const void *d, size_t n)
{
#ifdef MSG_NOSIGNAL
    return send(fd, d, n, MSG_NOSIGNAL);
#else
    return send(fd, d, n, 0);
#endif
}
static ssize_t platform_recv(int fd, void *d, size_t n) { return recv(fd, d, n, 0); }
static int platform_close(int fd) { return close(fd); }
#endif

int pw_sc_feed_platform_ops(PwScFeedOps *ops)
{
    if (!ops) return -1;
#ifdef PW_SC_FEED_HOST_TEST
    memset(ops, 0, sizeof(*ops));
    return -1;
#else
    *ops = (PwScFeedOps){platform_connect, platform_send, platform_recv, platform_close};
    return 0;
#endif
}

void pw_sc_feed_init(PwScFeed *f, const PwScFeedOps *ops, const char *title)
{
    memset(f, 0, sizeof(*f));
    f->ops = *ops;
    f->fd = -1;
    snprintf(f->title, sizeof(f->title), "%s", title ? title : "");
}

static void drop(PwScFeed *f, int64_t now_ms)
{
    if (f->fd >= 0) { f->ops.close(f->fd); f->drops++; }
    f->fd = -1;
    f->greeted = 0;
    f->used = 0;
    f->have_frame = 0;
    f->queued = 0;
    f->next_connect_ms = now_ms + PW_SC_FEED_RETRY_MS;
}

static int say(PwScFeed *f, const char *line)
{
    size_t n = strlen(line);
    return f->ops.send(f->fd, line, n) == (ssize_t)n ? 0 : -1;
}

static uint16_t u16(const uint8_t *p) { return (uint16_t)(p[0] | p[1] << 8); }
static uint32_t u32(const uint8_t *p) { return u16(p) | (uint32_t)u16(p + 2) << 16; }

int pw_sc_feed_decode(const uint8_t b[PW_SC_FEED_FRAME], PwScFeedFrame *o)
{
    if (u32(b) != PW_SC_FEED_MAGIC) return -1;
    o->seq = u32(b + 4);
    o->t_ms = u32(b + 8);
    o->controls = u32(b + 12);
    o->lt = (int16_t)u16(b + 16);
    o->rt = (int16_t)u16(b + 18);
    o->lx = (int16_t)u16(b + 20);
    o->ly = (int16_t)u16(b + 22);
    o->rx = (int16_t)u16(b + 24);
    o->ry = (int16_t)u16(b + 26);
    o->lpad_x = (int16_t)u16(b + 28);
    o->lpad_y = (int16_t)u16(b + 30);
    o->rpad_x = (int16_t)u16(b + 32);
    o->rpad_y = (int16_t)u16(b + 34);
    o->lpad_pressure = u16(b + 36);
    o->rpad_pressure = u16(b + 38);
    o->flags = b[40];
    o->touch = b[41];
    o->imu_ts = u32(b + 44);
    for (int i = 0; i < 3; i++) {
        o->accel[i] = (int16_t)u16(b + 48 + 2 * i);
        o->gyro[i] = (int16_t)u16(b + 54 + 2 * i);
    }
    return 0;
}

/* Reads what arrived: first the "OK 1 64" line, then whole frames. A frame without the magic is a stream that lost
 * its place (the payload drops a frame it cannot send whole); skip a byte at a time to the next magic. */
static int drain(PwScFeed *f, int64_t now_ms)
{
    for (;;) {
        ssize_t got = f->ops.recv(f->fd, f->buf + f->used, sizeof(f->buf) - f->used);
        if (got == 0) return -1;
        if (got < 0) return errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR ? 0 : -1;
        f->used += (size_t)got;
        size_t at = 0;
        if (!f->greeted) {
            uint8_t *nl = memchr(f->buf, '\n', f->used);
            if (!nl) {
                if (f->used >= 32) return -1;
                continue;
            }
            if (nl - f->buf < 4 || memcmp(f->buf, "OK 1", 4) != 0) return -1;
            f->greeted = 1;
            at = (size_t)(nl - f->buf) + 1;
        }
        while (f->used - at >= PW_SC_FEED_FRAME) {
            PwScFeedFrame frame;
            if (pw_sc_feed_decode(f->buf + at, &frame) != 0) { at++; f->resyncs++; continue; }
            f->frame = frame;
            f->have_frame = 1;
            if (f->queued == sizeof(f->queue) / sizeof(f->queue[0])) {
                memmove(f->queue, f->queue + 1, (f->queued - 1) * sizeof(f->queue[0]));
                f->queued--;
            }
            f->queue[f->queued++] = frame;
            f->frame_ms = now_ms;
            f->frames++;
            at += PW_SC_FEED_FRAME;
        }
        memmove(f->buf, f->buf + at, f->used - at);
        f->used -= at;
    }
}

int pw_sc_feed_poll(PwScFeed *f, int focused, int64_t now_ms)
{
    if (!f->ops.connect_loopback || !f->title[0]) return 0;
    if (f->fd < 0) {
        if (now_ms < f->next_connect_ms) return 0;
        f->fd = f->ops.connect_loopback(PW_SC_FEED_PORT);
        if (f->fd < 0) { f->next_connect_ms = now_ms + PW_SC_FEED_RETRY_MS; return 0; }
        f->connects++;
        char hello[40];
        snprintf(hello, sizeof(hello), "HELLO 1 %s\nFOCUS %d\n", f->title, focused ? 1 : 0);
        if (say(f, hello) != 0) { drop(f, now_ms); return 0; }
        f->focus_sent = focused ? 1 : 0;
        f->next_ping_ms = now_ms + PW_SC_FEED_PING_MS;
    }
    if ((focused ? 1 : 0) != f->focus_sent) {
        if (say(f, focused ? "FOCUS 1\n" : "FOCUS 0\n") != 0) { drop(f, now_ms); return 0; }
        f->focus_sent = focused ? 1 : 0;
        f->next_ping_ms = now_ms + PW_SC_FEED_PING_MS;
    } else if (now_ms >= f->next_ping_ms) {
        if (say(f, "PING\n") != 0) { drop(f, now_ms); return 0; }
        f->next_ping_ms = now_ms + PW_SC_FEED_PING_MS;
    }
    if (drain(f, now_ms) != 0) { drop(f, now_ms); return 0; }
    return focused && f->have_frame && (f->frame.flags & PW_SC_FEED_ACTIVE) && now_ms - f->frame_ms <= PW_SC_FEED_STALE_MS;
}

void pw_sc_feed_close(PwScFeed *f)
{
    if (f->fd >= 0) f->ops.close(f->fd);
    f->fd = -1;
}

static uint8_t axis(int16_t v, int flip)
{
    int u = ((flip ? -(int)v : (int)v) + 32768) >> 8;   /* centre stays 128 */
    return (uint8_t)(u > 255 ? 255 : u);
}
static uint8_t trigger(int16_t v) { return (uint8_t)(v <= 0 ? 0 : v >= 32767 ? 255 : v >> 7); }

void pw_sc_feed_to_pad(const PwScFeedFrame *fr, PwPadPs5Data *o)
{
    static const struct { uint8_t control; uint32_t button; } map[] = {
        {PW_SC_A, 0x4000}, {PW_SC_B, 0x2000}, {PW_SC_X, 0x8000}, {PW_SC_Y, 0x1000},
        {PW_SC_LB, 0x0400}, {PW_SC_RB, 0x0800}, {PW_SC_L3, 0x0002}, {PW_SC_R3, 0x0004},
        {PW_SC_DUP, 0x0010}, {PW_SC_DRIGHT, 0x0020}, {PW_SC_DDOWN, 0x0040}, {PW_SC_DLEFT, 0x0080},
        {PW_SC_MENU, 0x0008}, {PW_SC_VIEW, PW_PAD_PS5_TOUCHPAD},
    };
    const uint8_t generation = o->connected_count;
    const uint64_t timestamp = o->timestamp;
    memset(o, 0, sizeof(*o));
    o->connected = 1;
    o->connected_count = generation;
    o->timestamp = timestamp;
    for (size_t i = 0; i < sizeof(map) / sizeof(map[0]); i++)
        if (fr->controls & (1u << map[i].control)) o->buttons |= map[i].button;
    o->l2 = trigger(fr->lt);
    o->r2 = trigger(fr->rt);
    if (o->l2 > 16) o->buttons |= 0x0100;
    if (o->r2 > 16) o->buttons |= 0x0200;
    o->left_stick.x = axis(fr->lx, 0);
    o->left_stick.y = axis(fr->ly, 1);
    o->right_stick.x = axis(fr->rx, 0);
    o->right_stick.y = axis(fr->ry, 1);
    o->quaternion[3] = 1.0f;
    o->acceleration[1] = 1.0f;
    if (fr->touch & 0x02) { /* the right pad as the touchpad's first finger */
        o->touch_data.fingers = 1;
        o->touch_data.touch[0].x = (uint16_t)((((int)fr->rpad_x + 32768) * 1919) / 65535);
        o->touch_data.touch[0].y = (uint16_t)(((32767 - (int)fr->rpad_y) * 1069) / 65535);
    }
}

size_t pw_sc_feed_take(PwScFeed *f, PwScFeedFrame *out, size_t max)
{
    size_t n = f->queued < max ? f->queued : max;
    memcpy(out, f->queue + (f->queued - n), n * sizeof(*out));
    f->queued = 0;
    return n;
}
