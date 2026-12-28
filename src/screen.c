#include "tala.h"
#include "catalog.h"
typedef struct {
    int x, y, w, h;
    const uint8_t *runs;
    const uint16_t *palette;
} Sprite;
#include "screen_assets.h"
#include <string.h>

typedef uint16_t Pixel;
#define RGB(c) ((((c) >> 8) & 0xf800) | (((c) >> 5) & 0x7e0) | (((c) >> 3) & 31))
typedef struct { Pixel ground, panel, ink, line, label, gold, alert; } Theme;
static const Theme palette = {
    RGB(0x211522), RGB(0x40202a), RGB(0xfff1cf), RGB(0x995445),
    RGB(0xffba83), RGB(0xffce62), RGB(0xff7974)
};

static void box(Pixel *p, int x, int y, int w, int h, Pixel c) {
    for (int j = 0; j < h; ++j)
        for (int i = 0; i < w; ++i) p[(y+j)*240+x+i] = c;
}

static int width(const char *s) { return 7*(int)strlen(s)-2; }
static int large_width(const char *s) { return strlen(s) == 4 ? 46 : 2*width(s); }

/* Lowercase vowels encode a macron over the corresponding capital. */
static void lettering(Pixel *p, const char *s, Pixel c, int zoom) {
    int step = zoom == 2 && strlen(s) == 4 ? 12 : 7*zoom;
    for (; *s; ++s, p += step) {
        int ch = *s;
        if (ch >= 'a') {
            box(p, zoom, -2*zoom, 3*zoom, zoom, c);
            ch -= 'a'-'A';
        }
        for (int j = 0; j < 7; ++j)
            for (int i = 0; i < 5; ++i)
                if (letters[ch-' '][j] & (16 >> i))
                    box(p, i*zoom, j*zoom, zoom, zoom, c);
    }
}

/* Fold fixed panel coordinates into a single framebuffer offset. */
#define text(p,x,y,s,c,z) lettering((p)+240*(y)+(x),(s),(c),(z))

/* A byte holds palette index and run length; 111 extends by one byte. */
static void draw_runs(Pixel *p, Sprite s, int miniature) {
    const uint8_t *runs = s.runs;
    for (int j = 0; j < s.h; ++j) {
        for (int i = 0; i < s.w;) {
            unsigned code = *runs++;
            int n = 1 + (code >> 5);
            if (n == 8) n += *runs++;
            Pixel c = s.palette[code & 31];
            if (c && !miniature) box(p, s.x+i, s.y+j, n, 1, c);
            /* Sample one pixel per 4x4 cell directly in the RLE stream. */
            else if (c && (j&3) == 2)
                for (int k = (i+1)/4; k < (i+n+1)/4; ++k)
                    p[(s.y+j/4)*240+s.x+k] = c;
            i += n;
        }
    }
}

static void sprite(Pixel *p, Sprite s) { draw_runs(p,s,0); }

#include "title.h"

#define JADE RGB(0x98f2d6)
static const char *const intervals[] = {"PA","MA","NI","SA"};
static const char *const drones[] = {"BACK OFF", "REED", "TANPURA", "REED+TAN"};

static const char *transport_name(int rec) {
    static const char *const names[] = {"STEP","PLAY","ARM","REC","DUB"};
    return names[(unsigned)rec <= T_DUB ? rec : T_STEP];
}

static Pixel transport_color(int rec, Theme t) {
    return rec == T_REC || rec == T_DUB ? t.alert :
           rec == T_ARM ? t.gold : rec == T_LISTEN ? JADE : t.label;
}

static void status(Pixel *p, const TalaView *v, Theme t) {
    static const char *const modes[] = {"RIYAZ", "DRONE", "LIVE", "COMPOSE", "EXPLORE"};
    const char *mode = (unsigned)v->mode <= T_EXPLORE ? modes[v->mode] : "?";
    const char *voice = (unsigned)v->voice < T_VOICES ? tala_voice_name(v->voice) : "?";
    const char *drone = drones[v->drone & 3];
    if (v->running) {
        for (int i = 0; i < 5; ++i) box(p, 9+i, 4+i, 1, 9-2*i, t.gold);
    } else box(p, 9, 5, 7, 7, t.label);
    text(p, 20, 5, v->running ? "RUN" : "STOP", t.label, 1);
    const char *source = !v->external ? "INT" : v->external == 1 ? "USB" : "TRS";
    text(p, 57, 5, source, t.ink, 1);
    if (v->external) text(p, 85, 5, v->lock ? "LOCK" : "WAIT", t.ink, 1);
    if (v->lost || (v->band.players && v->band.warning)) {
        box(p, 119, 2, 36, 13, t.alert);
        text(p, 124, 5, v->lost ? "LOST" : "LEN?", t.ground, 1);
    } else if (v->mode == T_COMPOSE && (v->rec == T_STEP ? !v->fx : v->lane || v->fx)) {
        const char *state = v->full ? "FULL" : transport_name(v->rec);
        int lit = v->full || v->rec != T_STEP;
        if (lit) box(p,119,2,36,13,v->full ? t.alert : transport_color(v->rec,t));
        text(p,137-width(state)/2,5,state,lit ? t.ground : t.ink,1);
    }
    if (v->uncertain) text(p, 162, 5, "POS?", t.alert, 1);
    int seq_fill = v->running || v->mode != T_COMPOSE;
    if (seq_fill && !v->uncertain) text(p, 166, 5, "SEQ:", t.label, 1);
    if (v->fill) box(p, 196, 2, 36, 13, t.gold);
    if (seq_fill || v->fill) text(p, 201, 5, "FILL", v->fill ? t.ground : t.ink, 1);
    else if (!v->fx && !v->uncertain) text(p,161,5,v->rec == T_ARM ? "PLAY:START" : "REC:ARM",t.gold,1);
    box(p, 8, 15, 224, 11, t.panel);
    box(p, 8, 15, 59, 11, t.gold);
    text(p, 37-width(mode)/2, 17, mode, t.ground, 1);
    text(p, 110-width(voice)/2, 17, voice, t.ink, 1);
    box(p, 152, 17, 1, 7, t.line);
    text(p, 192-width(drone)/2, 17, drone, t.label, 1);
}

