/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "caf118_binding.h"
#include "caf118_native.h"
#include "caf118_liveview.h"
#include "caf118_worker.h"
#include "caf6_app.h"

enum { QSIZE=128, NSTATE=10 };
enum { LV, MOVIE, ZOOM, GUI, AF, HALF, FOCUS, RECORD, LENS, SHOOT };
enum { RECORD_EDGE_WAIT_MS=250 };
static const uint32_t properties[]={
    0x80050022,0x8004001c,0x80050015,0x80020000,0x80000004,
    0x8005000a,0x80050023,0x80030033,0x80030011,0x80040004,
    0x80050013,0x80050002
};
/* Status integers and driver replies are different contracts. User reports
 * 1142 and 1192 establish short integer notifications for AF and shooting
 * type. Decode the eight scalar state fields at their delivered 2/4-byte
 * width, preserving every bit; semantic state checks still gate driving.
 * Keep the existing lens-byte / half-press-prefix contracts unchanged. */
static unsigned payload_width(unsigned index, unsigned bytes)
{
    if (index>=12) return 0;
    if (index==LENS) return bytes>=1 ? 1u : 0u;
    if (index==HALF) return bytes>=2 ? 2u : 0u;
    if (index<NSTATE) return bytes==2 || bytes==4 ? bytes : 0u;
    return bytes==4 ? 4u : 0u; /* ACK and DONE: never widen the protocol. */
}
struct event { uint32_t prop,value,bytes,now,epoch; };
static struct {
    struct caf6_app app;
    struct caf118_capture capture;
    struct event queue[QSIZE];
    uint32_t values[NSTATE],seen,scene,lease,quiet_since,last_epoch;
    uint32_t queued_state[NSTATE],queued_seen;
    volatile uint32_t head,tail,overflow;
    void *volatile token;
    unsigned subscribed,started;
    unsigned record_transition,transition_ready,transition_from_drive;
    uint32_t transition_since,transition_ready_since;
    uint32_t pending_edge_reason,pending_edge_since;
} runtime;
volatile uint32_t caf118_menu_applied_word;
volatile uint32_t caf118_worker_status;
volatile uint32_t caf118_stop_detail;

static void conflict(uint32_t detail)
{
    /* Latch the first worker stop, so returning to the menu cannot overwrite
     * it with subsequent AF activity. This does not authorize a retry. */
    if (!caf118_stop_detail) caf118_stop_detail=detail;
    caf6_app_conflict(&runtime.app);
}

