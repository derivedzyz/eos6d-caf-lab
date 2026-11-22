/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef CAF118_NATIVE_H
#define CAF118_NATIVE_H
#include <stdint.h>

/* Native 1.1.8 layouts, recovered from FF6A27F4 and FF6B0BDC. These are
 * 32-bit camera addresses, not portable host pointers. A row descriptor does
 * NOT create a widget: the corresponding native dialog resource must exist. */
struct caf118_row { uint32_t widget, kind, reserved; };
struct caf118_menu_context {
    uint32_t dialog, kind, rows, count, state, action;
};
typedef uint32_t (*caf118_action)(uint32_t focus, uint32_t event,
                                uint32_t action_mask, struct caf118_menu_context *);
typedef void (*caf118_task_entry)(void *);
typedef void *(*caf118_property_handler)(uint32_t, void *, void *, uint32_t);
typedef void (*caf118_token_handler)(void *);

/* Returns Canon's encoded task handle/status (odd values indicate error).
 * Called only after Canon initialization. The worker owns its state and starts
 * with AF off; caf118_liveview supplies the separate frame adapter. */
int caf118_create_worker(caf118_task_entry entry, void *argument);
int caf118_sleep_ms(uint32_t milliseconds);

/* Called on the GUI thread after creating a compatible native dialog. Only
 * initializes its context; attaching a NEW native resource/row is separate.
 * It never overwrites the stock Movie1 table or its callback by itself. */
int caf118_prepare_menu(struct caf118_menu_context *context, uint32_t dialog,
                        const struct caf118_row *rows, uint32_t count,
                        caf118_action action);

/* Native asynchronous subscription. The token callback must have run before
 * delivery is processed. The handler must copy data, enqueue it, and call
 * caf118_property_complete even when the application queue is full. */
int caf118_subscribe(const uint32_t *properties, uint32_t count,
                     caf118_property_handler handler, void *private_data,
                     caf118_token_handler token_handler);
int caf118_property_complete(void *token, uint32_t property);

/* Replacement for the init-task pointer, ONLY in a hash-pinned 1.1.8 image
 * after real ROM placement and RAM reservation are resolved. It runs Canon's
 * original init task before creating the extension task. The production ELF
 * links the real worker; the separate native ABI fixture is test-only. */
extern void caf118_worker(void *argument);
extern volatile uint32_t caf118_boot_result;
void caf118_init_hook(void *argument);

/* Native Movie1 integration, paired with the generated 11-widget resource.
 * SET cycles Off / Observe / Enable. Single GUI producer, single worker reader:
 * the packed 32-bit word carries a generation and the requested mode in bits
 * 0..1. It is a REQUEST, not proof the worker has enabled AF. The worker must
 * apply it on its serialized context and publish actual status separately. */
extern volatile uint32_t caf118_menu_request_word;
void caf118_movie1_bind(void);
int caf118_movie1_dialog(uint32_t dialog, uint32_t unused, uint32_t event,
                         uint32_t action_mask, uint32_t input);
#endif