static const char *const notes[] = {"C","C#","D","D#","E","F","F#","G","G#","A","A#","B"};

static void pitch(char out[5], int midi) {
    if ((unsigned)midi > 127) { strcpy(out, "--"); return; }
    strcpy(out, notes[midi%12]);
    int n = (int)strlen(out);
    if (midi < 12) out[n++] = '-';
    out[n++] = (char)('0'+(midi < 12 ? 1 : midi/12-1));
    out[n] = 0;
}

static void rays(Pixel *p, int x, int y) {
    for (int i = 0; i < 5; ++i) {
        box(p, x, y+i, 2, 1, RGB(0xfff3bf));
        box(p, x-8+i/2, y+2+i, 2, 1, RGB(0xfff3bf));
        box(p, x+8-i/2, y+2+i, 2, 1, RGB(0xfff3bf));
    }
}

static int level(int a) { return a < 0 ? 0 : a > 100 ? 100 : a; }

static void sparkle(Pixel *p, int x, int y, int r) {
    box(p,x-r,y,2*r+1,1,RGB(0xffce62));
    box(p,x,y-r,1,2*r+1,RGB(0xfff4ca));
}

static void room(Pixel *p, const TalaView *v) {
    Sprite back = {84,32,156,112,midnight,midnight_colors};
    sprite(p, back);
    if (!v->motion) return;
    unsigned ms = (unsigned)v->time_ms;
    int flame = (ms/137)%5;
    box(p,110,68,flame == 2 ? 5 : 3,6,RGB(0xfff4ca));
    for (int x = 96; x <= 228; x += 132)
        box(p,x-1,115+(flame+x)%3,1,4,RGB(0xffce62));
    sparkle(p,175,62,flame/2);
    sparkle(p,134,73,2-flame/2);
}

static void bellows(Pixel *p, int x, int y, int w, int pressure) {
    int rise = pressure/6;
    box(p,x,y-rise,w,rise,RGB(0x151329));
    for (int i = 3; i < w-3; i += 6) {
        box(p,x+i,y-rise,4,rise,RGB(0x74243e));
        box(p,x+i,y-rise,2,rise,RGB(0xc73651));
    }
    box(p,x,y-rise-2,w,4,RGB(0x151329));
    box(p,x+2,y-rise-1,w-4,2,RGB(0xf89438));
}

static void string_light(Pixel *p, int drone, int string, int age) {
    int offset = 3*string-5;
    for (int i = 0; i < 64; ++i) {
        int x = (drone ? 172+i*2/3 : 132+i*5/4)+offset;
        int bend = (age < 230 && i > 8 && i < 56) ? (age/24+i/16)%3-1 : 0;
        box(p,x+bend,111-i,2,1,RGB(0x98f2d6));
    }
    if (age < 180) sparkle(p,(drone ? 172 : 132)+offset,110-age/30,4-age/50);
}

static const Sprite *const voice_art[] = {
    &harmonium_art,&bansuri_art,&sitar_art,&vowel_art,&pad_art,
    &sarod_art,&santoor_art,&veena_art,&sarangi_art,&shehnai_art,
    &ravanhatta_art,&dotara_art,&jaltarang_art
};

static void melody(Pixel *p, const TalaView *v) {
    int voice = v->audible_voice;
    Sprite art = *voice_art[voice];
    /* Keep the bell above the key/pad strip, which starts at row 137. */
    if (voice == T_SHEHNAI) art.y -= 7;
    sprite(p, art);
    if ((unsigned)v->note > 127 || !v->motion || v->note_ms < 0) return;
    int age = v->note_ms, power = level(v->peak);
    switch (voice) {
    case T_HARMONIUM: {
        static const int key[] = {0,4,6,10,12,18,22,24,28,30,34,36};
        int x = 120+key[v->note%12]+42*(v->note/12%2);
        bellows(p,125,75,74,power);
        box(p,x,94,4,key[v->note%12]%6 ? 9 : 15,RGB(0x28959c));
        box(p,x,94,3,age < 100 ? 6 : 3,RGB(0x98f2d6));
        break;
    }
    case T_BANSURI:
        for (int i = 0; i < 6; ++i) {
            int x = 153+8*i;
            if (i < v->note%7) box(p,x-1,107-(x-102)/3,3,3,RGB(0xffd06a));
        }
        for (int i = 0; i < 3; ++i) {
            int u = (age/14+i*10)%30;
            int x = 126+u, y = 91-u/2-i*3;
            box(p,x,y,4+power/12,1,RGB(0x98f2d6));
            box(p,x+4+power/12,y-1,3,1,RGB(0xfff4ca));
        }
        break;
    case T_SITAR:
        string_light(p,0,v->note%4,age);
        break;
    case T_SAROD: case T_VEENA: case T_DOTARA: {
        int x = 132+3*(v->note%4), y = 104;
        for (int i = 0; i < 33; ++i)
            box(p,x+i,y-i*2/3,1,1,RGB(0x28959c));
        int u = age < 240 ? age/8 : 30;
        sparkle(p,x+u,y-u*2/3,age < 240 ? 2+power/50 : 1);
        break;
    }
    case T_SARANGI: case T_RAVANHATTA: {
        int u = (age/9)%80;
        int dx = u < 40 ? u : 80-u;
        int x = (voice == T_SARANGI ? 130 : 171)+dx;
        int y = 105-dx*2/5+v->note%4;
        for (int i = -5; i <= 5; ++i) box(p,x+i,y-i*2/5,1,1,RGB(0x98f2d6));
        sparkle(p,x,y,1+power/40);
        break;
    }
    case T_SANTOOR: case T_JALTARANG: {
        static const uint8_t bowls[][2] = {{108,111},{117,90},{136,76},{162,69},
                                           {188,76},{207,90},{215,111}};
        int x = 124+7*(v->note%12), y = 87;
        if (voice == T_JALTARANG) {
            x = bowls[v->note%7][0];
            y = bowls[v->note%7][1];
        }
        int r = age < 240 ? age/30 : 8;
        sparkle(p,x,y-r,age < 100 ? 3+power/50 : 1);
        box(p,x-r,y+2,2*r+1,1,RGB(0x98f2d6));
        break;
    }
    case T_SHEHNAI:
        for (int i = 0; i < 3; ++i) {
            int u = (age/12+i*7)%21;
            sparkle(p,114-u,106+u/2+i*4-v->note%5,1+power/50);
        }
        break;
    case T_VOWEL:
        for (int s = -1; s <= 1; s += 2)
            for (int i = 0; i < 5; ++i) {
                int h = 2+power*(3+(age/58+i*3+v->note)%7)/60;
                int x = 162+s*(32+i*5);
                box(p,x,87-h,3,2*h+1,RGB(0x151329));
                box(p,x+1,88-h,1,2*h-1,RGB(0x98f2d6));
            }
        break;
    case T_PAD:
        box(p,123+8*(v->note%10),116,5,10,RGB(0xffd06a));
        for (int i = 0; i < 7; ++i) {
            int a = (age/24+i*7)%34;
            sparkle(p,126+i*12,102-a-(i==3 ? 18 : 0),1+power/50);
        }
        break;
    }
}

