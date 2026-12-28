/* Ensemble snapshots, drawn in place. Seat zero is always the host. */
static const char *seat_name(unsigned i) {
    static const char names[][5] = {"HOST","P2","P3","P4","P5"};
    return i < BAND_SEATS ? names[i] : "OFF";
}

static void centered(Pixel *p, int y, const char *s, Pixel c, int z) {
    text(p,120-(z == 2 ? large_width(s) : width(s))/2,y,s,c,z);
}

/* Radio keys are lowercase ASCII; the panel reserves lowercase for macrons. */
static void radio_line(Pixel *p, const char *s, int key) {
    char copy[33];
    int n = 0;
    while (n < (key ? 4 : 32) && s[n]) {
        unsigned char c = s[n];
        if (c >= 'a' && c <= 'z') c -= 'a'-'A';
        copy[n++] = c >= ' ' && c <= 'Z' ? c : '?';
    }
    copy[n] = 0;
    if (!key) centered(p,49,copy,palette.ink,1);
    else {
        for (int i=0;i<4;i++) {
            int x=72+32*i;
            char glyph[2]={i<n ? copy[i] : '-',0};
            box(p,x-12,60,24,20,palette.panel);
            box(p,x-12,80,24,1,palette.line);
            text(p,x-5,63,glyph,JADE,2);
        }
    }
}

static void miniature(Pixel *p, unsigned voice, int x, int y) {
    if (voice >= T_VOICES) return;
    Sprite s = *voice_art[voice];
    s.x = x-s.w/8;
    s.y = y-s.h/8;
    draw_runs(p,s,1);
}

static void arcade(Pixel *p, const TalaView *v, const BandPanel *b, int lobby) {
    const BandPlaying *a = &v->band;
    for (int i = 0; i < BAND_SEATS; ++i) {
        int x = 32+44*i, bit = 1<<i, own = i == b->seat;
        int selected = lobby && b->choice == i;
        bay(p,palette,x-22,45,i&1);
        if (b->members & bit) {
            lantern(p,v,i,x,95,2,own,0);
            miniature(p,a->voices[i],x,119);
        }
        const char *name = seat_name(i);
        if (selected) box(p,x-20,136,41,12,palette.gold);
        text(p,x-width(name)/2,139,name,selected ? palette.ground : own ? JADE : palette.ink,1);
        if (lobby) {
            const char *state = b->request & bit ? "ASK" : !(b->members & bit) ? "-" :
                                b->ready & bit ? "READY" : "HERE";
            text(p,x-width(state)/2,151,state,b->request & bit ? palette.gold :
                 b->ready & bit ? JADE : palette.label,1);
        }
    }
}

static const char *switch_name(int on) { return on ? "ON" : "OFF"; }

static const char cues[][8] = {"-","FILL","BREAK","RETURN","SOLO","SWAP","END","SECTION","SET","JOIN"};
static const char styles[][11] = {"FREE","JUGALBANDI","REPEAT","COMPLETE","RHYTHM","SAM","DRONE","ARRANGE"};

static const char *cycle_digits(char digits[11], uint32_t cycle) {
    int i = 10;
    digits[i] = 0;
    do {
        digits[--i] = '0'+cycle%10;
        cycle /= 10;
    } while (cycle);
    return digits+i;
}

/* A separate string of jewels for each vibhag. The playhead and the
   countdown follow the transport even on rests and on silent guests. */
static void stage_beats(Pixel *p, const TalaScore *score, int beat, unsigned next) {
    Theme t = palette;
    int count = score->grid.counts, first = 0;
    char pos[] = "--/00", left[5];
    if (beat) {
        pos[0] = '0'+beat/10;
        pos[1] = '0'+beat%10;
    }
    pos[3] += count/10;
    pos[4] += count%10;
    number(left,beat ? count-beat+1 : -1,0);
    text(p,9,55,"BEAT",t.label,1);
    text(p,44,55,pos,t.ink,1);
    text(p,91,55,"SAM IN",t.label,1);
    text(p,140,55,left,t.gold,1);
    text(p,169,55,"NEXT",t.label,1);
    text(p,204,55,next < BAND_SEATS ? seat_name(next) : "--",JADE,1);

    for (int g = 0; g < score->grid.groups; ++g) {
        int n = score->grid.lengths[g];
        int x = 8+224*first/count, end = 8+224*(first+n)/count;
        int here = beat > first && beat <= first+n;
        box(p,x+2,66,end-x-4,12,here ? RGB(0x632837) : t.panel);
        box(p,x+2,79,end-x-4,1,here ? t.gold : t.line);
        for (int j = 0; j < n; ++j) {
            int mid = x+(end-x)*(2*j+1)/(2*n), lit = beat == first+j+1;
            int r = lit ? 4 : j ? 2 : 3;
            Pixel c = lit ? t.ground : beat > first+j+1 ? t.label : j ? t.line : t.ink;
            if (lit) {
                box(p,mid-6,65,13,14,t.gold);
                box(p,mid-3,80,7,2,t.gold);
            }
            for (int k = -r; k <= r; ++k) {
                int w = r-(k < 0 ? -k : k);
                box(p,mid-w,72+k,2*w+1,1,c);
            }
            if (!j && score->marks[g] == '0') box(p,mid-1,71,3,3,lit ? t.gold : t.ground);
        }
        first += n;
    }
}

