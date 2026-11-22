/* SPDX-License-Identifier: GPL-2.0-or-later
 * Independent service: no Magic Lantern or Canon API calls; platform calls are
 * isolated in the caf118_* adapter and serialized worker.
 */
#include "caf6_service.h"

static void reset_tracking(struct caf6_service *s)
{
    caf_reset(&s->control); caf_filter_reset(&s->filter); s->last_luma=0; s->invalid=0;
}
static void fault(struct caf6_service *s, enum caf6_fault reason)
{
    if (s->phase==C6_WAIT_DRIVE || s->phase==C6_SETTLE) s->lockout=1;
    s->phase=C6_FAULT; s->fault=reason; s->mode=0; s->pending.id=0;
}
void caf6_init(struct caf6_service *s)
{
    unsigned char *p=(unsigned char *)s;
    for (unsigned n=0;n<sizeof(*s);n++) p[n]=0;
    s->settings=(struct caf6_settings){1,0,0,8,200};
    reset_tracking(s);
}
void caf6_stop(struct caf6_service *s)
{
    if (s->phase==C6_WAIT_DRIVE || s->phase==C6_SETTLE) s->lockout=1;
    s->mode=0; s->phase=C6_OFF; s->fault=C6_OK; s->pending.id=0;
    reset_tracking(s);
}
int caf6_enable(struct caf6_service *s, unsigned mode, const struct caf6_settings *c,
                uint32_t now, uint32_t frame)
{
    /* A second enable cannot bypass an in-flight drive or its settle period. */
    if (s->lockout || s->phase==C6_WAIT_DRIVE || s->phase==C6_SETTLE) return 0;
    if (!c || mode>2 || c->stable>1 || c->region>4 || c->small>1 ||
        c->drop_percent<5 || c->drop_percent>20 || c->settle_ms<150 || c->settle_ms>600) return 0;
    caf6_stop(s); s->settings=*c; s->mode=mode;
    s->phase=mode==2 ? C6_SAMPLE : mode==1 ? C6_OBSERVE : C6_OFF;
    s->last_frame=frame; s->fresh_ms=now;
    return 1;
}
void caf6_drive_event(struct caf6_service *s, uint32_t id, unsigned ack, unsigned done,
                     unsigned error, unsigned limit, uint32_t now, uint32_t frame)
{
    if (s->phase!=C6_WAIT_DRIVE || id!=s->pending.id || !id) return;
    /* The queue may deliver completion before the next poll sees the timeout. */
    if (now-s->deadline_start>=1500) { fault(s,C6_TIMEOUT); return; }
    if (error) { fault(s,C6_DRIVE); return; }
    if (limit) { fault(s,C6_LIMIT); return; }
    s->ack|=!!ack; s->done|=!!done;
    if (s->ack && s->done) {
        s->drive_ms=now-s->deadline_start;
        s->completed_ms=now;
        s->waiting_for_idle=0;
        s->phase=C6_SETTLE; s->deadline_start=now; s->settle_frame=frame;
        s->last_frame=frame; s->fresh_ms=now; s->pending.id=0;
        caf_filter_reset(&s->filter);
    }
}
int caf6_poll(struct caf6_service *s, const struct caf6_frame *f, struct caf6_request *r)
{
    if (!s || !f || !r) return 0;
    *r=(struct caf6_request){0,0};
    if (!s->mode || s->phase==C6_OFF || s->phase==C6_FAULT) return 0;
    if (!f->environment_ok) { fault(s,C6_MODE); return 0; }
    if (s->phase==C6_WAIT_DRIVE) {
        if (f->now_ms-s->deadline_start>=1500) fault(s,C6_TIMEOUT);
        return 0;
    }
    if (s->phase==C6_SETTLE && (f->focus_busy || s->waiting_for_idle)) {
        /* A completion notification and a focus-idle notification can be
         * delivered separately. Keep a fixed deadline even across GUI/REC
         * pauses. Start counting optically stable frames on return to idle. */
        if (f->now_ms-s->completed_ms>=1500u) {
            fault(s,C6_TIMEOUT);
            return 0;
        }
        s->waiting_for_idle=f->focus_busy;
        s->deadline_start=f->now_ms;
        s->settle_frame=f->sequence;
        return 0;
    }
    /* A completed motor operation may overlap recording startup or a menu.
     * Pause sampling, then require fresh settled frames on return. Never
     * extend the deadline of an operation still waiting for ACK/DONE above. */
    if (f->menu_open || f->recording_starting) {
        reset_tracking(s); s->scene_epoch=f->scene_epoch;
        s->fresh_ms=f->now_ms; s->last_frame=f->sequence;
        if (s->phase==C6_SETTLE) {
            s->deadline_start=f->now_ms; s->settle_frame=f->sequence;
        }
        return 0;
    }
    if (s->phase==C6_SETTLE) {
        if (f->now_ms-s->deadline_start>1500) { fault(s,C6_STALE); return 0; }
        uint32_t frames=f->sequence-s->settle_frame;
        if (frames>=UINT32_C(0x80000000)) { fault(s,C6_STALE); return 0; }
        if (f->now_ms-s->deadline_start<s->settings.settle_ms || frames<3) return 0;
        s->phase=C6_SAMPLE; s->last_frame=f->sequence; s->fresh_ms=f->now_ms;
        return 0; /* only measure after this settled frame */
    }
    if (f->scene_epoch!=s->scene_epoch) {
        reset_tracking(s); s->scene_epoch=f->scene_epoch; s->fresh_ms=f->now_ms;
        s->last_frame=f->sequence; return 0;
    }
    if (f->sequence==s->last_frame) {
        if (f->now_ms-s->fresh_ms>=1000) fault(s,C6_STALE);
        return 0;
    }
    if (f->sequence-s->last_frame>=UINT32_C(0x80000000)) {
        fault(s,C6_STALE); return 0; /* counter reset is not a new frame */
    }
    s->last_frame=f->sequence; s->fresh_ms=f->now_ms;
    int luma;
    s->raw_score=caf_metric_region(f->pixels,f->width,f->height,f->pitch,&luma,
                                  s->settings.region,s->settings.small);
    if (s->raw_score<30) {
        unsigned count=s->invalid+1; reset_tracking(s); s->invalid=count;
        if (count>=25) fault(s,C6_IMAGE);
        return 0;
    }
    s->invalid=0;
    int delta=luma-s->last_luma; if (delta<0) delta=-delta;
    int allowed=s->last_luma/5; if (allowed<8) allowed=8;
    if (s->last_luma && delta>allowed) { reset_tracking(s); s->last_luma=luma; return 0; }
    s->last_luma=luma;
    if (!caf_filtered(&s->filter,s->raw_score,s->settings.stable,&s->score) || s->mode==1) return 0;
    struct caf_control before=s->control;
    int direction=caf_decide(&s->control,s->score,s->settings.drop_percent);
    if (s->control.phase==CAF_FAULT) { fault(s,C6_SEARCH_LIMIT); return 0; }
    if (!direction) return 0;
    /* A long recording must not disable CAF simply by reaching the motor
     * budget. Keep sampling while throttled; an unsent step must not advance
     * the search state or consume its step count. */
    if (!caf_take_budget(&s->budget,f->now_ms)) { s->control=before; return 0; }
    if (++s->next_id==0) ++s->next_id;
    s->pending=(struct caf6_request){s->next_id,direction}; *r=s->pending;
    s->ack=0; s->done=0; s->deadline_start=f->now_ms; s->phase=C6_WAIT_DRIVE;
    return 1;
}