/* Trace the sounding membrane only; the two drums have distinct head sizes. */
static void stroke(Pixel *p, int bass, int age) {
    int x = bass ? 151 : 196, y = bass ? 87 : 75;
    int rx = (bass ? 15 : 10) + age/9, ry = rx/2;
    Pixel color = age < 45 ? RGB(0xffce62) : RGB(0xfff4ca);
    for (int j = -ry; j <= ry; ++j)
        for (int i = -rx; i <= rx; ++i) {
            int d = i*i+4*j*j;
            if (d <= rx*rx && d >= (rx-3)*(rx-3)) box(p,x+i,y+j,1,1,color);
        }
    if (age < 45) rays(p,bass ? 157 : 195,bass ? 67 : 53);
}

static void stage(Pixel *p, const TalaView *v, int bol) {
    room(p,v);
    if ((unsigned)v->audible_voice < T_VOICES) {
        melody(p,v);
        return;
    }
    if (v->audible_drums) {
        sprite(p,(Sprite){117,60,104,77,drums,drums_colors});
        if (!bol || !v->motion || (unsigned)v->strike_ms >= 105) return;
        if (bol == T_GE || bol == T_KE || bol == T_DHA || bol == T_DHIN)
            stroke(p,1,v->strike_ms);
        if (bol != T_GE && bol != T_KE) stroke(p,0,v->strike_ms);
        return;
    }
    if (v->audible_bed & 2) {
        sprite(p,tanpura_art);
        if (v->motion && (unsigned)v->pluck_ms < 600 && (unsigned)v->pluck_string < 4)
            string_light(p,1,v->pluck_string,v->pluck_ms);
    }
    if (v->audible_bed & 1) {
        sprite(p,shruti_art);
        if (v->motion) bellows(p,109,94,54,level(v->bellows));
    }
}

static const char *const bols[] = {"REST", "TIN", "Na", "DHIN", "DHa", "GE", "KE", "Ta"};
static void number(char out[5], int n, int percent);

/* In rack order. The selected page and the effective signal path are
   independent: an enabled page with zero mix has an unlit window. */
static void lamps(Pixel *p, const TalaView *v, Theme t, int x, int y) {
    for (int i = 0; i < FX_PAGES; ++i) {
        int lit = v->fx_active & (1<<i);
        char id[] = {"RDECPT"[i],0};
        box(p,x+10*i,y,9,11,lit ? JADE : t.panel);
        text(p,x+10*i+2,y+2,id,lit ? t.ground : t.label,1);
        if (v->fx && v->fx_page == i) box(p,x+10*i,y+12,9,2,t.gold);
    }
}

/* One carved bay per group. Keep the centre clear for the pitch trace. */
static void bay(Pixel *p, Theme t, int x, int w, int odd) {
    static const unsigned char rise[] = {11,8,7,6,6,4,3,3,2,2,1};
    Pixel sky = odd ? RGB(0x302038) : RGB(0x271c30);
    box(p,x,86,w,49,sky);
    box(p,x,84,w,1,t.line);
    box(p,x,85,w,2,t.panel);
    box(p,x,133,w,2,t.panel);
    for (int side = 0; side < 2; ++side) {
        int edge = side ? x+w-1 : x;
        box(p,edge,86,1,49,t.line);
        box(p,side ? edge-2 : edge,97,3,2,t.line);
        box(p,edge,97,1,1,t.gold);
        box(p,side ? edge-1 : edge+1,100,1,30,t.panel);
        for (int i = 0; i < 11 && i < w/2; ++i) {
            int a = edge+(side ? -i : i);
            box(p,a,86,1,rise[i],t.panel);
            box(p,a,86+rise[i],1,1,t.label);
        }
        box(p,side ? edge-2 : edge,131,3,2,t.line);
    }
    box(p,x+w/2-4,85,9,1,t.line);
    box(p,x+w/2-2,86,5,1,t.label);
    box(p,x+w/2-1,87,3,2,t.line);
    box(p,x+w/2,87,1,3,t.gold);
}

#include "timeline.h"