/* Expand occupied bays to fill the proscenium. Even with five seats the
   widest miniature (36 px) and the longest role (40 px) fit a 44 px bay. */
static void stage_players(Pixel *p, const TalaView *v, int beat) {
    Theme t = palette;
    const BandPlaying *a = &v->band;
    int count = 0, left = 10, slot = 0;
    for (int i = 0; i < BAND_SEATS; ++i) if (a->players & (1<<i)) ++count;
    for (int i = 0; i < BAND_SEATS; ++i) {
        if (!(a->players & (1<<i))) continue;
        int right = 10+220*(++slot)/count, x = (left+right)/2;
        int own = i == a->seat, lead = i == a->leader, next = i == a->next;
        int hit = !v->lost && (a->active & (1<<i));
        bay(p,t,left,right-left+1,slot&1);
        if (lead || hit) {
            for (int j = 0; j < 20; ++j) {
                int w = 7+j/2;
                box(p,x-w,91+2*j,2*w+1,2,hit ? RGB(0x752d32) : RGB(0x502535));
            }
            box(p,left+3,133,right-left-5,2,lead ? t.gold : t.label);
        }
        for (int side = -1; side <= 1; side += 2) {
            int edge = side < 0 ? left : right;
            for (int y = 104; y <= 128; y += 6) box(p,edge-1,y,3,2,t.line);
            if (count <= 3) {
                int u = x+side*((right-left)/2-11);
                box(p,u,88,1,12,t.line);
                sparkle(p,u,101,lead && beat == 1 && v->motion ? 4 : 2);
                box(p,u-6,124,13,9,t.ground);
                box(p,u-4,121,9,3,t.ground);
                box(p,u-2,119,5,2,t.ground);
                box(p,u,116,1,4,t.label);
                for (int k = -4; k <= 4; k += 4) box(p,u+k-1,126,2,4,hit ? t.gold : t.line);
            }
            if (hit && v->motion) sparkle(p,x+side*13,101+(beat&1)*2,2);
        }
        lantern(p,v,i,x-1,95,2,own,1);
        miniature(p,a->voices[i],x,119);
        const char *name = seat_name(i);
        const char *role = lead ? "LEAD" : a->leader == BAND_NONE ? "FREE" :
                           next && count > 2 ? "NEXT" : "LISTEN";
        if (own) box(p,x-19,137,39,11,JADE);
        text(p,x-width(name)/2,139,name,own ? t.ground : t.ink,1);
        if (lead) box(p,x-19,149,39,11,t.gold);
        text(p,x-width(role)/2,151,role,lead ? t.ground : next ? JADE : t.label,1);
        left = right;
    }
}

static void stage_score(Pixel *p, const TalaView *v, const BandPanel *b, const TalaScore *score) {
    Theme t = palette;
    const BandPlaying *a = &v->band;
    box(p,8,162,224,15,t.panel);
    text(p,11,166,"TABLA",t.label,1);
    text(p,51,166,seat_name(a->tabla),t.ink,1);
    text(p,88,166,"DRONE",t.label,1);
    text(p,128,166,seat_name(a->drone),t.ink,1);
    /* A remote assignment does not tell us whether its drone is on. */
    int local = a->drone < BAND_SEATS && a->drone == a->seat;
    if (local || a->bed_on)
        text(p,159,166,local ? switch_name(a->bed_on) : "+ME",a->bed_on ? JADE : t.alert,1);
    const char *rec = a->recording ? "REC" : a->capture ? "AUTO" : "NO REC";
    if (a->recording) box(p,197,167,5,5,t.alert);
    text(p,229-width(rec),166,rec,a->recording ? t.alert : a->capture ? JADE : t.label,1);

    char current[11], future[11], bpm[5];
    const char *now = cycle_digits(current,a->cycle);
    int queued = b->cue > 0 && b->cue <= CUE_JOIN && b->at > a->cycle;
    int cue = queued ? b->cue : a->cue <= CUE_JOIN ? a->cue : 0;
    /* Compact both labels for the full ten-digit wire counters. */
    int compact = strlen(now) > 5;
    text(p,9,183,compact ? "C" : "CYCLE",t.label,1);
    text(p,compact ? 17 : 51,183,now,t.ink,1);
    if (cue) {
        const char *at = queued ? cycle_digits(future,b->at) : "NOW";
        int x = 231-width(at);
        text(p,x,183,at,JADE,1);
        if (queued) {
            const char *prefix = strlen(at) > 4 ? "#" : "AT CYCLE";
            x -= width(prefix)+7;
            text(p,x,183,prefix,t.label,1);
        }
        text(p,x-7-width(cues[cue]),183,cues[cue],t.gold,1);
    } else {
        number(bpm,v->bpm,0);
        centered(p,183,score->short_name,t.gold,1);
        text(p,204-width(bpm),183,bpm,t.ink,1);
        text(p,212,183,"BPM",t.label,1);
    }
}

