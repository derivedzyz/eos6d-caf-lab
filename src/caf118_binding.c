/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "caf118_binding.h"
extern int caf118_request_hook_verified(void) __attribute__((weak));

/* Bound to the verified original 1.1.8 image, not inherited from 1.1.6 stubs.
 * The first three words of prop_request_change are checked before dispatch.
 * Version plus small fingerprints detect ordinary profile mismatches; they are
 * not a whole-ROM integrity check and do not establish hardware readiness.
 */
int caf118_identify(void)
{
    const volatile unsigned char *version = (const void *)(uintptr_t)0xff0c2c88;
    const volatile uint32_t *entry = (const void *)(uintptr_t)0xff12fd64;
    static const char expected[] = "1.1.8";
    for (unsigned i = 0; i < sizeof(expected); ++i)
        if (version[i] != (unsigned char)expected[i]) return 0;
    return (entry[0] == UINT32_C(0xe92d43f8) &&
           entry[1] == UINT32_C(0xe1a07000) &&
           entry[2] == UINT32_C(0xe282800c)) ||
           (caf118_request_hook_verified && caf118_request_hook_verified());
}

int caf118_dispatch_step(int direction)
{
    if (direction != 1 && direction != -1) return -2;
    if (!caf118_identify()) return -1;
    uint32_t command = direction > 0 ? 1u : UINT32_C(0x8001);
    typedef int (*request_fn)(uint32_t, const void *, uint32_t);
    request_fn request = (request_fn)(uintptr_t)UINT32_C(0xff12fd64);
    return request(UINT32_C(0x80050013), &command, sizeof(command));
}