static void desk(Pixel *p, const TalaView *v, Theme t, const TalaScore *cycle, int live) {
    int count = cycle->grid.counts, stride = 224/count;
    int start = 120-stride*(count-1)/2, left = start-stride/2;
    int held = v->writing > 0 && v->writing <= count;
    int write = held ? v->writing : v->cursor;
    char step[5], key[5], n[5];
    number(step,write ? write : -1,0);
    text(p,10,42,"WRITE",t.gold,1);
    text(p,50,38,step,t.gold,2);
    pitch(key,held ? v->pitches[write-1] : v->note);
    text(p,10,57,key,t.ink,1);
    if (held) {
        number(n,v->length,0);
        text(p,41,57,"LEN",t.label,1);
        text(p,64,57,n,t.gold,1);
    } else text(p,41,57,"KEY",t.label,1);
    number(step,live ? v->beat : -1,0);
    text(p,88,42,"PLAY",JADE,1);
    text(p,124,38,step,JADE,2);
    pitch(key,live && v->voices ? v->seq_note : -1);
    text(p,88,57,key,t.ink,1);
    if (live) {
        number(n,v->voices,0);
        text(p,120,57,n,JADE,1);
        text(p,131,57,"VOX",t.label,1);
    }
    box(p,81,39,1,25,t.line);
    box(p,157,39,1,25,t.line);
    text(p,164,39,"FX",t.gold,1);
    text(p,186,39,v->fx_active ? "ACTIVE" : "DRY",t.ink,1);
    lamps(p,v,t,165,53);
    box(p,8,68,224,13,t.panel);
    text(p,11,71,"SEL:REST",t.label,1);
    text(p,75,71,"KEY+SEL:TIE",t.ink,1);
    if (v->undo) text(p,167,71,"SAVE:UNDO",t.gold,1);

    int first = 0, lo = 127, hi = 0;
    for (int g = 0; g < cycle->grid.groups; ++g) {
        int beats = cycle->grid.lengths[g];
        bay(p,t,left+first*stride,stride*beats-1,g&1);
        first += beats;
    }
    for (int i = 0; i < count; ++i) {
        int x = start+i*stride, m = v->pitches[i];
        if ((v->melody & (1<<i)) && (unsigned)m <= 127) {
            if (m < lo) lo = m;
            if (m > hi) hi = m;
        }
        if (live && v->beat == i+1) {
            box(p,x-5,91,11,41,RGB(0x314047));
            box(p,x-5,132,11,2,JADE);
        }
        for (int y = 96; y < 132; y += 6) box(p,x,y,1,1,t.line);
        if (write == i+1) {
            box(p,x-6,137,13,9,t.gold);
            for (int j = 0; j < 4; ++j) box(p,x-j,139+j,1+2*j,1,t.ground);
        } else box(p,x-2,141,5,1,t.line);
    }
    if (!v->melody && !live) {
        box(p,29,95,182,32,t.ground);
        text(p,58,100,"TAP A KEY TO WRITE",t.ink,1);
        text(p,41,114,"CHORD: 2-3 KEYS IN 90MS",t.gold,1);
        sparkle(p,35,110,3);
        sparkle(p,204,110,3);
    }
    /* Walk from attacks, never infer a pitch for an orphan continuation.
       Leave a gap between repeated attacks, even at identical pitch. */
    for (int i = 0; i < count; ++i) {
        int m = v->pitches[i];
        if (!(v->melody & (1<<i)) || (unsigned)m > 127) continue;
        int y = hi == lo ? 115 : 125-(m-lo)*19/(hi-lo);
        int chord = v->chords & (1<<i);
        Pixel c = v->writing == i+1 ? t.gold : chord ? RGB(0xff9577) : t.ink;
        int x = start+i*stride;
        const char *name = notes[m%12];
        box(p,x-width(name)/2-1,y-13,width(name)+2,9,t.ground);
        text(p,x-width(name)/2,y-12,name,c,1);
        for (int j = 0; j < count; ++j) {
            int k = (i+j)%count, a = left+k*stride;
            if (j && (!(v->ties & (1<<k)) || (v->melody & (1<<k)))) break;
            box(p,a+2,y-2,stride-4,5,c);
            box(p,a+2,y+3,stride-4,1,t.line);
            if (chord) box(p,a+2,y+5,stride-4,2,c);
            if (v->bent & (1<<k)) {
                /* A small rising and falling cutout, including on tied beats. */
                int mid = a+stride/2;
                for (int r = 0; r <= 4; ++r) {
                    int h = r < 3 ? r : 3;
                    box(p,mid-r,y-2+h,1,2,t.ground);
                    box(p,mid+r,y-2+h,1,2,t.ground);
                }
            }
            if (!j) {
                box(p,a+2,y-3,3,7,c);
            } else {
                int seam = k ? a : left+stride*count;
                box(p,seam-2,y-1,2,3,c);
                box(p,a,y-1,2,3,c);
                if (chord) {
                    box(p,seam-2,y+5,2,1,c);
                    box(p,a,y+5,2,1,c);
                }
                if (!k) for (int r = 0; r < 4; ++r) {
                    box(p,left-4+r,y-r,1,2*r+1,c);
                    box(p,seam+r,y-3+r,1,7-2*r,c);
                }
            }
        }
    }
}

