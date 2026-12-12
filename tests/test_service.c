/* SPDX-License-Identifier: GPL-2.0-or-later */
#include <assert.h>
#include <stdio.h>
#include "caf6_service.h"
static unsigned char pixels[128*96*2];
static const struct caf6_settings cfg={1,0,0,8,200};
static struct caf6_frame frame={0,0,0,1,0,0,pixels,128,96,256,0};
static void image(void)
{
    for(unsigned y=0;y<96;y++) for(unsigned x=0;x<128;x++) {
        pixels[(y*128+x)*2]=128;
        pixels[(y*128+x)*2+1]=128+(x/2%2 ? 50 : -50);
    }
}
static void advance(void) { frame.now_ms+=120; frame.sequence+=4; }
static struct caf6_request request(struct caf6_service *s)
{
    struct caf6_request r;
    for(int i=0;i<12;i++) { advance(); if(caf6_poll(s,&frame,&r)) return r; }
    assert(0 && "expected a drive request"); return (struct caf6_request){0,0};
}
static void start(struct caf6_service *s,unsigned mode)
{
    caf6_init(s); frame.now_ms=0; frame.sequence=0; frame.scene_epoch=0;
    frame.environment_ok=1; frame.menu_open=0; frame.recording_starting=0;
    assert(caf6_enable(s,mode,&cfg,0,0));
}
static void long_recording(void)
{
    struct caf6_service s; struct caf6_request r;
    int position=0; unsigned moves=0,segments[3]={0},near=0,error=0;
    start(&s,2);
    /* Three simulated minutes, a moving focus plane and a lens whose contrast
     * peaks at that plane. No synthetic scene reset to bypass search limits. */
    for (unsigned tick=1;tick<=9000;tick++) {
        int t=(tick/75)%20, target=t<=10 ? t : 20-t;
        int distance=position-target; if (distance<0) distance=-distance;
        near+=distance<=1; error+=distance;
        int amplitude=60-distance*4; if (amplitude<6) amplitude=6;
        for (unsigned y=0;y<96;y++) for (unsigned x=0;x<128;x++) {
            pixels[(y*128+x)*2]=128;
            pixels[(y*128+x)*2+1]=128+(x/2%2 ? amplitude : -amplitude);
        }
        frame.now_ms=tick*20; frame.sequence++;
        if (caf6_poll(&s,&frame,&r)) {
            position+=r.direction; moves++; segments[(tick-1)/3000]++;
            caf6_drive_event(&s,r.id,1,1,0,0,frame.now_ms,frame.sequence);
        }
        assert(s.mode==2 && s.fault==C6_OK);
    }
    assert(moves>40 && segments[0] && segments[1] && segments[2]);
    printf("Moving target: within one step %u/9000, total absolute error %u step-frames.\n",near,error);
    fflush(stdout);
    /* R10: 6895 samples near the target, error 9889, 231 drives. */
    assert(near>=8100 && error<8000 && moves<200);
    printf("PASS: 180-second synthetic moving-focus recording: %u moves (%u/%u/%u per minute), mode remains enabled.\n",
           moves,segments[0],segments[1],segments[2]);
}

/* The test lens changes its optical position only when the simulated motor
 * goes idle. Exercise three target reversals without informing the tracker. */
