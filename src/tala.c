#include "tala.h"
#include "ensemble.h"
#include "catalog.h"
#include "transport.h"
#include "tala_atomic.h"
#include <limits.h>
#include <math.h>
#include <string.h>

#ifdef TALA_PI32_SINGLE_CORE
/* The freestanding Pi32 runtime supplies memcpy, but not the overlapping
   copy emitted for some optimized phrase transfers. */
void *memmove(void *dst,const void *src,size_t bytes)
{
    volatile uint8_t *d=dst;
    const uint8_t *p=src;
    if ((uintptr_t)d<(uintptr_t)p) {
        for (size_t i=0;i<bytes;i++) d[i]=p[i];
    } else if (d!=p) {
        while (bytes) {--bytes;d[bytes]=p[bytes];}
    }
    return dst;
}
#endif

enum { PANEL=32, HELD=32, SEQUENCE_ID=33*128 };
enum { CHORD=3 };
static TalaTake takes[T_PATTERNS+1]
#ifdef TALA_PI32_SINGLE_CORE
    __attribute__((section(".pool")))
#endif
    ;
typedef struct { uint8_t pitch[CHORD], velocity[CHORD]; } Step;
typedef struct { Step notes[16]; int cursor, occupied, ties, chords, bent; } Line;
/* Fixed 24 PPQN per cell. Keep curves and undo out of the small data bank.
   A gesture overwrites at most the pattern's own sixteen cells. */
typedef struct { int16_t cents[16][24]; } Curve;
static Curve curves[T_PATTERNS+1]
#ifdef TALA_PI32_SINGLE_CORE
    __attribute__((section(".pool")))
#endif
    ;
typedef struct { int muted, lane; Line line; } LastEdit;
typedef struct {
    uint64_t start, phase;
    int keys[CHORD], ticks, manual;
} Gesture;
/* Physical identity stays fixed while mapping can change mid-note. */
typedef struct { uint8_t channel, key, sustained, pitch, velocity; } Down;
static struct {
    TalaView v;
    Master master;
    Follower follower;
    unsigned num,den;
    uint64_t frames, last_hit, last_note, origin, rounds;
    uint64_t focus_frame, pad_frame;
    int struck, masks[T_PATTERNS];
    Line lines[T_PATTERNS];
    LastEdit previous;
    Gesture gesture;
    Step sounding;
    int origin_step, last_sub, fill_next;
    uint8_t arp[27]; /* physical keyboard order, 0 empty, else MIDI+1 */
    int last_arp,audition;
    Down down[HELD];
    unsigned held;
    unsigned char pedal[PANEL];
    float bend,pressure,gain,meter,fade;
} s;

static void take_stop(void);
static void take_release(void);
static void take_finish(void);
static void take_reset(void);
static void take_input(int ch,int key,int pitch,int vel);
static void group_reset(void);
static void group_cancel(void);
static int group_drone(void);
static int group_playing(void);
static int group_block(int action);
static void group_input(int ch,int key,int pitch,int vel);

static int step(int base, int delta, int lo, int hi)
{
    if (delta < lo-base) return lo;
    if (delta > hi-base) return hi;
    return base+delta;
}

static int rotate(int base, int delta, int n) { return (base+delta%n+n)%n; }
#ifdef TALA_RUNTIME_PITCH
#include "pitch.h"
static float hz(int key) { return tala_midi_hz(key); }
#else
static float hz(int key) { return (float)music_hz(440,100*(key-69)); }
#endif
static void config(void)
{
    ens_drone(s.v.backing,s.v.tuning);
    s.v.sa_mhz=(int)(1000.f*hz(s.v.sa)*exp2f(s.v.tuning/1200.f)+.5f);
    ens_expression(s.v.ornament,s.v.depth,s.v.rate,s.v.articulation==2?s.v.glide:0);
    ens_settings(hz(s.v.sa),group_drone(),s.v.mix,s.v.mode==T_EXPLORE);
    ens_backing(s.v.latch_level,s.v.bed_level,s.v.loop_speed,s.v.interval);
}

static void finish_write(void)
{
    s.v.writing=s.v.length=0;
}

static void refresh_line(void)
{
    const Line *l=&s.lines[s.v.pattern];
    s.v.cursor=l->cursor+1;
    s.v.melody=l->occupied;
    s.v.ties=l->ties;
    s.v.chords=l->chords;
    s.v.bent=l->bent;
    for (int i=0;i<16;++i) {
        int top=-1;
        for (int j=0;j<CHORD && l->notes[i].velocity[j];++j)
            if (l->notes[i].pitch[j]>top) top=l->notes[i].pitch[j];
        s.v.pitches[i]=top;
    }
}