static void guide(Pixel *p, const TalaView *v, Theme t, int count, int pad) {
    char n[5];
    if (v->mode == T_RIYAZ) return;
    box(p,8,137,232,10,t.ground);
    switch (v->mode) {
    case T_DRONE_MODE:
        text(p,10,125,"SEL CLEAR",t.label,1);
        /* One tab per physical key. Raised tabs are sharps; the bright
           foot remains visible on both types, even with motion off. */
        for (int i = 0; i < 27; ++i) {
            int x = 12+8*i, sharp = notes[(5+i)%12][1] != 0;
            int on = (unsigned)v->latch_mask & (1u<<i);
            box(p,x,137,7,sharp ? 5 : 8,on ? t.gold : sharp ? t.line : t.ink);
            if (on) {
                box(p,x+1,138,5,3,t.ground);
                box(p,x,143,7,3,t.gold);
            }
        }
        break;
    case T_LIVE:
        if (!v->split) {
            text(p,10,138,"HOLD LFO:EXPR",t.label,1);
            text(p,108,138,"HOLD SAVE:SESSIONS",t.label,1);
            break;
        }
        for (int i = 1; i <= 7; ++i) {
            int x = 8+32*(i-1);
            box(p,x,137,31,10,pad == i ? t.gold : t.panel);
            text(p,x+15-width(bols[i])/2,140,bols[i],pad == i ? t.ground : t.ink,1);
        }
        break;
    case T_COMPOSE:
        if (v->lane) {
            number(n,count,0);
            text(p,10,138,"KEYS 1-",t.label,1);
            text(p,59,138,n,t.gold,1);
            text(p,80,138,"TAP TO MUTE / UNMUTE",t.ink,1);
        }
        break;
    case T_EXPLORE:
        number(n,v->arp_count,0);
        text(p,10,129,"HELD",t.label,1);
        text(p,46,125,n,t.gold,2);
        for (int i = 0; i < 8; ++i) {
            int x = 84+i*18, y = 143-i%4;
            box(p,x,y,15,3,i < v->arp_count ? t.gold : t.line);
            if (i < v->arp_count) box(p,x+12,y-3,3,4,t.ink);
        }
        break;
    }
}

/* A brass cap, amber glass and a jade foot for this instrument. Only a
   reported attack can raise the flame. Gold rail: solid now, split next. */
static void lantern(Pixel *p, const TalaView *v, int i, int x, int y, int z, int own, int last) {
    static const char glass[] =
        "   1   "
        "  121  "
        " 13331 "
        "0134310"
        "0135310"
        " 13331 "
        "  666  "
        "   6   ";
    const BandPlaying *b = &v->band;
    int lost = v->lost;
    int lit = !lost && (b->active & (1<<i));
    int high = v->motion && (((unsigned)v->time_ms/160+i)&1);
    Pixel rim = lost ? palette.alert : palette.line;
    Pixel light = lit ? palette.ink : palette.label;
    Pixel colors[] = {lit ? RGB(0x90352a) : palette.panel,rim,light,
                      lit ? RGB(0xfa863e) : palette.panel,
                      lit && high ? light : rim,light,own ? JADE : rim};
    for (int j = 0; glass[j]; ++j) {
        if (glass[j] != ' ')
            box(p,x+(j%7-3)*z,y+(j/7-4)*z,z,z,colors[glass[j]-'0']);
    }
    if (!lost && (i == b->leader || (last && i == b->next))) {
        box(p,x-3*z,y+5*z,7*z,2,palette.gold);
        if (i != b->leader) box(p,x-1,y+5*z,3,2,palette.ground);
    }
}

