/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef CAF6_SERVICE_H
#define CAF6_SERVICE_H
#include <stdint.h>
#include "caf_core.h"

enum caf6_phase { C6_OFF, C6_OBSERVE, C6_SAMPLE, C6_WAIT_DRIVE, C6_SETTLE, C6_FAULT };
enum caf6_fault { C6_OK, C6_MODE, C6_STALE, C6_TIMEOUT, C6_DRIVE, C6_LIMIT,
                 C6_SEARCH_LIMIT, C6_RATE_LIMIT, C6_IMAGE };
struct caf6_settings { unsigned stable, region, small, drop_percent, settle_ms; };
struct caf6_frame {
    uint32_t now_ms, sequence, scene_epoch;
    unsigned environment_ok; /* adapter verifies movie/LV/AF/display/no conflicting AF */
    unsigned menu_open, recording_starting;
    const uint8_t *pixels; /* adapter guarantees valid immutable pixels during this call */
    int width, height, pitch;
    unsigned focus_busy; /* Body-reported focusing state, independent of DONE. */
};
struct caf6_request { uint32_t id; int direction; }; /* exactly one minimum-size step */
struct caf6_service {
    struct caf_control control;
    struct caf_filter filter;
    struct caf_budget budget;
    struct caf6_settings settings;
    enum caf6_phase phase;
    enum caf6_fault fault;
    unsigned mode, invalid, ack, done, lockout;
    uint32_t last_frame, fresh_ms, deadline_start, settle_frame, scene_epoch, next_id;
    uint32_t raw_score, score, drive_ms;
    uint32_t completed_ms, drive_started_ms;
    unsigned waiting_for_idle;
    int last_luma;
    struct caf6_request pending;
};
void caf6_init(struct caf6_service *s);
/* Returns 0 for invalid settings; enabling never sends a motor request. */
int caf6_enable(struct caf6_service *s, unsigned mode, const struct caf6_settings *cfg,
                uint32_t now, uint32_t frame);
void caf6_stop(struct caf6_service *s);
/* Call on a single serialized worker context. 1 returns a new pending request. */
int caf6_poll(struct caf6_service *s, const struct caf6_frame *f, struct caf6_request *request);
/* Serialized delivery from an adapter-owned event queue; never wait in a property callback.
 * Adapter must prove event ownership; software IDs alone do not identify Canon replies. */
void caf6_drive_event(struct caf6_service *s, uint32_t id, unsigned ack, unsigned done,
                     unsigned error, unsigned limit, uint32_t now, uint32_t frame);
#endif