static void band_stage(Pixel *p, const TalaView *v, const BandPanel *b) {
    Theme t = palette;
    const BandPlaying *a = &v->band;
    const TalaScore *score = &tala_scores[(unsigned)v->pattern < T_PATTERNS ? v->pattern : 0];
    int beat = !v->lost && !v->uncertain && v->beat > 0 && v->beat <= score->grid.counts ? v->beat : 0;
    int lead = a->seat < BAND_SEATS && a->seat == a->leader;
    int answer = lead && a->seat && a->next != a->leader && a->cue != CUE_SOLO && a->cue != CUE_SWAP;
    const char *title = lead ? (answer ? "ANSWER" : "YOUR TURN") :
                        a->leader == BAND_NONE ? "FREE PLAY" : "LISTEN";
    const char *hint = lead ? "PLAY A PHRASE ON THE KEYS" : a->leader == BAND_NONE ? "PLAY TOGETHER" :
                       a->next == a->seat ? "KEYS MUTED - YOU ARE NEXT" : "KEYS MUTED - FOLLOW THE LEAD";
    if (answer) hint = "PLAY YOUR REPLY ON THE KEYS";
    if (lead && a->style == BAND_COMPLETE && a->next != a->leader && a->cue != CUE_SWAP)
        hint = answer ? "FINISH THE PHRASE" : "PLAY THE FIRST HALF";
    if (answer && a->style == BAND_REPEAT) hint = "ECHO THE PHRASE";
    if (answer && a->style == BAND_RHYTHM) hint = "ANSWER THE RHYTHM";
    if (a->cue == CUE_BREAK) { title = "BREAK"; hint = "COME BACK ON SAM"; }
    if (b->quiet || a->warning || !beat) hint = b->quiet ? "NO REPLY" : a->warning ? "CHECK CYCLE LENGTH" : "WAIT FOR CLOCK";

    box(p,0,0,240,240,t.ground);
    box(p,8,3,224,13,t.panel);
    box(p,8,3,45,13,JADE);
    for (int j = 0; j < 5; ++j) box(p,12+j,5+j,1,9-2*j,t.ground);
    text(p,21,6,"LIVE",t.ground,1);
    centered(p,6,a->style < BAND_STYLES ? styles[a->style] : "?",t.ink,1);
    text(p,171,6,"YOU:",t.label,1);
    text(p,201,6,seat_name(a->seat),JADE,1);
    centered(p,22,title,lead ? t.gold : t.ink,2);
    centered(p,42,hint,b->quiet || a->warning || !beat ? t.alert : t.label,1);
    for (int side = -1; side <= 1; side += 2) {
        int x = 120+side*(large_width(title)/2+13);
        box(p,side < 0 ? 9 : x,29,side < 0 ? x-8 : 231-x,1,t.line);
        for (int j = -5; j <= 5; ++j) {
            int r = 5-(j < 0 ? -j : j);
            box(p,x-r,29+j,2*r+1,1,RGB(0xb24b2c));
        }
        sparkle(p,x,29,v->motion && beat == 1 ? 5 : 3);
    }
    stage_beats(p,score,beat,a->next);
    stage_players(p,v,beat);
    stage_score(p,v,b,score);

    static const char *const buttons[] = {"SEL","TAP SEQ","HOME","EDIT"};
    static const char *const actions[] = {"PASS LEAD ON SAM","FILL","INSTRUMENT","PAGES"};
    box(p,8,196,224,40,t.panel);
    for (int j = 0; j < 4; ++j) {
        int x = j&1 ? 151 : 9, y = 200+18*(j/2), w = width(buttons[j])+4;
        box(p,x,y+1,w,13,t.line);
        box(p,x,y,w,12,j < 2 ? t.gold : t.label);
        text(p,x+2,y+3,buttons[j],t.ground,1);
        text(p,x+w+4,y+3,actions[j],t.ink,1);
    }
}