static void choose(int index)
{
    ++s.v.phrase_revision;
    take_stop();
    finish_write();
    s.v.pattern=index;
    s.v.loop_voice=takes[index].voice;
    s.v.full=0;
    s.v.count=tala_scores[index].grid.counts;
    s.v.muted=s.masks[index];
    s.v.pending=0;
    s.v.undo=0;
    refresh_line();
}

static void release_sequence(void)
{
    s.v.loop_bend=0;
    ens_phrase_bend(0);
    for (int i=0;i<s.v.voices;i++) ens_release(SEQUENCE_ID+i);
    s.v.voices=0;
    s.origin_step=-1;
    s.v.seq_note=-1;
}

static void clear_arp(void)
{
    memset(s.arp,0,sizeof s.arp);
    s.v.arp_count=0;
    s.last_arp=-1;
}

static void stop(void)
{
    take_stop();
    finish_write();
    if (s.v.running) ens_damp_drums();
    release_sequence();
    s.last_arp=-1;
    s.v.pad=0;
    s.v.running=s.v.fill=s.v.beat=s.v.group=s.v.cycle=s.v.bol=s.struck=0;
    s.v.rec=T_STEP;
    s.origin=s.rounds=0;
    s.last_sub=s.fill_next=0;
    if (s.v.pending) choose(s.v.pending-1);
}

void tala_panic(void)
{
    group_cancel();
    s.v.title=0;
    s.v.bend=s.v.latch_count=s.v.latch_mask=s.v.pad=0;
    s.v.pending=0;
    stop();
    clear_arp();
    s.v.note=-1;
    s.held=s.v.drone=s.audition=0;
    memset(s.pedal,0,sizeof s.pedal);
    s.bend=s.pressure=s.meter=0;
    follow_byte(&s.follower,0xff,s.follower.last_us);
    ens_silence();
    ens_rack(s.v.param,s.v.bypass);
    config();
}

void tala_init(unsigned num,unsigned den)
{
    group_reset();
    memset(&s,0,sizeof s);
    memset(curves,0,sizeof curves);
    memset(takes,0,sizeof takes);
    take_reset();
    s.v=(TalaView){.bpm=120,.motion=1,.sa=48,.mix=76,.note=-1,.title=1,
                    .seq_note=-1,.bend_range=2,.latch_level=100,.bed_level=100,
                    .depth=30,.rate=45,.glide=18,.fav_scale={1,2,4,5},.fav_pattern={1,0,4,3},
                    .backing={{100,100,50,50},{100,50,50,50},{50,50,50,50}},.grid=3,.leadin=2,
                   .loop_speed=100,.audible_voice=-1,.pulse_ms=-1,.param={
                       {22,40,65,0},{0,50,46,0},{50,50,50,50},
                       {0,32,50,65},{0,20,60,35},{0,45,30,50}}};
    s.last_arp=-1;
    if (!den || num<32000ull*den || num>96000ull*den) {num=44100;den=1;}
    s.num=num; s.den=den;
    s.fade=1-expf(-250.f*den/num);
    ens_init((float)num/den);
    ens_rack(s.v.param,0);
    choose(0);
    config();
}

static void remove_note(unsigned i);

static void clear_panel(void)
{
    finish_write();
    for (unsigned i=s.held;i>0;--i)
        if (s.down[i-1].channel==PANEL) remove_note(i-1);
    s.v.latch_count=s.v.latch_mask=0;
}

static void change_mode(int mode)
{
    if (s.v.mode==mode) return;
    take_stop();
    clear_panel();
    clear_arp();
    release_sequence();
    s.v.mode=mode;
    s.v.rec=s.v.running && mode==T_COMPOSE ? T_LISTEN:T_STEP;
    s.v.lane=s.v.pad=s.v.split=0;
    config();
}

/* A change of instrument is an explicit new attack. Keep the pitches that
   were played, even if the player subsequently changed octave or scale. */
static void select_voice(int voice)
{
    if (s.v.voice==voice) return;
    s.v.voice=voice;
    if (s.v.mode!=T_DRONE_MODE || !s.v.latch_count) return;
    for (unsigned i=0;i<s.held;i++) {
        const Down *n=&s.down[i];
        if (n->channel!=PANEL) continue;
        int id=PANEL*128+n->key;
        ens_note(id,voice,hz(n->pitch),n->velocity/127.f);
        ens_latch(id);
    }
    s.last_note=s.frames;
}

static void remember(void)
{
    TalaView *v=&s.v;
    ++v->phrase_revision;
    s.previous=(LastEdit){v->muted,v->lane,s.lines[v->pattern]};
    curves[T_PATTERNS]=curves[v->pattern];
    takes[T_PATTERNS]=takes[v->pattern];
    v->undo=1;
}

/* Extend a changed target to the end of its cell. No background sampling,
   and a tap with bend already held captures the initial pitch as well. */
