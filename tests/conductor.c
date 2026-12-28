/* cc -std=c99 -Wall -Wextra -Werror tests/conductor.c src/room.c src/catalog.c */
#undef NDEBUG
#include <assert.h>
#include <limits.h>
#include <stdio.h>
#include "../src/runtime.h"
#include "../src/catalog.h"
#include "../src/room.h"
#include "../src/exchange.c"

#define PLAT_HOST 1
#define PLAT_WEB 1
#define PLAT_POOL
#define TALA_BANK_H
#define TALA_RADIO_H
#define BIT(k) (1u<<(k))
enum { B_FX,B_SEL,B_ENV,B_LFO,B_EDIT,B_GLO,B_HOME,B_SAVE,B_ARP,B_SEQ,B_PLAY,B_REC,B_OCTDN,B_OCTUP };
enum { EN_SELECT,EN_ALGO,EN_PRESET,EN_K1,EN_K2,EN_K3,EN_K4,NE,NKEYS=27 };
static uint32_t now,keys,tala_buttons;
static int turns[NE],reads,panics,attacks,releases,clocks,plays,fills,prefs,cue,phrase,joins;
static int cancelled,reply,inbox,submits;
static BandPlan submitted;
static TalaRuntime tala_rt;
static uint32_t plat_ms(void) { return now; }
static int plat_enc(int k) { int d=turns[k]; turns[k]=0; ++reads; return d; }
static uint32_t plat_remote_keys(void) { return keys; }
static uint32_t plat_keys(void) { return 0; }
static uint32_t plat_analog_mask(void) { return 0; }
typedef struct { int key,type,vel; } touch_ev_t;
enum { TOUCH_PRESS };
static int touch_take(touch_ev_t *e) { (void)e; return 0; }
static void touch_update(void) {}
static int touch_vel_contact(int k) { (void)k; return 0; }
#include "../platform/device/panel.h"
static TalaPanel tala_panel;

static void bank_scan(void) {}
static int bank_last(void) { return -1; }
static int bank_load(int i) { (void)i; return 0; }
static const char *bank_name(int i) { (void)i; return NULL; }
static int bank_save(int i,const char *s) { (void)i; (void)s; assert(0); return 0; }
void tala_factory(int i) { (void)i; assert(0); }
void tala_resume_silent(void) {}
int tala_can_save(void) { return 1; }
const TalaSnapshot *runtime_read(TalaRuntime *r) { return r->slots; }
uint32_t ingress_frame(const Ingress *q) { return q->cursor; }
bool ingress_control(Ingress *q,uint32_t frame,int op,int d)
{
    assert(q==&tala_rt.input && frame==q->cursor && d);
    assert(op==T_SOURCE || op==T_BEND || op==T_DISMISS || op==T_AUDITION);
    if (op==T_SOURCE) ++clocks;
    return true;
}
bool ingress_key(Ingress *q,uint32_t frame,int key,int vel)
{
    assert(q==&tala_rt.input && frame==q->cursor && key==53);
    if (vel) ++attacks;
    else ++releases;
    return true;
}
bool ingress_midi(Ingress *q,uint32_t f,uint32_t us,int port,int status,int a,int b)
{
    (void)q; (void)f; (void)us; (void)port; (void)status; (void)a; (void)b;
    assert(0); return false;
}
static void app_panic(void);
#include "../platform/device/menu.h"
static void radio_init(void) {}
static void radio_end(void) {}
static uint32_t radio_nonce(void) { return 1; }
static void radio_poll(BandPanel *p) { (void)p; }
static void radio_send(uint32_t ip,const uint8_t *p,unsigned n) { (void)ip; (void)p; (void)n; }
static void radio_begin(BandPanel *p,int role)
{
    p->role=role;
    p->network=role==BAND_HOST ? 5 : 2;
}
static void radio_turn(BandPanel *p,int k,int d) { assert(p->network==3 && k==EN_K1); p->position+=d; }
static void radio_ok(BandPanel *p) { ++p->network; ++joins; }
#include "../platform/device/ensemble_host.h"
static void app_panic(void)
{
    ++panics;
    tala_transport=(tala_buttons&TALA_CHORD) ? TALA_CHORD:0;
    tala_close_menu();
    tala_rt.slots[0].view.drone=0;
    if (band_room.plan.role) band_leave();
}
int tala_band_cancelled(void) { return cancelled; }
int tala_band_submit(const BandPlan *p,const uint8_t sections[4],int guide,int capture)
{
    (void)sections; (void)guide; (void)capture;
    submitted=*p; ++submits;
    return 1;
}
int tala_phrase_request(int action,const BandPhrase *p,int delta,const TalaView *expected)
{
    assert(expected==&tala_rt.slots[0].view);
    assert(!phrase && delta==band_panel.delta);
    assert(!p || p==&band_x.inbox);
    phrase=action; inbox=p!=NULL;
    return 1;
}
int tala_phrase_result(BandPhrase *out) { (void)out; int r=reply; reply=0; return r; }
#include "../platform/device/gestures.h"
/* Count gesture dispatches independently of room acceptance. */
#define band_preferences() (++prefs,band_preferences())
#define band_play() (++plays,band_play())
#define band_fill() (++fills,band_fill())
#define band_send_cue(c) (assert(!cue),cue=(c),band_send_cue(cue))
#include "../platform/device/conductor.h"
#undef band_preferences
#undef band_play
#undef band_fill
#undef band_send_cue

