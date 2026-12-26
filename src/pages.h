/* Alternate full frames, sharing screen.c's RGB565 primitives and type. */
static void page_heading(Pixel *p, const char *title, Theme t) {
    box(p,0,0,240,240,t.ground);
    box(p,8,2,224,1,t.line);
    text(p,120-width(title),9,title,t.gold,2);
    for (int side = 0; side < 2; ++side) {
        int x = side ? 216 : 23;
        box(p,x,3,1,6,t.label);
        for (int j = -6; j <= 6; ++j) {
            int r = 6-(j < 0 ? -j : j);
            box(p,x-r,15+j,2*r+1,1,t.line);
        }
        box(p,x-3,12,7,7,RGB(0xfa863e));
        sparkle(p,x,15,3);
        box(p,x-1,22,3,2,t.gold);
        box(p,x,24,1,3,t.label);
    }
}

static void expression_page(Pixel *p, const TalaView *v, Theme t) {
    static const char *const art[] = {"POLY","LEGATO","SLIDE"};
    static const char *const ornament[] = {"OFF","ANDOLAN","GAMAK","VIBRATO"};
    static const char *const velocity[] = {"NORMAL","SOFT","FIRM","FIXED 100"};
    static const char *const keys[] = {"K1","K2","SELECT","K3","K4","ALGO"};
    static const char *const labels[] = {"PLAY MODE","GLIDE","ORNAMENT","DEPTH","RATE","TOUCH"};
    int slide = v->articulation == 2;
    char note[5], ms[5], depth[5], rate[5];
    pitch(note,v->note);
    int glide = level(v->glide);
    if (glide == 100) memcpy(ms,"1000",5);
    else number(ms,10*glide,0);
    number(depth,level(v->depth),1);
    number(rate,level(v->rate),1);
    const char *values[] = {art[v->articulation % 3],ms,ornament[v->ornament & 3],
                            depth,rate,velocity[v->velocity & 3]};
    text(p,10,33,"PRESET",t.label,1);
    text(p,60,33,tala_voice_name(v->voice),t.ink,1);
    text(p,153,33,"NOTE",t.label,1);
    text(p,230-width(note),33,note,JADE,1);
    for (int i = 0; i < 6; ++i) {
        int y = 47+28*i;
        Pixel accent = i < 2 ? t.gold : i < 5 ? JADE : t.label;
        box(p,8,y,224,26,t.panel);
        box(p,12,y+6,46,13,accent);
        text(p,35-width(keys[i])/2,y+9,keys[i],t.ground,1);
        if (i == 1 && !slide) {
            text(p,65,y+9,"GLIDE",t.ink,1);
            text(p,123,y+9,"SLIDE ONLY",t.label,1);
            continue;
        }
        int meter = i == 1 || i == 3 || i == 4;
        text(p,65,y+(meter ? 4 : 9),labels[i],t.ink,1);
        if (meter) {
            int n = i == 1 ? glide : level(i == 3 ? v->depth : v->rate);
            box(p,65,y+15,100,5,t.ground);
            box(p,65,y+16,n,3,accent);
            if (n) box(p,64+n,y+15,1,5,t.ink);
            if (i == 1) text(p,108,y+4,"MS",t.label,1);
        }
        const char *value = values[i];
        int zoom=(!meter && width(value)>46) ? 1 : 2;
        int w = zoom==2 && strlen(value) == 4 ? 46 : zoom*width(value);
        text(p,227-w,y+(zoom==1?9:6),value,accent,zoom);
    }
    text(p,10,224,"KEYS LIVE",JADE,1);
    text(p,140,224,"LFO/HOME:EXIT",t.ink,1);
}

static void slot_row(Pixel *p, int i, int y, int h, int selected, Theme t) {
    char digit[] = {'1'+i,0};
    box(p,8,y,224,h,selected ? t.panel : RGB(0x302038));
    box(p,8,y,25,h,selected ? t.gold : t.panel);
    text(p,16,y+h/2-7,digit,selected ? t.ground : t.label,2);
    if (selected) {
        box(p,33,y,199,1,t.gold);
        box(p,33,y+h-1,199,1,t.gold);
        for (int j = 0; j < 5; ++j) box(p,33+j,y+h/2-4+j,1,9-2*j,t.gold);
    }
}

