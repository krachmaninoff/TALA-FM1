/* Foreground, after menu.h. A single bit is an undecided Compose tap;
   both bits mean panic already fired. Never time out into a write. */
static void tala_transport_input(uint32_t held,uint32_t down,uint32_t frame,int compose)
{
    uint32_t pair=held&TALA_CHORD;
    if (tala_transport==TALA_CHORD) {
        if (!pair) tala_transport=0;
        return;
    }
    if (pair==TALA_CHORD || (!compose && (down&TALA_REC))) {
        app_panic();
        tala_transport=TALA_CHORD;
        return;
    }
    if (tala_transport && !(pair&tala_transport)) {
        int action=tala_transport==TALA_PLAY ? T_PLAY : T_RECORD;
        tala_transport=0;
        if (compose && !ingress_control(&tala_rt.input,frame,action,1)) {
            app_panic();
            tala_transport=TALA_CHORD;
            return;
        }
    }
    if (compose && (down&TALA_CHORD)) {
        tala_cancel_holds();
        tala_transport=pair;
    }
}

static uint32_t tala_lights(uint32_t held,uint32_t now)
{
    const TalaView *v=&runtime_read(&tala_rt)->view;
    uint32_t lights=held&~TALA_CHORD;
    if (v->running) lights|=TALA_PLAY;
    if (v->rec==T_REC || v->rec==T_DUB || (v->rec==T_ARM && !(now&256u))) lights|=TALA_REC;
    return lights;
}

/* Return true when audition should end after this poll's MIDI drain. */
static int tala_gestures(uint32_t held,uint32_t frame)
{
    static const int enc[NE] = {
        [EN_SELECT] = T_MODE, [EN_ALGO] = T_SCALE, [EN_PRESET] = T_VOICE,
        [EN_K1] = T_K1, [EN_K2] = T_K2, [EN_K3] = T_K3, [EN_K4] = T_K4
    };
    static const int buttons[][2] = {
        {B_PLAY, T_PLAY}, {B_HOME, T_HOME}, {B_SEL, T_ACK}, {B_GLO, T_SOURCE},
        {B_FX, T_FX}, {B_SEQ, T_FILL}
    };
    Ingress *q=&tala_rt.input;
    uint32_t down=held&~tala_buttons;
    const TalaSnapshot *s=runtime_read(&tala_rt);
    int compose=s->view.mode==T_COMPOSE && !s->view.fx;
    int menu=tala_menu.page;
    uint32_t previous=tala_transport;
    tala_transport_input(held,down,frame,compose && !menu);
    if (!tala_transport) {
        tala_menu_input(held,down,frame,compose);
        if (tala_menu.page && (!menu || tala_audition_epoch!=q->request))
            tala_audition(frame,1);
    }
    int mute=tala_transport==TALA_CHORD;
    if (!tala_transport) {
        if (((held^tala_buttons)&(1u<<B_ENV)) || (previous && (held&(1u<<B_ENV))))
            ingress_control(q,frame,T_BEND,(held&(1u<<B_ENV)) ? 1 : -1);
        if (menu<2 && (down & (1u<<B_OCTDN))) ingress_control(q,frame,T_OCTAVE,-1);
        if (menu<2 && (down & (1u<<B_OCTUP))) ingress_control(q,frame,T_OCTAVE,1);
    } else if (!mute && ((tala_buttons&~held)&(1u<<B_ENV))) {
        ingress_control(q,frame,T_BEND,-1);
    }

    /* Sessions and erase settings consume new attacks. Expression and
       backing are playable under audition. Guard the exit scan as well. */
    int page=tala_menu.page;
    int block=tala_transport || (menu && !page) || (page>=2 && page<=4) || page==8;
    panel_poll(&tala_panel,q,frame,block);
    if (block && !mute) {
        uint32_t up=tala_forwarded & ~tala_panel.held;
        for (int k=0;up && k<NKEYS;k++) if (up&(1u<<k)) {
            ingress_key(q,frame,53+k,0);
            up &= ~(1u<<k);
        }
        tala_forwarded &= tala_panel.held;
    } else tala_forwarded=mute ? 0 : tala_panel.held;
    if (!tala_transport && menu<2 && menu==page) {
        if (menu==1) down &= TALA_PLAY|(1u<<B_SEQ);
        for (unsigned i = 0; i < sizeof buttons / sizeof buttons[0]; ++i)
            if (down & (1u << buttons[i][0]))
                ingress_control(q, frame, buttons[i][1], 1);
    }
    tala_buttons=held;
    int erase=menu==8 && page==8 && (down&(1u<<B_SEL)) && !(held&TALA_CHORD);
    for (int i=0;i<NE;++i) {
        int delta=plat_enc(i);
        if (tala_transport || !delta) continue;
        if (menu>=2 || page>=2) {
            if (!tala_pending && page>=2) tala_menu_turn(i,delta,frame);
            erase=0;
            continue;
        }
        if (page==1 && !(i==EN_K1 && (held&(1u<<B_ENV)))) {
            static const int expr[NE] = {
                [EN_SELECT]=T_ORNAMENT,[EN_PRESET]=T_VOICE,[EN_ALGO]=T_VELOCITY,
                [EN_K1]=T_ARTICULATION,[EN_K2]=T_GLIDE,[EN_K3]=T_DEPTH,[EN_K4]=T_RATE
            };
            ingress_control(q,frame,expr[i],delta);
            continue;
        }
        /* A MIDI reset can reset the engine while ENV is still down. */
        if (i==EN_K1 && (held&(1u<<B_ENV))) ingress_control(q,frame,T_BEND,1);
        ingress_control(q,frame,enc[i],delta);
    }
    if (erase) tala_erase(plat_ms());
    return !mute && menu && !page;
}

static void tala_input_midi(Ingress *q,uint32_t us,int port,int status,int a,int b)
{
    /* While deciding a chord, pass releases, clock and resets, not new
       attacks or pitch writes. MIDI panic itself clears engine audition. */
    int type=status&0xf0;
    if (tala_transport && ((type==0x90 && b) || (type==0xe0 && (a || b!=64)))) return;
    uint32_t frame=ingress_frame(q);
    if (!ingress_midi(q,frame,us,port,status,a,b)) return;
    if (status==0xff || (type==0xb0 && a==120)) {
        if (tala_transport) tala_transport=TALA_CHORD;
        if (tala_menu.page) tala_audition(frame,1);
    }
}
