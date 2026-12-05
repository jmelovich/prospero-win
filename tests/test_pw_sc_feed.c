/* SPDX-License-Identifier: LGPL-2.1-or-later */
#include "../native/pw_sc_feed.h"
#include <assert.h>
#include <errno.h>
#include <string.h>

/* A fake loopback: what the title sent, and bytes queued for it to read. */
static int refuse, connects, closes;
static char sent[512];static size_t sent_len;
static uint8_t inbox[1024];static size_t inbox_len,inbox_at;static int peer_closed;
static int fake_connect(uint16_t port){assert(port==PW_SC_FEED_PORT);if(refuse)return -1;connects++;return 5;}
static ssize_t fake_send(int fd,const void *d,size_t n)
{assert(fd==5);assert(sent_len+n<sizeof(sent));memcpy(sent+sent_len,d,n);sent_len+=n;sent[sent_len]=0;return (ssize_t)n;}
static ssize_t fake_recv(int fd,void *d,size_t n)
{
    assert(fd==5);
    if(inbox_at==inbox_len){if(peer_closed)return 0;errno=EAGAIN;return -1;}
    size_t k=inbox_len-inbox_at;if(k>n)k=n;if(k>7)k=7; /* arrive in pieces */
    memcpy(d,inbox+inbox_at,k);inbox_at+=k;return (ssize_t)k;
}
static int fake_close(int fd){assert(fd==5);closes++;return 0;}
static const PwScFeedOps ops={fake_connect,fake_send,fake_recv,fake_close};

static void queue(const void *d,size_t n){memcpy(inbox+inbox_len,d,n);inbox_len+=n;}
static void put16(uint8_t *p,uint16_t v){p[0]=(uint8_t)v;p[1]=(uint8_t)(v>>8);}
static void put32(uint8_t *p,uint32_t v){put16(p,(uint16_t)v);put16(p+2,(uint16_t)(v>>16));}
static void queue_frame(uint32_t seq,uint32_t controls,uint8_t flags,int16_t lx,int16_t ly,int16_t rt)
{
    uint8_t f[PW_SC_FEED_FRAME];memset(f,0,sizeof(f));
    put32(f,PW_SC_FEED_MAGIC);put32(f+4,seq);put32(f+12,controls);
    put16(f+18,(uint16_t)rt);put16(f+20,(uint16_t)lx);put16(f+22,(uint16_t)ly);f[40]=flags;
    queue(f,sizeof(f));
}

int main(void)
{
    PwScFeed feed;
    pw_sc_feed_init(&feed,&ops,"FAKE78002");

    /* No payload: refused, retried only after the back-off. */
    refuse=1;
    assert(!pw_sc_feed_poll(&feed,1,0));
    refuse=0;
    assert(!pw_sc_feed_poll(&feed,1,PW_SC_FEED_RETRY_MS-1) && !connects);
    assert(!pw_sc_feed_poll(&feed,1,PW_SC_FEED_RETRY_MS) && connects==1);
    assert(!strcmp(sent,"HELLO 1 FAKE78002\nFOCUS 1\n"));

    /* Greeting, then a frame that says the title owns the controller. */
    int64_t t=PW_SC_FEED_RETRY_MS+10;
    queue("OK 1 64\n",8);
    queue_frame(1,(1u<<PW_SC_A)|(1u<<PW_SC_MENU),PW_SC_FEED_ACTIVE|PW_SC_FEED_LINK,32767,32767,32767);
    assert(pw_sc_feed_poll(&feed,1,t));
    assert(feed.frame.seq==1 && feed.frames==1);

    PwPadPs5Data pad;memset(&pad,0,sizeof(pad));pad.connected_count=3;pad.timestamp=99;
    pw_sc_feed_to_pad(&feed.frame,&pad);
    assert(pad.connected==1 && pad.connected_count==3 && pad.timestamp==99);
    assert(pad.buttons==(0x4000u|0x0008u|0x0200u)); /* Cross, Options, R2 digital */
    assert(pad.r2==255 && pad.l2==0);
    assert(pad.left_stick.x==255 && pad.left_stick.y==0); /* full right, full up */

    /* Stale: the pad again until a new frame comes. */
    assert(!pw_sc_feed_poll(&feed,1,t+PW_SC_FEED_STALE_MS+1));

    /* Focus lost (a system menu): reported at once, and never active. */
    sent_len=0;
    queue_frame(2,0,PW_SC_FEED_ACTIVE|PW_SC_FEED_LINK,0,0,0);
    assert(!pw_sc_feed_poll(&feed,0,t+200));
    assert(!strcmp(sent,"FOCUS 0\n"));
    sent_len=0;
    assert(!pw_sc_feed_poll(&feed,0,t+200+PW_SC_FEED_PING_MS));
    assert(!strcmp(sent,"PING\n"));

    /* The payload released it (PS pressed): frames without ACTIVE. */
    queue_frame(3,0,PW_SC_FEED_LINK,0,0,0);
    assert(!pw_sc_feed_poll(&feed,1,t+600));

    /* Garbage before a frame is skipped. */
    queue("xyz",3);
    queue_frame(4,0,PW_SC_FEED_ACTIVE,0,0,0);
    assert(pw_sc_feed_poll(&feed,1,t+700) && feed.frame.seq==4 && feed.resyncs==3);

    /* The payload goes away: closed, nothing active, reconnects after the back-off. */
    peer_closed=1;
    assert(!pw_sc_feed_poll(&feed,1,t+800) && closes==1 && feed.fd<0);
    peer_closed=0;inbox_len=inbox_at=0;
    assert(!pw_sc_feed_poll(&feed,1,t+801) && connects==1);
    assert(!pw_sc_feed_poll(&feed,1,t+800+PW_SC_FEED_RETRY_MS) && connects==2);

    /* A wrong greeting is refused. */
    queue("NO\n",3);
    assert(!pw_sc_feed_poll(&feed,1,t+900+PW_SC_FEED_RETRY_MS) && closes==2);

    /* No title id, no feed. */
    PwScFeed none;pw_sc_feed_init(&none,&ops,"");
    assert(!pw_sc_feed_poll(&none,1,1000000) && connects==2);
    return 0;
}