static void poll(uint32_t held)
{
    uint32_t before=tala_buttons,frame=++tala_rt.input.cursor;
    reads=0;
    if (band_controls(held,frame)) assert(tala_buttons==held);
    else {
        assert(before==tala_buttons && !reads && tala_menu.page<9);
        held&=~BIT(B_GLO);
        if (band_room.plan.role) held&=~(BIT(B_SEQ)|TALA_PLAY);
        assert(!tala_gestures(held,frame));
    }
    assert(reads==NE);
}
static void tap(int k) { poll(BIT(k)); poll(0); }
static void turn(int k,int d) { turns[k]=d; poll(0); }
static void hold(int k,int page)
{
    poll(BIT(k)); now+=599; poll(BIT(k)); assert(!tala_menu.page);
    ++now; poll(BIT(k)); assert(tala_menu.page==page);
    now+=650; poll(BIT(k)); poll(0);
}

static void phrase_guards(TalaView *v)
{
    BandPanel *b=&band_panel;
    tap(B_EDIT); turn(EN_SELECT,2);
    tap(B_SEL); assert(!b->confirm && !phrase && b->status==4);
    v->mode=T_COMPOSE; v->band.notes=1;
    tap(B_SEL); assert(b->confirm==PH_KEEP && !phrase);
    turns[EN_K1]=1; tap(B_SEL); assert(!b->confirm && !phrase && b->source);
    turn(EN_K2,INT_MIN); assert(b->delta==-24); turn(EN_K2,INT_MAX); assert(b->delta==24);
    tap(B_SEL); assert(!b->confirm && !phrase && b->status==5);

    /* Two validated, equal-size shares before the second press. */
    Room guest; Exchange x={0}; uint8_t data[BAND_MTU]; uint32_t ip;
    room_init(&guest,BAND_GUEST,42,44100,1,NULL);
    guest.plan.seat=1; guest.members=band_room.members=3;
    guest.epoch=guest.peer_nonce[0]=band_room.epoch;
    band_room.address[1]=7; band_room.peer_nonce[1]=guest.nonce;
    BandPhrase song={.sa=48,.take={.n=1,.events={{0,1,60,90,0}}}};
    for (int i=0;i<2;i++) {
        song.take.events[0].pitch=60+i;
        assert(exchange_share(&x,&guest,&song));
        int n=exchange_tx(&x,&guest,44100+i*1024,&ip,data);
        assert(n>0 && !ip);
        band_receive(7,data,n);
        assert(!b->confirm && band_x.inbox.take.events[0].pitch==60+i);
        tap(B_SEL); assert(b->confirm==PH_KEEP && !phrase);
    }
    now+=3501; tap(B_SEL); assert(!phrase);
    tap(B_SEL); assert(phrase==PH_KEEP && inbox && b->status==1); phrase=0;
    tap(B_SEL); b->phrase=PH_LAYER; tap(B_SEL); assert(b->confirm==PH_LAYER && !phrase);
    b->source=0; tap(B_SEL); assert(b->confirm==PH_LAYER && !phrase);
    ++v->pattern; tap(B_SEL); assert(b->confirm==PH_LAYER && !phrase);
    ++v->band.notes; tap(B_SEL); assert(b->confirm==PH_LAYER && !phrase);
    ++v->phrase_revision; tap(B_SEL); assert(b->confirm==PH_LAYER && !phrase);
    reply=9; band_service(); assert(!b->confirm);
    tap(B_SEL); assert(!phrase); tap(B_SEL); assert(phrase==PH_LAYER && !inbox); phrase=0;
    tap(B_SEL); band_web_action(12); assert(!b->confirm && phrase==PH_LISTEN && inbox); phrase=0;
    for (int i=0;i<7;i++) {
        tap(B_SEL); assert(b->confirm==PH_LAYER && !phrase);
        switch (i) {
        case 0: v->running=1;break;
        case 1: v->rec=T_ARM;break;
        case 2: v->writing=1;break;
        case 3: v->mode=T_LIVE;break;
        case 4: band_room.plan.run=3;break;
        case 5: v->band.run=3;break;
        case 6: cancelled=1;break;
        }
        poll(0); assert(!b->confirm);
        tap(B_SEL); assert(!b->confirm && !phrase && b->status==4);
        v->running=v->writing=cancelled=0; v->rec=T_STEP; v->mode=T_COMPOSE;
        band_room.plan.run=v->band.run=0;
    }
    --v->pattern; v->mode=T_RIYAZ;
}