static void paint_bend(int i,int tick)
{
    int wheel=(int)(s.bend*100.f+(s.bend<0 ? -.5f : .5f));
    int value=s.v.bend+wheel;
    int16_t *row=curves[s.v.pattern].cents[i];
    for (int j=tick;j<24;j++) row[j]=(int16_t)value;
    Line *l=&s.lines[s.v.pattern];
    l->bent&=~(1<<i);
    for (int j=0;j<24;j++) if (row[j]) {l->bent|=1<<i;break;}
    s.v.bent=l->bent;
}

#ifdef TALA_PI32_SINGLE_CORE
__attribute__((noinline))
#endif
static int bend_tick(uint64_t phase,uint64_t five_rates)
{
    /* 24 / 60 = 2 / 5. Only a shift and division in this helper. */
    return (int)((phase<<1)/five_rates);
}

static uint64_t time_product(uint32_t units,uint32_t scale);

static void capture_bend(void)
{
    if (!s.v.writing || s.v.fx) return;
    int tick=s.gesture.ticks;
    if (!s.v.external || !s.v.running)
        tick=bend_tick(s.gesture.phase,time_product(5,s.num));
    if ((unsigned)tick<24) paint_bend((s.v.cursor+s.v.count-2)%s.v.count,tick);
}

static void write_cell(int pitch,int vel,int tie)
{
    Line *l=&s.lines[s.v.pattern];
    int i=l->cursor,bit=1<<i;
    /* Replacing a note never inherits a stale chain of continuations. */
    l->occupied&=~bit;
    l->chords&=~bit;
    l->ties&=~bit;
    l->bent&=~bit;
    l->notes[i]=(Step){0};
    l->cursor=(i+1)%s.v.count;
    for (int n=l->cursor;l->ties&(1<<n);n=(n+1)%s.v.count)
        l->ties&=~(1<<n);
    l->bent&=l->ties|l->occupied;
    if (vel || tie) paint_bend(i,0);
    if (tie) l->ties|=bit;
    else if (vel) {
        l->notes[i].pitch[0]=(uint8_t)pitch;
        l->notes[i].velocity[0]=(uint8_t)vel;
        l->occupied|=bit;
    }
    refresh_line();
}

static void extend(void)
{
    if (!s.v.writing || s.v.length>=s.v.count) return;
    write_cell(0,0,1);
    ++s.v.length;
}

/* Pi32v2 R3: isolate widening products from nearby memory loads. */
#ifdef TALA_PI32_SINGLE_CORE
__attribute__((noinline))
#endif
static uint64_t time_product(uint32_t units,uint32_t scale)
{
    return (uint64_t)units*scale;
}

static void write_key(int key,int vel)
{
    Gesture *g=&s.gesture;
    if (!vel) {
        if (!s.v.writing) return;
        int still=0;
        for (int j=0;j<CHORD;j++) {
            if (g->keys[j]==key+1) g->keys[j]=0;
            still|=g->keys[j];
        }
        if (!still) finish_write();
        return;
    }
    if (s.v.fx) return; /* play through the rack without altering the score */
    uint64_t elapsed=s.frames-g->start;
    if (s.v.writing && s.v.length==1 && elapsed<=8640 &&
        time_product((uint32_t)elapsed*100,s.den)<=time_product(9,s.num)) {
        int i=s.v.writing-1;
        Line *l=&s.lines[s.v.pattern];
        Step *t=&l->notes[i];
        for (int j=0;j<CHORD;j++) {
            if (g->keys[j]==key+1) return;
            if (t->velocity[j]) {
                if (!g->keys[j] && t->pitch[j]==s.v.note) {
                    g->keys[j]=key+1;
                    t->velocity[j]=(uint8_t)vel;
                    return;
                }
                continue;
            }
            t->pitch[j]=(uint8_t)s.v.note;
            t->velocity[j]=(uint8_t)vel;
            g->keys[j]=key+1;
            l->chords|=1<<i;
            refresh_line();
            return;
        }
        return; /* further keys still sound, but don't corrupt the next beat */
    }
    remember();
    *g=(Gesture){.start=s.frames,.keys={key+1}};
    s.v.writing=s.v.cursor;
    s.v.length=1;
    write_cell(s.v.note,vel,0);
}

/* One input beat relative to key-down, not the next grid boundary. A
   256-frame slice is always shorter than one beat. Account for elapsed
   frames before applying the next playback edge, including exact ties. */
static void held_time(unsigned frames)
{
    if (!s.v.writing || s.gesture.manual || s.v.length==s.v.count ||
        (s.v.external && s.v.running)) return;
    s.gesture.phase+=time_product(frames*s.v.bpm,s.den);
    uint64_t beat=time_product(60,s.num);
    if (s.gesture.phase>=beat) {s.gesture.phase-=beat;extend();}
}

#include "recorder.h"
#include "group.h"

