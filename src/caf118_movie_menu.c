/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "caf118_binding.h"
#include "caf118_native.h"
extern volatile uint32_t caf118_menu_applied_word __attribute__((weak));
extern volatile uint32_t caf118_worker_status __attribute__((weak));
extern volatile uint32_t caf118_stop_detail __attribute__((weak));
static char stop_text[17];
static const char off_text[]="\xee\xa1\x8b\xee\xa9\x9b\0";

volatile uint32_t caf118_menu_request_word;
/* GetMovie1Items returns a uint16_t list used by Canon's menu navigation.
 * It is separate from the row descriptors passed to the dialog binder. */
const uint16_t caf118_movie1_widget_ids[]={9,10,11,12};
static const struct caf118_row movie_rows[]={ {9,5,0},{10,5,0},{11,5,0},{12,5,0} };

static int has_caf_resource(void)
{
    return caf118_identify() && ((unsigned (*)(unsigned))0xff644de4)(0xa8)==11;
}
static void show_requested_mode(uint32_t dialog)
{
    uint32_t word=caf118_menu_request_word;
    /* A posted request is not an accepted enable. Show the last applied mode
     * even while the next generation awaits the worker. Only GUI events or
     * rebinds refresh widgets; the worker never calls the GUI. */
    if (&caf118_menu_applied_word) word=caf118_menu_applied_word;
    /* Persistent storage: the GUI may retain the property pointer. E is the
     * app error; F is the service fault. Updated only on the GUI thread. */
    if (&caf118_worker_status) {
        unsigned status=caf118_worker_status;
        unsigned error=(status>>16)&15u, fault=(status>>8)&15u;
        for (unsigned i=0;i<6;i++) stop_text[i]=off_text[i];
        stop_text[6]=' '; stop_text[7]='E'; stop_text[9]='F'; stop_text[11]='/';
        unsigned detail=&caf118_stop_detail ? caf118_stop_detail : 0;
        for (unsigned i=0;i<4;i++) stop_text[12+i]="0123456789ABCDEF"[(detail>>(12-i*4))&15u];
        stop_text[16]=0;
        stop_text[8]="0123456789ABCDEF"[error];
        stop_text[10]="0123456789ABCDEF"[fault];
        uint32_t widget=((uint32_t (*)(uint32_t,uint32_t))0xff4b5c98)(dialog,12);
        if (widget) ((void (*)(uint32_t,uint32_t,const char *,uint32_t))0xff644458)
            (widget,0x5000,stop_text,sizeof(stop_text));
    }
    ((void (*)(uint32_t,uint32_t,uint32_t))0xff51e4d8)
        (dialog,12,word & 3u);
    ((void (*)(uint32_t))0xff4b3c64)(dialog);
}
void caf118_movie1_bind(void)
{
    if (!has_caf_resource()) {
        ((void (*)(void))0xff6b0b60)();
        return;
    }
    uint32_t dialog=*(volatile uint32_t *)0x890d4;
    typedef void (*bind_fn)(uint32_t,void *,const struct caf118_row *,uint32_t,uint32_t);
    ((bind_fn)0xff7e0b98)(dialog,(void *)0xc9ecc,movie_rows,4,1);
    show_requested_mode(dialog);
}
int caf118_movie1_dialog(uint32_t dialog, uint32_t unused, uint32_t event,
                         uint32_t action_mask, uint32_t input)
{
    typedef int (*original_fn)(uint32_t,uint32_t,uint32_t,uint32_t,uint32_t);
    if (event!=12 || !has_caf_resource()) {
        int result=((original_fn)0xff6b0bdc)(dialog,unused,event,action_mask,input);
        /* Canon may destroy/switch the dialog while handling the event.
         * Refresh only the still-active, four-row CAF context afterwards. */
        struct caf118_menu_context *current=(void *)0xc9ecc;
        if (*(volatile uint32_t *)0x890d4==dialog && current->dialog==dialog &&
            current->count==4 && has_caf_resource()) show_requested_mode(dialog);
        return result;
    }

    /* Canon's original Movie1 handler maps a zero fifth argument directly to
     * action 1. A nonzero argument runs the native touch/window action decoder;
     * masks 1/2 are touch down/up, NOT physical button numbers. */
    struct caf118_menu_context *context=(void *)0xc9ecc;
    if (context->dialog!=dialog || context->count!=4) return 0;
    uint32_t action=1;
    if (input) {
        uint32_t focus=0;
        ((void (*)(uint32_t,uint32_t *))0xff4b63a8)(dialog,&focus);
        action=((caf118_action)(uintptr_t)context->action)(focus & 0xffffu,12,action_mask,context);
    }
    if (action==1) {
        uint32_t current=caf118_menu_request_word;
        uint32_t mode=current & 3u;
        mode=mode>=2 ? 0 : mode+1;
        /* One aligned volatile store publishes a complete request. */
        caf118_menu_request_word=((current+4u) & ~3u) | mode;
    } else if (action==2) {
        ((void (*)(uint32_t,uint32_t))0xff4b61ec)(dialog,12);
    }
    show_requested_mode(dialog);
    return 0;
}
