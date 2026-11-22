/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "caf6_app.h"

static void fail(struct caf6_app *a, enum caf6_app_error error)
{
    caf6_stop(&a->service);
    a->service.lockout = 1;
    a->awaiting_ack = a->drive_owned = 0;
    a->command = 0;
    a->error = error;
}
void caf6_app_init(struct caf6_app *a)
{
    caf6_init(&a->service);
    a->command = a->issued_ms = a->menu_word = 0;
    a->awaiting_ack = a->drive_owned = 0;
    a->error = A6_OK;
}
int caf6_app_select(struct caf6_app *a, unsigned mode,
                   const struct caf6_settings *settings, uint32_t now, uint32_t frame)
{
    if (mode == 0) {
        caf6_stop(&a->service);
        a->awaiting_ack = a->drive_owned = 0;
        a->command = 0;
        return 1;
    }
    if (a->error != A6_OK) return 0;
    return caf6_enable(&a->service, mode, settings, now, frame);
}
int caf6_app_menu_request(struct caf6_app *a, uint32_t word,
                          uint32_t now, uint32_t frame)
{
    if (word == a->menu_word) return 0;
    uint32_t generation=word & ~3u, previous=a->menu_word & ~3u;
    if (generation==previous || generation-previous>=UINT32_C(0x80000000) ||
        (word & 3u)==3u) return -1;
    a->menu_word=word;
    /* enable copies the configuration after stop resets tracking. The local
     * copy also keeps this adapter independent of service implementation. */
    struct caf6_settings settings=a->service.settings;
    return caf6_app_select(a,word & 3u,&settings,now,frame) ? 1 : -1;
}
void caf6_app_conflict(struct caf6_app *a)
{
    fail(a, A6_CONFLICT);
}
int caf6_app_tick(struct caf6_app *a, const struct caf6_frame *f,
                 unsigned exclusive, caf6_send_step send, void *context)
{
    struct caf6_request request;
    if (a->service.mode == 2 && !exclusive) {
        fail(a, A6_CONFLICT);
        return 0;
    }
    if (!caf6_poll(&a->service, f, &request)) {
        if (a->service.phase == C6_FAULT) {
            a->awaiting_ack = a->drive_owned = 0;
            a->command = 0;
        }
        return 0;
    }
    a->command = request.direction > 0 ? 1u : UINT32_C(0x8001);
    a->issued_ms = f->now_ms;
    a->awaiting_ack = 1;
    a->drive_owned = 0;
    /* Establish the pending request before dispatch; callbacks are enqueued and
     * processed only after this serialized call has returned. */
    if (!send || send(context, request.direction) != 0) {
        fail(a, A6_TRANSPORT);
        return 0;
    }
    return 1;
}
void caf6_app_property(struct caf6_app *a, uint32_t property, uint32_t value,
                      unsigned bytes, uint32_t now, uint32_t frame)
{
    if (property != UINT32_C(0x80050013) && property != UINT32_C(0x80050002)) return;
    if (a->service.mode != 2 || a->service.phase == C6_OFF) return;
    if (a->service.phase != C6_WAIT_DRIVE || !a->service.pending.id) {
        fail(a, A6_CONFLICT);
        return;
    }
    if (bytes != 4 || now-a->issued_ms >= UINT32_C(0x80000000)) {
        fail(a, A6_PROTOCOL);
        return;
    }
    uint32_t id = a->service.pending.id;
    if (property == UINT32_C(0x80050013)) {
        if (!a->awaiting_ack || value != a->command) {
            fail(a, A6_PROTOCOL);
            return;
        }
        a->awaiting_ack = 0;
        a->drive_owned = 1;
        caf6_drive_event(&a->service, id, 1, 0, 0, 0, now, frame);
    } else {
        if (a->awaiting_ack || !a->drive_owned) {
            fail(a, A6_PROTOCOL);
            return;
        }
        caf6_drive_event(&a->service, id, 0, 1, value != 0, 0, now, frame);
        a->drive_owned = 0;
        a->command = 0;
    }
    if (a->service.phase == C6_FAULT) {
        a->awaiting_ack = a->drive_owned = 0;
        a->command = 0;
    }
}