static void undo(void)
{
    TalaView *v=&s.v;
    if (!v->undo || v->mode!=T_COMPOSE) return;
    ++v->phrase_revision;
    take_stop();
    release_sequence();
    takes[v->pattern]=takes[T_PATTERNS];
    v->loop_voice=takes[v->pattern].voice;
    v->full=0;
    if (s.previous.lane!=v->lane) clear_panel();
    else finish_write();
    s.lines[v->pattern]=s.previous.line;
    curves[v->pattern]=curves[T_PATTERNS];
    v->muted=s.masks[v->pattern]=s.previous.muted;
    v->lane=s.previous.lane;
    refresh_line();
    v->undo=0;
}

static void pull(int down)
{
    s.v.bend=down ? 100*s.v.bend_range : 0;
    ens_meend(s.v.bend*.01f);
    capture_bend();
}

void tala_control(int action,int d)
{
    TalaView *v=&s.v;
    if (!d || (unsigned)action>T_INTERVAL || group_block(action)) return;
    v->title=0;
    v->focus=action;
    s.focus_frame=s.frames;
    if (action>=T_RECORD) { take_control(action,d); return; }
    if (v->fx) {
        int page=v->fx_page;
        if (action==T_HOME) { v->fx=0; return; }
        if (action==T_MODE) { v->fx_page=rotate(page,d,FX_PAGES);return; }
        if (action==T_ACK && !s.follower.loss_latched) {
            v->bypass^=1<<page;
            ens_rack(v->param,v->bypass);
            return;
        }
        if (action>=T_K1 && action<=T_K4 && !(action==T_K1 && v->bend)) {
            int *value=&v->param[page][action-T_K1];
            *value=step(*value,d,0,(page<=FX_DELAY && action==T_K4) ? 2 : 100);
            ens_rack(v->param,v->bypass);
            return;
        }
    }
    if (!v->fx && v->mode==T_DRONE_MODE) {
        switch (action) {
        case T_K2: v->latch_level=step(v->latch_level,d,0,100); break;
        case T_K3: v->bed_level=step(v->bed_level,d,0,100); break;
        case T_K4: v->loop_speed=step(v->loop_speed,d,50,200); break;
        case T_SCALE_BANK: v->interval=rotate(v->interval,d,4); break;
        default: break;
        }
        if ((action>=T_K2 && action<=T_K4) || action==T_SCALE_BANK) {
            ens_backing(v->latch_level,v->bed_level,v->loop_speed,v->interval);
            return;
        }
    }
    switch (action) {
    case T_AUDITION:
        if (d>0 && v->mode==T_COMPOSE) take_finish();
        if (v->mode==T_COMPOSE) clear_panel();
        s.audition=d>0;
        return;
    case T_ARTICULATION: {
        int next=step(v->articulation,d,0,2);
        if (next!=v->articulation && (v->mode==T_RIYAZ || v->mode==T_LIVE || (v->mode==T_COMPOSE && s.audition))) clear_panel();
        v->articulation=next;
        break;
    }
    case T_ORNAMENT: v->ornament=rotate(v->ornament,d,4); break;
    case T_RATE: v->rate=step(v->rate,d,0,100); break;
    case T_DEPTH: v->depth=step(v->depth,d,0,100); break;
    case T_GLIDE: v->glide=step(v->glide,d,0,100); break;
    case T_VELOCITY: v->velocity=rotate(v->velocity,d,4); return;
    case T_PIN:
        if ((unsigned)d<=4) { v->fav_scale[d-1]=v->scale; v->fav_pattern[d-1]=v->pattern; }
        return;
    case T_RECALL:
        if ((unsigned)d>4) return;
        v->scale=v->fav_scale[d-1];
        if (v->running) v->pending=v->fav_pattern[d-1]==v->pattern ? 0 : v->fav_pattern[d-1]+1;
        else if (v->pattern!=v->fav_pattern[d-1]) choose(v->fav_pattern[d-1]);
        return;
    case T_PANIC: tala_panic(); return;
    case T_PLAY:
        if (v->external) {
            s.follower.running=false;
            stop();
        } else if (v->running) stop();
        else {
            v->running=master_init(&s.master,s.num,s.den,1000u*v->bpm);
            if (v->running) take_start();
        }
        return;
    case T_ACK:
        if (s.follower.loss_latched) follow_ack_loss(&s.follower);
        else if (v->mode==T_DRONE_MODE) clear_panel();
        else if (v->mode==T_LIVE) {v->split^=1; v->pad=0;}
        else if (v->mode==T_COMPOSE && !v->running && v->rec==T_STEP && !v->lane) {
            if (v->writing) {s.gesture.manual=1;extend();}
            else {remember();write_cell(0,0,0);}
        }
        return;
    case T_BEND: pull(d>0); return;
    case T_UNDO: if (!v->fx) undo(); return;
    case T_HOME: change_mode(T_RIYAZ); return;
    case T_FX: if (!v->fx) take_finish(); v->fx^=1; return;
    case T_MOTION: v->motion^=1; return;
    case T_SOURCE:
        if (!v->running && !s.follower.running) {
            v->external=rotate(v->external,d,3);
            s.follower=(Follower){0};
        }
        return;
    case T_DRONE: v->drone=rotate(v->drone,d,4); break;
    case T_VOICE: select_voice(rotate(v->voice,d,T_VOICES)); return;
    case T_OCTAVE: v->octave=step(v->octave,d,-3,3); return;
    case T_SCALE: v->scale=rotate(v->scale,d,T_SCALES); return;
    case T_SCALE_BANK:
        if (v->mode==T_COMPOSE) {take_finish();clear_panel();v->lane^=1;}
        else v->scale=tala_scale_bank(v->scale,d);
        return;
    case T_DISMISS: return;
    case T_MODE: change_mode(rotate(v->mode,d,5)); return;
    case T_FILL:
        if (v->mode==T_COMPOSE && !v->running) { take_finish();clear_panel(); v->lane^=1; }
        else {
            v->fill^=1;
            /* A request after the last playable subdivision must not vanish. */
            s.fill_next=v->fill && v->beat==v->count && s.last_sub>=18;
        }
        return;
    case T_K1:
        if (v->bend) { v->bend_range=step(v->bend_range,d,1,7);pull(1);return; }
        v->sa=step(v->sa,d,36,59); break;
    case T_K2: {
        int i=rotate(v->pending ? v->pending-1 : v->pattern,d,T_PATTERNS);
        if (v->running) v->pending=i==v->pattern ? 0 : i+1;
        else choose(i);
        return;
    }
    case T_K3:
        if (!v->external) {
            v->bpm=step(v->bpm,d,20,300);
            if (v->running) master_tempo(&s.master,1000u*v->bpm);
        }
        return;
    case T_K4: v->mix=step(v->mix,d,0,100); break;
    default: return;
    }
    config();
}

