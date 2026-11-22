/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "caf118_worker.h"

volatile uint32_t caf118_foreign_epoch;
volatile uint32_t caf118_foreign_detail;
static volatile uint32_t expected_command,expected_epoch,observed;
int caf118_af_hook_verified(void)
{
    const volatile uint32_t *entry=(void *)0x3220c;
    return entry[0]==0xe51ff004u && entry[1]==(uint32_t)(uintptr_t)caf118_af_hook &&
           entry[2]==0xe1a00000u;
}
int caf118_expect_drive(uint32_t command, uint32_t epoch)
{
    uint32_t mask=((uint32_t (*)(void))0x907c)();
    int ok=!expected_command && !observed && epoch==caf118_foreign_epoch;
    if (ok) { expected_command=command; expected_epoch=epoch; }
    ((void (*)(uint32_t))0x9080)(mask);
    return ok;
}
int caf118_drive_observed(void) { return observed && expected_epoch==caf118_foreign_epoch; }
void caf118_finish_drive(void) { expected_command=observed=0; }
int caf118_af_hook(uint32_t handle, uint32_t event)
{
    uint32_t mask=((uint32_t (*)(void))0x907c)();
    /* AF_CTRL_* inputs: 7 EmdDriveResult, 8 LensDriveResult, 10 SetLensParameter
     * are asynchronous device notifications. Other inputs represent control
     * actors. A remote-drive input (9) must match the one reserved request and
     * enter from idle state 1; duplicate/foreign inputs revoke the lease. */
    if (event==9 && expected_command && expected_epoch==caf118_foreign_epoch &&
        handle>=0x1900 && handle<=0x20000000u-0x18cu && !(handle&3u) &&
        *(volatile uint32_t *)(uintptr_t)(handle+0x178)==expected_command &&
        *(volatile uint32_t *)(uintptr_t)(handle+0x14)==1) {
        observed=1; expected_command=0;
    } else if (event!=7 && event!=8 && event!=10) {
        caf118_foreign_detail=0x100u | (event & 255u);
        ++caf118_foreign_epoch;
    }
    ((void (*)(uint32_t))0x9080)(mask);
    return caf118_af_original(handle,event);
}
int caf118_request_hook_verified(void)
{
    const volatile uint32_t *entry=(void *)0xff12fd64;
    return entry[0]==0xe51ff004u &&
           entry[1]==(uint32_t)(uintptr_t)caf118_request_hook &&
           entry[2]==0xe1a00000u;
}
int caf118_request_hook(uint32_t property, const void *data, uint32_t bytes)
{
    switch (property) {
    case 0x80050001: case 0x80050003: case 0x80050013:
    case 0x8005001d: case 0x80050027: case 0x80020015:
        {
            uint32_t mask=((uint32_t (*)(void))0x907c)();
            caf118_foreign_detail=0x200u | (property & 255u);
            ++caf118_foreign_epoch;
            ((void (*)(uint32_t))0x9080)(mask);
        }
        break;
    default: break; /* 8005001B is an internal notification, not a request. */
    }
    /* Preserve original behavior and return status for every Canon caller. */
    return caf118_request_original(property,data,bytes);
}
