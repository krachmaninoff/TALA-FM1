/* Foreground bridge: only validated plans and explicit phrase requests cross
   into the audio owner. Wireless and rehearsal use identical packets. */
#ifndef TALA_CATALOG_H
#include "core/catalog.h"
#endif
#ifndef TALA_EXCHANGE_H
#include "core/exchange.h"
#endif
#include "radio.h"
static Room band_room PLAT_POOL;
static Exchange band_x PLAT_POOL;
static BandPhrase band_offer PLAT_POOL;
static BandPanel band_panel;
static uint8_t band_sections[4], band_last_hit;
static uint32_t band_flash_until;
static int band_dirty;

static void band_preferences(void)
{
    band_dirty=1;
}

/* Invalidate even equal-length replacements. Web shortcuts can change
   source without a panel turn, and a pending reply can replace the turn. */
static void band_cancel_phrase(void)
{
    if (band_panel.confirm==PH_KEEP || band_panel.confirm==PH_LAYER) {
        band_panel.confirm=0;
        if (band_panel.status==3) band_panel.status=0;
    }
}

static void band_page(int page)
{
    int was=tala_menu.page;
    if (!was && page) {
        uint32_t frame=ingress_frame(&tala_rt.input);
        ingress_control(&tala_rt.input,frame,T_DISMISS,1);
        tala_audition(frame,1);
    } else if (was && !page) tala_audition(ingress_frame(&tala_rt.input),0);
    tala_close_menu();
    tala_menu.page=page;
    band_panel.confirm=band_panel.status=band_panel.show_key=0;
    if (page==9) band_panel.choice=0;
    if (page==11) band_panel.choice=CUE_FILL;
    if (page==12) band_panel.phrase=PH_LISTEN;
    if (page==14) {
        int pattern=band_sections[band_panel.section];
        band_panel.field=pattern<T_PATTERNS ? pattern:band_panel.score.pattern;
    }
}

static void band_leave(void)
{
    radio_end();
    exchange_reset(&band_x);
    band_room=(Room){0};
    band_panel=(BandPanel){0};
    if (tala_menu.page>=9) band_page(0);
    band_preferences();
}

/* A guest's local drone setting can be nonzero but inaudible while the
   host owns backing. Silence and retire pending audio before unlinking;
   app_panic itself completes the foreground cleanup via band_leave. */
static void band_disconnect(void)
{
    if (band_room.plan.role==BAND_GUEST) app_panic();
    else band_leave();
}

static void band_init(void)
{
    radio_init();
    band_leave();
    for (int i=0;i<4;i++) band_sections[i]=BAND_NONE;
    band_dirty=0;
}

static void band_open(int role)
{
    BandPanel *b=&band_panel;
    if (band_room.plan.role || tala_backup_busy || tala_pending || tala_band_cancelled()) {b->status=4;return;}
    const TalaView *v=&runtime_read(&tala_rt)->view;
    if (v->running || v->rec>=T_ARM || v->external || v->writing) {b->status=4;return;}
    *b=(BandPanel){.score={.bpm=v->bpm,.pattern=v->pattern,.sa=v->sa,.scale=v->scale,
        .tuning=v->tuning,.style=BAND_TRADE,.span=1},.capture=1,.phrase=PH_LISTEN};
    band_page(9);
    radio_begin(b,role);
    if (b->network==6) return;
#ifdef PLAT_HOST
    room_init(&band_room,role,radio_nonce(),44100,1,&b->score);
#else
    room_init(&band_room,role,radio_nonce(),24000000,544,&b->score);
#endif
    band_preferences();
}

static int band_send_cue(int cue)
{
    Room *r=&band_room;
    BandPanel *b=&band_panel;
    if (!r->plan.role || b->network!=5) return 0;
    BandScore score=b->score;
    if (cue==CUE_SET || cue==CUE_SECTION) {
        if (r->plan.role!=BAND_HOST) {b->status=8;return 0;}
        unsigned available=r->plan.run ? r->plan.players:r->members;
        if ((score.tabla!=BAND_NONE && !(available&(1u<<score.tabla))) ||
            (score.drone!=BAND_NONE && !(available&(1u<<score.drone)))) {
            b->status=10;return 0;
        }
        const TalaView *v=&runtime_read(&tala_rt)->view;
        score.sa=v->sa;score.scale=v->scale;score.tuning=v->tuning;
        if (cue==CUE_SECTION) {
            int pattern=band_sections[b->section];
            if (pattern>=T_PATTERNS) {b->status=10;return 0;}
            score.pattern=pattern;
        }
        if (!r->plan.run) {
            r->plan.score=r->plan.next=b->score=score;
            return 1;
        }
    }
    int ok=room_cue(r,cue,b->target,b->section,cue>=CUE_SECTION?&score:0);
    if (ok && cue==CUE_SECTION) b->score=score;
    return ok;
}

static void band_fill(void)
{
    band_panel.status=band_send_cue(CUE_FILL)?1:4;
}

static void band_play(void)
{
    Room *r=&band_room;
    band_cancel_phrase();
    if (!r->plan.role || band_panel.network!=5) return;
    int ok;
    if (r->plan.run) {
        if (r->plan.role==BAND_GUEST) {band_disconnect();return;}
        ok=band_send_cue(CUE_END);
    } else ok=room_play(r,ingress_frame(&tala_rt.input));
    band_panel.status=ok ? 1:4;
}

