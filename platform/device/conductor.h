/* Foreground, after menu, radio, gestures and the band's app callbacks. */
#ifndef TALA_CATALOG_H
#include "core/catalog.h"
#endif

static void band_local_pattern(void)
{
    BandPanel *b=&band_panel;
    b->section&=3;
    int i=band_sections[b->section];
    b->field=i==BAND_NONE ? b->score.pattern : i;
}

static int band_step(int i,int d,int lo,int hi)
{
    return d<lo-i ? lo : d>hi-i ? hi : i+d;
}

static void band_turn(int page,int k,int d)
{
    BandPanel *b=&band_panel;
    BandScore *s=&b->score;
    if (page==9) {
        if (b->network && b->network!=5) radio_turn(b,k,d);
        else if (k==EN_SELECT) b->choice=tala_wrap(b->choice,d,b->network ? BAND_SEATS : 2);
    } else if (page==10) {
        if (k==EN_K1 || k==EN_K2) {
            uint8_t *owner=k==EN_K1 ? &s->tabla : &s->drone;
            int i=tala_wrap(*owner==BAND_NONE ? BAND_SEATS : *owner,d,BAND_SEATS+1);
            *owner=i==BAND_SEATS ? BAND_NONE : i;
        } else if (k==EN_K3) s->lock_scale=d>0;
        else if (k==EN_K4 && b->guide!=(d>0)) { b->guide=d>0; band_preferences(); }
    } else if (page==11) {
        if (k==EN_SELECT) b->choice=1+tala_wrap(b->choice-1,d,CUE_END);
        if (k==EN_K1) b->target=tala_wrap(b->target,d,BAND_SEATS);
    } else if (page==12) {
        if (k==EN_SELECT) b->phrase=1+tala_wrap(b->phrase-1,d,PH_CLEAR);
        if (k==EN_K1) b->source=d>0;
        if (k==EN_K2) b->delta=band_step(b->delta,d,-24,24);
    } else if (page==13) {
        if (k==EN_SELECT) s->style=tala_wrap(s->style,d,BAND_STYLES);
        if (k==EN_K1) s->span=1<<tala_wrap(s->span/2,d,3);
        if (k==EN_K2 && b->capture!=(d>0)) { b->capture=d>0; band_preferences(); }
        if (k==EN_K3) s->bpm=band_step(s->bpm,d,20,300);
        if (k==EN_K4) s->pattern=tala_wrap(s->pattern,d,T_PATTERNS);
    } else {
        if (k==EN_SELECT) {
            b->section=tala_wrap(b->section,d,4);
            band_local_pattern();
        }
        if (k==EN_K1) b->field=tala_wrap(b->field,d,T_PATTERNS);
    }
}

/* A turn cancels even a simultaneous second press. Bind ENV to the peer,
   not just the seat: a timeout can recycle it between presses. */
static void band_action(int page,uint32_t down,uint32_t now)
{
    static uint32_t since,peer,revision;
    static int source,pattern,notes;
    BandPanel *b=&band_panel;
    int host=band_room.plan.role==BAND_HOST;
    int prior=b->confirm;
    int sel=down==(1u<<B_SEL),save=down==(1u<<B_SAVE);
    int write=page==12 && (b->phrase==PH_KEEP || b->phrase==PH_LAYER);
    /* Check every poll, including the release between presses. A scheduled
       run can replace the local turn before the audio view shows PLAY. */
    if (page==12 && (prior || (write && sel))) {
        const TalaView *v=&runtime_read(&tala_rt)->view;
        int blocked=!band_room.plan.role || b->network!=5 || band_room.plan.run ||
            tala_band_cancelled() || v->band.run || v->running || v->mode!=T_COMPOSE ||
            v->rec>=T_ARM || v->writing || (unsigned)v->pattern>=T_PATTERNS;
        int n=b->source ? band_x.inbox.take.n:v->band.notes;
        /* An empty local turn may still fall back to the Compose take. */
        if (write && (blocked || (b->source && !n))) {
            b->confirm=0;
            b->status=blocked ? 4:5;
            return;
        }
        if (prior && (prior!=b->phrase || source!=b->source || pattern!=v->pattern ||
                      notes!=n || revision!=v->phrase_revision)) {
            prior=b->confirm=b->status=0;
        }
        if (write && sel) {source=b->source;pattern=v->pattern;notes=n;revision=v->phrase_revision;}
    }
    if (prior && now-since>3500u) {
        prior=b->confirm=0;
        if (b->status==3) b->status=0;
    }
    if (!down) return;
    b->confirm=b->status=0;
    int guard=0,seat=b->choice;
    if (page==9) {
        if (b->network!=5) {
            if (sel) {
                if (b->network) radio_ok(b);
                else band_open(seat ? BAND_GUEST : BAND_HOST);
            }
            return;
        }
        if (save) guard=PH_CLEAR+1;
        if (host && down==(1u<<B_ENV) && seat>0 && seat<BAND_SEATS && band_room.address[seat]) {
            guard=PH_CLEAR+1+seat;
            if (peer!=band_room.peer_nonce[seat]) prior=0;
            peer=band_room.peer_nonce[seat];
        }
        if (sel) {
            const BandPlaying *a=&runtime_read(&tala_rt)->view.band;
            if (a->run && a->run==band_room.plan.run && !(host && band_room.pending)) {
                /* One-shot pass: advance from the current lead, not the
                   highlighted Lobby seat. Never target a withdrawn player. */
                unsigned from=a->leader<BAND_SEATS ? a->leader:a->seat;
                b->status=4;
                for (unsigned j=1;j<BAND_SEATS;j++) {
                    unsigned to=(from+j)%BAND_SEATS;
                    if (!(band_room.plan.players&(1u<<to))) continue;
                    if (room_cue(&band_room,CUE_SWAP,to,0,NULL)) b->status=1;
                    break;
                }
            } else if (host && (!a->run || (seat>0 && seat<BAND_SEATS && (b->request&(1u<<seat)))))
                b->status=room_confirm(&band_room,seat) ? 2 : 4;
        }
    } else if (write && sel) guard=b->phrase;
    if (guard && guard!=prior) {
        b->confirm=guard;
        b->status=3;
        since=now;
        return;
    }
    if (page==9) {
        if (save) band_disconnect();
        else if (guard) b->status=room_remove(&band_room,seat) ? 9 : 7;
    } else if (page==14 && save) {
        band_sections[b->section]=b->field;
        band_preferences();
        b->status=9;
    } else if (sel) {
        if (page==12) {
            int ok=band_phrase(b->phrase,pattern,revision);
            if (!b->status) b->status=ok ? 9 : 5;
        } else if (!host && page!=11) b->status=8;
        else {
            int ok=band_send_cue(page==11 ? b->choice : page==14 ? CUE_SECTION : CUE_SET);
            if (!b->status) b->status=ok ? (host ? 2 : 1) : 4;
        }
    }
}

