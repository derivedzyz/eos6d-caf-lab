/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "caf118_binding.h"
#include "caf118_native.h"

typedef char native_context_size[(sizeof(struct caf118_menu_context)==24)?1:-1];
typedef char native_row_size[(sizeof(struct caf118_row)==12)?1:-1];

static int entry_matches(uint32_t address, uint32_t a, uint32_t b, uint32_t c)
{
    const volatile uint32_t *p=(const volatile uint32_t *)(uintptr_t)address;
    return caf118_identify() && p[0]==a && p[1]==b && p[2]==c;
}
int caf118_create_worker(caf118_task_entry entry, void *argument)
{
    if (!entry_matches(0x9798,0xe92d43fe,0xe1a04000,0xe59f0208)) return -1;
    if (!entry || ((uintptr_t)entry & 3u)) return -3;
    typedef int (*create_fn)(const char *, uint32_t, uint32_t, caf118_task_entry, void *);
    /* Lower-priority worker; bounded processing and sleeps are its contract. */
    return ((create_fn)0x9798)("CAF6",0x1c,0x2000,entry,argument);
}
int caf118_sleep_ms(uint32_t milliseconds)
{
    if (!entry_matches(0x96e4,0xe92d401c,0xe1a04000,0xe51f0188)) return -1;
    if (!milliseconds || milliseconds>1000) return -3;
    return ((int (*)(uint32_t))0x96e4)(milliseconds);
}
int caf118_prepare_menu(struct caf118_menu_context *context, uint32_t dialog,
                        const struct caf118_row *rows, uint32_t count,
                        caf118_action action)
{
    if (!entry_matches(0xff6a27f4,0xe92d47f0,0xe59d7020,0xe59d8024)) return -1;
    if (!context || ((uintptr_t)context & 3u) || !dialog || (dialog & 1u) ||
        !rows || ((uintptr_t)rows & 3u) || !action || ((uintptr_t)action & 3u) ||
        !count || count>7) return -3;
    for (uint32_t i=0;i<count;i++) {
        if (!rows[i].widget || rows[i].widget>0xffff || rows[i].kind!=5 ||
            rows[i].reserved) return -3;
        for (uint32_t j=0;j<i;j++) if (rows[j].widget==rows[i].widget) return -3;
    }
    typedef void (*init_fn)(uint32_t,uint32_t,void *,uint32_t,const void *,uint32_t);
    ((init_fn)0xff6a27f4)(dialog,5,context,sizeof(*context),rows,count);
    context->action=(uint32_t)(uintptr_t)action;
    return 0;
}
int caf118_subscribe(const uint32_t *properties, uint32_t count,
                     caf118_property_handler handler, void *private_data,
                     caf118_token_handler token_handler)
{
    if (!entry_matches(0xff12fb74,0xe92d4ff8,0xe1a0b000,0xe3a00010)) return -1;
    if (!properties || ((uintptr_t)properties & 3u) || !count || count>32 ||
        !handler || !token_handler) return -3;
    for (uint32_t i=0;i<count;i++) {
        if (!properties[i]) return -3;
        for (uint32_t j=0;j<i;j++) if (properties[i]==properties[j]) return -3;
    }
    typedef int (*subscribe_fn)(const uint32_t *,uint32_t,caf118_property_handler,
                                void *,caf118_token_handler);
    return ((subscribe_fn)0xff12fb74)(properties,count,handler,private_data,token_handler);
}
int caf118_property_complete(void *token, uint32_t property)
{
    if (!entry_matches(0xff1303ac,0xe92d40f8,0xe51f47b4,0xe1a06000)) return -1;
    if (!token || !property) return -3;
    return ((int (*)(void *,uint32_t))0xff1303ac)(token,property);
}