static int band_phrase(int action,int pattern,uint32_t revision)
{
    BandPanel *b=&band_panel;
    band_cancel_phrase();
    if (!band_room.plan.role || b->network!=5) return 0;
    if (b->source && action==PH_CLEAR) {band_x.inbox.take.n=0;return 1;}
    if (b->source && !band_x.inbox.take.n && action!=PH_ANSWER) return 0;
    const TalaView *v=&runtime_read(&tala_rt)->view;
    if (((action==PH_KEEP || action==PH_LAYER) && (v->pattern!=pattern || v->phrase_revision!=revision)) ||
        !tala_phrase_request(action,b->source ? &band_x.inbox:0,b->delta,v)) {b->status=4;return 0;}
    b->status=1;
    return 1;
}

static void band_receive(uint32_t ip,const uint8_t *data,unsigned n)
{
    if (!band_room.plan.role || band_panel.network!=5) return;
    if (room_rx(&band_room,ip,data,n,ingress_frame(&tala_rt.input))) {
        if (band_room.plan.run || (band_room.plan.role==BAND_GUEST && band_room.lost)) band_cancel_phrase();
    } else if (exchange_rx(&band_x,&band_room,ip,data,n)==2) {
        band_panel.confirm=0;
        band_panel.status=9;
    }
}

static void band_service(void)
{
    Room *r=&band_room;
    BandPanel *b=&band_panel;
    if (tala_band_cancelled()) {
        if (r->plan.role) {
            int lost=runtime_read(&tala_rt)->view.band.warning;
            /* Also retire queued inputs and short ARP holds: releasing one
               after a guest watchdog or MIDI panic must not restart drones. */
            band_disconnect();
            if (lost) {band_page(9);b->status=7;}
        }
        band_dirty=1;
    }
    int result=tala_phrase_result(&band_offer);
    if (result==11) result=exchange_share(&band_x,r,&band_offer)?9:4;
    if (result) {band_cancel_phrase();b->status=result;}
    if (r->plan.role) {
        radio_poll(b);
        if (b->network==6) {band_disconnect();band_page(9);b->network=6;return;}
        if (b->network!=5) return;
        const TalaSnapshot *snap=runtime_read(&tala_rt);
        const BandPlaying *a=&snap->view.band;
        uint32_t now=ingress_frame(&tala_rt.input);
        if (band_last_hit!=a->hits) {band_last_hit=a->hits;band_flash_until=now+r->hz/5;}
        room_poll(r,now,a,snap->view.voice,(int32_t)(band_flash_until-now)>0);
        if (r->lost && r->plan.role==BAND_GUEST) {
            app_panic();band_page(9);b->status=7;return;
        }
        if (r->plan.role==BAND_HOST) {
            unsigned gone=b->members & ~r->members;
            if (b->score.tabla<5 && (gone & (1u<<b->score.tabla))) b->score.tabla=0;
            if (b->score.drone<5 && (gone & (1u<<b->score.drone))) b->score.drone=0;
            if (gone) { b->status=7; b->confirm=0; }
        }
        b->seat=r->plan.seat;b->ready=r->ready;b->locked=r->locked;
        b->members=r->members;b->request=r->pending;b->cue=r->plan.cue;b->at=r->plan.at;
        b->sync_samples=r->samples;b->want=r->want;b->starting=r->plan.run && !a->run;
        if (tala_menu.page==9 && !b->confirm) {
            /* Derive the prompt from the acknowledged roster, not the last tap. */
            if ((b->status==1 || b->status==2 || b->status==4 || b->status==7) &&
                (r->plan.run || (r->ready&~1u) || r->pending)) b->status=0;
            unsigned peer=r->plan.role==BAND_HOST ? (unsigned)b->choice:0;
            b->quiet=peer<BAND_SEATS && (peer ? r->address[peer]!=0:r->epoch && r->plan.role==BAND_GUEST) &&
                (int32_t)(now-r->seen[peer])>(int32_t)(r->hz/2);
        }
        b->notes=b->source ? band_x.inbox.take.n:a->notes;
        if (r->plan.role==BAND_GUEST && r->epoch) b->score=r->plan.score;
        if (b->network==5 && r->plan.role==BAND_HOST && r->pending && !b->choice && tala_menu.page==9)
            for (int i=1;i<5;i++) if (r->pending&(1u<<i)) {b->choice=i;break;}
        uint8_t data[BAND_MTU];uint32_t ip;
        for (int i=0;i<5;i++) {
            int n=room_tx(r,ingress_frame(&tala_rt.input),&ip,data);
            if (!n) break;
            radio_send(ip,data,n);
        }
        int n=exchange_tx(&band_x,r,now,&ip,data);
        if (n) radio_send(ip,data,n);
    }
    if (band_dirty || r->plan.role) {
        /* Reserve a short silent handoff window on the host. Even if the
           goodbye datagram is lost, the old guest's lease expires first. */
        BandPlan plan=r->plan;
        if (r->hold&PART_TABLA) plan.score.tabla=plan.next.tabla=BAND_NONE;
        if (r->hold&PART_DRONE) plan.score.drone=plan.next.drone=BAND_NONE;
        if (tala_band_submit(&plan,band_sections,b->guide,b->capture)) band_dirty=0;
    }
}

#ifdef PLAT_WEB
static void band_web_action(int code)
{
    switch(code) {
    case 1: case 2: band_open(code);break;
    case 3:
        for (int i=1;i<5;i++) if (room_confirm(&band_room,i)) {band_panel.status=2;break;}
        break;
    case 4: room_ready(&band_room,1);break;
    case 5: band_play();break;
    case 6: band_disconnect();break;
    case 7: band_page(9);break;
    case 8: band_page(tala_menu.page>=9 && tala_menu.page<14?tala_menu.page+1:9);break;
    case 9: band_page(0);break;
    case 10: band_fill();break;
    case 11: band_panel.source=0;band_phrase(PH_SHARE,0,0);break;
    case 12: band_panel.source=1;band_phrase(PH_LISTEN,0,0);break;
    }
}
#endif