static void guest_exits(TalaView *v)
{
    for (int i=0;i<8;i++) {
        int before=panics;
        band_open(BAND_GUEST); band_panel.network=5;
        band_room.plan.run=8; band_room.epoch=2;
        band_panel.guide=1; v->drone=3;
        switch (i) {
        case 0: tap(B_SAVE); assert(v->drone==3); tap(B_SAVE); break;
        case 1: poll(TALA_PLAY); poll(BIT(B_SEL)); poll(0); break;
        case 2: band_web_action(6); break;
        case 3: band_panel.network=6; band_service(); assert(band_panel.network==6); break;
        case 4: /* LCD snapshot stalls, but the live audio cursor times out. */
            tala_rt.input.cursor=3*44100; band_service(); assert(band_panel.status==7); break;
        case 5: tap(B_REC); break;
        case 6: case 7:
            tap(B_HOME); poll(BIT(B_ARP)); assert(tala_arp_hold.active);
            cancelled=1; v->band.warning=i==6;
            band_service(); assert(!tala_arp_hold.active && (!v->band.warning || band_panel.status==7));
            cancelled=0; v->band.warning=0; poll(0);
            break;
        }
        assert(panics==before+1 && !v->drone && !band_room.plan.role);
        submits=0; band_service(); assert(submits==(i<6) && !submitted.role && !submitted.run);
        band_service(); assert(submits==(i<6));
    }
}

