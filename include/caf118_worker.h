/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef CAF118_WORKER_H
#define CAF118_WORKER_H
#include <stdint.h>

/* Property API interception detects competing requests, including identical
 * remote-drive commands. The AF_CTRL state-machine hook also observes direct
 * control calls. This does not prove that every lower-level actuator path is
 * covered; that qualification is recorded by the image builder. */
int caf118_request_hook_verified(void);
int caf118_request_hook(uint32_t property, const void *data, uint32_t bytes);
int caf118_request_original(uint32_t property, const void *data, uint32_t bytes);
int caf118_af_hook(uint32_t handle, uint32_t event);
int caf118_af_original(uint32_t handle, uint32_t event);
int caf118_af_hook_verified(void);
int caf118_expect_drive(uint32_t command, uint32_t epoch);
int caf118_drive_observed(void);
void caf118_finish_drive(void);
extern volatile uint32_t caf118_foreign_epoch;
extern volatile uint32_t caf118_foreign_detail;
extern volatile uint32_t caf118_stop_detail;
extern volatile uint32_t caf118_menu_applied_word;
extern volatile uint32_t caf118_worker_status;

/* Callable iteration separates scheduling from state handling. Production
 * entry loops over these same functions, with Canon's blocking sleep. */
void caf118_worker_init(void);
int caf118_worker_cycle(void);
void caf118_worker_token(void *token);
void *caf118_worker_property(uint32_t property, void *private_data,
                             void *data, uint32_t bytes);
#endif
