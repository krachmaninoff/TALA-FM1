/* Included by fm1-base unity.c or plat_host.c. Link the core separately. */
#include "app.h"
#include "core/tala.h"
#include "core/runtime.h"
#include "core/ingress.h"
#include "core/display.h"
#include "panel.h"

#if FM1B_CPU2 || FM1B_COMPANION || ((FM1B_WIFI || FM1B_BLE) && !(FM1B_WIFI_OWN && FM1B_WIFI_AP && FM1B_BLE_OWN))
#error TALA requires single-core operation with the supported radio profile or radio off
#endif
#ifndef PLAT_HOST
#if FM1B_UAC || FM1B_UAC_OUT || FM1B_AUDIO_ASIDE || FM1B_AUDIO_AHEAD
#error TALA panic requires direct DMA rendering without USB audio
#endif
#endif

static TalaRuntime tala_rt PLAT_POOL;
static TalaDisplay tala_display;
static uint16_t tala_pixels[240 * 240] PLAT_POOL;
static TalaPanel tala_panel;
static uint32_t tala_buttons, tala_message_ms;
static int tala_message;

#ifdef PLAT_HOST
static unsigned tala_nonzero;
#else
static volatile int tala_muting;
unsigned tala_irq_save(void) { return irq_save(); }
void tala_irq_restore(unsigned saved) { irq_restore(saved); }

/* Extend the wrapping 24 MHz timer independently at each endpoint. Keep
   fractional ticks in the anchor. Update even when no MIDI arrives. */
typedef struct { uint32_t tick, us; } TalaClock;
static TalaClock tala_audio_clock, tala_input_clock;

static uint32_t tala_now(TalaClock *clock)
{
    uint32_t elapsed = (plat_ticks24() - clock->tick) / PLAT_TICKS_PER_US;
    clock->tick += elapsed * PLAT_TICKS_PER_US;
    clock->us += elapsed;
    return clock->us;
}
#endif

#include "menu.h"
#include "ensemble_host.h"

void app_init(void)
{
    tala_panel = (TalaPanel){0};
    tala_buttons = 0;
    tala_message = 0;
#ifdef PLAT_HOST
    tala_nonzero = 0;
    runtime_init(&tala_rt, 44100, 1, 0, plat_ms() * 1000u);
#else
    tala_muting = 0;
    tala_audio_clock.tick = plat_ticks24();
    tala_audio_clock.us = 0;
    tala_input_clock = tala_audio_clock;
    runtime_init(&tala_rt, 24000000, 544, 0, 0);
#endif
    tala_backup_busy=0;
    tala_boot_session();
    band_init();
}

void app_render(int32_t *lr, uint32_t n, uint32_t master_q12)
{
#ifdef PLAT_HOST
    uint32_t us = plat_ms() * 1000u;
#else
    uint32_t us = tala_now(&tala_audio_clock);
    if (tala_muting) {
        for (uint32_t i = 0; i < 2 * n; ++i) lr[i] = 0;
        return;
    }
#endif
    if (!runtime_render(&tala_rt, lr, n, master_q12, us)) {
        for (uint32_t i = 0; i < 2 * n; ++i) lr[i] = 0;
        return;
    }
#ifdef PLAT_HOST
    for (uint32_t i = 0; i < 2 * n; ++i) tala_nonzero |= lr[i] != 0;
#endif
}

void app_panic(void)
{
    tala_transport=(tala_buttons&TALA_CHORD) ? TALA_CHORD : 0;
    tala_close_menu();
    /* Foreground only. On one core no render can be in flight here.
       Clear both DMA halves even if no more interrupts will arrive. Keep
       the longer voice/room reset outside the IRQ-masked interval. */
#ifndef PLAT_HOST
    uint32_t flags = irq_save();
    tala_muting = 1;
    audio_silence();
    irq_restore(flags);
#endif
    runtime_panic_stopped(&tala_rt);
#ifdef PLAT_HOST
    tala_nonzero = 0;
#else
    flags = irq_save();
    tala_muting = 0;
    irq_restore(flags);
#endif
    if (band_room.plan.role) band_leave();
}

#include "gestures.h"
#include "conductor.h"

void app_input_only(void)
{
    Ingress *q = &tala_rt.input;
    uint32_t held=plat_buttons();
    int exiting=0;
    if (!band_controls(held,ingress_frame(q))) {
        uint32_t mask=1u<<B_GLO;
        if (band_room.plan.role) mask|=TALA_PLAY|(1u<<B_SEQ);
        exiting=tala_gestures(held&~mask,ingress_frame(q));
    }
    /* Drain during panic, but never let a busy port starve the base
       main loop (including its update service). SysEx stays with fm1-base. */
#ifndef PLAT_HOST
    tala_now(&tala_input_clock);
#endif
    uint32_t pkt;
    int port;
    for (unsigned i = 0; i < 32 && plat_midi_in(&pkt, &port); ++i) {
        if (tala_transport==TALA_CHORD || (port != PORT_USB && port != PORT_TRS)) continue;
#ifdef PLAT_HOST
        uint32_t us = plat_ms() * 1000u;
#else
        uint32_t stamp = plat_midi_in_t24();
        uint32_t us = tala_now(&tala_input_clock);
        us -= (tala_input_clock.tick + PLAT_TICKS_PER_US - 1u - stamp) / PLAT_TICKS_PER_US;
#endif
        tala_input_midi(q,us,port==PORT_USB ? 0 : 1,(pkt>>8)&255,(pkt>>16)&255,pkt>>24);
    }
    if (exiting) tala_audition(ingress_frame(q),0);
    plat_leds(tala_lights(held,plat_ms()), tala_panel.held);
}

