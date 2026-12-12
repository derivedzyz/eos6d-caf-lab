/* SPDX-License-Identifier: GPL-2.0-or-later
 * Local experimental contrast AF controller. AI-generated; not upstream ML.
 * No camera API dependencies: the host tests compile this exact code.
 */
#ifndef CAF_CORE_H
#define CAF_CORE_H
#include <stdint.h>

/* Sliding median removes an isolated sharpness spike/dip. Reset after motion. */
struct caf_filter { uint32_t value[3]; int used, next; };
static void caf_filter_reset(struct caf_filter *f) { *f = (struct caf_filter){0}; }
static int caf_filtered(struct caf_filter *f, uint32_t in, int stable, uint32_t *out)
{
    if (!stable) { *out = in; return 1; }
    f->value[f->next] = in; f->next = (f->next+1)%3;
    if (f->used < 3) f->used++;
    if (f->used < 3) return 0;
    uint32_t a=f->value[0], b=f->value[1], c=f->value[2], t;
    if (a>b) { t=a; a=b; b=t; }
    if (b>c) { t=b; b=c; c=t; }
    if (a>b) b=a;
    *out=b; return 1;
}
struct caf_budget { uint32_t stamp[40]; unsigned used, next; };
static int caf_take_budget(struct caf_budget *b, uint32_t now)
{
    if (b->used == 40 && (uint32_t)(now-b->stamp[b->next]) < 30000) return 0;
    b->stamp[b->next]=now; b->next=(b->next+1)%40;
    if (b->used < 40) b->used++;
    return 1;
}

enum { CAF_BASE, CAF_SEARCH, CAF_RETURN, CAF_HOLD, CAF_FAULT };
struct caf_control {
    int phase, direction, moves, flat, loss, warm;
    uint32_t previous, anchor;
    int uphill;
    unsigned rising;
    uint32_t rise_floor;
};
static void caf_reset(struct caf_control *c)
{
    *c = (struct caf_control){ .phase = CAF_BASE, .direction = 1 };
}
static int caf_issue(struct caf_control *c, int direction)
{
    if (++c->moves > 24) { c->phase = CAF_FAULT; return 0; }
    return direction;
}
/* One observation per settled new frame; result is ONE minimum-size motor command. */
static int caf_decide(struct caf_control *c, uint32_t score, int drop_percent)
{
    if (!score || c->phase == CAF_FAULT) return 0;
    if (c->phase == CAF_BASE) {
        c->previous = score;
        if (++c->warm < 3) return 0;
        c->phase = CAF_SEARCH;
        return caf_issue(c, c->direction);
    }
    if (c->phase == CAF_RETURN) {
        c->phase = CAF_HOLD; c->anchor = score; c->loss = 0;
        /* The correction step after overshooting points away from a
         * continuing subject. Prefer the last measured improving step. */
        if (c->uphill) c->direction = c->uphill;
        return 0;
    }
    if (c->phase == CAF_HOLD) {
        /* A short highlight must not raise the reference permanently.
         * Confirm improvement on three observations at the same position. */
        if (score > c->anchor) {
            if (!c->rising || score < c->rise_floor) c->rise_floor = score;
            if (++c->rising == 3) { c->anchor = c->rise_floor; c->rising = 0; }
        } else c->rising = 0;
        if ((uint64_t)score * 100 < (uint64_t)c->anchor * (100-drop_percent)) c->loss++;
        else c->loss = 0;
        if (c->loss < 3) return 0;
        c->phase = CAF_SEARCH; c->moves = 0; c->flat = 0; c->loss = 0;
        c->uphill = 0;
        c->previous = score;
        return caf_issue(c, c->direction);
    }
    int64_t delta = (int64_t)score - c->previous;
    uint32_t tolerance = c->previous / 50 + 1; /* 2% noise band */
    c->previous = score;
    if (delta < -(int64_t)tolerance) {
        c->direction = -c->direction;
        /* First probe may have chosen wrong direction. Otherwise return one step and hold. */
        if (c->moves > 1) c->phase = CAF_RETURN;
        c->flat = 0;
        return caf_issue(c, c->direction);
    }
    if (delta <= (int64_t)tolerance) c->flat++;
    else {
        c->flat = 0; c->uphill = c->direction;
        /* Reacquiring a previously measured peak: avoid stepping beyond it
         * solely to rediscover a decline. A wrong first probe can only
         * return to the degraded starting score, below this narrow band. */
        if (c->anchor && (uint64_t)score*100 >= (uint64_t)c->anchor*98 &&
            (uint64_t)score*100 <= (uint64_t)c->anchor*102) {
            c->phase = CAF_HOLD; c->anchor = score;
            return 0;
        }
    }
    if (c->flat >= 2) {
        c->phase = CAF_HOLD; c->anchor = score; return 0;
    }
    return caf_issue(c, c->direction);
}

/* UYVY, bytes per row taken from pitch, never inferred from width.
 * Selectable bounded ROI, stride 2, two-axis gradient with a small noise floor.
 * The caller guarantees the captured buffer remains mapped for this short read.
 */
static uint32_t caf_metric_region(const uint8_t *p, int w, int h, int pitch, int *mean, int region, int small)
{
    if (!mean) return 0;
    *mean = 0;
    if (!p || w < 64 || h < 64 || w > 2048 || h > 1200 ||
        pitch < 2*w || pitch > 8192 || region < 0 || region > 4 || small < 0 || small > 1) return 0;
    uint64_t energy = 0, light = 0;
    unsigned n = 0;
    int cx = region==1 ? w/3 : region==2 ? w*2/3 : w/2;
    int cy = region==3 ? h/3 : region==4 ? h*2/3 : h/2;
    int rx = w/(small ? 16 : 8), ry = h/(small ? 16 : 8);
    int x0 = (cx-rx)&~1, x1 = cx+rx, y0 = (cy-ry)&~1, y1 = cy+ry;
    for (int y = y0; y < y1; y += 2) {
        for (int x = x0; x < x1; x += 2) {
            int pos = y*pitch + 2*x+1;
            int a = p[pos], dx = a-p[pos+4], dy = a-p[pos+2*pitch];
            if (dx < 0) dx = -dx;
            if (dy < 0) dy = -dy;
            energy += (dx > 3 ? dx-3 : 0) + (dy > 3 ? dy-3 : 0);
            light += a; n++;
        }
    }
    *mean = n ? light/n : 0;
    if (*mean < 16 || *mean > 235 || !light) return 0;
    return (uint32_t)(energy*10000/light);
}
static uint32_t caf_metric(const uint8_t *p, int w, int h, int pitch, int *mean)
{
    return caf_metric_region(p,w,h,pitch,mean,0,0);
}
#endif