static void score(Pixel *p, const TalaView *v, Theme t, const TalaScore *cycle) {
    int count = cycle->grid.counts;
    int beat = v->beat > 0 && v->beat <= count ? v->beat : 0;
    int live = v->running && beat && !v->lost && !v->uncertain;
    int hit = live && v->bol > T_REST && v->bol <= T_TA;
    int pads = (v->mode == T_LIVE && v->split) || (v->mode == T_COMPOSE && v->lane);
    int pad = pads && v->pad > 0 && v->pad <= T_TA ? v->pad : 0;
    int editor = v->mode == T_COMPOSE && !v->lane;
    if (editor && !v->fx && v->rec != T_STEP) timeline(p,v,t,cycle);
    else if (editor && !v->fx) desk(p,v,t,cycle,live);
    else if (!v->fx) {
        stage(p,v,pad ? pad : hit ? v->bol : 0);
        guide(p,v,t,count,pad);
    }

    char pos[] = "--/00";
    if (beat && !v->lost && !v->uncertain) {
        pos[0] = '0'+beat/10;
        pos[1] = '0'+beat%10;
    }
    pos[3] += count/10;
    pos[4] += count%10;
    if (!editor || v->fx) {
        text(p, 11, 43, "BEAT", t.label, 1);
        text(p, 10, 57, pos, t.ink, 2);
    }
    if (v->mode == T_RIYAZ) box(p,10,79,63,1,t.line);
    char keys[] = "LATCH 0/4";
    if ((unsigned)v->latch_count <= 4) keys[6] += v->latch_count;
    if (editor && v->fx) {
        char audition[5];
        pitch(audition,v->note);
        text(p,10,90,"KEYS",t.gold,1);
        text(p,45,90,audition,t.ink,1);
        text(p,10,101,"NO WRITE",t.ink,1);
        text(p,10,116,"LOOP+KEYS",t.label,1);
        lamps(p,v,t,11,129);
    } else if (!v->fx && v->mode == T_DRONE_MODE) {
        text(p,10,90,keys,t.gold,1);
        text(p,10,102,"TAP ON/OFF",t.ink,1);
        text(p,10,114,"RATE:PLUCK",t.label,1);
    } else if (v->fx || v->mode != T_COMPOSE || v->lane) {
        text(p,11,89,"BOL",t.label,1);
        text(p,10,104,live && (unsigned)v->bol <= T_TA ? bols[v->bol] : "--",t.gold,2);
        if (!v->fx && v->mode == T_RIYAZ && !v->running) {
            text(p,10,125,"HOLD LFO",t.label,1);
            text(p,10,137,"HOLD SAVE",t.label,1);
        }
        if (pad) {
            text(p,10,125,"PAD",t.label,1);
            text(p,40,125,bols[pad],t.gold,1);
        }
    }

    int first = 1;
    int stride = 224/count;
    int radius = stride >= 22 ? 6 : 4;
    for (int g = 0; g < cycle->grid.groups; ++g) {
        int n = cycle->grid.lengths[g];
        int x = 120-stride*(count-1)/2+stride*(first-1);
        char mark[] = {cycle->marks[g], 0};
        text(p, x-2, 148, mark, t.label, 1);
        if (n > 1) {
            box(p, x+6, 151, stride*(n-1)-5, 1, t.line);
            box(p, x+stride*(n-1), 152, 1, 3, t.line);
        }
        box(p, x, 165, stride*(n-1)+1, 1, t.line);
        if (live && beat == first && (!editor || v->fx)) {
            const char *gesture = *mark == 'L' ? "LAGHU" : *mark == 'D' ? "DRUTAM" :
                                  *mark == 'A' ? "ANUDRUTAM" :
                                  first == 1 ? (*mark == '0' ? "SAM KHaLi" : "SAM") :
                                  *mark == '0' ? "KHaLi" : "TaLi";
            text(p,11,v->mode == T_RIYAZ ? 129 : 77,gesture,t.ink,1);
        }
        for (int i = 0; i < n; ++i, x += stride) {
            int active = live && beat == first+i;
            if (active) {
                box(p, x-radius-2, 159, 2*radius+5, 13, t.gold);
                box(p, x-4, 173, 9, 2, t.gold);
            }
            if ((unsigned)v->muted & (1u << (first+i-1))) {
                box(p,x-5,163,11,5,active ? t.gold : t.ground);
                box(p,x-3,164,7,3,active ? t.ground : t.label);
                continue;
            }
            int r = radius-(i || active ? 1 : 0);
            for (int j = -r; j <= r; ++j) {
                int a = r-(j < 0 ? -j : j);
                box(p, x-a, 165+j, 2*a+1, 1, active ? t.ground : t.ink);
            }
        }
        first += n;
    }
    char key[5];
    int rolling = v->mode == T_EXPLORE && live && v->arp_count > 0;
    int shown = rolling ? v->seq_note : v->note;
    pitch(key,shown);
    int steps = v->mode == T_COMPOSE;
    const char *hint = editor && v->fx ? "KEYS: AUDITION" : steps && !v->fx && !v->running ? "HOLD EDIT:REC" :
                       steps ? "PLAY: LOOP" : v->mode == T_DRONE_MODE ? (v->fx ? keys : "LAST KEY") :
                       v->mode == T_LIVE ? "LEAD" : rolling ? "ROLL" :
                       v->mode == T_EXPLORE ? "KEY" : "KEYS: PLAY";
    if (steps && live && v->loop_bend && v->loop_bend >= -999 && v->loop_bend <= 999) {
        char cents[5];
        int b = v->loop_bend;
        number(cents,b < 0 ? -b : b,0);
        text(p,9,181,b < 0 ? "LOOP -" : "LOOP +",JADE,1);
        text(p,51,181,cents,JADE,1);
        text(p,53+width(cents),181,"C",JADE,1);
    } else text(p,9,181,hint,t.label,1);
    if (editor && !v->fx && live && v->bol > 0 && v->bol <= T_TA)
        text(p,87,181,bols[v->bol],t.gold,1);
    if (!steps && shown >= 0) text(p,87,181,key,t.gold,1);
    const BandPlaying *b = &v->band;
    if (b->players) {
        for (int i = 0; i < BAND_SEATS; ++i)
            if (b->players & (1<<i))
                lantern(p,v,i,119+8*i,183,1,i == b->seat,live && v->group == cycle->grid.groups);
    }
    if (v->pending > 0 && v->pending <= T_PATTERNS) {
        text(p, b->players ? 156 : 136, 181, b->players ? "NEXT" : "NEXT:", t.label, 1);
        text(p, b->players ? 187 : 178, 181, tala_scores[v->pending-1].short_name, t.gold, 1);
    } else {
        if (!v->motion && !b->players) text(p, 118, 181, "STILL", t.label, 1);
        text(p, 231-width(cycle->groups), 181, cycle->groups, t.ink, 1);
    }
}

static void number(char out[5], int n, int percent) {
    if (n < 0 || n > 999) { strcpy(out, "--"); return; }
    if (n >= 100) *out++ = '0'+n/100;
    if (n >= 10) *out++ = '0'+n/10%10;
    *out++ = '0'+n%10;
    if (percent) *out++ = '%';
    *out = 0;
}

static int bend_range(const TalaView *v) {
    return v->bend_range >= 1 && v->bend_range <= 7 ? v->bend_range : 2;
}

/* round(250 * 2^(n/25)), matching the four-octave mid sweep without libm. */
static const uint16_t mid_hz[] = {
    250,257,264,272,279,287,295,304,312,321,330,339,349,358,369,379,390,401,412,423,435,448,460,473,486,
    500,514,529,543,559,574,590,607,624,642,660,678,697,717,737,758,779,801,824,847,871,895,920,946,973,
    1000,1028,1057,1087,1117,1149,1181,1214,1248,1283,1320,1357,1395,1434,1474,1516,1558,1602,1647,1693,1741,1790,1840,1892,1945,
    2000,2056,2114,2173,2235,2297,2362,2428,2497,2567,2639,2713,2789,2868,2949,3031,3117,3204,3294,3387,3482,3580,3681,3784,3891,4000
};

