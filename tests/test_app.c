/* SPDX-License-Identifier: GPL-2.0-or-later */
#include <assert.h>
#include <stdio.h>
#include "caf6_app.h"
static unsigned char pixels[128*96*2];
static const struct caf6_settings cfg={1,0,0,8,200};
static unsigned calls;
static int result;
static int send(void *context, int direction)
{
    assert(context==&calls && (direction==1 || direction==-1));
    calls++;
    return result;
}
static struct caf6_frame f;
static void start(struct caf6_app *a, unsigned mode)
{
    caf6_app_init(a); calls=0; result=0;
    f=(struct caf6_frame){0,0,0,1,0,0,pixels,128,96,256,0};
    assert(caf6_app_select(a,mode,&cfg,0,0));
}
static int tick(struct caf6_app *a)
{
    f.now_ms+=120; f.sequence+=4;
    return caf6_app_tick(a,&f,1,send,&calls);
}
static void request(struct caf6_app *a)
{
    for (unsigned i=0; i<15; i++) if (tick(a)) return;
    assert(0 && "missing request");
}
static void event(struct caf6_app *a, unsigned prop, unsigned value, unsigned size)
{
    caf6_app_property(a,prop,value,size,f.now_ms,f.sequence);
}
int main(void)
{
    for(unsigned y=0;y<96;y++) for(unsigned x=0;x<128;x++) {
        pixels[(y*128+x)*2]=128;
        pixels[(y*128+x)*2+1]=128+(x/2%2 ? 50 : -50);
    }
    struct caf6_app a;
    start(&a,0); for(unsigned i=0;i<30;i++) assert(!tick(&a)); assert(calls==0);
    start(&a,1); for(unsigned i=0;i<30;i++) assert(!tick(&a)); assert(calls==0);
    start(&a,2); request(&a); assert(calls==1);
    event(&a,0x80050013,a.command,4); assert(a.drive_owned);
    event(&a,0x80050002,0,4); assert(a.service.phase==C6_SETTLE);
    assert(!tick(&a) && calls==1);
    start(&a,2); request(&a); event(&a,0x80050002,0,4);
    assert(a.error==A6_PROTOCOL && a.service.lockout && !a.service.mode);
    assert(caf6_app_select(&a,0,&cfg,f.now_ms,f.sequence));
    assert(!caf6_app_select(&a,2,&cfg,f.now_ms,f.sequence));
    start(&a,2); request(&a); event(&a,0x80050013,0x8001,4);
    assert(a.error==A6_PROTOCOL && calls==1);
    start(&a,2); request(&a); event(&a,0x80050013,a.command,2);
    assert(a.error==A6_PROTOCOL);
    start(&a,2); request(&a); unsigned command=a.command;
    event(&a,0x80050013,command,4); event(&a,0x80050013,command,4);
    assert(a.error==A6_PROTOCOL);
    start(&a,2); request(&a); event(&a,0x80050013,a.command,4);
    event(&a,0x80050002,0x1000,4); assert(a.service.phase==C6_FAULT);
    start(&a,2); request(&a); f.now_ms+=1500;
    event(&a,0x80050013,a.command,4); assert(a.service.fault==C6_TIMEOUT);
    start(&a,2); request(&a);
    assert(caf6_app_select(&a,0,&cfg,f.now_ms,f.sequence));
    event(&a,0x80050002,0,4); assert(!a.service.mode && a.service.lockout);
    start(&a,2); assert(!caf6_app_tick(&a,&f,0,send,&calls));
    assert(a.error==A6_CONFLICT && calls==0);
    start(&a,2); result=5; for(unsigned i=0;i<15;i++) tick(&a);
    assert(a.error==A6_TRANSPORT && calls==1);
    start(&a,2); event(&a,0x80050002,0,4); assert(a.error==A6_CONFLICT);
    start(&a,0);
    assert(caf6_app_menu_request(&a,0,0,0)==0);
    assert(caf6_app_menu_request(&a,5,0,0)==1 && a.service.mode==1);
    assert(caf6_app_menu_request(&a,10,0,0)==1 && a.service.mode==2);
    request(&a);
    assert(caf6_app_menu_request(&a,13,f.now_ms,f.sequence)==-1);
    assert(a.service.mode==2 && a.menu_word==13);
    assert(caf6_app_menu_request(&a,13,f.now_ms,f.sequence)==0);
    assert(caf6_app_menu_request(&a,16,f.now_ms,f.sequence)==1 && !a.service.mode);
    assert(caf6_app_menu_request(&a,22,f.now_ms,f.sequence)==-1);
    assert(caf6_app_menu_request(&a,22,f.now_ms,f.sequence)==0);
    assert(!a.service.mode && a.service.lockout);
    start(&a,0);
    assert(caf6_app_menu_request(&a,7,0,0)==-1 && !a.service.mode);
    assert(caf6_app_menu_request(&a,1,0,0)==-1); /* reused generation */
    assert(caf6_app_menu_request(&a,0xfffffffd,0,0)==-1); /* old generation */
    a.menu_word=0xfffffffc;
    assert(caf6_app_menu_request(&a,0,0,0)==1); /* normal wrap */
    assert(caf6_app_menu_request(&a,5,0,0)==1 && a.service.mode==1);
    puts("PASS: app OFF/observe, dispatch, ordered ACK/DONE, duplicate/mismatch/length rejection, timeout, motor error, stop lockout, foreign AF, ownership interlock and transport error.");
    puts("Serialized software integration only; no Canon GUI, frame adapter or real lens test.");
    puts("PASS: native-menu mailbox mode changes, duplicate/stale requests, generation wrap, busy rejection without delayed retry and stop lockout.");
    return 0;
}