static void courtyard(Pixel *p, const TalaView *v, int page, const BandPanel *b) {
    static const char states[][10] = {"","PENDING","ACCEPTED","CONFIRM","WAITING","NO PHRASE",
                                      "FULL","LOST","HOST ONLY","DONE","MISMATCH"};
    static const char phrases[][10] = {"-","LISTEN","ANSWER","KEEP","REVOICE","TRANSPOSE","LAYER","SHARE","REPEAT","CLEAR"};
    Theme t = palette;
    const BandScore *s = &b->score;
    const char *pattern = tala_pattern_name(s->pattern);
    int host = b->role == BAND_HOST, lobby = page == 9;
    int status = (unsigned)b->status <= 10 ? b->status : 0;
    const char *progress=0;
    const char *action = host ? "SEL:APPLY" : "HOST ONLY";
    const char *label = "", *value = "";
    char n[5], k[5];
    text(p,9,33,"EDIT:PAGE",t.label,1);
    for (int i = 0; i < 6; ++i) box(p,85+12*i,35,9,3,page == i+9 ? t.gold : t.line);
    text(p,169,33,"HOME:EXIT",t.ink,1);
    if (lobby && b->network != 5) {
        static const char net[][11] = {"ENSEMBLE","SCANNING","SELECT:NET","ENTER KEY","CONNECTING","","ERROR"};
        int netid = (unsigned)b->network <= 6 ? b->network : 6;
        if (!netid) centered(p,49,net[0],t.label,1);
        else radio_line(p,b->ssid,0);
        if (!netid) centered(p,62,b->choice ? "JOIN" : "HOST",t.gold,2);
        else if (netid == 3) radio_line(p,b->pass,1);
        else centered(p,62,net[netid],netid == 6 ? t.alert : t.gold,2);
        sprite(p,(Sprite){42,84,156,112,midnight,midnight_colors});
        if (netid == 3) progress="SEL:JOIN";
        action = netid == 3 ? "K1-K4:ONE CHARACTER EACH" : netid == 2 ? "SELECT:SSID  SEL:KEY" :
                 netid ? "HOME:EXIT" : "SELECT:HOST/JOIN  SEL:START";
    } else {
        arcade(p,v,b,lobby);
        if (lobby) {
            radio_line(p,b->ssid,0);
            if (host && b->show_key) radio_line(p,b->pass,1);
            else centered(p,66,host && b->ssid[0] ? "SELECT:SEAT  HOLD ARP:PRIVATE KEY" :
                          host ? "SELECT:SEAT" : "GUEST",t.label,1);
            if (host) centered(p,167,"SEL:APPROVE   ENV X2:REMOVE",t.ink,1);
            else centered(p,167,b->locked ? "CLOCK SYNCED" : b->sync_samples==2 ? "SYNC 2/3" :
                          b->sync_samples ? "SYNC 1/3" : "SYNC 0/3",t.ink,1);
            centered(p,183,"REC:PANIC   SAVE X2:LEAVE",t.label,1);
            unsigned self=(unsigned)b->seat<BAND_SEATS ? 1u<<b->seat:0;
            if (host && b->request && v->band.run) {
                action="SELECT ASK THEN PRESS SEL";progress="GUEST WAITING";
            } else if (v->band.run || b->starting) {
                action=b->starting ? "STARTING TOGETHER" : host ? "PLAY:QUEUE END" : "PLAY:LEAVE";
                progress=b->cue==CUE_END ? "ENDING ON SAM":b->starting ? "GET READY":"HOME:PLAY INSTRUMENT";
            } else if (host) {
                if (b->request) action="SELECT ASK THEN PRESS SEL";
                else if (b->ready&~1) action="PLAY:START";
                else action=b->members&~1 ? "GUEST:PRESS PLAY" : "WAIT FOR GUEST TO JOIN";
                progress=b->ready&~1 ? "READY TO START" : b->request ? "APPROVE GUEST" :
                         b->members&~1 ? "GUEST CONNECTED":"HOST";
            } else if (!(b->members&self)) {
                action=self ? "HOST:APPROVE WITH SEL":"CONTACTING HOST";
                progress=self ? "AWAITING APPROVAL":"WI-FI CONNECTED";
            } else if (b->ready&self) {
                action="HOST:PRESS PLAY";progress="READY";
            } else {
                action=b->want ? (b->locked ? "SENDING READY":"SYNCING CLOCKS") : "PLAY:READY";
                progress=b->want ? "READY REQUESTED":"APPROVED";
            }
            if (b->quiet) progress="NO REPLY";
            if (b->confirm || status==7 || status==10) progress=0;
        } else if (page == 10 || page == 13) {
            int practice = page == 13;
            number(n,s->bpm,0);
            if (practice) {
                label = "SELECT:STYLE";
                value = s->style < BAND_STYLES ? styles[s->style] : "?";
                number(k,s->span,0);
            } else {
                pitch(k,s->sa);
                text(p,11,49,"SA",t.label,1);
                text(p,33,49,k,t.gold,1);
                text(p,60,49,tala_scale_name(s->scale),t.ink,1);
                number(k,s->tuning < 0 ? -s->tuning : s->tuning,0);
                text(p,193,49,s->tuning < 0 ? "-" : "+",t.label,1);
                strcpy(k+strlen(k),"C");
                text(p,200,49,k,t.label,1);
                text(p,11,67,pattern,t.ink,1);
                text(p,158,67,n,t.gold,1);
                text(p,189,67,"BPM",t.label,1);
            }
            static const char keys[][11] = {"K1 TABLA","K2 DRONE","K3 LOCK","K4 GUIDE",
                                           "K1 SPAN","K2 CAPTURE","K3 BPM","K4 TaLA"};
            const char *values[] = {seat_name(s->tabla),seat_name(s->drone),switch_name(s->lock_scale),switch_name(b->guide),
                                    k,switch_name(b->capture),n,s->pattern < T_PATTERNS ? tala_scores[s->pattern].short_name : "?"};
            for (int i = 0; i < 4; ++i) {
                int x = 11+116*(i&1), y = 159+19*(i/2), j = i+4*practice;
                text(p,x,y,keys[j],t.label,1);
                text(p,x+103-width(values[j]),y,values[j],i < 2 ? t.gold : JADE,1);
            }
        } else if (page == 11) {
            label = "SELECT:SIGNAL";
            value = (unsigned)b->choice <= CUE_END ? cues[b->choice] : "?";
            text(p,11,159,"K1 TARGET",t.label,1);
            text(p,91,159,seat_name(b->target),t.gold,1);
            if (b->cue > 0 && b->cue <= CUE_JOIN) {
                char cycle[11];
                text(p,11,178,cues[b->cue],JADE,1);
                text(p,91,178,"CYCLE",t.label,1);
                text(p,140,178,cycle_digits(cycle,b->at),t.ink,1);
            }
            action = "SEL:SEND";
        } else if (page == 12) {
            label = "SELECT:ACTION";
            value = (unsigned)b->phrase <= PH_CLEAR ? phrases[b->phrase] : "?";
            number(n,b->notes,0);
            number(k,b->delta < -999 ? -1 : b->delta < 0 ? -b->delta : b->delta,0);
            text(p,11,159,b->source ? "K1 INBOX" : "K1 YOUR TURN",t.label,1);
            text(p,151,159,n,t.gold,1);
            text(p,182,159,"NOTES",t.ink,1);
            text(p,11,178,"K2 TRANSPOSE",t.label,1);
            text(p,144,178,b->delta < 0 ? "-" : "+",JADE,1);
            text(p,151,178,k,JADE,1);
            action = b->confirm || status == 3 ? "SEL AGAIN TO CONFIRM" : "SEL:EXECUTE";
        } else {
            label = "SELECT:SECTION";
            k[0] = 'A'+(b->section & 3);
            k[1] = 0;
            value = k;
            text(p,11,159,"K1 LOCAL",t.label,1);
            text(p,108,159,tala_pattern_name(b->field),t.gold,1);
            text(p,11,178,"SCORE",t.label,1);
            text(p,108,178,pattern,JADE,1);
            action = host ? "SAVE:SET   SEL:QUEUE" : "SAVE:SET";
        }
        if (*label) {
            centered(p,49,label,t.label,1);
            centered(p,63,value,t.gold,2);
        }
    }
    box(p,8,198,224,19,t.panel);
    centered(p,204,action,t.ink,1);
    if (progress) centered(p,225,progress,b->quiet ? t.alert:JADE,1);
    else if (status) centered(p,225,states[status],status == 2 || status == 9 ? JADE : t.alert,1);
    else if (b->role && (!lobby || b->network == 5)) centered(p,225,seat_name(b->seat),JADE,1);
}
