/* Compose transport and record settings share these readouts. */
static const char *grid_name(int grid) {
    static const char *const names[] = {"OFF","1/4","1/8","1/16","1/8T"};
    return names[(unsigned)grid < 5 ? grid : 0];
}

static const char *loop_name(int voice) {
    return voice > 0 && voice <= T_VOICES ? tala_voice_name(voice-1) : "AUTO";
}

static void take_header(Pixel *p, const TalaView *v, Theme t, int beats) {
    Pixel accent = transport_color(v->rec,t);
    const char *state = transport_name(v->rec);
    int lead = v->rec == T_ARM || v->remaining > 0;
    char n[5], key[5];
    box(p,8,37,224,22,t.panel);
    box(p,8,37,58,22,accent);
    text(p,37-large_width(state)/2,41,state,t.ground,2);
    text(p,72,44,lead ? "IN" : "BEAT",t.label,1);
    int count = v->remaining;
    if (lead && !v->running && !count) count = v->leadin == 2 ? beats : v->leadin == 1 ? 4 : 0;
    int beat = v->lost || v->uncertain || !v->beat ? -1 : v->beat;
    number(n,lead ? count : beat,0);
    text(p,131-large_width(n),41,n,accent,2);
    box(p,137,41,1,14,t.line);
    text(p,145,44,"GRID",t.label,1);
    const char *grid = grid_name(v->grid);
    text(p,227-large_width(grid),41,grid,t.ink,2);

    text(p,10,69,"LOOP",t.label,1);
    text(p,45,69,loop_name(v->loop_voice),t.ink,1);
    pitch(key,v->note);
    text(p,119,69,"KEY",t.label,1);
    text(p,144,69,key,t.gold,1);
    if (v->full) {
        box(p,177,65,55,15,t.alert);
        text(p,191,69,"FULL",t.ground,1);
    } else {
        number(n,v->live_count,0);
        text(p,190-width(n),69,n,accent,1);
        text(p,194,69,v->live_count == 1 ? "NOTE" : "NOTES",t.label,1);
    }
}

/* A shared pitch-wheel trace on the same time axis as the gates. */
static void bend_trace(Pixel *p, const TalaView *v, Theme t, int left, int w) {
    box(p,left,141,w,1,t.line);
    int prev = 141;
    for (int i = 0; i < 96; ++i) {
        int a = i*w/96, b = (i+1)*w/96;
        int value = level(v->ribbon[i]);
        int y = value ? 145-(value*8+50)/100 : 141;
        if (i && prev != y) box(p,left+a,prev < y ? prev : y,1,1+(prev < y ? y-prev : prev-y),JADE);
        if (value) box(p,left+a,y,b-a,1,JADE);
        prev = y;
    }
}

static void timeline(Pixel *p, const TalaView *v, Theme t, const TalaScore *cycle) {
    int beats = cycle->grid.counts, stride = 224/beats, w = stride*beats;
    int left = 120-w/2, ticks = 24*beats;
    take_header(p,v,t,beats);
    for (int g = 0, x = left; g < cycle->grid.groups; ++g) {
        int span = cycle->grid.lengths[g]*stride;
        bay(p,t,x,span-1,g&1);
        for (int dx = stride; dx < span; dx += stride)
            for (int y = 93; y < 133; y += 5) box(p,x+dx,y,1,1,t.line);
        x += span;
    }
    bend_trace(p,v,t,left,w);
    /* A stopped step phrase remains visible beneath the live take. */
    for (int i=0;i<beats;i++) {
        int x=left+i*stride;
        if (v->melody&(1<<i)) {
            box(p,x,130,stride-1,2,t.label);
            box(p,x,127,2,5,t.gold);
            if (v->chords&(1<<i)) box(p,x,124,stride-1,1,t.label);
        } else if (v->ties&(1<<i)) box(p,x-1,130,stride,2,t.label);
    }
    if (v->running && !v->lost && !v->uncertain && (unsigned)v->tick < (unsigned)ticks) {
        int x = left+v->tick*stride/24;
        Pixel c = transport_color(v->rec,t);
        box(p,x,84,1,62,c);
        for (int j = 0; j < 4; ++j) box(p,x-j,87-j,1+2*j,1,c);
        box(p,x-2,145,5,2,c);
    }

    /* Rank distinct pitches: even close chord tones get separate rows.
       Draw attacks last so a held note can't hide a later retrigger. */
    uint8_t row[128] = {0};
    int n = v->live_count > T_LIVE_MAX ? T_LIVE_MAX : v->live_count;
    for (int i = 0; i < n; ++i)
        if (v->live[i].pitch < 128) row[v->live[i].pitch] = 1;
    int rows = 0;
    for (int i = 0; i < 128; ++i) if (row[i]) row[i] = rows++;
    int step = rows < 5 ? 9 : 36/(rows-1);
    int r = step >= 6 ? 2 : step >= 4 ? 1 : 0;
    for (int heads = 0; heads < 2; ++heads) {
        for (int i = 0; i < n; ++i) {
            const TalaEvent *e = &v->live[i];
            if (e->pitch >= 128 || e->at >= ticks) continue;
            int y = rows < 5 ? 112+(rows-1)*step/2-row[e->pitch]*step :
                               130-row[e->pitch]*36/(rows-1);
            int a = e->at*stride/24;
            if (heads) {
                box(p,left+a,y-r-1,1,2*r+3,t.gold);
                continue;
            }
            /* Quantize endpoints only at rasterization. Split a wrapped
               sustain at sam, without adding a second attack there. */
            int end = e->at+(e->len > ticks ? ticks : e->len);
            int b = end*stride/24;
            if (b <= a) b = a+1;
            Pixel c = row[e->pitch]&1 ? JADE : t.ink;
            box(p,left+a,y-r,(b > w ? w : b)-a,2*r+1,c);
            if (b > w) box(p,left,y-r,b-w,2*r+1,c);
        }
    }
    if (!n && !v->melody) {
        const char *hint = v->rec == T_ARM ? (v->running ? "COUNT IN" : "PLAY TO START") :
                           v->rec == T_LISTEN ? "REC TO PUNCH IN" : "PLAY KEYS TO RECORD";
        box(p,41,104,158,17,t.ground);
        text(p,120-width(hint)/2,109,hint,t.ink,1);
    }
}