/* Slots identify notes uniquely across panel, two ports and 16 channels.
   A stolen slot is released before reuse. Never scan an unbounded note list. */
static void remove_note(unsigned i)
{
    Down n=s.down[i];
    if (group_playing()) group_input(n.channel,n.key,n.pitch,0);
    if (s.v.mode==T_COMPOSE) take_input(n.channel,n.key,n.pitch,0);
    ens_release(n.channel*128+n.key);
    --s.held;
    for (;i<s.held;i++) s.down[i]=s.down[i+1];
    s.v.note=s.held ? s.down[s.held-1].pitch : -1;
}

static void note(int ch,int key,int vel)
{
    /* Last-note priority on the panel only. Drone latches, arpeggios,
       entered chords and external MIDI keep their independent gates. */
    int join=ch==PANEL && s.v.articulation && (s.v.mode==T_LIVE || s.v.mode==T_RIYAZ || (s.v.mode==T_COMPOSE && s.audition));
    int last=-1,previous=-1;
    if (join) for (unsigned j=0;j<s.held;j++) if (s.down[j].channel==PANEL) {
        previous=last; last=(int)j;
    }
    for (unsigned i=0;i<s.held;i++) {
        Down *n=&s.down[i];
        if (n->channel!=ch || n->key!=key) continue;
        if (!vel && ch!=PANEL && s.pedal[ch]) { n->sustained=1; return; }
        if (!vel && last==(int)i && previous>=0) {
            Down p=s.down[previous];
            int id=PANEL*128+p.key;
            if (!ens_join(PANEL*128+key,id,s.v.voice,hz(p.pitch),p.velocity/127.f))
                ens_note(id,s.v.voice,hz(p.pitch),p.velocity/127.f);
        }
        remove_note(i);
        if (last==(int)i) last=-1;
        else if (last>(int)i) --last;
        break;
    }
    if (!vel) return;
    s.v.title=0;
    if (s.held==HELD) {
        unsigned victim=1;
        while (victim<HELD && s.down[victim].channel==PANEL) ++victim;
        if (victim==HELD) victim=0;
        for (unsigned i=0;i<HELD;i++) if (s.down[i].sustained) { victim=i;break; }
        remove_note(victim);
        if (last==(int)victim) last=-1;
        else if (last>(int)victim) --last;
    }
    int pitch=ch==PANEL ? tala_scale_note(s.v.scale,s.v.sa,key,s.v.octave) : key;
    s.down[s.held++]=(Down){ch,key,0,pitch,vel};
    s.v.note=pitch;
    s.last_note=s.frames;
    if (group_playing()) group_input(ch,key,pitch,vel);
    if (ch==PANEL && s.v.mode==T_EXPLORE && s.v.running) return;
    if (last>=0) {
        int old=PANEL*128+s.down[last].key;
        if (ens_join(old,PANEL*128+key,s.v.voice,hz(pitch),vel/127.f)) return;
        ens_release(old);
    }
    ens_note(ch*128+key,s.v.voice,hz(pitch),vel/127.f);
}