static void effects(Pixel *p, const TalaView *v, Theme t) {
    static const char *const pages[FX_PAGES][5] = {
        {"REVERB","LEVEL","DECAY","TONE","TYPE"},
        {"DELAY","LEVEL","TIME","FEEDBACK","TYPE"},
        {"EQ","LOW","MID","HIGH","FREQ"},
        {"CHORUS","MIX","RATE","DEPTH","WIDTH"},
        {"PHASER","MIX","RATE","DEPTH","FEEDBACK"},
        {"TREMOLO","DEPTH","RATE","SHAPE","WIDTH"}
    };
    static const char *const types[2][3] = {{"ROOM","HALL","PLATE"},{"DUAL","TAPE","BOUNCE"}};
    int page = (unsigned)v->fx_page < FX_PAGES ? v->fx_page : FX_REVERB;
    int bypass = v->bypass & (1 << page);
    const Pixel brass[] = {t.gold,t.label,RGB(0xff9577),RGB(0x98f2d6)};
    for (int i = 0; i < 4; ++i) {
        int y = 37+27*i, bend = !i && v->bend > 0;
        int n = bend ? bend_range(v) : level(v->param[page][i]);
        int fill = bend ? n*100/7 : n;
        char knob[] = {'K','1'+i,0}, value[5];
        box(p,80,y,152,25,t.panel);
        box(p,84,y+3,18,11,brass[i]);
        text(p,87,y+5,knob,t.ground,1);
        text(p,108,y+5,bend ? "BEND" : pages[page][i+1],t.ink,1);
        if (page <= FX_DELAY && i == 3) {
            int type = n > 2 ? 2 : n;
            const char *name = types[page][type];
            text(p,230-(strlen(name)==4 ? 46 : 2*width(name)),y+5,name,brass[i],2);
            box(p,82,y+16,60,5,t.ground);
            box(p,82+21*type,y+16,18,5,brass[i]);
            for (int j = 0; j < 3; ++j) box(p,82+21*j,y+22,18,1,t.line);
            continue;
        }
        int gain = page == FX_EQ && i < 3 && !bend;
        if (gain) {
            int db = (n < 50 ? 50-n : n-50)*24;
            char fraction[] = {'0'+db/10%10,'0'+db%10,0};
            number(value,db/100,0);
            text(p,146,y+5,"DB",t.label,1);
            text(p,192-2*width(value),y+5,n < 50 ? "-" : n > 50 ? "+" : " ",brass[i],2);
            text(p,206-2*width(value),y+5,value,brass[i],2);
            box(p,209,y+16,3,3,brass[i]);
            text(p,216,y+12,fraction,brass[i],1);
        } else {
            if (bend) { strcpy(value,"0ST"); value[0] += n; }
            else if (page == FX_EQ) {
                int hz = mid_hz[n];
                text(p,146,y+5,"HZ",t.label,1);
                for (int j = 3; j >= 0; --j, hz /= 10) value[j] = '0'+hz%10;
                value[4] = 0;
                if (value[0] == '0') value[0] = ' ';
            } else number(value,n,1);
            text(p,230-(strlen(value)==4 ? 46 : 2*width(value)),y+5,value,brass[i],2);
        }
        /* One pixel per point, with decade marks below the track. */
        box(p,82,y+16,100,5,t.ground);
        if (gain) {
            box(p,82+(n < 50 ? n : 50),y+17,n < 50 ? 50-n : n-50,3,brass[i]);
            box(p,131,y+15,2,2,t.ink);
        } else {
            box(p,82,y+17,fill,3,brass[i]);
            if (fill) box(p,81+fill,y+16,1,5,t.ink);
        }
        for (int j = 0; j <= 100; j += 10)
            box(p,82+j,y+21,1,j%50 ? 1 : 2,t.line);
    }
    box(p,8,192,224,33,t.panel);
    box(p,12,195,46,27,t.line);
    box(p,13,196,44,25,t.ground);
    text(p,23,202,"FX",t.gold,2);
    sparkle(p,17,200,2);
    sparkle(p,52,216,2);
    text(p,66,195,pages[page][0],v->bend > 0 ? t.ink : t.gold,2);
    box(p,174,195,54,14,bypass ? t.alert : brass[3]);
    text(p,bypass ? 181 : 195,198,bypass ? "BYPASS" : "ON",t.ground,1);
    text(p,66,214,bypass ? "SEL:ENABLE" : "SEL:BYPASS",t.label,1);
    text(p,146,214,"FX/HOME:EXIT",t.ink,1);
}

static void knobs(Pixel *p, const TalaView *v, Theme t, const TalaScore *cycle) {
    char sa[5], tempo[5], mix[5], keys[5];
    pitch(sa, v->sa);
    number(tempo, v->bpm, 0);
    number(mix, v->mix, 1);
    char range[] = {'0'+bend_range(v),'S','T',0};
    const char *values[] = {v->bend > 0 ? range : sa, cycle->short_name, v->external ? "EXT" : tempo, mix};
    const char *labels[] = {v->bend > 0 ? "BEND" : "SA", "TaLA", "TEMPO", "MIX"};
    if (v->mode == T_DRONE_MODE) {
        number(keys,v->latch_level,1);
        number(mix,v->bed_level,1);
        number(tempo,v->loop_speed,1);
        labels[1] = "KEYS"; values[1] = keys;
        labels[2] = "BACK"; values[2] = mix;
        labels[3] = "RATE"; values[3] = tempo;
    }
    box(p, 8, 192, 224, 33, t.panel);
    for (int i = 0; i < 4; ++i) {
        int x = 8+56*i;
        if (i) box(p, x, 196, 1, 25, t.line);
        char digit[] = {'K',(char)('1'+i), 0};
        text(p, x+4, 196, digit, t.label, 1);
        text(p, x+20, 196, labels[i], t.ink, 1);
        int z = strlen(values[i]) <= 4 ? 2 : 1;
        int w = strlen(values[i]) == 4 ? 46 : width(values[i])*z;
        text(p, x+28-w/2, 214-7*z/2, values[i], t.gold, z);
    }
}

