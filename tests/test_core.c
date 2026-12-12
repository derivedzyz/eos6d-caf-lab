/* SPDX-License-Identifier: GPL-2.0-or-later */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "caf_core.h"

static unsigned peak(int position, int target)
{
    int d = abs(position-target);
    return d < 20 ? 10000 - 400*d : 1000;
}
static void track(int start, int target)
{
    struct caf_control c;
    caf_reset(&c);
    int p = start, commands = 0;
    for (int i=0; i<80; i++) {
        int cmd = caf_decide(&c,peak(p,target),8);
        assert(abs(cmd)<=1); p += cmd; commands += !!cmd;
        assert(c.phase != CAF_FAULT);
    }
    assert(p == target && c.phase == CAF_HOLD && commands < 24);
    /* Target then moves in the opposite direction; monitor must reacquire. */
    target -= 4;
    for (int i=0; i<80; i++) p += caf_decide(&c,peak(p,target),8);
    assert(p == target && c.phase == CAF_HOLD);
}
static void controller_tests(void)
{
    track(0,5); track(0,-5);
    struct caf_control c; caf_reset(&c);
    for(int i=0;i<100;i++) caf_decide(&c,10000+(i%3)*10,8);
    assert(c.phase==CAF_HOLD && c.moves<=3);
    for(int i=0;i<2;i++) assert(caf_decide(&c,8000,8)==0);
    assert(caf_decide(&c,10000,8)==0); /* transient loss does not restart */
    assert(c.loss==0);
    caf_reset(&c);
    unsigned s=100;
    for(int i=0;i<100;i++) { caf_decide(&c,s,8); s+=100; }
    assert(c.phase==CAF_FAULT && c.moves==25);
    assert(caf_decide(&c,20000,8)==0);
    caf_reset(&c);
    assert(caf_decide(&c,0,8)==0 && c.warm==0);
    for(int i=0;i<10;i++) caf_decide(&c,UINT32_MAX,8);
    assert(c.phase==CAF_HOLD);
    assert(caf_decide(&c,UINT32_MAX-100,8)==0);
}
static void fill(unsigned char *p,int w,int h,int pitch,int axis,int contrast)
{
    memset(p,0xEE,(size_t)pitch*h);
    for(int y=0;y<h;y++) for(int x=0;x<w;x++) {
        int t=(axis ? y : x)/2;
        p[y*pitch+2*x]=128;
        p[y*pitch+2*x+1]=128+(t%2 ? contrast : -contrast);
    }
}
static void metric_tests(void)
{
    enum {W=320,H=240,P=W*2+32};
    unsigned char *p=malloc(P*H),*packed=malloc(W*2*H); assert(p && packed);
    int mean=0;
    fill(p,W,H,P,0,60);
    unsigned sharp=caf_metric(p,W,H,P,&mean); assert(sharp>1000 && mean==128);
    fill(packed,W,H,W*2,0,60);
    assert(sharp==caf_metric(packed,W,H,W*2,&mean));
    fill(p,W,H,P,1,60); assert(sharp==caf_metric(p,W,H,P,&mean));
    fill(p,W,H,P,0,10); assert(caf_metric(p,W,H,P,&mean)<sharp);
    fill(p,W,H,P,0,0); assert(caf_metric(p,W,H,P,&mean)==0);
    memset(p,0,P*H); assert(caf_metric(p,W,H,P,&mean)==0);
    memset(p,255,P*H); assert(caf_metric(p,W,H,P,&mean)==0);
    assert(caf_metric(NULL,W,H,P,&mean)==0);
    assert(caf_metric(p,W,H,100,&mean)==0);
    assert(caf_metric(p,4096,H,P,&mean)==0);
    assert(caf_metric(p,W,32,P,&mean)==0);
    assert(caf_metric(p,W,H,P,NULL)==0);
    assert(caf_metric_region(p,W,H,P,&mean,5,0)==0);
    /* Every selectable region/size, including minimum odd dimensions. */
    for(int region=0;region<5;region++) for(int small=0;small<2;small++) {
        fill(p,W,H,P,0,60);
        assert(caf_metric_region(p,W,H,P,&mean,region,small)>1000);
        fill(p,65,65,132,1,60);
        assert(caf_metric_region(p,65,65,132,&mean,region,small)>1000);
    }
    fill(p,W,H,P,0,0);
    for(int y=H/2-H/16;y<H/2+H/16;y++)
        for(int x=W/3-W/16;x<W/3+W/16;x++)
            p[y*P+2*x+1]=128+(x/2%2 ? 60 : -60);
    assert(caf_metric_region(p,W,H,P,&mean,1,1)>1000);
    assert(caf_metric_region(p,W,H,P,&mean,2,1)==0);
    free(p); free(packed);
}
static void robustness_tests(void)
{
    struct caf_filter f; caf_filter_reset(&f); uint32_t out=0;
    assert(!caf_filtered(&f,100,1,&out));
    assert(!caf_filtered(&f,99999,1,&out));
    assert(caf_filtered(&f,100,1,&out) && out==100);
    assert(caf_filtered(&f,0,1,&out) && out==100);
    caf_filter_reset(&f);
    assert(caf_filtered(&f,150,0,&out) && out==150);
    assert(!caf_filtered(&f,100,1,&out)); /* motor reset discards old window */
    assert(!caf_filtered(&f,100,1,&out));
    assert(caf_filtered(&f,100,1,&out) && out==100);
    struct caf_budget b={0};
    for(unsigned i=0;i<40;i++) assert(caf_take_budget(&b,1000+i));
    assert(!caf_take_budget(&b,30999));
    assert(caf_take_budget(&b,31000));
    assert(!caf_take_budget(&b,31000)); /* next oldest is not yet expired */
    assert(caf_take_budget(&b,31001));
    b=(struct caf_budget){0};
    for(unsigned i=0;i<40;i++) assert(caf_take_budget(&b,UINT32_MAX-10000));
    assert(!caf_take_budget(&b,100));
    assert(caf_take_budget(&b,20000)); /* monotonic clock wrap */
    /* Compare isolated positive spikes with/without stable filtering. */
    struct caf_control stable,fast; caf_reset(&stable); caf_reset(&fast);
    stable.phase=fast.phase=CAF_HOLD; stable.anchor=fast.anchor=10000;
    caf_filter_reset(&f); int fast_moves=0,stable_moves=0;
    for(int i=0;i<20;i++) {
        uint32_t s=i==5 ? 30000 : 10000;
        fast_moves+=!!caf_decide(&fast,s,8);
        if(caf_filtered(&f,s,1,&out)) stable_moves+=!!caf_decide(&stable,out,8);
    }
    assert(stable_moves==0 && fast_moves==0);
    /* Two hot frames also pass a median-of-three. Neither should change
     * the fixed-scene reference. A sustained gain must still be learned. */
    for(int i=0;i<12;i++) {
        assert(caf_filtered(&f,i<2 ? 30000 : 10000,1,&out));
        assert(!caf_decide(&stable,out,8));
    }
    assert(stable.anchor==10000);
    for(int i=0;i<3;i++) assert(!caf_decide(&stable,12000,8));
    assert(stable.anchor==12000);
    for(int i=0;i<2;i++) assert(!caf_decide(&stable,10000,8));
    assert(caf_decide(&stable,10000,8)!=0);
    printf("Spike regression: Fast %d planned moves, Stable %d (synthetic fixed scene).\n",fast_moves,stable_moves);
    /* Integrated Stable pipeline, clearing stale samples after each motor step. */
    for(int direction=-1;direction<=1;direction+=2) {
        struct caf_control c; caf_reset(&c); caf_filter_reset(&f);
        int p=0,target=direction*5;
        for(int i=0;i<240;i++) {
            if(i==120) target=-target;
            uint32_t score=peak(p,target)+(i%2 ? 40 : -40);
            if(!caf_filtered(&f,score,1,&out)) continue;
            int cmd=caf_decide(&c,out,8);
            assert(c.phase!=CAF_FAULT);
            if(cmd) { p+=cmd; caf_filter_reset(&f); }
            if(i==119 || i==239) assert(p==target && c.phase==CAF_HOLD);
        }
    }
}
int main(void)
{
    controller_tests(); metric_tests(); robustness_tests();
    puts("PASS: bidirectional convergence, moving-target reacquisition, noise/transient hold, search cap, zero/overflow, padded UYVY stride, both axes, contrast ordering, invalid/dark/clipped frames.");
    puts("Host synthetic tests only; no camera, timing, lens or autofocus-performance validation.");
    puts("PASS v0.2: median spike rejection/reset, fast passthrough, rolling motor budget/clock wrap, all ROI positions/sizes, isolated ROI discrimination.");
    return 0;
}