static void pad(int bol,int velocity)
{
    ens_pad(bol,velocity/127.f);
    s.v.pad=bol;
    s.pad_frame=s.frames;
    if (!s.v.running) s.v.bol=bol;
}

void tala_key(int key,int vel)
{
    if ((unsigned)key>127 || (unsigned)vel>127) return;
    if (vel && !group_live()) return;
    TalaView *v=&s.v;
    int i=key-53;
    if (vel) {
        v->title=0;
        if (v->velocity==1) vel=127-((127-vel)*(127-vel)+63)/127;
        if (v->velocity==2) vel=1+(vel*vel*3/127+vel-1)/4;
        if (v->velocity==3) vel=100;
    }
    if (v->mode==T_DRONE_MODE) {
        if (!vel || (unsigned)i>=27) return;
        if (v->latch_mask & (1<<i)) {
            v->latch_mask^=1<<i;
            v->latch_count--;
            note(PANEL,key,0);
        } else if (v->latch_count<4) {
            v->latch_mask|=1<<i;
            v->latch_count++;
            note(PANEL,key,vel);
            ens_latch(PANEL*128+key);
        }
        return;
    }
    if (v->mode==T_LIVE && v->split && (unsigned)i<7) {
        if (vel) pad(i+1,vel);
        else note(PANEL,key,0); /* key was already held before enabling split */
        return;
    }
    if (v->mode==T_COMPOSE && s.audition) { note(PANEL,key,vel); return; }
    if (v->mode==T_COMPOSE && v->lane) {
        if (vel && (unsigned)i<(unsigned)v->count) {
            const TalaScore *score=&tala_scores[v->pattern];
            int hit=score->bol[i] ? score->bol[i] : score->offbeat[i];
            pad(hit ? hit : T_NA,vel);
            if (!v->fx) {remember();v->muted=s.masks[v->pattern]^=1<<i;}
        }
        return;
    }
    note(PANEL,key,vel);
    if (v->mode==T_COMPOSE) {
        if (v->running) {if (vel) take_input(PANEL,key,v->note,vel);}
        else if (v->rec==T_STEP) write_key(key,vel);
    }
    if (v->mode==T_EXPLORE && (unsigned)i<27) {
        v->arp_count+=!!vel-!!s.arp[i];
        s.arp[i]=vel ? v->note+1 : 0;
        if (!v->arp_count) {release_sequence();s.last_arp=-1;}
    }
}

static void sequence(int beat,int sub)
{
    TalaView *v=&s.v;
    int pitch=-1, velocity=94;
    if (v->mode==T_COMPOSE && (!sub || !v->voices)) {
        const Line *l=&s.lines[v->pattern];
        int tied=l->ties&(1<<beat);
        if (tied) {
            for (int j=0;j<v->count && (l->ties&(1<<beat));j++)
                beat=(beat+v->count-1)%v->count;
        }
        const Step *t=&l->notes[beat];
        if (tied && v->voices && s.origin_step==beat) {
            int same=1;
            for (int j=0;j<CHORD;j++)
                if (s.sounding.pitch[j]!=t->pitch[j] || s.sounding.velocity[j]!=t->velocity[j]) same=0;
            if (same) return;
        }
        release_sequence();
        s.sounding=*t;
        s.origin_step=beat;
        for (int j=0;j<CHORD && t->velocity[j];j++) {
            ens_note(SEQUENCE_ID+j,v->loop_voice ? v->loop_voice-1 : v->voice,hz(t->pitch[j]),t->velocity[j]/127.f);
            v->voices++;
            if (t->pitch[j]>v->seq_note) v->seq_note=t->pitch[j];
        }
        if (v->voices) s.last_note=s.frames;
        return;
    } else if (v->mode==T_EXPLORE && v->arp_count) {
        int lowest=128,next=128;
        for (int i=0;i<27;i++) if (s.arp[i]) {
            int n=s.arp[i]-1;
            if (n<lowest) lowest=n;
            if (n>s.last_arp && n<next) next=n;
            if (s.last_arp<0) ens_release(PANEL*128+53+i);
        }
        pitch=s.last_arp=next==128 ? lowest : next;
        if (sub) velocity=76;
    } else return;
    release_sequence();
    if (pitch>=0) {
        v->voices=1;
        v->seq_note=pitch;
        ens_note(SEQUENCE_ID,v->voice,hz(pitch),velocity/127.f);
        s.last_note=s.frames;
    }
}