#ifndef PLAT_HOST
/* Before app_init and the input scheduler: no touch, MIDI or audio access. */
static int title_rect(void *ctx, unsigned x, unsigned y, unsigned w, unsigned h,
                      const uint16_t *wire)
{
    (void)ctx;
    lcd_blit(x,y,w,h,wire);
    lcd_sync();
    return 1;
}

void app_splash(void)
{
    TalaView title={.title=1};
    tala_draw(tala_pixels,&title);
    tala_display_invalidate(&tala_display);
    tala_display_present(&tala_display,tala_pixels,title_rect,0);
}
#endif

static int tala_rect(void *ctx, unsigned x, unsigned y, unsigned w, unsigned h,
                     const uint16_t *wire)
{
    (void)ctx;
    lcd_blit(x, y, w, h, wire);
#ifndef PLAT_HOST
    /* lcd_blit starts DMA. Overlap input service, then wait before the
       planner may overwrite the single wire-order buffer for the next tile. */
    app_input_only();
    lcd_sync();
#ifdef TALA_RADIO_WIFI
    /* Long redraws share the foreground with the AP/STA receive ring. */
    if (band_panel.network==5) plat_yield();
#endif
#endif
    return 1;
}

static void tala_present(void)
{
    const TalaView *v=&runtime_read(&tala_rt)->view;
#ifndef PLAT_HOST
    /* Avoid a full render and tile scan every 16 ms when multiple active
       inserts compete with a busy accompaniment. Input still runs on each
       foreground pass. Always prioritize the playing position and edits. */
    static uint32_t last;
    static int beat, note, state, focus;
    unsigned active=0;
    for (unsigned i=FX_DELAY;i<FX_PAGES;i++) {
        const int *p=v->param[i];
        if (v->bypass&(1<<i)) continue;
        active+=i==FX_EQ ? (p[0]!=50 || p[1]!=50 || p[2]!=50) : p[0]!=0;
    }
    uint32_t now=plat_ms();
    int current=v->running|v->lost<<1|v->uncertain<<2|v->fx<<3;
    if (active>=3 && !v->fx && v->running && v->drone && now-last<32u &&
        state==current && beat==v->beat && note==v->note && focus==v->focus &&
        v->focus_ms>32 && v->strike_ms>32) return;
    state=current; beat=v->beat; note=v->note; focus=v->focus; last=now;
#endif
    if (tala_menu.page>=9) tala_menu.band=band_panel;
    if (tala_menu.page) tala_menu_draw(tala_pixels,v,&tala_menu);
    else tala_draw(tala_pixels,v);
    tala_display_present(&tala_display, tala_pixels, tala_rect, 0);
}

void app_ui_init(void)
{
    touch_on(1);
    tala_buttons = plat_buttons(); /* no PLAY edge from a boot chord */
    if (tala_buttons&TALA_REC) tala_transport=TALA_CHORD;
    tala_message = 0;
    tala_display_invalidate(&tala_display);
    tala_present();
}

void app_say(const char *a, const char *b)
{
    if (!a) a = "";
    if (!b) b = "";
    ann_say(a, b, ANN_NOW);
    cv_begin(240, 44, RGB(40, 23, 16));
    cv_text(8, 3, &FONT_S, a, C_WHITE);
    cv_text(8, 23, &FONT_S, b, APP_SPLASH_RGB);
    cv_blit(0, 98);
    tala_display_invalidate(&tala_display);
    tala_message_ms = plat_ms();
    tala_message = 1;
}

void app_frame(void)
{
    app_input_only();
    tala_menu_commit();
    band_service();
    if (tala_message && plat_ms() - tala_message_ms < 1500u) return;
    tala_message = 0;
    tala_present();
}

#ifdef PLAT_HOST
int app_expect(const char *what, int *got)
{
    const TalaSnapshot *s = runtime_read(&tala_rt);
    if (!strcmp(what, "nonzero")) { *got = tala_nonzero; return 1; }
#define TALA_FIELD(f) if (!strcmp(what, #f)) { *got = s->view.f; return 1; }
    TALA_FIELD(running) TALA_FIELD(note) TALA_FIELD(beat) TALA_FIELD(count)
    TALA_FIELD(group) TALA_FIELD(cycle) TALA_FIELD(bpm) TALA_FIELD(pattern)
    TALA_FIELD(peak) TALA_FIELD(clips) TALA_FIELD(drone) TALA_FIELD(fill)
    TALA_FIELD(external) TALA_FIELD(lock) TALA_FIELD(lost) TALA_FIELD(uncertain)
    TALA_FIELD(fx) TALA_FIELD(fx_page) TALA_FIELD(bypass) TALA_FIELD(voice) TALA_FIELD(mode) TALA_FIELD(motion)
    TALA_FIELD(sa) TALA_FIELD(mix) TALA_FIELD(bol) TALA_FIELD(strike_ms)
    TALA_FIELD(octave) TALA_FIELD(scale) TALA_FIELD(title)
    TALA_FIELD(bend) TALA_FIELD(bend_range) TALA_FIELD(latch_count) TALA_FIELD(pad)
    TALA_FIELD(cursor) TALA_FIELD(melody) TALA_FIELD(lane) TALA_FIELD(seq_note) TALA_FIELD(arp_count)
    TALA_FIELD(rec) TALA_FIELD(grid) TALA_FIELD(leadin) TALA_FIELD(loop_voice) TALA_FIELD(live_count)
    TALA_FIELD(interval) TALA_FIELD(tuning)
#undef TALA_FIELD
    return 0;
}
#endif