int main(void)
{
    (void)tala_lights; (void)tala_input_midi; (void)tala_menu_commit;
    band_init();
    TalaView *v=&tala_rt.slots[0].view;
    v->bpm=120; v->sa=48;
    BandPanel *b=&band_panel;
    tap(B_GLO); assert(clocks==1);
    now=UINT32_MAX-400; hold(B_GLO,9); assert(clocks==1);
    turn(EN_SELECT,1); tap(B_SEL); assert(b->role==BAND_GUEST);
    keys=1; poll(0); assert(attacks==1);
    tap(B_SEL); keys=0; poll(0); assert(releases==1);
    keys=1; turn(EN_K1,3); assert(b->position==3 && attacks==1);
    tap(B_SEL); assert(joins==2 && b->network==4);
    keys=0; tap(B_HOME); assert(!tala_menu.page && !b->network);

    hold(B_GLO,9); tap(B_SEL); assert(band_room.plan.role==BAND_HOST);
    poll(BIT(B_ARP)); assert(b->show_key); poll(0); assert(!b->show_key);
    band_room.pending=2; band_room.address[1]=7; band_room.peer_nonce[1]=81;
    turn(EN_SELECT,1); tap(B_SEL); assert(band_room.members==3 && b->status==2);
    Room waiting=band_room;
    band_room.ready=3;assert(room_play(&band_room,0));v->band.run=band_room.plan.run;
    tap(B_SEL);assert(band_room.plan.cue==CUE_SWAP && band_room.plan.target==1);
    tap(B_SEL);assert(band_room.plan.target==1 && b->status==4);
    band_room=waiting;v->band.run=0;
    tap(B_ENV); ++band_room.peer_nonce[1]; tap(B_ENV); assert(band_room.members==3);
    tap(B_ENV); assert(band_room.members==1);
    for (int page=9;page<=14;page++) {
        assert(tala_menu.page==page);
        poll(TALA_PLAY); poll(TALA_PLAY); assert(plays==page-9);
        poll(0); assert(plays==page-8);
        tap(B_EDIT);
    }
    assert(tala_menu.page==9);
    tap(B_EDIT); turn(EN_K1,-1); turn(EN_K2,4); turn(EN_K3,1); turn(EN_K4,1);
    assert(b->score.tabla==255 && b->score.drone==4 && b->score.lock_scale && b->guide && prefs==1);
    assert(!band_room.plan.score.tabla); tap(B_SEL); assert(cue==CUE_SET); cue=0;
    tap(B_HOME); tap(B_GLO); tap(B_PLAY); tap(B_SEQ);
    assert(plays==7 && clocks==1 && fills==1);
    hold(B_SEQ,11); assert(fills==1 && b->choice==CUE_FILL);
    turn(EN_SELECT,-1); turn(EN_K1,-1); tap(B_SEL); assert(cue==CUE_END && b->target==4); cue=0;
    phrase_guards(v);
    tap(B_EDIT); turn(EN_SELECT,-2); turn(EN_K1,2); turn(EN_K2,-1); turn(EN_K3,INT_MAX); turn(EN_K4,-1);
    assert(b->score.style==BAND_ARRANGE && b->score.span==4 && !b->capture && prefs==2);
    assert(b->score.bpm==300 && b->score.pattern==T_PATTERNS-1);
    turn(EN_K3,INT_MIN); assert(b->score.bpm==20); tap(B_SEL); assert(cue==CUE_SET); cue=0;
    tap(B_EDIT); turn(EN_SELECT,-1); turn(EN_K1,2); tap(B_SAVE);
    assert(prefs==3 && band_sections[3]==1); turn(EN_SELECT,1); turn(EN_SELECT,-1); assert(b->field==1);
    tap(B_SEL); assert(cue==CUE_SECTION); cue=0;
    tap(B_EDIT); now=UINT32_MAX-200; tap(B_SAVE); now+=3501; tap(B_SAVE);
    assert(b->network==5); tap(B_SAVE); assert(!b->network);

    band_open(BAND_GUEST); b->network=5;
    tap(B_PLAY); assert(plays==8); tap(B_EDIT); tap(B_SEL); assert(!cue && b->status==8);
    band_room.plan.seat=1; band_room.plan.players=3; band_room.plan.run=2;
    tap(B_EDIT); tap(B_SEL); assert(cue==CUE_FILL && b->status==1);
    tap(B_REC); assert(panics==1 && !tala_menu.page);
    band_room.plan.role=BAND_GUEST;
    poll(TALA_PLAY|BIT(B_SEQ)); band_leave(); poll(TALA_PLAY|BIT(B_SEQ)); poll(0);
    assert(plays==8 && fills==1);
    tala_rt.slots[0].view.mode=T_COMPOSE;
    for (int i=0;i<2;i++) {
        band_room.plan.role=BAND_HOST;
        poll(i ? TALA_PLAY : TALA_REC); poll(TALA_CHORD); poll(TALA_CHORD);
        poll(i ? TALA_REC : TALA_PLAY); poll(0);
        assert(panics==i+2 && !tala_transport && plays==8);
    }
    band_room.plan.role=BAND_HOST;
    poll(BIT(B_GLO)|BIT(B_SEQ)); now+=600; poll(TALA_CHORD|BIT(B_GLO)|BIT(B_SEQ));
    poll(0); assert(panics==4 && !tala_menu.page && clocks==1 && fills==1);
    guest_exits(v);
    puts("Conductor: six pages, raw holds, panel handoff, phrase guards, guest exits and panic passed");
    return 0;
}