static void session_rows(Pixel *p, const TalaMenu *m, Theme t) {
    for (int i = 0; i < 3; ++i) {
        int y = 47+30*i;
        slot_row(p,i,y,27,m->slot == i,t);
        if (*m->saved[i]) text(p,45,y+6,m->saved[i],t.ink,2);
        else text(p,45,y+10,"UNUSED",t.label,1);
    }
    text(p,12,144,"SAVE AS",t.gold,1);
    text(p,101,144,"K1:CURSOR  K2:CHAR",t.label,1);
    /* Fixed pitch even for a four-letter name (normally kerned at 2x). */
    int len = (int)strlen(m->name);
    for (int i = 0; i < 12; ++i) {
        int x = 13+18*i, active = i == m->pos;
        char ch[] = {i < len ? m->name[i] : ' ',0};
        box(p,x,158,16,24,active ? JADE : t.panel);
        text(p,x+3,163,ch,active ? t.ground : t.ink,2);
        box(p,x,183,16,2,active ? JADE : t.line);
    }
}

static void pair_rows(Pixel *p, const TalaView *v, const TalaMenu *m, Theme t) {
    /* Voice and pair previews follow tala_factory in session.h. */
    static const struct { const char *name; int voice, scale, pattern; } presets[] = {
        {"PRACTICE",T_HARMONIUM,1,1}, {"AIR",T_BANSURI,2,0},
        {"PLUCK",T_SITAR,4,4}, {"BOWED",T_SARANGI,5,3}
    };
    int factory = m->page == 4;
    for (int i = 0; i < 4; ++i) {
        int y = 47+36*i;
        const char *scale = tala_scale_name(factory ? presets[i].scale : v->fav_scale[i]);
        const char *pattern = tala_pattern_name(factory ? presets[i].pattern : v->fav_pattern[i]);
        slot_row(p,i,y,33,m->slot == i,t);
        if (factory) {
            text(p,44,y+5,presets[i].name,t.ink,2);
            text(p,44,y+22,tala_voice_name(presets[i].voice),t.label,1);
        } else {
            text(p,44,y+7,"SCALE",t.label,1);
            text(p,44,y+20,"TaLA",t.label,1);
        }
        text(p,226-width(scale),y+7,scale,t.ink,1);
        text(p,226-width(pattern),y+20,pattern,JADE,1);
    }
}

void tala_menu_draw(uint16_t *pixels, const TalaView *v, const TalaMenu *m) {
    static const char *const titles[] = {"EXPRESSION","SESSIONS","FAVORITES","FACTORY"};
    static const char *const messages[] = {"","SAVED","FAILED","EMPTY SLOT","STOP FIRST",
                                           "PINNED: SAVE SESSION","LOADED","RELEASE KEYS FIRST","BUSY"};
    if (!m || m->page < 1 || m->page > 4) {
        tala_draw(pixels,v);
        return;
    }
    Theme t = palette;
    page_heading(pixels,titles[m->page-1],t);
    if (m->page == 1) {
        expression_page(pixels,v,t);
        return;
    }
    text(pixels,9,33,"SELECT:SLOT",t.label,1);
    text(pixels,170,33,"EDIT:PAGE",t.label,1);
    for (int i = 0; i < 3; ++i)
        box(pixels,102+13*i,35,10,3,m->page == 2+i ? t.gold : t.line);
    if (m->page == 2) session_rows(pixels,m,t);
    else pair_rows(pixels,v,m,t);

    const char *action = m->page == 2 ? "SAVE X2:WRITE   SEL X2:LOAD" :
                         m->page == 3 ? "SAVE:PIN CURRENT   SEL:RECALL" : "SEL X2:LOAD FACTORY SET";
    Pixel color = t.panel;
    if (m->message > 0 && m->message <= 8) {
        action = messages[m->message];
        color = m->message == 1 || m->message == 5 || m->message == 6 ? JADE : t.alert;
    } else if (m->confirm) {
        action = m->confirm == 1 ? "SAVE AGAIN TO WRITE" : "SEL AGAIN TO LOAD";
        if (m->confirm == 1 && (unsigned)m->slot < 3 && *m->saved[m->slot])
            action = "SAVE AGAIN TO OVERWRITE";
        color = t.gold;
    }
    box(pixels,8,196,224,20,color);
    text(pixels,120-width(action)/2,202,action,color == t.panel ? t.ink : t.ground,1);
    text(pixels,83,225,"HOME:CANCEL",t.label,1);
}