static uint32_t lock(void) { return ((uint32_t (*)(void))0x907c)(); }
static void unlock(uint32_t mask) { ((void (*)(uint32_t))0x9080)(mask); }
void caf118_worker_token(void *token) { runtime.token=token; }
void *caf118_worker_property(uint32_t property, void *private_data,
                             void *data, uint32_t bytes)
{
    (void)private_data;
    struct event event={property,0,bytes,0,caf118_foreign_epoch};
    unsigned index=0;
    while (index<sizeof(properties)/sizeof(*properties) && properties[index]!=property) ++index;
    unsigned width=payload_width(index,bytes);
    unsigned slot=index<12 ? index : 15u;
    unsigned length=bytes<15u ? bytes : 15u;
    uint32_t failure=index>=12 ? 0x16ffu : !data ? 0x1200u | (slot<<4) | length :
        !width ? 0x1100u | (slot<<4) | length :
        caf118_now_ms(&event.now)!=0 ? 0x1400u | slot : 0;
    if (!failure) for (unsigned i=0;i<width;i++)
        event.value|=(uint32_t)((const uint8_t *)data)[i] << (8*i);
    uint32_t mask=lock();
    if (!failure && !runtime.token) failure=0x1300u | slot;
    /* Only idempotent state notifications may be omitted. Keep EVERY change
     * (including A->B->A), and never coalesce command ACK or completion events.
     * Cache only successfully queued states, under the same IRQ guard. */
    unsigned duplicate=!failure && index<NSTATE &&
        (runtime.queued_seen & (1u<<index)) && runtime.queued_state[index]==event.value;
    if (!failure && !duplicate && runtime.head-runtime.tail>=QSIZE) failure=0x1500u | slot;
    if (failure) {
        if (!runtime.overflow) runtime.overflow=failure;
    } else if (!duplicate) {
        runtime.queue[runtime.head%QSIZE]=event; ++runtime.head;
        if (index<NSTATE) {
            runtime.queued_seen|=1u<<index; runtime.queued_state[index]=event.value;
        }
    }
    unlock(mask);
    /* Cleanup occurs even on overflow/malformed data, outside the IRQ guard. */
    if (runtime.token) caf118_property_complete(runtime.token,property);
    return runtime.token;
}
static int pop(struct event *event)
{
    uint32_t mask=lock();
    int present=runtime.tail!=runtime.head;
    if (present) { *event=runtime.queue[runtime.tail%QSIZE]; ++runtime.tail; }
    unlock(mask);
    return present;
}
void caf118_worker_init(void)
{
    /* Called once before subscription; never clears a live callback queue. */
    caf6_app_init(&runtime.app);
    runtime.started=1;
    runtime.last_epoch=caf118_foreign_epoch;
    caf118_worker_status=1; /* waiting for subscription and state snapshot */
}
static uint32_t state_reason(unsigned slot)
{
    uint32_t value=runtime.values[slot];
    return 0x9000u | (slot<<8) | (value<255u ? value : 255u);
}
static uint32_t check_environment(unsigned allow_lv_stop)
{
    uint32_t *s=runtime.values;
    uint32_t missing=((1u<<NSTATE)-1) & ~runtime.seen;
    if (missing) return 0xa000u | missing;
    if (s[LV]!=0 && !(allow_lv_stop && s[LV]==1)) return state_reason(LV);
    if (s[MOVIE]!=2) return state_reason(MOVIE);
    if (s[ZOOM]!=1) return state_reason(ZOOM);
    if (s[LENS]!=1) return state_reason(LENS);
    if (s[SHOOT]!=4) return state_reason(SHOOT);
    if (!(s[AF]==0 || s[AF]==101 || s[AF]==202)) return state_reason(AF);
    if (s[HALF]) return state_reason(HALF);
    if (s[RECORD]>2) return state_reason(RECORD);
    return 0;
}
static uint32_t environment_reason(void) { return check_environment(0); }
static int environment(void) { return environment_reason()==0; }

/* Refusal is distinct from a runtime fault. A later explicit successful
 * enable can clear a refusal, but never clears the existing fault lockout. */