static void clock_edge(uint64_t pulse)
{
    TalaView *v=&s.v;
    if (v->mode==T_COMPOSE && take_count_in(pulse)) return;
    uint64_t relative=pulse-s.origin;
    int sub=(int)(relative%24);
    s.last_sub=sub;
    int quarter=v->fill && (sub==6 || sub==18);
    int resume=v->mode==T_COMPOSE && !v->beat;
    if (sub && sub!=12 && !quarter && v->mode!=T_COMPOSE && !group_playing()) return;
    int beat=(int)(relative/24%v->count);
    uint64_t cycle=s.rounds+relative/(24*v->count);
    if (!beat && !sub && relative) {
        v->fill=s.fill_next;
        s.fill_next=0;
        if (v->pending) {
            release_sequence();
            choose(v->pending-1);
            s.origin=pulse;
            s.rounds=cycle;
        }
    }
    if (group_playing()) {
        if (!beat && !sub && !group_sam((uint32_t)cycle+1,pulse)) return;
        group_tick(beat*24+sub);
        quarter=v->fill && (sub==6 || sub==18);
    }
    const TalaScore *score=&tala_scores[v->pattern];
    if (v->mode==T_COMPOSE) take_clock(beat*24+sub);
    if (!sub || sub==12 || resume) sequence(beat,sub);
    if (v->mode==T_COMPOSE && v->voices) {
        int cents=(v->bent&(1<<beat)) ? curves[v->pattern].cents[beat][sub] : 0;
        if (cents!=v->loop_bend) {
            v->loop_bend=cents;
            ens_phrase_bend(cents);
        }
    }
    if (sub && !v->beat) {
        int group=0, end=tala_scores[v->pattern].grid.lengths[0];
        while (beat>=end) end+=tala_scores[v->pattern].grid.lengths[++group];
        v->beat=beat+1; v->group=group+1; v->cycle=(int)(cycle%INT_MAX)+1;
        if (sub!=12) return;
    }
    int fill=v->fill && !s.fill_next && beat>=v->count-2;
    if (sub && sub!=12 && !(quarter && fill)) return;
    /* Preserve both downbeats and the old Ke responses. Add a lighter
       Ta/Na exchange around them, then hand the next sam to the pattern. */
    int last=beat==v->count-1;
    int stroke=!sub ? score->bol[beat] : !fill ? score->offbeat[beat] :
               sub==12 ? T_KE : sub==6 ? (last ? T_TA : T_NA) : (last ? T_NA : T_TA);
    if (sub && !stroke) return;
    int start=0,group=0;
    while (group+1<score->grid.groups && start+score->grid.lengths[group]<=beat)
        start+=score->grid.lengths[group++];
    v->beat=beat+1; v->group=group+1;
    v->cycle=(int)(cycle%INT_MAX)+1;
    v->bol=(v->muted & (1<<beat)) ? T_REST : stroke;
    if (group_playing() && !group_drum(beat,sub)) v->bol=T_REST;
    if (v->bol!=T_REST) {
        float velocity=score->velocity[beat]*(quarter ? (sub==18 && last ? .88f : .58f) : sub ? .69f : 1.f)/127.f;
        ens_hit(v->bol,velocity);
        s.last_hit=s.frames;
        s.struck=1;
    }
}

void tala_poll(uint32_t us)
{
    if (s.v.external && follow_poll(&s.follower,us)) stop();
}

void tala_midi(int port,int status,int a,int b,uint32_t us)
{
    if ((unsigned)port>1 || status<128 || status>255 || (unsigned)a>127 || (unsigned)b>127) return;
    int ch=port*16+(status&15);
    if (status==0xff) { tala_panic(); return; }
    if (status>=0xf0) {
        if (group_linked()) return;
        if (port+1!=s.v.external) return;
        Follower *f=&s.follower;
        tala_poll(us);
        if (status==0xfc || (status==0xfa && s.v.running)) stop();
        if (status==0xfa) s.gesture.ticks=0;
        bool play=follow_byte(f,(uint8_t)status,us);
        if (status==0xf2) {
            follow_byte(f,(uint8_t)a,us);
            follow_byte(f,(uint8_t)b,us);
        }
        if (play) {
            s.v.title=0;
            if (f->position_uncertain) { f->running=false;stop(); }
            else {
                if (!s.v.running) {s.v.running=1;take_start();}
                if (s.v.writing && !s.gesture.manual && ++s.gesture.ticks==24) {
                    s.gesture.ticks=0;
                    extend();
                }
                clock_edge(f->next-1);
            }
        }
        return;
    }
    switch (status&0xf0) {
    case 0x80: case 0x90: {
        int velocity=(status&0xf0)==0x80 ? 0:b;
        if (velocity && !group_live()) return;
        note(ch,a,velocity);
        if (s.v.mode==T_COMPOSE && velocity) take_input(ch,a,a,velocity);
        break;
    }
    case 0xb0:
        if (a==120) { tala_panic();return; }
        if (a==64 || a==123) {
            s.pedal[ch]=a==64 && b>=64;
            if (!s.pedal[ch]) for (unsigned i=s.held;i>0;i--) {
                Down n=s.down[i-1];
                if (n.channel==ch && (a==123 || n.sustained)) {
                    remove_note(i-1);
                }
            }
        }
        if (a==1) s.pressure=b/127.f;
        break;
    case 0xc0: if (a<T_VOICES) select_voice(a); break;
    case 0xd0: s.pressure=a/127.f; break;
    case 0xe0: s.bend=(a+128*b-8192)/4096.f; capture_bend(); break;
    default: return;
    }
    ens_midi_expression(s.bend,s.pressure);
}

