/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef CAF118_LIVEVIEW_H
#define CAF118_LIVEVIEW_H
#include "caf6_service.h"

#define CAF118_SAMPLE_WIDTH 180
#define CAF118_SAMPLE_HEIGHT 120
struct caf118_capture {
    uint32_t last_source,sequence;
    uint8_t pixels[CAF118_SAMPLE_WIDTH*CAF118_SAMPLE_HEIGHT*2];
};
/* Reads Canon's seconds and subsecond clock under its IRQ guard. */
int caf118_now_ms(uint32_t *now);
/* Internal LCD 720x480 UYVY only. Copies a 1:4 luma sample into owned RAM.
 * Return 1=new stable sample, 0=same displayed buffer, negative=invalid/retry.
 * A changed pointer is a newly observed buffer, not a fabricated sensor frame
 * counter. Caller must establish movie/LV/lens/AF ownership independently.
 * environment_ok remains false until the worker verifies those conditions. */
int caf118_capture_frame(struct caf118_capture *capture, struct caf6_frame *frame);
#endif