/* Normal gestures may store masked buttons. Use raw edges for these holds. */
static int band_hold(TalaHold *h,uint32_t bit,uint32_t held,uint32_t down,uint32_t now)
{
    if (down&bit) *h=(TalaHold){now,1};
    if (!h->active) return 0;
    if (now-h->since>=600u) { h->active=0; return 2; }
    if (!(held&bit)) { h->active=0; return 1; }
    return 0;
}

static int band_controls(uint32_t held,uint32_t frame)
{
    static TalaHold glo,seq;
    static uint32_t previous,play;
    BandPanel *b=&band_panel;
    int page=tala_menu.page,linked=band_room.plan.role!=BAND_OFF;
    int password=page==9 && b->network==3;
    uint32_t now=plat_ms(),fresh=held&~tala_buttons,down=fresh&~previous;
    /* If a link drops during a masked press, consume its apparent new edge
       once, before the ordinary transport can interpret it as a new tap. */
    int carry=!linked && (fresh&previous&(TALA_PLAY|(1u<<B_SEQ)));
    previous=held;
    int next=-1;
    if (tala_transport==TALA_CHORD || (held&TALA_CHORD)==TALA_CHORD ||
        (page>=9 && (down&TALA_REC))) {
        glo.active=seq.active=play=0;
        if (tala_transport==TALA_CHORD) return 0;
        app_panic();
        tala_transport=TALA_CHORD;
    } else {
        if (tala_transport || (page<9 && (held&TALA_REC))) {
            glo.active=seq.active=play=0;
            return 0;
        }
        if (!linked) seq.active=play=0;
        if (linked && (down&TALA_PLAY)) play=1;
        if (play && !(held&TALA_PLAY)) {
            play=0;
            band_play();
            if (linked && !band_room.plan.role) {
                /* Guest PLAY left the room. Don't act on another button
                   against the old page, or release a pending fill. */
                glo.active=seq.active=down=0;
                carry=1;
            }
        }
        int g=band_hold(&glo,1u<<B_GLO,held,down,now);
        int s=linked ? band_hold(&seq,1u<<B_SEQ,held,down,now) : 0;
        if (g==1 && !linked) ingress_control(&tala_rt.input,frame,T_SOURCE,1);
        if (s==1) band_fill();
        if (g==2) next=9;
        else if (s==2) next=11;
        if (page>=9) {
            if (down&(1u<<B_HOME)) {
                glo.active=seq.active=0;
                next=0;
                if (b->network && b->network!=5) band_leave();
            } else if (down&(1u<<B_EDIT)) next=page==14 ? 9 : page+1;
        } else if (next<0 && !carry) return 0;

        if (next>=0) {
            tala_cancel_holds();
            if (page<9 && (tala_buttons&(1u<<B_ENV))) ingress_control(&tala_rt.input,frame,T_BEND,-1);
            b->confirm=b->status=0;
            band_page(next);
            if (next==9) b->choice=0;
            if (next==11) b->choice=CUE_FILL;
            if (next==12 && !b->phrase) b->phrase=PH_LISTEN;
            if (next==14) band_local_pattern();
        }
    }
    int panic=tala_transport==TALA_CHORD;
    int editing=!panic && page>=9 && next<0;
    for (int k=0;k<NE;k++) {
        int d=plat_enc(k);
        if (editing && d) {
            down=0;
            b->confirm=b->status=0;
            band_turn(page,k,d);
        }
    }
    if (editing) band_action(page,down,now);
    b->show_key=tala_menu.page==9 && b->network==5 && band_room.plan.role==BAND_HOST && (held&(1u<<B_ARP));
    int mute=panic || password || (tala_menu.page==9 && b->network==3);
    panel_poll(&tala_panel,&tala_rt.input,frame,mute);
    if (panic) tala_forwarded=0;
    else if (!mute) tala_forwarded=tala_panel.held;
    else {
        uint32_t up=tala_forwarded & ~tala_panel.held;
        for (int k=0;k<NKEYS;k++) if (up&(1u<<k)) ingress_key(&tala_rt.input,frame,53+k,0);
        tala_forwarded&=tala_panel.held;
    }
    tala_buttons=held;
    return 1;
}