static int32_t q23(float x)
{
    if (!(x<1 && x>=-1)) {
        if (s.v.clips<INT_MAX) ++s.v.clips;
        return x>=1 ? 8388607 : x< -1 ? -8388608 : 0;
    }
    return (int32_t)(8388608.f*x);
}

void tala_render(int32_t *lr,unsigned frames,unsigned master_q12)
{
    group_consume();
    float target=master_q12>4096 ? 1 : master_q12/4096.f;
    while (frames) {
        unsigned n=group_block_length(frames>256 ? 256 : frames),at=n;
        if (s.v.running && !s.v.external) {
            /* A tempo cue may land inside this buffer. Only advance through
               its first sample at the old rate; recompute the tail after sam. */
            if (group_playing() && band.current.plan.cue &&
                band.current.plan.next.bpm!=s.v.bpm) {
                Master probe=s.master;
                unsigned edge;
                if (master_block(&probe,n,&edge)>0) n=at=edge+1;
            }
            master_block(&s.master,n,&at);
        }
        for (unsigned i=0;i<n;i++,s.frames++) {
            if (i==at) {held_time(i);clock_edge(s.master.next-1);}
            float l,r;
            ens_tick(&l,&r);
            s.gain+=s.fade*(target-s.gain);
            if (fabsf(s.gain-target)<.00001f) s.gain=target;
            l*=s.gain; r*=s.gain;
            s.meter=fmaxf(s.meter*.99985f,fmaxf(fabsf(l),fabsf(r)));
            if (s.meter<1.e-7f) s.meter=0;
            *lr++=q23(l); *lr++=q23(r);
        }
        held_time(at==n?n:n-at);
        group_slew(n);
        frames-=n;
    }
}

/* Keep widening multiplies away from loads of shared display state on R3.
   Pass all operands by value and inspect the target build's mul64 report. */
#ifdef TALA_PI32_SINGLE_CORE
__attribute__((noinline))
#endif
static uint64_t millis_for_frames(uint64_t frames, unsigned den, unsigned num)
{
    return frames*1000*den/num;
}

static int age(uint64_t then)
{
    uint64_t elapsed=s.frames-then;
    if (elapsed>960000) return 30000;
    return (int)millis_for_frames(elapsed,s.den,s.num);
}

void tala_view(TalaView *v)
{
    *v=s.v;
    if (v->mode==T_COMPOSE) take_view(v);
    v->fx_active=0;
    for (int page=0;page<FX_PAGES;page++) {
        const int *p=v->param[page];
        int enabled=page==FX_EQ ? (p[0]!=50 || p[1]!=50 || p[2]!=50) : p[0]!=0;
        if (enabled && !(v->bypass&(1<<page))) v->fx_active|=1<<page;
    }
    v->time_ms=(int)(millis_for_frames(s.frames,s.den,s.num)%INT_MAX);
    v->title=v->title && s.frames<480000 && v->time_ms<T_TITLE_MS;
    v->focus_ms=age(s.focus_frame);
    v->strike_ms=s.struck ? age(s.last_hit) : -1;
    if (v->pad && age(s.pad_frame)>300) v->pad=0;
    if (v->pad) v->strike_ms=age(s.pad_frame);
    v->note_ms=v->note>=0 || v->seq_note>=0 ? age(s.last_note) : -1;
    v->peak=(int)(s.meter*100);
    v->lock=s.follower.state==SYNC_LOCKED;
    v->lost=s.follower.loss_latched;
    v->uncertain=s.follower.position_uncertain;
    ens_visual(v);
    if (!s.gain) {
        v->audible_voice=-1;
        v->audible_drums=v->audible_bed=0;
    }
    v->band.bed_on=v->band.run && v->audible_bed!=0;
}

#include "session.h"

int tala_can_save(void) { return !group_linked() && !s.held && !s.v.running && !s.v.writing; }

void tala_resume_silent(void)
{
    s.v.drone=0;
    s.v.title=1;
    config();
}
