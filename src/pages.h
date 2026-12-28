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

static void knob_row(Pixel *p, Theme t, int i, Pixel accent, const char *label,
                     const char *value, int meter, int pan) {
    int y = 47+32*i, zoom = strlen(value) <= 6 ? 2 : 1;
    char knob[] = {'K','1'+i,0};
    box(p,8,y,224,30,t.panel);
    box(p,13,y+7,24,16,accent);
    text(p,19,y+12,knob,t.ground,1);
    text(p,pan ? 95-width(label)/2 : 45,y+(meter < 0 ? 12 : 5),label,t.ink,1);
    int w = zoom == 2 ? large_width(value) : width(value);
    text(p,226-w,y+(zoom == 2 ? 8 : 12),value,accent,zoom);
    if (meter < 0) return;
    box(p,45,y+18,101,5,t.ground);
    if (pan) {
        text(p,45,y+5,"L",t.label,1);
        text(p,141,y+5,"R",t.label,1);
        box(p,95,y+16,1,9,t.label);
        box(p,45+(meter < 50 ? meter : 50),y+19,meter < 50 ? 50-meter : meter-50,3,accent);
    } else box(p,45,y+19,meter,3,accent);
    box(p,44+meter,y+17,3,7,t.ink);
}

static void backing_page(Pixel *p, const TalaView *v, int page, Theme t) {
    static const char *const labels[][4] = {
        {"TANPURA LEVEL","REED LEVEL","TANPURA PAN","REED PAN"},
        {"SPEED","JAWARI","DECAY","HUMAN"},
        {"BELLOWS SPEED","DEPTH","BEATING","BRIGHTNESS"}
    };
    text(p,10,33,"SELECT:PAGE",t.label,1);
    for (int i = 0; i < 3; ++i) box(p,102+i*13,35,10,3,page == i ? t.gold : t.line);
    const char *source = drones[v->drone & 3];
    text(p,229-width(source)-28,33,"ARP:",t.label,1);
    text(p,229-width(source),33,source,JADE,1);
    for (int i = 0; i < 4; ++i) {
        int n = v->backing[page][i], speed = page == 1 && !i;
        int pan = !page && i >= 2;
        char value[5];
        number(value,n,1);
        knob_row(p,t,i,i < 2 ? t.gold : JADE,labels[page][i],
                 value,level(speed ? (n-50)*100/150 : n),pan);
    }
    box(p,8,181,224,35,RGB(0x302038));
    box(p,111,186,1,25,t.line);
    text(p,14,187,"EDIT:INTERVAL",t.label,1);
    text(p,14,200,intervals[v->interval & 3],t.gold,1);
    text(p,120,187,"ALGO:TUNE",t.label,1);
    int cents = v->tuning;
    char n[5];
    number(n,cents < 0 ? -cents : cents,0);
    text(p,120,200,cents < 0 ? "-" : "+",JADE,1);
    text(p,127,200,n,JADE,1);
    text(p,153,200,"CENTS",t.ink,1);

    /* No decimal point in the panel alphabet. Draw the dot explicitly. */
    int hz = v->sa_mhz/1000, mhz = v->sa_mhz%1000;
    char frac[] = {'0'+mhz/100,'0'+mhz/10%10,'0'+mhz%10,0};
    number(n,hz,0);
    text(p,10,224,"SA",t.label,1);
    text(p,31,224,n,t.ink,1);
    box(p,34+width(n),229,2,2,t.ink);
    text(p,39+width(n),224,frac,t.ink,1);
    text(p,85,224,"HZ",t.label,1);
    text(p,168,224,"HOME:EXIT",t.ink,1);
}

static void record_page(Pixel *p, const TalaView *v, const TalaMenu *m, Theme t) {
    const char *lead = v->leadin == 2 ? "CYCLE" : v->leadin == 1 ? "4 BEATS" : "OFF";
    text(p,10,33,"COMPOSE",t.label,1);
    text(p,67,33,transport_name(v->rec),transport_color(v->rec,t),1);
    if (v->full) text(p,202,33,"FULL",t.alert,1);
    knob_row(p,t,0,t.gold,"GRID",grid_name(v->grid),-1,0);
    knob_row(p,t,1,t.gold,"COUNT IN",lead,-1,0);
    knob_row(p,t,2,JADE,"LOOP VOICE",loop_name(v->loop_voice),-1,0);
    knob_row(p,t,3,t.alert,"ERASE",m->slot ? "DRUM EDITS" : "MELODY",-1,0);
    const char *action = "SEL X2 TO ERASE";
    Pixel color = t.panel;
    if (m->message == 8) {
        action = "BUSY";
        color = t.alert;
    } else if (m->message == 4 || v->running) {
        action = "STOP FIRST";
        color = t.alert;
    } else if (m->message == 9) {
        action = "ERASED";
        color = JADE;
    } else if (m->confirm == 3) {
        action = m->slot ? "SEL AGAIN: ERASE DRUM EDITS" : "SEL AGAIN: ERASE MELODY";
        color = t.alert;
    }
    box(p,8,183,224,27,color);
    text(p,120-width(action)/2,193,action,color == t.panel ? t.ink : t.ground,1);
    text(p,10,224,"AFTER EXIT SAVE:UNDO",t.gold,1);
    text(p,168,224,"HOME:EXIT",t.ink,1);
}

#include "courtyard.h"

void tala_menu_draw(uint16_t *pixels, const TalaView *v, const TalaMenu *m) {
    static const char *const titles[] = {"EXPRESSION","SESSIONS","FAVORITES","FACTORY",
                                          "MIX","TANPURA","SHRUTI","RECORD",
                                          "LOBBY","CIRCLE","SIGNALS","PHRASES","PRACTICE","SECTIONS"};
    static const char *const messages[] = {"","SAVED","FAILED","EMPTY SLOT","STOP FIRST",
                                           "PINNED: SAVE SESSION","LOADED","RELEASE KEYS FIRST","BUSY"};
    if (!m || m->page < 1 || m->page > 14 || (m->page == 8 && v->mode != T_COMPOSE)) {
        tala_draw(pixels,v);
        return;
    }
    Theme t = palette;
    if (m->page == 9 && v->band.run && v->running && !m->band.request &&
        !m->band.show_key && !m->band.confirm) {
        band_stage(pixels,v,&m->band);
        return;
    }
    page_heading(pixels,titles[m->page-1],t);
    if (m->page >= 9) {
        courtyard(pixels,v,m->page,&m->band);
        return;
    }
    if (m->page == 8) {
        record_page(pixels,v,m,t);
        return;
    }
    if (m->page >= 5) {
        backing_page(pixels,v,m->page-5,t);
        return;
    }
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
