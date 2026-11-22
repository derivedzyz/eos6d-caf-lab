/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef CAF118_BINDING_H
#define CAF118_BINDING_H
#include <stdint.h>

/* Direct Canon 1.1.8 transport component, not a bootable camera application.
 * Runs only in the original 6D address space or the offline ARM harness.
 * The caller must establish LV/movie/AF conditions and exclusive drive ownership,
 * register/serialize ACK and DONE events, and enforce the service's timeouts.
 * A dispatch return is NOT evidence of lens motion or a completion event.
 */
int caf118_identify(void);
/* Returns -1 for an incompatible image, -2 for invalid direction, otherwise the
 * native message-queue result. Only one smallest relative step can be encoded.
 */
int caf118_dispatch_step(int direction);
#endif
