/* SPDX-License-Identifier: GPL-2.0-or-later
 * Deterministic comparison of controllers at video rates. Optical distance
 * is expressed in model steps, not diopters. Use a fresh service per case.
 */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include "caf6_service.h"

static unsigned char pixels[128*96*2];

static void run(unsigned fps, unsigned busy_ms)
{
    struct caf6_service s;
    struct caf6_request r;
    const struct caf6_settings cfg={1,0,0,8,200};
    struct caf6_frame f={0,0,0,1,0,0,pixels,128,96,256,0};
    unsigned release=0, near=0, error=0, moves=0, n=120*fps;
    int position=0, pending=0;
    caf6_init(&s);
    assert(caf6_enable(&s,2,&cfg,0,0));
    for(unsigned i=1;i<=n;i++) {
        f.now_ms=1000*i/fps;
        f.sequence=i;
        if(pending && f.now_ms>=release) {
            position+=pending;
            pending=0;
        }
        f.focus_busy=pending!=0;
        int ramp=(f.now_ms/1500)%20;
        int target=ramp<=10 ? ramp : 20-ramp;
        int d=abs(position-target);
        error+=d;
        near+=d<=1;
        int amplitude=72-5*d;
        if(amplitude<8) amplitude=8;
        for(unsigned y=0;y<96;y++) for(unsigned x=0;x<128;x++)
            pixels[2*(y*128+x)+1]=128+(x/2%2 ? amplitude : -amplitude);
        if(caf6_poll(&s,&f,&r)) {
            assert(!pending && (r.direction==1 || r.direction==-1));
            pending=r.direction;
            release=f.now_ms+busy_ms;
            moves++;
            caf6_drive_event(&s,r.id,1,1,0,0,f.now_ms,i);
        }
        assert(s.mode==2 && s.fault==C6_OK);
    }
    printf("%u,%u,%u,%u,%u,%u\n",fps,busy_ms,near,n,error,moves);
}
int main(void)
{
    unsigned rates[]={24,25,30}, waits[]={80,280,520};
    puts("fps,busy_ms,near,samples,total_error,moves");
    for(unsigned i=0;i<3;i++) for(unsigned j=0;j<3;j++) run(rates[i],waits[j]);
    return 0;
}