static void controls(Pixel *p, const TalaView *v, Theme t) {
    int scale = (unsigned)v->scale < T_SCALES ? v->scale : 0;
    char id[] = {'0'+scale/10, '0'+scale%10, 0};
    int oct = v->octave >= -3 && v->octave <= 3 ? v->octave : 0;
    char shift[] = {oct < 0 ? '-' : oct ? '+' : ' ', '0'+(oct < 0 ? -oct : oct), 0};
    text(p,9,229,"ALGO",t.label,1);
    text(p,41,229,id,t.gold,1);
    text(p,59,229,tala_scale_name(scale),t.ink,1);
    text(p,192,229,"OCT",t.label,1);
    text(p,219,229,shift,t.gold,1);

    /* A single line over the courtyard lintel; no changes to the timing lanes. */
    box(p,8,26,224,9,t.ground);
    int recent = (unsigned)v->focus_ms <= 1200;
    if (v->bend > 0 || (recent && v->focus == T_BEND)) {
        int cents = v->bend >= 0 && v->bend <= 700 ? v->bend : 0;
        int range = bend_range(v);
        char pull[5], limit[] = "K1 RANGE 2ST";
        limit[9] = '0'+range;
        number(pull,cents,0);
        text(p,9,27,"ENV +",t.gold,1);
        text(p,44,27,pull,t.ink,1);
        text(p,66,27,"C",t.ink,1);
        box(p,78,29,63,3,t.line);
        box(p,78,29,63*cents/700,3,t.gold);
        box(p,77+9*range,27,2,7,t.ink);
        text(p,150,27,limit,t.gold,1);
        return;
    }
    if (v->fx) {
        text(p,9,27,"SELECT:PAGE",t.label,1);
        for (int i = 0; i < FX_PAGES; ++i) {
            int active = i == v->fx_page;
            box(p,94+9*i,active ? 27 : 29,6,active ? 7 : 3,active ? t.gold : t.line);
            if (v->fx_active & (1<<i)) box(p,94+9*i,30,6,2,JADE);
        }
        text(p,156,27,v->mode == T_COMPOSE ? "EDIT:LANE" : "ENV+K1:BEND",t.gold,1);
    } else if (v->mode == T_DRONE_MODE) {
        text(p,9,27,"PRESET:KEYS",t.ink,1);
        text(p,91,27,"HOLD ARP:MIX",t.label,1);
        text(p,181,27,"EDIT:",t.gold,1);
        text(p,216,27,intervals[v->interval & 3],t.gold,1);
    } else if (v->mode == T_LIVE) {
        text(p,9,27,v->split ? "F3-B3 PADS C4+ LEAD" : "FULL KEYBOARD",t.ink,1);
        text(p,v->split ? 153 : 119,27,v->split ? "SEL:FULL" : "SEL:F3-B3 PADS",t.gold,1);
    } else if (v->mode == T_COMPOSE) {
        const char *action = v->rec == T_ARM ? "REC:CANCEL" :
                             v->rec == T_LISTEN ? "KEYS:AUDITION" :
                             v->rec == T_REC || v->rec == T_DUB ? "REC:PUNCH OUT" : "HOLD TO EXTEND";
        text(p,9,27,v->lane ? "DRUMS" : action,t.ink,1);
        text(p,116,27,v->running ? (v->lane ? "EDIT:MELODY" : "EDIT:DRUMS") :
             (v->lane ? "EDIT/SEQ:MELODY" : "EDIT/SEQ:DRUMS"),t.gold,1);
    } else if (v->mode == T_EXPLORE) {
        text(p,9,27,v->running ? "HOLD KEYS TO ROLL" : "FREE PLAY  PLAY: ROLL",t.ink,1);
    } else {
        text(p,9,27,"SELECT MODE",t.label,1);
        text(p,98,27,v->voice == T_SITAR ? "HOLD ENV: BEND" : "PRESET: INSTRUMENT",t.gold,1);
    }
    if (!recent) return;
    int bank = v->mode != T_DRONE_MODE && v->mode != T_COMPOSE;
    if (v->focus == T_SCALE || (v->focus == T_SCALE_BANK && bank)) {
        box(p,8,26,228,9,t.ground);
        text(p,9,27,bank ? "EDIT SKIP" : "ALGO",v->focus == T_SCALE_BANK ? t.gold : t.label,1);
        if (scale >= 25) {
            char mela[] = "MELA #00";
            mela[6] += (scale-24)/10;
            mela[7] += (scale-24)%10;
            text(p,75,27,mela,t.ink,1);
        } else if (scale) text(p,75,27,scale < 15 ? "HINDUSTANI" : "CARNATIC",t.ink,1);
        int n = tala_scale_size(scale);
        int tonic = (unsigned)v->sa <= 127 ? v->sa%12 : 0;
        for (int i = 0; i < n; ++i) {
            int pc = (tonic+tala_scale_pc(scale,i))%12;
            text(p,scale ? 146+i*(91/n) : 76+i*(156/n),27,notes[pc],i ? t.ink : t.gold,1);
        }
    } else if (v->focus == T_OCTAVE) {
        box(p,8,26,224,9,t.ground);
        text(p,10,27,"OCT- OCT+",t.label,1);
        text(p,89,27,"KEY SHIFT",t.ink,1);
        text(p,162,27,shift,t.gold,1);
    } else if (v->focus == T_VOICE && (unsigned)v->voice < T_VOICES) {
        char slot[5];
        number(slot,v->voice+1,0);
        box(p,8,26,224,9,t.ground);
        text(p,10,27,"PRESET",t.label,1);
        text(p,60,27,slot,t.gold,1);
        text(p,89,27,tala_voice_name(v->voice),t.ink,1);
    }
}

void tala_draw(uint16_t *pixels, const TalaView *v) {
    if (v->title) {
        tala_title(pixels,v->time_ms);
        return;
    }
    Theme t = palette;
    const TalaScore *cycle = &tala_scores[(unsigned)v->pattern < T_PATTERNS ? v->pattern : 0];
    box(pixels, 0, 0, 240, 240, t.ground);
    status(pixels, v, t);
    score(pixels, v, t, cycle);
    if (v->fx) effects(pixels, v, t);
    else knobs(pixels, v, t, cycle);
    controls(pixels, v, t);
}

#include "pages.h"