static void delayed_lens_recording(void)
{
    static const unsigned busy_ms[] = {280, 520, 900};
    static const int targets[] = {4, -3, 3, -2};
    struct caf6_service s;
    struct caf6_request r;
    unsigned release_at=0, moves=0, arrivals=0;
    int position=0, queued_direction=0;
    start(&s,2);
    for (unsigned tick=0;tick<6000;tick++) {
        unsigned segment=tick/1500;
        int target=targets[segment];
        frame.now_ms=tick*20;
        frame.sequence++;
        if (queued_direction && frame.now_ms>=release_at) {
            position+=queued_direction;
            queued_direction=0;
        }
        frame.focus_busy=queued_direction!=0;
        int distance=position-target;
        if (distance<0) distance=-distance;
        int amplitude=78-7*distance;
        if (amplitude<10) amplitude=10;
        for (unsigned y=0;y<96;y++) for (unsigned x=0;x<128;x++) {
            unsigned i=(y*128+x)*2;
            pixels[i]=128;
            pixels[i+1]=128+(x/2%2 ? amplitude : -amplitude);
        }
        if (caf6_poll(&s,&frame,&r)) {
            assert(!queued_direction);
            queued_direction=r.direction;
            release_at=frame.now_ms+busy_ms[moves%3];
            ++moves;
            caf6_drive_event(&s,r.id,1,1,0,0,frame.now_ms,frame.sequence);
        }
        if (distance<=1 && tick%1500>=1000) arrivals|=1u<<segment;
        assert(s.mode==2 && s.fault==C6_OK);
    }
    assert(arrivals==15 && moves>=10);
    frame.focus_busy=0;
    printf("PASS: delayed lens, four target holds over 120 s, %u moves, all four reached within one simulated step during the last 10 s of each hold.\n",moves);
}
static void parked_recording(void)
{
    struct caf6_service s; struct caf6_request r;
    start(&s,2);
    unsigned moves=0,after=0,first=0;
    int position=0;
    for (unsigned tick=1;tick<=400;tick++) {
        frame.now_ms=tick*40; frame.sequence++;
        frame.recording_starting=tick>=70 && tick<85;
        frame.scene_epoch=tick<70 ? 0 : tick<75 ? 1 : 2;
        int target=tick<280 ? 4 : 8;
        int d=position-target; if(d<0)d=-d;
        int amplitude=72-6*d;
        if(tick==115 || tick==116) amplitude=100;
        if(tick>=150 && tick<210) amplitude=0;
        for(unsigned y=0;y<96;y++) for(unsigned x=0;x<128;x++)
            pixels[(y*128+x)*2+1]=128+(x/2%2 ? amplitude : -amplitude);
        if (caf6_poll(&s,&frame,&r)) {
            if(tick>=70 && tick<280) after++;
            if(tick>=280 && !first) first=r.direction>0 ? 1 : 2;
            position+=r.direction; moves++;
            caf6_drive_event(&s,r.id,1,1,0,0,frame.now_ms,frame.sequence);
        }
        if(tick==69) assert(position==4 && s.control.phase==CAF_HOLD);
    }
    printf("Record start, 2-frame highlight, 60 flat frames: %u unwanted moves, mode %u, fault %d, final position %d/8, total moves %u.\n",
           after,s.mode,s.fault,position,moves);
    fflush(stdout);
    assert(after==0 && first==1 && position==8 && s.mode==2 && s.fault==C6_OK);
}
int main(void)
{
    long_recording();
    delayed_lens_recording();
    parked_recording();
    image(); struct caf6_service s; struct caf6_request r;
    caf6_init(&s); assert(s.phase==C6_OFF && !s.mode);
    for(int i=0;i<20;i++) { advance(); assert(!caf6_poll(&s,&frame,&r)); }
    start(&s,1);
    for(int i=0;i<30;i++) { advance(); assert(!caf6_poll(&s,&frame,&r)); }
    assert(s.score>0 && s.budget.used==0);
    start(&s,2); r=request(&s); uint32_t id=r.id;
    assert(r.direction==1 && s.phase==C6_WAIT_DRIVE);
    assert(!caf6_enable(&s,2,&cfg,frame.now_ms,frame.sequence));
    advance(); assert(!caf6_poll(&s,&frame,&r));
    caf6_drive_event(&s,id+1,1,1,0,0,frame.now_ms,frame.sequence);
    assert(s.phase==C6_WAIT_DRIVE); /* late/unowned event ignored */
    caf6_drive_event(&s,id,0,1,0,0,frame.now_ms,frame.sequence);
    assert(s.phase==C6_WAIT_DRIVE); /* DONE without ACK not enough */
    caf6_drive_event(&s,id,1,0,0,0,frame.now_ms,frame.sequence);
    assert(s.phase==C6_SETTLE);
    advance(); assert(!caf6_poll(&s,&frame,&r) && s.phase==C6_SETTLE);
    advance(); assert(!caf6_poll(&s,&frame,&r) && s.phase==C6_SAMPLE);
    advance(); assert(!caf6_poll(&s,&frame,&r)); /* no pre-motion filter samples */
    start(&s,2); r=request(&s);
    uint32_t issued=frame.now_ms;
    frame.now_ms+=80;
    caf6_drive_event(&s,r.id,1,1,0,0,frame.now_ms,frame.sequence);
    for (unsigned j=0;j<4;j++) {
        frame.focus_busy=!(j%2);
        frame.now_ms+=80; frame.sequence++;
        assert(!caf6_poll(&s,&frame,&r) && s.phase==C6_SETTLE);
    }
    assert(s.drive_ms==frame.now_ms-issued);
    start(&s,2); request(&s); frame.now_ms+=1500;
    assert(!caf6_poll(&s,&frame,&r) && s.fault==C6_TIMEOUT && s.lockout);
    caf6_stop(&s); assert(!caf6_enable(&s,2,&cfg,frame.now_ms,frame.sequence));
    start(&s,2); r=request(&s); frame.now_ms+=1500;
    caf6_drive_event(&s,r.id,1,1,0,0,frame.now_ms,frame.sequence);
    assert(s.phase==C6_FAULT && s.fault==C6_TIMEOUT && s.lockout);
    start(&s,2); r=request(&s);
    caf6_drive_event(&s,r.id,1,1,0,0,frame.now_ms,frame.sequence);
    frame.now_ms+=200; frame.sequence--;
    assert(!caf6_poll(&s,&frame,&r) && s.fault==C6_STALE);
    start(&s,2); advance(); assert(!caf6_poll(&s,&frame,&r));
    frame.sequence--;
    assert(!caf6_poll(&s,&frame,&r) && s.fault==C6_STALE);
    start(&s,2); frame.now_ms=UINT32_MAX-250; frame.sequence=UINT32_MAX-8;
    assert(caf6_enable(&s,2,&cfg,frame.now_ms,frame.sequence));
    r=request(&s); assert(s.phase==C6_WAIT_DRIVE); /* unsigned counters wrap normally */
    start(&s,2); r=request(&s); id=r.id; caf6_stop(&s);
    caf6_drive_event(&s,id,1,1,0,0,frame.now_ms,frame.sequence);
    assert(s.phase==C6_OFF && s.lockout);
    assert(!caf6_enable(&s,2,&cfg,frame.now_ms,frame.sequence));
    start(&s,2); frame.now_ms=1000;
    assert(!caf6_poll(&s,&frame,&r) && s.fault==C6_STALE);
    start(&s,2); frame.menu_open=1;
    for(int i=0;i<30;i++) { advance(); assert(!caf6_poll(&s,&frame,&r)); }
    assert(s.budget.used==0); frame.menu_open=0;
    advance(); assert(!caf6_poll(&s,&frame,&r));
    /* Both kinds of intentional pause can exceed the stale-frame timeout
     * after completion, but must never extend a live motor deadline. */
    for (int menu=0;menu<2;menu++) {
        start(&s,2); r=request(&s);
        caf6_drive_event(&s,r.id,1,1,0,0,frame.now_ms,frame.sequence);
        frame.menu_open=menu; frame.recording_starting=!menu;
        for (int i=0;i<30;i++) {
            frame.now_ms+=120;
            assert(!caf6_poll(&s,&frame,&r));
            assert(s.mode==2 && s.phase==C6_SETTLE);
        }
        frame.menu_open=frame.recording_starting=0;
        r=request(&s); assert(r.id && s.mode==2);
        frame.menu_open=menu; frame.recording_starting=!menu;
        frame.now_ms+=1500;
        assert(!caf6_poll(&s,&frame,&r) && s.fault==C6_TIMEOUT);
    }
    /* Exhausted budget throttles without inventing a move or locking out.
     * Once the sliding window expires the pending search can continue. */
    start(&s,2); s.budget.used=40;
    for (int i=0;i<200;i++) {
        advance(); assert(!caf6_poll(&s,&frame,&r));
        assert(s.mode==2 && s.phase==C6_SAMPLE && !s.control.moves);
    }
    frame.now_ms=30000;
    r=request(&s); assert(r.id && s.control.moves==1);
    start(&s,2); frame.environment_ok=0; advance();
    assert(!caf6_poll(&s,&frame,&r) && s.fault==C6_MODE);
    start(&s,2); r=request(&s);
    caf6_drive_event(&s,r.id,1,1,0,1,frame.now_ms,frame.sequence);
    assert(s.fault==C6_LIMIT && s.mode==0);
    start(&s,2);
    for(unsigned i=0;i<sizeof(pixels);i++) pixels[i]=0;
    for(int i=0;i<25;i++) { advance(); assert(!caf6_poll(&s,&frame,&r)); }
    assert(s.fault==C6_IMAGE);
    struct caf6_settings bad=cfg; bad.settle_ms=0;
    caf6_init(&s); assert(!caf6_enable(&s,2,&bad,0,0));
    puts("PASS: OFF/Observe no movement; bounded requests; ACK+DONE ownership; settle; stale frames; driver timeout; late completion timeout; frame reset; counter wrap; cancellation lockout; menu pause; invalid mode; lens limit; dark image; invalid config.");
    puts("Synthetic service tests only. No Canon adapter, boot, menu or camera test.");
    return 0;
}
