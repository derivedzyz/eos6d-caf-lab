/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "caf118_native.h"

volatile uint32_t caf118_boot_result;

void caf118_init_hook(void *argument)
{
    /* This original entry is fixed by the exact input image, not selected by
     * a runtime firmware guess. The patcher must pin the complete image hash.
     * Canon's init tail-calls its own main-task setup; it must finish first. */
    ((void (*)(void *))0xff0c5434)(argument);
    caf118_boot_result=(uint32_t)caf118_create_worker(caf118_worker,0);
}