static int is_refusal(uint32_t detail) { return detail>=0x9000u && detail<0xc000u; }
static void refusal(uint32_t detail)
{
    if (!caf118_stop_detail || is_refusal(caf118_stop_detail)) caf118_stop_detail=detail;
}
static int owned_step(void *context, int direction)
{
    (void)context;
    if ((direction!=1 && direction!=-1) || !environment() ||
        runtime.values[GUI] || runtime.values[FOCUS]!=1 ||
        runtime.overflow || runtime.lease!=caf118_foreign_epoch ||
        !caf118_request_hook_verified() || !caf118_af_hook_verified()) return -1;
    uint32_t command=direction>0 ? 1u : 0x8001u;
    if (!caf118_expect_drive(command,runtime.lease)) return -1;
    int result=caf118_request_original(0x80050013,&command,4);
    return runtime.lease==caf118_foreign_epoch ? result : -1;
}
static void consume(const struct event *event)
{
    for (unsigned i=0;i<NSTATE;i++) if (properties[i]==event->prop) {
        if (!(runtime.seen & (1u<<i)) || runtime.values[i]!=event->value) {
            /* Only an observed recording edge can open this bounded pause;
             * initial snapshots must not create a delayed enable request. */
            if (i==RECORD && (runtime.seen & (1u<<RECORD)) &&
                runtime.values[RECORD]==0 && (event->value==1 || event->value==2) &&
                runtime.app.service.mode==2 &&
                runtime.app.error==A6_OK) {
                if (!runtime.pending_edge_reason ||
                    event->now-runtime.pending_edge_since<RECORD_EDGE_WAIT_MS) {
                    runtime.pending_edge_reason=0;
                    runtime.record_transition=1; runtime.transition_ready=0;
                    runtime.transition_from_drive=runtime.app.service.pending.id!=0 ||
                        runtime.app.service.phase==C6_SETTLE;
                    runtime.transition_since=event->now;
                }
            }
            if (i==RECORD && runtime.record_transition) runtime.transition_ready=0;
            runtime.values[i]=event->value;
            runtime.seen|=1u<<i;
            if (i!=FOCUS) ++runtime.scene;
        }
        return;
    }
    if (runtime.app.service.mode==2 && event->epoch!=runtime.lease)
        conflict(0x3000u | caf118_foreign_detail);
    else {
        if (event->prop==0x80050002 && runtime.app.service.mode==2 && !caf118_drive_observed())
            conflict(0x4002u);
        else {
            caf6_app_property(&runtime.app,event->prop,event->value,event->bytes,
                             event->now,runtime.capture.sequence);
            if (runtime.app.error==A6_CONFLICT && !caf118_stop_detail)
                caf118_stop_detail=0x7000u | (event->prop & 255u);
        }
        if (event->prop==0x80050002) caf118_finish_drive();
    }
}
int caf118_worker_cycle(void)
{
    uint32_t now;
    if (!runtime.started) return -1;
    /* Canon init launches other tasks asynchronously. Before registration the
     * clock may still be unavailable; wait with the normal task sleep. Loss
     * of the clock after registration stops the worker instead of extending a
     * pending motor deadline indefinitely. */
    if (caf118_now_ms(&now)) return runtime.subscribed ? -1 : 0;
    if (!runtime.subscribed) {
        if (!*(volatile uint32_t *)0x75450) return 0;
        int rc=caf118_subscribe(properties,sizeof(properties)/sizeof(*properties),
                    caf118_worker_property,0,caf118_worker_token);
        if (rc) { caf118_worker_status=0x100; return -1; }
        runtime.subscribed=1;
        runtime.quiet_since=now;
    }
    if (runtime.overflow) conflict(runtime.overflow);
    uint32_t epoch=caf118_foreign_epoch;
    if (runtime.last_epoch!=epoch) {
        if (runtime.app.service.mode==2) conflict(0x2000u | caf118_foreign_detail);
        runtime.last_epoch=epoch;
        runtime.quiet_since=now;
    }
    /* Bound work even if the property producer keeps publishing. */
    struct event event={0};
    unsigned consumed=0;
    while (consumed<QSIZE && pop(&event)) { consume(&event); ++consumed; }
    /* A callback can enqueue after the cycle's first clock read. All elapsed
     * times below must be relative to a sample after draining those events. */
    if (consumed && caf118_now_ms(&now)) return -1;
    unsigned ready=environment();
    unsigned transition_pause=0;
    unsigned focus=runtime.values[FOCUS];
    unsigned sampling=runtime.app.service.phase==C6_SAMPLE;
    unsigned active=runtime.app.service.phase==C6_WAIT_DRIVE ||
                    runtime.app.service.phase==C6_SETTLE;
    unsigned edge_eligible=(sampling || active) &&
        runtime.app.service.mode==2 && runtime.lease==caf118_foreign_epoch &&
        !runtime.overflow && runtime.values[RECORD]==0 &&
        (focus==1 || focus==3) && !check_environment(1);
    if (!runtime.record_transition && !runtime.pending_edge_reason && edge_eligible &&
        ((sampling && focus==3) || runtime.values[LV]==1)) {
        /* LV may stop before REC in any active phase. Busy alone during
         * our own motor step is normal and must not open this window. */
        runtime.pending_edge_reason=runtime.values[LV]==1 ? 0xd001u : 0x6003u;
        runtime.pending_edge_since=now;
    }
    if (runtime.pending_edge_reason) {
        if (runtime.app.service.mode!=2) runtime.pending_edge_reason=0;
        else if (!edge_eligible || now-runtime.pending_edge_since>=RECORD_EDGE_WAIT_MS) {
            conflict(runtime.pending_edge_reason);
            runtime.pending_edge_reason=0;
        } else transition_pause=1;
    }
    if (runtime.record_transition) {
        if (runtime.app.service.mode!=2 || runtime.overflow ||
            runtime.lease!=caf118_foreign_epoch || check_environment(1) ||
            !(focus==1 || focus==3)) {
            runtime.record_transition=0;
        } else if (now-runtime.transition_since>=3000u) {
            runtime.record_transition=0;
            conflict(0x5000u | ((runtime.values[RECORD]&15u)<<4) |
                     (runtime.values[FOCUS]&15u)); /* bounded transition */
        } else {
            /* An aborted or very short take can return straight to standby.
             * Both endpoints need a stable interval after the last edge. */
            unsigned stable=ready && runtime.values[RECORD]!=1 && runtime.values[FOCUS]==1;
            if (!stable) runtime.transition_ready=0;
            else if (!runtime.transition_ready) {
                runtime.transition_ready=1; runtime.transition_ready_since=now;
            }
            /* When recording interrupted our own command, its SETTLE phase
             * already requires idle plus fresh post-pause frames. Hand off to
             * that phase as soon as recording is steady. */
            unsigned motor_settling=runtime.transition_from_drive &&
                runtime.app.service.phase==C6_SETTLE;
            if (stable && (motor_settling || now-runtime.transition_ready_since>=500u))
                runtime.record_transition=0;
            else transition_pause=1;
        }
    }
    uint32_t request=caf118_menu_request_word;
    uint32_t generation=(request & ~3u)-(runtime.app.menu_word & ~3u);
    if (request!=runtime.app.menu_word && generation && generation<0x80000000u && (request&3u)!=3u) {
        unsigned mode=request & 3u;
        uint32_t reason=!ready ? environment_reason() :
            runtime.values[FOCUS]!=1 ? state_reason(FOCUS) :
            now-runtime.quiet_since<500u ? 0xb001u :
            !caf118_request_hook_verified() ? 0xb002u :
            !caf118_af_hook_verified() ? 0xb003u : 0;
        if (mode==2 && reason) {
            /* Consume a refusal. Never start later because a state changes. */
            runtime.app.menu_word=request;
            caf6_app_select(&runtime.app,0,0,now,runtime.capture.sequence);
            refusal(reason);
        } else {
            if (mode==2) runtime.lease=epoch;
            int result=caf6_app_menu_request(&runtime.app,request,now,runtime.capture.sequence);
            if (mode==2) {
                if (result<0) refusal(0xb004u);
                else if (is_refusal(caf118_stop_detail)) caf118_stop_detail=0;
            } else if (mode==0 && !caf118_stop_detail) caf118_stop_detail=0xb100u;
        }
    }
    struct caf6_frame frame={0};
    frame.now_ms=now; frame.sequence=runtime.capture.sequence;
    int captured=0;
    if (runtime.app.service.mode && ready && !runtime.values[GUI] && !transition_pause)
        captured=caf118_capture_frame(&runtime.capture,&frame);
    /* Incomplete/invalid captures never reuse partially copied pixels. Leave
     * the sequence unchanged so normal stale/drive timeouts still run. */
    if (captured<0) frame.sequence=runtime.app.service.last_frame;
    frame.environment_ok=ready || transition_pause;
    frame.scene_epoch=runtime.scene;
    frame.menu_open=runtime.values[GUI]!=0;
    frame.focus_busy=runtime.values[FOCUS]==3;
    frame.recording_starting=runtime.values[RECORD]==1 || transition_pause;
    /* DONE and the separate focus-idle notification need not arrive together.
     * Retain ownership through the bounded settle phase. owned_step still
     * requires idle, so this cannot issue a second command while busy. */
    unsigned exclusive=caf118_request_hook_verified() && caf118_af_hook_verified() && runtime.lease==caf118_foreign_epoch &&
        (runtime.values[FOCUS]==1 || (active && runtime.values[FOCUS]==3) || transition_pause);
    if (runtime.app.service.mode==2 && !exclusive) {
        unsigned why=!caf118_request_hook_verified() ? 1u :
                     !caf118_af_hook_verified() ? 2u :
                     runtime.lease!=caf118_foreign_epoch ? 3u : 0u;
        conflict(0x6000u | (why<<8) | (runtime.values[FOCUS]&255u));
    }
    caf6_app_tick(&runtime.app,&frame,exclusive,owned_step,0);
    if (runtime.app.service.fault && (!caf118_stop_detail || is_refusal(caf118_stop_detail)))
        caf118_stop_detail=runtime.app.service.fault==C6_MODE ? 0xd000u | (environment_reason() & 0xfffu) :
            0xc000u | runtime.app.service.fault;
    caf118_worker_status=(runtime.app.error<<16) | (runtime.app.service.fault<<8) |
                          runtime.app.service.phase;
    caf118_menu_applied_word=(runtime.app.menu_word & ~3u) | runtime.app.service.mode;
    return 0;
}
void caf118_worker(void *argument)
{
    (void)argument;
    caf118_worker_init();
    while (caf118_worker_cycle()==0) {
        if (caf118_sleep_ms(20)) break;
    }
    conflict(0x8000u);
    caf118_menu_applied_word=runtime.app.menu_word & ~3u;
    caf118_worker_status|=0x80000000u;
}
