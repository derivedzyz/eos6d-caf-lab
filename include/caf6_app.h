/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef CAF6_APP_H
#define CAF6_APP_H
#include "caf6_service.h"

enum caf6_app_error { A6_OK, A6_PROTOCOL, A6_CONFLICT, A6_TRANSPORT };
struct caf6_app {
    struct caf6_service service;
    uint32_t command, issued_ms, menu_word;
    unsigned awaiting_ack, drive_owned;
    enum caf6_app_error error;
};
typedef int (*caf6_send_step)(void *context, int direction);

/* All calls must be serialized on one worker. Canon callbacks must copy events
 * into an application-owned queue; the GUI/property threads must not call here
 * concurrently. No event token or hardware ownership is fabricated by this API.
 */
void caf6_app_init(struct caf6_app *a);
int caf6_app_select(struct caf6_app *a, unsigned mode,
                   const struct caf6_settings *settings, uint32_t now, uint32_t frame);
/* Consume the latest native-menu mailbox on the worker. 0=no new request,
 * 1=applied, -1=rejected. A rejected request is consumed, never silently retried
 * after a lens operation ends. Low two bits=mode, upper bits=generation. */
int caf6_app_menu_request(struct caf6_app *a, uint32_t word,
                          uint32_t now, uint32_t frame);
/* exclusive must be proven by the platform adapter, not merely inferred from
 * the existence of a pending software request. The function handles one frame.
 */
int caf6_app_tick(struct caf6_app *a, const struct caf6_frame *frame,
                 unsigned exclusive, caf6_send_step send, void *context);
/* Delivers copied 32-bit Canon events on the worker. A command echo must precede
 * completion. Nonzero/unknown completion status stops this experimental path.
 */
void caf6_app_property(struct caf6_app *a, uint32_t property, uint32_t value,
                      unsigned bytes, uint32_t now, uint32_t frame);
/* Used for queue overflow, another AF actor, or a camera-state discontinuity. */
void caf6_app_conflict(struct caf6_app *a);
#endif
