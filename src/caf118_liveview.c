/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "caf118_binding.h"
#include "caf118_liveview.h"

int caf118_now_ms(uint32_t *now)
{
    const volatile uint32_t *clock=(void *)0x75d94;
    const volatile uint32_t *get_time=(void *)0xe2d0;
    if (!now || !caf118_identify() || get_time[0]!=0xe92d4070 ||
        get_time[1]!=0xe59f53b0 || get_time[2]!=0xe1a04000) return -1;
    uint32_t mask=((uint32_t (*)(void))0x907c)();
    uint32_t unavailable=clock[0],seconds=clock[2],micros=clock[3];
    ((void (*)(uint32_t))0x9080)(mask);
    if (unavailable || micros>=1000000u) return -1;
    *now=seconds*1000u+micros/1000u;
    return 0;
}
int caf118_capture_frame(struct caf118_capture *capture, struct caf6_frame *frame)
{
    const volatile uint32_t *display=(void *)0x75564;
    uint32_t began;
    if (!capture || !frame || caf118_now_ms(&began)) return -1;
    frame->now_ms=began;
    frame->sequence=capture->sequence;
    frame->environment_ok=0;
    frame->pixels=capture->pixels;
    frame->width=CAF118_SAMPLE_WIDTH;
    frame->height=CAF118_SAMPLE_HEIGHT;
    frame->pitch=CAF118_SAMPLE_WIDTH*2;
    uint32_t mode=display[0x18/4],type=display[0x14/4],source=display[0xa4/4];
    /* FF1390F4 selects 720x480 with 720-pixel stride for modes 0/1.
     * FF13A4F4 proves AC/B0 are X/Y offsets, NOT width/height. */
    if (mode>1 || type>8 || display[0xac/4] || display[0xb0/4] ||
        (source & 0xa0000003u)) return -1;
    uint32_t physical=source & ~UINT32_C(0x40000000);
    if (physical<0x01000000u || physical>0x20000000u-720u*480u*2u) return -1;
    if (source==capture->last_source) return 0;
    const volatile uint8_t *pixels=(void *)(uintptr_t)(physical | 0x40000000u);
    for (unsigned y=0;y<CAF118_SAMPLE_HEIGHT;y++) {
        for (unsigned x=0;x<CAF118_SAMPLE_WIDTH;x++) {
            unsigned index=(y*CAF118_SAMPLE_WIDTH+x)*2u;
            capture->pixels[index]=128;
            capture->pixels[index+1]=pixels[(y*4u*720u+x*4u)*2u+1u];
        }
    }
    uint32_t ended;
    if (caf118_now_ms(&ended) || ended-began>=20u ||
        display[0xa4/4]!=source || display[0x18/4]!=mode || display[0x14/4]!=type ||
        display[0xac/4] || display[0xb0/4]) return -2;
    capture->last_source=source;
    frame->now_ms=ended;
    frame->sequence=++capture->sequence;
    return 1;
}
